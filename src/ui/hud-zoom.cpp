/* Templar: No Misgivings
 *
 * The HUD's scale each frame: from the display (the HUD's 1x is the size
 * auto zoom picks), the zoom in use and the hud_zoom setting. See
 * src/game/hud-scale.h for the rules and gumps/gump.cpp for the drawing.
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

#include "ui/hud-zoom.h"
#include "platform/zoom.h"

#include "common/config-manager.h"

#include "ultima/ultima8/gumps/cru_status_gump.h"
#include "ultima/ultima8/gumps/gump.h"
#include "ultima/ultima8/ultima8.h"

namespace Templar {

using namespace Ultima::Ultima8;

static int zoomSetting(const char *key) {
	if (!ConfMan.hasKey(key))
		return kHudZoomDefaultQuarters;
	const int quarters = parseHudZoom(ConfMan.get(key).c_str());
	return quarters < 0 ? (int)kHudZoomDefaultQuarters : quarters;
}

static void setZoomSetting(const char *key, int quarters) {
	char buf[16];
	formatHudZoom(CLIP<int>(quarters, kHudZoomMinQuarters, kHudZoomMaxQuarters), buf, sizeof(buf));
	ConfMan.set(key, buf);
}

int hudZoomSetting() { return zoomSetting("hud_zoom"); }
void setHudZoomSetting(int quarters) { setZoomSetting("hud_zoom", quarters); }
int minimapZoomSetting() { return zoomSetting("minimap_zoom"); }
void setMinimapZoomSetting(int quarters) { setZoomSetting("minimap_zoom", quarters); }

static HudScale scaleFor(int zoomQuarters) {
	int w = 640, h = 480;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (engine && engine->getDesktopGump()) {
		const Common::Rect32 d = engine->getDesktopGump()->getDims();
		w = d.width();
		h = d.height();
	} else {
		displayGameViewSize(w, h);
	}
	return hudScaleFor(displayOriginalScale16(), displayZoomScale16(), zoomQuarters, w, h);
}

HudScale currentHudScale() { return scaleFor(hudZoomSetting()); }
HudScale currentMinimapScale() { return scaleFor(minimapZoomSetting()); }

Common::String hudScaleLabel(HudScale s) {
	// Screen pixels per HUD pixel, to two places at most.
	return scaleLabel((int)((long)s.num * displayZoomScale16() / s.den)) + "X";
}

void hudFrame() {
	const HudScale s = currentHudScale();
	Gump::_templarHudNum = s.num;
	Gump::_templarHudDen = s.den;
	const HudScale m = currentMinimapScale();
	Gump::_templarMapNum = m.num;
	Gump::_templarMapDen = m.den;
	// The status bar anchors itself while painting; do it now so it's
	// already in place when it's scaled this frame.
	if (CruStatusGump *status = CruStatusGump::get_instance())
		status->templarAnchor();
}

} // End of namespace Templar
