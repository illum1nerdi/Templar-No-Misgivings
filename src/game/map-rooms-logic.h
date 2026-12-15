/* Templar: No Misgivings
 *
 * Rooms on the minimap: the floor of a map split into rooms by its walls,
 * which rooms the Silencer can get into, and which the maps show.
 *
 * Plain grid arithmetic with no engine in it (tests/rooms checks it). The
 * engine side (src/ui/map-rooms.cpp) fills the grid from the map's items.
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

#ifndef TEMPLAR_GAME_MAP_ROOMS_LOGIC_H
#define TEMPLAR_GAME_MAP_ROOMS_LOGIC_H

#include <stdint.h>
#include <vector>

namespace Templar {

/** What a grid cell is for finding rooms. */
enum RoomCell : uint8_t {
	kRoomBlock = 0, // nothing to walk on, a wall, or anything else in the way
	kRoomFloor = 1, // floor at the height the rooms are found for
	kRoomDoor = 2,  // a door, sliding wall or panel: shut or not, it leads somewhere
};

/**
 * The rooms of a grid of w x h cells (cell x, y at index y * w + x).
 * A room is a patch of floor cells joined side to side (not corner to
 * corner). Rooms that touch the same door (a patch of door cells) are in the
 * same region: he can walk from one to the other once the door opens.
 */
struct RoomMap {
	int w = 0, h = 0;
	std::vector<int32_t> room;       // per cell: its room, or -1 if not floor
	int count = 0;                   // number of rooms
	std::vector<int32_t> region;     // per room: its region (the lowest room number in it)
	std::vector<uint8_t> edge;       // per room: touches the edge of the grid
	std::vector<uint8_t> reachable;  // per room: he can get there (markReachable)
	std::vector<uint8_t> visible;    // per room: the maps show it (reachable, then overrides)
};

/** Find the rooms and regions of cells (RoomCell values). */
void labelRooms(const uint8_t *cells, int w, int h, RoomMap &out);

/**
 * Mark the regions he can get into: those holding a seed cell (a cell he has
 * stood on; a seed that isn't floor counts for the rooms within one cell of
 * it), and, when edgeOpen, those touching the grid's edge (the grid is only
 * part of the map, so such a room may go on to somewhere he has been).
 * visible starts as a copy of reachable.
 */
void markReachable(RoomMap &m, const std::vector<int> &seeds, bool edgeOpen);

/** The room at cell x, y, else the nearest within radius cells; -1 if none. */
int roomNear(const RoomMap &m, int x, int y, int radius);

/**
 * Which cells the maps draw: the floor of visible rooms, and anything that
 * isn't floor (walls, doors, things in the way) within pad cells of such a
 * floor. Walls that only border hidden rooms go with them.
 */
void roomShowMask(const RoomMap &m, int pad, std::vector<uint8_t> &out);

// ---------------------------------------------------------------------------
// Wall joins
// ---------------------------------------------------------------------------

/** A wall's box in world units: [x0, x1) x [y0, y1), z0 up to z1. */
struct WallBox {
	int32_t x0, y0, x1, y1, z0, z1;
};

/**
 * Pieces that join walls whose ends stop short of each other: the corners of
 * rooms and the joins between wall sections are often left open by a few
 * units (the wall's picture covers them), and the gap is far too narrow for
 * him, but the maps and the search for where he can walk would go through
 * it. Two walls closer than maxGap (but not touching), standing side by side
 * at least minZ high, get the end of each that points at the other carried
 * on across the gap: that closes it, and makes a corner of an L.
 */
void joinWallEnds(const std::vector<WallBox> &walls, int32_t maxGap, int32_t minZ, std::vector<WallBox> &out);

// ---------------------------------------------------------------------------
// Walking between heights
// ---------------------------------------------------------------------------

/**
 * Everything he could stand on or bump into in a grid of w x h cells, at
 * every height: per cell, the tops of things (surfaces) and the height spans
 * of solid things that aren't doors (blocks).
 */
struct WalkGrid {
	static const int kSurfaces = 6; // kept per cell (the highest are dropped)
	static const int kBlocks = 8;
	int w = 0, h = 0;
	std::vector<int16_t> surface; // cell * kSurfaces + k
	std::vector<uint8_t> surfaces; // per cell
	std::vector<int16_t> block0, block1; // cell * kBlocks + k: [block0, block1)
	std::vector<uint8_t> blocks;

	void reset(int width, int height);
	void addSurface(int cell, int z);
	void addBlock(int cell, int z0, int z1);
	/** Room for him (height tall) to stand at z in the cell, coming from height zFrom. */
	bool clear(int cell, int z, int zFrom, int height) const;
};

struct WalkRules {
	int height = 80;   // how tall he is
	int stepUp = 40;   // the most he climbs from one cell to the next (steps, a crate)
	int maxDrop = 1024; // the most he drops (falls are one way, but they get him there)
	int jumpCells = 3; // a gap he jumps: up to this many cells, landing...
	int jumpUp = 8;    // ...no higher than this above where he took off,
	int jumpDown = 64; // ...and no lower than this below
	int lift = 256;    // straight up through open air (lifts, ladders): at most this far
	// Only surfaces from zMin to zMax: the maps find where he can get to
	// without going above his own floor, so a way round over roofs, wall
	// tops or the floor above doesn't count (Illuminerdi, 2026-12-15).
	int zMin = -32768, zMax = 32767;
};

/** A place he can be: a cell and the height of his feet. */
struct WalkSeed {
	int cell;
	int z;
};

/**
 * Which surfaces he can get to from the seeds (each seed starts on the
 * surface in its cell nearest its height, within stepUp). reached has
 * w * h * kSurfaces entries.
 */
void walkReach(const WalkGrid &g, const std::vector<WalkSeed> &seeds, const WalkRules &rules,
               std::vector<uint8_t> &reached);

/** Whether a reached surface of the cell lies within [zLow, zHigh]. */
bool reachedBetween(const WalkGrid &g, const std::vector<uint8_t> &reached, int cell, int zLow, int zHigh);

} // End of namespace Templar

#endif
