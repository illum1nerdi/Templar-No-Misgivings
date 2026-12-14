/* Templar: No Misgivings
 *
 * Stance icon shapes (see stance-icon.h).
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

namespace Templar {

std::vector<unsigned char> scaleMask(const std::vector<unsigned char> &mask, int w, int h, int num, int den,
                                     int &outW, int &outH) {
	if (num <= 0 || den <= 0 || num > den)
		num = den = 1;
	outW = (w * num + den - 1) / den;
	outH = (h * num + den - 1) / den;
	std::vector<unsigned char> out(outW * outH, 0);
	// In units of 1/num source pixels (= 1/den output pixels), output pixel
	// (x, y) covers [x*den, (x+1)*den) and source pixel (sx, sy) covers
	// [sx*num, (sx+1)*num): count the overlap exactly.
	for (int y = 0; y < outH; y++) {
		for (int x = 0; x < outW; x++) {
			long covered = 0;
			const int u0 = x * den, u1 = u0 + den, v0 = y * den, v1 = v0 + den;
			for (int sy = v0 / num; sy * num < v1 && sy < h; sy++) {
				const int a = sy * num > v0 ? sy * num : v0;
				const int b = (sy + 1) * num < v1 ? (sy + 1) * num : v1;
				for (int sx = u0 / num; sx * num < u1 && sx < w; sx++) {
					if (!mask[sy * w + sx])
						continue;
					const int c = sx * num > u0 ? sx * num : u0;
					const int d = (sx + 1) * num < u1 ? (sx + 1) * num : u1;
					covered += (long)(b - a) * (d - c);
				}
			}
			out[y * outW + x] = 2 * covered >= (long)den * den ? 1 : 0;
		}
	}
	return out;
}

void fillHoles(std::vector<unsigned char> &mask, int w, int h) {
	// Flood the outside (4-connected) from the edges; whatever it can't reach
	// is a hole inside the silhouette.
	std::vector<unsigned char> outside(w * h, 0);
	std::vector<int> stack;
	auto push = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= w || y >= h || outside[y * w + x] || mask[y * w + x])
			return;
		outside[y * w + x] = 1;
		stack.push_back(y * w + x);
	};
	for (int x = 0; x < w; x++) {
		push(x, 0);
		push(x, h - 1);
	}
	for (int y = 0; y < h; y++) {
		push(0, y);
		push(w - 1, y);
	}
	while (!stack.empty()) {
		const int i = stack.back();
		stack.pop_back();
		const int x = i % w, y = i / w;
		push(x - 1, y);
		push(x + 1, y);
		push(x, y - 1);
		push(x, y + 1);
	}
	for (int i = 0; i < w * h; i++)
		if (!outside[i])
			mask[i] = 1;
}

StanceIcon outlineIcon(const std::vector<unsigned char> &mask, int w, int h) {
	StanceIcon icon;
	icon.w = w + 3;
	icon.h = h + 3;
	icon.px.assign(icon.w * icon.h, kIconNone);
	auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && mask[y * w + x]; };
	for (int y = 0; y < icon.h; y++) {
		for (int x = 0; x < icon.w; x++) {
			const int mx = x - 1, my = y - 1;
			if (in(mx, my)) {
				icon.px[y * icon.w + x] = kIconFill;
				continue;
			}
			bool near = false;
			for (int dy = -1; dy <= 1 && !near; dy++)
				for (int dx = -1; dx <= 1 && !near; dx++)
					near = in(mx + dx, my + dy);
			if (near)
				icon.px[y * icon.w + x] = kIconBorder;
		}
	}
	// Shadow: wherever the icon would land one pixel down and right.
	for (int y = icon.h - 1; y >= 1; y--)
		for (int x = icon.w - 1; x >= 1; x--)
			if (icon.px[y * icon.w + x] == kIconNone && icon.px[(y - 1) * icon.w + x - 1] >= kIconFill)
				icon.px[y * icon.w + x] = kIconShadow;
	return icon;
}

} // End of namespace Templar
