/* Templar: No Misgivings
 *
 * SDL3 keyboard to ScummVM (Common::KeyCode) translation.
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

#ifndef TEMPLAR_PLATFORM_SDL3_KEYS_H
#define TEMPLAR_PLATFORM_SDL3_KEYS_H

#include "common/keyboard.h"
#include "common/str.h"

namespace Templar {

Common::KeyCode sdlKeyToCommon(uint32 sdlKey);
byte sdlModToCommon(uint16 sdlMod);
uint16 keyToAscii(Common::KeyCode key, byte flags);

/** Name <-> keycode for input scripts ("return", "a", "f1", "kp5", ...). */
Common::KeyCode keyFromName(const Common::String &name);
Common::String keyName(Common::KeyCode key);

} // End of namespace Templar

#endif
