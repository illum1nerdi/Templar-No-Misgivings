#!/usr/bin/env python3
"""Bump the game's version.

Prerelease versions are 0.X: each new version adds 1 to X (0.1, 0.2, ... 0.9, 0.10, 0.11 and on,
with no upper limit). The version lives in CMakeLists.txt's project() line; the main menu, --version,
the release files and the Android app all take it from there.

Rule (Illuminerdi): every pull request merged to master that fixes or updates anything adds 1 to X,
so the title screen always shows a new number. CI checks it with --check.

  python3 scripts/bump_version.py                     # 0.X -> 0.X+1, prints the new version
  python3 scripts/bump_version.py --after origin/master
      # one more than master's version (does nothing if already ahead); run it after merging
      # master into a pull request branch, since other pull requests may have bumped it too
  python3 scripts/bump_version.py --check origin/master
      # exit 1 unless the version is ahead of that git ref's (CI, pull requests)
  python3 scripts/bump_version.py --show              # prints the current version only
  python3 scripts/bump_version.py --file F            # another CMakeLists.txt (tests)

For a release, push the tag v<version> on master (docs/RELEASES.md).
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PATTERN = re.compile(r"(project\(\w+ VERSION )([0-9]+)\.([0-9]+)((?:\.[0-9]+)?)")


def current(text):
    m = PATTERN.search(text)
    if not m:
        sys.exit("no project(... VERSION x.y) line in CMakeLists.txt")
    return m


def minor_of(text):
    m = current(text)
    if int(m.group(2)) != 0:
        sys.exit(f"version {m.group(2)}.{m.group(3)}{m.group(4)} is past prerelease (0.X); set it by hand")
    return int(m.group(3))


def set_minor(text, minor):
    m = current(text)
    new = f"0.{minor}"
    return text[:m.start()] + m.group(1) + new + text[m.end():], new


def bump(text):
    return set_minor(text, minor_of(text) + 1)


def text_at(ref, path):
    """CMakeLists.txt as it is at a git ref (path relative to the repository)."""
    top = subprocess.run(["git", "rev-parse", "--show-toplevel"], cwd=path.parent, capture_output=True,
                         text=True, check=True).stdout.strip()
    rel = path.resolve().relative_to(Path(top).resolve()).as_posix()
    r = subprocess.run(["git", "show", f"{ref}:{rel}"], cwd=top, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"can't read {rel} at {ref}: {r.stderr.strip()}")
    return r.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--show", action="store_true", help="print the current version and change nothing")
    ap.add_argument("--after", metavar="REF", help="set the version to one more than REF's (unless already ahead)")
    ap.add_argument("--check", metavar="REF", help="exit 1 unless the version is ahead of REF's")
    ap.add_argument("--file", type=Path, default=ROOT / "CMakeLists.txt")
    a = ap.parse_args()
    text = a.file.read_text()
    if a.check or a.after:
        base = minor_of(text_at(a.check or a.after, a.file))
        mine = minor_of(text)
        if a.check:
            if mine <= base:
                sys.exit(f"version 0.{mine} is not ahead of {a.check} (0.{base}): every merged fix or update "
                         f"adds 1 to the version. Run: python3 scripts/bump_version.py --after {a.check}")
            print(f"0.{mine} (ahead of {a.check}: 0.{base})")
            return
        if mine <= base:
            text, new = set_minor(text, base + 1)
            a.file.write_text(text)
            print(new)
        else:
            print(f"0.{mine}")
        return
    if a.show:
        m = current(text)
        print(f"{m.group(2)}.{m.group(3)}{m.group(4)}")
        return
    text, new = bump(text)
    a.file.write_text(text)
    print(new)


if __name__ == "__main__":
    main()
