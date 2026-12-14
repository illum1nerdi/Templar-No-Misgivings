/* Templar: No Misgivings
 *
 * Stance icon: the Silencer's movement state (walk, run, tactical, crouch)
 * as a grey outline of his own sprite, built at runtime from the game's
 * SHAPES (nothing from the game is stored in the repo).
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

#ifndef TEMPLAR_GAME_STANCE_ICON_H
#define TEMPLAR_GAME_STANCE_ICON_H

#include <vector>

namespace Templar {

enum Stance {
	kStanceWalk,
	kStanceRun,
	kStanceTactical,
	kStanceCrouch,
	kStanceCount
};

/** Pixel kinds of a built icon. */
enum {
	kIconNone = 0,
	kIconShadow = 1, //!< 1 px black drop shadow (down and right)
	kIconFill = 2,   //!< the sprite's inside, grey
	kIconBorder = 3  //!< the sprite's edge (1 or 2 px), white
};

struct StanceIcon {
	int w = 0, h = 0;
	std::vector<unsigned char> px; //!< w * h kinds, row by row
	unsigned char at(int x, int y) const { return px[y * w + x]; }
};

/**
 * Scale a sprite's coverage mask (w x h, non-zero = opaque) by num/den
 * (num <= den): each output pixel is on when at least half the source area
 * it covers is opaque. The result is a hard-edged silhouette at the new
 * size, so the outline drawn after it stays exactly one pixel wide.
 */
std::vector<unsigned char> scaleMask(const std::vector<unsigned char> &mask, int w, int h, int num, int den,
                                     int &outW, int &outH);

/** Fill gaps inside a silhouette that the outside can't reach (4-connected). */
void fillHoles(std::vector<unsigned char> &mask, int w, int h);

/**
 * The icon for a mask already at its final size: the silhouette's own edge
 * pixels (within border pixels of the outside, 8-neighbour) are the outline,
 * the rest of it the fill, then a one pixel shadow down and to the right.
 * One pixel bigger than the mask on the right and bottom.
 */
StanceIcon outlineIcon(const std::vector<unsigned char> &mask, int w, int h, int border = 1);

/** Scale2x / Scale3x (AdvMAME) on the icon's pixel kinds: copies, never blends. */
StanceIcon scale2x(const StanceIcon &in);
StanceIcon scale3x(const StanceIcon &in);

/** An ARGB8888 image (alpha in the top byte). */
struct ArgbImage {
	int w = 0, h = 0;
	std::vector<unsigned int> px;
};

/** The icon's kinds as colours: shadow black, fill grey, border white. */
ArgbImage iconColours(const StanceIcon &icon, unsigned int fill, unsigned int border);

/**
 * Area-average resample to outW x outH (each output pixel the average of
 * the source area it covers, with premultiplied alpha). For shrinking a
 * Scale3x/4x icon to a fractional size: square pixels, smooth edges.
 */
ArgbImage areaResample(const ArgbImage &in, int outW, int outH);

/**
 * The icon smoothed for drawing at scale s (output pixels per icon pixel,
 * above 1): Scale3x (Scale2x twice past 3x, and so on) up to at least s,
 * then shrunk to round(w * s) x round(h * s) by area averaging.
 */
ArgbImage smoothIcon(const StanceIcon &icon, double s, unsigned int fill, unsigned int border);

/**
 * Tidy a silhouette before it is smoothed: drop lone pixels and one pixel
 * spurs (on, with at most one of its four neighbours on), then fill one
 * pixel notches (off, with three or four neighbours on). One pass, so thin
 * lines (a gun barrel) only lose their tip pixel.
 */
void cleanSpecks(std::vector<unsigned char> &mask, int w, int h);

/**
 * The silhouette smoothed at full size and drawn at its final one (Illuminerdi's
 * pick): Scale2x then Scale3x on the whole mask (6x), outline and shadow
 * drawn at that resolution, then shrunk by area averaging. s is output
 * pixels per mask pixel; edge and shadow are in output pixels. The image is
 * round(w * s + shadow) by round(h * s + shadow).
 */
ArgbImage smoothMask(const std::vector<unsigned char> &mask, int w, int h, double s, double edge, double shadow,
                     unsigned int fill, unsigned int border);

// ---------------------------------------------------------------------------
// Stance art: Illuminerdi's silhouettes (data/stance-art, cut by scripts/stance_art.py)
// ---------------------------------------------------------------------------

/** One figure of the art: w x h, run lengths alternating off/on from off. */
struct StanceArt {
	int w, h;
	const unsigned char *runs;
	unsigned int bytes;
};

/** Height of the walk figure in the art; every stance is scaled by the same factor. */
int stanceArtWalkHeight();

/** The figure's shape at full size (w x h, 1 = on). */
std::vector<unsigned char> stanceArtMask(Stance s, int &w, int &h);

/**
 * Distance (in pixels, 3-4 chamfer) from each pixel to the nearest pixel
 * where target is non-zero (0 on those pixels).
 */
std::vector<float> chamferDistance(const std::vector<unsigned char> &target, int w, int h);

/** The image cut to its visible pixels (alpha above zero). */
ArgbImage trimImage(const ArgbImage &in);

/**
 * The figure drawn with hard pixels at k times the art's size: fill inside
 * (holes filled), then a ring pixels wide edge around the outside
 * (8-neighbour). Cut to its visible pixels.
 */
ArgbImage stanceArtCrisp(Stance s, double k, int ring, unsigned int fill, unsigned int edge);

/**
 * The figure smoothed at k times the art's size: the edge is drawn at full
 * size, inner output pixels inside the outline and outer outside it, the
 * inside fill (gaps inside the figure, such as the visor, in hole), then
 * shrunk by area averaging. Cut to its visible pixels.
 */
ArgbImage stanceArtSmooth(Stance s, double k, double inner, double outer, unsigned int fill, unsigned int edge,
                          unsigned int hole);

} // End of namespace Templar

#endif
