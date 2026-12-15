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

#include "ultima/ultima8/gumps/cru_pickup_gump.h"
#ifdef TEMPLAR
#include "game/keycard-art.h"
#include "game/loadout.h"
#endif

#include "ultima/ultima8/gumps/translucent_gump.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"
#ifdef TEMPLAR
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#endif

namespace Ultima {
namespace Ultima8 {

static const int PICKUP_GUMP_SHAPE = 2;
static const int COUNT_TEXT_FONT = 12;
static const int ITEM_TEXT_FONT = 13;
static const int ITEM_AREA_WIDTH = 60;

// A high "random" index so we can always find this..
static const int COUNT_TEXT_INDEX = 0x100;
#ifdef TEMPLAR
static const int NAME_TEXT_INDEX = 0x101;
static const int ITEM_PICTURE_INDEX = 0x102;
// Templar: the picture and the name are centred as one group, this far
// apart if the box has room (Illuminerdi, 2026-12-15), down to MIN_GAP.
static const int PICTURE_NAME_GAP = 10;
static const int MIN_GAP = 4;
static const int MIN_PADDING = 4;
#endif

DEFINE_RUNTIME_CLASSTYPE_CODE(CruPickupGump)
CruPickupGump::CruPickupGump() : Gump(), _startFrame(0), _itemShapeNo(0), _q(0),
	_gumpShapeNo(0), _gumpFrameNo(0), _showCount(false) {
}

CruPickupGump::CruPickupGump(const Item *item, int y, bool showCount) : Gump(0, y, 5, 5, 0),
	_startFrame(0), _showCount(showCount) {
	const WeaponInfo *weaponInfo = item->getShapeInfo()->_weaponInfo;
	if (weaponInfo) {
		_itemShapeNo = item->getShape();
		if (item->getShapeInfo()->_family == ShapeInfo::SF_CRUAMMO)
			_q = 1;
		else
			_q = item->getQuality();
		_itemName = weaponInfo->_name;
		_gumpShapeNo = weaponInfo->_displayGumpShape;
		_gumpFrameNo = weaponInfo->_displayGumpFrame;
		// Special case for keycard - display depends on the card type
		if (_itemShapeNo == 0x111)
		{
			_gumpFrameNo += item->getFrame();
#ifdef TEMPLAR
			// Templar: the original card picture, named with the letter of
			// its door ID: "KEYCARD F" (Illuminerdi, 2026-12-15).
			if (Templar::keycardLettersEnabled())
				_itemName += Common::String::format(" %c", Templar::keycardLetter(item->getQuality() & 0xff));
#endif
		}
	} else {
		_itemShapeNo = 0;
		_q = 0;
		_gumpShapeNo = 0;
		_gumpFrameNo = 0;
	}
}

void CruPickupGump::InitGump(Gump *newparent, bool take_focus) {
	Gump::InitGump(newparent, take_focus);

	if (!_itemShapeNo)
		return;

	_startFrame = Kernel::get_instance()->getFrameNum();

	// Get the shapes we will need..
	GumpShapeArchive *gumpshapes = GameData::get_instance()->getGumps();
	if (!gumpshapes) {
		warning("failed to init stat gump: no gump shape archive");
		return;
	}

	const Shape *background = gumpshapes->getShape(PICKUP_GUMP_SHAPE);
	if (!background || !background->getFrame(0)) {
		warning("failed to init stat gump: no pickup background shape");
		return;
	}
	const ShapeFrame *bgframe = background->getFrame(0);

	Shape* itemshape = gumpshapes->getShape(_gumpShapeNo);
	if (!itemshape || !itemshape->getFrame(_gumpFrameNo)) {
		warning("failed to init stat gump: no item shape");
		return;
	}

	// Paint a semi-transparent background
	const FrameID bfgrameid(GameData::GUMPS, PICKUP_GUMP_SHAPE, 0);
#ifdef TEMPLAR
	// Templar: as in the original (1188:049c), the box is the name's width
	// plus 15, rounded down to whole 28-pixel pieces, plus two pieces (the
	// item area). ScummVM always drew 5 pieces.
	int pieces = 5;
	if (Font *font = FontManager::get_instance()->getGameFont(ITEM_TEXT_FONT, true)) {
		int32 tw = 0, th = 0;
		font->getStringSize(_itemName, tw, th);
		const int piece = bgframe->_width > 0 ? bgframe->_width : 28;
		pieces = (tw + 15) / piece + 2;
	}
#else
	// TODO: The game uses a variable number of these depending on the text length
	// For now 5 is ok.
	const int pieces = 5;
#endif
	for (int i = 0; i < pieces; i++) {
		Gump *gump = new TranslucentGump(i * bgframe->_width, 0, bgframe->_width, bgframe->_height);
		gump->SetShape(bfgrameid, false);
		gump->InitGump(this, false);
	}
	_dims.setWidth(bgframe->_width * pieces);
	_dims.setHeight(bgframe->_height);

	// Paint the item name text
	TextWidget *text = new TextWidget(ITEM_AREA_WIDTH, bgframe->_height / 2 - 5, _itemName, true, ITEM_TEXT_FONT);
	text->InitGump(this, false);
#ifdef TEMPLAR
	text->SetIndex(NAME_TEXT_INDEX);
#endif

	// Paint the count if needed
	addCountText();

	// Paint the item in the mid-left item area.
	const ShapeFrame *itemframe = itemshape->getFrame(_gumpFrameNo);
	Gump *itemgump = new Gump(0, _dims.height() / 2 - itemframe->_height / 2, itemframe->_width, itemframe->_height, 0, 0, LAYER_ABOVE_NORMAL);
	itemgump->SetShape(itemshape, _gumpFrameNo);
	itemgump->InitGump(this, false);
	itemgump->UpdateDimsFromShape();
	itemgump->Move(ITEM_AREA_WIDTH / 2 - itemframe->_width / 2, _dims.height() / 2 - itemframe->_height / 2);
#ifdef TEMPLAR
	itemgump->SetIndex(ITEM_PICTURE_INDEX);
	layout();
#endif
}

#ifdef TEMPLAR
/**
 * Templar: centre the picture (with its count, if any) and the name as one
 * group, with equal space left and right. The original (1188:010f) drew the
 * picture centred at 33 and the name at 66, whatever their widths, which
 * left a wide gap after narrow pictures such as keycards. The gap is
 * PICTURE_NAME_GAP, smaller if the box is too narrow; if even MIN_GAP
 * doesn't fit, the box grows by whole background pieces.
 */
void CruPickupGump::layout() {
	Gump *picture = FindGump(&FindByIndex<ITEM_PICTURE_INDEX>);
	Gump *name = FindGump(&FindByIndex<NAME_TEXT_INDEX>);
	Gump *count = FindGump(&FindByIndex<COUNT_TEXT_INDEX>);
	if (!picture || !name)
		return;
	const Common::Rect32 pd = picture->getDims();
	const int pw = pd.width();
	int32 nw = 0, nh = 0;
	if (Font *font = FontManager::get_instance()->getGameFont(ITEM_TEXT_FONT, true))
		font->getStringSize(_itemName, nw, nh);
	int cw = 0;
	if (count) {
		int32 ch = 0, w = 0;
		if (Font *font = FontManager::get_instance()->getGameFont(COUNT_TEXT_FONT, true))
			font->getStringSize(Common::String::format("%d", _q), w, ch);
		cw = w + 1;
	}
	const int content = pw + cw + nw;
	int width = _dims.width();
	int gap = CLIP(width - 2 * MIN_PADDING - content, MIN_GAP, PICTURE_NAME_GAP);
	if (content + gap + 2 * MIN_PADDING > width) {
		// Grow by whole pieces: the background is tiled, never stretched.
		const int piece = 28;
		const int pieces = (content + gap + 2 * MIN_PADDING + piece - 1) / piece;
		for (int i = width / piece; i < pieces; i++) {
			Gump *bg = new TranslucentGump(i * piece, 0, piece, _dims.height());
			bg->SetShape(FrameID(GameData::GUMPS, PICKUP_GUMP_SHAPE, 0), false);
			bg->InitGump(this, false);
		}
		width = pieces * piece;
		_dims.setWidth(width);
		gap = CLIP(width - 2 * MIN_PADDING - content, MIN_GAP, PICTURE_NAME_GAP);
	}
	const int left = (width - (content + gap)) / 2;
	picture->Move(left, _dims.height() / 2 - pd.height() / 2);
	if (count)
		count->Move(left + pw + 1, _dims.height() / 2 + 3);
	name->Move(left + pw + cw + gap, _dims.height() / 2 - 5);
}
#endif

void CruPickupGump::updateForNewItem(const Item *item) {
	assert(item);
	assert(item->getShape() == _itemShapeNo);
	TextWidget *oldtext = dynamic_cast<TextWidget *>(FindGump(&FindByIndex<COUNT_TEXT_INDEX>));
	if (oldtext) {
		RemoveChild(oldtext);
		oldtext->Close();
	}

	// Always show count for repeat objects.
	_showCount = true;

	// If we're updating the existing count, add 1 or special-case credits
	if (_itemShapeNo == 0x4ed)
		_q += item->getQuality();
	else
		_q++;

	addCountText();
}

void CruPickupGump::addCountText() {
	if (_q <= 1 || !_showCount)
		return;
	Common::String qstr = Common::String::format("%d", _q);
	TextWidget *count = new TextWidget(ITEM_AREA_WIDTH / 2 + 22, _dims.height() / 2 + 3, qstr, true, COUNT_TEXT_FONT);
	count->InitGump(this, false);
	count->SetIndex(COUNT_TEXT_INDEX);
#ifdef TEMPLAR
	layout();
#endif
}


void CruPickupGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	uint32 frameno = Kernel::get_instance()->getFrameNum();
	if (!_itemShapeNo || frameno - _startFrame > 90) {
		Close();
		return;
	}
}

void CruPickupGump::saveData(Common::WriteStream *ws) {
	Gump::saveData(ws);
}

bool CruPickupGump::loadData(Common::ReadStream *rs, uint32 version) {
	return Gump::loadData(rs, version);
}

} // End of namespace Ultima8
} // End of namespace Ultima
