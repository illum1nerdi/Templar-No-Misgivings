/* Templar: No Misgivings
 *
 * The accuracy reticle drawn from shapes (see reticle-art.h).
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

#include "game/reticle-art.h"

#include <math.h>

namespace Templar {

// The layout at 100%, in game pixels from the centre (the original's frame 5:
// outer ring about 10 out, inner ring 4.5, ticks across the outer ring to
// the frame's edge, 12 out).
static const double kOuterR = 10.0;
static const double kInnerR = 4.5;
static const double kStroke = 1.6;
static const double kInnerStroke = 1.2; // the inner ring a quarter thinner (Illuminerdi)
static const double kTickIn = 7.0;   // ticks run from here...
static const double kTickOut = 12.0; // ...to here
static const double kTickW = 1.6;

// Colours: the Silencer's red, a dark and a light shade of it, the rim.
static const double kRed[3] = { 208, 34, 24 };
static const double kDark[3] = { 96, 10, 8 };
static const double kLight[3] = { 255, 128, 96 };
static const double kRim[3] = { 24, 2, 2 };
static const double kRimAlpha = 0.75;

static double clamp01(double v) {
	return v < 0 ? 0 : (v > 1 ? 1 : v);
}

// Signed distance to a box (centre bx, by, half sizes hx, hy).
static double boxDist(double x, double y, double bx, double by, double hx, double hy) {
	const double dx = fabs(x - bx) - hx, dy = fabs(y - by) - hy;
	const double ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
	const double inside = dx > dy ? dx : dy;
	return sqrt(ox * ox + oy * oy) + (inside < 0 ? inside : 0);
}

static double rimWidth(double scale) {
	// About half a game pixel of dark rim, never under one image pixel.
	const double r = scale * 0.5;
	return r < 1.0 ? 1.0 : r;
}

double reticleHalfExtent(double sizePct, double scale) {
	const double s = sizePct / 100.0;
	return kTickOut * s + kTickW + rimWidth(scale) / scale + 2.0 / scale;
}

void drawReticle(ReticleImage &img, double sizePct, double scale, double fracX, double fracY) {
	const double k = sizePct / 100.0 * scale; // image px per layout unit
	const double half = reticleHalfExtent(sizePct, scale) * scale;
	const int n = (int)ceil(half) + 1;
	img.w = img.h = 2 * n + 1;
	img.cx = n + fracX;
	img.cy = n + fracY;
	img.px.assign((size_t)img.w * img.h, 0);

	const double ro = kOuterR * k, ri = kInnerR * k;
	// Strokes scale with the reticle, but stay at least a pixel wide.
	// Lines keep their width at every size (Illuminerdi): only the layout
	// grows, so a big reticle isn't a heavier one. They follow the screen's
	// scale, but stay at least about a pixel wide.
	const double ws = fmax(kStroke * scale, 1.2) / 2, wsi = fmax(kInnerStroke * scale, 1.0) / 2,
	             wt = fmax(kTickW * scale, 1.2) / 2;
	const double ti = kTickIn * k, to = kTickOut * k;
	const double tm = (ti + to) / 2, th = (to - ti) / 2;
	const double rim = rimWidth(scale);
	const double lightR = to; // shading runs across the whole reticle

	for (int y = 0; y < img.h; y++) {
		for (int x = 0; x < img.w; x++) {
			const double dx = x + 0.5 - img.cx, dy = y + 0.5 - img.cy;
			const double d = sqrt(dx * dx + dy * dy);
			// Distance to each part, and how far into its stroke (0 = middle,
			// 1 = edge) for the rounded look.
			double f = fabs(d - ro) - ws, across = fabs(d - ro) / ws;
			const double fi = fabs(d - ri) - wsi;
			if (fi < f) {
				f = fi;
				across = fabs(d - ri) / wsi;
			}
			const double ticks[4] = {
				boxDist(dx, dy, 0, -tm, wt, th), boxDist(dx, dy, 0, tm, wt, th),
				boxDist(dx, dy, -tm, 0, th, wt), boxDist(dx, dy, tm, 0, th, wt),
			};
			for (int i = 0; i < 4; i++) {
				if (ticks[i] < f) {
					f = ticks[i];
					across = (i < 2 ? fabs(dx) : fabs(dy)) / wt;
				}
			}
			const double fill = clamp01(0.5 - f);
			const double edge = clamp01(0.5 - (f - rim)) * kRimAlpha;
			const double a = fill > edge ? fill : edge;
			if (a <= 0.0)
				continue;
			// Light from the top left across the reticle, and a tube's
			// highlight down the middle of each stroke.
			const double light = clamp01(0.5 + (-dx - dy) / (2.0 * 1.41421356 * lightR));
			const double tube = 1.0 - clamp01(across) * clamp01(across);
			double c[3];
			for (int i = 0; i < 3; i++) {
				const double base = kDark[i] + (kRed[i] - kDark[i]) * (0.35 + 0.65 * tube);
				const double lit = base + (kLight[i] - base) * light * light * tube * 0.8;
				const double shade = lit * (0.7 + 0.3 * light);
				c[i] = kRim[i] + (shade - kRim[i]) * (fill / a);
			}
			const uint32_t A = (uint32_t)(a * 255 + 0.5);
			uint32_t px = A << 24;
			for (int i = 0; i < 3; i++) {
				int v = (int)(c[i] + 0.5);
				v = v < 0 ? 0 : (v > 255 ? 255 : v);
				px |= (uint32_t)v << (16 - 8 * i);
			}
			img.px[(size_t)y * img.w + x] = px;
		}
	}
}

} // namespace Templar
