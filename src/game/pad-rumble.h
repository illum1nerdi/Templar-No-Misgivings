/* Templar: No Misgivings
 *
 * Controller rumble: a jolt when the Silencer is hit, and a shake for
 * explosions that fades with distance. Strength is the "pad_rumble" setting
 * (0-100 percent, 0 = off).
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

#ifndef TEMPLAR_GAME_PAD_RUMBLE_H
#define TEMPLAR_GAME_PAD_RUMBLE_H

#include "common/scummsys.h"

namespace Templar {

/**
 * Set by the platform layer: rumble every connected controller. low and
 * high are the two motors (0-65535), ms how long. Null when there is none.
 */
extern void (*g_padRumbleHook)(uint16 low, uint16 high, uint32 ms);

/** The controlled actor took a hit of this much damage. */
void padRumbleHit(int damage);
/** Something exploded at x,y,z (world coordinates). */
void padRumbleExplosion(int32 x, int32 y, int32 z);
/** A short rumble at the current strength (the options menu, when it changes). */
void padRumbleTest();

/** Distance (world units) at which an explosion stops being felt. */
static const int32 kRumbleExplosionRange = 1280;

} // End of namespace Templar

#endif
