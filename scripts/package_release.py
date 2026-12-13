#!/usr/bin/env python3
"""Pack a finished build into release files that RecompLauncher installs cleanly.

    python3 scripts/package_release.py --version 1.2.0 --system windows-x64 --build build/win --out dist
    python3 scripts/package_release.py --version 1.2.0 --system linux-x64 --build build/AppDir --out dist [--appimage]
    python3 scripts/package_release.py --version 1.2.0 --system macos-universal --build build/mac --out dist
    python3 scripts/package_release.py --version 1.2.0 --system android-arm64 --apk app-release.apk --out dist

What it guarantees (docs/RECOMPLAUNCHER.md has the reasons):
- every file is named Templar-No-Misgivings-v<version>-<system>.<ext>, so the launcher picks the
  file for the player's PC from the system and processor words;
- recomplauncher.json from the repo root is at the top of every zip and tarball, next to the
  program, and at the AppDir root of the AppImage (an APK carries none: the launcher reads the PC
  release's file for Android too);
- Windows and macOS are zips, Linux is a .tar.xz and, with --appimage, an AppImage of the same
  folder; Android is the signed .apk itself, never zipped.

Standard library only, so it runs the same on Windows, Linux and macOS runners.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

NAME = "Templar-No-Misgivings"
ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "recomplauncher.json"

# Program each system's build must have at its top (what recomplauncher.json's start.program names).
PROGRAMS = {
    "windows": "templar.exe",
    "linux": "templar",
    "macos": "Templar.app",
}
SYSTEMS = ("windows-x64", "windows-arm64", "linux-x64", "linux-arm64", "macos-x64", "macos-arm64",
           "macos-universal", "android-arm64", "android-universal")
# Words the launcher refuses to take for the game: a build must not ship files named like these.
EXTRAS = ("debug", "symbols", "pdb", "source")


def die(msg):
    sys.exit(f"package_release: {msg}")


def check_build(build: Path, system: str):
    if not build.is_dir():
        die(f"{build} is not a folder")
    os_name = system.split("-")[0]
    program = PROGRAMS[os_name]
    if not (build / program).exists():
        die(f"{build} has no {program} at its top: recomplauncher.json starts that program")
    for p in build.rglob("*"):
        low = p.name.lower()
        # A signed Mac bundle's _CodeSignature/CodeResources isn't a source file.
        if p.is_file() and p.parent.name != "_CodeSignature" and any(w in low for w in EXTRAS):
            die(f"{p.relative_to(build)} looks like a debug/symbols/source file; ship those as their own "
                f"release asset named {NAME}-v<version>-symbols-<system>.zip, not inside the game")
    if (build / "recompdata").exists():
        die("the build has a recompdata folder: that is the launcher's per-player data folder, never ship it")


def zip_folder(build: Path, dest: Path):
    with zipfile.ZipFile(dest, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(build.rglob("*")):
            rel = p.relative_to(build).as_posix()
            if rel == "recomplauncher.json":
                continue
            if p.is_symlink():
                # Keep links (a .app's Versions/Current) as links.
                info = zipfile.ZipInfo(rel)
                info.external_attr = (0o120777 << 16)
                z.writestr(info, os.readlink(p))
            elif p.is_file():
                z.write(p, rel)
        z.write(MANIFEST, "recomplauncher.json")


def tar_folder(build: Path, dest: Path):
    with tarfile.open(dest, "w:xz") as t:
        for p in sorted(build.iterdir()):
            if p.name == "recomplauncher.json":
                continue
            t.add(p, p.name)
        t.add(MANIFEST, "recomplauncher.json")


def appimage(build: Path, dest: Path, arch: str):
    tool = shutil.which("appimagetool")
    if not tool:
        die("--appimage needs appimagetool on PATH")
    if not (build / "AppRun").exists():
        die(f"{build} has no AppRun: --appimage needs an AppDir")
    shutil.copy2(MANIFEST, build / "recomplauncher.json")
    env = dict(os.environ, ARCH={"x64": "x86_64", "arm64": "aarch64"}[arch])
    subprocess.run([tool, str(build), str(dest)], check=True, env=env)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", required=True, help="release version without the v, e.g. 1.2.0")
    ap.add_argument("--system", required=True, choices=SYSTEMS)
    ap.add_argument("--build", type=Path, help="the finished build folder (PC systems)")
    ap.add_argument("--apk", type=Path, help="the signed release APK (Android)")
    ap.add_argument("--appimage", action="store_true", help="Linux: also pack the folder as an AppImage")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()

    if a.version.startswith("v"):
        die("give --version without the leading v")
    if not MANIFEST.is_file():
        die(f"{MANIFEST} is missing")
    a.out.mkdir(parents=True, exist_ok=True)
    base = f"{NAME}-v{a.version}-{a.system}"
    os_name, arch = a.system.split("-")
    made = []

    if os_name == "android":
        if not a.apk or not a.apk.is_file():
            die("Android needs --apk <signed release apk>")
        if "debug" in a.apk.name.lower():
            die("that looks like a debug-signed APK; RecompLauncher wants one signed with the release key")
        dest = a.out / f"{base}.apk"
        shutil.copy2(a.apk, dest)
        made.append(dest)
    else:
        if not a.build:
            die("PC systems need --build <folder>")
        check_build(a.build, a.system)
        if os_name == "linux":
            dest = a.out / f"{base}.tar.xz"
            tar_folder(a.build, dest)
            made.append(dest)
            if a.appimage:
                # Same base name; the AppImage arch word follows the AppImage convention.
                img = a.out / f"{NAME}-v{a.version}-linux-{ {'x64': 'x86_64', 'arm64': 'aarch64'}[arch] }.AppImage"
                appimage(a.build, img, arch)
                made.append(img)
        else:
            dest = a.out / f"{base}.zip"
            zip_folder(a.build, dest)
            made.append(dest)

    for m in made:
        print(m)


if __name__ == "__main__":
    main()
