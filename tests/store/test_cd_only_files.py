#!/usr/bin/env python3
"""Files the store installs leave on the CD image: the credits.

GOG's install folder has no static/credits.dat, cred.dat or cred.pal; the DOS
game reads them from the CD (GOG's GAME.GOG). This builds a fake GOG folder
from a real game folder minus those files, with a CD image that holds stand-in
credits files made here (no game data in them), then checks:

  templar --prepare --game=<folder>   copies the missing files out of the image,
                                      and nothing the folder already has
  templar --game-dir=<folder>         Credits on the main menu copies them into
                                      <data>/cache/cd and plays them

Needs the game: python tests/store/test_cd_only_files.py <templar> <game folder>
(tests/run_tests.py runs it with the game folder it uses).
"""

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_store_installs import make_iso  # noqa: E402

CD_ONLY = ("credits.dat", "cred.dat", "cred.pal")


def stand_in_bmp():
    """A 640x480 8-bit BMP: a grey ramp, made here."""
    w, h = 640, 480
    pal = b"".join(bytes((i, i, i, 0)) for i in range(256))
    pixels = b"".join(bytes((x // 3) & 0xff for x in range(w)) for _ in range(h))
    off = 14 + 40 + len(pal)
    return (b"BM" + struct.pack("<IHHI", off + len(pixels), 0, 0, off)
            + struct.pack("<IiiHHIIiiII", 40, w, h, 1, 8, 0, len(pixels), 2835, 2835, 256, 0)
            + pal + pixels)


def stand_in_credits():
    text = b"!\xb4\x00^"
    for line in (b"@TEST CREDITS", b"$A NAME", b"**&!\xb4", b"@MORE", b"$ANOTHER NAME", b"**&#"):
        text += line + b"\x00"
    return text


def link_tree(src, dst):
    """dst mirrors src with symlinks (copied on Windows), leaving out the CD-only files."""
    for p in src.rglob("*"):
        rel = p.relative_to(src)
        if p.is_dir() or p.name.lower() in CD_ONLY:
            continue
        out = dst / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        try:
            out.symlink_to(p.resolve())
        except OSError:
            out.write_bytes(p.read_bytes())


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    exe, game = Path(sys.argv[1]), Path(sys.argv[2])
    ok = True
    env = dict(os.environ)
    env.pop("RECOMPLAUNCHER", None)
    env["TEMPLAR_NO_STORE_SEARCH"] = "1"
    credits, bmp, pal = stand_in_credits(), stand_in_bmp(), bytes(range(256)) * 3
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        gog = tmp / "Crusader No Remorse"
        link_tree(game, gog)
        fixed = next(p for p in gog.rglob("*") if p.name.lower() == "fixed.dat")
        iso = make_iso({"STATIC/CREDITS.DAT": credits, "STATIC/CRED.DAT": bmp, "STATIC/CRED.PAL": pal,
                        "STATIC/FIXED.DAT": b"not the installed one"})
        (gog / "GAME.gog").write_bytes(b"".join(iso))

        data = tmp / "data"
        r = subprocess.run([str(exe), "--prepare", f"--game={gog}", f"--data={data}"],
                           capture_output=True, text=True, timeout=600, env=env)
        static = data / "game" / "static"
        good = (r.returncode == 0 and "found only on the CD image" in r.stdout
                and (static / "credits.dat").read_bytes() == credits
                and (static / "cred.dat").read_bytes() == bmp
                and (static / "cred.pal").read_bytes() == pal
                and (static / "fixed.dat").stat().st_size == fixed.stat().st_size)
        last = (r.stdout.strip().splitlines() or [""])[-1]
        print(f"prepare from a GOG folder with GAME.GOG: exit {r.returncode}, {last}" + ("" if good else " (FAIL)"))
        ok &= good

        # Played straight from the folder: copied on first use.
        script = tmp / "credits.txt"
        script.write_text("f100 pad press b\nf200 pad press b\nf300 pad press b\nf400 pad press b\n"
                          "f1100 pad press down\n+5 pad press down\n+5 pad press down\n+5 pad press down\n"
                          "+10 pad press a\n+60 screenshot credits.png\n+5 quit\n")
        data2, shots = tmp / "data2", tmp / "shots"
        r = subprocess.run([str(exe), f"--data={data2}", f"--game-dir={gog}", "--headless", "--mute",
                            "--virtual-time", f"--play-input={script}", f"--screenshot-dir={shots}"],
                           capture_output=True, text=True, timeout=600, env=env)
        cache = data2 / "cache" / "cd" / "static"
        good = (r.returncode == 0 and (shots / "credits.png").exists()
                and all((cache / n).exists() for n in CD_ONLY) and not (cache / "fixed.dat").exists())
        print(f"Credits from a GOG folder with GAME.GOG: exit {r.returncode}, "
              f"cache {sorted(p.name for p in cache.iterdir()) if cache.exists() else 'missing'}"
              + ("" if good else " (FAIL)\n" + r.stderr[-2000:]))
        ok &= good
    print("CD-only files: " + ("ok" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
