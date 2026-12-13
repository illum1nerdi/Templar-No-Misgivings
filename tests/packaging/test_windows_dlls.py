#!/usr/bin/env python3
"""Offline checks for scripts/windows_dlls.py and the Windows DLL collection in scripts/stage_release.py.

Builds tiny PE files with chosen import tables (no compiler needed), then checks that a folder missing
a DLL that only another DLL imports (zlib under libpng, the bug that shipped templar.exe alone) fails,
and that stage_release collects the whole chain. Runs anywhere: python3 tests/packaging/test_windows_dlls.py
"""

import struct
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import stage_release  # noqa: E402
import windows_dlls  # noqa: E402


def make_pe(path: Path, imports: list[str], delay: list[str] = (), pe32: bool = False):
    """A minimal PE (headers + one section) whose import and delay-import tables name these DLLs."""
    sect_rva, sect_raw = 0x1000, 0x200
    body = bytearray()

    def table(names, size, name_at):
        descs = len(body)
        body.extend(bytes(size * (len(names) + 1)))
        for i, n in enumerate(names):
            name_rva = sect_rva + len(body)
            body.extend(n.encode() + b"\0")
            struct.pack_into("<I", body, descs + i * size + name_at, name_rva)
        return sect_rva + descs, size * (len(names) + 1)

    imp = table(imports, 20, 12)
    dly = table(list(delay), 32, 4) if delay else (0, 0)
    body.extend(bytes(-len(body) % 0x200))

    optsize = (96 if pe32 else 112) + 16 * 8
    h = bytearray(sect_raw)
    h[0:2] = b"MZ"
    struct.pack_into("<I", h, 0x3C, 0x40)
    h[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", h, 0x44, 0x14C if pe32 else 0x8664, 1, 0, 0, 0, optsize, 0x22)
    opt = 0x58
    struct.pack_into("<H", h, opt, 0x10B if pe32 else 0x20B)
    dirs = opt + (96 if pe32 else 112)
    struct.pack_into("<I", h, dirs - 4, 16)
    struct.pack_into("<II", h, dirs + 8, *imp)
    struct.pack_into("<II", h, dirs + 8 * 13, *dly)
    s = opt + optsize
    h[s:s + 8] = b".idata\0\0"
    struct.pack_into("<IIII", h, s + 8, len(body), sect_rva, len(body), sect_raw)
    path.write_bytes(bytes(h) + bytes(body))


def main():
    fails = []

    def expect(cond, what):
        print(("ok   " if cond else "FAIL ") + what)
        if not cond:
            fails.append(what)

    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        mingw = t / "mingw64-bin"
        mingw.mkdir()
        make_pe(mingw / "SDL3.dll", ["KERNEL32.dll", "api-ms-win-crt-runtime-l1-1-0.dll"])
        make_pe(mingw / "libpng16-16.dll", ["libz-1.dll", "msvcrt.dll"])
        make_pe(mingw / "libz-1.dll", ["KERNEL32.dll"], pe32=True)
        make_pe(mingw / "libwinpthread-1.dll", ["KERNEL32.dll"])
        make_pe(mingw / "unused.dll", ["KERNEL32.dll"])
        exe = t / "build" / "templar.exe"
        exe.parent.mkdir()
        make_pe(exe, ["SDL3.dll", "libpng16-16.dll", "kernel32.dll"], delay=["libwinpthread-1.dll"])
        (t / "build" / "ultima8.dat").write_bytes(b"dat")

        expect(windows_dlls.pe_imports(exe) == ["SDL3.dll", "libpng16-16.dll", "kernel32.dll",
                                                "libwinpthread-1.dll"], "reads import and delay-import tables")
        expect(windows_dlls.pe_imports(mingw / "libz-1.dll") == ["KERNEL32.dll"], "reads PE32 (32-bit) files")

        system = set(windows_dlls.KNOWN_SYSTEM)
        alone = t / "alone"
        alone.mkdir()
        (alone / "templar.exe").write_bytes(exe.read_bytes())
        problems = windows_dlls.check(alone, system)
        expect(len(problems) == 3 and "SDL3.dll" in problems[0], "templar.exe alone fails the check (3 DLLs missing)")

        deps = [p.name for p in stage_release.windows_deps(exe, mingw)]
        expect(sorted(deps) == sorted(["SDL3.dll", "libpng16-16.dll", "libz-1.dll", "libwinpthread-1.dll"]),
               f"stage_release collects the whole chain, zlib included, and nothing else: {deps}")

        for d in deps:
            if d != "libz-1.dll":
                (alone / d).write_bytes((mingw / d).read_bytes())
        problems = windows_dlls.check(alone, system)
        expect(problems == ["libpng16-16.dll needs libz-1.dll, which is neither in %s nor part of Windows" % alone],
               "a DLL only another DLL needs (zlib) is caught")
        (alone / "libz-1.dll").write_bytes((mingw / "libz-1.dll").read_bytes())
        expect(windows_dlls.check(alone, system) == [], "the complete folder passes")

        broken = t / "broken-mingw"
        broken.mkdir()
        (broken / "SDL3.dll").write_bytes((mingw / "SDL3.dll").read_bytes())
        try:
            stage_release.windows_deps(exe, broken)
            expect(False, "a DLL found nowhere stops staging")
        except SystemExit as e:
            expect("libpng16-16.dll" in str(e), "a DLL found nowhere stops staging")

    if fails:
        sys.exit(f"{len(fails)} failed")
    print("all passed")


if __name__ == "__main__":
    main()
