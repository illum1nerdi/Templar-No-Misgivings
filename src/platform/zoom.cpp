/* Templar: No Misgivings
 *
 * The zoom setting: how many screen pixels each game pixel covers.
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

#include "platform/zoom.h"

#include "common/util.h"


namespace Templar {

// Pixels per inch of 640x480 on a 14-15 inch CRT (about 10.7 inches across).
static const float kCrtPixelsPerInch = 60.0f;
// How far over the CRT size auto may go when the next step is that close.
static const float kAutoTolerance = 1.05f;

int parseZoom(const Common::String &s) {
	return parseZoomQuarters(s.c_str());
}

Common::String formatZoom(int quarters) {
	char buf[16];
	formatZoomQuarters(CLIP<int>(quarters, kZoomMinQuarters, kZoomMaxQuarters), buf, sizeof(buf));
	return buf;
}

Common::String zoomLabel(int quarters) {
	return formatZoom(quarters) + "X";
}

Common::String scaleLabel(int scale16) {
	// To two places at most.
	const int hundredths = (scale16 * 100 + kScaleOne / 2) / kScaleOne;
	Common::String v = Common::String::format("%d", hundredths / 100);
	if (hundredths % 100) {
		v += Common::String::format(".%02d", hundredths % 100);
		while (v.lastChar() == '0')
			v.deleteLastChar();
	}
	return v;
}

int autoZoomHalves(float displayScale) {
	if (displayScale <= 0.0f)
		displayScale = 1.0f;
	const float target = displayScale * 96.0f / kCrtPixelsPerInch;
	int best = 2;
	for (int h = 2; h <= 8; h++)
		if (h * 0.5f <= target * kAutoTolerance)
			best = h;
	return best;
}

} // End of namespace Templar
