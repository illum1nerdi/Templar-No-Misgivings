#!/usr/bin/env python3
"""Find the DLLs a Windows program needs, and check that a folder ships all of them.

    python scripts/windows_dlls.py check stage            # fails on any DLL that is neither shipped nor Windows' own
    python scripts/windows_dlls.py list build/templar.exe # the DLLs it imports, one per line

The imports are read from the PE files themselves (import and delay-import tables), following every
shipped DLL in turn, so a DLL that only another DLL needs (zlib under libpng and FreeType) counts too.
A DLL counts as Windows' own when its name starts with api-ms-win- or ext-ms-, or, on Windows, when
it is in %SystemRoot%\\System32; elsewhere a built-in list of common system DLLs stands in for that.
scripts/stage_release.py uses the same reader to collect MinGW's DLLs.

Standard library only.
"""

import argparse
import os
import struct
import sys
from pathlib import Path

# Used off Windows (for the offline test) and as a floor on Windows.
KNOWN_SYSTEM = {
    "kernel32.dll", "kernelbase.dll", "ntdll.dll", "user32.dll", "gdi32.dll", "gdi32full.dll", "advapi32.dll",
    "shell32.dll", "shlwapi.dll", "ole32.dll", "oleaut32.dll", "combase.dll", "msvcrt.dll", "ucrtbase.dll",
    "ws2_32.dll", "winmm.dll", "imm32.dll", "version.dll", "setupapi.dll", "cfgmgr32.dll", "hid.dll",
    "dinput8.dll", "xinput1_4.dll", "dxgi.dll", "d3d11.dll", "d3d12.dll", "opengl32.dll", "dwmapi.dll",
    "uxtheme.dll", "comdlg32.dll", "comctl32.dll", "crypt32.dll", "bcrypt.dll", "rpcrt4.dll", "sechost.dll",
    "powrprof.dll", "dbghelp.dll", "winhttp.dll", "secur32.dll", "userenv.dll", "mfplat.dll", "mfreadwrite.dll",
    "avrt.dll", "propsys.dll", "dsound.dll", "msimg32.dll", "usp10.dll", "iphlpapi.dll", "psapi.dll",
}


def pe_imports(path: Path) -> list[str]:
    """Names of the DLLs a PE file imports (normal and delay-loaded), as written in the file."""
    b = Path(path).read_bytes()
    if b[:2] != b"MZ":
        raise ValueError(f"{path}: not a PE file")
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    if b[pe:pe + 4] != b"PE\0\0":
        raise ValueError(f"{path}: not a PE file")
    nsect, = struct.unpack_from("<H", b, pe + 6)
    optsize, = struct.unpack_from("<H", b, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from("<H", b, opt)
    dirs = opt + (112 if magic == 0x20B else 96)
    ndirs, = struct.unpack_from("<I", b, dirs - 4)
    sections = []
    for i in range(nsect):
        s = opt + optsize + 40 * i
        vsize, va, rawsize, raw = struct.unpack_from("<IIII", b, s + 8)
        sections.append((va, max(vsize, rawsize), raw))

    def off(rva):
        for va, size, raw in sections:
            if va <= rva < va + size:
                return raw + rva - va
        raise ValueError(f"{path}: RVA {rva:#x} outside every section")

    def cstr(rva):
        o = off(rva)
        return b[o:b.index(b"\0", o)].decode("ascii", "replace")

    names = []
    # (directory index, descriptor size, offset of the name RVA in a descriptor)
    for index, size, name_at in ((1, 20, 12), (13, 32, 4)):
        if index >= ndirs:
            continue
        rva, dsize = struct.unpack_from("<II", b, dirs + 8 * index)
        if not rva or not dsize:
            continue
        o = off(rva)
        while True:
            desc = b[o:o + size]
            if len(desc) < size or not any(desc):
                break
            names.append(cstr(struct.unpack_from("<I", desc, name_at)[0]))
            o += size
    return names


def system_dlls() -> set[str]:
    names = set(KNOWN_SYSTEM)
    if os.name == "nt":
        sys32 = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32"
        names |= {p.name.lower() for p in sys32.glob("*.dll")}
    return names


def is_system(name: str, system: set[str]) -> bool:
    n = name.lower()
    return n.startswith(("api-ms-win-", "ext-ms-")) or n in system


def check(folder: Path, system: set[str] | None = None) -> list[str]:
    """Problems with a folder's PE files: each DLL that is imported but neither shipped nor Windows' own."""
    system = system_dlls() if system is None else system
    shipped = {p.name.lower(): p for p in folder.iterdir() if p.suffix.lower() in (".exe", ".dll")}
    problems = []
    for name, path in sorted(shipped.items()):
        for dll in pe_imports(path):
            if dll.lower() not in shipped and not is_system(dll, system):
                problems.append(f"{path.name} needs {dll}, which is neither in {folder} nor part of Windows")
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("folder", type=Path)
    l = sub.add_parser("list")
    l.add_argument("file", type=Path)
    a = ap.parse_args()
    if a.cmd == "list":
        print("\n".join(pe_imports(a.file)))
        return
    if not any(a.folder.glob("*.exe")):
        sys.exit(f"windows_dlls: no .exe in {a.folder}")
    problems = check(a.folder)
    for p in problems:
        print(f"::error::{p}" if os.environ.get("GITHUB_ACTIONS") else p)
    if problems:
        sys.exit(1)
    n = sum(1 for _ in a.folder.glob("*.dll"))
    print(f"windows_dlls: {a.folder} ships every DLL it needs ({n} bundled)")


if __name__ == "__main__":
    main()
