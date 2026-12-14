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
#ifdef TEMPLAR
#include "common/config-manager.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/fonts/rendered_text.h"
#include "ultima/ultima8/gfx/texture.h"
#endif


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

#ifdef TEMPLAR
// The ammo counter's digits (game font 15), drawn in the light grey of the
// box border with a 1 px black shadow.
static const int METER_FONT = 15;
static const int METER_GREY = 174;

void CruStatGump::setExtraWidth(int extra) {
	_extraWidth = MAX(extra, 0);
	UpdateDimsFromShape();
	_dims.setWidth(_dims.width() + _extraWidth);
}

void CruStatGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	if (!_shape || _extraWidth <= 0) {
		TranslucentGump::PaintThis(surf, lerp_factor, scaled);
		return;
	}
	// The left part up to SPLIT, then columns [SPLIT - TILE, SPLIT) (plain
	// border above and below the bar) repeated, then the right part shifted
	// by _extraWidth. Each pixel is drawn once, as a copy.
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

void CruStatGump::paintMeterNumbers(RenderSurface *surf, int cur, int max) {
	Font *font = FontManager::get_instance()->getGameFont(METER_FONT, true);
	if (!font)
		return;
	const Common::String s = Common::String::format("%d/%d", MAX(cur, 0), max);
	int32 w, h;
	font->getStringSize(s, w, h);
	unsigned int remaining;
	RenderedText *text = font->renderText(s, remaining);
	const int x = 34 + (barRight() - 34 - w) / 2;
	const int y = 7 + (14 - h) / 2;
	text->drawBlended(surf, x + 1, y + 1, TEX32_PACK_RGBA(0, 0, 0, 0xff));
	text->drawBlended(surf, x, y, TEX32_PACK_RGBA(METER_GREY, METER_GREY, METER_GREY, 0xff));
	delete text;
}
#endif

void CruStatGump::saveData(Common::WriteStream *ws) {
	TranslucentGump::saveData(ws);
}

bool CruStatGump::loadData(Common::ReadStream *rs, uint32 version) {
	return TranslucentGump::loadData(rs, version);
}

} // End of namespace Ultima8
} // End of namespace Ultima
