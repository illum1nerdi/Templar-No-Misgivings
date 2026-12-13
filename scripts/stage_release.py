#!/usr/bin/env python3
"""Gather a finished build into the folder a release ships (then scripts/package_release.py packs it).

    python3 scripts/stage_release.py --system linux-x64 --build build --out stage
    python  scripts/stage_release.py --system windows-x64 --build build --out stage   (MSYS2 MINGW64 shell)

The folder gets the program and ultima8.dat, plus the shared libraries the program needs that a
player's PC may not have:
- Linux: the program's own (direct) libraries outside the C runtime, libpng and FreeType, go in
  lib/, which the program finds through its $ORIGIN/lib run path (CMakeLists.txt). Their own
  dependencies come from the system: a run path isn't inherited by libraries;
- Linux also gets AppRun, templar.desktop and templar.svg from packaging/linux/, so the same folder
  is an AppDir that package_release.py --appimage can pack;
- Windows: every DLL ldd finds under the MinGW prefix (SDL3, libpng, FreeType, the GCC runtime)
  goes beside templar.exe.

Standard library only.
"""

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Linux libraries every desktop has (C runtime, compiler runtime, zlib): never shipped.
LINUX_SYSTEM = ("linux-vdso", "ld-linux", "libc.so", "libm.so", "libpthread", "libdl.so", "librt.so",
                "libstdc++.so", "libgcc_s.so", "libz.so")


def die(msg):
    sys.exit(f"stage_release: {msg}")


def ldd(program: Path) -> list[tuple[str, str]]:
    out = subprocess.run(["ldd", str(program)], capture_output=True, text=True, check=True).stdout
    libs = []
    for line in out.splitlines():
        parts = line.split()
        if "=>" in parts:
            i = parts.index("=>")
            name, path = parts[0], parts[i + 1] if i + 1 < len(parts) else ""
            if path == "not":
                die(f"{program.name} needs {name}, which ldd can't find")
            libs.append((name, path))
    return libs


def needed(program: Path) -> set[str]:
    """The libraries the program itself names (ELF NEEDED entries)."""
    out = subprocess.run(["readelf", "-d", str(program)], capture_output=True, text=True, check=True).stdout
    return {line.split("[", 1)[1].split("]", 1)[0] for line in out.splitlines() if "(NEEDED)" in line}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--system", required=True, choices=("linux-x64", "windows-x64"))
    ap.add_argument("--build", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()

    windows = a.system.startswith("windows")
    program = a.build / ("templar.exe" if windows else "templar")
    data = a.build / "ultima8.dat"
    for f in (program, data):
        if not f.is_file():
            die(f"{f} is missing: build first")
    if a.out.exists():
        shutil.rmtree(a.out)
    a.out.mkdir(parents=True)
    shutil.copy2(program, a.out / program.name)
    shutil.copy2(data, a.out / data.name)

    shipped = []
    direct = set() if windows else needed(program)
    for name, path in ldd(program):
        if windows:
            # MSYS2's ldd shows Windows' own DLLs under /c/Windows; ship only MinGW ones.
            if "/mingw64/" not in path.lower():
                continue
            dest = a.out / Path(path).name
            # ldd prints MSYS paths (/mingw64/bin/...); MinGW's Python wants Windows ones.
            path = subprocess.run(["cygpath", "-w", path], capture_output=True, text=True, check=True).stdout.strip()
        else:
            if name not in direct or any(name.startswith(s) for s in LINUX_SYSTEM):
                continue
            (a.out / "lib").mkdir(exist_ok=True)
            dest = a.out / "lib" / name
        shutil.copy2(path, dest)
        shipped.append(dest.relative_to(a.out).as_posix())
    if not windows:
        for f in ("AppRun", "templar.desktop", "templar.svg"):
            shutil.copy2(ROOT / "packaging" / "linux" / f, a.out / f)
            shipped.append(f)
        (a.out / "AppRun").chmod(0o755)
    print(f"staged {a.out}: {program.name}, {data.name}" + "".join(f", {s}" for s in shipped))


if __name__ == "__main__":
    main()
