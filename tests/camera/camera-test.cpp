/* Templar: No Misgivings
 *
 * Checks the follow camera's smoothing (src/game/smooth-camera.cpp) with a
 * made-up Silencer that moves the way the game moves him: 30 times a second,
 * in uneven steps (2-10 pixels, with pauses), as the walk animation carries
 * him. The camera locked to him jumps; the smoothed camera must scroll
 * evenly, in whole pixels, without falling far behind, settle exactly on him
 * when he stops, and cut at once for a teleport. Then "Stop camera at level
 * edges" (src/game/edge-camera.cpp) on a made-up square room: the camera
 * stops at the walls, slides along them, and never loses the Silencer.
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
#include "game/edge-camera.h"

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


	// ---- Stop camera at level edges ----
	{
		// A square room, world x and y 8192..16384, in a 65536 map; a
		// 640x480 view.
		LevelGrid g;
		g.reset(65536);
		for (int y = 8192 + 256; y <= 16384; y += 256)
			for (int x = 8192 + 256; x <= 16384; x += 256)
				g.addItem(x, y, 256, 256); // floor tiles
		const int hw = 320, hh = 240, z = 0;
		uint32_t clk = 0; // the real clock, 30 updates a second
		const CamPoint centre = { 12288, 12288, 0 };
		const int csx = (int)camScreenX(centre), csy = (int)camScreenY(centre);

		check(g.emptyArea(csx, csy, z, hw, hh) == 0.0, "edges: the room's middle shows no emptiness");
		const double all = g.emptyArea(-20000, 0, z, hw, hh);
		check(fabs(all - 640.0 * 480.0) < 1.0, "edges: a view outside the level is all emptiness (640x480 px)");
		const CamPoint east = { 16384, 12288, 0 };
		const double edge = g.emptyArea((int)camScreenX(east), (int)camScreenY(east), z, hw, hh);
		check(edge > 640.0 * 480.0 * 0.3 && edge < 640.0 * 480.0 * 0.7, "edges: a view centred on a wall shows about half emptiness");

		// Walk east (world +x) up to and past the wall: the camera stops
		// showing no emptiness, and keeps the Silencer on screen. In a
		// 640x480 view the camera's last clear place is 1600 world units from
		// the wall (the view's corner reaches that far); keeping him in the
		// middle 70% of the view (224 px each side) lets him get 896 units
		// ahead of it.
		EdgeCamera e;
		CamPoint t = centre;
		e.update(g, t, csx, csy, hw, hh, clk += 33);
		bool shown = false, lost = false;
		int lastX = 0, stoppedAt = 0;
		for (int i = 0; i < 400; i++) {
			t.x += 16; // 4 px right, 2 px down a step
			const int psx = (int)camScreenX(t), psy = (int)camScreenY(t);
			CamPoint c = e.update(g, t, psx, psy, hw, hh, clk += 33);
			if (g.emptyArea(e.screenX(), e.screenY(), z, hw, hh) > 0.5 && t.x <= 16384 - 1600 + 896)
				shown = true;
			if (abs(psx - e.screenX()) > hw * 7 / 10 || abs(psy - e.screenY()) > hh * 7 / 10)
				lost = true;
			if (t.x == 16384 - 1600 + 896)
				stoppedAt = c.x;
			lastX = c.x;
		}
		check(!shown, "edges: walking toward a wall, the camera shows no emptiness while it can help it");
		check(stoppedAt <= 16384 - 1600 && stoppedAt > 16384 - 1700, "edges: the camera stops short of the wall while the Silencer walks on");
		check(!lost, "edges: the Silencer stays in the middle 70% of the view, even past the wall");
		check(lastX > stoppedAt, "edges: past the stop the camera moves only as much as keeping him on screen needs");

		// Walk along the wall (world +y) while pressing into it (+x): the
		// camera slides along y, stopped in x.
		EdgeCamera s;
		CamPoint w = { 14400, 10000, 0 };
		s.update(g, w, (int)camScreenX(w), (int)camScreenY(w), hw, hh, clk += 33);
		for (int i = 0; i < 60; i++) { // into the wall until stopped
			w.x += 16;
			s.update(g, w, (int)camScreenX(w), (int)camScreenY(w), hw, hh, clk += 33);
		}
		CamPoint before = s.update(g, w, (int)camScreenX(w), (int)camScreenY(w), hw, hh, clk += 33);
		CamPoint after = before;
		for (int i = 0; i < 100; i++) {
			w.x += 2;
			w.y += 32;
			after = s.update(g, w, (int)camScreenX(w), (int)camScreenY(w), hw, hh, clk += 33);
		}
		check(after.y - before.y > 2400 && abs(after.x - before.x) < 300,
		      "edges: walking along a wall the camera slides along it instead of stopping");
		check(g.emptyArea(s.screenX(), s.screenY(), z, hw, hh) < 0.5, "edges: sliding along a wall shows no emptiness");


		// Leaving an edge: the camera eases back onto him, it doesn't snap.
		// He runs east until the camera is held well behind him, then turns
		// back west; once the wall no longer holds it, the camera closes the
		// gap a little each frame.
		{
			EdgeCamera r;
			CamPoint p = centre;
			uint32_t now = 0;
			r.update(g, p, csx, csy, hw, hh, now);
			for (int i = 0; i < 260; i++) { // to 16448: past the stop at 14784
				p.x += 16;
				r.update(g, p, (int)camScreenX(p), (int)camScreenY(p), hw, hh, now += 16);
			}
			const int heldBehind = (int)camScreenX(p) - r.screenX();
			int maxStep = 0, prevX = r.screenX(), prevY = r.screenY();
			bool backward = false;
			for (int i = 0; i < 400; i++) { // back west, 2 px a frame on screen
				p.x -= 8;
				r.update(g, p, (int)camScreenX(p), (int)camScreenY(p), hw, hh, now += 16);
				const int step = abs(r.screenX() - prevX) + abs(r.screenY() - prevY);
				if (step > maxStep) maxStep = step;
				if (r.screenX() > prevX) backward = true;
				prevX = r.screenX();
				prevY = r.screenY();
			}
			char what[160];
			snprintf(what, sizeof(what), "edges: leaving a wall the camera eases back to him (held %d px behind, largest step %d px a frame)", heldBehind, maxStep);
			check(heldBehind > 150 && maxStep <= 12 && !backward, what);
			check(r.screenX() == (int)camScreenX(p) && r.screenY() == (int)camScreenY(p), "edges: ...and ends exactly on him");

			// returnMs 0 is the old behaviour: straight back onto him.
			EdgeCamera q;
			CamPoint o = centre;
			q.update(g, o, csx, csy, hw, hh, 0, 0.0);
			for (int i = 0; i < 260; i++) {
				o.x += 16;
				q.update(g, o, (int)camScreenX(o), (int)camScreenY(o), hw, hh, 0, 0.0);
			}
			o.x -= 2400;
			q.update(g, o, (int)camScreenX(o), (int)camScreenY(o), hw, hh, 0, 0.0);
			check(q.screenX() == (int)camScreenX(o), "edges: a return time of 0 goes straight back to him");
		}

		// The tracking box: at 50% he is kept in the middle half of the view,
		// whatever the edges say; at 100% only the view's own edge holds.
		{
			int32_t sx = 0, sy = 0;
			EdgeCamera::keepInView(sx, sy, 400, -300, hw, hh, 50);
			check(sx == 400 - 160 && sy == -300 + 120, "edges: a 50% tracking box keeps him in the middle half of the view");
			EdgeCamera b;
			b.setBoxPercent(50);
			CamPoint p = centre;
			b.update(g, p, csx, csy, hw, hh, 0);
			bool out = false;
			for (int i = 0; i < 300; i++) {
				p.x += 16;
				b.update(g, p, (int)camScreenX(p), (int)camScreenY(p), hw, hh, (uint32_t)(i + 1) * 16);
				if (abs((int)camScreenX(p) - b.screenX()) > hw / 2 || abs((int)camScreenY(p) - b.screenY()) > hh / 2)
					out = true;
			}
			check(!out, "edges: walking past a wall he never leaves a 50% tracking box");
		}

		// A teleport is taken at once.
		EdgeCamera j;
		j.update(g, centre, csx, csy, hw, hh, clk += 33);
		const CamPoint far = { 30000, 30000, 0 };
		j.update(g, far, (int)camScreenX(far), (int)camScreenY(far), hw, hh, clk += 33);
		check(j.screenX() == (int)camScreenX(far) && j.screenY() == (int)camScreenY(far), "edges: a teleport moves the camera at once");
	}

	// ---- The camera's bounds: a grid away from the origin, grown and shrunk ----
	{
		LevelGrid g;
		g.resetArea(100, 200, 20, 20, 32); // world cells 100..119, 200..219
		for (int cy = 205; cy < 215; cy++)
			for (int cx = 105; cx < 115; cx++)
				g.setCell(cx, cy);
		g.setCell(99, 205); // outside the grid: ignored
		check(g.count() == 100, "bounds: a 10x10 patch of cells is set");
		check(g.filled(105, 205) && !g.filled(104, 205) && !g.filled(5, 5), "bounds: cells are found by their world cell");
		g.grow(2);
		check(g.count() == 14 * 14 && g.filled(103, 203) && !g.filled(102, 203), "bounds: growing by 2 adds 2 cells each way");
		g.grow(-4);
		check(g.count() == 6 * 6 && g.filled(107, 207) && !g.filled(106, 207), "bounds: shrinking by 4 takes 4 cells each way");
		// A view over the patch at world (cell 110, 210) * 32 shows no emptiness;
		// one well to the side is all emptiness.
		const CamPoint mid = { 110 * 32, 210 * 32, 0 };
		check(g.emptyArea((int)camScreenX(mid), (int)camScreenY(mid), 0, 8, 4) == 0.0, "bounds: a small view on the patch shows none of the rest");
		const CamPoint off = { 150 * 32, 210 * 32, 0 };
		check(fabs(g.emptyArea((int)camScreenX(off), (int)camScreenY(off), 0, 8, 4) - 16.0 * 8.0) < 0.5,
		      "bounds: a view past the grid is all emptiness");
	}

	printf("%s\n", g_failures ? "camera: FAILED" : "camera: all checks passed");
	return g_failures ? 1 : 0;
}
