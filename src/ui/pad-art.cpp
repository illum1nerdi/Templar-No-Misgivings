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

#include <math.h>

namespace Templar {
namespace UI {

// The design space: 400 units wide, centre line x = 200, from y = kTop to
// kTop + kHeight. Each body is its right half as cubic Bezier segments from
// the top centre round to the bottom centre; the left half is the mirror.
static const float kWidth = 400.0f, kTop = 18.0f, kHeight = 252.0f;

struct Cubic { float c1x, c1y, c2x, c2y, x, y; };

struct ArtShape {
	float startY;
	Cubic half[6];
	float lStickX, lStickY, rStickX, rStickY;
	float dpadX, dpadY;
	float faceX, faceY;
	float backX, backY, startX, startY2;
	bool touchPad;
};

// Offset sticks (Xbox and Nintendo layouts).
static const ArtShape kOffset = {
	50,
	{
		{ 250, 50, 286, 42, 318, 44 },   // top edge to the shoulder
		{ 350, 46, 368, 66, 378, 96 },   // shoulder round to the outer side
		{ 390, 134, 394, 196, 386, 230 }, // down the grip
		{ 380, 258, 348, 264, 330, 248 }, // the grip's end
		{ 316, 234, 306, 206, 288, 192 }, // up the inside of the grip
		{ 266, 178, 232, 180, 200, 180 }  // the bridge
	},
	128, 104, 248, 150,
	154, 150,
	284, 104,
	176, 104, 224, 104,
	false
};

// Sticks side by side and a touch pad (PlayStation layout).
static const ArtShape kSideBySide = {
	50,
	{
		{ 250, 50, 290, 46, 318, 46 },
		{ 348, 46, 366, 58, 374, 84 },
		{ 386, 126, 398, 194, 394, 232 },
		{ 390, 262, 358, 270, 340, 252 },
		{ 324, 236, 314, 208, 298, 194 },
		{ 278, 178, 240, 178, 200, 178 }
	},
	152, 156, 248, 156,
	108, 104,
	292, 104,
	128, 66, 272, 66,
	true
};

static const ArtShape &shapeFor(PadStyle style) {
	return style == kPadPlayStation ? kSideBySide : kOffset;
}

static const float kFaceGap = 21.0f;   // face button centre to the cluster's centre
static const float kStickR = 21.0f;

int padArtHeight(int width) {
	return (int)(width * kHeight / kWidth + 0.5f);
}

Common::Point padArtSpot(PadStyle style, int spot, int x, int y, int width) {
	const ArtShape &a = shapeFor(style);
	float u = 200, v = 100;
	switch (spot) {
	case kArtLT: u = 74; v = 24; break;
	case kArtRT: u = 326; v = 24; break;
	case kArtLB: u = 62; v = 44; break;
	case kArtRB: u = 338; v = 44; break;
	case kArtLStick: u = a.lStickX; v = a.lStickY; break;
	case kArtRStick: u = a.rStickX; v = a.rStickY; break;
	case kArtDpad: u = a.dpadX; v = a.dpadY; break;
	case kArtDUp: u = a.dpadX; v = a.dpadY - 13; break;
	case kArtDDown: u = a.dpadX; v = a.dpadY + 13; break;
	case kArtDLeft: u = a.dpadX - 13; v = a.dpadY; break;
	case kArtDRight: u = a.dpadX + 13; v = a.dpadY; break;
	case kArtA: u = a.faceX; v = a.faceY + kFaceGap; break;
	case kArtB: u = a.faceX + kFaceGap; v = a.faceY; break;
	case kArtX: u = a.faceX - kFaceGap; v = a.faceY; break;
	case kArtY: u = a.faceX; v = a.faceY - kFaceGap; break;
	case kArtLSUp: u = a.lStickX; v = a.lStickY - 10; break;
	case kArtLSDown: u = a.lStickX; v = a.lStickY + 10; break;
	case kArtLSLeft: u = a.lStickX - 10; v = a.lStickY; break;
	case kArtLSRight: u = a.lStickX + 10; v = a.lStickY; break;
	case kArtBack: u = a.backX; v = a.backY; break;
	case kArtStart: u = a.startX; v = a.startY2; break;
	default: break;
	}
	const float s = width / kWidth;
	return Common::Point(x + (int)floorf(u * s), y + (int)floorf((v - kTop) * s));
}

// ---------------------------------------------------------------------------
// Rendering: signed distances in design units, turned into pixel coverage.
// ---------------------------------------------------------------------------

struct Pt { float x, y; };

static void outline(const ArtShape &a, Common::Array<Pt> &pts) {
	const int steps = 14;
	Common::Array<Pt> right;
	Pt cur = { 200, a.startY };
	right.push_back(cur);
	for (const Cubic &c : a.half) {
		for (int i = 1; i <= steps; i++) {
			const float t = (float)i / steps, m = 1 - t;
			Pt q;
			q.x = m * m * m * cur.x + 3 * m * m * t * c.c1x + 3 * m * t * t * c.c2x + t * t * t * c.x;
			q.y = m * m * m * cur.y + 3 * m * m * t * c.c1y + 3 * m * t * t * c.c2y + t * t * t * c.y;
			right.push_back(q);
		}
		cur.x = c.x;
		cur.y = c.y;
	}
	pts = right;
	for (int i = (int)right.size() - 2; i > 0; i--) {
		Pt q = { 400 - right[i].x, right[i].y };
		pts.push_back(q);
	}
}

static float polyDist(const Common::Array<Pt> &poly, float x, float y) {
	float best = 1e9f;
	bool inside = false;
	const uint n = poly.size();
	for (uint i = 0, j = n - 1; i < n; j = i++) {
		const Pt &a = poly[j], &b = poly[i];
		const float ex = b.x - a.x, ey = b.y - a.y;
		const float wx = x - a.x, wy = y - a.y;
		const float len2 = ex * ex + ey * ey;
		const float t = len2 > 0 ? CLIP((wx * ex + wy * ey) / len2, 0.0f, 1.0f) : 0.0f;
		const float dx = wx - ex * t, dy = wy - ey * t;
		best = MIN(best, dx * dx + dy * dy);
		if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) * ex / ey)
			inside = !inside;
	}
	const float d = sqrtf(best);
	return inside ? -d : d;
}

static float boxDist(float x, float y, float cx, float cy, float hw, float hh, float r) {
	const float qx = fabsf(x - cx) - hw + r, qy = fabsf(y - cy) - hh + r;
	const float ox = MAX(qx, 0.0f), oy = MAX(qy, 0.0f);
	return sqrtf(ox * ox + oy * oy) + MIN(MAX(qx, qy), 0.0f) - r;
}

static float circleDist(float x, float y, float cx, float cy, float r) {
	return sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r;
}

struct Rgba { float r, g, b, a; };

static Rgba col(int r, int g, int b) { Rgba c = { r / 255.0f, g / 255.0f, b / 255.0f, 1.0f }; return c; }

static void over(Rgba &dst, const Rgba &src, float cov) {
	const float a = src.a * CLIP(cov, 0.0f, 1.0f);
	if (a <= 0)
		return;
	const float out = a + dst.a * (1 - a);
	dst.r = (src.r * a + dst.r * dst.a * (1 - a)) / out;
	dst.g = (src.g * a + dst.g * dst.a * (1 - a)) / out;
	dst.b = (src.b * a + dst.b * dst.a * (1 - a)) / out;
	dst.a = out;
}

/** A filled shape with a 1px outline just inside its edge; d in pixels. */
static void layer(Rgba &dst, float d, const Rgba &fill, const Rgba &edge) {
	over(dst, fill, 0.5f - d);
	over(dst, edge, MIN(0.5f - d, d + 1.5f));
}

struct ArtCache {
	int style = -1, width = 0;
	Common::Array<uint32> px;
	int h = 0;
};

static void render(ArtCache &c, PadStyle style, int width) {
	const ArtShape &a = shapeFor(style);
	const float s = width / kWidth;
	const int h = padArtHeight(width);
	c.style = style;
	c.width = width;
	c.h = h;
	c.px.resize(width * h);

	Common::Array<Pt> body;
	outline(a, body);

	const Rgba edge = col(0x30, 0xC0, 0x48);       // phosphor green
	const Rgba edgeDim = col(0x22, 0x80, 0x34);
	const Rgba part = col(0x2C, 0x2F, 0x36);
	const Rgba well = col(0x0E, 0x0F, 0x12);
	const Rgba cap = col(0x34, 0x37, 0x40);
	const Rgba capEdge = col(0x50, 0x54, 0x5E);
	const Rgba trig = col(0x22, 0x24, 0x2A);

	for (int py = 0; py < h; py++) {
		for (int pxl = 0; pxl < width; pxl++) {
			const float x = (pxl + 0.5f) / s, y = (py + 0.5f) / s + kTop;
			Rgba o = { 0, 0, 0, 0 };
			// Triggers, then bumpers, behind the body.
			for (int side = 0; side < 2; side++) {
				const float mx = side ? x : 400 - x;
				layer(o, boxDist(mx, y, 326, 30, 22, 10, 7) * s, trig, edgeDim);
				layer(o, boxDist(mx, y, 334, 48, 32, 8, 7) * s, part, edgeDim);
			}
			// The body, a little lighter at the top.
			const float shade = CLIP((y - 50) / 200.0f, 0.0f, 1.0f);
			const Rgba bodyCol = { (0x26 - 0x10 * shade) / 255.0f, (0x29 - 0x11 * shade) / 255.0f, (0x30 - 0x13 * shade) / 255.0f, 1.0f };
			layer(o, polyDist(body, x, y) * s, bodyCol, edge);
			if (a.touchPad)
				layer(o, boxDist(x, y, 200, 82, 46, 30, 8) * s, part, edgeDim);
			// Sticks: a well and a cap.
			for (int i = 0; i < 2; i++) {
				const float sx = i ? a.rStickX : a.lStickX, sy = i ? a.rStickY : a.lStickY;
				layer(o, circleDist(x, y, sx, sy, kStickR) * s, well, edgeDim);
				layer(o, circleDist(x, y, sx, sy, 13.5f) * s, cap, capEdge);
				over(o, part, 0.5f - circleDist(x, y, sx, sy, 9.0f) * s);
			}
			// D-pad: a cross.
			{
				const float d = MIN(boxDist(x, y, a.dpadX, a.dpadY, 19, 6.5f, 2),
				                    boxDist(x, y, a.dpadX, a.dpadY, 6.5f, 19, 2));
				layer(o, d * s, cap, edgeDim);
			}
			// Bases for the face buttons (their glyphs go on top).
			for (int i = 0; i < 4; i++) {
				const float fx = a.faceX + (i == 1 ? kFaceGap : i == 3 ? -kFaceGap : 0);
				const float fy = a.faceY + (i == 0 ? -kFaceGap : i == 2 ? kFaceGap : 0);
				layer(o, circleDist(x, y, fx, fy, 10.5f) * s, part, edgeDim);
			}
			// Back and Start.
			layer(o, boxDist(x, y, a.backX, a.backY, 7, 4.5f, 3) * s, cap, edgeDim);
			layer(o, boxDist(x, y, a.startX, a.startY2, 7, 4.5f, 3) * s, cap, edgeDim);
			const uint32 al = (uint32)(CLIP(o.a, 0.0f, 1.0f) * 255 + 0.5f);
			c.px[py * width + pxl] = al ? rgba((int)(o.r * 255 + 0.5f), (int)(o.g * 255 + 0.5f), (int)(o.b * 255 + 0.5f), al) : 0;
		}
	}
}

void paintPadArt(Painter &p, PadStyle style, int x, int y, int width) {
	static ArtCache cache[2];
	ArtCache &c = cache[style == kPadPlayStation ? 1 : 0];
	if (c.width != width || c.style != (int)style)
		render(c, style, width);
	for (int py = 0; py < c.h; py++)
		for (int px = 0; px < width; px++)
			if (c.px[py * width + px])
				p.blendPixel(x + px, y + py, c.px[py * width + px]);
}

void paintPadArtFaces(Painter &p, PadStyle style, int x, int y, int width) {
	// Face buttons: the same glyphs as the prompts.
	static const struct { int spot; Glyph g; } kFaces[] = { { kArtY, kGlyphY }, { kArtX, kGlyphX }, { kArtB, kGlyphB }, { kArtA, kGlyphA } };
	for (const auto &f : kFaces) {
		const Common::Point at = padArtSpot(style, f.spot, x, y, width);
		p.glyph(f.g, at.x - 6, at.y - 6);
	}
}

} // End of namespace UI
} // End of namespace Templar
