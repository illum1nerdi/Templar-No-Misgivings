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

#include "ultima/ultima8/gumps/cru_stat_gump.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/rendered_text.h"
#include "common/config-manager.h"
#include "ultima/ultima8/gfx/texture.h"


namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(CruStatGump)

CruStatGump::CruStatGump() : TranslucentGump() {

}

CruStatGump::CruStatGump(Shape *shape, int x)
	: TranslucentGump(x, 0, 5, 5, 0, FLAG_DONT_SAVE) {
	_shape = shape;
}

CruStatGump::~CruStatGump() {
}

void CruStatGump::InitGump(Gump *newparent, bool take_focus) {
	TranslucentGump::InitGump(newparent, take_focus);

	UpdateDimsFromShape();
}

void CruStatGump::paintStatNumbers(RenderSurface *surf, int cur, int max) {
	Common::String vs = ConfMan.get("templar_hud_nums"); const char *v = vs.c_str();
	if (!v || !*v || *v == '0')
		return;
		int fontno = ConfMan.hasKey("templar_hud_font") ? ConfMan.getInt("templar_hud_font") : 15;
	Font *font = FontManager::get_instance()->getGameFont(fontno, true);
	if (!font)
		return;
	Common::String s = (*v == '2') ? Common::String::format("%d", cur) : Common::String::format("%d/%d", cur, max);
	int32 w, h;
	font->getStringSize(s, w, h);
	unsigned int rem;
	RenderedText *t = font->renderText(s, rem);
	int x, y;
	// bar area: x 34..101, y 7..21
	if (*v == '3') { // right-aligned inside the bar
		x = 101 - w - 2;
	} else {
		x = 34 + (67 - w) / 2;
	}
	y = 7 + (14 - h) / 2;
	if (ConfMan.hasKey("templar_hud_yoff")) y += ConfMan.getInt("templar_hud_yoff");
	int g = ConfMan.hasKey("templar_hud_grey") ? ConfMan.getInt("templar_hud_grey") : -1;
	int sh = ConfMan.hasKey("templar_hud_shadow") ? ConfMan.getInt("templar_hud_shadow") : 0;
	t->drawBlended(surf, x + 1, y + 1, TEX32_PACK_RGBA(sh, sh, sh, 0xff));
	if (g >= 0)
		t->drawBlended(surf, x, y, TEX32_PACK_RGBA(g, g, g, 0xff));
	else
		t->draw(surf, x, y);
	delete t;
}

void CruStatGump::saveData(Common::WriteStream *ws) {
	TranslucentGump::saveData(ws);
}

bool CruStatGump::loadData(Common::ReadStream *rs, uint32 version) {
	return TranslucentGump::loadData(rs, version);
}

} // End of namespace Ultima8
} // End of namespace Ultima
