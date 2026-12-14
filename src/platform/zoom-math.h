/* Templar: No Misgivings
 *
 * Zoom arithmetic (no engine, no SDL): how the zoom setting turns into
 * screen pixels per game pixel.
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

#ifndef TEMPLAR_PLATFORM_ZOOM_MATH_H
#define TEMPLAR_PLATFORM_ZOOM_MATH_H

namespace Templar {

/*
 * The zoom setting is relative to the original: 1x draws the game as big as
 * 640x480 would be shown full height on the same screen (a 1440 pixel tall
 * output: 3 screen pixels per game pixel; 1080: 2.25). The view keeps the
 * original's 480 game lines top to bottom, and a wider screen shows more of
 * the world at the sides. Below 1x pixels are smaller and more of the world
 * shows; above 1x pixels are bigger and less shows.
 *
 * Settings are counted in quarters (4 = 1x). The pixel scale in use (screen
 * pixels per game pixel) is counted in sixteenths (16 = 1 screen pixel per
 * game pixel), so pixels stay square and the same size across the screen.
 */
enum {
	kZoomMinQuarters = 1,     // 0.25x
	kZoomMaxQuarters = 6,     // 1.5x
	kZoomDefaultQuarters = 4, // 1x
	kScaleOne = 16,           // pixel scales are in sixteenths
	kOriginalLines = 480,     // the original's screen height
	kMinViewW = 640,          // the game always gets at least this many game pixels
	kMinViewH = 360
};

/** "1", "1.25x", "0.5" ... -> quarters. -1 if not a zoom step. */
int parseZoomQuarters(const char *s);
/** The ini spelling: "1", "1.25", "0.5" ... (buf of 8 or more). */
void formatZoomQuarters(int quarters, char *buf, int size);

/**
 * The original's size on an output outH pixels tall: screen pixels per game
 * pixel (in sixteenths, rounded down so 480 lines always fit, never under 1).
 * The HUD's and minimap's 1x.
 */
int originalScale16(int outH);

/**
 * The pixel scale (sixteenths) for zoom setting quarters on an output of
 * outW x outH: quarters/4 of the original size, rounded down to a sixteenth,
 * and lowered until the game still gets kMinViewW x kMinViewH game pixels.
 * Never under 1 screen pixel per game pixel (a smaller game pixel would
 * drop detail), so a small zoom on a small screen is raised to that.
 */
int zoomScale16(int quarters, int outW, int outH);

/** The largest zoom setting (quarters) that isn't lowered on this output. */
int maxZoomQuarters(int outW, int outH);
/** The smallest zoom setting (quarters) that isn't raised to 1 screen pixel per game pixel. */
int minZoomQuarters(int outW, int outH);

} // End of namespace Templar

#endif
