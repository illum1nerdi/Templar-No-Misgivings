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

/**
 * "ledge_stop" (default on, Illuminerdi): the Silencer's walks and runs stop
 * at the very edge of a ledge instead of stepping off it. Off: he walks off
 * and falls (ScummVM).
 */
inline bool ledgeStop() {
	return !ConfMan.hasKey("ledge_stop") || ConfMan.getBool("ledge_stop");
}

/**
 * "jump_at_edge" (default on, Illuminerdi): a jump pressed while running
 * toward a ledge waits until he reaches the edge, so an early press still
 * makes the longest jump. Off: the jump starts at once.
 */
inline bool jumpAtEdge() {
	return !ConfMan.hasKey("jump_at_edge") || ConfMan.getBool("jump_at_edge");
}

/** How far ahead (world units) a ledge makes the jump wait: "jump_at_edge_reach", default 256 = one floor tile. */
inline int32 jumpAtEdgeReach() {
	return ConfMan.hasKey("jump_at_edge_reach") ? ConfMan.getInt("jump_at_edge_reach") : 256;
}

/**
 * Where a fall of the Silencer gave up sliding off an edge it couldn't leave
 * (walls on the open side). He rests there: the footing check leaves him alone
 * until he moves, instead of starting the same endless slide again.
 */
struct RestSpot {
	bool set = false;
	int32 x = 0, y = 0, z = 0;
};

inline RestSpot &restSpot() {
	static RestSpot spot;
	return spot;
}

inline void setRestSpot(int32 x, int32 y, int32 z) {
	RestSpot &r = restSpot();
	r.set = true;
	r.x = x;
	r.y = y;
	r.z = z;
}

inline bool atRestSpot(int32 x, int32 y, int32 z) {
	const RestSpot &r = restSpot();
	return r.set && r.x == x && r.y == y && r.z == z;
}

} // namespace Templar

#endif
