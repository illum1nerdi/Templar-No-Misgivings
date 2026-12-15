#!/usr/bin/env python3
# Templar: No Misgivings - tracks which engine functions have been checked
# against the original DOS game (Phase 2 of ROADMAP.md).
#
# Copyright (C) 2026 Templar: No Misgivings contributors
#
# This program is free software: you can redistribute it and/or modify it under
# the terms of the GNU General Public License as published by the Free Software
# Foundation, either version 3 of the License, or (at your option) any later
# version. See LICENSE.
"""Keep docs/accuracy-functions.tsv in step with the engine source.

Every function defined in the ScummVM Ultima 8 engine sources (Class::method)
gets one row: area (source file), function, status, original address, notes.

  python3 scripts/accuracy_tracker.py update     add new functions, drop removed ones
  python3 scripts/accuracy_tracker.py check      fail if the file is out of date (CI)
  python3 scripts/accuracy_tracker.py summary    counts by status, overall and by folder
  python3 scripts/accuracy_tracker.py next [N]   the next N unchecked functions to look at
  python3 scripts/accuracy_tracker.py set FUNC STATUS [ADDRESS] [NOTE...]

Statuses (docs/accuracy-tracker.md explains them):
  todo       not checked yet
  checked    compared with the original: the same
  fixed      compared with the original and changed to match it
  deviation  compared; Templar differs on purpose (a setting or an owner's choice)
  u8         Ultima 8 only, never runs for Crusader
  na         no counterpart to check (port glue, tools, file formats of our own)

Hand edits to status, original and notes are kept by `update`.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENGINE = os.path.join(ROOT, "scummvm", "engines", "ultima", "ultima8")
TSV = os.path.join(ROOT, "docs", "accuracy-functions.tsv")
ACCURACY_DOC = os.path.join(ROOT, "docs", "accuracy.md")
INTRINSICS = os.path.join(ENGINE, "usecode", "remorse_intrinsics.h")

STATUSES = ("todo", "checked", "fixed", "deviation", "u8", "na")
HEADER = "area\tfunction\tstatus\toriginal\tnotes"

# Folders and files with nothing to compare against the original game.
NA_PREFIXES = ("convert/", "conf/", "debugtools.", "metaengine.")

DEF_RE = re.compile(r"^(?!\s)(?:[\w:<>,*&\s]+?[\s*&])?((?:[A-Z]\w*::)+~?\w+)\s*\(")
CONTROL = {"if", "for", "while", "switch", "return", "sizeof"}


def scan_source():
    """Yield (area, function) for every Class::method defined in the engine."""
    seen = set()
    for dirpath, _dirs, files in os.walk(ENGINE):
        for name in sorted(files):
            if not name.endswith(".cpp"):
                continue
            path = os.path.join(dirpath, name)
            area = os.path.relpath(path, ENGINE).replace(os.sep, "/")
            with open(path, encoding="utf-8", errors="replace") as f:
                for line in f:
                    m = DEF_RE.match(line)
                    if not m or line.rstrip().endswith(";"):
                        continue
                    func = m.group(1)
                    if func.split("::")[-1] in CONTROL:
                        continue
                    key = (area, func)
                    if key not in seen:
                        seen.add(key)
                        yield key


def default_status(area, func):
    if area.startswith(NA_PREFIXES):
        return "na"
    cls, _, method = func.rpartition("::")
    if (area.startswith("games/u8") or "/u8/" in area or re.search(r"U8$", method)
            or re.match(r"U8", cls)):
        return "u8"
    return "todo"


def intrinsic_addresses():
    """Intrinsic name -> address noted in the demo intrinsic table (close to v1.21)."""
    out = {}
    if not os.path.exists(INTRINSICS):
        return out
    text = open(INTRINSICS, encoding="utf-8").read()
    start = text.find("RemorseDemoIntrinsics")
    end = text.find("};", start)
    for m in re.finditer(r"(\w+::I_\w+),\s*// Intrinsic\w+ ([0-9a-f]{4}:[0-9a-f]{4})", text[start:end]):
        out.setdefault(m.group(1), m.group(2))
    return out


def load():
    rows = {}
    if os.path.exists(TSV):
        with open(TSV, encoding="utf-8") as f:
            for line in f.read().splitlines()[1:]:
                if not line.strip():
                    continue
                parts = (line.split("\t") + ["", "", "", "", ""])[:5]
                rows[(parts[0], parts[1])] = parts
    return rows


def save(rows):
    with open(TSV, "w", encoding="utf-8", newline="\n") as f:
        f.write(HEADER + "\n")
        for key in sorted(rows):
            f.write("\t".join(rows[key]) + "\n")


def build(rows):
    """Rows for the current source, keeping what was recorded by hand."""
    doc = open(ACCURACY_DOC, encoding="utf-8").read() if os.path.exists(ACCURACY_DOC) else ""
    addresses = intrinsic_addresses()
    out = {}
    for area, func in scan_source():
        row = rows.get((area, func))
        if row is None:
            status = default_status(area, func)
            note = ""
            if status == "todo" and re.search(r"\b%s\b" % re.escape(func), doc):
                status, note = "checked", "see docs/accuracy.md"
            addr = addresses.get(func, "")
            if addr:
                note = (note + "; " if note else "") + "address from the demo intrinsic table, verify"
            row = [area, func, status, addr, note]
        out[(area, func)] = row
    return out


def summary(rows):
    counts = {s: 0 for s in STATUSES}
    by_folder = {}
    for (area, _func), row in rows.items():
        st = row[2] if row[2] in STATUSES else "todo"
        counts[st] += 1
        folder = area.split("/")[0] if "/" in area else "(top)"
        by_folder.setdefault(folder, {s: 0 for s in STATUSES})[st] += 1
    lines = ["| Folder | " + " | ".join(STATUSES) + " | done |", "| --- |" + " --- |" * (len(STATUSES) + 1)]
    for folder in sorted(by_folder):
        c = by_folder[folder]
        lines.append(_line(folder, c))
    lines.append(_line("**all**", counts))
    return "\n".join(lines)


def _line(name, c):
    relevant = c["todo"] + c["checked"] + c["fixed"] + c["deviation"]
    done = relevant - c["todo"]
    pct = "%d%%" % (100 * done // relevant) if relevant else "-"
    return "| %s | " % name + " | ".join(str(c[s]) for s in STATUSES) + " | %s |" % pct


def main(argv):
    cmd = argv[1] if len(argv) > 1 else "summary"
    rows = load()
    if cmd == "update":
        save(build(rows))
        print(summary(load()))
    elif cmd == "check":
        fresh = build(rows)
        missing = sorted(set(fresh) - set(rows))
        gone = sorted(set(rows) - set(fresh))
        bad = sorted(k for k, r in rows.items() if r[2] not in STATUSES)
        for k in missing:
            print("not in the tracker: %s %s" % k)
        for k in gone:
            print("no longer in the source: %s %s" % k)
        for k in bad:
            print("unknown status %r: %s %s" % ((rows[k][2],) + k))
        if missing or gone or bad:
            print("run: python3 scripts/accuracy_tracker.py update")
            return 1
        print("accuracy tracker up to date (%d functions)" % len(rows))
    elif cmd == "summary":
        print(summary(rows))
    elif cmd == "next":
        n = int(argv[2]) if len(argv) > 2 else 20
        todo = [r for r in rows.values() if r[2] == "todo"]
        # Functions with a known original address first, then by file.
        # Rows already looked at (a note other than the seeded "verify") last.
        todo.sort(key=lambda r: (bool(r[4]) and "verify" not in r[4], r[3] == "", r[0], r[1]))
        for r in todo[:n]:
            print("%-50s %-55s %s" % (r[0], r[1], r[3]))
    elif cmd == "set":
        if len(argv) < 4 or argv[3] not in STATUSES:
            print("usage: set FUNC STATUS [ADDRESS] [NOTE...]  (STATUS one of %s)" % ", ".join(STATUSES))
            return 2
        func, status = argv[2], argv[3]
        hits = [k for k in rows if k[1] == func]
        if not hits:
            print("no such function: %s" % func)
            return 1
        for k in hits:
            rows[k][2] = status
            if len(argv) > 4:
                rows[k][3] = argv[4]
            if len(argv) > 5:
                rows[k][4] = " ".join(argv[5:])
        save(rows)
        print("%d row(s) set" % len(hits))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
