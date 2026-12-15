/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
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
 *
 */

#include "ultima/ultima8/gumps/cru_health_gump.h"

#include "ultima/ultima8/gfx/palette.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

#ifdef TEMPLAR
#include "common/config-manager.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/fonts/rendered_text.h"
#include "ultima/ultima8/gfx/texture.h"
#include "game/loadout.h"
#include "game/pad-controls.h"
#include "ui/templar-ui.h"
#endif

namespace Ultima {
namespace Ultima8 {

static const uint HEALTH_BAR_COLOR = 65;

DEFINE_RUNTIME_CLASSTYPE_CODE(CruHealthGump)

CruHealthGump::CruHealthGump() : CruStatGump() {

}

CruHealthGump::CruHealthGump(Shape *shape, int x)
	: CruStatGump(shape, x) {
	_frameNum = 2;
}

CruHealthGump::~CruHealthGump() {
}

void CruHealthGump::InitGump(Gump *newparent, bool take_focus) {
	CruStatGump::InitGump(newparent, take_focus);
}

void CruHealthGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	CruStatGump::PaintThis(surf, lerp_factor, scaled);

	const Actor *a = getControlledActor();
	int current_hp = a ? a->getHP() : 0;
	int max_hp = a ? a->getMaxHP() : 1;
#ifdef TEMPLAR
	const int barw = barRight() - 34;
#else
	const int barw = 67;
#endif
	// max width = 67 (wider with the meter numbers)
#ifdef TEMPLAR
	// Templar: the original (11b0:0192) fills x 34 to 34 + hp * 66 / max
	// inclusive, and only while hp is nonzero: one pixel more than ScummVM's
	// hp * 67 / max below full health.
	int width = max_hp ? (current_hp ? (current_hp * (barw - 1)) / max_hp + 1 : 0) : barw;
#else
	int width = max_hp ? ((current_hp * barw) / max_hp) : barw;
#endif

	const Palette *gamepal = PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game);
	if (!gamepal)
		return;

	Common::Rect32 rect(34, 7, 34 + width, 21);
	surf->fillRect(rect, gamepal->_native[HEALTH_BAR_COLOR]);
#ifdef TEMPLAR
	if (_extraWidth > 0)
		paintMeterNumbers(surf, current_hp, max_hp);
	// The medikits he carries, on the heart (hud_medikit_count, Illuminerdi).
	if (a && ConfMan.getBool("hud_medikit_count"))
		paintMedikitCount(surf, Templar::medikitCount());
	// With a controller in use, the button that uses a medikit, at the same
	// spot as the item box's Use item button. Read each frame, so it follows
	// remapping.
	if (Templar::g_lastInputWasPad && a) {
		const int input = Templar::padBinding(Templar::kPadMedikit);
		if (input != Templar::kPadInputNone)
			Templar::paintInputGlyph(surf, -3, -3, input); // 3 px up and left of the box corner (Illuminerdi)
	}
#endif
}

#ifdef TEMPLAR
// The middle of the heart in the box's left part, in gump pixels (frame 2 of
// the box shape; the heart is 13x11 at x 11-23, y 4-14, so this sits the
// digits on its fuller top half).
static const int HEART_CX = 17, HEART_CY = 13;

void CruHealthGump::paintMedikitCount(RenderSurface *surf, int count) {
	Font *font = FontManager::get_instance()->getGameFont(15, true);
	if (!font)
		return;
	const Common::String s = Common::String::format("%d", MAX(count, 0));
	int32 w, h;
	font->getStringSize(s, w, h);
	unsigned int remaining;
	RenderedText *text = font->renderText(s, remaining);
	const int x = HEART_CX - w / 2;
	const int y = HEART_CY - h / 2;
	// A 1 px black outline all round, so the digits read on the red heart.
	const uint32 black = TEX32_PACK_RGBA(0, 0, 0, 0xff);
	for (int dy = -1; dy <= 1; dy++)
		for (int dx = -1; dx <= 1; dx++)
			if (dx || dy)
				text->drawBlended(surf, x + dx, y + dy, black);
	text->drawBlended(surf, x, y, TEX32_PACK_RGBA(0xff, 0xff, 0xff, 0xff));
	delete text;
}
#endif

void CruHealthGump::saveData(Common::WriteStream *ws) {
	CruStatGump::saveData(ws);
}

bool CruHealthGump::loadData(Common::ReadStream *rs, uint32 version) {
	return CruStatGump::loadData(rs, version);
}

} // End of namespace Ultima8
} // End of namespace Ultima
