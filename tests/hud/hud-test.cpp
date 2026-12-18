/* Templar: No Misgivings
 *
 * Checks the zoom arithmetic (src/platform/zoom-math.cpp: 1x is the
 * original's size, the view keeps room to draw) and the HUD's own scale
 * (src/game/hud-scale.cpp): the HUD stays the original size whatever the zoom, the HUD zoom setting multiplies it, it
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
#include "platform/zoom-math.h"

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
static int screenQuarters(HudScale s, int zoom16) {
	return s.num * zoom16 / (4 * s.den);
}

static void zoomChecks() {
	// 1x is the original's size: the screen's height over 480.
	check(zoomScale16(4, 2560, 1440) == 48, "1440p, 1x: 3 screen pixels per game pixel");
	check(zoomScale16(4, 1920, 1080) == 36, "1080p, 1x: 2.25 screen pixels per game pixel");
	check(zoomScale16(4, 1280, 720) == 24 && zoomScale16(4, 3840, 2160) == 72, "720p 1.5, 4K 4.5");
	check(zoomScale16(4, 640, 480) == 16, "640x480, 1x: 1 screen pixel per game pixel");
	check(originalScale16(1440) == 48 && originalScale16(300) == 16, "original size, never under 1");
	// A window a little short of a step rounds down, so 480 lines still fit.
	check(zoomScale16(4, 1920, 1009) == 33 && 1009 * 16 / 33 >= 480, "1009 tall: 2.0625, 489 lines");
	// Below 1x: smaller pixels, more of the field; never under 1 screen pixel.
	check(zoomScale16(2, 2560, 1440) == 24, "1440p, 0.5x: 1.5 screen pixels");
	check(zoomScale16(1, 2560, 1440) == 16 && zoomScale16(1, 3840, 2160) == 18, "0.25x: raised to 1 at 1440p, 1.125 at 4K");
	check(minZoomQuarters(2560, 1440) == 2 && minZoomQuarters(3840, 2160) == 1, "smallest zoom drawn as asked");
	// Above 1x: bigger pixels, limited so the game keeps 640x360 game pixels.
	check(zoomScale16(5, 2560, 1440) == 60, "1440p, 1.25x: 3.75 screen pixels");
	check(zoomScale16(6, 2560, 1440) == 64, "1440p, 1.5x: lowered to 4 (640x360 game pixels)");
	check(zoomScale16(6, 1920, 1440) == 48, "4:3 1440 tall, 1.5x: lowered to 640 wide");
	check(maxZoomQuarters(2560, 1440) == 5 && maxZoomQuarters(1920, 1440) == 4, "largest zoom drawn as asked");
	// Settings.
	check(parseZoomQuarters("1") == 4 && parseZoomQuarters("0.25") == 1 && parseZoomQuarters("1.5x") == 6 &&
	      parseZoomQuarters(" 1.25X ") == 5, "parse 0.25 to 1.5");
	check(parseZoomQuarters("2") < 0 && parseZoomQuarters("0") < 0 && parseZoomQuarters("1.1") < 0 &&
	      parseZoomQuarters("auto") < 0, "reject other zooms");
	char buf[16];
	formatZoomQuarters(5, buf, sizeof(buf));
	bool fmt = strcmp(buf, "1.25") == 0;
	formatZoomQuarters(1, buf, sizeof(buf));
	fmt &= strcmp(buf, "0.25") == 0;
	check(fmt, "format 1.25 and 0.25");
}

int main() {
	zoomChecks();
	// Parsing.
	check(parseHudZoom("1") == 4 && parseHudZoom("0.5") == 2 && parseHudZoom("3x") == 12 && parseHudZoom(" 2.5X ") == 10 &&
	      parseHudZoom("1.25") == 5 && parseHudZoom("0.75") == 3 && parseHudZoom("2.75x") == 11,
	      "parse 0.5 to 3 in quarters");
	check(parseHudZoom("0") < 0 && parseHudZoom("3.5") < 0 && parseHudZoom("0.25") < 0 && parseHudZoom("1.1") < 0 &&
	      parseHudZoom("big") < 0 && parseHudZoom("") < 0, "reject other values");
	char buf[16];
	formatHudZoom(2, buf, sizeof(buf));
	bool fmt = strcmp(buf, "0.5") == 0;
	formatHudZoom(12, buf, sizeof(buf));
	fmt &= strcmp(buf, "3") == 0;
	formatHudZoom(3, buf, sizeof(buf));
	fmt &= strcmp(buf, "0.75") == 0;
	formatHudZoom(5, buf, sizeof(buf));
	fmt &= strcmp(buf, "1.25") == 0;
	check(fmt, "format 0.5, 0.75, 1.25 and 3");
	bool round = true;
	for (int q = kHudZoomMinQuarters; q <= kHudZoomMaxQuarters; q++) {
		formatHudZoom(q, buf, sizeof(buf));
		round &= parseHudZoom(buf) == q;
	}
	check(round, "every step formats and parses back");

	// 640x480 at 1x on a screen whose original size is 1.5x (original size 1.5x, but the window only fits 1x): unchanged.
	check(hudScaleFor(24, 16, 4, 640, 480).isOne(), "640x480, zoom 1x: HUD at 1 game pixel");
	// 1080p at a screen whose original size is 1.5x, auto zoom 1.5x: unchanged.
	check(hudScaleFor(24, 24, 4, 1280, 720).isOne(), "1080p, auto zoom 1.5x: HUD unchanged");
	// Zoomed out to 1x on the same display: the HUD keeps its 1.5x screen size.
	HudScale s = hudScaleFor(24, 16, 4, 1920, 1080);
	check(is(s, 3, 2) && screenQuarters(s, 16) == 6, "1080p, zoom 1x: HUD 1.5 game pixels = 1.5 screen pixels");
	// 4K at 150% (original size 2.5x), zoomed out to 1x: 2.5 screen pixels.
	s = hudScaleFor(40, 16, 4, 3840, 2160);
	check(is(s, 5, 2), "4K 150%, zoom 1x: HUD 2.5 game pixels");
	// Zoom 2x on a screen whose original size is 1.5x: the HUD never drops under one game pixel at 1x.
	check(hudScaleFor(24, 32, 4, 1280, 720).isOne(), "zoom past original size: HUD stays 1 game pixel");
	// The setting multiplies it.
	s = hudScaleFor(24, 16, 8, 1920, 1080);
	check(is(s, 3, 1), "1080p, zoom 1x, HUD 2x: 3 game pixels");
	s = hudScaleFor(24, 24, 2, 1280, 720);
	check(is(s, 1, 2), "HUD 0.5x at the original size zoom: half a game pixel");
	s = hudScaleFor(32, 16, 6, 2560, 1440);
	check(is(s, 3, 1), "1440p 125% (original size 2x), zoom 1x, HUD 1.5x: 3 game pixels");
	// The same screen size whatever the zoom (original size 2x display, HUD 1x).
	bool same = true;
	for (int z = 2; z <= 4; z++)
		same &= screenQuarters(hudScaleFor(32, 8 * z, 4, 3840 * 2 / z, 2160 * 2 / z), 8 * z) == 8;
	check(same, "HUD keeps 2 screen pixels at zoom 1x, 1.5x and 2x");
	// Quarter steps multiply it too.
	s = hudScaleFor(24, 24, 5, 1280, 720);
	check(is(s, 5, 4), "HUD 1.25x at the original size zoom: 1.25 game pixels");
	s = hudScaleFor(24, 24, 3, 1280, 720);
	check(is(s, 3, 4), "HUD 0.75x at the original size zoom: 0.75 game pixels");
	// Too big to fit: lowered to the largest quarter step that leaves 640x360, never under 1.
	s = hudScaleFor(24, 16, 12, 1280, 720); // wants 4.5
	check(is(s, 2, 1), "HUD 3x on 1280x720 game pixels: lowered to 2");
	s = hudScaleFor(24, 16, 12, 1440, 810); // wants 4.5, fits 2.25
	check(is(s, 9, 4), "HUD 3x on 1440x810 game pixels: lowered to the quarter step 2.25");
	check(hudScaleFor(24, 16, 12, 640, 480).isOne(), "HUD 3x on 640x480: lowered to 1");
	check(is(hudScaleFor(24, 16, 2, 640, 480), 3, 4), "a small HUD zoom isn't raised to fit");

	// Pixel scales between half steps (1080p at 1x: 2.25).
	s = hudScaleFor(36, 36, 4, 853, 480);
	check(s.isOne(), "1080p, zoom 1x: HUD 1 game pixel (2.25 screen pixels)");
	s = hudScaleFor(36, 27, 4, 1137, 640);
	check(is(s, 4, 3), "1080p, zoom 0.75x: HUD keeps 2.25 screen pixels (4/3 game pixels)");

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
