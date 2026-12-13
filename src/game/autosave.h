/* Templar: No Misgivings
 *
 * Rotating autosaves in the game (the timing and rotation are in
 * autosave-logic.h). Settings: autosave_minutes (0 = off, default 5);
 * autosave_seconds, when set, overrides it (for tests).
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

#ifndef TEMPLAR_GAME_AUTOSAVE_H
#define TEMPLAR_GAME_AUTOSAVE_H

#include "game/autosave-logic.h"

namespace Templar {

/** Called by the engine once a frame, after the game logic ran. */
void autosaveFrame();
/** Called when the engine resets (a new game or a load). */
void autosaveReset();
/**
 * The app is going to the background (Android, iOS): autosave now if the
 * game allows it and there was some play since the last autosave.
 */
void autosaveOnBackground();
/** Take an autosave now (rotating the others). Returns true if it was saved. */
bool autosaveNow(const char *why);

} // End of namespace Templar

#endif
