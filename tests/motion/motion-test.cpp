/* Templar: No Misgivings
 *
 * Checks the smooth on-screen motion and turn drawing for actors
 * (src/game/actor-smoothing.cpp) with a made-up running Silencer: his logic
 * position moves 30 times a second in the uneven steps the game's run
 * animation takes, and the display runs at 60 or 144 Hz.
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
#include <stdio.h>
#include <stdlib.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

// Screen x steps of a running Silencer, one per logic frame, as logged in
// mission 1 (world x moves 4 units per screen pixel when y stays put).
static const int kSteps[] = { 16, 16, 12, 8, 8, 16, 20, 4, 16, 8, 4, 0, 16, 16, 12, 8, 8, 12, 8, 12, 8, 12, 20, 12, 8, 8, 16, 8, 0, 12 };
static const int kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

struct RunResult {
	double rawStd, drawnStd;   // spread of the per-display-frame screen x step
	int settledOffset;         // drawn offset once he has stood still a while
	int maxLag;                // most pixels drawn behind him
	bool neverAhead;           // never drawn ahead of where he is
};

// Run him right for the steps, then stand; draw at hz.
static RunResult run(double windowMs, double hz) {
	MotionSmoother m;
	const double frameMs = 1000.0 / hz;
	int32_t x = 60000, y = 59000;
	const int32_t z = 0;
	double sumRaw = 0, sumRaw2 = 0, sumD = 0, sumD2 = 0;
	int n = 0;
	int lastRawSx = 0, lastDrawnSx = 0;
	bool first = true;
	RunResult r = { 0, 0, 0, 0, true };
	const double endMs = (kStepCount + 20) * MotionSmoother::kFrameMs;
	for (double now = 0; now < endMs; now += frameMs) {
		const int logicFrame = (int)(now / MotionSmoother::kFrameMs);
		// The logic position at this logic frame.
		int32_t lx = x;
		for (int i = 0; i < logicFrame && i < kStepCount; i++)
			lx += kSteps[i] * 4;
		const double logicMs = logicFrame * MotionSmoother::kFrameMs;
		m.update(lx, y, z, logicMs, now, windowMs);
		const int rawSx = lx / 4 - y / 4;
		const int drawnSx = rawSx + m.offsetX();
		if (drawnSx > rawSx)
			r.neverAhead = false;
		if (rawSx - drawnSx > r.maxLag)
			r.maxLag = rawSx - drawnSx;
		// Measure the steady run only (after the start, before the stop).
		if (!first && logicFrame > 6 && logicFrame < kStepCount - 1) {
			const double a = rawSx - lastRawSx, b = drawnSx - lastDrawnSx;
			sumRaw += a;
			sumRaw2 += a * a;
			sumD += b;
			sumD2 += b * b;
			n++;
		}
		first = false;
		lastRawSx = rawSx;
		lastDrawnSx = drawnSx;
		r.settledOffset = m.offsetX();
	}
	r.rawStd = sqrt(sumRaw2 / n - (sumRaw / n) * (sumRaw / n));
	r.drawnStd = sqrt(sumD2 / n - (sumD / n) * (sumD / n));
	return r;
}

int main() {
	// Standing still: drawn exactly where the logic has him.
	{
		MotionSmoother m;
		for (int i = 0; i < 40; i++)
			m.update(60000, 59000, 0, (i / 2) * MotionSmoother::kFrameMs, i * 1000.0 / 60.0, 133);
		check(m.offsetX() == 0 && m.offsetY() == 0, "still: no offset");
	}

	const double rates[] = { 60.0, 144.0 };
	for (double hz : rates) {
		const RunResult none = run(0, hz);
		const RunResult avg = run(133, hz);
		char what[160];
		snprintf(what, sizeof what, "%.0f Hz: averaging evens the run out (step spread %.2f raw, %.2f glided, %.2f averaged)",
		         hz, avg.rawStd, none.drawnStd, avg.drawnStd);
		check(avg.drawnStd < avg.rawStd * 0.4 && avg.drawnStd < none.drawnStd, what);
		snprintf(what, sizeof what, "%.0f Hz: the glide alone already beats the raw 30 Hz steps (%.2f < %.2f)", hz, none.drawnStd, none.rawStd);
		check(none.drawnStd < none.rawStd, what);
		snprintf(what, sizeof what, "%.0f Hz: settles exactly on him after he stops", hz);
		check(avg.settledOffset == 0 && none.settledOffset == 0, what);
		snprintf(what, sizeof what, "%.0f Hz: never drawn ahead of him, at most 48 px behind (%d)", hz, avg.maxLag);
		check(avg.neverAhead && none.neverAhead && avg.maxLag <= 48, what);
	}

	// A teleport (or any jump past the snap distance) is drawn at once.
	{
		MotionSmoother m;
		m.update(60000, 59000, 0, 0, 0, 133);
		m.update(60000, 59000, 0, 1000.0 / 30, 1000.0 / 30, 133);
		m.update(64000, 59000, 0, 2000.0 / 30, 2000.0 / 30, 133);
		check(m.offsetX() == 0 && m.offsetY() == 0, "teleport: drawn there at once");
		check(!m.movedWithin(2000.0 / 30, 150), "teleport: doesn't count as moving");
	}

	// A step counts as moving for a while.
	{
		MotionSmoother m;
		m.update(60000, 59000, 0, 0, 0, 133);
		m.update(60048, 59000, 0, 1000.0 / 30, 1000.0 / 30, 133);
		check(m.movedWithin(1000.0 / 30, 150), "a step counts as moving");
		check(!m.movedWithin(1000.0, 150), "a while later it doesn't");
	}

	// Turns: a reversal (0 -> 8) with FACINGS swings through the facings in
	// between, one way round, and lands on the new facing in halfTurnMs.
	{
		TurnBlender t;
		t.update(0, 1, 0, kTurnFacings, 120, true);
		int last = 0, seen = 0;
		bool monotonic = true;
		int at120 = -1;
		for (double now = 1000.0 / 144; now <= 200; now += 1000.0 / 144) {
			const int d = t.update(8, 1, now, kTurnFacings, 120, true);
			if (d != last) {
				const int step = dirDelta(last, d);
				if (step <= 0 || step > 2)
					monotonic = false;
				seen++;
				last = d;
			}
			if (at120 < 0 && now >= 121)
				at120 = d;
		}
		check(monotonic && seen >= 6, "facings: a reversal passes through the facings in between, one way round");
		check(at120 == 8, "facings: done within the half turn time");
	}
	{
		// With an 8-facing animation only even facings are shown.
		TurnBlender t;
		t.update(0, 2, 0, kTurnFacings, 120, true);
		bool even = true;
		for (double now = 5; now <= 150; now += 5)
			even &= t.update(6, 2, now, kTurnFacings, 120, true) % 2 == 0;
		check(even, "facings: 8-facing animations show only their own facings");
	}
	{
		// Standing (not moving): the game's own turn plays, nothing added.
		TurnBlender t;
		t.update(0, 1, 0, kTurnFacings, 120, false);
		check(t.update(8, 1, 10, kTurnFacings, 120, false) == 8, "facings: no blending when not moving");
		TurnBlender s;
		s.update(0, 1, 0, kTurnSnap, 120, true);
		check(s.update(8, 1, 10, kTurnSnap, 120, true) == 8, "snap: the new facing at once");
	}
	{
		// CROSSFADE: the new facing at once, the old one fading out over it.
		TurnBlender t;
		t.update(4, 1, 0, kTurnCrossfade, 120, true);
		const int d = t.update(12, 1, 10, kTurnCrossfade, 120, true);
		const int a0 = t.fadeAlpha();
		check(d == 12 && t.fadeDir() == 4 && a0 > 200, "crossfade: new facing drawn, old one over it nearly opaque");
		t.update(12, 1, 70, kTurnCrossfade, 120, true);
		const int a1 = t.fadeAlpha();
		t.update(12, 1, 140, kTurnCrossfade, 120, true);
		check(a1 > 0 && a1 < a0 && t.fadeAlpha() == 0, "crossfade: fades out within the half turn time");
	}

	printf("%s\n", g_failures ? "motion: FAILED" : "motion: all checks passed");
	return g_failures ? 1 : 0;
}
