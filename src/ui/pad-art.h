/* Templar: No Misgivings
 *
 * The controller drawing on the Controls screen: two silhouettes drawn
 * from scratch for Templar (one with offset sticks, one with the sticks
 * side by side and a touch pad), rendered with anti-aliased edges at any
 * size and cached.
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

#ifndef TEMPLAR_UI_PAD_ART_H
#define TEMPLAR_UI_PAD_ART_H

#include "common/rect.h"
#include "ui/templar-ui.h"

namespace Templar {
namespace UI {

class Painter;

/** The parts of the drawing a callout can point at. */
enum PadArtSpot {
	kArtLT, kArtRT, kArtLB, kArtRB,
	kArtLStick, kArtRStick, kArtDpad,
	kArtDUp, kArtDDown, kArtDLeft, kArtDRight,
	kArtA, kArtB, kArtX, kArtY,
	kArtLSUp, kArtLSDown, kArtLSLeft, kArtLSRight,
	kArtBack, kArtStart,
	kArtSpotCount
};

/** The drawing's height for a width, both in pixels. */
int padArtHeight(int width);

/** Draws the controller in the style's shape with its top left at (x, y). */
void paintPadArt(Painter &p, PadStyle style, int x, int y, int width);
/** The face buttons on top, after any callout lines (same placement). */
void paintPadArtFaces(Painter &p, PadStyle style, int x, int y, int width);

/** Where a part sits on a drawing placed as in paintPadArt. */
Common::Point padArtSpot(PadStyle style, int spot, int x, int y, int width);

} // End of namespace UI
} // End of namespace Templar

#endif
