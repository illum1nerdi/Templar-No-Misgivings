/* Templar: No Misgivings
 *
 * What the minimap and the full map screen share: the cell grid built from
 * the items around the Silencer, and the fog of war (what he has seen).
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

#ifndef TEMPLAR_UI_MAP_DATA_H
#define TEMPLAR_UI_MAP_DATA_H

#include "common/array.h"
#include "common/scummsys.h"

namespace Ultima {
namespace Ultima8 {
class CurrentMap;
class Item;
class ShapeInfo;
}
}

namespace Templar {

/** The grid's cell size in world units. */
static const int kCell = 32;

// Wall ends closer than this (world units) are joined on the maps and in the
// search for where he can walk (joinWallEnds): the Silencer's footpad is 96
// by 96, so he never fits through a narrower gap.
static const int32 kWallJoinGap = 96;

/** What a cell holds at his height; higher values win. */
enum CellKind : uint8 { kNone = 0, kFloor = 1, kWall = 3 };

struct MapBlip {
	int32 x, y;
	bool enemy; // fighting, or on a side hostile to him
};

/** A piece of scenery a glob egg expands into. */
struct GlobPiece {
	const Ultima::Ultima8::ShapeInfo *si;
	int32 x, y, z;    // where the game puts it
	int32 xd, yd, zd; // its footpad
};

/**
 * The fixed scenery pieces of the glob eggs in chunks cx0..cx1, cy0..cy1 (and
 * the eggs close enough for their pieces to reach in) whose items don't exist
 * right now. Most of a level's floors and walls are globs, and the game makes
 * a glob's items only while the egg is in the fast area round the camera
 * (and drops any that land in a chunk outside it), so maps that read only
 * the items would lose walls as the camera moves.
 */
void unexpandedGlobPieces(const Ultima::Ultima8::CurrentMap *map, int cx0, int cy0, int cx1, int cy1,
                          Common::Array<GlobPiece> &out);

/**
 * Fill grid (gridW x gridH cells, cell 0,0 at world gridX,gridY) with the
 * kinds of the items there: floors he can stand on at height pz, low
 * obstacles and walls in his way. avatar is skipped. Living people near his
 * height go into blips when it isn't null. doors, when not null, gets 1 for
 * the wall cells that are doors, sliding walls or panels (walls that aren't
 * plain building walls: their shapes have a family other than generic).
 * Glob scenery counts whether it is expanded or not (unexpandedGlobPieces).
 */
void rasterizeMap(const Ultima::Ultima8::CurrentMap *map, const Ultima::Ultima8::Item *avatar,
                  int32 pz, int32 height, int32 gridX, int32 gridY, int gridW, int gridH,
                  Common::Array<uint8> &grid, Common::Array<MapBlip> *blips,
                  Common::Array<uint8> *doors = nullptr);

/**
 * The height the maps are drawn for: where his feet are, except while he is
 * in the air (jumping, falling, or not standing on anything), when it stays
 * at the floor he left. So a jump doesn't redraw the map for every height he
 * passes through; it changes only if he lands on a different floor.
 */
int32 mapFloorZ(const Ultima::Ultima8::Item *avatar);
/**
 * How tall the maps take him to be: his standing height, so crouching (which
 * lowers his footpad) doesn't change which railings and walls they draw.
 */
int32 mapAvatarHeight(const Ultima::Ultima8::Item *avatar);
/** The height the minimap was last drawn for (input script `do minimap`). */
int32 minimapDrawnZ();

/** How far he sees, in world units. */
static const int32 kSightRange = 2048;

/** True when no wall cell of the grid lies between the two points (within kSightRange). */
bool lineOfSight(const Common::Array<uint8> &grid, int gridW, int gridH, int32 gridX, int32 gridY,
                 int32 x0, int32 y0, int32 x1, int32 y1);

/** Fog of war: has he seen this spot of map number map? */
bool fogSeen(uint32 map, int32 wx, int32 wy);
void fogMark(uint32 map, int32 wx, int32 wy);
/** The world area holding everything seen on a map; false if nothing is. */
bool fogBounds(uint32 map, int32 &x0, int32 &y0, int32 &x1, int32 &y1);

} // End of namespace Templar

#endif
