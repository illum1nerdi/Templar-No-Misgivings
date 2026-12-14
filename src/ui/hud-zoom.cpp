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
		return kHudZoomDefaultHalves;
	const int halves = parseHudZoom(ConfMan.get(key).c_str());
	return halves < 0 ? (int)kHudZoomDefaultHalves : halves;
}

static void setZoomSetting(const char *key, int halves) {
	char buf[16];
	formatHudZoom(CLIP<int>(halves, kHudZoomMinHalves, kHudZoomMaxHalves), buf, sizeof(buf));
	ConfMan.set(key, buf);
}

int hudZoomSetting() { return zoomSetting("hud_zoom"); }
void setHudZoomSetting(int halves) { setZoomSetting("hud_zoom", halves); }
int minimapZoomSetting() { return zoomSetting("minimap_zoom"); }
void setMinimapZoomSetting(int halves) { setZoomSetting("minimap_zoom", halves); }

static HudScale scaleFor(int zoomHalves) {
	int w = 640, h = 480;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (engine && engine->getDesktopGump()) {
		const Common::Rect32 d = engine->getDesktopGump()->getDims();
		w = d.width();
		h = d.height();
	} else {
		displayGameViewSize(w, h);
	}
	return hudScaleFor(displayReadableZoomHalves(), displayZoomHalves(), zoomHalves, w, h);
}

HudScale currentHudScale() { return scaleFor(hudZoomSetting()); }
HudScale currentMinimapScale() { return scaleFor(minimapZoomSetting()); }

Common::String hudScaleLabel(HudScale s) {
	// Screen pixels per HUD pixel, to two places at most.
	const int hundredths = (s.num * displayZoomHalves() * 100 + s.den) / (2 * s.den);
	Common::String v = Common::String::format("%d", hundredths / 100);
	if (hundredths % 100) {
		v += Common::String::format(".%02d", hundredths % 100);
		while (v.lastChar() == '0')
			v.deleteLastChar();
	}
	return v + "X";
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
