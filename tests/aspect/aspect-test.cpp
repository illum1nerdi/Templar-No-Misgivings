/* Templar: No Misgivings
 *
 * Checks the full screen aspect ratio box (src/platform/aspect.cpp) on
 * made-up displays: pillarboxes on wider displays, letterboxes on narrower
 * ones, whole centred pixels, the 2% snap, and parsing the ini spelling.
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

#include "platform/aspect.h"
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

static void box(const char *ratio, int w, int h, int ex, int ey, int ew, int eh) {
	int x, y, bw, bh;
	aspectBox(parseAspectRatio(ratio), 0, 0, w, h, x, y, bw, bh);
	char what[160];
	snprintf(what, sizeof(what), "%s on %dx%d -> %dx%d at %d,%d (want %dx%d at %d,%d)",
	         ratio, w, h, bw, bh, x, y, ew, eh, ex, ey);
	check(x == ex && y == ey && bw == ew && bh == eh, what);
}

static void sizes(int dw, int dh, const char *want) {
	int ws[24], hs[24];
	const int n = windowSizeChoices(dw, dh, ws, hs, 24);
	char got[400] = "";
	for (int i = 0; i < n; i++)
		snprintf(got + strlen(got), sizeof(got) - strlen(got), "%s%dx%d", i ? " " : "", ws[i], hs[i]);
	char what[600];
	snprintf(what, sizeof(what), "window sizes on %dx%d: %s (want %s)", dw, dh, got, want);
	check(strcmp(got, want) == 0, what);
}

int main() {
	// WINDOW SIZE choices: none bigger than the display, plus its own size.
	sizes(0, 0, "640x480 800x600 1024x768 1280x720 1280x800 1366x768 1600x900 1920x1080 1920x1200 2560x1440 3840x2160");
	sizes(1920, 1080, "640x480 800x600 1024x768 1280x720 1280x800 1366x768 1600x900 1920x1080");
	sizes(2400, 1080, "640x480 800x600 1024x768 1280x720 1280x800 1366x768 1600x900 1920x1080 2400x1080");
	sizes(1280, 800, "640x480 800x600 1024x768 1280x720 1280x800");
	sizes(1280, 720, "640x480 800x600 1280x720");
	sizes(2560, 1600, "640x480 800x600 1024x768 1280x720 1280x800 1366x768 1600x900 1920x1080 1920x1200 2560x1440 2560x1600");
	sizes(3840, 2160, "640x480 800x600 1024x768 1280x720 1280x800 1366x768 1600x900 1920x1080 1920x1200 2560x1440 3840x2160");
	sizes(1024, 600, "640x480 800x600 1024x600");

	// Parsing.
	check(parseAspectRatio("") == kAspectDisplay, "empty is display");
	check(parseAspectRatio("display") == kAspectDisplay, "display");
	check(parseAspectRatio("16:9") > 0 && aspectRatio(parseAspectRatio("16:9")).num == 16, "16:9 parses");
	check(parseAspectRatio("7:5") == -1, "unknown ratio rejected");
	for (int i = 0; i < aspectRatioCount(); i++)
		check(parseAspectRatio(aspectRatio(i).ini) == i, aspectRatio(i).ini);

	// Display: the whole screen.
	box("display", 1920, 1080, 0, 0, 1920, 1080);
	// Pillarboxes on a wider display.
	box("4:3", 1920, 1080, 240, 0, 1440, 1080);
	box("4:3", 2560, 1440, 320, 0, 1920, 1440);
	box("16:10", 1920, 1080, 96, 0, 1728, 1080);
	box("5:4", 1920, 1080, 285, 0, 1350, 1080);
	box("16:9", 3440, 1440, 440, 0, 2560, 1440);
	box("4:3", 3840, 2160, 480, 0, 2880, 2160);
	// Letterboxes on a narrower display.
	box("16:9", 1920, 1200, 0, 60, 1920, 1080);
	box("21:9", 1920, 1080, 0, 135, 1920, 810);
	// Same shape, or within 2%: the whole display.
	box("16:9", 1920, 1080, 0, 0, 1920, 1080);
	box("16:10", 2560, 1600, 0, 0, 2560, 1600);
	box("21:9", 3440, 1440, 0, 0, 3440, 1440);
	box("21:9", 2560, 1080, 0, 0, 2560, 1080);
	// An offset area (a display with a cutout) keeps its offset.
	{
		int x, y, w, h;
		aspectBox(parseAspectRatio("4:3"), 120, 0, 2280, 1080, x, y, w, h);
		check(x == 120 + (2280 - 1440) / 2 && w == 1440 && h == 1080, "box centred in an offset area");
	}
	// Which ratios a menu offers: none wider than the display.
	check(aspectFitsWidth(parseAspectRatio("16:9"), 1920, 1080), "16:9 fits 1080p");
	check(aspectFitsWidth(parseAspectRatio("4:3"), 1920, 1080), "4:3 fits 1080p");
	check(!aspectFitsWidth(parseAspectRatio("32:9"), 1920, 1080), "32:9 doesn't fit 1080p");
	check(aspectFitsWidth(parseAspectRatio("21:9"), 3440, 1440), "21:9 fits an ultrawide");
	// Square pixels: the zoom inside a 4:3 box at 1080p is the same as on 1080p.
	check(zoomScale16(kZoomDefaultQuarters, 1440, 1080) == zoomScale16(kZoomDefaultQuarters, 1920, 1080),
	      "1x zoom in a 4:3 box keeps the original size");
	check(1440 * kScaleOne / zoomScale16(kZoomDefaultQuarters, 1440, 1080) == 640, "4:3 box at 1080p shows 640 game pixels across");

	printf("%s\n", g_failures ? "aspect: FAILED" : "aspect: all checks passed");
	return g_failures ? 1 : 0;
}
