/* Templar: No Misgivings
 *
 * Drawing helpers for Templar's menus (see ui-draw.h).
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

#include "ui/ui-draw.h"
#include "ui/templar-ui.h"

#include "common/array.h"
#include "common/util.h"
#include "graphics/managed_surface.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/fonts/font_shape_archive.h"
#include "ultima/ultima8/gfx/fonts/shape_font.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gfx/texture.h"

namespace Templar {
namespace UI {

using namespace Ultima::Ultima8;

uint32 rgb(int r, int g, int b) { return TEX32_PACK_RGB(r, g, b); }
uint32 rgba(int r, int g, int b, int a) { return TEX32_PACK_RGBA(r, g, b, a); }

const uint32 kColRedBright = TEX32_PACK_RGB(0xF0, 0x30, 0x18);
const uint32 kColRed = TEX32_PACK_RGB(0xB8, 0x14, 0x0C);
const uint32 kColRedDark = TEX32_PACK_RGB(0x58, 0x08, 0x06);
const uint32 kColGreen = TEX32_PACK_RGB(60, 200, 60);
const uint32 kColGreenBright = TEX32_PACK_RGB(170, 245, 150);
const uint32 kColGreenDim = TEX32_PACK_RGB(40, 90, 40);
const uint32 kColAmber = TEX32_PACK_RGBA(0xFF, 0xB0, 0x30, 0xD0);
const uint32 kColGrey = TEX32_PACK_RGBA(0x90, 0x90, 0x98, 0xD0);
const uint32 kColWhite = TEX32_PACK_RGBA(0xF0, 0xF0, 0xF0, 0xC0);

// ---------------------------------------------------------------------------
// Fonts
// ---------------------------------------------------------------------------

namespace {

struct FontMetrics {
	bool loaded = false;
	ShapeFont *font = nullptr;
	int ascent = 0;
	int height = 0;
	int hlead = 0;
	// Fonts drawn as masks (flat colour or gradient, with a shadow) are
	// spaced by their letters' real outlines rather than the frame widths,
	// which in the original fonts leave neighbouring letters touching.
	bool masked = false;
	int gap = 2, space = 10;
	Common::Array<int16> trimL, trimR;
};

// The big credits font (16) is the title font: its own colours need a
// palette No Remorse doesn't have, so it is always drawn with a red
// gradient. The large sci-fi font (14) is drawn flat in the tint colour.
static bool isMaskedFont(int fontNum) {
	return fontNum == 14 || fontNum == 16;
}

FontMetrics &metrics(int fontNum) {
	static FontMetrics cache[24];
	static void *cacheOwner = nullptr;
	// GameData is recreated when the engine restarts; drop stale pointers.
	if (cacheOwner != GameData::get_instance()) {
		for (auto &m : cache)
			m = FontMetrics();
		cacheOwner = GameData::get_instance();
	}
	static FontMetrics none;
	if (fontNum < 0 || fontNum >= 24 || fontNum == 2)
		return none;
	FontMetrics &m = cache[fontNum];
	if (m.loaded)
		return m;
	m.loaded = true;
	FontShapeArchive *fonts = GameData::get_instance() ? GameData::get_instance()->getFonts() : nullptr;
	if (!fonts || (uint32)fontNum >= fonts->getCount())
		return m;
	m.font = fonts->getFont(fontNum);
	if (!m.font)
		return m;
	int descent = 0;
	for (uint32 i = 0; i < m.font->frameCount(); i++) {
		const ShapeFrame *f = m.font->getFrame(i);
		if (!f)
			continue;
		m.ascent = MAX<int>(m.ascent, f->_yoff);
		descent = MAX<int>(descent, f->_height - f->_yoff);
	}
	m.height = m.ascent + descent;
	m.hlead = m.font->getHlead();
	m.masked = isMaskedFont(fontNum);
	if (m.masked) {
		m.trimL.resize(m.font->frameCount());
		m.trimR.resize(m.font->frameCount());
		for (uint32 i = 0; i < m.font->frameCount(); i++) {
			const ShapeFrame *f = m.font->getFrame(i);
			int l = -1, r = -1;
			for (int x = 0; f && x < f->_width; x++)
				for (int y = 0; y < f->_height; y++)
					if (f->hasPoint(x - f->_xoff, y - f->_yoff)) {
						if (l < 0)
							l = x;
						r = x;
						break;
					}
			m.trimL[i] = l;
			m.trimR[i] = r;
		}
	}
	return m;
}

int glyphAdvance(FontMetrics &m, char c, const ShapeFrame **frameOut, int *frameNum) {
	int fn = m.font->charToFrameNum(c);
	const ShapeFrame *f = m.font->getFrame(fn);
	if (frameOut)
		*frameOut = f;
	if (frameNum)
		*frameNum = fn;
	if (m.masked) {
		if (c == ' ' || !f || fn < 0 || (uint)fn >= m.trimL.size() || m.trimL[fn] < 0)
			return m.space;
		return m.trimR[fn] - m.trimL[fn] + 1 + m.gap;
	}
	if (!f || f->_width <= 0)
		return MAX(3, m.height / 2);
	return f->_width - m.hlead;
}

} // anonymous namespace

int Painter::textWidth(int font, const Common::String &str) {
	FontMetrics &m = metrics(font);
	if (!m.font)
		return 0;
	int w = 0;
	for (uint i = 0; i < str.size(); i++)
		w += glyphAdvance(m, str[i], nullptr, nullptr);
	if (m.masked && !str.empty() && w > 0)
		w -= m.gap;
	return w;
}

int Painter::fontHeight(int font) {
	return metrics(font).height;
}

namespace {

// D1: dark red at the bottom up to a bright red top.
uint32 titleGradient(int y, int h) {
	static const struct { int t; int r, g, b; } kStops[] = {
		{ 0, 70, 0, 0 }, { 500, 170, 14, 10 }, { 1000, 255, 90, 60 }
	};
	int t = h > 1 ? 1000 - y * 1000 / (h - 1) : 1000;
	for (int i = 0; i < 2; i++) {
		if (t <= kStops[i + 1].t) {
			int k = (t - kStops[i].t) * 256 / (kStops[i + 1].t - kStops[i].t);
			return TEX32_PACK_RGB(kStops[i].r + (kStops[i + 1].r - kStops[i].r) * k / 256,
			                      kStops[i].g + (kStops[i + 1].g - kStops[i].g) * k / 256,
			                      kStops[i].b + (kStops[i + 1].b - kStops[i].b) * k / 256);
		}
	}
	return TEX32_PACK_RGB(255, 90, 60);
}

} // anonymous namespace

void Painter::blendPixel(int x, int y, uint32 rgba) {
	Graphics::ManagedSurface *ms = _surf->getRawSurface();
	if (x < 0 || y < 0 || x >= ms->w || y >= ms->h)
		return;
	int a = TEX32_A(rgba);
	if (a == 0)
		return;
	const Graphics::PixelFormat &fmt = ms->format;
	uint8 r = TEX32_R(rgba), g = TEX32_G(rgba), b = TEX32_B(rgba);
	if (a < 255) {
		uint32 old = fmt.bytesPerPixel == 4 ? *(const uint32 *)ms->getBasePtr(x, y) : *(const uint16 *)ms->getBasePtr(x, y);
		uint8 or_, og, ob;
		fmt.colorToRGB(old, or_, og, ob);
		r = (r * a + or_ * (255 - a)) / 255;
		g = (g * a + og * (255 - a)) / 255;
		b = (b * a + ob * (255 - a)) / 255;
	}
	uint32 c = fmt.RGBToColor(r, g, b);
	if (fmt.bytesPerPixel == 4)
		*(uint32 *)ms->getBasePtr(x, y) = c;
	else
		*(uint16 *)ms->getBasePtr(x, y) = (uint16)c;
}

void Painter::paintMaskedGlyph(const ShapeFrame *f, int left, int top, int lineTop, int lineH, uint32 tint) {
	// left/top: where the frame's top-left pixel goes. The gradient runs
	// over the whole line (lineTop, lineH) so every letter matches.
	const int alpha = tint ? TEX32_A(tint) : 255;
	const int a = alpha ? alpha : 255;
	for (int pass = 0; pass < 2; pass++) {
		for (int y = 0; y < f->_height; y++) {
			for (int x = 0; x < f->_width; x++) {
				if (!f->hasPoint(x - f->_xoff, y - f->_yoff))
					continue;
				int px = left + x, py = top + y;
				if (pass == 0) {
					blendPixel(px + 1, py + 1, TEX32_PACK_RGBA(0, 0, 0, a));
				} else {
					uint32 c = tint ? (tint & 0x00FFFFFF) : titleGradient(py - lineTop, lineH);
					blendPixel(px, py, (c & 0x00FFFFFF) | ((uint32)a << 24));
				}
			}
		}
	}
}

int Painter::text(int font, const Common::String &str, int x, int y, Align align, uint32 tint) {
	FontMetrics &m = metrics(font);
	if (!m.font)
		return 0;
	int w = textWidth(font, str);
	if (align == kAlignCenter)
		x -= w / 2;
	else if (align == kAlignRight)
		x -= w;
	int baseline = y + m.ascent;
	for (uint i = 0; i < str.size(); i++) {
		const ShapeFrame *f;
		int fn;
		int adv = glyphAdvance(m, str[i], &f, &fn);
		if (m.masked) {
			if (f && f->_width > 0 && str[i] != ' ' && m.trimL[fn] >= 0) {
				paintMaskedGlyph(f, x - m.trimL[fn], baseline - f->_yoff, y, m.height, tint);
			}
		} else if (f && f->_width > 0 && str[i] != ' ') {
			if (tint)
				_surf->PaintHighlight(m.font, fn, x, baseline, false, false, tint);
			else
				_surf->Paint(m.font, fn, x, baseline);
		}
		x += adv;
	}
	return w;
}

int Painter::textWrapped(int font, const Common::String &str, int x, int y, int w, uint32 tint, int lineGap) {
	const int lh = fontHeight(font) + lineGap;
	int cy = y;
	uint pos = 0;
	while (pos < str.size()) {
		// Take words until the line is full or a newline comes.
		Common::String line;
		uint lineEnd = pos;
		uint i = pos;
		while (i <= str.size()) {
			if (i == str.size() || str[i] == ' ' || str[i] == '\n') {
				Common::String candidate(str.c_str() + pos, i - pos);
				if (!line.empty() && textWidth(font, candidate) > w)
					break;
				line = candidate;
				lineEnd = i;
				if (i == str.size() || str[i] == '\n')
					break;
			}
			i++;
		}
		if (line.empty() && lineEnd == pos) {
			// A single word wider than the line: let it overflow.
			while (lineEnd < str.size() && str[lineEnd] != ' ' && str[lineEnd] != '\n')
				lineEnd++;
			line = Common::String(str.c_str() + pos, lineEnd - pos);
		}
		text(font, line, x, cy, kAlignLeft, tint);
		cy += lh;
		pos = lineEnd;
		if (pos < str.size() && (str[pos] == ' ' || str[pos] == '\n'))
			pos++;
	}
	return cy - y;
}

// ---------------------------------------------------------------------------
// Primitives
// ---------------------------------------------------------------------------

Painter::Painter(RenderSurface *surf) : _surf(surf), _time(0) {
	Common::Rect32 d = surf->getSurfaceDims();
	_w = d.width();
	_h = d.height();
}

void Painter::fill(const Common::Rect &r, uint32 col) {
	if (!r.isEmpty())
		_surf->fill32(col, r.left, r.top, r.width(), r.height());
}

void Painter::blend(const Common::Rect &r, uint32 col) {
	if (!r.isEmpty())
		_surf->fillBlended(col, Common::Rect32(r.left, r.top, r.right, r.bottom));
}

void Painter::hline(int x1, int x2, int y, uint32 col) {
	if (x2 > x1)
		_surf->fill32(col, x1, y, x2 - x1, 1);
}

void Painter::vline(int x, int y1, int y2, uint32 col) {
	if (y2 > y1)
		_surf->fill32(col, x, y1, 1, y2 - y1);
}

void Painter::frame(const Common::Rect &r, uint32 col) {
	hline(r.left, r.right, r.top, col);
	hline(r.left, r.right, r.bottom - 1, col);
	vline(r.left, r.top, r.bottom, col);
	vline(r.right - 1, r.top, r.bottom, col);
}

void Painter::brackets(const Common::Rect &r, uint32 col, int len) {
	len = MIN<int>(len, MIN(r.width(), r.height()) / 2);
	// Two pixels thick, like the HUD's corner marks.
	for (int t = 0; t < 2; t++) {
		hline(r.left, r.left + len, r.top + t, col);
		vline(r.left + t, r.top, r.top + len, col);
		hline(r.right - len, r.right, r.top + t, col);
		vline(r.right - 1 - t, r.top, r.top + len, col);
		hline(r.left, r.left + len, r.bottom - 1 - t, col);
		vline(r.left + t, r.bottom - len, r.bottom, col);
		hline(r.right - len, r.right, r.bottom - 1 - t, col);
		vline(r.right - 1 - t, r.bottom - len, r.bottom, col);
	}
}

void Painter::hudBox(const Common::Rect &r) {
	// Index n of CruXFormPal is dst * (256 - 140) / 256 + c with c = 48, 24
	// or 10: the same as blending towards c * 256 / 140 at alpha 140.
	const uint32 light = rgba(88, 88, 88, 140), body = rgba(44, 44, 44, 140), dark = rgba(18, 18, 18, 140);
	if (r.width() < 3 || r.height() < 3)
		return;
	blend(Common::Rect(r.left, r.top, r.right, r.top + 1), light);
	blend(Common::Rect(r.left, r.top + 1, r.left + 1, r.bottom - 1), light);
	blend(Common::Rect(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1), body);
	blend(Common::Rect(r.right - 1, r.top + 1, r.right, r.bottom - 1), dark);
	blend(Common::Rect(r.left, r.bottom - 1, r.right, r.bottom), dark);
}

void Painter::scanlines(const Common::Rect &r, int alpha) {
	for (int y = r.top + 1; y < r.bottom; y += 2)
		blend(Common::Rect(r.left, y, r.right, y + 1), rgba(0, 0, 0, alpha));
}

void Painter::techBackdrop(const Common::Rect &r) {
	fill(r, rgb(4, 3, 4));
	// Faint red grid, brighter every fourth line.
	for (int x = r.left + ((16 - r.left % 16) % 16), i = 0; x < r.right; x += 16, i++)
		vline(x, r.top, r.bottom, (x / 16) % 4 == 0 ? rgb(0x2C, 0x06, 0x05) : rgb(0x16, 0x04, 0x04));
	for (int y = r.top + ((16 - r.top % 16) % 16); y < r.bottom; y += 16)
		hline(r.left, r.right, y, (y / 16) % 4 == 0 ? rgb(0x2C, 0x06, 0x05) : rgb(0x16, 0x04, 0x04));
	scanlines(r, 90);
}

void Painter::panel(const Common::Rect &r, bool bright) {
	blend(r, rgba(0, 0, 0, bright ? 220 : 190));
	scanlines(Common::Rect(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1), 40);
	frame(r, kColRedDark);
	frame(Common::Rect(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2), rgb(0x24, 0x06, 0x04));
	brackets(r, bright ? kColRedBright : kColRed, 10);
}

void Painter::panelHeader(const Common::Rect &r, const Common::String &title) {
	// A red bar that fades to the right, the title on it in light text.
	const int steps = 16;
	for (int i = 0; i < steps; i++) {
		int x1 = r.left + r.width() * i / steps;
		int x2 = r.left + r.width() * (i + 1) / steps;
		int a = 200 - i * 10;
		blend(Common::Rect(x1, r.top, x2, r.bottom), rgba(0x90, 0x10, 0x08, a));
	}
	hline(r.left, r.right, r.bottom - 1, kColRed);
	fill(Common::Rect(r.left, r.top, r.left + 3, r.bottom), kColRedBright);
	text(kFontItem, title, r.left + 10, r.top + (r.height() - fontHeight(kFontItem)) / 2 + 1, kAlignLeft,
	     rgba(0xFF, 0xE8, 0xC8, 0x90));
}

void Painter::focusBar(const Common::Rect &r) {
	// Pulses gently so the selection is easy to find from the couch.
	int phase = (int)(_time / 16) % 64;
	int pulse = phase < 32 ? phase : 63 - phase; // 0..31
	blend(r, rgba(0xA0, 0x18, 0x0C, 70 + pulse * 2));
	frame(r, rgb(0x70 + pulse * 3, 0x10, 0x08));
	fill(Common::Rect(r.left, r.top, r.left + 3, r.bottom), kColRedBright);
	brackets(Common::Rect(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2), kColRedBright, 6);
	// Chevron pointing at the entry.
	int cy = r.top + r.height() / 2;
	for (int i = 0; i < 4; i++)
		vline(r.left - 8 + i, cy - 3 + i, cy + 4 - i, kColRedBright);
}

void Painter::slider(const Common::Rect &r, int value, int min, int max, bool focused) {
	fill(r, rgb(6, 4, 4));
	frame(r, focused ? kColRed : kColRedDark);
	int inner = r.width() - 6;
	int filled = max > min ? inner * (value - min) / (max - min) : 0;
	// Segmented like the original options screen's bars.
	for (int x = 0; x < inner; x += 3) {
		uint32 col;
		if (x < filled)
			col = focused ? rgb(0x70, 0xF0, 0x60) : rgb(0x30, 0xB0, 0x30);
		else
			col = rgb(0x14, 0x30, 0x14);
		fill(Common::Rect(r.left + 3 + x, r.top + 3, r.left + 3 + x + 2, r.bottom - 3), col);
	}
}

void Painter::shape(Shape *s, uint32 frameNum, int x, int y) {
	if (!s)
		return;
	const ShapeFrame *f = s->getFrame(frameNum);
	if (!f)
		return;
	_surf->Paint(s, frameNum, x + f->_xoff, y + f->_yoff);
}

void Painter::shapeHalf(Shape *s, uint32 frameNum, int x, int y) {
	if (!s)
		return;
	const ShapeFrame *f = s->getFrame(frameNum);
	if (!f || f->_width <= 0 || f->_height <= 0)
		return;
	const int w = f->_width, h = f->_height;
	const Graphics::PixelFormat &fmt = _surf->getRawSurface()->format;
	RenderSurface tmp(w, h, fmt);
	// Paint the frame over a key colour; the key marks its see-through pixels.
	tmp.fill32(TEX32_PACK_RGBA(0xFF, 0x00, 0xFF, 0xFF), 0, 0, w, h);
	tmp.Paint(s, frameNum, f->_xoff, f->_yoff);
	const uint32 key = fmt.RGBToColor(0xFF, 0x00, 0xFF);
	Graphics::ManagedSurface *src = tmp.getRawSurface();
	int32 ox, oy;
	_surf->GetOrigin(ox, oy);
	for (int by = 0; by < (h + 1) / 2; by++) {
		for (int bx = 0; bx < (w + 1) / 2; bx++) {
			int n = 0, r = 0, g = 0, b = 0;
			for (int dy = 0; dy < 2; dy++) {
				for (int dx = 0; dx < 2; dx++) {
					const int sx = bx * 2 + dx, sy = by * 2 + dy;
					if (sx >= w || sy >= h)
						continue;
					const uint32 c = fmt.bytesPerPixel == 4 ? *(const uint32 *)src->getBasePtr(sx, sy) : *(const uint16 *)src->getBasePtr(sx, sy);
					if (c == key)
						continue;
					uint8 cr, cg, cb;
					fmt.colorToRGB(c, cr, cg, cb);
					r += cr; g += cg; b += cb;
					n++;
				}
			}
			if (n)
				blendPixel(ox + x + bx, oy + y + by, rgba(r / n, g / n, b / n, n >= 3 ? 255 : n * 80));
		}
	}
}

Common::Point Painter::shapeSize(Shape *s, uint32 frameNum) {
	if (!s)
		return Common::Point();
	const ShapeFrame *f = s->getFrame(frameNum);
	if (!f)
		return Common::Point();
	return Common::Point(f->_width, f->_height);
}

// ---------------------------------------------------------------------------
// Button glyphs
// ---------------------------------------------------------------------------

static const int kGlyphH = 13;

// Controller button art, drawn from scratch for each controller family.
// Positions follow SDL: A/B/X/Y here mean the south/east/west/north
// buttons, whatever is printed on them.

void Painter::disc(int cx, int cy, int r, uint32 col, uint32 rim) {
	for (int dy = -r; dy <= r; dy++) {
		int dx = 0;
		while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r)
			dx++;
		hline(cx - dx, cx + dx + 1, cy + dy, rim);
		if (dx > 0)
			hline(cx - dx + 1, cx + dx, cy + dy, col);
	}
}

void Painter::line(int x0, int y0, int x1, int y1, uint32 col) {
	int dx = ABS(x1 - x0), sx = x0 < x1 ? 1 : -1;
	int dy = -ABS(y1 - y0), sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	for (;;) {
		fill(Common::Rect(x0, y0, x0 + 1, y0 + 1), col);
		if (x0 == x1 && y0 == y1)
			break;
		int e2 = 2 * err;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

static const char *shoulderLabel(Glyph g, PadStyle style) {
	const bool left = g == kGlyphLB;
	switch (style) {
	case kPadPlayStation: return left ? "L1" : "R1";
	case kPadNintendo: return left ? "L" : "R";
	default: return left ? "LB" : "RB";
	}
}

int Painter::glyphWidth(Glyph g, const Common::String &keyLabel) {
	switch (g) {
	case kGlyphA: case kGlyphB: case kGlyphX: case kGlyphY: case kGlyphDpad:
		return kGlyphH;
	case kGlyphLB: case kGlyphRB:
		return MAX(kGlyphH, textWidth(kFontSmall, shoulderLabel(g, padStyle())) + 8);
	case kGlyphStart:
		return 17;
	case kGlyphKey:
	default:
		return MAX(kGlyphH, textWidth(kFontSmall, keyLabel) + 8);
	}
}

int Painter::glyph(Glyph g, int x, int y, const Common::String &keyLabel) {
	const int w = glyphWidth(g, keyLabel);
	const int h = kGlyphH;
	const PadStyle style = padStyle();
	const bool face = g == kGlyphA || g == kGlyphB || g == kGlyphX || g == kGlyphY;
	if (face) {
		const int r = h / 2;
		const int cx = x + r, cy = y + r;
		const uint32 rim = rgb(0x10, 0x10, 0x10);
		if (style == kPadPlayStation) {
			// Dark button with the coloured shape.
			disc(cx, cy, r, rgb(0x26, 0x26, 0x2C), rim);
			switch (g) {
			case kGlyphA: { // cross
				const uint32 c = rgb(0x80, 0xB4, 0xF0);
				line(cx - 3, cy - 3, cx + 3, cy + 3, c);
				line(cx - 2, cy - 3, cx + 3, cy + 2, c);
				line(cx + 3, cy - 3, cx - 3, cy + 3, c);
				line(cx + 2, cy - 3, cx - 3, cy + 2, c);
				break;
			}
			case kGlyphB: { // circle
				const uint32 c = rgb(0xFF, 0x68, 0x68);
				// A 1px ring, radius 3.5.
				static const char *const kRing[] = {
					"..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.."
				};
				for (int ry = 0; ry < 7; ry++)
					for (int rx = 0; rx < 7; rx++)
						if (kRing[ry][rx] == '#')
							fill(Common::Rect(cx - 3 + rx, cy - 3 + ry, cx - 2 + rx, cy - 2 + ry), c);
				break;
			}
			case kGlyphX: // square
				frame(Common::Rect(cx - 3, cy - 3, cx + 4, cy + 4), rgb(0xF0, 0x90, 0xD8));
				break;
			default: { // triangle
				const uint32 c = rgb(0x48, 0xE0, 0xB8);
				line(cx, cy - 4, cx - 4, cy + 3, c);
				line(cx, cy - 4, cx + 4, cy + 3, c);
				line(cx - 4, cy + 3, cx + 4, cy + 3, c);
				break;
			}
			}
			return w;
		}
		uint32 col;
		const char *letter;
		if (style == kPadNintendo) {
			// Grey buttons; the letters sit where Nintendo prints them.
			col = rgb(0x48, 0x48, 0x50);
			letter = g == kGlyphA ? "B" : g == kGlyphB ? "A" : g == kGlyphX ? "Y" : "X";
		} else {
			switch (g) {
			case kGlyphA: col = rgb(0x2A, 0x9C, 0x2A); letter = "A"; break;
			case kGlyphB: col = rgb(0xC0, 0x24, 0x18); letter = "B"; break;
			case kGlyphX: col = rgb(0x28, 0x5C, 0xC8); letter = "X"; break;
			default: col = rgb(0xC8, 0xA0, 0x1C); letter = "Y"; break;
			}
		}
		disc(cx, cy, r, col, rim);
		text(kFontSmall, letter, cx + 1, y + (h - fontHeight(kFontSmall)) / 2 + 1, kAlignCenter, rgba(0xFF, 0xFF, 0xFF, 0xF0));
		return w;
	}
	if (g == kGlyphDpad) {
		const int c = x + w / 2, m = y + h / 2;
		fill(Common::Rect(c - 2, y, c + 3, y + h), rgb(0x60, 0x60, 0x68));
		fill(Common::Rect(x, m - 2, x + w, m + 3), rgb(0x60, 0x60, 0x68));
		fill(Common::Rect(c - 1, m - 1, c + 2, m + 2), rgb(0x20, 0x20, 0x24));
		return w;
	}
	Common::Rect r(x, y, x + w, y + h);
	if (g == kGlyphStart) {
		if (style == kPadNintendo) {
			// The round + button.
			const int cx = x + w / 2, cy = y + h / 2;
			disc(cx, cy, h / 2, rgb(0x30, 0x30, 0x36), rgb(0x80, 0x80, 0x88));
			fill(Common::Rect(cx - 3, cy, cx + 4, cy + 1), rgb(0xF0, 0xF0, 0xF0));
			fill(Common::Rect(cx, cy - 3, cx + 1, cy + 4), rgb(0xF0, 0xF0, 0xF0));
			return w;
		}
		// Xbox menu / PlayStation options: three lines on a small cap.
		fill(r, rgb(0x30, 0x30, 0x36));
		frame(r, rgb(0x80, 0x80, 0x88));
		for (int i = 0; i < 3; i++)
			fill(Common::Rect(x + 5, y + 4 + i * 2, x + w - 5, y + 5 + i * 2), rgb(0xF0, 0xF0, 0xF0));
		return w;
	}
	const char *label = keyLabel.c_str();
	if (g == kGlyphLB || g == kGlyphRB)
		label = shoulderLabel(g, style);
	fill(r, rgb(0x30, 0x30, 0x36));
	frame(r, rgb(0x80, 0x80, 0x88));
	hline(r.left + 1, r.right - 1, r.bottom - 2, rgb(0x18, 0x18, 0x1C));
	text(kFontSmall, label, x + w / 2 + 1, y + (h - fontHeight(kFontSmall)) / 2, kAlignCenter, rgba(0xFF, 0xFF, 0xFF, 0xE0));
	return w;
}

// ---------------------------------------------------------------------------
// Scaling
// ---------------------------------------------------------------------------

CanvasMetrics canvasFor(int screenW, int screenH) {
	CanvasMetrics m;
	m.scale = MAX(1, MIN(screenW / 640, screenH / 480));
	m.width = screenW / m.scale;
	m.height = screenH / m.scale;
	m.offsetX = (screenW - m.width * m.scale) / 2;
	m.offsetY = (screenH - m.height * m.scale) / 2;
	return m;
}

template<typename T>
static void scaleBlitT(const Graphics::ManagedSurface &src, Graphics::ManagedSurface &dst, int s, int ox, int oy) {
	const int sw = src.w, sh = src.h;
	for (int y = 0; y < sh; y++) {
		const T *in = (const T *)src.getBasePtr(0, y);
		int dy0 = oy + y * s;
		if (dy0 >= dst.h)
			break;
		T *out = (T *)dst.getBasePtr(0, dy0);
		for (int x = 0; x < sw; x++) {
			int dx = ox + x * s;
			if (dx + s > dst.w)
				break;
			T px = in[x];
			for (int k = 0; k < s; k++)
				out[dx + k] = px;
		}
		const int rowBytes = MIN<int>(sw * s, dst.w - ox) * sizeof(T);
		for (int k = 1; k < s && dy0 + k < dst.h; k++)
			memcpy(dst.getBasePtr(ox, dy0 + k), dst.getBasePtr(ox, dy0), rowBytes);
	}
}

void scaleBlit(RenderSurface *src, RenderSurface *dst, int scale, int ox, int oy) {
	Graphics::ManagedSurface *s = src->getRawSurface();
	Graphics::ManagedSurface *d = dst->getRawSurface();
	if (s->format.bytesPerPixel == 4)
		scaleBlitT<uint32>(*s, *d, scale, ox, oy);
	else
		scaleBlitT<uint16>(*s, *d, scale, ox, oy);
}

template<typename T>
static void downSampleT(const Graphics::ManagedSurface &screen, Graphics::ManagedSurface &canvas, int s, int ox, int oy) {
	for (int y = 0; y < canvas.h; y++) {
		int sy = MIN<int>(oy + y * s + s / 2, screen.h - 1);
		const T *in = (const T *)screen.getBasePtr(0, sy);
		T *out = (T *)canvas.getBasePtr(0, y);
		for (int x = 0; x < canvas.w; x++)
			out[x] = in[MIN<int>(ox + x * s + s / 2, screen.w - 1)];
	}
}

void downSample(RenderSurface *screen, RenderSurface *canvas, int scale, int ox, int oy) {
	Graphics::ManagedSurface *s = screen->getRawSurface();
	Graphics::ManagedSurface *c = canvas->getRawSurface();
	if (s->format.bytesPerPixel == 4)
		downSampleT<uint32>(*s, *c, scale, ox, oy);
	else
		downSampleT<uint16>(*s, *c, scale, ox, oy);
}

} // End of namespace UI
} // End of namespace Templar
