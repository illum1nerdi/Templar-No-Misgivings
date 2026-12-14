/* Templar: No Misgivings
 *
 * "Weapon Tweaks and Fixes" (Options > Gameplay, templar.ini weapon_tweaks,
 * default on): small changes to how weapons behave in the original, each
 * described where it is applied. For now: the SG-A1 shotgun fired crouched
 * waits as long as its pump takes standing (see combat-logic.h). Off plays
 * every weapon exactly as the original does.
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

#ifndef TEMPLAR_GAME_WEAPON_TWEAKS_H
#define TEMPLAR_GAME_WEAPON_TWEAKS_H

#include "common/config-manager.h"

namespace Templar {

inline bool weaponTweaks() {
	return !ConfMan.hasKey("weapon_tweaks") || ConfMan.getBool("weapon_tweaks");
}

} // End of namespace Templar

#endif
