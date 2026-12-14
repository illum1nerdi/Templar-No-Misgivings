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

// ui/stance-hud.h pulls in <vector>, which Android's libc++ builds on time.h.
#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "ultima/ultima8/gumps/cru_status_gump.h"
#ifdef TEMPLAR
#include "common/config-manager.h"
#ifdef TEMPLAR
#include "ui/stance-hud.h"
#endif
#endif
#include "ultima/ultima8/gumps/cru_weapon_gump.h"
#include "ultima/ultima8/gumps/cru_ammo_gump.h"
#include "ultima/ultima8/gumps/cru_inventory_gump.h"
#include "ultima/ultima8/gumps/cru_health_gump.h"
#include "ultima/ultima8/gumps/cru_energy_gump.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(CruStatusGump)

static const int PX_FROM_BOTTOM = 2;	//! gap (y) between bottom of screen and bottom of a single item
#ifdef TEMPLAR
static const int PX_FROM_LEFT = 6;  	//! gap (x) from left of screen to weapon box (DOS: 15; the minimap's 6)
#else
static const int PX_FROM_LEFT = 15;  	//! gap (x) from left of screen to weapon box
#endif
static const int PX_GAP = 17;			//! gap (x) between boxes in status bar
#ifdef TEMPLAR
static const int PX_GAP_NUMBERS = 10;	//! gap with the meter numbers on
static const int PX_METER_EXTRA = 20;
static const int PX_STANCE_GAP = 6;	//! gap (y) between the stance icon and the boxes	//! extra width of the health/energy boxes then
#endif

static const int FRAME_GUMP_SHAPE = 1;

CruStatusGump *CruStatusGump::_instance = nullptr;

CruStatusGump::CruStatusGump() : Gump() { }

// Start with an approximate width/height which we will adjust later..
CruStatusGump::CruStatusGump(bool unused) : Gump(PX_FROM_LEFT, PX_FROM_BOTTOM, 500, 100, 0, 0, LAYER_ABOVE_NORMAL) {
	assert(!_instance);
	_instance = this;
}

CruStatusGump::~CruStatusGump() {
	assert(!_instance || _instance == this);
	_instance = nullptr;
}

void CruStatusGump::InitGump(Gump *newparent, bool take_focus) {
	Gump::InitGump(newparent, take_focus);

	createStatusItems();
}

void CruStatusGump::createStatusItems() {
	assert(_children.size() == 0);
	GumpShapeArchive *gumpshapes = GameData::get_instance()->getGumps();
	if (!gumpshapes) {
		warning("failed to init stats gump: no gump shape archive");
		return;
	}

	Shape *frameShape = gumpshapes->getShape(FRAME_GUMP_SHAPE);
	if (!frameShape || !frameShape->getFrame(0)) {
		warning("failed to init stats gump: no gump frame");
		return;
	}

	int w = frameShape->getFrame(0)->_width;
	int h = frameShape->getFrame(0)->_height;

	int xoff = 0;
	int yoff = 0;
#ifdef TEMPLAR
	// Meter numbers (hud_meter_numbers): the health and energy boxes are
	// 20 px wider (bar 67 -> 87 px) and the gaps shrink to fit 640 wide.
	_meterNumbers = ConfMan.getBool("hud_meter_numbers");
	const int extra = _meterNumbers ? PX_METER_EXTRA : 0;
	int gap = _meterNumbers ? PX_GAP_NUMBERS : PX_GAP;
	// Stance icon (stance_icon): on a row of its own above the boxes, at
	// the weapon box's left edge; the boxes keep their usual place.
	_stanceOn = Templar::stanceIconOn();
	_stanceBorder = Templar::stanceIconBorder();
	Templar::stanceIconScale(_stanceNum, _stanceDen);
	_leftMargin = PX_FROM_LEFT;
	int slotW = 0, slotH = 0;
	if (_stanceOn)
		Templar::stanceSlotSize(_stanceNum, _stanceDen, slotW, slotH);
	const int totalH = slotH > 0 ? slotH + PX_STANCE_GAP + h : h;
	yoff = totalH - h;
	_stanceSlotH = slotW > 0 ? slotH : 0;
	_stanceSlotW = slotW;
#else
	const int extra = 0;
	const int gap = PX_GAP;
	const int totalH = h;
	const int slotW = 0;
#endif
	Gump *weaponGump = new CruWeaponGump(frameShape, xoff);
	weaponGump->InitGump(this);
	Gump *ammoGump = new CruAmmoGump(frameShape, xoff + w + gap);
	ammoGump->InitGump(this);
	Gump *inventoryGump = new CruInventoryGump(frameShape, xoff + (w + gap) * 2);
	inventoryGump->InitGump(this);
	CruHealthGump *health = new CruHealthGump(frameShape, xoff + (w + gap) * 3);
	health->InitGump(this);
	CruEnergyGump *energyGump = new CruEnergyGump(frameShape, xoff + (w + gap) * 4 + extra);
	energyGump->InitGump(this);
#ifdef TEMPLAR
	health->setExtraWidth(extra);
	energyGump->setExtraWidth(extra);
	if (yoff) {
		for (Gump *g : { weaponGump, ammoGump, inventoryGump, (Gump *)health, (Gump *)energyGump }) {
			int32 gx, gy;
			g->getLocation(gx, gy);
			g->Move(gx, yoff);
		}
	}
#endif

	_dims.setWidth(MAX(slotW, xoff + w * 5 + gap * 4 + extra * 2));
	_dims.setHeight(totalH);
#ifdef TEMPLAR
	_boxesHeight = h;
#endif
	setRelativePosition(BOTTOM_LEFT, _leftMargin, -PX_FROM_BOTTOM);
}

void CruStatusGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
#ifdef TEMPLAR
	// The options menu can turn the meter numbers on or off: lay out again.
	int sNum = 0, sDen = 1;
	Templar::stanceIconScale(sNum, sDen);
	if (!_children.empty() && (ConfMan.getBool("hud_meter_numbers") != _meterNumbers ||
	                           Templar::stanceIconOn() != _stanceOn || sNum * _stanceDen != sDen * _stanceNum ||
	                           Templar::stanceIconBorder() != _stanceBorder)) {
		Common::List<Gump *> old = _children;
		for (Gump *child : old) {
			RemoveChild(child);
			delete child;
		}
	}
#endif
	if (_children.empty()) {
		// children deliberately aren't saved, recreate them if needed.
		createStatusItems();
	}
#ifdef TEMPLAR
	// Templar: the screen size follows the window and zoom, and saves keep
	// the position from whatever size they were made at, so stay anchored
	// to the bottom left.
	if (_parent && _parent->getDims().height() > 0)
		setRelativePosition(BOTTOM_LEFT, _leftMargin, -PX_FROM_BOTTOM);
#endif
	Gump::PaintThis(surf, lerp_factor, scaled);
#ifdef TEMPLAR
	// The stance icon, drawn here rather than by a child gump (which would
	// take an object number and shift every item's).
	if (_stanceSlotH > 0)
		Templar::paintStanceIcon(this, surf, _stanceSlotH, _stanceNum, _stanceDen);
	// Placed DetPacs: at the stance icon's bottom right (above the weapon
	// box's top right corner when the stance icon is off).
	if (_stanceSlotH > 0)
		Templar::paintBombIndicator(surf, _stanceSlotW + 2, _stanceSlotH);
	else
		Templar::paintBombIndicator(surf, 0, -4);
#endif

	// All the painting logic is in the children.
}

#ifdef TEMPLAR
void CruStatusGump::templarAnchor() {
	if (_parent && _parent->getDims().height() > 0 && !_children.empty())
		setRelativePosition(BOTTOM_LEFT, _leftMargin, -PX_FROM_BOTTOM);
}
#endif

void CruStatusGump::saveData(Common::WriteStream *ws) {
	Gump::saveData(ws);
}

bool CruStatusGump::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Gump::loadData(rs, version))
		return false;

	if (_instance && _instance != this)
		delete _instance;

	_instance = this;
	return true;
}

uint32 CruStatusGump::I_hideStatusGump(const uint8 * /*args*/,
unsigned int /*argsize*/) {
	CruStatusGump *instance = get_instance();
	if (instance) {
		instance->Close();
		_instance = nullptr;
	}
	return 0;
}

uint32 CruStatusGump::I_showStatusGump(const uint8 * /*args*/,
	unsigned int /*argsize*/) {
	CruStatusGump *instance = get_instance();
	if (!instance) {
		instance = new CruStatusGump(true);
		instance->InitGump(nullptr, false);
		assert(_instance);
	}
	return 0;
}

} // End of namespace Ultima8
} // End of namespace Ultima
