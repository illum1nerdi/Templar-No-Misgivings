/* Templar: No Misgivings
 *
 * The "instant_falling" setting (default on): the Silencer falls as soon as the
 * floor under him goes, without the original's wait. Off approximates the DOS
 * game, where he hangs on for a moment (measured in DOSBox-X: free fall about
 * 1.4 s after the floor panel under him starts to drop).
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

#ifndef TEMPLAR_GAME_FALLING_H
#define TEMPLAR_GAME_FALLING_H

#include "common/config-manager.h"

namespace Templar {

inline bool instantFalling() {
	return !ConfMan.hasKey("instant_falling") || ConfMan.getBool("instant_falling");
}

} // namespace Templar

#endif
