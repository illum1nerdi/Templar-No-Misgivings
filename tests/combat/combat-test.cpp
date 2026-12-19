/* Templar: No Misgivings
 *
 * Checks the shot spread rules (src/game/combat-logic.h): the original's
 * dodge windows by Crusader action number (CRUSADER.EXE 10e8:0252) and the
 * crouched aim bonus, the Silencer's spread by fire type (1138:09c9) and
 * the accuracy reticle's hit chance and size. Prints "FAIL ..." lines and exits 1 on a failure.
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
#include "game/reticle-art.h"

#include <math.h>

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

static void expectInt(const char *what, int got, int want) {
	if (got != want) {
		printf("FAIL %s: got %d, want %d\n", what, got, want);
		g_fails++;
	}
}

static void expectTrue(const char *what, bool ok) {
	if (!ok) {
		printf("FAIL %s\n", what);
		g_fails++;
	}
}

// Chance that a shot from 640 units west, aimed at the middle of a guard
// sized box (64 x 64 x 80) at the origin, hits it with spread rxy/rz.
static double guardChance(int dist, int rxy, int rz, int aimDy = 0) {
	const int start[3] = { -dist, 0, 48 };
	const int aim[3] = { 0, aimDy, 48 };
	const int lo[3] = { -32, -32, 0 };
	const int hi[3] = { 32, 32, 80 };
	return shotHitChance(start, aim, rxy, rz, lo, hi);
}

static void expectLine(double ox, double oy, double ux, double uy, double x0, double y0, double x1, double y1,
                       double maxDist, bool hit, double want) {
	double t = -1;
	const bool got = lineEntersBox2D(ox, oy, ux, uy, x0, y0, x1, y1, maxDist, t);
	if (got != hit || (hit && fabs(t - want) > 1e-6)) {
		printf("FAIL line from %g,%g dir %g,%g into box %g,%g-%g,%g: got %d t=%g, want %d t=%g\n",
		       ox, oy, ux, uy, x0, y0, x1, y1, got, t, hit, want);
		g_fails++;
	}
}

int main() {
	// AUTO AIM off: where the aim line enters a target's footprint.
	expectLine(0, 0, 1, 0, 100, -10, 140, 10, 2048, true, 100);   // straight east
	expectLine(0, 0, -1, 0, 100, -10, 140, 10, 2048, false, 0);   // behind him
	expectLine(0, 0, 1, 0, 100, 20, 140, 40, 2048, false, 0);     // beside the line
	expectLine(0, 0, 1, 0, 3000, -10, 3040, 10, 2048, false, 0);  // too far
	expectLine(120, 0, 1, 0, 100, -10, 140, 10, 2048, true, 0);   // starts inside
	expectLine(0, 0, 0.6, 0.8, 50, 70, 90, 200, 2048, true, 87.5); // diagonal, enters through y = 70
	expectLine(0, 0, 0, 1, -5, 300, 5, 320, 2048, true, 300);     // straight south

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

	// The Silencer's spread (1138:09c9): distance / 8 (fire types 2, 13),
	// / 12 (5), / 5 (10), else / 10; capped 0x50; none for accurate types.
	expectInt("spread type 1 at 400", playerShotSpread(400, 1, false, false, 50), 40);
	expectInt("spread type 2 at 400", playerShotSpread(400, 2, false, false, 50), 50);
	expectInt("spread type 13 at 400", playerShotSpread(400, 13, false, false, 50), 50);
	expectInt("spread type 5 at 400", playerShotSpread(400, 5, false, false, 50), 33);
	expectInt("spread type 10 at 300", playerShotSpread(300, 10, false, false, 50), 60);
	expectInt("spread capped", playerShotSpread(2000, 1, false, false, 50), 0x50);
	expectInt("spread uncapped", playerShotSpreadUncapped(2000, 1, false, false, 50), 200);
	expectInt("spread accurate", playerShotSpread(400, 3, true, false, 50), 0);
	expectInt("spread kneeling +50%", playerShotSpread(300, 1, false, true, 50), 20);
	expectInt("spread kneeling +0%", playerShotSpread(300, 1, false, true, 0), 30);
	expectInt("z spread", shotSpreadZ(40), 13);
	expectInt("z spread capped", shotSpreadZ(300), 0x18);

	// Hit chance: no spread straight at the box is a sure hit, a box well to
	// the side a sure miss; more spread or a smaller box, less chance.
	expectTrue("no spread hits", guardChance(640, 0, 0) == 1.0);
	expectTrue("aimed past it misses", guardChance(640, 0, 0, 200) == 0.0);
	expectTrue("small spread hits", guardChance(640, 20, 6) == 1.0);
	const double c40 = guardChance(640, 40, 13), c80 = guardChance(640, 80, 24);
	expectTrue("more spread, less chance", c40 < 1.0 && c80 < c40 && c80 > 0.0);
	// 0x50 spread on a 64 wide box at 640: about 64 / 160 of shots pass
	// (the side offset only counts; diagonal shots see a bit more box).
	expectTrue("spread 0x50 about 40%", c80 > 0.35 && c80 < 0.6);
	{
		const int start[3] = { -640, 0, 48 }, aim[3] = { 0, 0, 48 };
		const int lo[3] = { -8, -8, 0 }, hi[3] = { 8, 8, 80 };
		expectTrue("smaller box, less chance", shotHitChance(start, aim, 40, 13, lo, hi) < c40);
	}

	// Reticle size: the smallest at a sure hit, the largest at no chance.
	expectInt("size sure hit", reticleSizePct(1.0, 80, 200, 0), 80);
	expectInt("size no chance", reticleSizePct(0.0, 80, 200, 0), 200);
	expectInt("size half", reticleSizePct(0.5, 80, 200, 0), 140);
	expectInt("size clamped", reticleSizePct(2.0, 80, 200, 0), 80);
	// Largest from maxAt down: at 50%, 75% is half way.
	expectInt("size at max-at", reticleSizePct(0.5, 80, 200, 50), 200);
	expectInt("size under max-at", reticleSizePct(0.2, 80, 200, 50), 200);
	expectInt("size 75% with max-at 50", reticleSizePct(0.75, 80, 200, 50), 140);
	expectInt("size sure hit with max-at 50", reticleSizePct(1.0, 80, 200, 50), 80);
	// The lock-on frames' widths (shape 0x59A, frames 0-5).
	const int widths[6] = { 72, 62, 54, 44, 34, 24 };
	struct { int pct, frame, shift; } fr[] = {
		{ 100, 5, 0 }, { 80, 5, -3 }, { 50, 5, -6 }, { 140, 4, 0 }, { 150, 4, 1 },
		{ 200, 3, 2 }, { 225, 2, 0 }, { 300, 0, 0 }, { 400, 0, 12 },
	};
	for (const auto &f : fr) {
		int frame = -1, shift = -99;
		reticleFrameFor(f.pct, widths, 6, frame, shift);
		if (frame != f.frame || shift != f.shift) {
			printf("FAIL reticle at %d%%: frame %d shift %d, want frame %d shift %d\n", f.pct, frame, shift, f.frame, f.shift);
			g_fails++;
		}
	}

	// The reticle drawn from shapes: the layout grows with the size, so the
	// outer ring sits at 10 game px times size times scale, solid there and
	// clear in the gap between the rings; mirror symmetric.
	{
		struct { double pct, scale; } sz[] = { { 100, 1 }, { 100, 2.25 }, { 150, 2.25 }, { 200, 3 }, { 300, 4.5 } };
		for (const auto &z : sz) {
			ReticleImage img;
			drawReticle(img, z.pct, z.scale);
			const double k = z.pct / 100 * z.scale;
			const int cx = (int)img.cx, cy = (int)img.cy;
			auto alpha = [&](double dx, double dy) {
				const int x = (int)floor(img.cx + dx), y = (int)floor(img.cy + dy);
				if (x < 0 || y < 0 || x >= img.w || y >= img.h)
					return -1;
				return (int)(img.px[(size_t)y * img.w + x] >> 24);
			};
			char what[96];
			snprintf(what, sizeof(what), "reticle %g%% x%g: outer ring solid", z.pct, z.scale);
			expectTrue(what, alpha(10 * k * 0.7071, -10 * k * 0.7071) >= 200 && alpha(-10 * k * 0.7071, 10 * k * 0.7071) >= 200);
			snprintf(what, sizeof(what), "reticle %g%% x%g: clear between the rings", z.pct, z.scale);
			expectTrue(what, alpha(7.25 * k * 0.7071, 7.25 * k * 0.7071) == 0);
			snprintf(what, sizeof(what), "reticle %g%% x%g: inner ring solid", z.pct, z.scale);
			expectTrue(what, alpha(0, -4.5 * k) >= 150);
			snprintf(what, sizeof(what), "reticle %g%% x%g: clear centre", z.pct, z.scale);
			expectTrue(what, k < 1.5 || alpha(0, 0) == 0);
			snprintf(what, sizeof(what), "reticle %g%% x%g: fits its image", z.pct, z.scale);
			expectTrue(what, cx > 12 * k && cy > 12 * k && img.w - cx > 12 * k && img.h - cy > 12 * k);
			int asym = 0;
			for (int y = 0; y < img.h; y++)
				for (int x = 0; x < img.w; x++) {
					const int mx = 2 * cx - x; // img.cx = cx + 0.5: pixel x mirrors to 2cx - x
					if (mx >= 0 && mx < img.w)
						asym += ABS_DIFF((int)(img.px[(size_t)y * img.w + x] >> 24), (int)(img.px[(size_t)y * img.w + mx] >> 24)) > 1;
				}
			snprintf(what, sizeof(what), "reticle %g%% x%g: alpha mirror symmetric", z.pct, z.scale);
			expectTrue(what, asym == 0);
		}
	}

	// PRECISE AIM: a fifth of the spread for bullets, half for shotgun pellets.
	expectTrue("precise aim spread", preciseAimSpread(40, 1) == 8 && preciseAimSpread(40, 0xb) == 8 &&
	           preciseAimSpread(50, 2) == 25 && preciseAimSpread(50, 13) == 25);
	// The barrel's start: a gun tip 20 px right and 50 px up of the start,
	// shooting along +x (screen down-right): 80 forward (20 / (1/4)), and the
	// rise that puts it 50 px up (80/8 + 50 = 60) is held to 48.
	{
		double f = 0, r = 0;
		bool ok = muzzleWorldMove(20, -50, 100, 0, f, r);
		expectTrue("muzzle move along +x", ok && ABS_DIFF(f, 80.0) < 0.01 && ABS_DIFF(r, 48.0) < 0.01);
		// Straight down the screen (+x +y): no forward move, the rise alone.
		ok = muzzleWorldMove(5, -30, 1, 1, f, r);
		expectTrue("muzzle move down the screen", ok && f == 0 && ABS_DIFF(r, 30.0) < 0.01);
		expectTrue("muzzle move with no direction", !muzzleWorldMove(5, 5, 0, 0, f, r));
		muzzleWorldMove(-40, 0, 100, 0, f, r);
		expectTrue("muzzle move held back to -32", ABS_DIFF(f, -32.0) < 0.01);
	}

	printf("combat: %s\n", g_fails ? "failed" : "ok");
	return g_fails ? 1 : 0;
}
