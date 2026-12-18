/* Templar: No Misgivings
 *
 * The HUD's own scale (see hud-scale.h).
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

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Templar {

int parseHudZoom(const char *in) {
	if (!in)
		return -1;
	char s[32];
	size_t n = 0;
	for (const char *p = in; *p && n + 1 < sizeof(s); p++)
		if (!isspace((unsigned char)*p))
			s[n++] = (char)tolower((unsigned char)*p);
	s[n] = '\0';
	if (n > 0 && s[n - 1] == 'x')
		s[--n] = '\0';
	if (n == 0)
		return -1;
	char *end = nullptr;
	const double v = strtod(s, &end);
	if (!end || *end != '\0')
		return -1;
	const int quarters = (int)floor(v * 4.0 + 0.5);
	if (quarters < kHudZoomMinQuarters || quarters > kHudZoomMaxQuarters || (double)quarters != v * 4.0)
		return -1;
	return quarters;
}

void formatHudZoom(int quarters, char *buf, size_t size) {
	static const char *const kFractions[4] = { "", ".25", ".5", ".75" };
	snprintf(buf, size, "%d%s", quarters / 4, kFractions[quarters % 4]);
}

static int gcd(int a, int b) {
	while (b) {
		const int t = a % b;
		a = b;
		b = t;
	}
	return a;
}

static HudScale reduce(int num, int den) {
	const int g = gcd(num, den);
	HudScale s = { num / g, den / g };
	return s;
}

HudScale hudScaleFor(int original16, int zoom16, int hudZoomQuarters, int viewW, int viewH) {
	if (original16 < kScaleOne)
		original16 = kScaleOne;
	if (zoom16 < kScaleOne)
		zoom16 = kScaleOne;
	if (hudZoomQuarters < kHudZoomMinQuarters || hudZoomQuarters > kHudZoomMaxQuarters)
		hudZoomQuarters = kHudZoomDefaultQuarters;
	// The HUD's 1x: the original size, or the zoom when that's bigger (a
	// zoom past the original size never shrinks the HUD under a game pixel).
	const int base = original16 > zoom16 ? original16 : zoom16;
	// Screen pixels per HUD pixel: base/16 * hudZoom/4; per game pixel: zoom/16.
	int num = base * hudZoomQuarters, den = 4 * zoom16;
	// Fit: the largest quarter step that still leaves kHudMinWidth x kHudMinHeight.
	if ((long)num * kHudMinWidth > (long)den * viewW || (long)num * kHudMinHeight > (long)den * viewH) {
		int fit = 4 * viewW / kHudMinWidth;
		if (4 * viewH / kHudMinHeight < fit)
			fit = 4 * viewH / kHudMinHeight;
		if (fit < 4)
			fit = 4;
		// Never raise a small HUD zoom to fit: only lower a big one.
		if ((long)fit * den < 4L * num) {
			num = fit;
			den = 4;
		}
	}
	return reduce(num, den);
}

void hudTap(int u, HudScale s, int len, int &i0, int &i1, int &t) {
	// Where the destination pixel's centre falls, in HUD pixels (centres at +0.5).
	const double k = (double)s.num / s.den;
	const double x = (u + 0.5) / k - 0.5;
	const double fl = floor(x);
	const double f = x - fl;
	// Sharp bilinear: hard inside a HUD pixel, a one pixel ramp at its edge.
	double w = (f - 0.5) * k + 0.5;
	if (w < 0.0)
		w = 0.0;
	if (w > 1.0)
		w = 1.0;
	int a = (int)fl, b = a + 1;
	if (a < 0)
		a = 0;
	if (a > len - 1)
		a = len - 1;
	if (b < 0)
		b = 0;
	if (b > len - 1)
		b = len - 1;
	i0 = a;
	i1 = b;
	t = (int)floor(w * 256.0 + 0.5);
	if (t == 0 || i0 == i1)
		i1 = i0, t = 0;
	else if (t == 256)
		i0 = i1, t = 0;
}

} // End of namespace Templar
