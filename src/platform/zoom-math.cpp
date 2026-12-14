/* Templar: No Misgivings
 *
 * Zoom arithmetic (no engine, no SDL).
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

#include "platform/zoom-math.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

namespace Templar {

int parseZoomQuarters(const char *in) {
	if (!in)
		return -1;
	char s[32];
	int n = 0;
	for (const char *p = in; *p && n + 1 < (int)sizeof(s); p++)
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
	const int q = (int)floor(v * 4.0 + 0.5);
	if (q < kZoomMinQuarters || q > kZoomMaxQuarters || (double)q != v * 4.0)
		return -1;
	return q;
}

void formatZoomQuarters(int q, char *buf, int size) {
	static const char *const kFrac[4] = { "", ".25", ".5", ".75" };
	snprintf(buf, size, "%d%s", q / 4, kFrac[q % 4]);
}

int originalScale16(int outH) {
	const int s = outH * kScaleOne / kOriginalLines;
	return s < kScaleOne ? kScaleOne : s;
}

// The pixel scale a setting asks for, before any limits.
static long wantedScale16(int quarters, int outH) {
	return (long)outH * kScaleOne * quarters / (4L * kOriginalLines);
}

int zoomScale16(int quarters, int outW, int outH) {
	if (quarters < kZoomMinQuarters || quarters > kZoomMaxQuarters)
		quarters = kZoomDefaultQuarters;
	int s = (int)wantedScale16(quarters, outH);
	// Room for the smallest view the game draws.
	const int fitW = outW * kScaleOne / kMinViewW, fitH = outH * kScaleOne / kMinViewH;
	if (s > fitW)
		s = fitW;
	if (s > fitH)
		s = fitH;
	return s < kScaleOne ? kScaleOne : s;
}

int maxZoomQuarters(int outW, int outH) {
	int best = kZoomMinQuarters;
	for (int q = kZoomMinQuarters; q <= kZoomMaxQuarters; q++)
		if (zoomScale16(q, outW, outH) >= wantedScale16(q, outH))
			best = q;
	return best;
}

int minZoomQuarters(int outW, int outH) {
	for (int q = kZoomMinQuarters; q <= kZoomMaxQuarters; q++)
		if (wantedScale16(q, outH) >= kScaleOne)
			return q;
	return kZoomMaxQuarters;
}

} // End of namespace Templar
