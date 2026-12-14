/* Templar: No Misgivings
 *
 * Checks the HUD's own scale (src/game/hud-scale.cpp): the HUD stays the
 * readable size whatever the zoom, the HUD zoom setting multiplies it, it
 * is lowered when it wouldn't fit, and the sharp bilinear taps keep whole
 * scales pixel-exact and every HUD pixel the same width at half steps.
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

#include "game/hud-scale.h"

#include <stdio.h>
#include <string.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

static bool is(HudScale s, int num, int den) {
	return s.num == num && s.den == den;
}

// Screen pixels per HUD pixel, times 4 (so half steps of half steps are whole).
static int screenQuarters(HudScale s, int zoomHalves) {
	return s.num * zoomHalves * 2 / s.den;
}

int main() {
	// Parsing.
	check(parseHudZoom("1") == 2 && parseHudZoom("0.5") == 1 && parseHudZoom("3x") == 6 && parseHudZoom(" 2.5X ") == 5,
	      "parse 0.5 to 3");
	check(parseHudZoom("0") < 0 && parseHudZoom("3.5") < 0 && parseHudZoom("1.25") < 0 && parseHudZoom("big") < 0 &&
	      parseHudZoom("") < 0, "reject other values");
	char buf[16];
	formatHudZoom(1, buf, sizeof(buf));
	bool fmt = strcmp(buf, "0.5") == 0;
	formatHudZoom(6, buf, sizeof(buf));
	fmt &= strcmp(buf, "3") == 0;
	check(fmt, "format 0.5 and 3");

	// 640x480 at 1x on a 100% display (readable 1.5x, but the window only fits 1x): unchanged.
	check(hudScaleFor(3, 2, 2, 640, 480).isOne(), "640x480, zoom 1x: HUD at 1 game pixel");
	// 1080p at a 100% display, auto zoom 1.5x: unchanged.
	check(hudScaleFor(3, 3, 2, 1280, 720).isOne(), "1080p, auto zoom 1.5x: HUD unchanged");
	// Zoomed out to 1x on the same display: the HUD keeps its 1.5x screen size.
	HudScale s = hudScaleFor(3, 2, 2, 1920, 1080);
	check(is(s, 3, 2) && screenQuarters(s, 2) == 6, "1080p, zoom 1x: HUD 1.5 game pixels = 1.5 screen pixels");
	// 4K at 150% (readable 2.5x), zoomed out to 1x: 2.5 screen pixels.
	s = hudScaleFor(5, 2, 2, 3840, 2160);
	check(is(s, 5, 2), "4K 150%, zoom 1x: HUD 2.5 game pixels");
	// Zoom 2x on a 100% display: the HUD never drops under one game pixel at 1x.
	check(hudScaleFor(3, 4, 2, 1280, 720).isOne(), "zoom past readable: HUD stays 1 game pixel");
	// The setting multiplies it.
	s = hudScaleFor(3, 2, 4, 1920, 1080);
	check(is(s, 3, 1), "1080p, zoom 1x, HUD 2x: 3 game pixels");
	s = hudScaleFor(3, 3, 1, 1280, 720);
	check(is(s, 1, 2), "HUD 0.5x at the readable zoom: half a game pixel");
	s = hudScaleFor(4, 2, 3, 2560, 1440);
	check(is(s, 3, 1), "1440p 125% (readable 2x), zoom 1x, HUD 1.5x: 3 game pixels");
	// The same screen size whatever the zoom (readable 2x display, HUD 1x).
	bool same = true;
	for (int z = 2; z <= 4; z++)
		same &= screenQuarters(hudScaleFor(4, z, 2, 3840 * 2 / z, 2160 * 2 / z), z) == 8;
	check(same, "HUD keeps 2 screen pixels at zoom 1x, 1.5x and 2x");
	// Too big to fit: lowered to the largest half step that leaves 640x360, never under 1.
	s = hudScaleFor(3, 2, 6, 1280, 720); // wants 4.5
	check(is(s, 2, 1), "HUD 3x on 1280x720 game pixels: lowered to 2");
	check(hudScaleFor(3, 2, 6, 640, 480).isOne(), "HUD 3x on 640x480: lowered to 1");
	check(is(hudScaleFor(3, 2, 1, 640, 480), 3, 4), "a small HUD zoom isn't raised to fit");

	// Taps: whole scales are nearest neighbour.
	bool exact = true;
	for (int k = 1; k <= 4; k++) {
		HudScale w = { k, 1 };
		for (int u = 0; u < 40 * k; u++) {
			int i0, i1, t;
			hudTap(u, w, 40, i0, i1, t);
			exact &= t == 0 && i0 == u / k && i1 == i0;
		}
	}
	check(exact, "whole scales: plain nearest neighbour");
	// Half steps: each HUD pixel gets 1.5 (or 2.5) screen pixels of weight, and at most one
	// destination pixel blends two HUD pixels.
	for (int num = 3; num <= 5; num += 2) {
		HudScale h = { num, 2 };
		const int len = 20;
		double weight[20] = {};
		int blends = 0;
		bool order = true;
		int last = 0;
		for (int u = 0; u < len * num / 2; u++) {
			int i0, i1, t;
			hudTap(u, h, len, i0, i1, t);
			weight[i0] += (256 - t) / 256.0;
			if (t) {
				weight[i1] += t / 256.0;
				blends++;
				order &= i1 == i0 + 1;
			}
			order &= i0 >= last;
			last = i0;
		}
		bool even = true;
		for (int i = 0; i < len; i++)
			even &= weight[i] > num / 2.0 - 0.01 && weight[i] < num / 2.0 + 0.01;
		char what[80];
		snprintf(what, sizeof(what), "%d/2 scale: every HUD pixel the same width", num);
		check(even && order, what);
		snprintf(what, sizeof(what), "%d/2 scale: only edge pixels blend", num);
		check(blends <= len, what);
	}

	printf("%s\n", g_failures ? "FAILED" : "all passed");
	return g_failures ? 1 : 0;
}
