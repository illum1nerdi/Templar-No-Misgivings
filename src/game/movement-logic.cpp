/* Templar: No Misgivings
 *
 * See movement-logic.h.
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

#include "game/movement-logic.h"

#include <math.h>

namespace {
const double kPi = 3.14159265358979323846; // M_PI is not standard (MinGW lacks it)
}

namespace Templar {

int animTicksThisTick(int &acc, int pct) {
	if (pct <= 0)
		pct = 100;
	acc += pct;
	int n = 0;
	while (acc >= 100 && n < 8) {
		acc -= 100;
		n++;
	}
	if (n == 8 && acc >= 100)
		acc = 0; // never let a huge speed build up a backlog
	return n;
}

unsigned skipStartFrames(unsigned start, unsigned end, int skip) {
	if (skip <= 0 || end <= start + 1)
		return start;
	unsigned s = start + (unsigned)skip;
	if (s > end - 1)
		s = end - 1;
	return s;
}

double analogSpeed(double mag, double deadzone, double runAt, double walk, double run,
                   bool proportional, bool walkOnly) {
	if (mag <= deadzone)
		return 0;
	if (mag > 1)
		mag = 1;
	double v;
	if (!proportional) {
		v = mag >= runAt ? run : walk;
	} else if (mag < runAt) {
		const double t = (mag - deadzone) / (runAt - deadzone);
		v = walk * (0.5 + 0.5 * t);
	} else {
		const double t = runAt >= 1 ? 1 : (mag - runAt) / (1 - runAt);
		v = walk + (run - walk) * t;
	}
	if (walkOnly && v > walk)
		v = walk;
	return v;
}

void analogVector(int angleCentidegrees, double speed, double &dx, double &dy) {
	const double a = angleCentidegrees * kPi / 18000.0;
	dx = sin(a) * speed;
	dy = -cos(a) * speed;
}

int analogFacing8(int angleCentidegrees) {
	int cd = ((angleCentidegrees % 36000) + 36000) % 36000;
	return (((cd + 2250) / 4500) % 8) * 2;
}

int advanceStride(double &phase, double moved, double frameLength, int first, int size) {
	if (size <= first + 1)
		return first;
	if (phase < first)
		phase = first;
	if (frameLength > 0)
		phase += moved / frameLength;
	const double span = size - first;
	while (phase >= size)
		phase -= span;
	return (int)phase;
}

} // namespace Templar
