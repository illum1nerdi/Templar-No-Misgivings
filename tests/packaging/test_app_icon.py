#!/usr/bin/env python3
"""The Windows program icon: packaging/windows/templar.ico is what scripts/app_icon.py makes
from packaging/linux/templar.svg, its frames decode, and (given an exe) templar.exe carries it.

  python tests/packaging/test_app_icon.py               # offline checks
  python tests/packaging/test_app_icon.py build/templar.exe
"""

import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import app_icon  # noqa: E402

RT_ICON, RT_GROUP_ICON = 3, 14


def fail(msg):
    sys.exit(f"FAIL {msg}")


def frames(ico):
    reserved, kind, count = struct.unpack_from("<HHH", ico)
    if (reserved, kind) != (0, 1):
        fail("templar.ico has no icon header")
    out = {}
    for i in range(count):
        w, h, _, _, planes, bpp, size, off = struct.unpack_from("<BBBBHHII", ico, 6 + 16 * i)
        out[w or 256] = (bpp, ico[off:off + size])
    return out


def png_pixels(blob):
    """RGBA rows of an 8-bit RGBA, non-interlaced PNG with filter 0 (what app_icon.py writes)."""
    pos, idat, size = 8, b"", None
    while pos < len(blob):
        n, tag = struct.unpack_from(">I4s", blob, pos)
        data = blob[pos + 8:pos + 8 + n]
        if tag == b"IHDR":
            size = struct.unpack_from(">II", data)
        elif tag == b"IDAT":
            idat += data
        pos += 12 + n
    w, h = size
    raw = zlib.decompress(idat)
    return [raw[y * (w * 4 + 1) + 1:(y + 1) * (w * 4 + 1)] for y in range(h)]


def check_ico():
    view, shapes = app_icon.load_svg()
    if len(shapes) != 3:
        fail(f"templar.svg: expected a rounded field and two T paths, found {len(shapes)} shapes")
    want = app_icon.build_ico(view, shapes)
    have = app_icon.ICO.read_bytes()
    if have != want:
        fail("packaging/windows/templar.ico is stale: run python scripts/app_icon.py")
    fr = frames(have)
    if sorted(fr) != sorted(app_icon.SIZES):
        fail(f"icon sizes {sorted(fr)}, expected {sorted(app_icon.SIZES)}")
    # The 256 px frame: transparent corner, dark field, red stem, bright visor stripe.
    rows = png_pixels(fr[256][1])
    def px(x, y):
        return tuple(rows[y][x * 4:x * 4 + 4])
    checks = {
        "corner is transparent": px(0, 0)[3] == 0,
        "field is dark red": px(128, 20) == (0x14, 0x06, 0x06, 255),
        "stem is red": px(128, 180) == (0xB0, 0x1C, 0x14, 255),
        "visor stripe is bright": px(128, stripe_y(view)) == (0xFF, 0x5A, 0x3C, 255),
    }
    for name, ok in checks.items():
        if not ok:
            fail(f"256 px frame: {name}")
    # A BMP frame: 32-bit, double-height header, alpha present.
    bpp, bmp = fr[32]
    w, h2, planes, bits = struct.unpack_from("<iiHH", bmp, 4)
    if (bpp, w, h2, bits) != (32, 32, 64, 32):
        fail(f"32 px frame header {(bpp, w, h2, bits)}")
    print(f"ok templar.ico: {len(fr)} sizes, current with templar.svg")


def stripe_y(view):
    # Middle of the visor stripe (SVG y 37-41) in 256 px frame rows.
    vx, vy, vw, vh = view
    return int((39 - vy) * 256 / vh)


def check_exe(exe):
    """templar.exe has an RT_GROUP_ICON and RT_ICON resources in its .rsrc section."""
    pe = Path(exe).read_bytes()
    off = struct.unpack_from("<I", pe, 0x3C)[0]
    if pe[off:off + 4] != b"PE\0\0":
        fail(f"{exe} is not a PE file")
    nsec, = struct.unpack_from("<H", pe, off + 6)
    opt_size, = struct.unpack_from("<H", pe, off + 20)
    sec = off + 24 + opt_size
    for i in range(nsec):
        name, vsize, vaddr, rsize, raddr = struct.unpack_from("<8sIIII", pe, sec + 40 * i)
        if name.rstrip(b"\0") == b".rsrc":
            break
    else:
        fail(f"{exe} has no .rsrc section (no icon)")
    named, ids = struct.unpack_from("<HH", pe, raddr + 12)
    types = set()
    for j in range(named + ids):
        rid, _ = struct.unpack_from("<II", pe, raddr + 16 + 8 * j)
        if not rid & 0x80000000:
            types.add(rid)
    if not {RT_ICON, RT_GROUP_ICON} <= types:
        fail(f"{exe} resources {sorted(types)} lack the icon (want {RT_ICON} and {RT_GROUP_ICON})")
    print(f"ok {exe} carries the program icon")


def main():
    check_ico()
    if len(sys.argv) > 1:
        check_exe(sys.argv[1])


if __name__ == "__main__":
    main()
