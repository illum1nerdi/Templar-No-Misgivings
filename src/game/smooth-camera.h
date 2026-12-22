/* Templar: No Misgivings
 *
 * Smooth scrolling for the "Camera follows Silencer" option.
 *
 * The game logic moves the Silencer 30 times a second, and in uneven steps:
 * his animations carry him a few pixels on some frames and none on others.
 * A camera locked to him jerks the whole screen with every step. The view
 * camera instead follows the logic camera through a critically damped
 * spring, run once per displayed frame on the real clock, so the world
 * scrolls evenly at the display's rate and eases in and out when he starts
 * and stops. It is drawing only: the logic camera (the fast area, sounds,
 * anything usecode asks) is untouched, so the game plays the same.
 *
 * The spring works in screen pixels and the result is rounded to whole game
 * pixels, so nothing is ever drawn between pixels or stretched.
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

#ifndef TEMPLAR_GAME_SMOOTH_CAMERA_H
#define TEMPLAR_GAME_SMOOTH_CAMERA_H

#include <stdint.h>

namespace Templar {

/** A world position in the engine's units (x, y on the floor, z up). */
struct CamPoint {
	int32_t x, y, z;
};

/** Screen offset of a world point in game pixels (Crusader's projection). */
inline double camScreenX(const CamPoint &p) { return (p.x - p.y) / 4.0; }
inline double camScreenY(const CamPoint &p) { return (p.x + p.y) / 8.0 - p.z; }

/**
 * The world point at height z whose screen offset is exactly (sx, sy) whole
 * game pixels. x - y = 4 sx and x + y = 8 (sy + z), so the engine's integer
 * divisions of the camera position give back sx and sy with no remainder.
 */
CamPoint camFromScreen(int32_t sx, int32_t sy, int32_t z);

class SmoothCamera {
public:
	/**
	 * smoothMs: the spring's smooth time (roughly how far behind a moving
	 * Silencer the camera runs, in ms). 0 turns smoothing off.
	 * snapPixels: a jump of the target further than this (a teleport, a new
	 * map, a cut to another camera) moves the view at once.
	 */
	explicit SmoothCamera(double smoothMs = 120.0, double snapPixels = 160.0) :
		_smoothMs(smoothMs), _snapPixels(snapPixels) {}

	void setSmoothMs(double ms) { _smoothMs = ms; }
	void setSnapPixels(double px) { _snapPixels = px; }
	double smoothMs() const { return _smoothMs; }

	/** Forget the state: the next update starts exactly on its target. */
	void reset() { _valid = false; }

	/**
	 * Advance to nowMs (the real clock, any origin) toward the logic camera
	 * target and return the camera to draw from. Calls with the same nowMs
	 * (more than one paint in a frame) return the same point.
	 */
	CamPoint update(const CamPoint &target, uint32_t nowMs);

	/** The last result's screen offset, for checks. */
	int32_t screenX() const { return _outSx; }
	int32_t screenY() const { return _outSy; }

private:
	double _smoothMs, _snapPixels;
	bool _valid = false;
	uint32_t _lastMs = 0;
	double _sx = 0, _sy = 0;     // spring position, screen pixels
	double _vx = 0, _vy = 0;     // spring velocity, pixels per ms
	int32_t _outSx = 0, _outSy = 0;
	CamPoint _out = { 0, 0, 0 };
};

} // namespace Templar

#endif
