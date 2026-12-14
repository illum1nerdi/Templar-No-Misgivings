/* Templar: No Misgivings
 *
 * "Stop camera at level edges" (see the header).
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

#include "game/edge-camera.h"

#include <math.h>
#include <stdlib.h>

namespace Templar {

void LevelGrid::reset(int32_t worldSize, int32_t cellSize) {
	const int32_t cell = cellSize > 0 ? cellSize : 64;
	const int32_t n = (worldSize + cell - 1) / cell;
	resetArea(0, 0, n, n, cell);
}

void LevelGrid::resetArea(int32_t cx0, int32_t cy0, int32_t w, int32_t h, int32_t cellSize) {
	_cell = cellSize > 0 ? cellSize : 64;
	_ox = cx0;
	_oy = cy0;
	_w = w > 1 ? w : 1;
	_h = h > 1 ? h : 1;
	delete[] _cells;
	_cells = new uint8_t[(size_t)_w * _h]();
}

void LevelGrid::addItem(int32_t x, int32_t y, int32_t xd, int32_t yd) {
	if (_w == 0)
		return;
	// Cells the footprint covers; a footprint that only touches a cell's
	// edge doesn't fill it.
	int32_t x0 = (x - xd) / _cell - _ox, y0 = (y - yd) / _cell - _oy;
	int32_t x1 = (xd > 0 ? (x - 1) / _cell : x / _cell) - _ox;
	int32_t y1 = (yd > 0 ? (y - 1) / _cell : y / _cell) - _oy;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= _w) x1 = _w - 1;
	if (y1 >= _h) y1 = _h - 1;
	for (int32_t cy = y0; cy <= y1; cy++)
		for (int32_t cx = x0; cx <= x1; cx++)
			_cells[cy * _w + cx] = 1;
}

void LevelGrid::setCell(int32_t cx, int32_t cy) {
	cx -= _ox;
	cy -= _oy;
	if (cx >= 0 && cy >= 0 && cx < _w && cy < _h)
		_cells[cy * _w + cx] = 1;
}

int32_t LevelGrid::count() const {
	int32_t n = 0;
	for (int32_t i = 0; i < _w * _h; i++)
		n += _cells[i] != 0;
	return n;
}

void LevelGrid::grow(int32_t cells) {
	if (_w == 0 || cells == 0)
		return;
	// A square grows (or shrinks) as a row pass then a column pass: a cell
	// is filled after growing if any cell within r along the row is (after
	// shrinking: if every one is; outside the grid counts as empty).
	const bool shrink = cells < 0;
	const int32_t r = shrink ? -cells : cells;
	uint8_t *tmp = new uint8_t[(size_t)_w * _h];
	for (int pass = 0; pass < 2; pass++) {
		const bool rows = pass == 0;
		const int32_t lines = rows ? _h : _w, len = rows ? _w : _h;
		for (int32_t l = 0; l < lines; l++) {
			// Count filled cells in a running window [i - r, i + r].
			int32_t inWin = 0;
			for (int32_t j = 0; j < r && j < len; j++)
				inWin += _cells[rows ? l * _w + j : j * _w + l] != 0;
			for (int32_t i = 0; i < len; i++) {
				const int32_t add = i + r, drop = i - r - 1;
				if (add < len)
					inWin += _cells[rows ? l * _w + add : add * _w + l] != 0;
				if (drop >= 0)
					inWin -= _cells[rows ? l * _w + drop : drop * _w + l] != 0;
				const int32_t win = 2 * r + 1;
				tmp[rows ? l * _w + i : i * _w + l] = shrink ? inWin == win : inWin > 0;
			}
		}
		uint8_t *t = _cells;
		_cells = tmp;
		tmp = t;
	}
	delete[] tmp;
}

namespace {

struct P {
	double x, y;
};

// Clip a convex polygon to one side of an axis-aligned line: keep the
// points with sign * (coordinate - limit) <= 0.
int clipPoly(const P *in, int n, P *out, bool useX, double limit, double sign) {
	int m = 0;
	for (int i = 0; i < n; i++) {
		const P &a = in[i];
		const P &b = in[(i + 1) % n];
		const double da = sign * ((useX ? a.x : a.y) - limit);
		const double db = sign * ((useX ? b.x : b.y) - limit);
		if (da <= 0)
			out[m++] = a;
		if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
			const double t = da / (da - db);
			out[m++] = { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
		}
	}
	return m;
}

double polyArea(const P *p, int n) {
	double a = 0;
	for (int i = 0; i < n; i++) {
		const P &u = p[i];
		const P &v = p[(i + 1) % n];
		a += u.x * v.y - v.x * u.y;
	}
	return fabs(a) * 0.5;
}

} // anonymous namespace

double LevelGrid::emptyArea(int32_t sx, int32_t sy, int32_t z, int32_t halfW, int32_t halfH) const {
	// The view in screen pixels relative to the world origin at height z.
	const double l = sx - halfW, r = sx + halfW, t = sy - halfH, b = sy + halfH;
	// World floor point (wx, wy) at height z is drawn at
	// ((wx - wy) / 4, (wx + wy) / 8 - z). The view's corners on the floor
	// bound the cells to look at.
	const double cs[4][2] = { { l, t }, { r, t }, { l, b }, { r, b } };
	double wx0 = 1e30, wx1 = -1e30, wy0 = 1e30, wy1 = -1e30;
	for (int i = 0; i < 4; i++) {
		const double wx = 2 * cs[i][0] + 4 * (cs[i][1] + z);
		const double wy = -2 * cs[i][0] + 4 * (cs[i][1] + z);
		if (wx < wx0) wx0 = wx;
		if (wx > wx1) wx1 = wx;
		if (wy < wy0) wy0 = wy;
		if (wy > wy1) wy1 = wy;
	}
	const int32_t cx0 = (int32_t)floor(wx0 / _cell), cx1 = (int32_t)floor(wx1 / _cell);
	const int32_t cy0 = (int32_t)floor(wy0 / _cell), cy1 = (int32_t)floor(wy1 / _cell);
	const double cellArea = (double)_cell * _cell / 16.0; // world area -> screen pixels (the projection's determinant, 1/16)

	double area = 0;
	for (int32_t cy = cy0; cy <= cy1; cy++) {
		for (int32_t cx = cx0; cx <= cx1; cx++) {
			if (filled(cx, cy))
				continue;
			// The cell's corners on screen.
			P poly[4];
			const double xs[4] = { (double)cx, (double)cx + 1, (double)cx + 1, (double)cx };
			const double ys[4] = { (double)cy, (double)cy, (double)cy + 1, (double)cy + 1 };
			bool allIn = true, outL = true, outR = true, outT = true, outB = true;
			for (int i = 0; i < 4; i++) {
				const double wx = xs[i] * _cell, wy = ys[i] * _cell;
				poly[i].x = (wx - wy) / 4.0;
				poly[i].y = (wx + wy) / 8.0 - z;
				const bool inX = poly[i].x >= l && poly[i].x <= r;
				const bool inY = poly[i].y >= t && poly[i].y <= b;
				allIn = allIn && inX && inY;
				outL = outL && poly[i].x <= l;
				outR = outR && poly[i].x >= r;
				outT = outT && poly[i].y <= t;
				outB = outB && poly[i].y >= b;
			}
			if (outL || outR || outT || outB)
				continue;
			if (allIn) {
				area += cellArea;
				continue;
			}
			P a[8], c[8];
			int n = clipPoly(poly, 4, a, true, l, -1.0);
			n = clipPoly(a, n, c, true, r, 1.0);
			n = clipPoly(c, n, a, false, t, -1.0);
			n = clipPoly(a, n, c, false, b, 1.0);
			if (n >= 3)
				area += polyArea(c, n);
		}
	}
	return area;
}

void EdgeCamera::keepInView(int32_t &sx, int32_t &sy, int32_t px, int32_t py, int32_t halfW, int32_t halfH,
                            int boxPercent) {
	const int32_t mw = halfW * boxPercent / 100, mh = halfH * boxPercent / 100;
	if (sx < px - mw) sx = px - mw;
	if (sx > px + mw) sx = px + mw;
	if (sy < py - mh) sy = py - mh;
	if (sy > py + mh) sy = py + mh;
}

CamPoint EdgeCamera::update(const LevelGrid &grid, const CamPoint &target, int32_t playerSx, int32_t playerSy,
                            int32_t halfW, int32_t halfH, uint32_t nowMs, double returnMs, double snapPixels) {
	const int32_t tx = (int32_t)floor(camScreenX(target) + 0.5);
	const int32_t ty = (int32_t)floor(camScreenY(target) + 0.5);
	const int32_t z = target.z;

	if (!_valid || grid.empty() || abs(tx - _tx) > snapPixels || abs(ty - _ty) > snapPixels) {
		_sx = tx;
		_sy = ty;
	} else {
		// Where the camera would like to be: on the target, less whatever
		// offset an edge left it with, which fades out over returnMs (an
		// exponential ease), so leaving an edge doesn't snap back to him.
		// Truncating toward zero lets the last pixel go.
		double decay = 0.0;
		if (returnMs > 0.0) {
			double dt = (double)(uint32_t)(nowMs - _lastMs);
			if (dt > 100.0)
				dt = 1000.0 / 60.0; // a stall counts as one frame
			decay = exp(-dt / returnMs);
		}
		// The offset is from the last target, so a camera that isn't held
		// back follows the target exactly.
		const int32_t gx = tx + (int32_t)((_sx - _tx) * decay);
		const int32_t gy = ty + (int32_t)((_sy - _ty) * decay);
		moveToward(grid, gx, gy, z, halfW, halfH);
	}
	_lastMs = nowMs;
	_z = z;
	_tx = tx;
	_ty = ty;
	_valid = true;

	// Never lose the Silencer.
	keepInView(_sx, _sy, playerSx, playerSy, halfW, halfH, _boxPercent);

	return camFromScreen(_sx, _sy, z);
}

void EdgeCamera::moveToward(const LevelGrid &grid, int32_t tx, int32_t ty, int32_t z, int32_t halfW, int32_t halfH) {
	if (tx != _sx || ty != _sy || z != _z) {
		// Candidate moves: all the way, along world x only, along world y
		// only. Screen steps of (2k, k) move the camera 8k along world x and
		// not at all along y; (-2k, k) move it 8k along y only, so a slide
		// along a straight edge is exact in whole pixels.
		const double here = grid.emptyArea(_sx, _sy, z, halfW, halfH);
		const double eps = 0.5;
		const int32_t dsx = tx - _sx, dsy = ty - _sy;
		const double dwx = 2.0 * dsx + 4.0 * dsy, dwy = -2.0 * dsx + 4.0 * dsy;
		const int32_t kx = (int32_t)floor(dwx / 8.0 + 0.5), ky = (int32_t)floor(dwy / 8.0 + 0.5);
		struct Move { int32_t x, y; } moves[3] = {
			{ tx, ty },
			{ _sx + 2 * kx, _sy + kx },
			{ _sx - 2 * ky, _sy + ky },
		};
		bool moved = false;
		for (int i = 0; i < 3 && !moved; i++) {
			if (moves[i].x == _sx && moves[i].y == _sy)
				continue;
			if (grid.emptyArea(moves[i].x, moves[i].y, z, halfW, halfH) <= here + eps) {
				_sx = moves[i].x;
				_sy = moves[i].y;
				moved = true;
			}
		}
	}
}

} // namespace Templar
