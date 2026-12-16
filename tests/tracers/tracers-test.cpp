/* Templar: No Misgivings
 *
 * Checks the bullet tracer streaks (src/game/bullet-tracers.h): the head
 * glides at the shot's speed but never past where it is known clear or where
 * it hit, the tail trails it, and a streak is gone once it has drained into
 * the hit. Prints "FAIL ..." lines and exits 1 on a failure.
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

#include "game/bullet-tracers.h"

#include <math.h>
#include <stdio.h>

using namespace Templar;

static int g_fails = 0;

static void expect(bool ok, const char *what) {
	if (!ok) {
		printf("FAIL %s\n", what);
		g_fails++;
	}
}

static bool near(double a, double b) {
	return fabs(a - b) < 0.01;
}

static TracerPoint pt(double x, double y, double z) {
	TracerPoint p;
	p.x = x; p.y = y; p.z = z;
	return p;
}

int main() {
	BulletTracers::Segment s[BulletTracers::kMax];

	expect(isTracerFireType(1) && isTracerFireType(2) && isTracerFireType(0xb) && isTracerFireType(0xd),
	       "bullet fire types have tracers");
	expect(!isTracerFireType(3) && !isTracerFireType(5) && !isTracerFireType(9) && !isTracerFireType(0xe),
	       "rockets, plasma and missiles draw their own sprites");

	// A shot along +x at 384 units a round (2 ticks): 192 units a tick.
	{
		BulletTracers t;
		t.start(7, pt(1000, 500, 40), pt(384, 0, 0), 100, false);
		t.clearTo(7, pt(1384, 500, 40));
		int n = t.segments(100, s, BulletTracers::kMax);
		expect(n == 0, "nothing drawn the moment it sets off");
		n = t.segments(101, s, BulletTracers::kMax);
		expect(n == 1 && near(s[0].head.x, 1192) && near(s[0].tail.x, 1000) && near(s[0].head.y, 500) &&
		       near(s[0].head.z, 40), "after a tick the head is 192 out, the tail still at the muzzle");
		n = t.segments(102.5, s, BulletTracers::kMax);
		expect(n == 1 && near(s[0].head.x, 1384), "the head waits at the clear point until the next step is checked");
		t.clearTo(7, pt(1768, 500, 40));
		n = t.segments(103, s, BulletTracers::kMax);
		expect(n == 1 && near(s[0].head.x, 1576) && near(s[0].tail.x, 1000 + 576 - BulletTracers::kMaxTail),
		       "the tail trails at most kMaxTail behind");
		expect(n == 1 && near(s[0].alpha, 1.0f), "full strength in flight");
		n = t.segments(103, s, BulletTracers::kMax, 50);
		expect(n == 1 && near(s[0].head.x, 1576) && near(s[0].tail.x, 1000 + 576 - BulletTracers::kMaxTail / 2),
		       "tracer_length 50% halves the tail");
		// Hit at x=1700.
		t.end(7, pt(1700, 500, 40));
		n = t.segments(104, s, BulletTracers::kMax);
		expect(n == 1 && near(s[0].head.x, 1700) && near(s[0].tail.x, 1000 + 768 - BulletTracers::kMaxTail), "the head stops at the hit");
		n = t.segments(104.5, s, BulletTracers::kMax);
		expect(n == 1 && s[0].alpha < 1.0f && s[0].alpha > 0, "it fades as it drains into the hit");
		n = t.segments(105.5, s, BulletTracers::kMax);
		expect(n == 0 && t.count() == 0, "gone once the tail reaches the hit");
	}

	// A close shot: the whole way in one round, hit on the first check.
	{
		BulletTracers t;
		t.start(3, pt(0, 0, 0), pt(100, 100, 0), 10, true);
		t.end(3, pt(100, 100, 0));
		int n = t.segments(11, s, BulletTracers::kMax);
		expect(n == 1 && s[0].pellet && near(s[0].head.x, 50) && near(s[0].head.y, 50), "close shot glides out");
		n = t.segments(12, s, BulletTracers::kMax);
		expect(n == 1 && near(s[0].head.x, 100), "close shot reaches the target in a round");
		n = t.segments(14.01, s, BulletTracers::kMax);
		expect(n == 0 && t.count() == 0, "close shot gone a round after the hit");
	}

	// A process id given to a new shot while the old one drains.
	{
		BulletTracers t;
		t.start(5, pt(0, 0, 0), pt(384, 0, 0), 0, false);
		t.clearTo(5, pt(384, 0, 0));
		t.end(5, pt(384, 0, 0));
		t.start(5, pt(0, 1000, 0), pt(0, 384, 0), 1, false);
		t.clearTo(5, pt(0, 1384, 0));
		expect(t.count() == 2, "both kept");
		int n = t.segments(2, s, BulletTracers::kMax);
		expect(n == 2 && near(s[0].head.x, 384) && near(s[1].head.y, 1192), "each drawn on its own path");
	}

	// Shots that never end are forgotten; a load (time going back) clears them.
	{
		BulletTracers t;
		t.start(1, pt(0, 0, 0), pt(384, 0, 0), 1000, false);
		t.segments(1000 + BulletTracers::kLifeTicks + 1, s, BulletTracers::kMax);
		expect(t.count() == 0, "an unended shot is forgotten");
		t.start(1, pt(0, 0, 0), pt(384, 0, 0), 1000, false);
		t.segments(10, s, BulletTracers::kMax);
		expect(t.count() == 0, "a shot from later in time is dropped");
		for (int i = 0; i < BulletTracers::kMax + 5; i++)
			t.start(100 + i, pt(0, 0, 0), pt(384, 0, 0), 0, false);
		expect(t.count() == BulletTracers::kMax, "at most kMax shots");
		t.start(1, pt(0, 0, 0), pt(0, 0, 0), 0, false);
		expect(t.count() == BulletTracers::kMax, "a shot that doesn't move is not tracked");
	}

	// A shotgun blast: streaks for kMaxPelletsPerBlast pellets only; the next blast gets its own.
	{
		BulletTracers t;
		for (int i = 0; i < 8; i++)
			t.start(200 + i, pt(0, 0, 0), pt(384, i * 10, 0), 50, true);
		expect(t.count() == BulletTracers::kMaxPelletsPerBlast, "an 8-pellet blast shows 4 streaks");
		t.start(300, pt(0, 0, 0), pt(384, 0, 0), 50, false);
		expect(t.count() == BulletTracers::kMaxPelletsPerBlast + 1, "a bullet on the same tick still gets its streak");
		for (int i = 0; i < 5; i++)
			t.start(400 + i, pt(0, 0, 0), pt(384, i * 10, 0), 80, true);
		expect(t.count() == 2 * BulletTracers::kMaxPelletsPerBlast + 1, "the next blast gets its own 4");
	}

	if (g_fails)
		return 1;
	printf("tracers: all checks passed\n");
	return 0;
}
