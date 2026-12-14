/* Templar: No Misgivings
 *
 * Checks the arithmetic of Modern movement (src/game/movement-logic.cpp):
 * animation speeds run the right number of animation ticks over time, start
 * skipping always leaves a frame to play, and free analog movement goes the
 * way the stick points at the speed it is pushed, with the legs keeping up.
 * Run by tests/run_tests.py --smoke-only; exits 0 when every check passes.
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
#include <stdio.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

static int ticksOver(int pct, int gameTicks) {
	int acc = 0, total = 0;
	for (int i = 0; i < gameTicks; i++)
		total += animTicksThisTick(acc, pct);
	return total;
}

int main() {
	// Animation speed.
	check(ticksOver(100, 60) == 60, "100% runs one animation tick per game tick");
	check(ticksOver(150, 60) == 90, "150% runs 90 animation ticks in 60 game ticks");
	check(ticksOver(200, 30) == 60, "200% runs two a tick");
	check(ticksOver(50, 60) == 30, "50% runs one every other tick");
	check(ticksOver(125, 8) == 10, "125% spreads the extra ticks evenly");
	{
		int acc = 0, most = 0;
		for (int i = 0; i < 20; i++) {
			const int n = animTicksThisTick(acc, 150);
			most = n > most ? n : most;
		}
		check(most == 2, "150% never runs more than two in one tick");
	}
	{
		int acc = 0;
		check(animTicksThisTick(acc, 5000) == 8 && acc == 0, "a huge speed is capped at 8 and keeps no backlog");
	}

	// Start skipping.
	check(skipStartFrames(0, 10, 7) == 7, "stop-and-draw: 3 of 10 frames left plays from frame 7");
	check(skipStartFrames(0, 6, 6) == 5, "skipping every frame still plays the last one");
	check(skipStartFrames(0, 6, 99) == 5, "skipping too many is clamped");
	check(skipStartFrames(1, 10, 0) == 1, "no skip leaves the start alone");
	check(skipStartFrames(4, 5, 3) == 4, "a one-frame range is left alone");

	// Analog speed.
	const double dz = 0.25, runAt = 0.8;
	check(analogSpeed(0.2, dz, runAt, 8, 17, true, false) == 0, "inside the deadzone he stands");
	check(fabs(analogSpeed(0.25001, dz, runAt, 8, 17, true, false) - 4) < 0.01, "just out of the deadzone: half walking speed");
	check(fabs(analogSpeed(0.8, dz, runAt, 8, 17, true, false) - 8) < 0.01, "at the run threshold: walking speed");
	check(fabs(analogSpeed(1.0, dz, runAt, 8, 17, true, false) - 17) < 0.01, "full push: running speed");
	check(fabs(analogSpeed(1.0, dz, runAt, 8, 17, true, true) - 8) < 0.01, "walk mode caps it at walking speed");
	check(analogSpeed(0.5, dz, runAt, 8, 17, false, false) == 8 && analogSpeed(0.9, dz, runAt, 8, 17, false, false) == 17,
	      "two-speed mode: walk, then run");
	{
		bool rising = true;
		double last = 0;
		for (double m = 0.26; m <= 1.0; m += 0.01) {
			const double v = analogSpeed(m, dz, runAt, 8, 17, true, false);
			rising &= v >= last;
			last = v;
		}
		check(rising, "speed never drops as the stick is pushed further");
	}

	// Analog direction.
	double dx, dy;
	analogVector(0, 10, dx, dy);
	check(fabs(dx) < 1e-9 && fabs(dy + 10) < 1e-9, "north is -y");
	analogVector(9000, 10, dx, dy);
	check(fabs(dx - 10) < 1e-9 && fabs(dy) < 1e-9, "east is +x");
	analogVector(2000, 10, dx, dy);
	check(fabs(sqrt(dx * dx + dy * dy) - 10) < 1e-9, "the same speed at any angle");
	check(analogFacing8(0) == 0 && analogFacing8(4400) == 2 && analogFacing8(9000) == 4 && analogFacing8(35999) == 0 &&
	      analogFacing8(-4500) == 14 && analogFacing8(20000) == 8, "the nearest of the eight facings");

	// The legs.
	{
		double phase = 0;
		int frame = advanceStride(phase, 0, 16, 1, 17);
		check(frame == 1, "the stride starts on the first looping frame");
		frame = advanceStride(phase, 32, 16, 1, 17);
		check(frame == 3, "two frame-lengths of ground move the legs two frames");
		for (int i = 0; i < 100; i++)
			frame = advanceStride(phase, 8, 16, 1, 17);
		check(frame >= 1 && frame < 17, "the stride wraps round the loop");
		const double before = phase;
		frame = advanceStride(phase, 0, 16, 1, 17);
		check(phase == before, "standing still keeps the legs where they are");
	}

	printf("%s\n", g_failures ? "movement: FAILED" : "movement: all ok");
	return g_failures ? 1 : 0;
}
