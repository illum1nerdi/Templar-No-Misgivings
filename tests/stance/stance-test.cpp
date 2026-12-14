/* Templar: No Misgivings
 *
 * Stance icon shapes (src/game/stance-icon): silhouette scaling, hole
 * filling, the inner outline, Scale2x/3x and the smoothing resample. No
 * engine and no game data.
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

#include "game/stance-icon.h"

#include <stdio.h>
#include <string.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

static std::vector<unsigned char> maskFrom(const char *const *rows, int w, int h) {
	std::vector<unsigned char> m(w * h);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			m[y * w + x] = rows[y][x] == '#';
	return m;
}

int main() {
	// scaleMask: a 6x6 block scaled to 2/3 is a 4x4 block; a 1 px line at
	// 1/2 keeps half its pixels' worth of coverage only where it is >= 50%.
	{
		std::vector<unsigned char> m(36, 1);
		int w = 0, h = 0;
		std::vector<unsigned char> s = scaleMask(m, 6, 6, 2, 3, w, h);
		bool all = true;
		for (unsigned char c : s)
			all &= c == 1;
		check(w == 4 && h == 4 && all, "solid 6x6 at 2/3 is a solid 4x4");
		std::vector<unsigned char> line(4 * 4, 0);
		for (int y = 0; y < 4; y++)
			line[y * 4 + 1] = 1; // a 1 px column
		s = scaleMask(line, 4, 4, 1, 2, w, h);
		check(w == 2 && h == 2 && s[0] == 1 && s[2] == 1 && s[1] == 0, "1 px column at 1/2 is kept (half coverage)");
		s = scaleMask(m, 6, 6, 1, 1, w, h);
		check(w == 6 && h == 6 && s == m, "1/1 is the same mask");
	}
	// fillHoles: a ring gets its middle filled, an open C does not.
	{
		static const char *const ring[] = { "#####", "#...#", "#...#", "#####" };
		std::vector<unsigned char> m = maskFrom(ring, 5, 4);
		fillHoles(m, 5, 4);
		check(m[1 * 5 + 2] == 1 && m[2 * 5 + 2] == 1, "closed ring's hole is filled");
		static const char *const cee[] = { "#####", "#....", "#....", "#####" };
		m = maskFrom(cee, 5, 4);
		fillHoles(m, 5, 4);
		check(m[1 * 5 + 2] == 0, "open shape's inside stays empty");
	}
	// outlineIcon: inner edge white, inside grey, shadow down-right.
	{
		std::vector<unsigned char> m(5 * 5, 1);
		StanceIcon i1 = outlineIcon(m, 5, 5, 1);
		check(i1.w == 6 && i1.h == 6, "icon is one pixel bigger right and down");
		check(i1.at(0, 0) == kIconBorder && i1.at(4, 2) == kIconBorder && i1.at(2, 2) == kIconFill &&
		      i1.at(1, 1) == kIconFill, "1 px: edge pixels are the border, the rest fill");
		check(i1.at(5, 5) == kIconShadow && i1.at(5, 0) == kIconNone && i1.at(0, 5) == kIconNone,
		      "shadow down and right only");
		StanceIcon i2 = outlineIcon(m, 5, 5, 2);
		check(i2.at(1, 1) == kIconBorder && i2.at(2, 2) == kIconFill, "2 px: two pixels of border");
	}
	// Scale3x/Scale2x: sizes, a solid block stays solid, a diagonal step is rounded.
	{
		StanceIcon in;
		in.w = 2;
		in.h = 2;
		in.px = { kIconFill, kIconNone, kIconNone, kIconNone };
		StanceIcon s3 = scale3x(in);
		check(s3.w == 6 && s3.h == 6, "scale3x triples");
		check(s3.at(0, 0) == kIconFill && s3.at(1, 1) == kIconFill, "scale3x keeps the pixel's own block");
		StanceIcon s2 = scale2x(in);
		check(s2.w == 4 && s2.h == 4 && s2.at(0, 0) == kIconFill, "scale2x doubles");
		StanceIcon diag;
		diag.w = 3;
		diag.h = 3;
		// fill in the top-left triangle: E (centre) sees B == D == fill, so its top-left corner rounds in
		diag.px = { kIconFill, kIconFill, kIconNone, kIconFill, kIconNone, kIconNone, kIconNone, kIconNone, kIconNone };
		StanceIcon d3 = scale3x(diag);
		check(d3.at(3, 3) == kIconFill && d3.at(5, 5) == kIconNone, "scale3x rounds a diagonal step");
	}
	// areaResample and smoothIcon: sizes and alpha.
	{
		ArgbImage img;
		img.w = img.h = 4;
		img.px.assign(16, 0xFFFFFFFFu);
		ArgbImage r = areaResample(img, 2, 2);
		check(r.w == 2 && r.h == 2 && r.px[0] == 0xFFFFFFFFu, "opaque white stays opaque white");
		img.px.assign(16, 0);
		for (int y = 0; y < 4; y++)
			img.px[y * 4] = img.px[y * 4 + 1] = 0xFF808080u; // left half
		r = areaResample(img, 1, 1);
		check((r.px[0] >> 24) >= 127 && (r.px[0] >> 24) <= 128 && (r.px[0] & 0xFF) == 0x80,
		      "half covered: half alpha, colour not darkened");
		std::vector<unsigned char> m(10 * 20, 1);
		StanceIcon icon = outlineIcon(m, 10, 20, 1);
		ArgbImage sm = smoothIcon(icon, 1.5, 0xFF686868u, 0xFFFFFFFFu);
		check(sm.w == 17 && sm.h == 32, "smoothIcon at 1.5x is round(size * 1.5)");
		ArgbImage s4 = smoothIcon(icon, 4.0, 0xFF686868u, 0xFFFFFFFFu);
		check(s4.w == 44 && s4.h == 84, "smoothIcon at 4x (Scale3x then Scale2x, shrunk)");
	}
	// Stance art: the four figures decode to their stated sizes, the walk
	// figure scaled to 62 px is 62 px of fill plus the 1 px ring above and
	// below, and the crisp icon is fill grey inside, white around, nothing
	// else.
	{
		bool sizes = true;
		for (int s = 0; s < kStanceCount; s++) {
			int w = 0, h = 0;
			std::vector<unsigned char> m = stanceArtMask((Stance)s, w, h);
			int on = 0;
			for (unsigned char v : m)
				on += v;
			sizes = sizes && w > 100 && h > 100 && (int)m.size() == w * h && on > w * h / 8;
		}
		check(sizes, "stance art decodes to four figures");
		const unsigned int fill = 0xFF4C4C4Cu, edge = 0xFFFFFFFFu;
		const double k = 62.0 / stanceArtWalkHeight();
		ArgbImage walk = stanceArtCrisp(kStanceWalk, k, 1, fill, edge);
		check(walk.h == 64, "crisp walk icon: 62 px figure + 1 px ring top and bottom");
		bool colours = true, edgeLeft = false;
		for (int y = 0; y < walk.h; y++)
			for (int x = 0; x < walk.w; x++) {
				const unsigned int p = walk.px[y * walk.w + x];
				colours = colours && (p == 0 || p == fill || p == edge);
				if (x == 0 && p == edge)
					edgeLeft = true;
			}
		check(colours, "crisp icon: only fill, edge and clear pixels");
		check(edgeLeft, "crisp icon: its leftmost column is the white edge (lines up with the weapon box)");
		ArgbImage smooth = stanceArtSmooth(kStanceWalk, 96.0 / stanceArtWalkHeight(), 1, 1, fill, edge, 0xFF000000u);
		check(smooth.h >= 97 && smooth.h <= 99, "smooth walk icon: 96 px figure plus its outer edge");
		bool leftVisible = false;
		for (int y = 0; y < smooth.h; y++)
			leftVisible = leftVisible || (smooth.px[y * smooth.w] >> 24) != 0;
		check(leftVisible, "smooth icon: trimmed to its visible pixels");
	}

	printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
