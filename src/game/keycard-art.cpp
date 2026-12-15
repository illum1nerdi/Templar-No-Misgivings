/* Templar: No Misgivings
 *
 * Lettered card readers and keycard pictures: see keycard-art.h.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "game/keycard-art.h"
#include "game/loadout.h"

#include "common/array.h"
#include "common/config-manager.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/palette.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/world/item.h"

namespace Templar {

using namespace Ultima::Ultima8;

namespace {

const uint32 kReaderNS = 0x31d;     // CARD_NS: the mirror image of CARD_EW
const uint32 kReaderEW = 0x31e;     // CARD_EW
const uint32 kCardGump = 5;         // keycard pictures: frames 13-16
const uint32 kCardGumpFrame = 13;   // the keycard's display_frame (remorseweapons.ini)
const int kColours = 4;             // card/reader frames 0-3: red, blue, green, yellow
const int kLetters = 14;            // A-N: no map has more door IDs
const int kPerColour = kLetters + 1; // the letters, then a blank plate ('?')
const int kGrow = 3;                // the plate is this much bigger each way
const int kGlyphW = 6, kGlyphH = 10;

// Square-cornered letters, 1 pixel strokes: they keep their shape when the
// wall's slant moves each pair of columns (Illuminerdi's pick, 2026-12-15).
const char *const kGlyphs[kLetters][kGlyphH] = {
	{"111111","100001","100001","100001","111111","100001","100001","100001","100001","100001"}, // A
	{"111110","100001","100001","100001","111110","100001","100001","100001","100001","111110"}, // B
	{"111111","100000","100000","100000","100000","100000","100000","100000","100000","111111"}, // C
	{"111110","100001","100001","100001","100001","100001","100001","100001","100001","111110"}, // D
	{"111111","100000","100000","100000","111110","100000","100000","100000","100000","111111"}, // E
	{"111111","100000","100000","100000","111110","100000","100000","100000","100000","100000"}, // F
	{"111111","100000","100000","100000","100111","100001","100001","100001","100001","111111"}, // G
	{"100001","100001","100001","100001","111111","100001","100001","100001","100001","100001"}, // H
	{"111111","001100","001100","001100","001100","001100","001100","001100","001100","111111"}, // I
	{"000011","000001","000001","000001","000001","000001","000001","100001","100001","111111"}, // J
	{"100001","100010","100100","101000","110000","101000","100100","100010","100001","100001"}, // K
	{"100000","100000","100000","100000","100000","100000","100000","100000","100000","111111"}, // L
	{"100001","110011","101101","100001","100001","100001","100001","100001","100001","100001"}, // M
	{"100001","110001","110001","101001","101001","100101","100101","100011","100011","100001"}, // N
};

// Bright letters in the card's colour, the plate and its edges. The game
// palette has no light blue or green: these are its brightest ones.
const uint8 kLetterRGB[kColours][3] = { {0xff, 0x48, 0x38}, {0x00, 0x61, 0xde}, {0x00, 0xb6, 0x0c}, {0xff, 0xc8, 0x30} };
// Palette entries below this are animated (CycleProcess sets 8-14).
const int kFirstFixedColour = 16;
const uint8 kPlateRGB[3] = {0x24, 0x24, 0x2c};
const uint8 kShadowRGB[3] = {0x0c, 0x0c, 0x0c};
const uint8 kEdgeRGB[3] = {0x48, 0x48, 0x48};

/** A frame's pixels as an editable image (palette indices, key = transparent). */
struct Img {
	int w = 0, h = 0;
	Common::Array<uint8> px;
	uint8 key = 0xff;
	uint8 &at(int x, int y) { return px[y * w + x]; }
	uint8 get(int x, int y) const { return px[y * w + x]; }
};

uint8 nearest(const Palette *pal, const uint8 rgb[3], uint8 avoid) {
	int best = 0, bestD = 0x7fffffff;
	for (int i = kFirstFixedColour; i < 256; i++) {
		if (i == avoid)
			continue;
		byte r, g, b;
		pal->get(i, r, g, b);
		const int d = (r - rgb[0]) * (r - rgb[0]) + (g - rgb[1]) * (g - rgb[1]) + (b - rgb[2]) * (b - rgb[2]);
		if (d < bestD) {
			bestD = d;
			best = i;
		}
	}
	return best;
}

// How far column x of a W-wide reader is pushed down by the wall's slant
// (1 pixel per 2 columns, the left side lowest on CARD_EW).
int slant(int x, int w) {
	return MAX(0, (w - 2 - x) / 2);
}

Img fromFrame(const ShapeFrame *f) {
	Img im;
	im.w = f->_width;
	im.h = f->_height;
	im.key = f->_keycolor;
	im.px.resize(im.w * im.h);
	const Graphics::Surface &s = f->getSurface();
	for (int y = 0; y < im.h; y++)
		for (int x = 0; x < im.w; x++)
			im.at(x, y) = *(const uint8 *)s.getBasePtr(x, y);
	return im;
}

Img unshear(const Img &a) {
	Img o = a;
	for (uint i = 0; i < o.px.size(); i++)
		o.px[i] = a.key;
	for (int x = 0; x < a.w; x++) {
		const int s = slant(x, a.w);
		for (int y = s; y < a.h; y++)
			o.at(x, y - s) = a.get(x, y);
	}
	return o;
}

/** Slant again; \p top gets how many empty rows were cut off the top. */
Img shear(const Img &a, int &top) {
	Img o;
	o.w = a.w;
	o.h = a.h + a.w / 2 + 1;
	o.key = a.key;
	o.px.resize(o.w * o.h, a.key);
	for (int x = 0; x < a.w; x++) {
		const int s = slant(x, a.w);
		for (int y = 0; y < a.h; y++)
			o.at(x, y + s) = a.get(x, y);
	}
	int first = o.h, last = -1;
	for (int y = 0; y < o.h; y++)
		for (int x = 0; x < o.w; x++)
			if (o.get(x, y) != o.key) {
				first = MIN(first, y);
				last = MAX(last, y);
			}
	if (last < 0)
		first = last = 0;
	Img t;
	t.w = o.w;
	t.h = last - first + 1;
	t.key = o.key;
	t.px.resize(t.w * t.h);
	for (int y = 0; y < t.h; y++)
		for (int x = 0; x < t.w; x++)
			t.at(x, y) = o.get(x, y + first);
	top = first;
	return t;
}

Img mirror(const Img &a) {
	Img o = a;
	for (int y = 0; y < a.h; y++)
		for (int x = 0; x < a.w; x++)
			o.at(x, y) = a.get(a.w - 1 - x, y);
	return o;
}

/** Repeat column \p c and row \p r once: the plate grows, nothing is stretched. */
Img grow(const Img &a, int c, int r) {
	Img o;
	o.w = a.w + 1;
	o.h = a.h + 1;
	o.key = a.key;
	o.px.resize(o.w * o.h);
	for (int y = 0; y < o.h; y++) {
		const int sy = y <= r ? y : y - 1;
		for (int x = 0; x < o.w; x++) {
			const int sx = x <= c ? x : x - 1;
			o.at(x, y) = a.get(sx, sy);
		}
	}
	return o;
}

struct Colours {
	uint8 letter[kColours], plate, shadow, edge;
};

/**
 * One lettered frame from an original CARD_EW-facing frame: unslant, grow,
 * cover the triangle window with the plate, draw the letter (unless
 * \p letter < 0), slant again. \p mirrored builds the CARD_NS version (the
 * art mirrored, the letter not).
 */
ShapeFrame *buildFrame(const ShapeFrame *src, int colour, int letter, bool mirrored, const Colours &c) {
	Img u = unshear(fromFrame(src));
	for (int i = 0; i < kGrow; i++)
		u = grow(u, 4, 7);
	const int x0 = 1, x1 = u.w - 1, y0 = 3, y1 = 13 + kGrow;
	for (int y = y0; y < y1 && y < u.h; y++)
		for (int x = x0; x < x1; x++)
			u.at(x, y) = c.plate;
	for (int x = x0; x < x1; x++) {
		u.at(x, y0 - 1) = c.shadow;
		if (y1 < u.h)
			u.at(x, y1) = c.edge;
	}
	if (mirrored)
		u = mirror(u);
	if (letter >= 0) {
		// Line the slant's steps up between the letter's column pairs.
		auto sx = [&](int col) { return slant(mirrored ? u.w - 1 - col : col, u.w); };
		int lx = (u.w - kGlyphW) / 2;
		for (int cand : {lx, lx + 1, lx - 1}) {
			bool ok = true;
			for (int p = 0; p < kGlyphW / 2; p++)
				ok = ok && sx(cand + 2 * p) == sx(cand + 2 * p + 1);
			if (ok) {
				lx = cand;
				break;
			}
		}
		const int ly = y0 + ((y1 - y0) - kGlyphH) / 2;
		for (int gy = 0; gy < kGlyphH; gy++)
			for (int gx = 0; gx < kGlyphW; gx++) {
				if (kGlyphs[letter][gy][gx] != '1')
					continue;
				u.at(lx + gx, ly + gy) = c.letter[colour];
				const bool bottom = gy == kGlyphH - 1 || kGlyphs[letter][gy + 1][gx] != '1';
				if (bottom && u.get(lx + gx, ly + gy + 1) == c.plate)
					u.at(lx + gx, ly + gy + 1) = c.shadow;
			}
	}
	if (mirrored)
		u = mirror(u);
	int top = 0;
	Img out = shear(u, top);
	if (mirrored)
		out = mirror(out);
	// Keep the plate's centre where the old panel's was.
	const int xoff = src->_xoff + (out.w - src->_width) / 2;
	const int yoff = src->_yoff + (out.h - src->_height) / 2;
	return new ShapeFrame(out.px.data(), out.w, out.h, xoff, yoff, out.key);
}

/**
 * Add the lettered frames to \p shape once: kColours * kPerColour frames
 * after its own. Shapes can be reloaded, so check every time; returns the
 * first lettered frame, or -1.
 */
int ensureFrames(Shape *shape, const Shape *source, uint32 sourceFirst, bool mirrored, uint32 ownFrames) {
	if (!shape || !source)
		return -1;
	if (shape->frameCount() == ownFrames + kColours * kPerColour)
		return ownFrames;
	if (shape->frameCount() != ownFrames)
		return -1;
	const Palette *pal = source->getPalette();
	if (!pal)
		pal = PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game);
	const ShapeFrame *first = source->getFrame(sourceFirst);
	if (!pal || !first)
		return -1;
	const uint8 key = first->_keycolor;
	Colours c;
	for (int i = 0; i < kColours; i++)
		c.letter[i] = nearest(pal, kLetterRGB[i], key);
	c.plate = nearest(pal, kPlateRGB, key);
	c.shadow = nearest(pal, kShadowRGB, key);
	c.edge = nearest(pal, kEdgeRGB, key);
	for (int colour = 0; colour < kColours; colour++) {
		const ShapeFrame *src = source->getFrame(sourceFirst + colour);
		if (!src)
			return -1;
		for (int l = 0; l < kPerColour; l++)
			shape->addFrame(buildFrame(src, colour, l < kLetters ? l : -1, mirrored, c));
	}
	return ownFrames;
}

int letterIndex(int id) {
	const char l = keycardLetter(id);
	return l >= 'A' && l < 'A' + kLetters ? l - 'A' : kLetters;
}

} // End of anonymous namespace

bool keycardLettersEnabled() {
	return !ConfMan.hasKey("keycard_letters") || ConfMan.getBool("keycard_letters");
}

uint32 keycardDrawFrame(const Item *item) {
	const uint32 frame = item->getFrame();
	const uint32 shapeNum = item->getShape();
	if ((shapeNum != kReaderNS && shapeNum != kReaderEW) || frame >= (uint32)kColours || !keycardLettersEnabled())
		return frame;
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	if (!shapes)
		return frame;
	// Both readers are built from CARD_EW's frames, so they match exactly.
	Shape *ew = shapes->getShape(kReaderEW);
	Shape *shape = shapes->getShape(shapeNum);
	static uint32 ownFrames[2] = {0, 0};
	uint32 &own = ownFrames[shapeNum == kReaderEW];
	if (!own && shape)
		own = shape->frameCount();
	const int base = ensureFrames(shape, ew, 0, shapeNum == kReaderNS, own);
	if (base < 0)
		return frame;
	return base + frame * kPerColour + letterIndex(item->getQuality() & 0xff);
}

uint16 keycardGumpFrame(uint16 cardFrame, int id) {
	const uint16 plain = kCardGumpFrame + cardFrame;
	if (cardFrame >= kColours || !keycardLettersEnabled())
		return plain;
	GameData *gd = GameData::get_instance();
	GumpShapeArchive *gumps = gd ? gd->getGumps() : nullptr;
	Shape *shape = gumps ? gumps->getShape(kCardGump) : nullptr;
	static uint32 own = 0;
	if (!own && shape)
		own = shape->frameCount();
	const int base = ensureFrames(shape, shape, kCardGumpFrame, false, own);
	if (base < 0)
		return plain;
	return base + cardFrame * kPerColour + letterIndex(id);
}

} // End of namespace Templar
