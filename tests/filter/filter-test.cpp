/* Templar: No Misgivings
 *
 * Checks the Scanlines and CRT looks (src/platform/screen-filter.cpp) at
 * whole and in-between zooms: whole zooms keep their crisp per-row pattern,
 * in-between zooms draw the lines per screen row as an even wave (no slow
 * bands down the screen), and the picture keeps about the same brightness
 * from zoom to zoom. Run by tests/run_tests.py --smoke-only; exits 0 when
 * every check passes.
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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "platform/screen-filter.h"
#include "graphics/surface.h"
#include "graphics/pixelformat.h"

#include <stdio.h>
#include <stdlib.h>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

// The light (0-256) the scanlines leave on each screen row of a flat grey
// game area 64 game rows tall, through the screenshot path (no grille).
static void rowLight(int filter, int scale16, int *out, int &rh) {
	FilterLook look = screenFilterLook(filter, scale16);
	look.grille = false;
	look.bloom = 0;
	look.gain = 0;
	const Graphics::PixelFormat fmt(4, 8, 8, 8, 8, 16, 8, 0, 24);
	Graphics::Surface src, dst;
	src.create(8, 64, fmt);
	rh = 64 * scale16 / 16;
	dst.create(8, rh, fmt);
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 8; x++)
			*(uint32 *)src.getBasePtr(x, y) = 0xFFC8C8C8;
	applyScreenFilter(look, src, dst, 0, 0, 8, rh);
	for (int y = 0; y < rh; y++)
		out[y] = (int)((*(const uint32 *)dst.getBasePtr(4, y) & 0xFF) * 256 / 200);
	src.free();
	dst.free();
}

static double meanLight(int filter, int scale16) {
	int rows[1024], rh;
	rowLight(filter, scale16, rows, rh);
	double sum = 0;
	for (int y = 0; y < rh; y++)
		sum += rows[y];
	return sum / rh;
}

int main() {
	char what[200];
	for (int f = kFilterScanlines; f <= kFilterCrt; f++) {
		const char *name = screenFilterLabel(f);

		// Whole zooms: the lines live in the prescale, every game row alike.
		for (int n = 2; n <= 4; n++) {
			const FilterLook look = screenFilterLook(f, n * 16);
			int rows[1024], rh;
			rowLight(f, n * 16, rows, rh);
			bool same = look.scanlines && !look.screenRows;
			for (int y = n; y < rh; y++)
				same &= abs(rows[y] - rows[y % n]) <= 1;
			same &= rows[n - 1] < rows[0];
			snprintf(what, sizeof(what), "%s %dx: crisp, the same lines under every game row", name, n);
			check(same, what);
		}

		// In between: lines per screen row, no slow bands. Any run of rows
		// covering exactly 16 game rows (scale16 screen rows) holds the
		// same light wherever it starts.
		const int between[] = { 36, 40, 45, 52, 60, 68 };
		for (int scale16 : between) {
			const FilterLook look = screenFilterLook(f, scale16);
			int rows[1024], rh;
			rowLight(f, scale16, rows, rh);
			int lo = 1 << 30, hi = 0;
			for (int start = 0; start + scale16 <= rh; start++) {
				int sum = 0;
				for (int y = start; y < start + scale16; y++)
					sum += rows[y];
				lo = MIN(lo, sum);
				hi = MAX(hi, sum);
			}
			snprintf(what, sizeof(what), "%s at %.4f px per game px: lines on screen, even down the screen (16-row light %d..%d)",
			         name, scale16 / 16.0, lo, hi);
			check(look.screenRows && !look.scanlines && hi - lo <= scale16 * 2, what);

			// Every game row gets a dip at its edge: the darkest screen row
			// within one game row of each edge is darker than the row middle.
			bool dips = true;
			for (int k = 1; k < 63; k++) {
				const int edge = k * scale16 / 16, mid = (2 * k + 1) * scale16 / 32;
				dips &= rows[edge] < rows[mid] || rows[edge - 1] < rows[mid];
			}
			snprintf(what, sizeof(what), "%s at %.4f: one line per game row", name, scale16 / 16.0);
			check(dips, what);
		}

		// Brightness from zoom to zoom: in-between zooms from 2.375 up keep
		// the light of the whole zoom just above them, within 3%.
		const int pairs[][2] = { { 40, 48 }, { 45, 48 }, { 52, 64 }, { 60, 64 } };
		for (const auto &p : pairs) {
			const double a = meanLight(f, p[0]), b = meanLight(f, p[1]);
			snprintf(what, sizeof(what), "%s %.4f vs %dx: mean light %.1f vs %.1f", name, p[0] / 16.0, p[1] / 16, a, b);
			check(a > b * 0.97 && a < b * 1.03, what);
		}

		// Under 2 screen pixels per game pixel there's no room for a line.
		const FilterLook small = screenFilterLook(f, 28);
		snprintf(what, sizeof(what), "%s 1.75: no lines", name);
		check(!small.scanlines && !small.screenRows, what);
	}
	printf("%s\n", g_failures ? "FAILED" : "all passed");
	return g_failures ? 1 : 0;
}
