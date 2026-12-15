#!/usr/bin/env python3
"""Bump the game's version for a new release.

Prerelease versions are 0.X: each new version adds 1 to X (0.1, 0.2, ... 0.9, 0.10, 0.11 and on,
with no upper limit). The version lives in CMakeLists.txt's project() line; the main menu, --version,
the release files and the Android app all take it from there.

  python3 scripts/bump_version.py           # 0.X -> 0.X+1 in CMakeLists.txt, prints the new version
  python3 scripts/bump_version.py --show    # prints the current version only
  python3 scripts/bump_version.py --file F  # another CMakeLists.txt (tests)

Then commit, merge to master and push the tag v<new version> (docs/RELEASES.md).
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PATTERN = re.compile(r"(project\(\w+ VERSION )([0-9]+)\.([0-9]+)((?:\.[0-9]+)?)")


def current(text):
    m = PATTERN.search(text)
    if not m:
        sys.exit("no project(... VERSION x.y) line in CMakeLists.txt")
    return m


def bump(text):
    m = current(text)
    major, minor = int(m.group(2)), int(m.group(3))
    if major != 0:
        sys.exit(f"version {m.group(2)}.{m.group(3)}{m.group(4)} is past prerelease (0.X); set it by hand")
    new = f"0.{minor + 1}"
    return text[:m.start()] + m.group(1) + new + text[m.end():], new


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--show", action="store_true", help="print the current version and change nothing")
    ap.add_argument("--file", type=Path, default=ROOT / "CMakeLists.txt")
    a = ap.parse_args()
    text = a.file.read_text()
    if a.show:
        m = current(text)
        print(f"{m.group(2)}.{m.group(3)}{m.group(4)}")
        return
    text, new = bump(text)
    a.file.write_text(text)
    print(new)


if __name__ == "__main__":
    main()
