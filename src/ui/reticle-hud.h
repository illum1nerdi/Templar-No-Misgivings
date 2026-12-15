/* Templar: No Misgivings
 *
 * Draws the accuracy reticle (game/reticle-art.h) where the engine would
 * have drawn the reticle sprite: smoothed at the screen's own resolution
 * through the platform layer while nothing covers the game, or into the
 * game picture at game resolution while a menu or dialog is open.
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

#ifndef TEMPLAR_UI_RETICLE_HUD_H
#define TEMPLAR_UI_RETICLE_HUD_H

namespace Ultima {
namespace Ultima8 {
class RenderSurface;
}
}

namespace Templar {

/**
 * Draw the accuracy reticle centred on (cx, cy), in pixels of surf's own
 * coordinates (as passed to its Paint calls), at sizePct percent.
 */
void reticlePaint(Ultima::Ultima8::RenderSurface *surf, double cx, double cy, double sizePct);

} // namespace Templar

#endif
