/* Templar: No Misgivings
 *
 * Checks the shot spread rules (src/game/combat-logic.h): the original's
 * dodge windows by Crusader action number (CRUSADER.EXE 10e8:0252) and the
 * crouched aim bonus. Prints "FAIL ..." lines and exits 1 on a failure.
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

#include "game/combat-logic.h"

#include <stdio.h>

#define ABS_DIFF(a, b) ((a) > (b) ? (a) - (b) : (b) - (a))

using namespace Templar;

static int g_fails = 0;

static void expectWindow(int action, bool has, int ticks, int factor) {
	int t = -1, f = -1;
	const bool got = dodgeWindowForAction(action, t, f);
	if (got != has || (has && (t != ticks || f != factor))) {
		printf("FAIL dodge window for action 0x%02x: got %d %d/%d, want %d %d/%d\n",
		       action, got, t, f, has, ticks, factor);
		g_fails++;
	}
}

static void expectHurl(int pct, int xs, int ys, int zs, int g, int wx, int wy, int wz, int wg) {
	slowedHurl(pct, xs, ys, zs, g);
	if (xs != wx || ys != wy || zs != wz || g != wg) {
		printf("FAIL slowed hurl at %d%%: got %d %d %d g%d, want %d %d %d g%d\n", pct, xs, ys, zs, g, wx, wy, wz, wg);
		g_fails++;
	}
}

// Ticks in the air and distance covered by a hurl, as GravityProcess does it
// on open ground: move by the speeds, then gravity takes from zs.
static void flight(int xs, int zs, int g, int &ticks, int &dist) {
	int z = 0;
	ticks = dist = 0;
	do {
		z += zs;
		dist += xs;
		zs -= g;
		ticks++;
	} while (z > 0 && ticks < 1000);
}

static void expectSameArc(int xs, int zs, int g) {
	int t0, d0, t1, d1, ys = 0;
	flight(xs, zs, g, t0, d0);
	int sx = xs, sz = zs, sg = g;
	slowedHurl(kBombSpeedDefault, sx, ys, sz, sg);
	flight(sx, sz, sg, t1, d1);
	// Lands within 10% of the same spot (whole-unit speeds), and takes about 1/0.7 as long.
	if (ABS_DIFF(d1, d0) * 100 > d0 * 10 || t1 * 100 < t0 * 125 || t1 * 100 > t0 * 165) {
		printf("FAIL spewer bomb arc %d %d g%d: %d ticks %d far, slowed %d ticks %d far\n", xs, zs, g, t0, d0, t1, d1);
		g_fails++;
	}
}

static void expectSpread(int spread, int pct, int want) {
	const int got = crouchedAimSpread(spread, pct);
	if (got != want) {
		printf("FAIL crouched spread %d at +%d%%: got %d, want %d\n", spread, pct, got, want);
		g_fails++;
	}
}

int main() {
	// The full table from 10e8:0252; every other action opens no window.
	const int f3long[] = { 0x01, 0x02 };
	const int f2long[] = { 0x03, 0x17, 0x18, 0x19, 0x22, 0x23, 0x26, 0x27, 0x38, 0x3a, 0x3d, 0x3e };
	const int slides[] = { 0x1c, 0x1d };
	const int kneels[] = { 0x28, 0x29 };
	bool listed[256] = {};
	for (int a : f3long) { expectWindow(a, true, 120, 3); listed[a] = true; }
	for (int a : f2long) { expectWindow(a, true, 120, 2); listed[a] = true; }
	for (int a : slides) { expectWindow(a, true, 60, 3); listed[a] = true; }
	for (int a : kneels) { expectWindow(a, true, 75, 3); listed[a] = true; }
	for (int a = 0; a < 256; a++)
		if (!listed[a])
			expectWindow(a, false, 0, 0);

	// Crouched aim: spread / (1 + pct/100), 0 = the original, clamped to 0..200.
	expectSpread(30, 0, 30);
	expectSpread(30, 25, 24);
	expectSpread(30, 50, 20);
	expectSpread(30, 100, 15);
	expectSpread(30, 200, 10);
	expectSpread(30, 400, 10);
	expectSpread(30, -50, 30);
	expectSpread(0, 50, 0);
	expectSpread(80, 50, 53);

	// Spewer bombs (seen thrown with 25/0/-25 sideways, 31..43 up, gravity 8):
	// speeds times 0.7 and gravity times 0.49, rounded; 100% is the original.
	expectHurl(100, 25, -25, 32, 8, 25, -25, 32, 8);
	expectHurl(70, 25, -25, 32, 8, 18, -18, 22, 4);
	expectHurl(70, 0, 25, 43, 8, 0, 18, 30, 4);
	expectHurl(50, 25, 25, 40, 8, 13, 13, 20, 2);
	expectHurl(10, 25, 0, 40, 8, 8, 0, 12, 1); // clamped to 30%
	expectHurl(70, 4, 0, 4, 1, 3, 0, 3, 1);    // gravity never rounds to 0
	for (int zs = 31; zs <= 43; zs++)
		expectSameArc(25, zs, 8);

	// Rate of fire as measured in the DOS original: shot delay + 2 ticks
	// (BA-40 12 -> 14, PA-21 20 -> 22, GL-303 60 -> 62, UV-9 35 -> 37),
	// burst rounds 4 ticks apart; crouched shotgun with tweaks: the standing
	// wait (27) plus the pump and the tick after it.
	{
		const struct { int delay, want; } rates[] = { { 12, 14 }, { 9, 11 }, { 20, 22 }, { 60, 62 }, { 35, 37 }, { 6, 8 } };
		for (const auto &r : rates)
			if (fireWaitTicks(r.delay) != r.want) {
				printf("FAIL fireWaitTicks(%d) = %d, want %d\n", r.delay, fireWaitTicks(r.delay), r.want);
				g_fails++;
			}
		if (kBurstGapTicks != 4 || crouchedShotgunWaitTicks(25, 30) != 58) {
			printf("FAIL burst gap %d, crouched shotgun wait %d (want 4, 58)\n", kBurstGapTicks, crouchedShotgunWaitTicks(25, 30));
			g_fails++;
		}
	}

	printf("combat: %s\n", g_fails ? "failed" : "ok");
	return g_fails ? 1 : 0;
}
