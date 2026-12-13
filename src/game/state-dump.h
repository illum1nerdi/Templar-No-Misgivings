/* Templar: No Misgivings
 *
 * State dumps in dbxxtender's "dbxx-state 1" text format (input script
 * "state NAME"), so a moment of this port can be compared with the same
 * moment of the DOS original, dumped from emulator memory.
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

#ifndef TEMPLAR_GAME_STATE_DUMP_H
#define TEMPLAR_GAME_STATE_DUMP_H

#include "common/str.h"

namespace Templar {

/** Write the game state to path; returns the number of values, or -1. */
int writeStateDump(const Common::String &path, const Common::String &moment);

} // namespace Templar

#endif
