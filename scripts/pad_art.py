#!/usr/bin/env python3
"""Turn the controller line drawings in data/pad-art/ into src/ui/pad-art-data.h.

The drawings are xUMR's "Controller style 1" (Xbox layout) and "Controller
style 4" (PlayStation layout) and "Controller style 3" (Nintendo layout) from OpenGameArt, CC-BY 4.0; see
data/pad-art/CREDITS.txt. Each is cropped, halved, split into regions
(outside, the body, and the enclosed parts such as buttons and sticks) and
stored run-length encoded with the lines' coverage, so the game can draw it
in its own colours at any size without a PNG decoder.

    python3 scripts/pad_art.py          # rewrite the header
    python3 scripts/pad_art.py --spots  # print the enclosed parts, to place callouts

Needs Pillow, numpy and scipy (only to regenerate; the game doesn't).
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "src" / "ui" / "pad-art-data.h"
SHRINK = 2  # stored at half the drawings' size

DRAWINGS = [
    ("Xbox", "controller-style-1.png", None),
    ("PlayStation", "controller-style-4.png", None),
    ("Nintendo", "controller-style-3.png", None),
]

# Callout targets in the source PNGs' pixels (3000 x 2000), from --spots.
SPOTS = {
    "Xbox": {
        "LT": (1000, 222), "RT": (1999, 222), "LB": (860, 290), "RB": (2139, 290),
        "LSTICK": (907, 687), "RSTICK": (1803, 1045), "DPAD": (1197, 1062),
        "DUP": (1197, 965), "DDOWN": (1197, 1160), "DLEFT": (1100, 1062), "DRIGHT": (1295, 1062),
        "A": (2102, 851), "B": (2262, 691), "X": (1942, 691), "Y": (2102, 531),
        "BACK": (1334, 690), "START": (1669, 690),
    },
    "PlayStation": {
        "LT": (760, 200), "RT": (2234, 200), "LB": (930, 240), "RB": (2064, 240),
        "LSTICK": (1110, 956), "RSTICK": (1882, 956), "DPAD": (746, 624),
        "DUP": (746, 509), "DDOWN": (746, 739), "DLEFT": (631, 624), "DRIGHT": (862, 624),
        "A": (2246, 804), "B": (2423, 626), "X": (2069, 626), "Y": (2246, 449),
        "BACK": (1005, 386), "START": (1989, 386),
    },
    "Nintendo": {
        "LT": (860, 235), "RT": (2144, 235), "LB": (860, 290), "RB": (2144, 290),
        "LSTICK": (867, 679), "RSTICK": (1806, 996), "DPAD": (1145, 996),
        "DUP": (1145, 885), "DDOWN": (1145, 1107), "DLEFT": (1034, 996), "DRIGHT": (1256, 996),
        "A": (2111, 835), "B": (2292, 677), "X": (1931, 678), "Y": (2112, 524),
        "BACK": (1217, 505), "START": (1788, 505),
    },
}
ORDER = ["LT", "RT", "LB", "RB", "LSTICK", "RSTICK", "DPAD", "DUP", "DDOWN", "DLEFT", "DRIGHT",
         "A", "B", "X", "Y", "BACK", "START"]


def load(path):
    a = np.array(Image.open(path).convert("RGBA"))[:, :, 3].astype(np.float32) / 255.0
    ys, xs = np.nonzero(a > 0)
    pad = 2 * SHRINK
    x0, y0 = xs.min() - pad, ys.min() - pad
    x1, y1 = xs.max() + 1 + pad, ys.max() + 1 + pad
    # Whole stored pixels.
    x1 = x0 + (x1 - x0 + SHRINK - 1) // SHRINK * SHRINK
    y1 = y0 + (y1 - y0 + SHRINK - 1) // SHRINK * SHRINK
    return a[y0:y1, x0:x1], (x0, y0)


def regions(line):
    """0 outside, 1 body, 2 enclosed parts; from the full-size drawing."""
    open_ = line < 0.5
    labels, n = ndimage.label(open_)
    edge = set(np.unique(np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]])))
    sizes = ndimage.sum(open_, labels, range(n + 1))
    inner = [k for k in range(1, n + 1) if k not in edge]
    body = max(inner, key=lambda k: sizes[k])
    reg = np.zeros(line.shape, np.uint8)
    reg[np.isin(labels, inner)] = 2
    reg[labels == body] = 1
    # Under the lines: the region beside them (a part wins over the body).
    under = ~open_
    reg[under] = ndimage.grey_dilation(reg, size=(15, 15))[under]
    return reg, labels, inner, sizes


def shrink(line, reg):
    h, w = line.shape[0] // SHRINK, line.shape[1] // SHRINK
    l = line.reshape(h, SHRINK, w, SHRINK).mean(axis=(1, 3))
    r = reg.reshape(h, SHRINK, w, SHRINK)
    # The most common region in each block.
    flat = r.transpose(0, 2, 1, 3).reshape(h, w, SHRINK * SHRINK)
    counts = np.stack([(flat == k).sum(axis=2) for k in range(3)], axis=2)
    return l, counts.argmax(axis=2).astype(np.uint8)


def rle(values):
    out = []
    i, n = 0, len(values)
    while i < n:
        v = values[i]
        j = i + 1
        while j < n and j - i < 255 and values[j] == v:
            j += 1
        out += [j - i, int(v)]
        i = j
    return out


def emit(name, path, lines):
    line, (x0, y0) = load(path)
    reg, *_ = regions(line)
    l, r = shrink(line, reg)
    h, w = l.shape
    px = (np.clip(np.round(l * 15), 0, 15).astype(np.uint8) | (r << 4)).reshape(-1)
    data = rle(px)
    lines.append("static const byte k%sRuns[] = {" % name)
    for k in range(0, len(data), 24):
        lines.append("\t" + ",".join(str(v) for v in data[k:k + 24]) + ",")
    lines.append("};")
    spots = SPOTS[name]
    sp = ", ".join("{ %d, %d }" % ((spots[k][0] - x0) // SHRINK, (spots[k][1] - y0) // SHRINK) for k in ORDER)
    lines.append("static const PadArtSpotPos k%sSpots[] = { %s };" % (name, sp))
    lines.append("static const PadArtDrawing k%s = { %d, %d, k%sRuns, sizeof(k%sRuns), k%sSpots };"
                 % (name, w, h, name, name, name))
    lines.append("")
    return len(data)


def list_parts():
    for name, f, _ in DRAWINGS:
        line, (x0, y0) = load(ROOT / "data" / "pad-art" / f)
        reg, labels, inner, sizes = regions(line)
        objs = ndimage.find_objects(labels)
        print(name)
        for k in inner:
            sy, sx = objs[k - 1]
            if sizes[k] < 200:
                continue
            print("  part %4d  centre %4d,%4d  size %4dx%-4d" % (
                k, (sx.start + sx.stop) // 2 + x0, (sy.start + sy.stop) // 2 + y0, sx.stop - sx.start, sy.stop - sy.start))


def main():
    if "--spots" in sys.argv:
        list_parts()
        return
    lines = [
        "/* Templar: No Misgivings",
        " *",
        " * Generated by scripts/pad_art.py from the PNGs in data/pad-art: do not edit.",
        " * Controller drawings by xUMR, CC-BY 4.0 (see data/pad-art/CREDITS.txt).",
        " *",
        " * Each byte of the run-length data (count, value pairs) is a pixel: low",
        " * nibble the line's coverage 0-15, bits 4-5 the region (0 outside, 1 body,",
        " * 2 an enclosed part). Spots are callout targets in the same pixels.",
        " */",
        "",
    ]
    for name, f, _ in DRAWINGS:
        n = emit(name, ROOT / "data" / "pad-art" / f, lines)
        print(f"{name}: {n} bytes of runs")
    OUT.write_text("\n".join(lines))
    print(f"wrote {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
