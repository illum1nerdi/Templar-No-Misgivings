/* Templar: No Misgivings
 *
 * The screen filter setting: how the game's pixels are drawn on a modern
 * display.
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

#include "platform/screen-filter.h"

#include "common/array.h"
#include "common/util.h"
#include "graphics/surface.h"

#include <math.h>
#include <string.h>

namespace Templar {

static const char *const kKeys[kFilterCount] = { "clean", "smooth", "scanlines", "crt" };
static const char *const kLabels[kFilterCount] = { "CLEAN", "SMOOTH", "SCANLINES", "CRT" };
static const char *const kHelp[kFilterCount] = {
	"Sharp, square pixels, as the game draws them.",
	"Blend neighbouring pixels when the picture is scaled up. Softer, less blocky.",
	"A thin dark line under every row of pixels. Needs a zoom of 2x or more.",
	"A 90s PC monitor at 640x480: fine scanlines, an RGB grille and a little glow. Best at 2x zoom or more."
};

int parseScreenFilter(const Common::String &in) {
	Common::String s = in;
	s.trim();
	s.toLowercase();
	for (int i = 0; i < kFilterCount; i++)
		if (s == kKeys[i])
			return i;
	return -1;
}

const char *screenFilterKey(int filter) {
	return kKeys[CLIP<int>(filter, 0, kFilterCount - 1)];
}

const char *screenFilterLabel(int filter) {
	return kLabels[CLIP<int>(filter, 0, kFilterCount - 1)];
}

const char *screenFilterHelp(int filter) {
	return kHelp[CLIP<int>(filter, 0, kFilterCount - 1)];
}

FilterLook screenFilterLook(int filter, int zoomHalves) {
	FilterLook look;
	const bool crt = filter == kFilterCrt;
	look.prescale = CLIP<int>((zoomHalves + 1) / 2, 1, 8);
	const int n = look.prescale;

	// Scanlines: the bottom screen row of each game row is the gap, the row
	// above it a little dimmer at 4x and up, and the top row slightly dimmed
	// at 3x and up so the line of light has rounded edges. A 31 kHz VGA
	// monitor's gaps were thin: CRT's are lighter than plain Scanlines'.
	look.scanlines = n >= 2;
	const int s = crt ? 115 : 140; // how much of the gap row's light goes (of 256)
	for (int k = 0; k < 8; k++)
		look.rows[k] = 256;
	if (look.scanlines) {
		look.rows[n - 1] = 256 - s;
		if (n >= 4)
			look.rows[n - 2] = 256 - s * 3 / 10;
		if (n >= 3)
			look.rows[0] = 256 - s * 3 / 20;
	}

	// Aperture grille: vertical red, green and blue stripes one screen pixel
	// wide. The real thing was finer than a game pixel; to stay a texture
	// rather than a pattern it is kept faint, fainter still at 1.5x.
	look.grille = crt && zoomHalves >= 3;
	const int keep = zoomHalves >= 4 ? 190 : 215; // the other two colours' light (of 255)
	look.mask[0] = 0xFF000000 | 0xFF0000 | (keep << 8) | keep;
	look.mask[1] = 0xFF000000 | (keep << 16) | 0x00FF00 | keep;
	look.mask[2] = 0xFF000000 | (keep << 16) | (keep << 8) | 0x0000FF;

	// Gain makes up for the light the gaps and grille take; bloom is the soft
	// halo a bright pixel had on the glass.
	look.gain = !look.scanlines ? 0 : crt ? 26 : 51;
	if (crt && look.grille)
		look.gain += zoomHalves >= 4 ? 26 : 13;
	look.bloom = crt ? 32 : 0;
	return look;
}

// ---------------------------------------------------------------------------
// The screenshot path. Every step is the same sampling the GPU does.
// ---------------------------------------------------------------------------

struct Tap {
	int a, b, w; // source pixels and the weight of b (0-256)
};

// Linear sampling of srcLen texels stretched over dstLen pixels, edges clamped.
static void linearTaps(int srcLen, int dstLen, Common::Array<Tap> &taps) {
	taps.resize(dstLen);
	for (int u = 0; u < dstLen; u++) {
		const double p = (u + 0.5) * srcLen / dstLen - 0.5;
		const int k = (int)floor(p);
		taps[u].a = CLIP<int>(k, 0, srcLen - 1);
		taps[u].b = CLIP<int>(k + 1, 0, srcLen - 1);
		taps[u].w = (int)((p - k) * 256.0 + 0.5);
	}
}

static inline uint32 lerp(uint32 x, uint32 y, int w) {
	if (w <= 0 || x == y)
		return x;
	if (w >= 256)
		return y;
	const uint32 rb = ((x & 0xFF00FF) * (256 - w) + (y & 0xFF00FF) * w) >> 8;
	const uint32 ag = (((x >> 8) & 0xFF00FF) * (256 - w) + ((y >> 8) & 0xFF00FF) * w) >> 8;
	return (rb & 0xFF00FF) | ((ag & 0xFF00FF) << 8);
}

struct Image {
	int w, h;
	Common::Array<uint32> px;
	void create(int iw, int ih) {
		w = MAX(iw, 1);
		h = MAX(ih, 1);
		px.resize(w * h);
	}
	uint32 *row(int y) { return &px[y * w]; }
	const uint32 *row(int y) const { return &px[y * w]; }
};

static void resample(const Image &src, Image &dst) {
	Common::Array<Tap> tx, ty;
	linearTaps(src.w, dst.w, tx);
	linearTaps(src.h, dst.h, ty);
	for (int y = 0; y < dst.h; y++) {
		const uint32 *s0 = src.row(ty[y].a), *s1 = src.row(ty[y].b);
		uint32 *out = dst.row(y);
		for (int x = 0; x < dst.w; x++) {
			const Tap &t = tx[x];
			out[x] = lerp(lerp(s0[t.a], s0[t.b], t.w), lerp(s1[t.a], s1[t.b], t.w), ty[y].w);
		}
	}
}

static inline int chan(uint32 p, int shift) {
	return (p >> shift) & 0xFF;
}

void applyScreenFilter(const FilterLook &look, const Graphics::Surface &src,
                       Graphics::Surface &dst, int rx, int ry, int rw, int rh) {
	if (rw <= 0 || rh <= 0 || src.w <= 0 || src.h <= 0)
		return;
	const int n = look.prescale;

	// The game at n x its size, hard pixels, scanline rows darkened.
	Image pre;
	pre.create(src.w * n, src.h * n);
	for (int y = 0; y < pre.h; y++) {
		const uint32 *s = (const uint32 *)src.getBasePtr(0, y / n);
		const int m = look.rows[y % n];
		uint32 *out = pre.row(y);
		for (int x = 0; x < pre.w; x++) {
			const uint32 p = s[x / n];
			if (m >= 256) {
				out[x] = p;
			} else {
				const uint32 rb = ((p & 0xFF00FF) * m) >> 8;
				const uint32 g = ((p & 0x00FF00) * m) >> 8;
				out[x] = (rb & 0xFF00FF) | (g & 0x00FF00);
			}
		}
	}
	Image base;
	base.create(rw, rh);
	resample(pre, base);
	pre.px.clear();

	// Bloom: the game (without scanlines) halved three times, then the 1/4
	// and 1/8 sizes stretched over the game area.
	Image bloomA, bloomB;
	if (look.bloom > 0) {
		Image b0, b1, b2, b3;
		b0.create(src.w, src.h);
		for (int y = 0; y < src.h; y++)
			memcpy(b0.row(y), src.getBasePtr(0, y), src.w * 4);
		b1.create(b0.w / 2, b0.h / 2);
		resample(b0, b1);
		b2.create(b1.w / 2, b1.h / 2);
		resample(b1, b2);
		b3.create(b2.w / 2, b2.h / 2);
		resample(b2, b3);
		bloomA.create(rw, rh);
		bloomB.create(rw, rh);
		resample(b2, bloomA);
		resample(b3, bloomB);
	}

	for (int y = 0; y < rh; y++) {
		if (ry + y < 0 || ry + y >= dst.h)
			continue;
		uint32 *out = (uint32 *)dst.getBasePtr(0, ry + y);
		const uint32 *b = base.row(y);
		for (int x = 0; x < rw; x++) {
			if (rx + x < 0 || rx + x >= dst.w)
				continue;
			const uint32 p = b[x];
			const uint32 mk = look.grille ? look.mask[x % 3] : 0xFFFFFFFF;
			uint32 res = 0xFF000000;
			for (int sh = 0; sh <= 16; sh += 8) {
				const int c0 = chan(p, sh);
				int c = MIN(255, c0 + ((c0 * look.gain) >> 8));          // added again at gain
				c = (c * (int)(chan(mk, sh) + (chan(mk, sh) >> 7))) >> 8; // MOD (x/255)
				if (look.bloom > 0) {
					const int half = look.bloom / 2;
					c = MIN(255, c + ((chan(bloomA.row(y)[x], sh) * half) >> 8));
					c = MIN(255, c + ((chan(bloomB.row(y)[x], sh) * half) >> 8));
				}
				res |= (uint32)c << sh;
			}
			out[rx + x] = res;
		}
	}
}

} // End of namespace Templar
