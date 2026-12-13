/* Templar: No Misgivings
 *
 * Smooth scrolling for the "Camera follows Silencer" option (see the header).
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

#include "game/smooth-camera.h"

#include <math.h>

namespace Templar {

CamPoint camFromScreen(int32_t sx, int32_t sy, int32_t z) {
	CamPoint p;
	p.x = 2 * sx + 4 * (sy + z);
	p.y = -2 * sx + 4 * (sy + z);
	p.z = z;
	return p;
}

// One axis of a critically damped spring (the closed form from Game
// Programming Gems 4, "Critically Damped Ease-In/Ease-Out Smoothing"):
// stable for any time step, no overshoot on a step change.
static void springStep(double &pos, double &vel, double target, double smoothMs, double dtMs) {
	const double omega = 2.0 / smoothMs;
	const double x = omega * dtMs;
	const double decay = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);
	const double change = pos - target;
	const double temp = (vel + omega * change) * dtMs;
	vel = (vel - omega * temp) * decay;
	pos = target + (change + temp) * decay;
}

CamPoint SmoothCamera::update(const CamPoint &target, uint32_t nowMs) {
	const double tx = camScreenX(target);
	const double ty = camScreenY(target);

	if (_valid && nowMs == _lastMs && target.z == _out.z)
		return _out;

	bool snap = !_valid || _smoothMs <= 0.0;
	if (!snap && (fabs(tx - _sx) > _snapPixels || fabs(ty - _sy) > _snapPixels))
		snap = true;

	if (snap) {
		_sx = tx;
		_sy = ty;
		_vx = _vy = 0.0;
	} else {
		double dt = (double)(uint32_t)(nowMs - _lastMs);
		// A long stall (a load, a breakpoint, the window dragged) shouldn't
		// fling the camera: treat it as one ordinary frame.
		if (dt > 100.0)
			dt = 1000.0 / 60.0;
		springStep(_sx, _vx, tx, _smoothMs, dt);
		springStep(_sy, _vy, ty, _smoothMs, dt);
		// Close enough and nearly still: settle exactly on the target so a
		// standing Silencer is drawn where the logic camera has him.
		if (fabs(tx - _sx) < 0.25 && fabs(ty - _sy) < 0.25 &&
		        fabs(_vx) < 0.001 && fabs(_vy) < 0.001) {
			_sx = tx;
			_sy = ty;
			_vx = _vy = 0.0;
		}
	}
	_valid = true;
	_lastMs = nowMs;

	_outSx = (int32_t)floor(_sx + 0.5);
	_outSy = (int32_t)floor(_sy + 0.5);
	_out = camFromScreen(_outSx, _outSy, target.z);
	return _out;
}

} // namespace Templar
