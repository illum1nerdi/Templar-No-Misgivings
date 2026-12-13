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
#include "common/debug.h"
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

void CruStatGump::setExtraWidth(int extra) {
	_extraWidth = extra;
	UpdateDimsFromShape();
	_dims.setWidth(_dims.width() + extra);
}

void CruStatGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	if (!_shape)
		return;
	if (_extraWidth <= 0) {
		TranslucentGump::PaintThis(surf, lerp_factor, scaled);
		return;
	}
	// Left part up to SPLIT, then columns [SPLIT-TILE, SPLIT) repeated, then the
	// right part shifted by _extraWidth. Every pixel is a copy, never scaled.
	static const int SPLIT = 70, TILE = 4;
	const Common::Rect32 old = surf->getClippingRect();
	const int32 w = _dims.width();
	auto piece = [&](int32 dx, int32 from, int32 to) {
		Common::Rect32 r(from, old.top, to, old.bottom);
		r.clip(old);
		if (r.isEmpty())
			return;
		surf->setClippingRect(r);
		surf->PaintTranslucent(_shape, _frameNum, dx, 0);
	};
	piece(0, old.left, SPLIT);
	for (int k = 1; (k - 1) * TILE < _extraWidth; k++)
		piece(k * TILE, SPLIT + (k - 1) * TILE, MIN(SPLIT + k * TILE, SPLIT + _extraWidth));
	piece(_extraWidth, SPLIT + _extraWidth, w);
	surf->setClippingRect(old);
}

void CruStatGump::paintStatNumbers(RenderSurface *surf, int cur, int max) {
	Common::String vs = ConfMan.get("templar_hud_nums"); const char *v = vs.c_str();
	if (!v || !*v || *v == '0')
		return;
		int fontno = ConfMan.hasKey("templar_hud_font") ? ConfMan.getInt("templar_hud_font") : 15;
	Font *font = FontManager::get_instance()->getGameFont(fontno, true);
	if (!font)
		return;
	Common::String s;
	if (*v == '2')
		s = Common::String::format("%d", cur);
	else if (*v == '4') { // thousands with k when max >= 10000
		if (max >= 10000)
			s = Common::String::format("%d.%dk/%dk", cur / 1000, (cur % 1000) / 100, max / 1000);
		else
			s = Common::String::format("%d/%d", cur, max);
	} else
		s = Common::String::format("%d/%d", cur, max);
	int tight = ConfMan.hasKey("templar_hud_tight") ? ConfMan.getInt("templar_hud_tight") : 0;
	// measure per glyph so spacing can be tightened
	int32 total = 0, h = 0;
	Common::Array<int32> adv;
	for (uint i = 0; i < s.size(); i++) {
		int32 cw, chh;
		font->getStringSize(Common::String(s[i]), cw, chh);
		adv.push_back(cw - tight);
		total += cw - tight;
		h = MAX(h, chh);
	}
	total += tight;
	debug("HUDNUM '%s' width %d (bar 67)", s.c_str(), total);
	int x = (*v == '3') ? barRight() - total - 2 : 34 + (barRight() - 34 - total) / 2;
	int y = 7 + (14 - h) / 2;
	if (ConfMan.hasKey("templar_hud_yoff")) y += ConfMan.getInt("templar_hud_yoff");
	int g = ConfMan.hasKey("templar_hud_grey") ? ConfMan.getInt("templar_hud_grey") : -1;
	int sh = ConfMan.hasKey("templar_hud_shadow") ? ConfMan.getInt("templar_hud_shadow") : 0;
	for (int pass = 0; pass < 2; pass++) {
		int cx = x;
		for (uint i = 0; i < s.size(); i++) {
			unsigned int rem;
			RenderedText *t = font->renderText(Common::String(s[i]), rem);
			if (pass == 0)
				t->drawBlended(surf, cx + 1, y + 1, TEX32_PACK_RGBA(sh, sh, sh, 0xff));
			else if (g >= 0)
				t->drawBlended(surf, cx, y, TEX32_PACK_RGBA(g, g, g, 0xff));
			else
				t->draw(surf, cx, y);
			delete t;
			cx += adv[i];
		}
	}
}

void CruStatGump::saveData(Common::WriteStream *ws) {
	TranslucentGump::saveData(ws);
}

bool CruStatGump::loadData(Common::ReadStream *rs, uint32 version) {
	return TranslucentGump::loadData(rs, version);
}

} // End of namespace Ultima8
} // End of namespace Ultima
