/* Templar: No Misgivings
 *
 * D-pad quick items (see quick-items.h) and their HUD element: the four
 * slots in a cross at the bottom right, above the status bar, with the
 * items drawn at half size.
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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "game/quick-items.h"
#include "game/loadout.h"
#include "game/templar-search.h"
#include "ui/templar-ui.h"
#include "ui/ui-draw.h"
#include "ui/minimap-hud.h"
#include "common/config-manager.h"

#include "common/events.h"
#include "common/stream.h"
#include "common/system.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gumps/cru_status_gump.h"
#include "ultima/ultima8/gumps/desktop_gump.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

namespace Templar {

using namespace Ultima::Ultima8;

static uint16 g_slots[kQuickSlotCount];

const char *const kQuickSaveMember = "TPLQUICK";
static const uint32 kQuickVersion = 1;

int quickSlotForInput(int input) {
	switch (input) {
	case Common::JOYSTICK_BUTTON_DPAD_UP: return kQuickUp;
	case Common::JOYSTICK_BUTTON_DPAD_RIGHT: return kQuickRight;
	case Common::JOYSTICK_BUTTON_DPAD_DOWN: return kQuickDown;
	case Common::JOYSTICK_BUTTON_DPAD_LEFT: return kQuickLeft;
	default: return -1;
	}
}

const char *quickSlotName(int slot) {
	static const char *const kNames[kQuickSlotCount] = { "D-PAD UP", "D-PAD RIGHT", "D-PAD DOWN", "D-PAD LEFT" };
	return slot >= 0 && slot < kQuickSlotCount ? kNames[slot] : "";
}

uint16 quickSlotShape(int slot) {
	return slot >= 0 && slot < kQuickSlotCount ? g_slots[slot] : 0;
}

void quickSetSlot(int slot, uint16 shape) {
	if (slot < 0 || slot >= kQuickSlotCount)
		return;
	if (shape)
		for (uint16 &s : g_slots)
			if (s == shape)
				s = 0;
	g_slots[slot] = shape;
	logEvent("quick slot %s shape 0x%X", quickSlotName(slot), shape);
}

// The brackets round a D-pad selection show for this long after it (Illuminerdi).
static const uint32 kSelectShowMs = 2000;
static int g_selectedSlot = -1;
static uint32 g_selectedAt = 0;

bool quickSelect(int slot) {
	const uint16 shape = quickSlotShape(slot);
	MainActor *av = getMainActor();
	if (!shape || !av || av != getControlledActor())
		return false;
	Item *it = av->getFirstItemWithShape(shape, true);
	if (!it)
		return false;
	av->setActiveInvItem(it->getObjId());
	g_selectedSlot = slot;
	g_selectedAt = g_system->getMillis();
	logEvent("quick select %s shape 0x%X", quickSlotName(slot), shape);
	return true;
}

void quickReset() {
	for (uint16 &s : g_slots)
		s = 0;
}

void quickSave(Common::WriteStream *ws) {
	ws->writeUint32LE(kQuickVersion);
	for (uint16 s : g_slots)
		ws->writeUint16LE(s);
}

void quickLoad(Common::ReadStream *rs) {
	quickReset();
	if (!rs)
		return; // an older save: no quick items
	if (rs->readUint32LE() < 1 || rs->eos())
		return;
	for (uint16 &s : g_slots)
		s = rs->readUint16LE();
	if (rs->eos() || rs->err())
		quickReset();
}

// ---------------------------------------------------------------------------
// The HUD element
// ---------------------------------------------------------------------------

namespace {

const int kCellW = 26, kCellH = 18, kGap = 1;
const int kHudW = 3 * kCellW + 2 * kGap, kHudH = 3 * kCellH + 2 * kGap;
const int kMargin = 4;
// Gap between the minimap's bottom and the cross, and the screen's left edge.
const int kUnderMapGap = 6, kLeftEdge = 6;

/** quick_items_style: border (default, 1 px black round each icon) or shadow. */
bool shadowStyle() {
	return ConfMan.hasKey("quick_items_style") && ConfMan.get("quick_items_style") == "shadow";
}

class TemplarQuickItemsGump : public Gump {
public:
	ENABLE_RUNTIME_CLASSTYPE()

	TemplarQuickItemsGump()
		: Gump(0, 0, kHudW, kHudH, 0, FLAG_DONT_SAVE, LAYER_ABOVE_NORMAL) {}

	bool PointOnGump(int mx, int my) override { return false; }
	bool isTemplarHud() const override { return true; }
	uint16 TraceObjId(int32 mx, int32 my) override { return 0; }

	void place() {
		// Under the minimap when it is in the top left, at the HUD's left edge.
		const int mapBottom = minimapBottomHud();
		if (mapBottom >= 0) {
			setRelativePosition(TOP_LEFT, kLeftEdge, mapBottom + kUnderMapGap);
			return;
		}
		int gap = kMargin;
		if (CruStatusGump *status = CruStatusGump::get_instance())
			gap += status->boxesHeight() + 4; // the bar itself: the stance icon sits at the left
		setRelativePosition(BOTTOM_RIGHT, -kMargin, -gap);
	}

	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;
};

DEFINE_RUNTIME_CLASSTYPE_CODE(TemplarQuickItemsGump)

bool anyBound() {
	for (uint16 s : g_slots)
		if (s)
			return true;
	return false;
}

bool crossShown() {
	MainActor *av = getMainActor();
	CruStatusGump *status = CruStatusGump::get_instance();
	if (!av || av->isDead() || !status || status->IsHidden() || av != getControlledActor())
		return false;
	return g_lastInputWasPad || anyBound();
}

void TemplarQuickItemsGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	MainActor *av = getMainActor();
	if (!crossShown())
		return;
	// Painter mixes origin-relative and absolute drawing: draw from 0,0.
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	surf->SetOrigin(0, 0);
	UI::Painter p(surf);
	static const Common::Point kCell[kQuickSlotCount] = {
		Common::Point(1, 0), Common::Point(2, 1), Common::Point(1, 2), Common::Point(0, 1)
	};
	const Item *active = getItem(av->getActiveInvItem());
	// Floating icons, no boxes: each with a 1 px black border, or a drop
	// shadow (quick_items_style, switchable in the debug menu).
	const bool shadow = shadowStyle();
	for (int s = 0; s < kQuickSlotCount; s++) {
		const int x = ox + kCell[s].x * (kCellW + kGap), y = oy + kCell[s].y * (kCellH + kGap);
		const Common::Rect r(x, y, x + kCellW, y + kCellH);
		const uint16 shape = g_slots[s];
		if (!shape)
			continue;
		const Item *it = av->getFirstItemWithShape(shape, true);
		uint16 gs, gf;
		if (itemIcon(shape, gs, gf)) {
			Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
			const Common::Point sz = UI::Painter::shapeSize(sh, gf);
			const int ix = x + (kCellW - (sz.x + 1) / 2) / 2, iy = y + (kCellH - (sz.y + 1) / 2) / 2;
			if (shadow) {
				p.shapeHalfTint(sh, gf, ix + 1, iy + 1, UI::rgba(0, 0, 0, 170));
				p.shapeHalfTint(sh, gf, ix + 2, iy + 2, UI::rgba(0, 0, 0, 90));
			} else {
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++)
						if (dx || dy)
							p.shapeHalfTint(sh, gf, ix + dx, iy + dy, UI::rgba(0, 0, 0, 255));
			}
			p.shapeHalf(sh, gf, ix, iy);
			// Not carried (used up): greyed out.
			if (!it)
				p.shapeHalfTint(sh, gf, ix, iy, UI::rgba(0, 0, 0, 150));
		}
		// No stack counts here (Illuminerdi): the icons alone.
		if (it && active && it->getShape() == active->getShape() && s == g_selectedSlot &&
		    g_system->getMillis() - g_selectedAt < kSelectShowMs)
			p.brackets(Common::Rect(r.left - 1, r.top - 1, r.right + 1, r.bottom + 1), UI::kColRedBright, 4);
	}
	// The D-pad in the middle.
	p.glyph(UI::kGlyphDpad, ox + kCellW + kGap + (kCellW - 13) / 2, oy + kCellH + kGap + (kCellH - 13) / 2);
	surf->SetOrigin(ox, oy);
}

} // End of anonymous namespace

int quickItemsUnderMapHeight() {
	return crossShown() && minimapBottomHud() >= 0 ? kUnderMapGap + kHudH : 0;
}

void quickItemsFrame() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || GAME_IS_U8)
		return;
	Gump *desktop = engine->getDesktopGump();
	if (!desktop)
		return;
	TemplarQuickItemsGump *g = dynamic_cast<TemplarQuickItemsGump *>(desktop->FindGump<TemplarQuickItemsGump>());
	if (!CruStatusGump::get_instance()) {
		if (g)
			g->Close();
		return;
	}
	if (!g) {
		g = new TemplarQuickItemsGump();
		g->InitGump(nullptr, false);
	}
	g->place();
}

} // End of namespace Templar
