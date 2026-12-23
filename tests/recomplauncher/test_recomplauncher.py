#!/usr/bin/env python3
"""Checks recomplauncher.json and the release packaging, with no game data and no person watching.

    python3 tests/recomplauncher/test_recomplauncher.py [--schema <recomplauncher.schema.json>]

1. recomplauncher.json passes RecompLauncher's JSON schema (fetched from their repo unless
   --schema gives a local copy; needs the `jsonschema` package).
2. The rules from RecompLauncher's docs/ADD-SUPPORT.md and DEVELOPERS.md that the schema can't
   check: repo is ours, every path stays inside {install}/{data} with no "..", the copy is passed as
   one argument (keeps_copy), a program for every system we ship, no self-update flags needed.
3. scripts/package_release.py turns dummy builds into correctly named files with
   recomplauncher.json at the top, and refuses builds that would install badly.
"""

import os
import argparse
import json
import re
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / "recomplauncher.json"
PACK = ROOT / "scripts" / "package_release.py"
SCHEMA_URL = "https://raw.githubusercontent.com/elripalda/RecompLauncher/main/docs/recomplauncher.schema.json"
REPO = "illum1nerdi/Templar-No-Misgivings"
NAME = "Templar-No-Misgivings"

failures = []


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures.append(what)


def strings(node):
    if isinstance(node, str):
        yield node
    elif isinstance(node, dict):
        for v in node.values():
            yield from strings(v)
    elif isinstance(node, list):
        for v in node:
            yield from strings(v)


def test_schema(m, schema_path):
    import jsonschema
    if schema_path:
        schema = json.loads(Path(schema_path).read_text(encoding="utf-8"))
    else:
        with urllib.request.urlopen(SCHEMA_URL, timeout=60) as r:
            schema = json.loads(r.read().decode("utf-8"))
    errs = list(jsonschema.Draft7Validator(schema).iter_errors(m))
    for e in errs:
        print("     ", list(e.path), e.message[:200])
    check(not errs, "recomplauncher.json passes the RecompLauncher schema")


def test_rules(m):
    check(m.get("$schema") == "https://recomplauncher.com/schema/recomplauncher.json", "$schema is set")
    check(m.get("repo") == REPO, "repo is this project's")
    check("game" not in m, "no deprecated top-level game field")
    paths = [s for s in strings({k: m[k] for k in ("saves", "config", "folders", "prepare", "start") if k in m})
             if "{" in s and "}" in s]
    for p in paths:
        for tok in re.findall(r"\{(documents|local|config|appdata|home)\}", p):
            check(False, f"{p} uses read-only place {{{tok}}}")
    check(all(".." not in p for p in strings(m)), "no path climbs out with ..")
    check(all(s.startswith("{data}") for s in m.get("saves", [])), "saves are under {data}")
    prep = m.get("prepare", {})
    if prep.get("keeps_copy"):
        args = prep.get("args", [])
        bad = [i for i, a in enumerate(args) if a == "{input:game}"]
        check(not bad, "keeps_copy: the copy is one argument (--game={input:game})")
        check(bool(prep.get("done")), "keeps_copy: prepare.done is listed")
    for part in ("start", "prepare"):
        progs = m.get(part, {}).get("program", [])
        check(any(p.endswith(".exe") for p in progs), f"{part}.program has a Windows program")
        check(any(p.endswith(".AppImage") for p in progs) and any("." not in p for p in progs),
              f"{part}.program has the Linux AppImage and the tarball's program")
        check(any(p.endswith(".app") for p in progs), f"{part}.program has the Mac app")
    # The launcher writes these into templar.ini before the first start: they must be the game's own
    # defaults (src/templar-metaengine.cpp, src/main.cpp), or players get a different game there.
    keys = dict(re.findall(r'\{ "(\w+)", "(\w+)", "bool"', (ROOT / "src/settings.cpp").read_text(encoding="utf-8")))
    code = "".join((ROOT / f).read_text(encoding="utf-8") for f in ("src/templar-metaengine.cpp", "src/main.cpp"))
    game = dict(re.findall(r'registerDefault\("(\w+)", (true|false)\)', code))
    new = m["config"][0]["new"]
    for s in m.get("settings", []):
        for path, value in s["defaults"].items():
            want = game.get(keys.get(path.split("/")[-1]))
            check(want is not None and value == want == new.get(path),
                  f"{path} defaults to the game's own {want}")
    folders = m.get("folders", {})
    for a in m.get("actions", []):
        if "open" in a:
            check(a["open"] in folders, f"action {a['id']} opens a folder that exists in folders")
    check(m.get("retroachievements") is not True, "retroachievements is not claimed")


def run_pack(*args, ok=True):
    r = subprocess.run([sys.executable, "-I", str(PACK), *args], capture_output=True, text=True)
    if ok and r.returncode != 0:
        print(r.stdout, r.stderr)
    return r


def test_packaging():
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        out = td / "dist"

        win = td / "win"
        (win / "data").mkdir(parents=True)
        (win / "templar.exe").write_bytes(b"MZ")
        (win / "data" / "templar.dat").write_bytes(b"x")
        r = run_pack("--version", "1.2.0", "--system", "windows-x64", "--build", str(win), "--out", str(out))
        z = out / f"{NAME}-v1.2.0-windows-x64.zip"
        check(r.returncode == 0 and z.is_file(), "Windows build packs to " + z.name)
        if z.is_file():
            names = zipfile.ZipFile(z).namelist()
            check("recomplauncher.json" in names and "templar.exe" in names,
                  "Windows zip has recomplauncher.json next to templar.exe")
            check(json.loads(zipfile.ZipFile(z).read("recomplauncher.json")) == json.loads(MANIFEST.read_text()),
                  "Windows zip's recomplauncher.json is the repo's")

        lin = td / "lin"
        lin.mkdir()
        (lin / "templar").write_bytes(b"\x7fELF")
        r = run_pack("--version", "1.2.0", "--system", "linux-x64", "--build", str(lin), "--out", str(out))
        t = out / f"{NAME}-v1.2.0-linux-x64.tar.xz"
        check(r.returncode == 0 and t.is_file(), "Linux build packs to " + t.name)
        if t.is_file():
            names = tarfile.open(t).getnames()
            check("recomplauncher.json" in names and "templar" in names,
                  "Linux tarball has recomplauncher.json next to templar")

        mac = td / "mac"
        (mac / "Templar.app" / "Contents" / "MacOS").mkdir(parents=True)
        (mac / "Templar.app" / "Contents" / "MacOS" / "templar").write_bytes(b"\xcf\xfa")
        (mac / "Templar.app" / "Contents" / "MacOS" / "templar").chmod(0o755)
        (mac / "Templar.app" / "Contents" / "_CodeSignature").mkdir()
        (mac / "Templar.app" / "Contents" / "_CodeSignature" / "CodeResources").write_text("<plist/>")
        r = run_pack("--version", "1.2.0", "--system", "macos-universal", "--build", str(mac), "--out", str(out))
        z = out / f"{NAME}-v1.2.0-macos-universal.zip"
        check(r.returncode == 0 and z.is_file() and "recomplauncher.json" in zipfile.ZipFile(z).namelist(),
              "Mac build packs to " + z.name + " with recomplauncher.json beside the .app (signed bundle)")
        if z.is_file() and os.name != "nt":  # Windows files have no executable bit to keep
            mode = zipfile.ZipFile(z).getinfo("Templar.app/Contents/MacOS/templar").external_attr >> 16
            check(mode & 0o111, "the Mac program stays executable in the zip")

        apk = td / "app-release.apk"
        apk.write_bytes(b"PK")
        r = run_pack("--version", "1.2.0", "--system", "android-arm64", "--apk", str(apk), "--out", str(out))
        check(r.returncode == 0 and (out / f"{NAME}-v1.2.0-android-arm64.apk").is_file(),
              "Android APK is named " + f"{NAME}-v1.2.0-android-arm64.apk")

        dbg = td / "app-debug.apk"
        dbg.write_bytes(b"PK")
        r = run_pack("--version", "1.2.0", "--system", "android-arm64", "--apk", str(dbg), "--out", str(out), ok=False)
        check(r.returncode != 0, "a debug APK is refused")

        empty = td / "empty"
        empty.mkdir()
        r = run_pack("--version", "1.2.0", "--system", "windows-x64", "--build", str(empty), "--out", str(out), ok=False)
        check(r.returncode != 0, "a build without templar.exe is refused")

        (win / "recompdata").mkdir()
        r = run_pack("--version", "1.2.0", "--system", "windows-x64", "--build", str(win), "--out", str(out), ok=False)
        check(r.returncode != 0, "a build that ships recompdata/ is refused")
        (win / "recompdata").rmdir()

        (win / "templar.pdb").write_bytes(b"x")
        r = run_pack("--version", "1.2.0", "--system", "windows-x64", "--build", str(win), "--out", str(out), ok=False)
        check(r.returncode != 0, "a build with debug symbols inside is refused")

        r = run_pack("--version", "v1.2.0", "--system", "windows-x64", "--build", str(win), "--out", str(out), ok=False)
        check(r.returncode != 0, "a version with a leading v is refused")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--schema", help="local copy of recomplauncher.schema.json (default: fetch it)")
    a = ap.parse_args()
    m = json.loads(MANIFEST.read_text(encoding="utf-8"))
    test_schema(m, a.schema)
    test_rules(m)
    test_packaging()
    if failures:
        sys.exit(f"{len(failures)} check(s) failed")
    print("all RecompLauncher checks passed")


if __name__ == "__main__":
    main()
