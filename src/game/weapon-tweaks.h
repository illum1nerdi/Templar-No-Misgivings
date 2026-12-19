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

/**
 * Options > Gameplay > AIM (aim_mode): precise (the default) starts the
 * Silencer's shots at his gun's barrel and keeps them tight on the aim
 * crosshair (combat-logic.h preciseAimSpread); original is the game's own.
 */
inline bool preciseAim() {
	return !ConfMan.hasKey("aim_mode") || ConfMan.get("aim_mode") != "original";
}

/**
 * Options > Gameplay > AUTO AIM (auto_aim, default on as the original): the
 * Silencer's shots go to the best target ahead, which the targeting reticle
 * marks. Off: no lock-on and no reticle; shots go along the aim crosshair's
 * line, at the height of the first target it crosses (Item::fireWeapon).
 */
inline bool autoAim() {
	return !ConfMan.hasKey("auto_aim") || ConfMan.getBool("auto_aim");
}

} // End of namespace Templar

#endif
