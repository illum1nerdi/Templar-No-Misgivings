/* Templar: No Misgivings
 *
 * Checks black frame insertion's planning, pacing and brightness boost
 * (src/platform/bfi.cpp) with made-up displays: which refresh rates split a
 * 60 Hz strobe evenly into lit and black refreshes (never a 30 Hz flicker),
 * that every strobe is lit and dark for the same time, how late presents (missed vsyncs) move
 * through the pattern, that presents which don't wait for the display are
 * caught, and that the boost brightens without clipping.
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

#include "platform/bfi.h"

#include <math.h>
#include <stdio.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

// Present on a display at hz for seconds, every present on time except the
// ones listed in late (present numbers that take two refreshes). Returns the
// number of strobes started; lit/dark count refreshes.
struct Run {
	int frames = 0, lit = 0, dark = 0;
	int litRun = 0, maxLitRun = 0, darkRun = 0, maxDarkRun = 0;
	bool everyFrameLit = true;
};

static Run simulate(float hz, double seconds, const int *late = nullptr, int lateCount = 0) {
	BfiPacer p;
	p.reset(bfiPlan(hz));
	const double period = 1e6 / hz;
	double t = 0;
	Run r;
	bool litThisFrame = false;
	const int presents = (int)(seconds * hz);
	for (int i = 0; i < presents; i++) {
		if (p.startsStrobe()) {
			if (i > 0 && !litThisFrame)
				r.everyFrameLit = false;
			r.frames++;
			litThisFrame = false;
		}
		int span = 1;
		for (int k = 0; k < lateCount; k++)
			if (late[k] == i)
				span = 2;
		for (int s = 0; s < span; s++) {
			// The screen shows what was presented for each refresh it spans.
			if (p.lit()) {
				r.lit++;
				litThisFrame = true;
				r.litRun++;
				r.darkRun = 0;
			} else {
				r.dark++;
				r.darkRun++;
				r.litRun = 0;
			}
			if (r.litRun > r.maxLitRun) r.maxLitRun = r.litRun;
			if (r.darkRun > r.maxDarkRun) r.maxDarkRun = r.darkRun;
		}
		t += period * span;
		p.presented((uint64_t)t);
	}
	return r;
}

int main() {
	// Which displays fit: even multiples of 60 Hz, give or take 0.5%. 60 Hz
	// doesn't: a lit and a black refresh there is a 30 Hz flicker.
	{
		struct { float hz; bool ok; int n; } cases[] = {
			{ 120.0f, true, 2 }, { 119.88f, true, 2 }, { 119.95f, true, 2 }, { 240.0f, true, 4 },
			{ 239.76f, true, 4 }, { 360.0f, true, 6 }, { 480.0f, true, 8 },
			{ 60.0f, false, 0 }, { 59.94f, false, 0 }, { 50.0f, false, 0 }, { 30.0f, false, 0 },
			{ 75.0f, false, 0 }, { 90.0f, false, 0 }, { 100.0f, false, 0 }, { 144.0f, false, 0 },
			{ 165.0f, false, 0 }, { 170.0f, false, 0 }, { 180.0f, false, 0 }, { 200.0f, false, 0 },
			{ 0.0f, false, 0 }, { 540.0f, false, 0 }, { 600.0f, false, 0 },
		};
		bool ok = true;
		for (const auto &c : cases) {
			BfiPlan p = bfiPlan(c.hz);
			if (p.ok() != c.ok || p.refreshesPerStrobe != c.n || p.litRefreshes * 2 != c.n) {
				printf("     %.2f Hz: ok %d N %d (want ok %d N %d)\n", c.hz, p.ok(), p.refreshesPerStrobe, c.ok, c.n);
				ok = false;
			}
		}
		check(ok, "plans: 120/240/360/480 Hz (and NTSC rates) fit, 60/90/144/165/180 Hz don't");
		check(bfiPlan(60.0f).problem == kBfiTooSlow && bfiPlan(144.0f).problem == kBfiNotMultiple &&
		      bfiPlan(0.0f).problem == kBfiUnknownRate, "plans: say why a display doesn't fit");
	}

	// 120 Hz: one lit and one black refresh per strobe, 60 strobes a second.
	{
		Run r = simulate(120.0f, 10.0);
		check(r.frames == 600, "120 Hz: 60 strobes a second");
		check(r.lit == r.dark && r.maxLitRun == 1 && r.maxDarkRun == 1, "120 Hz: lit, black, lit, black (1:1)");
		Run r2 = simulate(240.0f, 10.0);
		check(r2.frames == 600 && r2.lit == r2.dark && r2.maxLitRun == 2 && r2.maxDarkRun == 2,
		      "240 Hz: 2 lit then 2 black refreshes per strobe, 60 strobes a second");
		Run r3 = simulate(119.88f, 10.0);
		check(r3.lit - r3.dark <= 1 && r3.dark <= r3.lit && r3.maxLitRun == 1, "119.88 Hz: still 1:1");
	}

	// Missed vsyncs: the pattern moves on as far as the screen did, so no run
	// of lit or black refreshes is ever longer than it should be by more than
	// the miss itself, and every strobe is still shown lit.
	{
		const int late[] = { 7, 50, 51, 133, 400, 401, 402 };
		Run r = simulate(240.0f, 5.0, late, 7);
		check(r.maxLitRun <= 3 && r.maxDarkRun <= 3, "240 Hz with missed vsyncs: no long lit or dark stretch");
		check(r.everyFrameLit, "240 Hz with missed vsyncs: every strobe is shown lit");
		Run r2 = simulate(120.0f, 5.0, late, 7);
		check(r2.maxLitRun <= 2 && r2.maxDarkRun <= 2, "120 Hz with missed vsyncs: at most one repeated refresh");
		check(r2.everyFrameLit, "120 Hz with missed vsyncs: every strobe is shown lit");
		BfiPacer p;
		p.reset(bfiPlan(120.0f));
		p.presented(0);
		p.presented(8333);
		p.presented(8333 + 25000); // three refreshes late
		check(p.missedRefreshes() == 1, "missed refreshes are counted (capped at a strobe)");
	}

	// Presents that come back at once (no vsync) are caught.
	{
		BfiPacer p;
		p.reset(bfiPlan(120.0f));
		uint64_t t = 0;
		for (int i = 0; i < 20; i++) {
			t += 300; // 0.3 ms apart
			p.presented(t);
		}
		check(p.vsyncBroken(), "presents that don't wait for vsync are noticed");
		BfiPacer q;
		q.reset(bfiPlan(120.0f));
		t = 0;
		for (int i = 0; i < 3; i++) { t += 200; q.presented(t); } // a driver queue filling up
		for (int i = 0; i < 100; i++) { t += 8333; q.presented(t); }
		check(!q.vsyncBroken(), "a few quick presents while the driver's queue fills are fine");
	}

	// Brightness boost: black and white fixed, every level brighter, smooth, no clipping band.
	{
		uint8_t t[256];
		bfiBoostTable(t);
		bool mono = true, brighter = true;
		for (int i = 1; i < 256; i++) {
			if (t[i] < t[i - 1])
				mono = false;
			if ((i < 255 && t[i] < i) || (i >= 2 && i < 250 && t[i] <= i))
				brighter = false;
		}
		int at255 = 0;
		for (int i = 0; i < 256; i++)
			if (t[i] == 255)
				at255++;
		check(t[0] == 0 && t[255] == 255, "boost: black stays black, white stays white");
		check(mono && brighter, "boost: every level gets brighter, in order");
		check(at255 <= 10, "boost: highlights roll off instead of clipping to white");
		// Doubling in linear light is about x1.37 in sRGB for dark colours.
		const double g = t[40] / 40.0;
		check(g > 1.3 && g < 1.42, "boost: dark tones get back the light BFI takes (2x linear)");
		printf("     boost 32 -> %d, 64 -> %d, 128 -> %d, 192 -> %d, 240 -> %d\n", t[32], t[64], t[128], t[192], t[240]);
	}

	// Refresh rate choices: whole Hz, no repeats, lowest first; picking prefers the exact rate.
	{
		const float rates[] = { 144.0f, 59.94f, 60.0f, 119.88f, 120.0f, 240.0f, 23.976f, 0.0f, 165.0f };
		const int n = sizeof(rates) / sizeof(rates[0]);
		int out[16];
		const int c = refreshRateChoices(rates, n, out, 16);
		const int want[] = { 24, 60, 120, 144, 165, 240 };
		bool ok = c == 6;
		for (int i = 0; ok && i < c; i++)
			ok = out[i] == want[i];
		check(ok, "refresh choices: 24, 60, 120, 144, 165, 240 Hz from a messy mode list");
		check(refreshRateChoices(rates, n, out, 2) == 2 && out[0] == 60 && out[1] == 144,
		      "refresh choices: stop when the list is full");
		check(pickRefreshRate(rates, n, 60) == 2 && pickRefreshRate(rates, n, 120) == 4,
		      "refresh pick: 60.00 over 59.94, 120.00 over 119.88");
		check(pickRefreshRate(rates, n, 75) == -1 && pickRefreshRate(rates, n, 0) == -1,
		      "refresh pick: none for a rate not offered, or for DESKTOP (0)");
		const float phone[] = { 60.0f, 90.0f, 120.0f, 30.0f }, odd[] = { 60.0f, 90.0f, 144.0f };
		const float big[] = { 240.0f, 120.0f, 60.0f };
		check(pickBfiRefreshRate(phone, 4) == 2 && pickBfiRefreshRate(big, 3) == 1 && pickBfiRefreshRate(odd, 3) == -1,
		      "BFI rate pick (Android): lowest even multiple of 60 Hz, none if the panel has none");
	}

	printf("%s\n", g_failures ? "BFI CHECKS FAILED" : "all BFI checks passed");
	return g_failures ? 1 : 0;
}
