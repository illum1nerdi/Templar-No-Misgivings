/* Templar: No Misgivings
 *
 * The screen filter setting: how the game's pixels are drawn on a modern
 * display (Options > Video > Screen filter, templar.ini screen_filter).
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

#ifndef TEMPLAR_PLATFORM_SCREEN_FILTER_H
#define TEMPLAR_PLATFORM_SCREEN_FILTER_H

#include "common/scummsys.h"
#include "common/str.h"

namespace Graphics {
struct Surface;
}

namespace Templar {

/**
 * Every filter keeps the zoom's square pixels and the game's view: they only
 * change how each game pixel is lit inside its own square.
 *
 *  - Clean: hard pixels (sharp bilinear when a game pixel isn't a whole
 *    number of screen pixels).
 *  - Smooth: plain bilinear scaling.
 *  - Scanlines: a thin dark gap at the bottom of every game pixel row.
 *  - CRT: a mid-90s PC monitor showing 640x480 VGA (31 kHz): thinner
 *    scanlines, a faint RGB aperture grille and a little bloom. Sharp, flat
 *    and steady: no curvature, phosphor trails or flicker.
 *
 * Scanlines need at least two screen pixels per game pixel, and the grille
 * at least 1.5, so they are off on 480p-class screens (see below), and when
 * a small zoom leaves under 2 screen pixels per game pixel Scanlines looks
 * like Clean and CRT only adds its bloom. Between whole zooms the lines
 * follow the zoom smoothly (see FilterLook), fainter just above 2 screen
 * pixels per game pixel, where any line pattern starts to beat.
 */
enum ScreenFilter {
	kFilterClean = 0,
	kFilterSmooth,
	kFilterScanlines,
	kFilterCrt,
	kFilterCount
};

/**
 * Scanlines and CRT need an output (window or full screen) at least this
 * many pixels tall. Below it (640x480, 854x480, 800x600 ...) a game pixel is
 * under 2 screen pixels at 1x zoom, there is no room for a line inside a pixel, and they are drawn as Clean
 * and left out of the menu. The setting itself is kept for bigger screens.
 */
enum { kScreenLinesMinHeight = 720 };
inline bool screenLinesAllowed(int outputHeight) { return outputHeight >= kScreenLinesMinHeight; }

/** "clean", "smooth", "scanlines", "crt" (any case) -> filter; -1 if not one. */
int parseScreenFilter(const Common::String &s);
/** The ini spelling. */
const char *screenFilterKey(int filter);
/** The menu spelling: "CLEAN", "SMOOTH", "SCANLINES", "CRT". */
const char *screenFilterLabel(int filter);
/** One line for the options menu's help panel. */
const char *screenFilterHelp(int filter);

/**
 * The look of Scanlines and CRT at one zoom, shared by the GPU path (present)
 * and the screenshot path (applyScreenFilter) so they draw the same picture.
 *
 * The game is drawn at prescale x its size with hard pixels, each pixel row
 * multiplied by rows[row % prescale] (0-256) when scanlines is set, then
 * scaled to the zoom with linear sampling. On screen it is brightened by gain
 * (draw it again added at gain/256), multiplied by the screen row's light
 * when screenRows is set (screenFilterRowLight), multiplied by the grille
 * (mask[x % 3], ARGB, from the game area's left edge) and gets bloom/256 of a
 * blurred copy (the game at 1/4 and 1/8 size, half each) added.
 *
 * Whole zooms (2x, 3x ...) put the scanlines in the prescale: every game row
 * covers the same screen rows, so the lines are crisp and even. In between
 * (2.25, 2.8125 screen pixels per game pixel ...) a fixed pattern shrunk by a
 * fraction lands on the screen rows a little differently each game row, and
 * the lines come and go in slow bands down the screen. There the lines are
 * made on screen instead, as a smooth wave with exactly one dip per game row
 * (at the edge between rows): a wave that slow has nothing finer than a
 * screen pixel in it, so it looks the same all the way down.
 */
struct FilterLook {
	int prescale;
	int rows[8];
	bool scanlines;   // rows[] is multiplied into the prescale (whole zooms)
	bool screenRows;  // lines are multiplied per screen row (in-between zooms)
	int scale16;      // screen pixels per game pixel, in sixteenths
	int lineDepth;    // screenRows: the darkest point of the wave takes this much light (of 256)
	bool grille;
	uint32 mask[3];
	int gain;
	int bloom;
};

/** The look of filter at a pixel scale (screen pixels per game pixel, in sixteenths). Only for Scanlines and CRT. */
FilterLook screenFilterLook(int filter, int scale16);

/**
 * screenRows: the light (0-256) of screen row y of the game area (y = 0 is
 * its top row, which starts a game row).
 */
int screenFilterRowLight(const FilterLook &look, int y);

/**
 * The screenshot path: draw src (the game, ARGB8888) into the rect
 * (rx, ry, rw, rh) of dst (ARGB8888) with a Scanlines or CRT look.
 */
void applyScreenFilter(const FilterLook &look, const Graphics::Surface &src,
                       Graphics::Surface &dst, int rx, int ry, int rw, int rh);

/*
 * The platform layer's filter state, for the menus.
 * Implemented in sdl3-system.cpp.
 */
int displayScreenFilter();
void displaySetScreenFilter(int filter);
/** Whether the output is big enough for Scanlines and CRT right now. */
bool displayScreenLinesAllowed();

} // End of namespace Templar

#endif
