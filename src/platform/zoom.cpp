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

#include <stdlib.h>

namespace Templar {

// Pixels per inch of 640x480 on a 14-15 inch CRT (about 10.7 inches across).
static const float kCrtPixelsPerInch = 60.0f;
// How far over the CRT size auto may go when the next step is that close.
static const float kAutoTolerance = 1.05f;

int parseZoom(const Common::String &in) {
	Common::String s = in;
	s.trim();
	s.toLowercase();
	if (s.empty() || s == "auto")
		return kZoomAuto;
	if (s.lastChar() == 'x')
		s.deleteLastChar();
	char *end = nullptr;
	double v = strtod(s.c_str(), &end);
	if (!end || *end != '\0')
		return -1;
	int halves = (int)(v * 2.0 + 0.5);
	if (halves < kZoomMinHalves || halves > kZoomMaxHalves || (double)halves != v * 2.0)
		return -1;
	return halves;
}

Common::String formatZoom(int halves) {
	if (halves == kZoomAuto)
		return "auto";
	return halves % 2 ? Common::String::format("%d.5", halves / 2) : Common::String::format("%d", halves / 2);
}

Common::String zoomLabel(int halves) {
	if (halves == kZoomAuto)
		return "AUTO";
	return formatZoom(halves) + "X";
}

int autoZoomHalves(float displayScale) {
	if (displayScale <= 0.0f)
		displayScale = 1.0f;
	const float target = displayScale * 96.0f / kCrtPixelsPerInch;
	int best = kZoomMinHalves;
	for (int h = kZoomMinHalves; h <= kZoomMaxHalves; h++)
		if (h * 0.5f <= target * kAutoTolerance)
			best = h;
	return best;
}

int effectiveZoomHalves(int setting, float displayScale, int outW, int outH) {
	int halves = setting == kZoomAuto ? autoZoomHalves(displayScale) : setting;
	// Largest step that still leaves 640x480 game pixels.
	int fit = MIN(outW * 2 / 640, outH * 2 / 480);
	if (halves > fit)
		halves = fit;
	return CLIP<int>(halves, kZoomMinHalves, kZoomMaxHalves);
}

} // End of namespace Templar
