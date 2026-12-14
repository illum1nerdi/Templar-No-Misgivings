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
#include <algorithm>
#include <cmath>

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

StanceIcon outlineIcon(const std::vector<unsigned char> &mask, int w, int h, int border) {
	if (border < 1)
		border = 1;
	StanceIcon icon;
	icon.w = w + 1;
	icon.h = h + 1;
	icon.px.assign(icon.w * icon.h, kIconNone);
	auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && mask[y * w + x]; };
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			if (!in(x, y))
				continue;
			bool edge = false;
			for (int dy = -border; dy <= border && !edge; dy++)
				for (int dx = -border; dx <= border && !edge; dx++)
					edge = !in(x + dx, y + dy);
			icon.px[y * icon.w + x] = edge ? kIconBorder : kIconFill;
		}
	}
	// Shadow: wherever the icon would land one pixel down and right.
	for (int y = icon.h - 1; y >= 1; y--)
		for (int x = icon.w - 1; x >= 1; x--)
			if (icon.px[y * icon.w + x] == kIconNone && icon.px[(y - 1) * icon.w + x - 1] >= kIconFill)
				icon.px[y * icon.w + x] = kIconShadow;
	return icon;
}

static StanceIcon scaleN(const StanceIcon &in, int n) {
	StanceIcon out;
	out.w = in.w * n;
	out.h = in.h * n;
	out.px.assign(out.w * out.h, kIconNone);
	auto at = [&](int x, int y) {
		x = x < 0 ? 0 : (x >= in.w ? in.w - 1 : x);
		y = y < 0 ? 0 : (y >= in.h ? in.h - 1 : y);
		return in.px[y * in.w + x];
	};
	for (int y = 0; y < in.h; y++) {
		for (int x = 0; x < in.w; x++) {
			const unsigned char A = at(x - 1, y - 1), B = at(x, y - 1), C = at(x + 1, y - 1);
			const unsigned char D = at(x - 1, y), E = at(x, y), F = at(x + 1, y);
			const unsigned char G = at(x - 1, y + 1), H = at(x, y + 1), I = at(x + 1, y + 1);
			unsigned char e[9];
			for (int i = 0; i < 9; i++)
				e[i] = E;
			if (B != H && D != F) {
				if (n == 2) {
					if (D == B) e[0] = D;
					if (B == F) e[1] = F;
					if (D == H) e[2] = D;
					if (H == F) e[3] = F;
				} else {
					if (D == B) e[0] = D;
					if ((D == B && E != C) || (B == F && E != A)) e[1] = B;
					if (B == F) e[2] = F;
					if ((D == B && E != G) || (D == H && E != A)) e[3] = D;
					if ((B == F && E != I) || (H == F && E != C)) e[5] = F;
					if (D == H) e[6] = D;
					if ((D == H && E != I) || (H == F && E != G)) e[7] = H;
					if (H == F) e[8] = F;
				}
			}
			for (int j = 0; j < n; j++)
				for (int i = 0; i < n; i++)
					out.px[(y * n + j) * out.w + x * n + i] = e[j * n + i];
		}
	}
	return out;
}

StanceIcon scale2x(const StanceIcon &in) { return scaleN(in, 2); }
StanceIcon scale3x(const StanceIcon &in) { return scaleN(in, 3); }

ArgbImage iconColours(const StanceIcon &icon, unsigned int fill, unsigned int border) {
	ArgbImage out;
	out.w = icon.w;
	out.h = icon.h;
	out.px.resize(icon.w * icon.h);
	const unsigned int cols[4] = { 0, 0xFF000000u, fill, border };
	for (size_t i = 0; i < out.px.size(); i++)
		out.px[i] = cols[icon.px[i] & 3];
	return out;
}

ArgbImage areaResample(const ArgbImage &in, int outW, int outH) {
	ArgbImage out;
	out.w = outW;
	out.h = outH;
	out.px.assign(outW * outH, 0);
	if (in.w <= 0 || in.h <= 0 || outW <= 0 || outH <= 0)
		return out;
	// In units where an input pixel is outW (x) / outH (y) long and an
	// output pixel in.w / in.h long, both cover whole numbers.
	for (int y = 0; y < outH; y++) {
		const long v0 = (long)y * in.h, v1 = v0 + in.h;
		for (int x = 0; x < outW; x++) {
			const long u0 = (long)x * in.w, u1 = u0 + in.w;
			double a = 0, r = 0, g = 0, b = 0;
			for (long sy = v0 / outH; sy * outH < v1 && sy < in.h; sy++) {
				const long t0 = sy * outH > v0 ? sy * outH : v0;
				const long t1 = (sy + 1) * outH < v1 ? (sy + 1) * outH : v1;
				for (long sx = u0 / outW; sx * outW < u1 && sx < in.w; sx++) {
					const long s0 = sx * outW > u0 ? sx * outW : u0;
					const long s1 = (sx + 1) * outW < u1 ? (sx + 1) * outW : u1;
					const double wgt = (double)(t1 - t0) * (s1 - s0);
					const unsigned int p = in.px[sy * in.w + sx];
					const double pa = (p >> 24) / 255.0;
					a += wgt * pa;
					r += wgt * pa * ((p >> 16) & 0xFF);
					g += wgt * pa * ((p >> 8) & 0xFF);
					b += wgt * pa * (p & 0xFF);
				}
			}
			const double area = (double)in.w * in.h;
			if (a <= 0)
				continue;
			const unsigned int A = (unsigned int)(a / area * 255.0 + 0.5);
			const unsigned int R = (unsigned int)(r / a + 0.5), G = (unsigned int)(g / a + 0.5), B = (unsigned int)(b / a + 0.5);
			out.px[y * outW + x] = (A << 24) | (R << 16) | (G << 8) | B;
		}
	}
	return out;
}

ArgbImage smoothIcon(const StanceIcon &icon, double s, unsigned int fill, unsigned int border) {
	StanceIcon big = scale3x(icon);
	int n = 3;
	while (n < s - 1e-9) {
		big = scale2x(big);
		n *= 2;
	}
	const int ow = (int)(icon.w * s + 0.5), oh = (int)(icon.h * s + 0.5);
	return areaResample(iconColours(big, fill, border), ow, oh);
}

void cleanSpecks(std::vector<unsigned char> &mask, int w, int h) {
	auto on = [&](const std::vector<unsigned char> &m, int x, int y) {
		return x >= 0 && y >= 0 && x < w && y < h && m[y * w + x];
	};
	auto n4 = [&](const std::vector<unsigned char> &m, int x, int y) {
		return on(m, x - 1, y) + on(m, x + 1, y) + on(m, x, y - 1) + on(m, x, y + 1);
	};
	std::vector<unsigned char> a = mask;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (mask[y * w + x] && n4(mask, x, y) <= 1)
				a[y * w + x] = 0;
	mask = a;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (!a[y * w + x] && n4(a, x, y) >= 3)
				mask[y * w + x] = 1;
}

ArgbImage smoothMask(const std::vector<unsigned char> &mask, int w, int h, double s, double edge, double shadow,
                     unsigned int fill, unsigned int border) {
	ArgbImage out;
	if (w <= 0 || h <= 0 || s <= 0)
		return out;
	StanceIcon m;
	m.w = w;
	m.h = h;
	m.px.resize(w * h);
	for (int i = 0; i < w * h; i++)
		m.px[i] = mask[i] ? 1 : 0;
	const StanceIcon big = scale3x(scale2x(m));
	const double hp = 6.0 / s; // big pixels per output pixel
	const int sh = std::max(1, (int)(shadow * hp + 0.5));
	const int ow = (int)(w * s + shadow + 0.5), oh = (int)(h * s + shadow + 0.5);
	// The big canvas covers the output exactly (a whole number of big
	// pixels per output pixel is not needed: areaResample handles any ratio).
	const int BW = std::max(big.w + sh, (int)(ow * hp + 0.5)), BH = std::max(big.h + sh, (int)(oh * hp + 0.5));
	const double r = edge * hp;
	const int R = (int)std::ceil(r);
	std::vector<std::pair<int, int>> disk;
	for (int dy = -R; dy <= R; dy++)
		for (int dx = -R; dx <= R; dx++)
			if (dx * dx + dy * dy <= r * r)
				disk.push_back(std::make_pair(dx, dy));
	auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < big.w && y < big.h && big.px[y * big.w + x]; };
	ArgbImage hi;
	hi.w = BW;
	hi.h = BH;
	hi.px.assign(BW * BH, 0);
	for (int y = 0; y < BH; y++)
		for (int x = 0; x < BW; x++) {
			if (inside(x, y)) {
				bool edgePx = false;
				for (const auto &d : disk)
					if (!inside(x + d.first, y + d.second)) {
						edgePx = true;
						break;
					}
				hi.px[y * BW + x] = edgePx ? border : fill;
			} else if (inside(x - sh, y - sh)) {
				hi.px[y * BW + x] = 0x99000000u; // shadow, 60% black
			}
		}
	// Shrink only the part that maps onto the output.
	const int cw = std::min(BW, (int)(ow * hp + 0.5)), ch = std::min(BH, (int)(oh * hp + 0.5));
	ArgbImage crop;
	crop.w = cw;
	crop.h = ch;
	crop.px.resize(cw * ch);
	for (int y = 0; y < ch; y++)
		for (int x = 0; x < cw; x++)
			crop.px[y * cw + x] = hi.px[y * BW + x];
	return areaResample(crop, ow, oh);
}

// ---------------------------------------------------------------------------
// Stance art
// ---------------------------------------------------------------------------

#include "game/stance-art-data.h"

int stanceArtWalkHeight() {
	return kStanceArt[kStanceWalk].h;
}

std::vector<unsigned char> stanceArtMask(Stance s, int &w, int &h) {
	const StanceArt &a = kStanceArt[s];
	w = a.w;
	h = a.h;
	std::vector<unsigned char> m(w * h, 0);
	size_t at = 0;
	for (unsigned int i = 0; i < a.bytes && at < m.size(); i++) {
		const unsigned char on = i & 1;
		for (int n = 0; n < a.runs[i] && at < m.size(); n++)
			m[at++] = on;
	}
	return m;
}

std::vector<float> chamferDistance(const std::vector<unsigned char> &target, int w, int h) {
	// 3-4 chamfer: 3 a step across, 4 a diagonal step; two passes.
	const int kBig = 1 << 28;
	std::vector<int> d(w * h);
	for (int i = 0; i < w * h; i++)
		d[i] = target[i] ? 0 : kBig;
	auto relax = [&](int x, int y, int dx, int dy, int c) {
		const int nx = x + dx, ny = y + dy;
		if (nx < 0 || ny < 0 || nx >= w || ny >= h)
			return;
		const int v = d[ny * w + nx] + c;
		if (v < d[y * w + x])
			d[y * w + x] = v;
	};
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			relax(x, y, -1, 0, 3);
			relax(x, y, -1, -1, 4);
			relax(x, y, 0, -1, 3);
			relax(x, y, 1, -1, 4);
		}
	for (int y = h - 1; y >= 0; y--)
		for (int x = w - 1; x >= 0; x--) {
			relax(x, y, 1, 0, 3);
			relax(x, y, 1, 1, 4);
			relax(x, y, 0, 1, 3);
			relax(x, y, -1, 1, 4);
		}
	std::vector<float> out(w * h);
	for (int i = 0; i < w * h; i++)
		out[i] = d[i] >= kBig ? 1e9f : d[i] / 3.0f;
	return out;
}

ArgbImage trimImage(const ArgbImage &in) {
	int x0 = in.w, y0 = in.h, x1 = -1, y1 = -1;
	for (int y = 0; y < in.h; y++)
		for (int x = 0; x < in.w; x++)
			if (in.px[y * in.w + x] >> 24) {
				x0 = std::min(x0, x);
				y0 = std::min(y0, y);
				x1 = std::max(x1, x);
				y1 = std::max(y1, y);
			}
	ArgbImage out;
	if (x1 < 0)
		return out;
	out.w = x1 - x0 + 1;
	out.h = y1 - y0 + 1;
	out.px.resize(out.w * out.h);
	for (int y = 0; y < out.h; y++)
		for (int x = 0; x < out.w; x++)
			out.px[y * out.w + x] = in.px[(y0 + y) * in.w + x0 + x];
	return out;
}

ArgbImage stanceArtCrisp(Stance s, double k, int ring, unsigned int fill, unsigned int edge) {
	int w = 0, h = 0;
	std::vector<unsigned char> m = stanceArtMask(s, w, h);
	fillHoles(m, w, h);
	ArgbImage big;
	big.w = w;
	big.h = h;
	big.px.resize(w * h);
	for (int i = 0; i < w * h; i++)
		big.px[i] = m[i] ? 0xFFFFFFFFu : 0;
	const int sw = std::max(1, (int)std::lround(w * k)), sh = std::max(1, (int)std::lround(h * k));
	const ArgbImage cov = areaResample(big, sw, sh);
	// On where at least half the pixel is covered; the edge ring around it.
	const int W = sw + 2 * ring, H = sh + 2 * ring;
	std::vector<unsigned char> on(W * H, 0);
	for (int y = 0; y < sh; y++)
		for (int x = 0; x < sw; x++)
			on[(y + ring) * W + x + ring] = (cov.px[y * sw + x] >> 24) >= 128;
	fillHoles(on, W, H);
	ArgbImage out;
	out.w = W;
	out.h = H;
	out.px.assign(W * H, 0);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			if (on[y * W + x]) {
				out.px[y * W + x] = fill;
				continue;
			}
			bool near = false;
			for (int dy = -ring; dy <= ring && !near; dy++)
				for (int dx = -ring; dx <= ring && !near; dx++) {
					const int nx = x + dx, ny = y + dy;
					near = nx >= 0 && ny >= 0 && nx < W && ny < H && on[ny * W + nx];
				}
			if (near)
				out.px[y * W + x] = edge;
		}
	return trimImage(out);
}

ArgbImage stanceArtSmooth(Stance s, double k, double inner, double outer, unsigned int fill, unsigned int edge,
                          unsigned int hole) {
	int w = 0, h = 0;
	const std::vector<unsigned char> m = stanceArtMask(s, w, h);
	// Edge widths in art pixels, and room around the figure for the outer one.
	const double ri = inner / k, ro = outer / k;
	const int pad = (int)std::ceil(ro) + 2;
	const int W = w + 2 * pad, H = h + 2 * pad;
	std::vector<unsigned char> body(W * H, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			body[(y + pad) * W + x + pad] = m[y * w + x];
	std::vector<unsigned char> solid = body;
	fillHoles(solid, W, H);
	std::vector<unsigned char> outside(W * H);
	for (int i = 0; i < W * H; i++)
		outside[i] = !solid[i];
	const std::vector<float> toOutside = chamferDistance(outside, W, H);
	const std::vector<float> toInside = chamferDistance(solid, W, H);
	ArgbImage big;
	big.w = W;
	big.h = H;
	big.px.assign(W * H, 0);
	for (int i = 0; i < W * H; i++) {
		if (solid[i])
			big.px[i] = toOutside[i] <= ri ? edge : body[i] ? fill : hole;
		else if (toInside[i] <= ro)
			big.px[i] = edge;
	}
	const int ow = std::max(1, (int)std::lround(W * k)), oh = std::max(1, (int)std::lround(H * k));
	return trimImage(areaResample(big, ow, oh));
}

} // End of namespace Templar
