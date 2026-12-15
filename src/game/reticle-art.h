/* Templar: No Misgivings
 *
 * The accuracy reticle's look, drawn from shapes instead of the original's
 * sprite frames so it scales smoothly to any size: an outer ring, an inner
 * ring and four ticks across the outer ring (the original reticle's layout),
 * in the Silencer's red, shaded light at the top left and dark at the bottom
 * right, each stroke rounded like a tube, with a thin dark rim. The layout
 * grows with the size; the lines keep their width (Illuminerdi), so a bigger
 * reticle is wider, not heavier. Antialiased from exact distances, no engine code, so
 * tests/combat can check it.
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

#ifndef TEMPLAR_GAME_RETICLE_ART_H
#define TEMPLAR_GAME_RETICLE_ART_H

#include <stdint.h>
#include <vector>

namespace Templar {

/** The reticle at 100%: as wide as the original's locked-on frame (24 game px). */
const double kReticleBaseWidth = 24.0;

struct ReticleImage {
	std::vector<uint32_t> px; // ARGB, alpha 0 = clear
	int w = 0, h = 0;
	double cx = 0, cy = 0;    // the reticle's centre in image pixels
};

/**
 * Draws the reticle at sizePct percent of the original's locked-on size,
 * scale image pixels per game pixel, its centre fracX/fracY (0..1) into its
 * pixel, in an image just big enough to hold it.
 */
void drawReticle(ReticleImage &img, double sizePct, double scale, double fracX = 0.5, double fracY = 0.5);

/** Half the width of the image drawReticle makes, in game pixels (for placing it). */
double reticleHalfExtent(double sizePct, double scale);

} // namespace Templar

#endif
