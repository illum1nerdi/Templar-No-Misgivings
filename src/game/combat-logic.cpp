/* Templar: No Misgivings
 *
 * Shot spread rules (see combat-logic.h).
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

#include <math.h>

namespace Templar {

bool dodgeWindowForAction(int action, int &timeoutTicks, int &dodgeFactor) {
	// CRUSADER.EXE 10e8:0252, the switch on the translated action number
	// (1128:2105): 1478:27e3 = ticks, 1478:27ed = factor.
	switch (action) {
	case 0x01: // walk
	case 0x02: // retreat (small weapon)
		timeoutTicks = 120;
		dodgeFactor = 3;
		return true;
	case 0x03: // run
	case 0x17: // kneeling combat roll left
	case 0x18: // kneeling combat roll right
	case 0x19: // stop running and draw large weapon
	case 0x22: // start run (small weapon)
	case 0x23: // start run (large weapon)
	case 0x26: // start run
	case 0x27: // stop running and draw small weapon
	case 0x38: // jump forward
	case 0x3a: // quick jump
	case 0x3d: // combat roll left
	case 0x3e: // combat roll right
		timeoutTicks = 120;
		dodgeFactor = 2;
		return true;
	case 0x1c: // slide left
	case 0x1d: // slide right
		timeoutTicks = 60;
		dodgeFactor = 3;
		return true;
	case 0x28: // start kneeling
	case 0x29: // stop kneeling
		timeoutTicks = 75;
		dodgeFactor = 3;
		return true;
	default:
		return false;
	}
}

int crouchedAimSpread(int spread, int bonusPct) {
	if (bonusPct <= 0)
		return spread;
	if (bonusPct > kCrouchAimBonusMax)
		bonusPct = kCrouchAimBonusMax;
	return spread * 100 / (100 + bonusPct);
}

static int roundedScale(int v, int num, int den) {
	// v * num / den, rounded half away from zero.
	const int n = v * num;
	return n >= 0 ? (n + den / 2) / den : -((-n + den / 2) / den);
}

void slowedHurl(int speedPct, int &xs, int &ys, int &zs, int &grav) {
	if (speedPct >= 100)
		return;
	if (speedPct < kBombSpeedMin)
		speedPct = kBombSpeedMin;
	xs = roundedScale(xs, speedPct, 100);
	ys = roundedScale(ys, speedPct, 100);
	zs = roundedScale(zs, speedPct, 100);
	if (grav != 0) {
		const int g = roundedScale(grav, speedPct * speedPct, 10000);
		grav = g != 0 ? g : (grav > 0 ? 1 : -1);
	}
}

int playerShotSpreadUncapped(int dist, int fireType, bool accurate, bool kneeling, int crouchBonusPct) {
	if (accurate || dist <= 0)
		return 0;
	int rng = dist;
	if (fireType == 2 || fireType == 13)
		rng /= 8;
	else if (fireType == 5)
		rng /= 12;
	else if (fireType == 10)
		rng /= 5;
	else
		rng /= 10;
	if (kneeling)
		rng = crouchedAimSpread(rng, crouchBonusPct);
	return rng;
}

int preciseAimSpread(int spread, int fireType) {
	const int pct = (fireType == 2 || fireType == 13) ? kPrecisePelletPct : kPreciseBulletPct;
	return spread * pct / 100;
}

bool lineEntersBox2D(double ox, double oy, double ux, double uy, double x0, double y0, double x1, double y1,
                     double maxDist, double &t) {
	double tmin = 0, tmax = maxDist;
	const double o[2] = {ox, oy}, u[2] = {ux, uy}, lo[2] = {x0, y0}, hi[2] = {x1, y1};
	for (int a = 0; a < 2; a++) {
		if (fabs(u[a]) < 1e-9) {
			if (o[a] < lo[a] || o[a] > hi[a])
				return false;
			continue;
		}
		double t1 = (lo[a] - o[a]) / u[a], t2 = (hi[a] - o[a]) / u[a];
		if (t1 > t2) {
			const double sw = t1;
			t1 = t2;
			t2 = sw;
		}
		if (t1 > tmin)
			tmin = t1;
		if (t2 < tmax)
			tmax = t2;
		if (tmin > tmax)
			return false;
	}
	t = tmin;
	return true;
}

bool muzzleWorldMove(double gx, double gy, double hx, double hy, double &forward, double &rise) {
	const double len = sqrt(hx * hx + hy * hy);
	forward = rise = 0;
	if (len < 1e-9)
		return false;
	hx /= len;
	hy /= len;
	// One world unit forward moves (hx - hy) / 4 across and (hx + hy) / 8
	// down the screen; one unit up moves 1 up.
	const double across = (hx - hy) / 4.0, down = (hx + hy) / 8.0;
	if (fabs(across) > 0.1)
		forward = gx / across;
	forward = forward < -32 ? -32 : (forward > 96 ? 96 : forward);
	rise = forward * down - gy;
	rise = rise < -48 ? -48 : (rise > 48 ? 48 : rise);
	return true;
}

int playerShotSpread(int dist, int fireType, bool accurate, bool kneeling, int crouchBonusPct) {
	const int rng = playerShotSpreadUncapped(dist, fireType, accurate, kneeling, crouchBonusPct);
	return rng > 0x50 ? 0x50 : rng;
}

int shotSpreadZ(int uncappedSpread) {
	// 1138:09c9 divides the capped x/y spread by 3.
	int rng = uncappedSpread > 0x50 ? 0x50 : uncappedSpread;
	rng /= 3;
	return rng > 0x18 ? 0x18 : rng;
}

// Does the ray from s along d (t >= 0) pass through the box lo..hi?
static bool rayHitsBox(const double s[3], const double d[3], const int lo[3], const int hi[3]) {
	double tmin = 0.0, tmax = 1e30;
	for (int i = 0; i < 3; i++) {
		if (d[i] == 0.0) {
			if (s[i] < lo[i] || s[i] > hi[i])
				return false;
			continue;
		}
		double t0 = (lo[i] - s[i]) / d[i];
		double t1 = (hi[i] - s[i]) / d[i];
		if (t0 > t1) {
			const double t = t0;
			t0 = t1;
			t1 = t;
		}
		if (t0 > tmin)
			tmin = t0;
		if (t1 < tmax)
			tmax = t1;
		if (tmin > tmax)
			return false;
	}
	return true;
}

double shotHitChance(const int start[3], const int aim[3], int rxy, int rz, const int lo[3], const int hi[3]) {
	// Even samples over the spread box (the game picks whole numbers evenly).
	const int nxy = rxy > 0 ? 16 : 1;
	const int nz = rz > 0 ? 6 : 1;
	const double s[3] = { (double)start[0], (double)start[1], (double)start[2] };
	int hits = 0;
	for (int ix = 0; ix < nxy; ix++) {
		const double ox = nxy == 1 ? 0.0 : -rxy + (ix + 0.5) * 2.0 * rxy / nxy;
		for (int iy = 0; iy < nxy; iy++) {
			const double oy = nxy == 1 ? 0.0 : -rxy + (iy + 0.5) * 2.0 * rxy / nxy;
			for (int iz = 0; iz < nz; iz++) {
				const double oz = nz == 1 ? 0.0 : -rz + (iz + 0.5) * 2.0 * rz / nz;
				const double d[3] = { aim[0] + ox - s[0], aim[1] + oy - s[1], aim[2] + oz - s[2] };
				if (rayHitsBox(s, d, lo, hi))
					hits++;
			}
		}
	}
	return (double)hits / (nxy * nxy * nz);
}

int reticleSizePct(double chance, int minPct, int maxPct, int maxAtPct) {
	if (maxAtPct < 0)
		maxAtPct = 0;
	if (maxAtPct > kReticleMaxAtHigh)
		maxAtPct = kReticleMaxAtHigh;
	const double lo = maxAtPct / 100.0;
	double t = (chance - lo) / (1.0 - lo);
	if (t < 0.0)
		t = 0.0;
	if (t > 1.0)
		t = 1.0;
	const double v = maxPct + (minPct - maxPct) * t;
	return (int)(v >= 0 ? v + 0.5 : v - 0.5);
}

void reticleFrameFor(int sizePct, const int *widths, int count, int &frame, int &shift) {
	frame = count - 1;
	shift = 0;
	if (count <= 0)
		return;
	const int want = roundedScale(widths[count - 1], sizePct, 100);
	int best = count - 1;
	for (int i = 0; i < count; i++) {
		const int d = want - widths[i], bd = want - widths[best];
		if ((d < 0 ? -d : d) < (bd < 0 ? -bd : bd))
			best = i;
	}
	frame = best;
	// Each side moves by half the difference.
	shift = roundedScale(want - widths[best], 1, 2);
}

} // namespace Templar
