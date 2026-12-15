#!/usr/bin/env python3
"""scripts/bump_version.py: 0.X -> 0.X+1 with no upper limit, --after/--check against a git ref,
and the repo's version is 0.X."""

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


def git(cwd, *args):
    subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=cwd, check=True,
                   capture_output=True)


def check_against_git_ref():
    """--check REF fails unless ahead of REF; --after REF moves to REF+1 (two PRs that both bumped)."""
    with tempfile.TemporaryDirectory() as tmp:
        f = Path(tmp) / "CMakeLists.txt"
        line = "project(TemplarNoMisgivings VERSION {} LANGUAGES C CXX)\n"
        git(tmp, "init", "-q")
        f.write_text(line.format("0.5"))
        git(tmp, "add", ".")
        git(tmp, "commit", "-qm", "base")
        git(tmp, "tag", "base")
        run("--check", "base", "--file", str(f), ok=False)  # not bumped
        assert run("--file", str(f)) == "0.6"
        assert run("--check", "base", "--file", str(f)).startswith("0.6")
        assert run("--after", "base", "--file", str(f)) == "0.6"  # already ahead: unchanged
        f.write_text(line.format("0.7"))  # master moved on to 0.7 while this branch said 0.6
        git(tmp, "commit", "-qam", "master")
        git(tmp, "tag", "master")
        f.write_text(line.format("0.6"))
        run("--check", "master", "--file", str(f), ok=False)
        assert run("--after", "master", "--file", str(f)) == "0.8"
        assert line.format("0.8") in f.read_text()
        run("--check", "master", "--file", str(f))
        run("--check", "no-such-ref", "--file", str(f), ok=False)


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
    check_against_git_ref()
    print("ok bump_version")


if __name__ == "__main__":
    main()
