/* Templar: No Misgivings
 *
 * Aspect ratio of the picture in full screen (see aspect.h).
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

#include <string.h>

namespace Templar {

static const AspectRatio kRatios[] = {
	{ 0, 0, "display", "DISPLAY" },
	{ 4, 3, "4:3", "4:3" },
	{ 5, 4, "5:4", "5:4" },
	{ 3, 2, "3:2", "3:2" },
	{ 16, 10, "16:10", "16:10" },
	{ 16, 9, "16:9", "16:9" },
	{ 64, 27, "21:9", "21:9" },
	{ 32, 9, "32:9", "32:9" },
};

int aspectRatioCount() {
	return (int)(sizeof(kRatios) / sizeof(kRatios[0]));
}

const AspectRatio &aspectRatio(int index) {
	if (index < 0 || index >= aspectRatioCount())
		index = kAspectDisplay;
	return kRatios[index];
}

int parseAspectRatio(const char *s) {
	if (!s || !*s)
		return kAspectDisplay;
	for (int i = 0; i < aspectRatioCount(); i++)
		if (!strcmp(s, kRatios[i].ini))
			return i;
	if (!strcmp(s, "DISPLAY") || !strcmp(s, "auto") || !strcmp(s, "native"))
		return kAspectDisplay;
	return -1;
}

void aspectBox(int index, int x, int y, int w, int h, int &bx, int &by, int &bw, int &bh) {
	bx = x;
	by = y;
	bw = w;
	bh = h;
	const AspectRatio &r = aspectRatio(index);
	if (r.num <= 0 || r.den <= 0 || w <= 0 || h <= 0)
		return;
	const long long lw = w, lh = h;
	if (lw * r.den > lh * r.num) {
		// Display wider than the ratio: pillarboxes.
		const int want = (int)((lh * r.num + r.den / 2) / r.den);
		if ((w - want) * 50 < w)
			return;
		bw = want;
		bx = x + (w - want) / 2;
	} else if (lw * r.den < lh * r.num) {
		// Display narrower than the ratio: letterboxes.
		const int want = (int)((lw * r.den + r.num / 2) / r.num);
		if ((h - want) * 50 < h)
			return;
		bh = want;
		by = y + (h - want) / 2;
	}
}

bool aspectFitsWidth(int index, int w, int h) {
	int bx, by, bw, bh;
	aspectBox(index, 0, 0, w, h, bx, by, bw, bh);
	return bh == h;
}

} // End of namespace Templar
