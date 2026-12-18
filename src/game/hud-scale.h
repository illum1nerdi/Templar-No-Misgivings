/* Templar: No Misgivings
 *
 * The HUD's own scale. The world is drawn in game pixels and zoomed; the HUD
 * (status boxes, pickup notices, minimap) is scaled on top of that so it
 * stays a readable size whatever the zoom: its 1x is the original's size
 * on this screen (as big as on 640x480 shown full height, the size 1x zoom
 * draws the world at), and the HUD zoom setting (0.5x to 3x) multiplies that.
 *
 * No engine code here, so tests/hud can check it on its own.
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

#ifndef TEMPLAR_GAME_HUD_SCALE_H
#define TEMPLAR_GAME_HUD_SCALE_H

#include <stddef.h>

namespace Templar {

/** HUD zoom steps, in quarters: 2 = 0.5x, 3 = 0.75x, 4 = 1x (default) ... 12 = 3x. */
enum {
	kHudZoomMinQuarters = 2,
	kHudZoomMaxQuarters = 12,
	kHudZoomDefaultQuarters = 4
};

/**
 * The smallest area, in HUD pixels, the HUD is laid out in: room for the
 * status boxes along the bottom (about 620 wide) and the minimap. A HUD zoom that
 * would leave less than this is lowered (but never below 1x).
 */
enum {
	kHudMinWidth = 640,
	kHudMinHeight = 360
};

/** HUD pixels to game pixels: one HUD pixel covers num/den game pixels. */
struct HudScale {
	int num, den;
	bool isOne() const { return num == den; }
	bool isWhole() const { return num % den == 0; }
};

/** "0.5", "0.75", "1", "1.25x" ... "3" -> quarters. -1 if not a HUD zoom step. */
int parseHudZoom(const char *s);
/** The ini spelling ("0.5", "0.75", "1" ... "3") into buf. */
void formatHudZoom(int quarters, char *buf, size_t size);

/**
 * The HUD's scale for a game view of viewW x viewH game pixels drawn at
 * zoom16 screen pixels per game pixel (sixteenths, platform/zoom-math.h),
 * where original16 is the original's size on this screen (the HUD's 1x)
 * and hudZoomQuarters the HUD zoom setting. The HUD's 1x is the larger of the
 * original size and the zoom (so it is never under one game pixel at 1x);
 * one HUD pixel covers max(original, zoom) * hudZoom / (4 * zoom) game
 * pixels, lowered (to a quarter step, not below 1) when the HUD would not fit
 * kHudMinWidth x kHudMinHeight.
 */
HudScale hudScaleFor(int original16, int zoom16, int hudZoomQuarters, int viewW, int viewH);

/**
 * One axis of the HUD's sharp bilinear scale: for destination pixel u
 * (counted from the HUD's left or top edge), the two HUD pixels it takes
 * (i0, i1, both inside 0..len-1) and how much of i1 (0..256). Whole scales
 * come out as plain nearest neighbour (t is 0 or 256), so they stay
 * pixel-exact; half steps blend only the one screen pixel where two HUD
 * pixels meet, so every HUD pixel stays square and the same size.
 */
void hudTap(int u, HudScale s, int len, int &i0, int &i1, int &t);

} // End of namespace Templar

#endif
