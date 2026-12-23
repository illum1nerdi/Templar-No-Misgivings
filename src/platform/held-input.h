/* Templar: No Misgivings
 *
 * Keys and pad buttons held right now (the usecode key check).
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


#ifndef TEMPLAR_PLATFORM_HELD_INPUT_H
#define TEMPLAR_PLATFORM_HELD_INPUT_H

#include "common/events.h"

namespace Templar {

// Keys and pad buttons held right now, as the input arrives from SDL or an
// input script (before the keymapper turns bound keys into actions). The
// original's 1478:31a2, kept by its INT 9 handler, counted held keys.
void noteHeldInput(const Common::Event &event);
unsigned heldInputCount();

// CapsLock, as the keyboard shows it (real key events carry it; an input
// script's CapsLock presses toggle it, starting off).
void noteCapsLock(const Common::Event &event, bool fromScript);
bool capsLockOn();

} // End of namespace Templar

#endif
