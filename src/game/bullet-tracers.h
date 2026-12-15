/* Templar: No Misgivings
 *
 * Bullet tracers: a short glowing streak along each bullet the Silencer
 * fires, so a player can see where the shots go in a firefight.
 *
 * The original draws nothing for a bullet in flight (fire types 1, 2, 0xb
 * and 0xd fly as BULLET_SPLASH_SHAPE frame 0); only the splash where it
 * lands. Templar adds a streak, drawing only: the shot's path, damage and
 * timing stay exactly as they were.
 *
 * A shot (SuperSpriteProcess) moves one step every logic frame (2 kernel
 * ticks) from the muzzle toward its target, checking each step for a hit.
 * BulletTracers keeps, for each shot, where it started, its step, how far
 * it is known to fly clear, and where it hit once it has. The streak's
 * head moves at the shot's own speed between logic frames (so it glides at
 * any display rate), never past the clear distance or the hit point; its
 * tail follows the head kTailTicks behind, and the streak is gone once the
 * tail reaches the hit point. Times are in kernel ticks (60 a second), so
 * a pause or a menu freezes the streaks with the game.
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

#ifndef TEMPLAR_GAME_BULLET_TRACERS_H
#define TEMPLAR_GAME_BULLET_TRACERS_H

#include <stdint.h>

namespace Templar {

struct TracerPoint {
	double x = 0, y = 0, z = 0;
};

/** The fire types that fly as plain, unseen bullets (pistols, rifles, shotguns). */
bool isTracerFireType(int fireType);

class BulletTracers {
public:
	static const int kMax = 96;           // shots tracked at once (a shotgun fires 8-10)
	static constexpr double kRoundTicks = 2.0;  // a shot moves one step every 2 kernel ticks
	static constexpr double kTailTicks = 2.0;   // how far the tail trails the head, in time
	static constexpr double kMaxTail = 320.0;   // and at most this far, in world units
	static constexpr double kLifeTicks = 240.0; // forget a shot that never ended after this
	// A shotgun blast (SG-A1: 8 pellets, AC-88: 5) shows streaks for this many
	// of its pellets only (Illuminerdi: 3-5 get the message across).
	static const int kMaxPelletsPerBlast = 4;

	struct Segment {
		TracerPoint tail, head;
		float alpha;   // 0-1, the streak's strength (fades as it drains into the hit)
		bool pellet;   // a shotgun pellet: drawn thinner
	};

	/**
	 * A new shot: its id (the process), muzzle point, step per round and the
	 * tick it set off. Pellets of one blast set off on the same tick; past
	 * kMaxPelletsPerBlast of them get no streak.
	 */
	void start(uint32_t id, const TracerPoint &from, const TracerPoint &step, double tick, bool pellet);
	/** The shot has flown clear up to this point. */
	void clearTo(uint32_t id, const TracerPoint &to);
	/** The shot ended here (a hit, or it left the play area). */
	void end(uint32_t id, const TracerPoint &at);
	/** The shot ended where it was last known to be clear (if it hadn't ended yet). */
	void endAtClear(uint32_t id);

	/**
	 * The streaks to draw at tick (fractional: the logic time being shown).
	 * Drops the shots that are done. Returns how many were written to out.
	 */
	int segments(double tick, Segment *out, int max);

	int count() const { return _count; }
	void clear() { _count = 0; }

private:
	struct Shot {
		uint32_t id;
		TracerPoint from, dir; // dir: unit vector
		double speed;          // world units per tick
		double t0;             // tick it set off
		double clear;          // distance known clear
		double endDist;        // where it ended (if ended)
		bool ended, pellet;
	};
	Shot *find(uint32_t id);

	Shot _shots[kMax];
	int _count = 0;
};

/** The one set of tracers the game draws. */
BulletTracers &bulletTracers();

} // End of namespace Templar

#endif
