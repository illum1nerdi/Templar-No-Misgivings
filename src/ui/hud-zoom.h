/* Templar: No Misgivings
 *
 * The HUD zoom setting and the engine hook that applies the HUD's scale.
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

#ifndef TEMPLAR_UI_HUD_ZOOM_H
#define TEMPLAR_UI_HUD_ZOOM_H

#include "game/hud-scale.h"
#include "common/str.h"

namespace Templar {

/** The hud_zoom setting in quarters (2 = 0.5x, 3 = 0.75x ... 12 = 3x; default 4 = 1x). */
int hudZoomSetting();
void setHudZoomSetting(int quarters);
/** The minimap_zoom setting: the minimap's own scale, same steps and rules as the HUD's. */
int minimapZoomSetting();
void setMinimapZoomSetting(int quarters);

/** The HUD's scale right now (HUD pixels to game pixels). */
HudScale currentHudScale();
HudScale currentMinimapScale();
/** How many screen pixels one HUD pixel covers, for the menus ("1.5X"). */
Common::String hudScaleLabel(HudScale s);

/** Called once a frame before painting: applies the HUD's scale. */
void hudFrame();

} // End of namespace Templar

#endif
