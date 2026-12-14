/* Templar: No Misgivings
 *
 * Smooth on-screen motion for the Silencer (and, optionally, other actors).
 *
 * The game logic moves actors 30 times a second, and unevenly: an animation
 * frame carries the Silencer its whole distance (up to 12 pixels) on the
 * first tick it is shown and not at all on the ticks it repeats, so a
 * running Silencer advances in bursts with pauses between. With the follow
 * camera gliding smoothly that shows as a jerky sprite, even on a straight
 * run.
 *
 * MotionSmoother draws an actor along a smoothed path instead. First, each
 * logic frame's move is drawn as a steady glide over that frame (the path
 * reaches each logic position one logic frame after the logic does), so
 * there is no 30 Hz stair at higher display rates. Then the drawn position
 * is the average of that path over the last windowMs (a box filter), which
 * evens out the art's uneven strides: a steady run is drawn at a near
 * steady speed, about windowMs / 2 plus one frame behind the logic, and a
 * still actor settles exactly where the logic has it.
 *
 * TurnBlender softens the snap when an actor's facing jumps while it moves:
 * it either shows the facings in between, one after another (FACINGS), or
 * fades the old facing out over the new one (CROSSFADE), over a short time.
 *
 * Both are drawing only: the logic positions, facings and frames, and so
 * every game event, stay exactly the same. Results are whole game pixels,
 * so nothing is drawn between pixels or stretched.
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

#ifndef TEMPLAR_GAME_ACTOR_SMOOTHING_H
#define TEMPLAR_GAME_ACTOR_SMOOTHING_H

#include <stdint.h>

namespace Templar {

/** A position in the engine's world units, with fractions. */
struct MotionPos {
	double x, y, z;
};

class MotionSmoother {
public:
	/** One logic frame (2 kernel ticks at 60 a second), in ms. */
	static constexpr double kFrameMs = 1000.0 / 30.0;
	/** The longest window kept. */
	static constexpr double kMaxWindowMs = 400.0;
	/** A move longer than this on screen (a teleport, a cut) is drawn at once. */
	static constexpr double kSnapPixels = 48.0;

	void reset() { _count = 0; _moved = false; _offX = _offY = 0; }

	/**
	 * x, y, z: the actor's logic position now. logicMs: the logic clock now
	 * (kernel ticks in ms; it only advances while the game runs). nowMs: the
	 * time being drawn on the same clock (logicMs plus the time since that
	 * tick, at most one logic frame). windowMs: the averaging window (0 =
	 * only the glide over each logic frame). anchorX, anchorY: where the
	 * frame shown now puts a steady part of the body (the head and
	 * shoulders), in screen pixels from his logic position. Each animation
	 * frame's art is drawn to go with the step taken with it, so while he
	 * moves it is that point, not his feet, that is averaged: the head then
	 * glides at an even speed and the legs animate under it, instead of the
	 * art's own sway being added on top of an even glide. Returns the
	 * averaged logic position (without the anchor).
	 */
	MotionPos update(int32_t x, int32_t y, int32_t z, double logicMs, double nowMs, double windowMs,
	                 double anchorX = 0.0, double anchorY = 0.0);

	/**
	 * The whole game pixel offset on screen from the logic position to the
	 * position update() returned last (what to add when drawing).
	 */
	int32_t offsetX() const { return _offX; }
	int32_t offsetY() const { return _offY; }

	/** Whether the logic position changed (not a snap) within ms of logicMs. */
	bool movedWithin(double logicMs, double ms) const {
		return _count > 0 && _moved && logicMs - _lastMoveMs <= ms;
	}

private:
	struct Sample {
		double ms;
		int32_t x, y, z;
		double ax, ay;
	};
	struct PathPoint {
		double x, y, z, ax, ay;
	};
	static const int kMaxSamples = 32; // more than kMaxWindowMs of logic frames

	PathPoint pathAt(double ms) const;

	Sample _s[kMaxSamples];
	int _count = 0;                   // samples kept, oldest first
	double _lastMoveMs = 0;
	double _moveStartMs = 0;          // when the current spell of moving began
	bool _moved = false;
	int32_t _offX = 0, _offY = 0;
};

/** How a turn while moving is drawn. */
enum TurnBlendMode {
	kTurnSnap = 0,      // the original: the new facing at once
	kTurnFacings = 1,   // the facings in between, one after another
	kTurnCrossfade = 2  // the old facing fades out over the new one
};

class TurnBlender {
public:
	void reset() { _valid = false; }

	/**
	 * logicDir: the facing the logic has (0-15). step: 1 when the animation
	 * has 16 facings, 2 when it has 8. halfTurnMs: how long a 180 degree turn
	 * takes to draw (smaller turns take their share). moving: whether the
	 * actor is in a moving animation; when it isn't, the logic facing is
	 * drawn as it is (the game plays its own turning animations then).
	 * Returns the facing to draw.
	 */
	int update(int logicDir, int step, double nowMs, TurnBlendMode mode, double halfTurnMs, bool moving);

	/**
	 * With CROSSFADE: the facing being faded out and how opaque it is still
	 * (0-255; 0 = nothing to draw over the new facing).
	 */
	int fadeDir() const { return _fadeDir; }
	int fadeAlpha() const { return _fadeAlpha; }

private:
	bool _valid = false;
	int _logicDir = 0;
	double _drawDir = 0;       // with FACINGS, the drawn facing (fractional while turning)
	double _lastMs = 0;
	int _fadeDir = 0, _fadeAlpha = 0;
	double _fadeStartMs = 0, _fadeMs = 0;
};

/** The shortest signed number of facings from a to b (-7..8, of 16). */
int dirDelta(int a, int b);

} // namespace Templar

#endif
