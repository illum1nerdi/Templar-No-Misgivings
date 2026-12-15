#!/usr/bin/env python3
# Templar: No Misgivings - batch helper for the accuracy tracker (Phase 2 of ROADMAP.md).
#
# Copyright (C) 2026 Templar: No Misgivings contributors
#
# This program is free software: you can redistribute it and/or modify it under the terms of
# the GNU General Public License as published by the Free Software Foundation, either version 3
# of the License, or (at your option) any later version. See LICENSE.
"""Prepare a batch of tracker functions for checking, and record the results in one go.

  accuracy_batch.py prepare N [--area REGEX] [--syms FILE] [--out DIR] [--no-callees]
      Takes the next N "todo" functions (those with an original address first), maps each
      address to the start of the function in the original (nearest symbol at or below it, from
      a Ghidra symbol export), decompiles them all in ONE headless Ghidra run, plus their direct
      callees, and writes DIR/<function>.txt with ScummVM's source next to the original's C.
      Functions without an address get "anchors": addressed functions whose ScummVM source calls
      them, so their original is usually one of the anchor's callees.  DIR/index.md lists all.
  accuracy_batch.py record FILE
      Applies "FUNC<TAB>STATUS<TAB>ADDRESS<TAB>NOTE" lines (# comments allowed) to the tracker.
      An empty ADDRESS keeps the recorded one; "-" clears it (a wrong demo-table address).

Ghidra (GHIDRA_DIR), its project (GHIDRA_PROJECT=dir:name) and the symbol file come from
scripts/accuracy_setup.sh.  Nothing this writes may be committed: decompiled code is derived
from the original program.
"""
import argparse
import bisect
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import accuracy_tracker as tracker  # noqa: E402

DEFAULT_GHIDRA = "/home/user/dbxxtender/.ghidra/ghidra_12.1.3_PUBLIC"
DEFAULT_PROJECT = "/tmp/gh/proj:crusader"
DEFAULT_SYMS = "/tmp/gh/CRUSADER.EXE.syms"
SCRIPT_DIR = os.path.join(tracker.ROOT, "scripts", "ghidra")
FUN_RE = re.compile(r"\bFUN_([0-9a-f]{4})_([0-9a-f]{4})\b")


def load_syms(path):
    starts = []
    if path and os.path.exists(path):
        for line in open(path, encoding="utf-8", errors="replace"):
            parts = line.split()
            if not parts or parts[0].startswith("#"):
                continue
            try:
                starts.append(int(parts[0], 16))
            except ValueError:
                pass
    starts.sort()
    return starts


def to_ghidra(addr):
    seg, off = addr.split(":")
    return (int(seg, 16) << 16) | int(off, 16)


def from_ghidra(value):
    return "%04x:%04x" % (value >> 16, value & 0xffff)


def function_start(addr, starts):
    """The function start at or below addr in the same segment (addr itself without symbols)."""
    if not starts:
        return addr
    v = to_ghidra(addr)
    i = bisect.bisect_right(starts, v) - 1
    if i >= 0 and starts[i] >> 16 == v >> 16:
        return from_ghidra(starts[i])
    return addr


def scummvm_source(area, func):
    """All definitions of func in the engine file `area`, brace-matched."""
    path = os.path.join(tracker.ENGINE, area)
    if not os.path.exists(path):
        return ""
    lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
    out = []
    pat = re.compile(r"(^|[\s*&])%s\s*\(" % re.escape(func))
    i = 0
    while i < len(lines):
        line = lines[i]
        if not line.startswith((" ", "\t")) and pat.search(line) and not line.rstrip().endswith(";"):
            depth, seen, j = 0, False, i
            while j < len(lines):
                depth += lines[j].count("{") - lines[j].count("}")
                seen = seen or "{" in lines[j]
                if seen and depth <= 0:
                    break
                j += 1
            out.append("\n".join(lines[i:j + 1]))
            i = j
        i += 1
    return "\n\n".join(out)


def decompile(addrs, out_file, ghidra, project):
    if not addrs:
        return {}
    proj_dir, proj_name = project.split(":")
    cmd = [os.path.join(ghidra, "support", "analyzeHeadless"), proj_dir, proj_name,
           "-process", "CRUSADER.EXE", "-noanalysis", "-readOnly", "-scriptPath", SCRIPT_DIR,
           "-postScript", "DecompileTo.java", out_file] + sorted(addrs)
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    result = {}
    if os.path.exists(out_file):
        cur, buf = None, []
        for line in open(out_file, encoding="utf-8", errors="replace"):
            if line.startswith("==== "):
                if cur:
                    result[cur] = "".join(buf)
                cur, buf = line.split()[1], [line]
            elif cur:
                buf.append(line)
        if cur:
            result[cur] = "".join(buf)
    return result


def prepare(args):
    rows = tracker.load()
    starts = load_syms(args.syms)
    todo = [r for r in rows.values() if r[2] == "todo" and (not args.area or re.search(args.area, r[0] + " " + r[1]))]
    # Rows a batch already looked at (a note other than the seeded "verify") come last, so the
    # next batch takes fresh functions; their notes say what is left to compare.
    def seen(r):
        return bool(r[4]) and "verify" not in r[4]
    todo.sort(key=lambda r: (seen(r), r[3] == "", r[0], r[1]))
    batch = todo[:args.n]
    os.makedirs(args.out, exist_ok=True)

    # Addressed functions (checked or not) whose source calls a batch function without an address.
    addressed = [r for r in rows.values() if r[3] and re.match(r"^[0-9a-f]{4}:[0-9a-f]{4}$", r[3])]
    src_cache = {}

    def src(r):
        key = (r[0], r[1])
        if key not in src_cache:
            src_cache[key] = scummvm_source(r[0], r[1])
        return src_cache[key]

    entries = []
    wanted = set()
    for r in batch:
        anchors = []
        start = ""
        if r[3]:
            start = function_start(r[3], starts)
            wanted.add(start)
        else:
            method = r[1].split("::")[-1]
            call = re.compile(r"\b%s\s*\(" % re.escape(method))
            for a in addressed:
                if a[1] != r[1] and call.search(src(a).split("{", 1)[-1]):
                    anchors.append((a[1], function_start(a[3], starts)))
                    if len(anchors) >= 3:
                        break
            for _name, addr in anchors:
                wanted.add(addr)
        entries.append((r, start, anchors))

    decomp = decompile(wanted, os.path.join(args.out, "_pass1.c"), args.ghidra, args.project)
    callees = set()
    if not args.no_callees:
        for code in decomp.values():
            for m in FUN_RE.finditer(code):
                callees.add("%s:%s" % m.groups())
        callees -= set(decomp)
        decomp.update(decompile(callees, os.path.join(args.out, "_pass2.c"), args.ghidra, args.project))

    index = ["# Accuracy batch (%d functions)" % len(entries), "",
             "Record results with `scripts/accuracy_batch.py record FILE` "
             "(FUNC<TAB>STATUS<TAB>ADDRESS<TAB>NOTE).", "",
             "| Function | Area | Original | Anchors |", "| --- | --- | --- | --- |"]
    for r, start, anchors in entries:
        name = r[1].replace("::", "__").replace("~", "dtor_")
        parts = ["// %s  (%s)" % (r[1], r[0]), "// tracker address: %s  function start: %s" % (r[3] or "-", start or "-"),
                 "", "//////// ScummVM", src(r) or "(definition not found)", ""]
        roots = [start] if start else [a for _n, a in anchors]
        if anchors:
            parts.append("// anchors (callers with an address): " + ", ".join("%s %s" % a for a in anchors))
        for root in roots:
            code = decomp.get(root, "(not decompiled: %s)\n" % root)
            parts += ["//////// original %s" % root, code]
            for m in sorted(set(FUN_RE.findall(code))):
                c = "%s:%s" % m
                if c in decomp and c != root:
                    parts += ["//////// callee %s" % c, decomp[c]]
        with open(os.path.join(args.out, name + ".txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(parts))
        index.append("| [%s](%s.txt) | %s | %s | %s |" % (r[1], name, r[0], start or "-",
                                                         ", ".join(a for _n, a in anchors) or ""))
    with open(os.path.join(args.out, "index.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(index) + "\n")
    print("%d functions, %d decompiled (%d callees) -> %s/index.md"
          % (len(entries), len(decomp), len(callees), args.out))
    return 0


def record(args):
    rows = tracker.load()
    changed = 0
    errors = 0
    for n, line in enumerate(open(args.file, encoding="utf-8"), 1):
        line = line.rstrip("\n")
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        parts = (line.split("\t") + ["", "", ""])[:4]
        func, status, addr, note = (p.strip() for p in parts)
        if status not in tracker.STATUSES:
            print("line %d: unknown status %r" % (n, status))
            errors += 1
            continue
        hits = [k for k in rows if k[1] == func]
        if not hits:
            print("line %d: no such function %s" % (n, func))
            errors += 1
            continue
        for k in hits:
            rows[k][2] = status
            if addr == "-":
                rows[k][3] = ""
            elif addr:
                rows[k][3] = addr
            rows[k][4] = note.replace("\t", " ")
            changed += 1
    if errors:
        print("nothing recorded: fix the lines above")
        return 1
    tracker.save(rows)
    print("recorded %d rows" % changed)
    print(tracker.summary(tracker.load()).split("\n")[-1])
    return 0


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    pp = sub.add_parser("prepare")
    pp.add_argument("n", type=int)
    pp.add_argument("--area", help="regex on 'area function'")
    pp.add_argument("--syms", default=os.environ.get("GHIDRA_SYMS", DEFAULT_SYMS))
    pp.add_argument("--out", default="/tmp/accuracy-batch")
    pp.add_argument("--ghidra", default=os.environ.get("GHIDRA_DIR", DEFAULT_GHIDRA))
    pp.add_argument("--project", default=os.environ.get("GHIDRA_PROJECT", DEFAULT_PROJECT))
    pp.add_argument("--no-callees", action="store_true")
    pr = sub.add_parser("record")
    pr.add_argument("file")
    args = p.parse_args(argv[1:])
    return prepare(args) if args.cmd == "prepare" else record(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
