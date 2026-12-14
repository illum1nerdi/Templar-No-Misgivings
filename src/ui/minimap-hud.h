/* Templar: No Misgivings
 *
 * The helmet HUD minimap (see minimap-hud.cpp) and its settings.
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

#ifndef TEMPLAR_UI_MINIMAP_HUD_H
#define TEMPLAR_UI_MINIMAP_HUD_H

namespace Common {
class ReadStream;
class WriteStream;
}

namespace Templar {

enum MinimapCorner { kMinimapTopLeft, kMinimapTopRight, kMinimapBottomLeft, kMinimapBottomRight };

/**
 * templar.ini: minimap (true/false), minimap_corner (top_left, top_right,
 * bottom_left, bottom_right), minimap_size (small, medium, large),
 * minimap_opacity (20-100 percent), minimap_blips (true/false),
 * minimap_fog (true/false).
 */
struct MinimapSettings {
	bool on;
	int corner;  // MinimapCorner
	int size;    // 0 small, 1 medium, 2 large
	int opacity; // percent
	bool blips;  // show the people around him
	bool fog;    // only show what he has seen
};

MinimapSettings minimapSettings();
const char *minimapCornerKey(int corner);
const char *minimapSizeKey(int size);

/** Show or hide the minimap (the map key and controller action). */
void toggleMinimap();

/**
 * Fog of war: what he has seen of each map is kept with the save game
 * (member kFogSaveMember; older saves start with nothing seen).
 */
extern const char *const kFogSaveMember;
void fogReset();
void fogSave(Common::WriteStream *ws);
void fogLoad(Common::ReadStream *rs);

/** Called every frame before painting: creates, places or removes the map. */
void minimapFrame();
/** HUD y just under the minimap when it is on in the top left, else -1. */
int minimapBottomHud();

} // End of namespace Templar

#endif
