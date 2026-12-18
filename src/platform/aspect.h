/* Templar: No Misgivings
 *
 * Aspect ratio of the picture in full screen (no engine, no SDL): which part
 * of the display the game gets, with black bars over the rest.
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

#ifndef TEMPLAR_PLATFORM_ASPECT_H
#define TEMPLAR_PLATFORM_ASPECT_H

namespace Templar {

/*
 * The aspect_ratio setting: DISPLAY (index 0) uses the whole display; the
 * others draw the game in a centred box of that shape. A box narrower than
 * the display gets pillarboxes (black bars left and right); one wider than
 * the display gets letterboxes. Nothing is stretched: the box only decides
 * how many screen pixels the game has, and pixels stay square (the zoom
 * works inside it as on a display of that size).
 *
 * Applies in full screen only; a window is already the shape the player
 * gave it.
 */
struct AspectRatio {
	int num, den;      // 0, 0 for DISPLAY
	const char *ini;   // spelling in templar.ini
	const char *label; // menu text
};

enum { kAspectDisplay = 0 };

int aspectRatioCount();
const AspectRatio &aspectRatio(int index);

/** "display", "16:9", "4:3" ... -> index; -1 if unknown. Empty = display. */
int parseAspectRatio(const char *s);

/**
 * The box for aspect ratio index on an area w x h at (x, y): whole pixels,
 * centred. A box within 2% of the area's own shape fills the area (a "21:9"
 * monitor is 64:27 or 43:18, and a 1% bar would only waste pixels).
 */
void aspectBox(int index, int x, int y, int w, int h, int &bx, int &by, int &bw, int &bh);

/** True if the box for this index is no wider than w x h (worth offering on that display). */
bool aspectFitsWidth(int index, int w, int h);

/*
 * The WINDOW SIZE choices on a display of maxW x maxH pixels: the common
 * sizes that fit on it (both sides no bigger), then the display's own size
 * if it isn't one of them, smallest first. maxW or maxH <= 0 (display not
 * known): every common size. Returns the count written (at most maxOut).
 */
int windowSizeChoices(int maxW, int maxH, int *ws, int *hs, int maxOut);

} // End of namespace Templar

#endif
