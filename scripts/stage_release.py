#!/usr/bin/env python3
"""Gather a finished build into the folder a release ships (then scripts/package_release.py packs it).

    python3 scripts/stage_release.py --system linux-x64 --build build --out stage
    python  scripts/stage_release.py --system windows-x64 --build build --out stage   (MSYS2 MINGW64 shell)
    python3 scripts/stage_release.py --system macos-universal --build build --out stage

The folder gets the program and ultima8.dat, plus the shared libraries the program needs that a
player's PC may not have:
- Linux: the program's own (direct) libraries outside the C runtime, libpng and FreeType, go in
  lib/, which the program finds through its $ORIGIN/lib run path (CMakeLists.txt). Their own
  dependencies come from the system: a run path isn't inherited by libraries;
- Linux also gets AppRun, templar.desktop and templar.svg from packaging/linux/, so the same folder
  is an AppDir that package_release.py --appimage can pack;
- Windows: every DLL templar.exe imports that isn't Windows' own, and every DLL those import in
  turn (SDL3, libpng, FreeType, zlib, bzip2, brotli, HarfBuzz, the GCC runtime...), goes beside
  templar.exe. They are read from the PE import tables (scripts/windows_dlls.py) and taken from the
  MinGW bin folder (--dll-dir, default: where gcc is). A DLL found nowhere is an error. Then
  `windows_dlls.py check` confirms the folder is complete.
- macOS: the folder holds Templar.app (Contents/MacOS/templar, Contents/Resources/ultima8.dat and templar.icns, where
  SDL_GetBasePath points inside a bundle, and Info.plist from packaging/macos/). The program must
  hold both arm64 and x86_64 code and link only macOS's own libraries (the CI build leaves libpng
  and FreeType out); the bundle gets an ad-hoc signature, which Apple silicon requires.

Standard library only.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import windows_dlls  # noqa: E402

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


def windows_deps(program: Path, dll_dir: Path) -> list[Path]:
    """Every non-Windows DLL the program needs, directly or through other DLLs, from dll_dir."""
    system = windows_dlls.system_dlls()
    available = {p.name.lower(): p for p in dll_dir.glob("*.dll")}
    found, todo = {}, [program]
    while todo:
        for dll in windows_dlls.pe_imports(todo.pop()):
            key = dll.lower()
            if key in found or windows_dlls.is_system(dll, system):
                continue
            if key not in available:
                die(f"needs {dll}, which is neither in {dll_dir} nor part of Windows")
            found[key] = available[key]
            todo.append(available[key])
    return sorted(found.values())


def default_dll_dir() -> Path:
    gcc = shutil.which("gcc")
    if gcc:
        return Path(gcc).resolve().parent
    prefix = os.environ.get("MINGW_PREFIX")
    if prefix:
        return Path(subprocess.run(["cygpath", "-w", prefix + "/bin"], capture_output=True, text=True,
                                   check=True).stdout.strip())
    return Path(sys.executable).resolve().parent


# Where macOS's own libraries live: anything else would be missing on a player's Mac.
MAC_SYSTEM = ("/usr/lib/", "/System/Library/")


def stage_mac(program: Path, data: Path, out: Path):
    archs = subprocess.run(["lipo", "-archs", str(program)], capture_output=True, text=True,
                           check=True).stdout.split()
    if not {"arm64", "x86_64"} <= set(archs):
        die(f"{program.name} holds {' '.join(archs)}: a universal build needs arm64 and x86_64 "
            "(CMAKE_OSX_ARCHITECTURES)")
    libs = subprocess.run(["otool", "-L", str(program)], capture_output=True, text=True,
                          check=True).stdout.splitlines()
    for line in libs:
        # A universal program prints a "<path> (architecture ...):" header per architecture.
        if line.rstrip().endswith(":"):
            continue
        lib = line.strip().split(" (")[0]
        if lib and not lib.startswith(MAC_SYSTEM):
            die(f"{program.name} links {lib}, which a player's Mac doesn't have")
    app = out / "Templar.app" / "Contents"
    (app / "MacOS").mkdir(parents=True)
    (app / "Resources").mkdir()
    shutil.copy2(program, app / "MacOS" / "templar")
    shutil.copy2(data, app / "Resources" / data.name)
    shutil.copy2(ROOT / "packaging" / "macos" / "templar.icns", app / "Resources" / "templar.icns")
    version = re.search(r"project\(\w+ VERSION ([0-9.]+)", (ROOT / "CMakeLists.txt").read_text()).group(1)
    plist = (ROOT / "packaging" / "macos" / "Info.plist").read_text().replace("@VERSION@", version)
    (app / "Info.plist").write_text(plist)
    subprocess.run(["codesign", "--force", "--deep", "--sign", "-", str(out / "Templar.app")], check=True)
    print(f"staged {out}: Templar.app ({' '.join(archs)}, version {version})")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--system", required=True, choices=("linux-x64", "windows-x64", "macos-universal"))
    ap.add_argument("--build", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--dll-dir", type=Path, help="Windows: where the MinGW DLLs are (default: gcc's folder)")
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
    if a.system.startswith("macos"):
        stage_mac(program, data, a.out)
        return
    shutil.copy2(program, a.out / program.name)
    shutil.copy2(data, a.out / data.name)

    shipped = []
    if windows:
        for path in windows_deps(program, a.dll_dir or default_dll_dir()):
            shutil.copy2(path, a.out / path.name)
            shipped.append(path.name)
        problems = windows_dlls.check(a.out)
        if problems:
            die("; ".join(problems))
    else:
        direct = needed(program)
        for name, path in ldd(program):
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
