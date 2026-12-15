#!/usr/bin/env python3
"""scripts/bump_version.py: 0.X -> 0.X+1 with no upper limit, and the repo's version is 0.X."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = ROOT / "scripts" / "bump_version.py"


def run(*args, ok=True):
    r = subprocess.run([sys.executable, str(SCRIPT), *args], capture_output=True, text=True)
    if (r.returncode == 0) != ok:
        sys.exit(f"FAIL bump_version {' '.join(args)}: exit {r.returncode}\n{r.stdout}{r.stderr}")
    return r.stdout.strip()


def main():
    shown = run("--show")
    major, _, minor = shown.partition(".")
    assert major == "0" and minor.isdigit(), f"CMakeLists.txt version {shown} is not 0.X"
    with tempfile.TemporaryDirectory() as tmp:
        f = Path(tmp) / "CMakeLists.txt"
        for before, after in (("0.1", "0.2"), ("0.9", "0.10"), ("0.999", "0.1000"), ("0.1.0", "0.2")):
            f.write_text(f"cmake_minimum_required(VERSION 3.16)\nproject(TemplarNoMisgivings VERSION {before} LANGUAGES C CXX)\n")
            out = run("--file", str(f))
            assert out == after, f"{before} bumped to {out}, expected {after}"
            text = f.read_text()
            assert f"project(TemplarNoMisgivings VERSION {after} LANGUAGES C CXX)" in text, text
            assert "cmake_minimum_required(VERSION 3.16)" in text, "touched the wrong VERSION"
            assert run("--show", "--file", str(f)) == after
        f.write_text("project(TemplarNoMisgivings VERSION 1.0 LANGUAGES C CXX)\n")
        run("--file", str(f), ok=False)
        assert "VERSION 1.0 " in f.read_text()
    print("ok bump_version")


if __name__ == "__main__":
    main()
