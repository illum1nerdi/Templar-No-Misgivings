#!/usr/bin/env python3
"""Controller button glyphs for Templar's prompts, drawn from scratch.

Every glyph is pixel art built here (no outside art): discs, bumpers, key caps,
the D-pad and a 5x7 capitals font, so letters always sit in the exact centre.
Writes src/ui/pad-glyphs-data.h (ARGB pixels) and, with --preview, a PNG sheet.

  python scripts/pad_glyphs.py              # regenerate the header
  python scripts/pad_glyphs.py --preview out.png
"""

import argparse
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

H = 13  # glyph height in canvas pixels (640x480 layout)

# 5x7 capitals, digits and the few symbols key labels use.
FONT = {
    'A': [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    'B': ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    'C': [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    'D': ["####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."],
    'E': ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    'F': ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    'G': [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"],
    'H': ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    'I': [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    'J': ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
    'K': ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    'L': ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    'M': ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    'N': ["#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"],
    'O': [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    'P': ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    'Q': [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    'R': ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    'S': [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    'T': ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    'U': ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    'V': ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    'W': ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"],
    'X': ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    'Y': ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    'Z': ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    '0': [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
    '1': ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
    '2': [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
    '3': ["####.", "....#", "....#", ".###.", "....#", "....#", "####."],
    '4': ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
    '5': ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
    '6': [".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."],
    '7': ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
    '8': [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
    '9': [".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."],
    '/': ["....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."],
    '<': ["...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."],
    '>': [".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."],
    '+': [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
    '-': [".....", ".....", ".....", "#####", ".....", ".....", "....."],
    '.': [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
    ' ': [".....", ".....", ".....", ".....", ".....", ".....", "....."],
}
# Narrow glyphs drawn with fewer columns (trimmed on both sides).
NARROW = {'I': 3, '1': 3, '.': 2, ' ': 4}


def char_cols(c):
    rows = FONT.get(c, FONT[' '])
    if c in NARROW:
        n = NARROW[c]
        start = (5 - n + 1) // 2 if c != '.' else 1
        return [r[start:start + n] for r in rows]
    return rows


def text_width(s):
    return sum(len(char_cols(c)[0]) for c in s) + max(0, len(s) - 1)


def rgb(h):
    return ((h >> 16) & 255, (h >> 8) & 255, h & 255, 255)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3)) + (255,)


class Img:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [[None] * w for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h and c is not None:
            self.px[y][x] = c

    def get(self, x, y):
        if 0 <= x < self.w and 0 <= y < self.h:
            return self.px[y][x]
        return None


# ---------------------------------------------------------------------------
# Shapes. A mask says which pixels belong to the button; the body is shaded
# top to bottom, the outer ring is a dark outline, and the ring just inside it
# is lit on the top/left and shaded on the bottom/right (the HUD box bevel).

def disc_mask(w, h):
    cx, cy = (w - 1) / 2, (h - 1) / 2
    r = min(w, h) / 2 - 0.05
    return [[(x - cx) ** 2 + (y - cy) ** 2 <= r * r for x in range(w)] for y in range(h)]


def rrect_mask(w, h, rad):
    m = [[True] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            for (cx, cy) in ((rad - 0.5, rad - 0.5), (w - rad - 0.5, rad - 0.5),
                             (rad - 0.5, h - rad - 0.5), (w - rad - 0.5, h - rad - 0.5)):
                inx = x + 0.5 < cx + 0.5 and (x < rad if cx < w / 2 else x >= w - rad)
                iny = (y < rad if cy < h / 2 else y >= h - rad)
                if inx and iny and (x - cx) ** 2 + (y - cy) ** 2 > (rad + 0.1) ** 2:
                    m[y][x] = False
    return m


def corners_mask(w, h, tl, tr, bl, br):
    """Rounded rectangle with its own radius at each corner."""
    m = [[True] * w for _ in range(h)]
    for (rad, left, top) in ((tl, True, True), (tr, False, True), (bl, True, False), (br, False, False)):
        if rad <= 0:
            continue
        cx = rad - 0.5 if left else w - rad - 0.5
        cy = rad - 0.5 if top else h - rad - 0.5
        for y in range(h):
            for x in range(w):
                inx = x < rad if left else x >= w - rad
                iny = y < rad if top else y >= h - rad
                if inx and iny and (x - cx) ** 2 + (y - cy) ** 2 > (rad + 0.1) ** 2:
                    m[y][x] = False
    return m


def cross_mask(w, h, arm):
    a0 = (w - arm) // 2
    return [[(a0 <= x < a0 + arm) or (a0 <= y < a0 + arm) for x in range(w)] for y in range(h)]


def shade(mask, top, bottom, light, dark, outline):
    h, w = len(mask), len(mask[0])
    img = Img(w, h)
    inside = lambda x, y: 0 <= x < w and 0 <= y < h and mask[y][x]
    for y in range(h):
        for x in range(w):
            if not mask[y][x]:
                continue
            edge = not all(inside(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            if edge:
                img.set(x, y, mix(outline[0], outline[1], y / max(1, h - 1)) if isinstance(outline[0], tuple) else outline)
                continue
            c = mix(top, bottom, y / max(1, h - 1))
            # Bevel: the pixel next to the outline on the top/left is lit,
            # bottom/right shaded.
            if not inside(x, y - 2) or not inside(x - 2, y) and not inside(x, y + 2) is False:
                pass
            up = not inside(x, y - 2) or (not inside(x - 2, y) and y < h / 2)
            down = not inside(x, y + 2) or (not inside(x + 2, y) and y >= h / 2)
            if up and not down:
                c = mix(c, light, 0.55)
            elif down:
                c = mix(c, dark, 0.6)
            img.set(x, y, c)
    return img


def draw_text(img, s, x, y, col, shadow=None):
    for c in s:
        rows = char_cols(c)
        for ry, row in enumerate(rows):
            for rx, ch in enumerate(row):
                if ch == '#':
                    if shadow is not None and img.get(x + rx, y + ry + 1) is not None:
                        # shadow drawn first pass below
                        pass
        x0 = x
        if shadow is not None:
            for ry, row in enumerate(rows):
                for rx, ch in enumerate(row):
                    if ch == '#':
                        img.set(x0 + rx, y + ry + 1, shadow)
        for ry, row in enumerate(rows):
            for rx, ch in enumerate(row):
                if ch == '#':
                    img.set(x0 + rx, y + ry, col)
        x += len(rows[0]) + 1


def draw_bitmap(img, rows, x, y, col, shadow=None):
    if shadow is not None:
        for ry, row in enumerate(rows):
            for rx, ch in enumerate(row):
                if ch == '#':
                    img.set(x + rx, y + ry + 1, shadow)
    for ry, row in enumerate(rows):
        for rx, ch in enumerate(row):
            if ch == '#':
                img.set(x + rx, y + ry, col)


PS_SYMBOLS = {
    'cross': ["#.....#", ".#...#.", "..#.#..", "...#...", "..#.#..", ".#...#.", "#.....#"],
    'circle': ["..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.."],
    'square': ["#######", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#######"],
    'triangle': ["...#...", "..#.#..", "..#.#..", ".#...#.", ".#...#.", "#.....#", "#######"],
}
MENU_LINES = ["#####", ".....", "#####", ".....", "#####"]
PLUS = ["..#..", "..#..", "#####", "..#..", "..#.."]

# Palettes ------------------------------------------------------------------

OUTLINE = rgb(0x08, ) if False else (8, 8, 10, 255)
GUN_TOP, GUN_BOT = rgb(0x4C4C56), rgb(0x1A1A20)
GUN_LIGHT, GUN_DARK = rgb(0x9A9AA8), rgb(0x050507)
LABEL = rgb(0xE8E8EC)
SHADOW = (0, 0, 0, 255)

XBOX = {'A': rgb(0x5AD24A), 'B': rgb(0xFF4E3A), 'X': rgb(0x4A8EFF), 'Y': rgb(0xFFCC2A)}
PS = {'A': ('cross', rgb(0x8CBEFF)), 'B': ('circle', rgb(0xFF6E6E)),
      'X': ('square', rgb(0xF59ADF)), 'Y': ('triangle', rgb(0x4CE6BE))}
NIN = {'A': 'B', 'B': 'A', 'X': 'Y', 'Y': 'X'}  # SDL position -> printed letter


RIM = (rgb(0xA8A8B4), rgb(0x484852))


def gun(mask, rim=RIM):
    return shade(mask, GUN_TOP, GUN_BOT, GUN_LIGHT, GUN_DARK, rim)


def face(style, pos, look):
    if style == 'ps':
        img = gun(disc_mask(H, H))
        sym, col = PS[pos]
        draw_bitmap(img, PS_SYMBOLS[sym], 3, 3, col)
        return img
    if style == 'nintendo':
        img = gun(disc_mask(H, H))
        draw_text(img, NIN[pos], 4, 3, LABEL, SHADOW)
        return img
    col = XBOX[pos]
    if look == 'colour':
        top = mix(col, (255, 255, 255), 0.15)
        bot = mix(col, (0, 0, 0), 0.45)
        img = shade(disc_mask(H, H), top, bot, mix(col, (255, 255, 255), 0.6), mix(col, (0, 0, 0), 0.75), (mix(col, (255, 255, 255), 0.5), mix(col, (0, 0, 0), 0.7)))
        draw_text(img, pos, 4, 3, (255, 255, 255, 255), mix(col, (0, 0, 0), 0.8))
        return img
    img = gun(disc_mask(H, H), (mix(col, (255, 255, 255), 0.2), mix(col, (0, 0, 0), 0.45)))
    draw_text(img, pos, 4, 3, col, SHADOW)
    return img


# Key cap shapes: (top-left, top-right, bottom-left, bottom-right) radii.
# Bumpers and triggers get the controller's rounded outer top corner.
CAPS = {
    'key': (3, 3, 3, 3),
    'left': (6, 2, 3, 3),
    'right': (2, 6, 3, 3),
}
TRIGGERS = {'LT': 'left', 'L2': 'left', 'ZL': 'left', 'RT': 'right', 'R2': 'right', 'ZR': 'right'}
SLICE = 6  # columns kept at each end of a cap; the column between repeats


def cap_shape(label):
    return TRIGGERS.get(label, 'key')


def keycap(label, minw=H, shape=None):
    w = max(minw, text_width(label) + 8)
    img = gun(corners_mask(w, H, *CAPS[shape or cap_shape(label)]))
    draw_text(img, label, (w - text_width(label)) // 2, 3, LABEL, SHADOW)
    return img


def bumper(style, left):
    label = {'ps': ('L1', 'R1'), 'nintendo': ('L', 'R')}.get(style, ('LB', 'RB'))[0 if left else 1]
    return keycap(label, 19, 'left' if left else 'right')


# 3x5 letters for the round bumper glyphs (two letters in a 13 px button).
SMALL = {
    'L': ["#..", "#..", "#..", "#..", "###"],
    'R': ["##.", "#.#", "##.", "#.#", "#.#"],
    'B': ["##.", "#.#", "##.", "#.#", "##."],
    '1': [".#.", "##.", ".#.", ".#.", "###"],
}


def round_bumper(style, left):
    """A bumper as a round button (the HUD's weapon box: Illuminerdi)."""
    label = {'ps': ('L1', 'R1'), 'nintendo': ('L', 'R')}.get(style, ('LB', 'RB'))[0 if left else 1]
    img = gun(disc_mask(H, H))
    if len(label) == 1:
        draw_text(img, label, 4, 3, LABEL, SHADOW)
        return img
    w = 3 * len(label) + (len(label) - 1)
    x0, y0 = (H - w) // 2, (H - 5) // 2
    for pass_, col, dy in ((0, SHADOW, 1), (1, LABEL, 0)):
        x = x0
        for ch in label:
            for r, row in enumerate(SMALL[ch]):
                for c, v in enumerate(row):
                    if v == '#':
                        img.set(x + c, y0 + r + dy, col)
            x += 4
    return img


def start(style):
    if style == 'nintendo':
        img = gun(disc_mask(H, H))
        draw_bitmap(img, PLUS, 4, 4, LABEL, SHADOW)
        return img
    if style == 'ps':
        img = gun(rrect_mask(11, H, 4))
        draw_bitmap(img, ["###", "...", "###", "...", "###"], 4, 4, LABEL, SHADOW)
        return img
    img = gun(disc_mask(H, H))
    draw_bitmap(img, MENU_LINES, 4, 4, LABEL, SHADOW)
    return img


def dpad():
    img = gun(cross_mask(H, H, 5))
    img.set(6, 6, OUTLINE)
    return img


def all_glyphs(style, look):
    return {
        'A': face(style, 'A', look), 'B': face(style, 'B', look),
        'X': face(style, 'X', look), 'Y': face(style, 'Y', look),
        'LB': bumper(style, True), 'RB': bumper(style, False),
        'START': start(style), 'DPAD': dpad(),
        'LBR': round_bumper(style, True), 'RBR': round_bumper(style, False),
    }


def to_pil(img, scale=1):
    from PIL import Image
    im = Image.new('RGBA', (img.w, img.h), (0, 0, 0, 0))
    for y in range(img.h):
        for x in range(img.w):
            if img.px[y][x]:
                im.putpixel((x, y), img.px[y][x])
    if scale > 1:
        im = im.resize((img.w * scale, img.h * scale), Image.NEAREST)
    return im


STYLES = ('xbox', 'ps', 'nintendo')
NAMES = ('A', 'B', 'X', 'Y', 'LB', 'RB', 'START', 'DPAD', 'LBR', 'RBR')


def argb(c):
    return 0 if c is None else (c[3] << 24) | (c[0] << 16) | (c[1] << 8) | c[2]


def c_image(img):
    vals = [argb(img.px[y][x]) for y in range(img.h) for x in range(img.w)]
    lines = []
    for i in range(0, len(vals), 8):
        lines.append('\t' + ', '.join('0x%08X' % v for v in vals[i:i + 8]) + ',')
    return '\n'.join(lines)


def write_header(path):
    out = ['// Generated by scripts/pad_glyphs.py: do not edit.',
           '// Controller button glyphs drawn from scratch for Templar (GPL-3.0-or-later).',
           '', '#ifndef TEMPLAR_UI_PAD_GLYPHS_DATA_H', '#define TEMPLAR_UI_PAD_GLYPHS_DATA_H', '',
           'namespace Templar {', 'namespace UI {', 'namespace PadGlyphs {', '',
           'const int kHeight = %d;' % H, 'const int kSlice = %d;' % SLICE,
           'const uint32 kLabel = 0x%08X;' % argb(LABEL), 'const uint32 kShadow = 0x%08X;' % argb(SHADOW), '',
           'struct Image { int w, h; const uint32 *px; };', '']
    table = []
    sets = [(st, 'dark') for st in STYLES] + [('xbox', 'colour')]
    for st, look in sets:
        gl = all_glyphs(st, look)
        for n in NAMES:
            ident = 'k%s_%s_%s' % (st.capitalize(), look.capitalize(), n)
            out.append('static const uint32 %s[] = {' % ident)
            out.append(c_image(gl[n]))
            out.append('};')
            table.append('\t{ %d, %d, %s },' % (gl[n].w, gl[n].h, ident))
    out.append('')
    out.append('// [set][glyph]: sets xbox, playstation, nintendo, xbox colour; glyphs %s.' % ' '.join(NAMES))
    out.append('static const Image kImages[%d][%d] = {' % (len(sets), len(NAMES)))
    for i in range(len(sets)):
        out.append('\t{')
        out.extend('\t' + t for t in table[i * len(NAMES):(i + 1) * len(NAMES)])
        out.append('\t},')
    out.append('};')
    out.append('')
    # Cap slices: render a wide cap and keep both ends and one middle column.
    out.append('// Key cap pieces [shape]: key, left (bumper/trigger), right. Left end, one middle column, right end.')
    caps = []
    for shape in ('key', 'left', 'right'):
        w = 2 * SLICE + 1
        img = gun(corners_mask(w, H, *CAPS[shape]))
        ident = 'kCap_%s' % shape
        out.append('static const uint32 %s[] = {' % ident)
        out.append(c_image(img))
        out.append('};')
        caps.append(ident)
    out.append('static const uint32 *const kCaps[3] = { %s };' % ', '.join(caps))
    out.append('const int kCapW = %d;' % (2 * SLICE + 1))
    out.append('')
    out.append('// 5x7 font: rows top to bottom, bit 0 = leftmost column.')
    out.append('struct Char { char c; int w; uint8 rows[7]; };')
    out.append('static const Char kFont[] = {')
    for ch in sorted(FONT):
        cols = char_cols(ch)
        bits = [sum(1 << i for i, c in enumerate(r) if c == '#') for r in cols]
        esc = "\\'" if ch == "'" else ch
        out.append("\t{ '%s', %d, { %s } }," % (esc, len(cols[0]), ', '.join(str(b) for b in bits)))
    out.append('};')
    out.append('')
    out.append('static const char *const kTriggerLeft[] = { "LT", "L2", "ZL" };')
    out.append('static const char *const kTriggerRight[] = { "RT", "R2", "ZR" };')
    out += ['', '} // End of namespace PadGlyphs', '} // End of namespace UI', '} // End of namespace Templar', '', '#endif', '']
    Path(path).write_text('\n'.join(out))


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--preview')
    a = ap.parse_args()
    if not a.preview:
        write_header(ROOT / 'src' / 'ui' / 'pad-glyphs-data.h')
    else:
        from PIL import Image
        sheet = Image.new('RGBA', (420, 160), (0, 0, 0, 255))
        y = 4
        for style in ('xbox', 'ps', 'nintendo'):
            for look in (('dark', 'colour') if style == 'xbox' else ('dark',)):
                x = 4
                for k, g in all_glyphs(style, look).items():
                    sheet.alpha_composite(to_pil(g), (x, y))
                    x += g.w + 6
                for lab in ('LT', 'RS CLICK', 'ENTER', 'UP/DN'):
                    g = keycap(lab)
                    sheet.alpha_composite(to_pil(g), (x, y))
                    x += g.w + 6
                y += 20
        sheet.crop((0,0,420,84)).resize((420 * 4, 84 * 4), Image.NEAREST).save(a.preview)
