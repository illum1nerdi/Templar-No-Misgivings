/* Templar: No Misgivings
 *
 * Shot spread rules (see combat-logic.h).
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

#include "game/combat-logic.h"

namespace Templar {

bool dodgeWindowForAction(int action, int &timeoutTicks, int &dodgeFactor) {
	// CRUSADER.EXE 10e8:0252, the switch on the translated action number
	// (1128:2105): 1478:27e3 = ticks, 1478:27ed = factor.
	switch (action) {
	case 0x01: // walk
	case 0x02: // retreat (small weapon)
		timeoutTicks = 120;
		dodgeFactor = 3;
		return true;
	case 0x03: // run
	case 0x17: // kneeling combat roll left
	case 0x18: // kneeling combat roll right
	case 0x19: // stop running and draw large weapon
	case 0x22: // start run (small weapon)
	case 0x23: // start run (large weapon)
	case 0x26: // start run
	case 0x27: // stop running and draw small weapon
	case 0x38: // jump forward
	case 0x3a: // quick jump
	case 0x3d: // combat roll left
	case 0x3e: // combat roll right
		timeoutTicks = 120;
		dodgeFactor = 2;
		return true;
	case 0x1c: // slide left
	case 0x1d: // slide right
		timeoutTicks = 60;
		dodgeFactor = 3;
		return true;
	case 0x28: // start kneeling
	case 0x29: // stop kneeling
		timeoutTicks = 75;
		dodgeFactor = 3;
		return true;
	default:
		return false;
	}
}

int crouchedAimSpread(int spread, int bonusPct) {
	if (bonusPct <= 0)
		return spread;
	if (bonusPct > kCrouchAimBonusMax)
		bonusPct = kCrouchAimBonusMax;
	return spread * 100 / (100 + bonusPct);
}

} // namespace Templar
