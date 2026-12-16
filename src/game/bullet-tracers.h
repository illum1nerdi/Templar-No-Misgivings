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
 * The shot sets off from a point the animation data gives (near the
 * Silencer's feet plus a small offset), not from the gun as drawn. So the
 * streak is drawn from the barrel tip of the gun picture instead (found in
 * the weapon overlay frame when the shot fires, see
 * paintBulletTracers' caller), and blends into the shot's real line over its
 * first kBlend world units (or by the hit, if sooner): the drawn start is
 * moved by the muzzle's screen offset times 1 - distance / blend. The
 * streak always ends where the shot really lands.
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

/** A screen offset in game pixels (x right, y down). */
struct TracerScreenOffset {
	double x = 0, y = 0;
};

/** The fire types that fly as plain, unseen bullets (pistols, rifles, shotguns). */
bool isTracerFireType(int fireType);

class BulletTracers {
public:
	static const int kMax = 96;           // shots tracked at once (a shotgun fires 8-10)
	static constexpr double kRoundTicks = 2.0;  // a shot moves one step every 2 kernel ticks
	static constexpr double kTailTicks = 1.4;   // how far the tail trails the head, in time
	static constexpr double kMaxTail = 224.0;   // and at most this far, in world units (30% shorter than at first, Illuminerdi)
	static constexpr double kLifeTicks = 240.0; // forget a shot that never ended after this
	// A shotgun blast (SG-A1: 8 pellets, AC-88: 5) shows streaks for this many
	// of its pellets only (Illuminerdi: 3-5 get the message across).
	static const int kMaxPelletsPerBlast = 4;
	static constexpr double kBlend = 320.0;     // the drawn start joins the real line by here
	static constexpr double kTailGlowDist = 96.0; // the tail end stays lit for this far from the gun
	static constexpr float kTailGlow = 0.6f;
	// The streak fades in over this many game pixels from the gun's tip
	// (Illuminerdi): the Silencer has 16 poses but aims all round, so the
	// first pixels by the barrel are where its angle shows; the bullet
	// appears a little way out instead.
	static constexpr double kFadeInPixels = 20.0; // default of tracer_fade_px (debug menu)
	static constexpr int kFadeInPixelsMax = 60;
	static const int kLengthPctMin = 20, kLengthPctMax = 200; // tracer_length range

	typedef TracerScreenOffset ScreenOffset;

	struct Segment {
		TracerPoint tail, head; // on the shot's real line
		TracerPoint from;       // the shot's start (drawn at the gun's tip)
		// Where the streak bends onto the real line (the end of the blend),
		// when that lies between the tail and the head.
		bool hasMid;
		TracerPoint mid;
		double fadeMid;           // the streak's fade at mid (tail 0, head 1)
		// Each point is drawn moved by muzzle times its weight (1 at the
		// shot's start, 0 from the end of the blend on).
		ScreenOffset muzzle;
		double wTail, wHead;      // (mid's weight is 0)
		float alpha;   // 0-1, the streak's strength (fades as it drains into the hit)
		// How bright the tail end is (0-1): lit while the tail is still at
		// the gun, so the first frames show the streak leaving the barrel,
		// then fading to nothing as the tail moves off.
		float tailGlow;
		bool pellet;   // a shotgun pellet: drawn thinner
	};

	/**
	 * A new shot: its id (the process), muzzle point, step per round and the
	 * tick it set off. Pellets of one blast set off on the same tick; past
	 * kMaxPelletsPerBlast of them get no streak.
	 */
	void start(uint32_t id, const TracerPoint &from, const TracerPoint &step, double tick, bool pellet,
	           const ScreenOffset &muzzle = ScreenOffset());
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
	// lengthPct scales the tail (tracer_length in the debug menu, 100 = as above).
	int segments(double tick, Segment *out, int max, int lengthPct = 100);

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
		ScreenOffset muzzle;   // the gun's tip on screen, from the start's
	};
	Shot *find(uint32_t id);

	Shot _shots[kMax];
	int _count = 0;
};

/** The one set of tracers the game draws. */
BulletTracers &bulletTracers();

} // End of namespace Templar

#endif
