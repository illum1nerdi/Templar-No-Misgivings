/* Templar: No Misgivings
 *
 * Built-in room fixes for the maps (see map-rooms.h): rooms the automatic
 * guess gets wrong, each named by one floor point in it. Only map numbers
 * and world coordinates, no game data. New ones come from the Ctrl+A marks
 * saved in minimap-rooms.txt (same fields, same order).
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

#ifndef TEMPLAR_UI_MAP_ROOMS_DATA_H
#define TEMPLAR_UI_MAP_ROOMS_DATA_H

namespace Templar {

struct BuiltinRoomMark {
	unsigned map;
	int x, y, z;
	bool hidden; // true: never shown; false: always shown
};

// { map, x, y, z, hidden }
static const BuiltinRoomMark kBuiltinRoomMarks[] = {
	{ 0, 0, 0, 0, false } // (placeholder: map 0 is never played; keeps the array non-empty)
};

} // End of namespace Templar

#endif
