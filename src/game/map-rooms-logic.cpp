/* Templar: No Misgivings
 *
 * Rooms on the minimap (see map-rooms-logic.h).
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

#include "game/map-rooms-logic.h"

#include <algorithm>
#include <stdlib.h>

namespace Templar {

namespace {

int findRoot(std::vector<int32_t> &parent, int a) {
	while (parent[a] != a) {
		parent[a] = parent[parent[a]];
		a = parent[a];
	}
	return a;
}

void join(std::vector<int32_t> &parent, int a, int b) {
	a = findRoot(parent, a);
	b = findRoot(parent, b);
	if (a == b)
		return;
	// The lower number becomes the root, so a region is named by its lowest room.
	if (a < b)
		parent[b] = a;
	else
		parent[a] = b;
}

} // namespace

void labelRooms(const uint8_t *cells, int w, int h, RoomMap &out) {
	out.w = w;
	out.h = h;
	out.room.assign((size_t)w * h, -1);
	out.count = 0;
	out.edge.clear();
	std::vector<int> stack;

	// Rooms: flood fill the floor, side to side.
	for (int start = 0; start < w * h; start++) {
		if (cells[start] != kRoomFloor || out.room[start] >= 0)
			continue;
		const int id = out.count++;
		out.edge.push_back(0);
		out.room[start] = id;
		stack.push_back(start);
		while (!stack.empty()) {
			const int i = stack.back();
			stack.pop_back();
			const int x = i % w, y = i / w;
			if (x == 0 || y == 0 || x == w - 1 || y == h - 1)
				out.edge[id] = 1;
			const int nb[4] = { x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1 };
			for (int n : nb) {
				if (n >= 0 && cells[n] == kRoomFloor && out.room[n] < 0) {
					out.room[n] = id;
					stack.push_back(n);
				}
			}
		}
	}

	// Regions: every patch of door cells joins the rooms around it.
	std::vector<int32_t> parent(out.count);
	for (int i = 0; i < out.count; i++)
		parent[i] = i;
	std::vector<uint8_t> doorSeen((size_t)w * h, 0);
	std::vector<int> touching;
	for (int start = 0; start < w * h; start++) {
		if (cells[start] != kRoomDoor || doorSeen[start])
			continue;
		touching.clear();
		doorSeen[start] = 1;
		stack.push_back(start);
		while (!stack.empty()) {
			const int i = stack.back();
			stack.pop_back();
			const int x = i % w, y = i / w;
			const int nb[4] = { x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1 };
			for (int n : nb) {
				if (n < 0)
					continue;
				if (cells[n] == kRoomDoor && !doorSeen[n]) {
					doorSeen[n] = 1;
					stack.push_back(n);
				} else if (out.room[n] >= 0) {
					touching.push_back(out.room[n]);
				}
			}
		}
		for (size_t k = 1; k < touching.size(); k++)
			join(parent, touching[0], touching[k]);
	}
	out.region.resize(out.count);
	for (int i = 0; i < out.count; i++)
		out.region[i] = findRoot(parent, i);
	out.reachable.assign(out.count, 0);
	out.visible.assign(out.count, 0);
}

void markReachable(RoomMap &m, const std::vector<int> &seeds, bool edgeOpen) {
	std::vector<uint8_t> regionOk(m.count, 0);
	for (int s : seeds) {
		if (s < 0 || s >= m.w * m.h)
			continue;
		const int x = s % m.w, y = s / m.w;
		if (m.room[s] >= 0) {
			regionOk[m.region[m.room[s]]] = 1;
			continue;
		}
		// Standing on something that isn't floor (a crate, the edge of a
		// wall): the rooms right next to him.
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++) {
				const int nx = x + dx, ny = y + dy;
				if (nx < 0 || ny < 0 || nx >= m.w || ny >= m.h)
					continue;
				const int r = m.room[ny * m.w + nx];
				if (r >= 0)
					regionOk[m.region[r]] = 1;
			}
	}
	if (edgeOpen)
		for (int r = 0; r < m.count; r++)
			if (m.edge[r])
				regionOk[m.region[r]] = 1;
	m.reachable.assign(m.count, 0);
	for (int r = 0; r < m.count; r++)
		m.reachable[r] = regionOk[m.region[r]];
	m.visible = m.reachable;
}

int roomNear(const RoomMap &m, int x, int y, int radius) {
	int best = -1, bestD = 0;
	for (int dy = -radius; dy <= radius; dy++)
		for (int dx = -radius; dx <= radius; dx++) {
			const int nx = x + dx, ny = y + dy;
			if (nx < 0 || ny < 0 || nx >= m.w || ny >= m.h)
				continue;
			const int r = m.room[ny * m.w + nx];
			const int d = dx * dx + dy * dy;
			if (r >= 0 && (best < 0 || d < bestD)) {
				best = r;
				bestD = d;
			}
		}
	return best;
}

void roomShowMask(const RoomMap &m, int pad, std::vector<uint8_t> &out) {
	const int w = m.w, h = m.h;
	std::vector<uint8_t> floorOn((size_t)w * h, 0);
	for (int i = 0; i < w * h; i++)
		floorOn[i] = m.room[i] >= 0 && m.visible[m.room[i]];
	// Grow the visible floor by pad cells (a square), across then down.
	std::vector<uint8_t> across((size_t)w * h, 0);
	for (int y = 0; y < h; y++) {
		const uint8_t *row = &floorOn[(size_t)y * w];
		int last = -1000000; // the last visible floor cell at or before x
		for (int x = 0; x < w; x++) {
			if (row[x])
				last = x;
			if (x - last <= pad)
				across[(size_t)y * w + x] = 1;
		}
		int next = 1000000;
		for (int x = w - 1; x >= 0; x--) {
			if (row[x])
				next = x;
			if (next - x <= pad)
				across[(size_t)y * w + x] = 1;
		}
	}
	out.assign((size_t)w * h, 0);
	for (int x = 0; x < w; x++) {
		int last = -1000000;
		for (int y = 0; y < h; y++) {
			if (across[(size_t)y * w + x])
				last = y;
			if (y - last <= pad)
				out[(size_t)y * w + x] = 1;
		}
		int next = 1000000;
		for (int y = h - 1; y >= 0; y--) {
			if (across[(size_t)y * w + x])
				next = y;
			if (next - y <= pad)
				out[(size_t)y * w + x] = 1;
		}
	}
	// Floor shows only for its own room, never because a visible room is near.
	for (int i = 0; i < w * h; i++)
		if (m.room[i] >= 0)
			out[i] = floorOn[i];
}

// ---------------------------------------------------------------------------
// Wall joins
// ---------------------------------------------------------------------------

namespace {

int32_t lo(const WallBox &b, int axis) { return axis ? b.y0 : b.x0; }
int32_t hi(const WallBox &b, int axis) { return axis ? b.y1 : b.x1; }

/** Carry the end of x that points at y on along x's length, across the gap and over y. */
void extendTowards(const WallBox &x, const WallBox &y, int32_t maxGap, int32_t z0, int32_t z1,
                   std::vector<WallBox> &out) {
	for (int axis = 0; axis < 2; axis++) {
		const int32_t len = hi(x, axis) - lo(x, axis), across = hi(x, 1 - axis) - lo(x, 1 - axis);
		if (len < across)
			continue; // not along its length
		// Only where it runs into y: y is level with it across its length,
		// or (a corner whose ends both stop short) runs across that way.
		const int other = 1 - axis;
		const bool level = lo(y, other) <= hi(x, other) && hi(y, other) >= lo(x, other);
		const bool crossing = hi(y, other) - lo(y, other) > hi(y, axis) - lo(y, axis);
		if (!level && !crossing)
			continue;
		const int32_t over = std::min(hi(y, axis) - lo(y, axis), maxGap); // how far over y it goes
		WallBox b = x;
		b.z0 = z0;
		b.z1 = z1;
		int32_t a0, a1;
		if (lo(y, axis) >= hi(x, axis)) { // y is past its high end
			a0 = hi(x, axis);
			a1 = lo(y, axis) + over;
		} else if (hi(y, axis) <= lo(x, axis)) { // past its low end
			a0 = hi(y, axis) - over;
			a1 = lo(x, axis);
		} else {
			continue; // beside it
		}
		if (axis) {
			b.y0 = a0;
			b.y1 = a1;
		} else {
			b.x0 = a0;
			b.x1 = a1;
		}
		out.push_back(b);
	}
}

} // namespace

void joinWallEnds(const std::vector<WallBox> &walls, int32_t maxGap, int32_t minZ, std::vector<WallBox> &out) {
	out.clear();
	std::vector<int> order(walls.size());
	for (size_t i = 0; i < walls.size(); i++)
		order[i] = (int)i;
	std::sort(order.begin(), order.end(), [&](int a, int b) { return walls[a].x0 < walls[b].x0; });
	for (size_t oi = 0; oi < order.size(); oi++) {
		const WallBox &a = walls[order[oi]];
		for (size_t oj = oi + 1; oj < order.size(); oj++) {
			const WallBox &b = walls[order[oj]];
			if (b.x0 >= a.x1 + maxGap)
				break; // sorted by x0: the rest are further off
			const int32_t gx = std::max<int32_t>(0, std::max(a.x0, b.x0) - std::min(a.x1, b.x1));
			const int32_t gy = std::max<int32_t>(0, std::max(a.y0, b.y0) - std::min(a.y1, b.y1));
			if ((gx == 0 && gy == 0) || (int64_t)gx * gx + (int64_t)gy * gy >= (int64_t)maxGap * maxGap)
				continue; // touching or overlapping already, or too far apart
			const int32_t z0 = std::max(a.z0, b.z0), z1 = std::min(a.z1, b.z1);
			if (z1 - z0 < minZ)
				continue;
			extendTowards(a, b, maxGap, z0, z1, out);
			extendTowards(b, a, maxGap, z0, z1, out);
		}
	}
}

// ---------------------------------------------------------------------------
// Walking between heights
// ---------------------------------------------------------------------------

void WalkGrid::reset(int width, int height) {
	w = width;
	h = height;
	const size_t n = (size_t)w * h;
	surface.assign(n * kSurfaces, 0);
	surfaces.assign(n, 0);
	block0.assign(n * kBlocks, 0);
	block1.assign(n * kBlocks, 0);
	blocks.assign(n, 0);
}

void WalkGrid::addSurface(int cell, int z) {
	int16_t *s = &surface[(size_t)cell * kSurfaces];
	uint8_t &n = surfaces[cell];
	for (int k = 0; k < n; k++)
		if (s[k] == z)
			return;
	if (n < kSurfaces) {
		s[n++] = (int16_t)z;
		return;
	}
	// Full: keep the lowest ones (floors before the tops of walls).
	int hi = 0;
	for (int k = 1; k < n; k++)
		if (s[k] > s[hi])
			hi = k;
	if (z < s[hi])
		s[hi] = (int16_t)z;
}

void WalkGrid::addBlock(int cell, int z0, int z1) {
	if (z1 <= z0)
		return;
	int16_t *b0 = &block0[(size_t)cell * kBlocks];
	int16_t *b1 = &block1[(size_t)cell * kBlocks];
	uint8_t &n = blocks[cell];
	// Merge with a span it touches or overlaps.
	for (int k = 0; k < n; k++) {
		if (z0 <= b1[k] && z1 >= b0[k]) {
			b0[k] = (int16_t)std::min<int>(b0[k], z0);
			b1[k] = (int16_t)std::max<int>(b1[k], z1);
			return;
		}
	}
	if (n < kBlocks) {
		b0[n] = (int16_t)z0;
		b1[n] = (int16_t)z1;
		n++;
		return;
	}
	// Full: widen the nearest span (it blocks a little more than it should).
	int best = 0, bestGap = 1 << 30;
	for (int k = 0; k < n; k++) {
		const int gap = z0 > b1[k] ? z0 - b1[k] : b0[k] - z1;
		if (gap < bestGap) {
			bestGap = gap;
			best = k;
		}
	}
	b0[best] = (int16_t)std::min<int>(b0[best], z0);
	b1[best] = (int16_t)std::max<int>(b1[best], z1);
}

bool WalkGrid::clear(int cell, int z, int zFrom, int height) const {
	// From just above his feet (what he stands on and lips of a few units
	// don't count) to his head, as high as he comes in from when he drops.
	const int lo = z + 4, hi = std::max(z, zFrom) + height;
	const int16_t *b0 = &block0[(size_t)cell * kBlocks];
	const int16_t *b1 = &block1[(size_t)cell * kBlocks];
	for (int k = 0; k < blocks[cell]; k++)
		if (b0[k] < hi && b1[k] > lo)
			return false;
	return true;
}

void walkReach(const WalkGrid &g, const std::vector<WalkSeed> &seeds, const WalkRules &rules,
               std::vector<uint8_t> &reached) {
	const int S = WalkGrid::kSurfaces;
	reached.assign((size_t)g.w * g.h * S, 0);
	std::vector<int> queue;
	for (const WalkSeed &sd : seeds) {
		if (sd.cell < 0 || sd.cell >= g.w * g.h)
			continue;
		int best = -1, bestD = rules.stepUp + 1;
		for (int k = 0; k < g.surfaces[sd.cell]; k++) {
			const int sz = g.surface[(size_t)sd.cell * S + k];
			const int d = std::abs(sz - sd.z);
			if (d < bestD && sz >= rules.zMin && sz <= rules.zMax) {
				bestD = d;
				best = k;
			}
		}
		const int node = sd.cell * S + best;
		if (best >= 0 && !reached[node]) {
			reached[node] = 1;
			queue.push_back(node);
		}
	}
	static const int kDx[4] = { 1, -1, 0, 0 }, kDy[4] = { 0, 0, 1, -1 };
	for (size_t qi = 0; qi < queue.size(); qi++) {
		const int node = queue[qi];
		const int cell = node / S;
		const int z = g.surface[node];
		const int x = cell % g.w, y = cell / g.w;
		// Lifts and ladders: straight up to a floor above with nothing solid
		// in between (lift platforms are thin; real floors are thick enough).
		for (int k = 0; k < g.surfaces[cell]; k++) {
			const int uz = g.surface[(size_t)cell * S + k];
			const int un = cell * S + k;
			if (reached[un] || uz <= z || uz > z + rules.lift || uz > rules.zMax || !g.clear(cell, z, uz, rules.height))
				continue;
			reached[un] = 1;
			queue.push_back(un);
		}
		for (int d = 0; d < 4; d++) {
			// Walking (up steps, down drops) to the next cell...
			const int nx = x + kDx[d], ny = y + kDy[d];
			if (nx < 0 || ny < 0 || nx >= g.w || ny >= g.h)
				continue;
			const int n = ny * g.w + nx;
			for (int k = 0; k < g.surfaces[n]; k++) {
				const int nz = g.surface[(size_t)n * S + k];
				const int nn = n * S + k;
				if (reached[nn] || nz > z + rules.stepUp || nz < z - rules.maxDrop || nz < rules.zMin || nz > rules.zMax ||
				    !g.clear(n, nz, z, rules.height))
					continue;
				reached[nn] = 1;
				queue.push_back(nn);
			}
			// ...or jumping a gap with nothing to stand on in it.
			for (int j = 2; j <= rules.jumpCells; j++) {
				const int jx = x + kDx[d] * j, jy = y + kDy[d] * j;
				if (jx < 0 || jy < 0 || jx >= g.w || jy >= g.h)
					break;
				const int mid = (y + kDy[d] * (j - 1)) * g.w + (x + kDx[d] * (j - 1));
				if (!g.clear(mid, z, z, rules.height))
					break;
				bool footing = false; // a floor in the gap: he walks it instead
				for (int k = 0; k < g.surfaces[mid]; k++) {
					const int mz = g.surface[(size_t)mid * S + k];
					footing |= mz <= z + rules.stepUp && mz >= z - rules.jumpDown;
				}
				if (footing)
					break;
				const int t = jy * g.w + jx;
				for (int k = 0; k < g.surfaces[t]; k++) {
					const int tz = g.surface[(size_t)t * S + k];
					const int tn = t * S + k;
					if (reached[tn] || tz > z + rules.jumpUp || tz < z - rules.jumpDown || tz < rules.zMin || tz > rules.zMax ||
					    !g.clear(t, tz, z, rules.height))
						continue;
					reached[tn] = 1;
					queue.push_back(tn);
				}
			}
		}
	}
}

bool reachedBetween(const WalkGrid &g, const std::vector<uint8_t> &reached, int cell, int zLow, int zHigh) {
	for (int k = 0; k < g.surfaces[cell]; k++) {
		const int z = g.surface[(size_t)cell * WalkGrid::kSurfaces + k];
		if (z >= zLow && z <= zHigh && reached[(size_t)cell * WalkGrid::kSurfaces + k])
			return true;
	}
	return false;
}

} // End of namespace Templar
