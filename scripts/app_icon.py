#!/usr/bin/env python3
"""Program icons: Windows templar.ico and macOS templar.icns, drawn from packaging/linux/templar.svg.

The SVG holds the same red visor-shaped "T" as the Android launcher icon. This script reads its
rounded rectangle and straight-line paths (M/L/Z only), rasterises them with antialiasing (16
sample rows per pixel, exact coverage across each row) and writes a multi-size .ico: 32-bit BMP
frames for 16-128 px and a PNG frame for 256 px, and a macOS .icns of PNG frames for 16-1024 px
(Retina sizes included). Standard library only, so the output is the same
on every machine, and tests/packaging/test_app_icon.py checks that the committed file is current.

  python scripts/app_icon.py              # rewrite templar.ico and templar.icns
  python scripts/app_icon.py --out x.ico  # write the .ico somewhere else (--icns-out for the .icns)
"""

import argparse
import re
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SVG = ROOT / "packaging" / "linux" / "templar.svg"
ICO = ROOT / "packaging" / "windows" / "templar.ico"
ICNS = ROOT / "packaging" / "macos" / "templar.icns"
# .icns PNG element types and their pixel sizes (ic11-ic14 are the Retina "@2x" ones).
ICNS_TYPES = (("icp4", 16), ("icp5", 32), ("icp6", 64), ("ic07", 128), ("ic08", 256), ("ic09", 512),
              ("ic10", 1024), ("ic11", 32), ("ic12", 64), ("ic13", 256), ("ic14", 512))
SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
ROWS = 16  # sample rows per pixel


def _attrs(tag):
    return dict(re.findall(r'([\w:-]+)="([^"]*)"', tag))


def _colour(hexstr):
    h = hexstr.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def load_svg(path=SVG):
    """Returns (viewBox (x, y, w, h), [shape]) with shapes bottom to top.
    A shape is ("rect", colour, (x, y, w, h, r)) or ("poly", colour, [(x, y), ...])."""
    text = path.read_text(encoding="utf-8")
    svg = _attrs(re.search(r"<svg\b[^>]*>", text).group(0))
    view = tuple(float(v) for v in svg["viewBox"].split())
    shapes = []
    for m in re.finditer(r"<(rect|path)\b[^>]*>", text):
        a = _attrs(m.group(0))
        col = _colour(a["fill"])
        if m.group(1) == "rect":
            r = float(a.get("rx", a.get("ry", 0)))
            shapes.append(("rect", col, tuple(float(a[k]) for k in ("x", "y", "width", "height")) + (r,)))
        else:
            d = a["d"]
            if re.search(r"[^MLZmlz0-9.,\s-]", d) or re.search(r"[mlz]", d):
                raise SystemExit(f"{path}: only absolute M/L/Z paths are supported: {d}")
            pts = [(float(x), float(y)) for x, y in re.findall(r"(-?[\d.]+)[ ,]+(-?[\d.]+)", d)]
            shapes.append(("poly", col, pts))
    return view, shapes


def _spans(shape, y):
    """x intervals of a shape on the horizontal line at y (SVG units)."""
    kind, _, geo = shape
    if kind == "rect":
        x, ry, w, h, r = geo
        if not (ry <= y < ry + h):
            return []
        r = min(r, w / 2, h / 2)
        dy = max(ry + r - y, y - (ry + h - r), 0.0)
        inset = r - (max(r * r - dy * dy, 0.0)) ** 0.5 if dy > 0 else 0.0
        return [(x + inset, x + w - inset)]
    pts = geo
    xs = []
    for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
        if (y0 <= y < y1) or (y1 <= y < y0):
            xs.append(x0 + (y - y0) * (x1 - x0) / (y1 - y0))
    xs.sort()
    return list(zip(xs[0::2], xs[1::2]))


def render(size, view, shapes):
    """Straight-alpha RGBA rows (top to bottom), each a bytearray of size*4."""
    vx, vy, vw, vh = view
    sx, sy = size / vw, size / vh
    n = len(shapes)
    # cover[k][y][x]: how much of the pixel shape k covers, summed over sample rows.
    cover = [[[0.0] * size for _ in range(size)] for _ in range(n)]
    for py in range(size):
        for s in range(ROWS):
            y = vy + (py + (s + 0.5) / ROWS) / sy
            for k, shape in enumerate(shapes):
                row = cover[k][py]
                for a, b in _spans(shape, y):
                    a, b = (a - vx) * sx, (b - vx) * sx
                    a, b = max(a, 0.0), min(b, float(size))
                    i = int(a)
                    while i < b:
                        row[i] += min(b, i + 1) - max(a, i)
                        i += 1
    out = []
    for py in range(size):
        line = bytearray(size * 4)
        for px in range(size):
            # Paint bottom to top: each shape's coverage replaces that much of what is below.
            r = g = b = a = 0.0
            for k, (_, col, _) in enumerate(shapes):
                c = min(cover[k][py][px] / ROWS, 1.0)
                r, g, b = r * (1 - c) + col[0] * c, g * (1 - c) + col[1] * c, b * (1 - c) + col[2] * c
                a = a * (1 - c) + c
            if a > 0:
                r, g, b = r / a, g / a, b / a
            line[px * 4:px * 4 + 4] = bytes(int(round(v)) for v in (r, g, b, a * 255))
        out.append(line)
    return out


def _png(size, rows):
    raw = b"".join(b"\0" + bytes(r) for r in rows)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def _bmp(size, rows):
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = bytearray()
    for r in reversed(rows):  # bottom-up, BGRA
        for x in range(size):
            pixels += bytes((r[x * 4 + 2], r[x * 4 + 1], r[x * 4], r[x * 4 + 3]))
    mask_stride = ((size + 31) // 32) * 4
    return header + bytes(pixels) + bytes(mask_stride * size)  # AND mask unused with 32-bit alpha


def build_ico(view, shapes, sizes=SIZES):
    frames = []
    for size in sizes:
        rows = render(size, view, shapes)
        frames.append((size, _png(size, rows) if size >= 256 else _bmp(size, rows)))
    head = struct.pack("<HHH", 0, 1, len(frames))
    offset = 6 + 16 * len(frames)
    entries, data = b"", b""
    for size, blob in frames:
        dim = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(blob), offset + len(data))
        data += blob
    return head + entries + data


def build_icns(view, shapes, types=ICNS_TYPES):
    pngs, body = {}, b""
    for kind, size in types:
        if size not in pngs:
            pngs[size] = _png(size, render(size, view, shapes))
        body += kind.encode() + struct.pack(">I", 8 + len(pngs[size])) + pngs[size]
    return b"icns" + struct.pack(">I", 8 + len(body)) + body


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, default=ICO)
    ap.add_argument("--icns-out", type=Path, default=ICNS)
    ap.add_argument("--svg", type=Path, default=SVG)
    args = ap.parse_args()
    view, shapes = load_svg(args.svg)
    for out, data in ((args.out, build_ico(view, shapes)), (args.icns_out, build_icns(view, shapes))):
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        print(f"wrote {out}")


if __name__ == "__main__":
    main()
