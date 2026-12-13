/* Templar: No Misgivings
 *
 * Checks the follow camera's smoothing (src/game/smooth-camera.cpp) with a
 * made-up Silencer that moves the way the game moves him: 30 times a second,
 * in uneven steps (2-10 pixels, with pauses), as the walk animation carries
 * him. The camera locked to him jumps; the smoothed camera must scroll
 * evenly, in whole pixels, without falling far behind, settle exactly on him
 * when he stops, and cut at once for a teleport.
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

#include "game/smooth-camera.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

// Screen x steps (pixels per 30 Hz game frame) measured from the game's
// walk: the Silencer at the start of mission 1, camera locked to him.
static const int kWalkSteps[] = { 2, 8, 8, 4, 2, 4, 4, 4, 0, 0, 10, 6, 0, 2, 4, 6, 2, 8, 8, 4, 2, 4, 4, 4, 0, 0, 10, 6, 0, 2, 4, 6 };
static const int kNumSteps = sizeof(kWalkSteps) / sizeof(kWalkSteps[0]);

// A world point drawn at screen (sx, sy), height z: Crusader's projection.
static CamPoint fromScreen(int sx, int sy, int z) { return camFromScreen(sx, sy, z); }

int main() {
	// The projection round trip: whole pixels in, the same pixels out.
	{
		bool ok = true;
		for (int sx = -50; sx <= 50; sx += 7)
			for (int sy = -40; sy <= 40; sy += 9)
				for (int z = 0; z <= 96; z += 48) {
					CamPoint p = camFromScreen(sx, sy, z);
					// The engine's own integer arithmetic (ItemSorter::BeginDisplayList).
					if ((p.x - p.y) / 4 != sx || (p.x + p.y) / 8 - p.z != sy || p.z != z)
						ok = false;
				}
		check(ok, "camFromScreen gives whole-pixel camera positions the engine reads back exactly");
	}

	// Walk at 60 Hz display for a few seconds, then stop.
	SmoothCamera cam(120.0);
	int lockedSx = 1000, sy = 500;
	const int z = 48;
	uint32_t now = 0;
	int prevOut = 0, maxStep = 0, maxLag = 0, zeroMoves = 0, backward = 0, movingFrames = 0;
	int lockedMaxStep = 0;
	bool first = true;
	for (int frame = 0; frame < 60 * 4; frame++) {
		now = (uint32_t)(frame * 1000 / 60);
		// The game frame (30 Hz) that has run by this display frame.
		int gameFrame = frame / 2;
		if (frame % 2 == 0 && gameFrame < 90) {
			int step = kWalkSteps[gameFrame % kNumSteps];
			lockedSx += step;
			if (step > lockedMaxStep)
				lockedMaxStep = step;
		}
		cam.update(fromScreen(lockedSx, sy, z), now);
		int out = cam.screenX();
		if (!first && gameFrame >= 8 && gameFrame < 90) {
			// Steady walking: compare frame to frame.
			int d = out - prevOut;
			if (d > maxStep) maxStep = d;
			if (d < 0) backward++;
			if (d == 0) zeroMoves++;
			movingFrames++;
			int lag = lockedSx - out;
			if (lag > maxLag) maxLag = lag;
		}
		prevOut = out;
		first = false;
	}
	printf("     locked camera: up to %d px per game frame; smoothed: up to %d px per display frame, %d still frames of %d, lag up to %d px\n",
	       lockedMaxStep, maxStep, zeroMoves, movingFrames, maxLag);
	check(maxStep <= 4, "smoothed camera moves at most 4 px per 60 Hz frame while walking (locked: up to 10)");
	check(backward == 0, "smoothed camera never steps backward while the Silencer walks forward");
	check(zeroMoves * 4 < movingFrames, "smoothed camera keeps scrolling through the walk's pauses");
	check(maxLag <= 40, "smoothed camera stays within 40 px of the Silencer");
	check(cam.screenX() == lockedSx && cam.screenY() == sy, "smoothed camera settles exactly on the Silencer after he stops");

	// Every result is a whole-pixel camera position.
	{
		CamPoint p = cam.update(fromScreen(lockedSx, sy, z), now + 16);
		check((p.x - p.y) % 4 == 0 && (p.x + p.y) % 8 == 0, "camera positions are whole game pixels");
	}

	// Two paints in one frame draw from the same camera.
	{
		SmoothCamera c(120.0);
		c.update(fromScreen(0, 0, 0), 0);
		CamPoint a = c.update(fromScreen(30, 0, 0), 16);
		CamPoint b = c.update(fromScreen(30, 0, 0), 16);
		check(a.x == b.x && a.y == b.y && a.z == b.z, "a second paint in the same frame doesn't move the camera");
	}

	// A teleport (or a new map) cuts straight to the new place.
	{
		SmoothCamera c(120.0);
		c.update(fromScreen(0, 0, 0), 0);
		c.update(fromScreen(0, 0, 0), 16);
		c.update(fromScreen(2000, -900, 0), 33);
		check(c.screenX() == 2000 && c.screenY() == -900, "a teleport moves the view at once");
	}

	// A short hop (the Silencer jumps up a step) eases in without overshoot.
	{
		SmoothCamera c(120.0);
		c.update(fromScreen(0, 0, 0), 0);
		bool over = false;
		int prev = 0;
		bool mono = true;
		for (int f = 1; f < 120; f++) {
			c.update(fromScreen(0, -24, 24), (uint32_t)(f * 1000 / 60));
			if (c.screenY() < -24) over = true;
			if (c.screenY() > prev) mono = false;
			prev = c.screenY();
		}
		check(!over && mono && c.screenY() == -24, "a step up eases in smoothly and lands exactly, no overshoot");
	}

	// A long stall (loading, the window dragged) doesn't fling the camera.
	{
		SmoothCamera c(120.0);
		c.update(fromScreen(0, 0, 0), 0);
		c.update(fromScreen(100, 0, 0), 5000);
		check(c.screenX() > 0 && c.screenX() < 50, "a 5 s stall moves the camera like one frame, not all the way");
	}

	// Smoothing 0 is the old locked camera.
	{
		SmoothCamera c(0.0);
		c.update(fromScreen(0, 0, 0), 0);
		c.update(fromScreen(37, 11, 0), 16);
		check(c.screenX() == 37 && c.screenY() == 11, "smoothing 0 stays locked to the Silencer");
	}

	printf("%s\n", g_failures ? "camera: FAILED" : "camera: all checks passed");
	return g_failures ? 1 : 0;
}
