/* Templar: No Misgivings
 *
 * Which rooms the minimap and the full map screen show.
 *
 * Maps have floor the Silencer can never get to: rooms with no way in that
 * are only there as scenery beyond the walls. The maps leave those out. A
 * room counts as reachable when he could get onto its floor: walking, up
 * steps and lifts, dropping down or jumping short gaps, and through doors
 * (shut or not: doors, sliding walls and panels all open some day), from
 * where he has stood, from people and things to pick up, or from the edge of
 * the area looked at. What he sees of a room is still up to the fog of war,
 * so a room behind a shut door shows only once the door opens.
 *
 * Where the guess is wrong, a room can be flipped between shown and hidden:
 * built-in fixes (map-rooms-data.h) and, in debug builds, Ctrl+A over a floor
 * tile, which saves to minimap-rooms.txt in the data folder. Both name a room
 * by one floor point in it (map number and world x, y, z): no game data.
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

#ifndef TEMPLAR_UI_MAP_ROOMS_H
#define TEMPLAR_UI_MAP_ROOMS_H

#include "common/array.h"
#include "common/str.h"
#include "common/scummsys.h"

namespace Common {
class ReadStream;
class WriteStream;
}

namespace Ultima {
namespace Ultima8 {
class CurrentMap;
class Item;
}
}

namespace Templar {

/**
 * The cells he has stood on are kept with the save game (member
 * kRoomsSaveMember; older saves start with none).
 */
extern const char *const kRoomsSaveMember;
void roomsReset();
void roomsSave(Common::WriteStream *ws);
void roomsLoad(Common::ReadStream *rs);

/** The folder minimap-rooms.txt (the Ctrl+A marks) is kept in. */
void roomsSetDataDir(const Common::String &dir);
/** Its full path. */
Common::String roomsOverridesPath();

/** Called every frame: notes the cell he stands on. */
void roomsNoteAvatar();

/**
 * Clear the cells of hidden rooms from a map grid built by rasterizeMap for
 * the same height (and the walls only they border). cached: the minimap,
 * which calls it every few frames, may reuse the rooms found a moment ago.
 */
void roomsHide(const Ultima::Ultima8::CurrentMap *map, const Ultima::Ultima8::Item *avatar, int32 pz, int32 height,
               int32 gridX, int32 gridY, int gridW, int gridH, Common::Array<uint8> &grid, bool cached);

/**
 * The camera's bounds ("Keep camera in the level", game/edge-camera.h): the
 * cells (32 world units) of the area from world x, y, w x h cells, that he
 * can see from where he stands: the floor at his height and the walls round
 * it, up to the first wall or door in each direction. Not what lies behind
 * walls (scenery rooms and the props past a level's border), and not empty
 * space. out gets w * h entries, 1 where he sees. Only the area around the
 * view is loaded in full, so keep it near him. Returns how many cells.
 */
int roomsVisibleCells(const Ultima::Ultima8::CurrentMap *map, const Ultima::Ultima8::Item *avatar, int32 x, int32 y,
                      int w, int h, Common::Array<uint8> &out);

/**
 * Debug builds (Ctrl+A): flip the room under the mouse between shown and
 * hidden on the maps, and save the mark. Returns false if there is no
 * floor under the mouse.
 */
bool roomsToggleUnderMouse();

/**
 * Flip the room with the floor at world x, y, z on the current map (input
 * script `do room X Y Z`, and Ctrl+A). Returns false if there's no room there.
 */
bool roomsToggleAt(int32 x, int32 y, int32 z);

/** Log whether the room at x, y, z is shown (input script `do roomstate X Y Z`). */
void roomsLogState(int32 x, int32 y, int32 z);

/** A room flipped a moment ago: its cells blink on the minimap. */
bool roomsFlash(uint32 map, int32 wx, int32 wy, bool &hidden);

} // End of namespace Templar

#endif
