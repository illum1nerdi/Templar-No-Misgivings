/* Templar: No Misgivings
 *
 * Which rooms the minimap and the full map screen show (see map-rooms.h).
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

#include "ui/map-rooms.h"
#include "ui/map-rooms-data.h"
#include "ui/map-data.h"
#include "game/map-rooms-logic.h"
#include "game/templar-search.h"

#include "common/hashmap.h"
#include "common/stream.h"
#include "common/system.h"

#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gumps/game_map_gump.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item.h"
#include "ultima/ultima8/world/world.h"

#include <stdio.h>
#include <string.h>
#include <atomic>
#include <thread>
#include <utility>
#include <vector>

namespace Templar {

using namespace Ultima::Ultima8;

namespace {

// Rooms are found over the area the map draws plus this much around it (world
// units), so a room crossing the edge of the drawn area is seen whole. What he
// can walk to from the edge of that bigger area counts as reachable.
const int32 kRoomMargin = 4096;
// The area is lined up on this grid so the minimap's moving view reuses it.
const int32 kRoomAlign = 1024;
// The minimap finds its rooms again at least this often (game ticks), so a
// wall panel that drops or a door that opens joins rooms soon after.
const uint32 kRoomRefreshTicks = 30;
// Where he can walk is found again at least this often (it takes longer).
const uint32 kWalkRefreshTicks = 120;
// Walls and doors within this many cells of a shown floor are drawn.
const int kWallPad = 2;

// ---------------------------------------------------------------------------
// Where he has stood: per map and 32-unit cell, a bit per 8 units of height.
// ---------------------------------------------------------------------------

const uint32 kVisitVersion = 1;
Common::HashMap<uint32, uint32> g_visited;
uint32 g_walkGen = 1; // bumped to find where he can walk again (a load, a new game)

bool visitKey(uint32 map, int32 x, int32 y, uint32 &key) {
	if (x < 0 || y < 0 || x >= 65536 || y >= 65536 || map >= 1024)
		return false;
	key = (map << 22) | ((uint32)(x / kCell) << 11) | (uint32)(y / kCell);
	return true;
}

int heightBit(int32 z) {
	return CLIP<int32>(z / 8, 0, 31);
}

// ---------------------------------------------------------------------------
// Marks: rooms flipped by hand (built in, then the user's file)
// ---------------------------------------------------------------------------

struct RoomMark {
	uint32 map;
	int32 x, y, z;
	bool hidden;
};

Common::String g_dataDir;
Common::Array<RoomMark> g_marks; // the user's (minimap-rooms.txt)
bool g_marksLoaded = false;
uint32 g_marksVersion = 1;

void loadMarks() {
	if (g_marksLoaded)
		return;
	g_marksLoaded = true;
	g_marks.clear();
	FILE *f = fopen(roomsOverridesPath().c_str(), "r");
	if (!f)
		return;
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		unsigned map;
		int x, y, z;
		char what[16];
		if (line[0] == '#' || sscanf(line, "%u %d %d %d %15s", &map, &x, &y, &z, what) != 5)
			continue;
		RoomMark m = { map, x, y, z, !strcmp(what, "hide") };
		if (!m.hidden && strcmp(what, "show"))
			continue;
		g_marks.push_back(m);
	}
	fclose(f);
}

bool saveMarks() {
	FILE *f = fopen(roomsOverridesPath().c_str(), "w");
	if (!f)
		return false;
	fprintf(f, "# Templar minimap room marks, made with Ctrl+A over a floor tile (debug builds).\n"
	           "# One room per line, named by a floor point in it: map x y z, then hide or show.\n");
	for (const RoomMark &m : g_marks)
		fprintf(f, "%u %d %d %d %s\n", m.map, m.x, m.y, m.z, m.hidden ? "hide" : "show");
	fclose(f);
	return true;
}

bool inBand(int32 z, int32 pz, int32 height) {
	return z >= pz - height && z <= pz + height / 3;
}

// ---------------------------------------------------------------------------
// Finding the rooms of an area
// ---------------------------------------------------------------------------

struct RoomArea {
	uint32 map = 0;
	int32 pz = 0;
	int32 x = 0, y = 0; // world position of cell 0,0
	RoomMap rooms;
	std::vector<uint8_t> show; // per cell (roomShowMask)
	std::vector<uint8_t> base; // per room: shown without the user's marks
};

int markRoom(const RoomArea &a, int32 x, int32 y) {
	if (x < a.x || y < a.y)
		return -1;
	return roomNear(a.rooms, (x - a.x) / kCell, (y - a.y) / kCell, 1);
}

void applyMark(RoomArea &a, uint32 map, int32 x, int32 y, int32 z, bool hidden, int32 height) {
	if (map != a.map || (x == 0 && y == 0) || !inBand(z, a.pz, height))
		return;
	const int r = markRoom(a, x, y);
	if (r >= 0)
		a.rooms.visible[r] = !hidden;
}

/** Cells [c0, c1] of the grid (cell 0 at origin) that the span [lo, hi) covers by at least min units. */
void coveredCells(int32 lo, int32 hi, int32 origin, int cells, int32 min, int &c0, int &c1) {
	c0 = (int)((lo - origin + kCell - min) / kCell);
	c1 = (int)((hi - origin - min) / kCell);
	if (c1 < c0) // thinner than that: the cell its middle is in
		c0 = c1 = (int)(((lo + hi) / 2 - origin) / kCell);
	c0 = MAX(c0, 0);
	c1 = MIN(c1, cells - 1);
}

/**
 * Everything he could stand on or bump into in the area, at every height.
 * Doors, sliding walls and panels are left out: shut or not, he gets
 * through them some day. So are people and things he can push about.
 */
void buildWalkGrid(const CurrentMap *map, const Item *avatar, int32 x, int32 y, int w, int h, WalkGrid &g,
                   std::vector<WalkSeed> &seeds) {
	g.reset(w, h);
	const int chunk = map->getChunkSize();
	std::vector<WallBox> walls; // plain walls, to join their ends
	// Floors and walls: footpad [x - xd, x) x [y - yd, y), z0 up to z0 + zd.
	auto addScenery = [&](const ShapeInfo *si, const Point3 &l, int32 xd, int32 yd, int32 zd) {
		if (xd <= 0 || yd <= 0 || (!si->is_solid() && !si->is_land()))
			return;
		const int32 thin = MIN(xd, yd), longest = MAX(xd, yd);
		const bool wallShaped = si->is_solid() && si->is_fixed() && zd >= 64 && (thin <= 64 || longest >= 4 * thin);
		if (wallShaped && si->_family != ShapeInfo::SF_GENERIC)
			return; // a door, sliding wall or panel
		const int32 z0 = l.z, z1 = l.z + zd;
		if (wallShaped)
			walls.push_back({ l.x - xd, l.y - yd, l.x, l.y, z0, z1 });
		int gx0, gx1, gy0, gy1;
		// The top of a wall isn't somewhere to walk, even when its shape says
		// land (many walls do): walking along them would join rooms the
		// walls keep apart.
		const bool wallTop = thin < 64 && zd >= 64;
		if (!wallTop && (si->is_land() || (si->is_solid() && thin >= 64))) {
			// Its top is somewhere to stand (half a cell covered counts):
			// floors, and solid things wide enough.
			coveredCells(l.x - xd, l.x, x, w, kCell / 2, gx0, gx1);
			coveredCells(l.y - yd, l.y, y, h, kCell / 2, gy0, gy1);
			for (int gy = gy0; gy <= gy1; gy++)
				for (int gx = gx0; gx <= gx1; gx++)
					g.addSurface(gy * w + gx, z1);
		}
		if (si->is_solid() && zd > 0) {
			// In the way (a quarter of a cell covered counts, so thin walls leave no gaps).
			coveredCells(l.x - xd, l.x, x, w, kCell / 4, gx0, gx1);
			coveredCells(l.y - yd, l.y, y, h, kCell / 4, gy0, gy1);
			for (int gy = gy0; gy <= gy1; gy++)
				for (int gx = gx0; gx <= gx1; gx++)
					g.addBlock(gy * w + gx, z0, z1);
		}
	};
	const int cx0 = MAX(0, (int)(x / chunk) - 1), cy0 = MAX(0, (int)(y / chunk) - 1);
	const int cx1 = MIN(MAP_NUM_CHUNKS - 1, (int)((x + w * kCell) / chunk) + 1);
	const int cy1 = MIN(MAP_NUM_CHUNKS - 1, (int)((y + h * kCell) / chunk) + 1);
	for (int ccy = cy0; ccy <= cy1; ccy++) {
		for (int ccx = cx0; ccx <= cx1; ccx++) {
			const Common::List<Item *> *items = map->getItemList(ccx, ccy);
			if (!items)
				continue;
			for (const Item *item : *items) {
				if (item == avatar)
					continue;
				const ShapeInfo *si = item->getShapeInfo();
				if (!si || si->is_editor() || item->hasFlags(Item::FLG_INVISIBLE))
					continue;
				const Point3 l = item->getLocation();
				int32 xd, yd, zd;
				item->getFootpadWorld(xd, yd, zd);
				const bool person = item->hasFlags(Item::FLG_IN_NPC_LIST) || (si->_flags & ShapeInfo::SI_CRU_NPC) ||
				                    dynamic_cast<const Actor *>(item);
				const bool pickup = si->_family == ShapeInfo::SF_CRUWEAPON || si->_family == ShapeInfo::SF_CRUAMMO ||
				                    si->_family == ShapeInfo::SF_CRUBOMB || si->_family == ShapeInfo::SF_CRUINVITEM;
				if (person || pickup) {
					// Somewhere he can get to: nobody puts people or things to
					// pick up in scenery he can't reach.
					const int32 cx = l.x - xd / 2 - x, cy = l.y - yd / 2 - y;
					if (cx >= 0 && cy >= 0 && cx < w * kCell && cy < h * kCell)
						seeds.push_back({ (cy / kCell) * w + cx / kCell, l.z });
					continue;
				}
				if (item->canDrag())
					continue;
				addScenery(si, l, xd, yd, zd);
			}
		}
	}
	// Glob scenery that isn't expanded right now (see unexpandedGlobPieces).
	Common::Array<GlobPiece> pieces;
	unexpandedGlobPieces(map, cx0, cy0, cx1, cy1, pieces);
	for (const GlobPiece &gp : pieces)
		addScenery(gp.si, Point3(gp.x, gp.y, gp.z), gp.xd, gp.yd, gp.zd);
	// Corners and joins the walls leave open are too narrow for him (and
	// the maps draw them shut).
	std::vector<WallBox> joins;
	joinWallEnds(walls, kWallJoinGap, 32, joins);
	for (const WallBox &b : joins) {
		int gx0, gx1, gy0, gy1;
		coveredCells(b.x0, b.x1, x, w, kCell / 4, gx0, gx1);
		coveredCells(b.y0, b.y1, y, h, kCell / 4, gy0, gy1);
		for (int gy = gy0; gy <= gy1; gy++)
			for (int gx = gx0; gx <= gx1; gx++)
				g.addBlock(gy * w + gx, b.z0, b.z1);
	}
}

/** Where he can walk over an area, and which of it he can get to (see findRooms). */
struct WalkCache {
	WalkGrid walk;
	std::vector<uint8_t> reached;
	uint32 map = 0, tick = 0, gen = 0;
	int32 x = -1, y = -1, z = 0;
	int w = 0, h = 0;
	bool valid = false;
};

/**
 * Finding the rooms of an area comes in two halves: what is read from the
 * game (gatherRooms, on the game's thread) and the working out (solveRooms),
 * which reads nothing but this and its WalkCache, so the minimap can do it on
 * another thread instead of holding up a frame.
 */
struct RoomJob {
	RoomArea area; // map, pz, x, y; the rooms come out here
	int w = 0, h = 0;
	int32 height = 0;
	std::vector<uint8_t> cells;     // RoomCell per cell
	bool walkBuilt = false;         // the WalkCache's grid is new: find where he can get to
	std::vector<WalkSeed> seeds;    // where he has been, people and things, the area's edge
	Common::Array<RoomMark> marks;  // the built-in marks, then the user's
	uint builtinMarks = 0;
};

/** The game-reading half of finding the rooms of the area x, y (w x h cells) at height pz. */
void gatherRooms(const CurrentMap *map, const Item *avatar, int32 pz, int32 height, int32 x, int32 y, int w, int h,
                 WalkCache &wc, RoomJob &job) {
	RoomArea &a = job.area;
	a.map = map->getNum();
	a.pz = pz;
	a.x = x;
	a.y = y;
	job.w = w;
	job.h = h;
	job.height = height;
	// The rooms at his height, as the maps draw them.
	Common::Array<uint8> grid, doors;
	rasterizeMap(map, avatar, pz, height, x, y, w, h, grid, nullptr, &doors);
	job.cells.resize(grid.size());
	for (uint i = 0; i < grid.size(); i++)
		job.cells[i] = doors[i] ? kRoomDoor : grid[i] == kFloor ? kRoomFloor : kRoomBlock;

	// Where he can walk, climb, drop or jump to on his floor, from where he
	// has stood and from the people and things about. It is kept a while for
	// the same area and height.
	const uint32 tick = Kernel::get_instance()->getFrameNum();
	job.walkBuilt = false;
	if (!wc.valid || wc.x != x || wc.y != y || wc.w != w || wc.h != h || wc.map != a.map || wc.z != pz ||
	    tick - wc.tick >= kWalkRefreshTicks || wc.gen != g_walkGen) {
		wc.valid = true;
		wc.z = pz;
		wc.x = x;
		wc.y = y;
		wc.w = w;
		wc.h = h;
		wc.map = a.map;
		wc.tick = tick;
		wc.gen = g_walkGen;
		job.walkBuilt = true;
		std::vector<WalkSeed> &seeds = job.seeds;
		seeds.clear();
		buildWalkGrid(map, avatar, x, y, w, h, wc.walk, seeds);
		for (const auto &v : g_visited) {
			if ((v._key >> 22) != a.map)
				continue;
			const int32 cx = (int32)((v._key >> 11) & 0x7FF) * kCell - x;
			const int32 cy = (int32)(v._key & 0x7FF) * kCell - y;
			if (cx < 0 || cy < 0 || cx >= w * kCell || cy >= h * kCell)
				continue;
			for (int b = 0; b < 32; b++)
				if ((v._value >> b) & 1)
					seeds.push_back({ (cy / kCell) * w + cx / kCell, b * 8 + 4 });
		}
		// Not the edge of the area: the scenery outside the buildings runs on
		// to it, and he can't get there (Illuminerdi, 2026-12-15). The area
		// reaches 4096 units past what the map draws, so a way round further
		// out than that is all this misses.
	}

	job.marks.clear();
	for (const BuiltinRoomMark &m : kBuiltinRoomMarks) {
		RoomMark rm = { m.map, m.x, m.y, m.z, m.hidden };
		job.marks.push_back(rm);
	}
	job.builtinMarks = job.marks.size();
	loadMarks();
	for (const RoomMark &m : g_marks)
		job.marks.push_back(m);
}

/** The working out: which rooms there are, which he can get to, and what the maps show. */
void solveRooms(RoomJob &job, WalkCache &wc) {
	RoomArea &a = job.area;
	const int w = job.w, h = job.h;
	labelRooms(job.cells.data(), w, h, a.rooms);
	if (job.walkBuilt) {
		WalkRules rules;
		rules.height = job.height;
		// Nothing higher than his floor (steps and ramps up to as high again
		// as he is tall): a way round over roofs, wall tops or the floor above
		// doesn't count (Illuminerdi, 2026-12-15). Down and back up again
		// does: the catwalks over mission 1's pool are reached by lift.
		rules.zMax = a.pz + job.height;
		walkReach(wc.walk, job.seeds, rules, wc.reached);
	}

	// A room is reachable if he can get onto its floor anywhere (or through
	// one of its doors).
	std::vector<int> roomSeeds;
	for (int i = 0; i < w * h; i++)
		if (a.rooms.room[i] >= 0 && reachedBetween(wc.walk, wc.reached, i, a.pz - job.height, a.pz + job.height / 3))
			roomSeeds.push_back(i);
	markReachable(a.rooms, roomSeeds, false);

	for (uint i = 0; i < job.marks.size(); i++) {
		if (i == job.builtinMarks)
			a.base = a.rooms.visible;
		const RoomMark &m = job.marks[i];
		applyMark(a, m.map, m.x, m.y, m.z, m.hidden, job.height);
	}
	if (job.builtinMarks == job.marks.size())
		a.base = a.rooms.visible;
	roomShowMask(a.rooms, kWallPad, a.show);
}

/** Find the rooms of the area x, y (w x h cells) at height pz, all at once. */
void findRooms(const CurrentMap *map, const Item *avatar, int32 pz, int32 height, int32 x, int32 y, int w, int h,
               RoomArea &a) {
	static WalkCache walk; // the minimap's own is kept by its worker
	RoomJob job;
	gatherRooms(map, avatar, pz, height, x, y, w, h, walk, job);
	solveRooms(job, walk);
	a = std::move(job.area);
}

/** The area to find rooms over for a grid: the grid and a margin, lined up. */
void areaFor(int32 gridX, int32 gridY, int gridW, int gridH, int32 &x, int32 &y, int &w, int &h) {
	x = MAX<int32>(0, (gridX - kRoomMargin) / kRoomAlign * kRoomAlign);
	y = MAX<int32>(0, (gridY - kRoomMargin) / kRoomAlign * kRoomAlign);
	const int32 x1 = (gridX + gridW * kCell + kRoomMargin + kRoomAlign - 1) / kRoomAlign * kRoomAlign;
	const int32 y1 = (gridY + gridH * kCell + kRoomMargin + kRoomAlign - 1) / kRoomAlign * kRoomAlign;
	w = (x1 - x) / kCell;
	h = (y1 - y) / kCell;
}

// The minimap's last area.
RoomArea g_cache;
bool g_cacheValid = false;
uint32 g_cacheTick = 0, g_cacheVersion = 0;
int32 g_cacheW = 0, g_cacheH = 0;
uint32 g_roomsGen = 0; // bumped when the rooms found so far no longer hold (a load, a new game)

// The minimap finds its rooms again on this thread, so the frame that would
// have done it (up to 10 ms or more, with where he can walk) isn't late: a
// late frame shows as a hitch, and with black frame insertion as a flash.
// Until it is done the minimap keeps using the last ones.
struct RoomWorker {
	std::thread thread;
	std::atomic<bool> done{ false };
	bool busy = false;
	RoomJob job;
	WalkCache walk;
	uint32 gen = 0, version = 0, tick = 0;
	~RoomWorker() {
		if (thread.joinable())
			thread.join();
	}
};
RoomWorker g_worker;

/** Take the worker's rooms when it is done (wait: until then). */
void workerCollect(bool wait) {
	if (!g_worker.busy || (!wait && !g_worker.done.load(std::memory_order_acquire)))
		return;
	g_worker.thread.join();
	g_worker.busy = false;
	if (g_worker.gen != g_roomsGen)
		return; // a load or a new game since it started
	g_cache = std::move(g_worker.job.area);
	g_cacheValid = true;
	g_cacheTick = g_worker.tick;
	g_cacheVersion = g_worker.version;
	g_cacheW = g_worker.job.w;
	g_cacheH = g_worker.job.h;
}

void workerStart(const CurrentMap *map, const Item *avatar, int32 pz, int32 height, int32 x, int32 y, int w, int h) {
	g_worker.job = RoomJob();
	gatherRooms(map, avatar, pz, height, x, y, w, h, g_worker.walk, g_worker.job);
	g_worker.gen = g_roomsGen;
	g_worker.version = g_marksVersion;
	g_worker.tick = Kernel::get_instance()->getFrameNum();
	g_worker.done.store(false, std::memory_order_relaxed);
	g_worker.busy = true;
	g_worker.thread = std::thread([] {
		solveRooms(g_worker.job, g_worker.walk);
		g_worker.done.store(true, std::memory_order_release);
	});
}

// The room flipped last, blinking on the minimap.
Common::HashMap<uint32, bool> g_flashCells;
uint32 g_flashMap = 0;
uint32 g_flashUntil = 0;
bool g_flashHidden = false;

int32 avatarHeight(const Item *avatar) {
	return mapAvatarHeight(avatar);
}

} // namespace

const char *const kRoomsSaveMember = "TPLROOMS";

void roomsReset() {
	g_visited.clear();
	g_walkGen++;
	g_roomsGen++;
	g_cacheValid = false;
}

void roomsSave(Common::WriteStream *ws) {
	ws->writeUint32LE(kVisitVersion);
	ws->writeUint32LE(g_visited.size());
	for (const auto &v : g_visited) {
		ws->writeUint32LE(v._key);
		ws->writeUint32LE(v._value);
	}
}

void roomsLoad(Common::ReadStream *rs) {
	roomsReset();
	if (!rs)
		return; // an older save: nowhere stood yet
	const uint32 version = rs->readUint32LE();
	if (rs->eos() || version < 1)
		return;
	const uint32 count = rs->readUint32LE();
	for (uint32 n = 0; n < count && !rs->eos() && !rs->err(); n++) {
		const uint32 key = rs->readUint32LE();
		const uint32 bits = rs->readUint32LE();
		if (rs->eos() || rs->err())
			break;
		g_visited[key] = bits;
	}
}

void roomsSetDataDir(const Common::String &dir) {
	g_dataDir = dir;
	g_marksLoaded = false;
	g_marksVersion++;
}

Common::String roomsOverridesPath() {
	if (g_dataDir.empty())
		return "minimap-rooms.txt";
	const char last = g_dataDir.lastChar();
	return g_dataDir + (last == '/' || last == '\\' ? "" : "/") + "minimap-rooms.txt";
}

void roomsNoteAvatar() {
	const MainActor *av = getMainActor();
	World *world = World::get_instance();
	if (!av || av->isDead() || !world || !world->getCurrentMap())
		return;
	const Point3 p = av->getLocation();
	// Only where he stands: not in the air (mapFloorZ holds the floor he left).
	if (mapFloorZ(av) != p.z)
		return;
	int32 xd, yd, zd;
	av->getFootpadWorld(xd, yd, zd);
	uint32 key;
	if (!visitKey(world->getCurrentMap()->getNum(), p.x - xd / 2, p.y - yd / 2, key))
		return;
	g_visited[key] |= 1u << heightBit(p.z);
}

void roomsHide(const CurrentMap *map, const Item *avatar, int32 pz, int32 height, int32 gridX, int32 gridY,
               int gridW, int gridH, Common::Array<uint8> &grid, bool cached) {
	int32 ax, ay;
	int aw, ah;
	areaFor(gridX, gridY, gridW, gridH, ax, ay, aw, ah);
	RoomArea local;
	RoomArea *a = &local;
	const uint32 tick = Kernel::get_instance()->getFrameNum();
	if (cached) {
		a = &g_cache;
		workerCollect(false);
		// The rooms found hold the grid with this much round it (world units;
		// none is needed past the map's edge at 0), for this map and marks.
		auto holds = [&](int32 margin) {
			return g_cacheValid && g_cache.map == map->getNum() && g_cacheVersion == g_marksVersion &&
			       MAX<int32>(0, gridX - margin) >= g_cache.x && MAX<int32>(0, gridY - margin) >= g_cache.y &&
			       gridX + gridW * kCell + margin <= g_cache.x + g_cacheW * kCell &&
			       gridY + gridH * kCell + margin <= g_cache.y + g_cacheH * kCell;
		};
		// The old ones still do if they hold the grid with half the margin round
		// it, at his height, and aren't too old. Otherwise new ones are found,
		// and the old ones are used meanwhile if they still hold the grid (even
		// at another height: a step up or down, just for a frame or two).
		const bool current = holds(kRoomMargin / 2) && g_cache.pz == pz && tick - g_cacheTick < kRoomRefreshTicks;
		if (!current) {
			if (!holds(0))
				workerCollect(true);
			if (!holds(0)) {
				// Nothing to show meanwhile (a new map or marks): find them now.
				workerStart(map, avatar, pz, height, ax, ay, aw, ah);
				workerCollect(true);
			} else if (!g_worker.busy) {
				workerStart(map, avatar, pz, height, ax, ay, aw, ah);
			}
		}
		aw = g_cacheW;
		ah = g_cacheH;
	} else {
		findRooms(map, avatar, pz, height, ax, ay, aw, ah, local);
	}
	for (int gy = 0; gy < gridH; gy++) {
		const int32 wy = gridY + gy * kCell + kCell / 2;
		const int ry = (wy - a->y) / kCell;
		for (int gx = 0; gx < gridW; gx++) {
			uint8 &c = grid[gy * gridW + gx];
			if (c == kNone)
				continue;
			const int32 wx = gridX + gx * kCell + kCell / 2;
			const int rx = (wx - a->x) / kCell;
			if (wx < a->x || wy < a->y || rx >= aw || ry >= ah)
				continue;
			if (!a->show[ry * aw + rx])
				c = kNone;
		}
	}
}

int roomsVisibleCells(const CurrentMap *map, const Item *avatar, int32 x, int32 y, int w, int h,
                      Common::Array<uint8> &out) {
	out.resize(w * h);
	for (uint i = 0; i < out.size(); i++)
		out[i] = 0;
	if (!map || !avatar || w <= 0 || h <= 0)
		return 0;
	// The map at his height, as the maps draw it.
	Common::Array<uint8> grid;
	rasterizeMap(map, avatar, mapFloorZ(avatar), avatarHeight(avatar), x, y, w, h, grid, nullptr, nullptr);
	const Point3 p = avatar->getLocation();
	int32 xd, yd, zd;
	avatar->getFootpadWorld(xd, yd, zd);
	const double ox = (double)(p.x - xd / 2 - x) / kCell, oy = (double)(p.y - yd / 2 - y) / kCell;
	if (ox < 0 || oy < 0 || ox >= w || oy >= h)
		return 0;
	// Rays out from him, every quarter of a degree, half a cell a step: each
	// marks the floor and walls it passes until it hits a wall (which it
	// marks too: he sees its face). Empty cells let it through unmarked
	// (the space past a ledge, or the level's edge).
	int n = 0;
	const int kRays = 1440;
	const int maxSteps = 2 * (w + h);
	for (int r = 0; r < kRays; r++) {
		const double a = r * (2.0 * M_PI / kRays);
		const double dx = cos(a) * 0.5, dy = sin(a) * 0.5;
		double fx = ox, fy = oy;
		for (int i = 0; i < maxSteps; i++) {
			const int cx = (int)fx, cy = (int)fy;
			if (fx < 0 || fy < 0 || cx >= w || cy >= h)
				break;
			const int c = cy * w + cx;
			const uint8 k = grid[c];
			if (k != kNone && !out[c]) {
				out[c] = 1;
				n++;
			}
			if (k == kWall && i > 2)
				break;
			fx += dx;
			fy += dy;
		}
	}
	return n;
}

bool roomsToggleAt(int32 x, int32 y, int32 z) {
	const MainActor *av = getMainActor();
	World *world = World::get_instance();
	if (!av || !world || !world->getCurrentMap())
		return false;
	const CurrentMap *map = world->getCurrentMap();
	const int32 height = avatarHeight(av);
	int32 ax, ay;
	int aw, ah;
	areaFor(x, y, 1, 1, ax, ay, aw, ah);
	RoomArea a;
	findRooms(map, av, z, height, ax, ay, aw, ah, a);
	const int r = markRoom(a, x, y);
	if (r < 0) {
		logEvent("room at %d %d %d: no floor there", x, y, z);
		return false;
	}
	const bool hide = a.rooms.visible[r] != 0;
	// One mark per room: drop the ones already in it.
	for (uint i = 0; i < g_marks.size();) {
		const RoomMark &m = g_marks[i];
		if (m.map == a.map && inBand(m.z, z, height) && markRoom(a, m.x, m.y) == r)
			g_marks.remove_at(i);
		else
			i++;
	}
	// A room flipped back to what the maps would show anyway needs no mark.
	if (!hide != (a.base[r] != 0)) {
		RoomMark m = { a.map, x, y, z, hide };
		g_marks.push_back(m);
	}
	const bool saved = saveMarks();
	g_marksVersion++;

	g_flashCells.clear();
	int cells = 0;
	for (int i = 0; i < aw * ah; i++) {
		if (a.rooms.room[i] != r)
			continue;
		uint32 key;
		if (visitKey(a.map, ax + (i % aw) * kCell, ay + (i / aw) * kCell, key))
			g_flashCells[key] = true;
		cells++;
	}
	g_flashMap = a.map;
	g_flashHidden = hide;
	g_flashUntil = Kernel::get_instance()->getFrameNum() + 45; // kernel frames (30 a second): 1.5 s
	logEvent("room map %u at %d %d %d (%d cells, was %s) now %s%s", a.map, x, y, z, cells,
	         a.rooms.reachable[r] ? "reachable" : "unreachable", hide ? "hidden" : "shown",
	         saved ? "" : " (could not save the marks)");
	return true;
}

void roomsLogState(int32 x, int32 y, int32 z) {
	const MainActor *av = getMainActor();
	World *world = World::get_instance();
	if (!av || !world || !world->getCurrentMap())
		return;
	int32 ax, ay;
	int aw, ah;
	areaFor(x, y, 1, 1, ax, ay, aw, ah);
	RoomArea a;
	findRooms(world->getCurrentMap(), av, z, avatarHeight(av), ax, ay, aw, ah, a);
	const int r = markRoom(a, x, y);
	if (r < 0)
		logEvent("room at %d %d %d: no floor there", x, y, z);
	else
		logEvent("room at %d %d %d: %s, %s", x, y, z, a.rooms.reachable[r] ? "reachable" : "unreachable",
		         a.rooms.visible[r] ? "shown" : "hidden");
}

bool roomsToggleUnderMouse() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	GameMapGump *gmg = engine ? engine->getGameMapGump() : nullptr;
	const MainActor *av = getMainActor();
	if (!gmg || !av)
		return false;
	int32 mx, my;
	Mouse::get_instance()->getMouseCoords(mx, my);
	gmg->ScreenSpaceToGump(mx, my);
	// The floor tile under the mouse: what the game's own click trace hits,
	// if that is the top of something flat.
	Point3 c;
	const Item *hit = getItem(gmg->TraceCoordinates(mx, my, c));
	if (hit) {
		int32 xd, yd, zd;
		hit->getFootpadWorld(xd, yd, zd);
		if (c.z == hit->getLocation().z + zd && roomsToggleAt(c.x, c.y, c.z))
			return true;
	}
	// Otherwise (a wall, a crate, a person): the point at his floor's height
	// under the mouse, from where he is drawn on screen.
	int32 sx, sy;
	if (!gmg->GetLocationOfItem(av->getObjId(), sx, sy))
		return false;
	const Point3 p = av->getLocation();
	const int32 z = mapFloorZ(av);
	const int32 du = mx - sx, dv = my - sy + (z - p.z);
	const int32 wx = p.x + 2 * du + 4 * dv, wy = p.y - 2 * du + 4 * dv;
	if (roomsToggleAt(wx, wy, z))
		return true;
	logEvent("room under the mouse: no floor at %d %d %d", wx, wy, z);
	return false;
}

bool roomsFlash(uint32 map, int32 wx, int32 wy, bool &hidden) {
	if (g_flashCells.empty() || map != g_flashMap || (int32)(Kernel::get_instance()->getFrameNum() - g_flashUntil) > 0)
		return false;
	uint32 key;
	if (!visitKey(map, wx, wy, key) || !g_flashCells.contains(key))
		return false;
	hidden = g_flashHidden;
	return true;
}

} // End of namespace Templar


