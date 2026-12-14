/* Templar: No Misgivings
 *
 * Smooth on-screen motion and turns for actors: see actor-smoothing.h.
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

#include "game/actor-smoothing.h"

#include <math.h>

namespace Templar {

namespace {

double screenX(double x, double y) { return (x - y) / 4.0; }
double screenY(double x, double y, double z) { return (x + y) / 8.0 - z; }

double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

// The drawn path: sample i (logic position P_i taken at time t_i) is
// reached at t_i + one frame, moving in a straight line from P_(i-1).
MotionPos MotionSmoother::pathAt(double ms) const {
	const Sample *s = _s;
	const int n = _count;
	MotionPos p = { (double)s[0].x, (double)s[0].y, (double)s[0].z };
	if (ms <= s[0].ms + kFrameMs)
		return p;
	for (int i = 1; i < n; i++) {
		const double end = s[i].ms + kFrameMs;
		if (ms >= end)
			continue;
		const double start = s[i - 1].ms + kFrameMs;
		const double begin = start > end - kFrameMs ? start : end - kFrameMs;
		if (ms <= begin) {
			p.x = s[i - 1].x;
			p.y = s[i - 1].y;
			p.z = s[i - 1].z;
			return p;
		}
		const double t = (ms - begin) / (end - begin);
		p.x = s[i - 1].x + (s[i].x - s[i - 1].x) * t;
		p.y = s[i - 1].y + (s[i].y - s[i - 1].y) * t;
		p.z = s[i - 1].z + (s[i].z - s[i - 1].z) * t;
		return p;
	}
	p.x = s[n - 1].x;
	p.y = s[n - 1].y;
	p.z = s[n - 1].z;
	return p;
}

MotionPos MotionSmoother::update(int32_t x, int32_t y, int32_t z, double logicMs, double nowMs, double windowMs) {
	windowMs = clampd(windowMs, 0.0, kMaxWindowMs);
	const MotionPos logic = { (double)x, (double)y, (double)z };

	bool snap = _count == 0 || logicMs < _s[_count - 1].ms;
	if (!snap) {
		const Sample &last = _s[_count - 1];
		if (x != last.x || y != last.y || z != last.z) {
			const double dsx = screenX(x, y) - screenX(last.x, last.y);
			const double dsy = screenY(x, y, z) - screenY(last.x, last.y, last.z);
			if (fabs(dsx) > kSnapPixels || fabs(dsy) > kSnapPixels) {
				snap = true;
			} else {
				_lastMoveMs = logicMs;
				_moved = true;
			}
		}
	}
	if (snap) {
		_count = 0;
		_moved = false;
		_lastMoveMs = logicMs;
	}
	// One sample per logic clock value; a change within the same tick
	// replaces it.
	if (_count > 0 && _s[_count - 1].ms == logicMs) {
		_s[_count - 1].x = x;
		_s[_count - 1].y = y;
		_s[_count - 1].z = z;
	} else {
		if (_count == kMaxSamples) {
			for (int i = 1; i < kMaxSamples; i++)
				_s[i - 1] = _s[i];
			_count--;
		}
		_s[_count].ms = logicMs;
		_s[_count].x = x;
		_s[_count].y = y;
		_s[_count].z = z;
		_count++;
	}
	// Drop samples older than the window needs (keeping one before it).
	const double oldest = nowMs - windowMs - 2.0 * kFrameMs;
	int drop = 0;
	while (drop + 1 < _count && _s[drop + 1].ms < oldest)
		drop++;
	if (drop) {
		for (int i = drop; i < _count; i++)
			_s[i - drop] = _s[i];
		_count -= drop;
	}

	MotionPos p;
	if (windowMs <= 0.0) {
		p = pathAt(nowMs);
	} else {
		// The average of the path over the window (midpoint rule, about
		// one sample per 2 ms: the path is piecewise straight, so this is
		// close to exact).
		int steps = (int)(windowMs / 2.0);
		if (steps < 4)
			steps = 4;
		p.x = p.y = p.z = 0.0;
		for (int i = 0; i < steps; i++) {
			const MotionPos q = pathAt(nowMs - windowMs + windowMs * (i + 0.5) / steps);
			p.x += q.x;
			p.y += q.y;
			p.z += q.z;
		}
		p.x /= steps;
		p.y /= steps;
		p.z /= steps;
	}

	// The sorter puts the logic position at x/4 - y/4, x/8 + y/8 - z (whole
	// pixels, each part rounded down); the drawn position goes to the
	// nearest whole pixel.
	const int32_t lsx = x / 4 - y / 4;
	const int32_t lsy = x / 8 + y / 8 - z;
	_offX = (int32_t)floor(screenX(p.x, p.y) + 0.5) - lsx;
	_offY = (int32_t)floor(screenY(p.x, p.y, p.z) + 0.5) - lsy;
	if (fabs(p.x - logic.x) < 0.01 && fabs(p.y - logic.y) < 0.01 && fabs(p.z - logic.z) < 0.01)
		_offX = _offY = 0; // still: exactly where the logic draws him
	return p;
}

int dirDelta(int a, int b) {
	int d = ((b - a) % 16 + 16) % 16;
	return d > 8 ? d - 16 : d;
}

int TurnBlender::update(int logicDir, int step, double nowMs, TurnBlendMode mode, double halfTurnMs, bool moving) {
	logicDir = ((logicDir % 16) + 16) % 16;
	if (step < 1)
		step = 1;
	const double dt = _valid ? clampd(nowMs - _lastMs, 0.0, 100.0) : 0.0;
	_lastMs = nowMs;
	if (!_valid) {
		_valid = true;
		_logicDir = logicDir;
		_drawDir = logicDir;
		_fadeAlpha = 0;
		return logicDir;
	}
	if (!moving || mode == kTurnSnap || halfTurnMs <= 0.0) {
		_logicDir = logicDir;
		_drawDir = logicDir;
		_fadeAlpha = 0;
		return logicDir;
	}

	if (logicDir != _logicDir) {
		const int shown = ((int)floor(_drawDir + 0.5) % 16 + 16) % 16;
		if (mode == kTurnCrossfade) {
			_fadeDir = shown;
			_fadeStartMs = nowMs;
			_fadeMs = halfTurnMs * fabs((double)dirDelta(shown, logicDir)) / 8.0;
			_drawDir = logicDir;
		}
		_logicDir = logicDir;
	}

	if (mode == kTurnFacings) {
		// Turn the drawn facing toward the logic one at 8 facings per
		// halfTurnMs, the short way round.
		const double rate = 8.0 / halfTurnMs;
		double d = (double)logicDir - _drawDir;
		while (d > 8.0)
			d -= 16.0;
		while (d <= -8.0)
			d += 16.0;
		const double move = rate * dt;
		if (fabs(d) <= move)
			_drawDir = logicDir;
		else
			_drawDir += d > 0 ? move : -move;
		while (_drawDir < 0.0)
			_drawDir += 16.0;
		while (_drawDir >= 16.0)
			_drawDir -= 16.0;
		_fadeAlpha = 0;
		// Show whole facings the animation has (every other one with 8).
		int shown = (int)floor(_drawDir / step + 0.5) * step;
		return ((shown % 16) + 16) % 16;
	}

	// Crossfade.
	if (_fadeMs > 0.0) {
		const double t = (nowMs - _fadeStartMs) / _fadeMs;
		_fadeAlpha = t >= 1.0 ? 0 : (int)floor(255.0 * (1.0 - clampd(t, 0.0, 1.0)) + 0.5);
	} else {
		_fadeAlpha = 0;
	}
	return logicDir;
}

} // namespace Templar
