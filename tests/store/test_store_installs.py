#!/usr/bin/env python3
"""Store install checks (no game data): finding the Steam release and importing from it.

Builds a fake Steam folder in a temporary directory: a second library named in
steamapps/libraryfolders.vdf, appmanifest_3066890.acf (Crusader: No Remorse on
Steam) and an install folder holding only a CD image named GAME.BIN, the way the
Steam release names it. The image is a tiny ISO 9660 file system made here, in
raw 2352-byte sectors, with a stand-in usecode/eusecode.flx. Then:

  templar --find-game            lists the Steam install
  templar --prepare --game=auto  picks it, reads the image and gets as far as
                                 checking the usecode file (which is not a real one)

A GOG install in a folder of the player's choosing (D:\\GogSSD\\Crusader No Remorse,
with goggame-1207658933.info and GAME.GOG) is found by looking one folder deep
on each drive ($TEMPLAR_SEARCH_ROOTS stands in for the drives). A GAME.GOG put
straight into <data>/game is read on launch, and kept, with a message that
says what's wrong with it.

  python tests/store/test_store_installs.py [path/to/templar]
"""

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SECTOR = 2048


def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def dir_record(name, extent, size, is_dir):
    rec = bytearray(33 + len(name) + (1 - len(name) % 2))
    rec[0] = len(rec)
    rec[2:10] = both32(extent)
    rec[10:18] = both32(size)
    rec[25] = 2 if is_dir else 0
    rec[28:32] = both16(1)
    rec[32] = len(name)
    rec[33:33 + len(name)] = name
    return bytes(rec)


def make_iso(files):
    """files: {"DIR/NAME.EXT": bytes}, one level of folders. Returns 2048-byte sectors."""
    dirs = sorted({p.split("/")[0] for p in files})
    root_lba = 18
    dir_lba = {d: 19 + i for i, d in enumerate(dirs)}
    next_lba = 19 + len(dirs)
    file_lba = {}
    for p in sorted(files):
        file_lba[p] = next_lba
        next_lba += max(1, (len(files[p]) + SECTOR - 1) // SECTOR)
    sectors = [bytes(SECTOR)] * next_lba

    def directory(self_lba, parent_lba, entries):
        data = dir_record(b"\x00", self_lba, SECTOR, True) + dir_record(b"\x01", parent_lba, SECTOR, True)
        for e in entries:
            data += e
        return data.ljust(SECTOR, b"\x00")

    sectors[root_lba] = directory(root_lba, root_lba,
                                  [dir_record(d.encode(), dir_lba[d], SECTOR, True) for d in dirs])
    for d in dirs:
        entries = [dir_record((p.split("/")[1] + ";1").encode(), file_lba[p], len(files[p]), False)
                   for p in sorted(files) if p.startswith(d + "/")]
        sectors[dir_lba[d]] = directory(dir_lba[d], root_lba, entries)
    for p, data in files.items():
        for i in range(0, max(1, len(data)), SECTOR):
            sectors[file_lba[p] + i // SECTOR] = data[i:i + SECTOR].ljust(SECTOR, b"\x00")

    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[80:88] = both32(next_lba)
    pvd[128:132] = both16(SECTOR)
    pvd[156:156 + 34] = dir_record(b"\x00", root_lba, SECTOR, True)
    sectors[16] = bytes(pvd)
    term = bytearray(SECTOR)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1
    sectors[17] = bytes(term)
    return sectors


def raw_bin(sectors):
    """Mode 1 raw sectors: sync, header, data, EDC/ECC space (left zero)."""
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    out = bytearray()
    for lba, data in enumerate(sectors):
        m, s, f = (lba + 150) // 4500, (lba + 150) // 75 % 60, (lba + 150) % 75
        hdr = bytes(int(str(v), 16) for v in (m, s, f)) + b"\x01"
        out += sync + hdr + data + bytes(288)
    return bytes(out)


def find_exe(arg):
    if arg:
        return Path(arg)
    for name in ("templar.exe", "templar"):
        for d in ("build", "build-release", "build-debug"):
            p = ROOT / d / name
            if p.exists():
                return p
    sys.exit("templar executable not found; build it or pass its path")


def main():
    exe = find_exe(sys.argv[1] if len(sys.argv) > 1 else None)
    ok = True
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        steam = tmp / "Steam"
        lib = tmp / "Second Library"
        (steam / "steamapps").mkdir(parents=True)
        (lib / "steamapps" / "common").mkdir(parents=True)
        lib_vdf = str(lib).replace("\\", "\\\\")
        (steam / "steamapps" / "libraryfolders.vdf").write_text(
            '"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"%s"\n\t\t"apps"\n\t\t{\n\t\t}\n\t}\n'
            '\t"1"\n\t{\n\t\t"path"\t\t"%s"\n\t\t"apps"\n\t\t{\n\t\t\t"3066890"\t\t"1"\n\t\t}\n\t}\n}\n'
            % (str(steam).replace("\\", "\\\\"), lib_vdf))
        (lib / "steamapps" / "appmanifest_3066890.acf").write_text(
            '"AppState"\n{\n\t"appid"\t\t"3066890"\n\t"name"\t\t"Crusader: No Remorse"\n'
            '\t"installdir"\t\t"Crusader No Remorse"\n}\n')
        install = lib / "steamapps" / "common" / "Crusader No Remorse"
        (install / "DOSBOX" / "data").mkdir(parents=True)
        iso = make_iso({"USECODE/EUSECODE.FLX": b"not a real usecode file\n" * 300,
                        "STATIC/FIXED.DAT": b"\x00" * 100})
        (install / "DOSBOX" / "data" / "GAME.BIN").write_bytes(raw_bin(iso))

        env = dict(os.environ)
        env.pop("RECOMPLAUNCHER", None)
        env.pop("TEMPLAR_NO_STORE_SEARCH", None)
        env["TEMPLAR_STEAM_DIR"] = str(steam)
        env["HOME"] = str(tmp)  # no GOG Games folder there
        env["ProgramFiles(x86)"] = str(tmp)  # nor GOG Galaxy's default folder

        def run(args):
            return subprocess.run([str(exe), *args], capture_output=True, text=True, timeout=120, env=env)

        r = run(["--find-game"])
        lines = r.stdout.strip().splitlines()
        want = f"found Steam {install}"
        good = r.returncode == 0 and lines and Path(lines[0][len("found Steam "):]).resolve() == install.resolve()
        print(f"--find-game: exit {r.returncode}: {lines[0] if lines else '(nothing)'}" + ("" if good else f" (want {want})"))
        ok &= bool(good)

        data = tmp / "data"
        r = run(["--prepare", "--game=auto", f"--data={data}"])
        out = r.stdout
        last = (out.strip().splitlines() or [""])[-1]
        good = ("found Steam" in out and "reading the CD image" in out and "GAME.BIN" in out
                and "isn't one Templar knows (usecode/eusecode.flx" in last and r.returncode == 5)
        print(f"--prepare --game=auto: exit {r.returncode}, last line: {last}")
        ok &= good

        # A GOG install outside GOG's default folders, not in the registry.
        drive = tmp / "drive"
        gog = drive / "GogSSD" / "Crusader No Remorse"
        gog.mkdir(parents=True)
        (gog / "goggame-1207658933.info").write_text('{"gameId": "1207658933", "name": "Crusader No Remorse"}\n')
        (gog / "GAME.gog").write_bytes(b"".join(iso))
        (drive / "Other Games" / "Crusader No Remorse").mkdir(parents=True)  # no GOG files: not listed
        env["TEMPLAR_SEARCH_ROOTS"] = str(drive)
        r = run(["--find-game"])
        found = [Path(l[len("found GOG "):]).resolve() for l in r.stdout.splitlines() if l.startswith("found GOG ")]
        good = r.returncode == 0 and found == [gog.resolve()]
        print(f"--find-game, GOG install on another drive: exit {r.returncode}, {found} (want [{gog}])")
        ok &= good
        del env["TEMPLAR_SEARCH_ROOTS"]

        # GAME.GOG dropped into <data>/game: read at launch, kept, and a clear message.
        data2 = tmp / "data2"
        (data2 / "game").mkdir(parents=True)
        (data2 / "game" / "GAME.GOG").write_bytes(b"".join(iso))
        env["TEMPLAR_NO_STORE_SEARCH"] = "1"
        r = run(["--headless", "--mute", f"--data={data2}"])
        del env["TEMPLAR_NO_STORE_SEARCH"]
        err = r.stderr.strip().splitlines()
        good = (r.returncode == 3 and "Setting up the game from GAME.GOG" in r.stdout
                and any("Could not set up the game from GAME.GOG" in l for l in err)
                and any("isn't one Templar knows" in l for l in err)
                and (data2 / "game" / "GAME.GOG").exists())
        print(f"launch with GAME.GOG in the game folder: exit {r.returncode} (want 3): {' / '.join(err[-2:])}")
        ok &= good

        env["TEMPLAR_STEAM_DIR"] = str(tmp / "no-steam-here")
        r = run(["--find-game"])
        print(f"--find-game with no install: exit {r.returncode} (want 3)")
        ok &= r.returncode == 3
        r = run(["--prepare", "--game=auto", f"--data={data}"])
        print(f"--prepare --game=auto with no install: exit {r.returncode} (want 4)")
        ok &= r.returncode == 4
    print("store installs: " + ("ok" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
