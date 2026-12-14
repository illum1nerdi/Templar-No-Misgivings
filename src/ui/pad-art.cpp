/* Templar: No Misgivings
 *
 * The controller drawing on the Controls screen. See pad-art.h.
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

#include "ui/pad-art.h"
#include "ui/ui-draw.h"

#include "common/array.h"
#include "common/util.h"

namespace Templar {
namespace UI {

namespace {

struct PadArtSpotPos { int16 x, y; };

struct PadArtDrawing {
	int w, h;
	const byte *runs;
	uint32 runBytes;
	const PadArtSpotPos *spots; // LT RT LB RB LS RS D-pad Up Down Left Right, A B X Y Back Start
};

#include "ui/pad-art-data.h"

const PadArtDrawing &drawingFor(PadStyle style) {
	switch (style) {
	case kPadPlayStation: return kPlayStation;
	case kPadNintendo: return kNintendo;
	default: return kXbox;
	}
}

/** The drawing's pixels, decoded the first time they're needed. */
const Common::Array<byte> &pixels(PadStyle style) {
	static Common::Array<byte> decoded[3];
	Common::Array<byte> &px = decoded[style == kPadPlayStation ? 1 : style == kPadNintendo ? 2 : 0];
	if (px.empty()) {
		const PadArtDrawing &d = drawingFor(style);
		px.resize(d.w * d.h);
		uint32 at = 0;
		for (uint32 i = 0; i + 1 < d.runBytes && at < px.size(); i += 2)
			for (int n = 0; n < d.runs[i] && at < px.size(); n++)
				px[at++] = d.runs[i + 1];
	}
	return px;
}

/** Where a spot sits in the drawing's own pixels. */
Common::Point rawSpot(const PadArtDrawing &d, int spot) {
	// Stick directions: a little way out from the stick's centre.
	if (spot >= kArtLSUp && spot <= kArtLSRight) {
		const PadArtSpotPos &c = d.spots[kArtLStick];
		const int r = d.w / 26;
		switch (spot) {
		case kArtLSUp: return Common::Point(c.x, c.y - r);
		case kArtLSDown: return Common::Point(c.x, c.y + r);
		case kArtLSLeft: return Common::Point(c.x - r, c.y);
		default: return Common::Point(c.x + r, c.y);
		}
	}
	int i;
	switch (spot) {
	case kArtA: i = 11; break;
	case kArtB: i = 12; break;
	case kArtX: i = 13; break;
	case kArtY: i = 14; break;
	case kArtBack: i = 15; break;
	case kArtStart: i = 16; break;
	default: i = CLIP(spot, 0, 10); break;
	}
	return Common::Point(d.spots[i].x, d.spots[i].y);
}

struct ArtCache {
	int style = -1, width = 0, h = 0;
	Common::Array<uint32> px;
};

void render(ArtCache &c, PadStyle style, int width) {
	const PadArtDrawing &d = drawingFor(style);
	const Common::Array<byte> &src = pixels(style);
	const int h = padArtHeight(style, width);
	c.style = style;
	c.width = width;
	c.h = h;
	c.px.resize(width * h);
	// Each output pixel averages an n x n grid of samples from its footprint.
	const float step = (float)d.w / width;
	const int n = CLIP((int)(step * 2 + 0.999f), 1, 8);
	for (int y = 0; y < h; y++) {
		// The body is lighter at the top, like the menus' panels.
		const float shade = CLIP((float)y / h, 0.0f, 1.0f);
		const float bodyR = 0x2A - 0x12 * shade, bodyG = 0x2D - 0x13 * shade, bodyB = 0x34 - 0x15 * shade;
		for (int x = 0; x < width; x++) {
			float line = 0, body = 0, part = 0;
			for (int sy = 0; sy < n; sy++) {
				const int py = MIN(d.h - 1, (int)((y + (sy + 0.5f) / n) * step));
				for (int sx = 0; sx < n; sx++) {
					const int pxl = MIN(d.w - 1, (int)((x + (sx + 0.5f) / n) * step));
					const byte v = src[py * d.w + pxl];
					line += (v & 15) / 15.0f;
					const int reg = v >> 4;
					body += reg == 1;
					part += reg == 2;
				}
			}
			const float k = 1.0f / (n * n);
			line *= k;
			body *= k;
			part *= k;
			const float fillA = MIN(1.0f, body + part);
			if (fillA <= 0 && line <= 0) {
				c.px[y * width + x] = 0;
				continue;
			}
			// Fill: the body, and the enclosed parts (buttons, sticks) a shade lighter.
			float r = 0, g = 0, b = 0;
			if (fillA > 0) {
				r = (bodyR * body + 0x34 * part) / (body + part);
				g = (bodyG * body + 0x37 * part) / (body + part);
				b = (bodyB * body + 0x40 * part) / (body + part);
			}
			// Lines in phosphor green, made a little bolder when drawn small.
			const float la = MIN(1.0f, line * (step > 3 ? 1.9f : 1.4f));
			const float outA = la + fillA * (1 - la);
			r = (0x30 * la + r * fillA * (1 - la)) / outA;
			g = (0xC0 * la + g * fillA * (1 - la)) / outA;
			b = (0x48 * la + b * fillA * (1 - la)) / outA;
			c.px[y * width + x] = rgba((int)(r + 0.5f), (int)(g + 0.5f), (int)(b + 0.5f), (int)(outA * 255 + 0.5f));
		}
	}
}

} // End of anonymous namespace

int padArtHeight(PadStyle style, int width) {
	const PadArtDrawing &d = drawingFor(style);
	return (width * d.h + d.w / 2) / d.w;
}

Common::Point padArtSpot(PadStyle style, int spot, int x, int y, int width) {
	const PadArtDrawing &d = drawingFor(style);
	const Common::Point p = rawSpot(d, spot);
	return Common::Point(x + p.x * width / d.w, y + p.y * width / d.w);
}

void paintPadArt(Painter &p, PadStyle style, int x, int y, int width) {
	static ArtCache cache;
	if (cache.width != width || cache.style != (int)style)
		render(cache, style, width);
	for (int py = 0; py < cache.h; py++)
		for (int px = 0; px < width; px++)
			if (cache.px[py * width + px])
				p.blendPixel(x + px, y + py, cache.px[py * width + px]);
}

void paintPadArtFaces(Painter &p, PadStyle style, int x, int y, int width) {
	// Face buttons: the same glyphs as the prompts, inside the drawing's circles.
	static const struct { int spot; Glyph g; } kFaces[] = { { kArtY, kGlyphY }, { kArtX, kGlyphX }, { kArtB, kGlyphB }, { kArtA, kGlyphA } };
	for (const auto &f : kFaces) {
		const Common::Point at = padArtSpot(style, f.spot, x, y, width);
		p.glyph(f.g, at.x - 6, at.y - 6);
	}
}

} // End of namespace UI
} // End of namespace Templar
