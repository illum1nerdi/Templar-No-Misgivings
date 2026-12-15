/* Templar: No Misgivings
 *
 * The item and weapon wheels: hold the Use item button (or the Roll
 * button) and a ring of everything you carry (or every weapon) comes up
 * over the paused game. The left stick points at one; letting go of the
 * button makes it the active item (or the weapon in hand).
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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "game/loadout.h"
#include "game/pad-controls.h"
#include "game/quick-items.h"
#include "common/system.h"
#include "game/templar-search.h"
#include "ui/menu-gump.h"
#include "ui/templar-ui.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include <math.h>

namespace Templar {
namespace UI {

using namespace Ultima::Ultima8;

namespace {

/** What the HUD's item box can show, in MainActor::nextInvItem's order. */
void carriedItems(MainActor *av, Common::Array<Item *> &out) {
	av->getItemsWithShapeFamily(out, ShapeInfo::SF_CRUINVITEM, true);
	av->getItemsWithShapeFamily(out, ShapeInfo::SF_CRUBOMB, true);
	// No credits (0x4ed): they have no usecode, so using them does nothing;
	// only the rebel base's shops spend them.
}

class RadialScreen : public MenuScreen {
public:
	explicit RadialScreen(bool weapons) : _weapons(weapons) {
		MainActor *av = getMainActor();
		if (av) {
			if (weapons) {
				av->getItemsWithShapeFamily(_items, ShapeInfo::SF_CRUWEAPON, true);
			} else {
				carriedItems(av, _items);
			}
			const uint16 current = weapons ? av->getActiveWeapon() : av->getActiveInvItem();
			for (uint i = 0; i < _items.size(); i++)
				if (_items[i]->getObjId() == current)
					_sel = i;
		}
	}

	Backdrop backdrop() const override { return kBackdropWorld; }

	void layout(int w, int h) override {
		_cx = w / 2;
		_cy = (h - 20) / 2;
		// The ring is an ellipse, wide enough that the cells don't touch.
		const int n = _items.size();
		int rx, ry;
		if (_weapons) {
			rx = n > 8 ? 250 : 200;
			ry = n > 8 ? 190 : 140;
		} else {
			ry = n <= 6 ? 84 : n <= 10 ? 104 : 124;
			rx = ry + 50;
		}
		_pos.clear();
		for (int i = 0; i < n; i++) {
			const double a = 2 * M_PI * i / n;
			_pos.push_back(Common::Point((int16)lround(sin(a) * rx), (int16)lround(-cos(a) * ry)));
		}
	}

	void paint(Painter &p) override {
		const int n = _items.size();
		const Common::Rect centre(_cx - 86, _cy - 26, _cx + 86, _cy + 26);
		p.panel(centre, true);
		if (n == 0) {
			p.text(kFontLabel, _weapons ? "NO WEAPONS" : "NO ITEMS", _cx, _cy - 4, kAlignCenter);
			return;
		}
		const int hw = _weapons ? 54 : 26; // half a cell: the HUD's weapon box, or half of it
		for (int i = 0; i < n; i++) {
			const int x = _cx + _pos[i].x, y = _cy + _pos[i].y;
			const Common::Rect r(x - hw, y - 14, x + hw, y + 14);
			p.hudBox(r);
			const Common::Rect inner(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1);
			Item *it = _items[i];
			if (i == _sel) {
				p.blend(inner, rgba(0xA0, 0x18, 0x0C, 110));
				p.brackets(Common::Rect(r.left - 3, r.top - 3, r.right + 3, r.bottom + 3), kColRedBright, 6);
			}
			uint16 gs, gf;
			if (itemIcon(it->getShape(), gs, gf)) {
				Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
				const Common::Point sz = Painter::shapeSize(sh, gf);
				p.shape(sh, gf, x - sz.x / 2, y - sz.y / 2);
			}
			if (!_weapons)
				quickMark(p, it->getShape(), r.left + 3, r.top + 3);
			if (!_weapons && isStackable(it->getShape()) && it->getQuality() > 1)
				p.text(kFontYellow, Common::String::format("%d", stackCount(it->getShape(), it->getQuality())),
				       r.right - 3, r.bottom - Painter::fontHeight(kFontYellow) - 2, kAlignRight);
		}
		// The highlighted item's name in the middle.
		Item *it = _items[_sel];
		const bool justBound = !_weapons && _boundSlot >= 0 && g_system->getMillis() - _boundAt < 1500;
		p.text(kFontLabel, justBound ? Common::String::format("SET ON %s", quickSlotName(_boundSlot)) :
		       Common::String(_weapons ? "SELECT WEAPON" : "SELECT ITEM"), _cx, centre.top + 7, kAlignCenter);
		if (!_weapons)
			p.text(kFontSmall, "D-PAD: PUT IT ON THAT DIRECTION AS A QUICK ITEM", _cx, p.height() - 34, kAlignCenter, kColGreen);
		p.text(kFontItem, itemName(it->getShape()), _cx, centre.top + 21, kAlignCenter, kColGreenBright);
	}

	bool input(MenuInput in) override {
		const int n = _items.size();
		switch (in) {
		case kInLeft: case kInUp:
			if (n)
				_sel = (_sel + n - 1) % n;
			return true;
		case kInRight: case kInDown:
			if (n)
				_sel = (_sel + 1) % n;
			return true;
		case kInAccept:
			choose();
			return true;
		case kInBack: case kInStart:
			_menu->pop();
			return true;
		default:
			return true;
		}
	}

	bool padRaw(const Common::Event &ev) override {
		if (ev.type == Common::EVENT_JOYAXIS_MOTION) {
			const int ax = ev.joystick.axis;
			if (ax == Common::JOYSTICK_AXIS_LEFT_STICK_X)
				_x = ev.joystick.position / (double)Common::JOYAXIS_MAX;
			else if (ax == Common::JOYSTICK_AXIS_LEFT_STICK_Y)
				_y = ev.joystick.position / (double)Common::JOYAXIS_MAX;
			else
				return true;
			pointAt();
			return true;
		}
		// Item wheel: a D-pad direction puts the highlighted item on it.
		if (!_weapons && ev.type == Common::EVENT_JOYBUTTON_DOWN && quickSlotForInput(ev.joystick.button) >= 0) {
			if (_sel < (int)_items.size()) {
				_boundSlot = quickSlotForInput(ev.joystick.button);
				_boundAt = g_system->getMillis();
				quickSetSlot(_boundSlot, _items[_sel]->getShape());
				_menu->playSound(0);
			}
			return true;
		}
		if (!_weapons && ev.type == Common::EVENT_JOYBUTTON_UP && quickSlotForInput(ev.joystick.button) >= 0)
			return true;
		const int b = padBinding(_weapons ? padWeaponWheelAction() : kPadUseItem);
		if (ev.type == Common::EVENT_JOYBUTTON_UP && ev.joystick.button == b) {
			choose();
			return true;
		}
		// The D-pad (moving the highlight) and B (cancel) work as in menus.
		return false;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInAccept, "SELECT"});
		// No cancel when B is the wheel's own button (letting go of it selects).
		if (padBinding(_weapons ? padWeaponWheelAction() : kPadUseItem) != Common::JOYSTICK_BUTTON_B)
			out.push_back({kInBack, "CANCEL"});
	}

private:
	static double angleTo(double x, double y) {
		return atan2(x, -y) * 180.0 / M_PI; // clockwise from up
	}

	static double angleBetween(double a, double b) {
		double d = fmod(fabs(a - b), 360.0);
		return d > 180 ? 360 - d : d;
	}

	void pointAt() {
		const int n = _items.size();
		if (!n || _pos.size() != _items.size() || sqrt(_x * _x + _y * _y) < 0.5)
			return; // centred: keep the highlight
		// The cell whose direction on screen is nearest the stick's, with a
		// little stickiness so the highlight doesn't flicker on a boundary
		// (14 weapons leaves about 26 degrees each).
		const double stick = angleTo(_x, _y);
		int i = _sel;
		double best = angleBetween(stick, angleTo(_pos[_sel].x, _pos[_sel].y)) - 4.0;
		for (int k = 0; k < n; k++) {
			const double d = angleBetween(stick, angleTo(_pos[k].x, _pos[k].y));
			if (d < best) {
				best = d;
				i = k;
			}
		}
		if (i != _sel) {
			_sel = i;
			_menu->playSound(0);
		}
	}

	void choose() {
		MainActor *av = getMainActor();
		if (av && _sel < (int)_items.size()) {
			if (_weapons)
				av->setActiveWeapon(_items[_sel]->getObjId());
			else
				av->setActiveInvItem(_items[_sel]->getObjId());
			logEvent("%s wheel: shape 0x%x", _weapons ? "weapon" : "item", _items[_sel]->getShape());
		}
		_menu->pop();
	}

	/** A small D-pad in a cell's corner with the arm the item is on lit, if it is a quick item. */
	static void quickMark(Painter &p, uint16 shape, int x, int y) {
		int slot = -1;
		for (int s = 0; s < kQuickSlotCount; s++)
			if (quickSlotShape(s) == shape)
				slot = s;
		if (slot < 0)
			return;
		// A 7x7 cross, 3 px wide, with the slot's arm lit.
		const uint32 dim = rgba(0x30, 0x60, 0x30, 220);
		p.fill(Common::Rect(x + 2, y, x + 5, y + 7), dim);
		p.fill(Common::Rect(x, y + 2, x + 7, y + 5), dim);
		static const Common::Rect kArm[kQuickSlotCount] = {
			Common::Rect(2, 0, 5, 2), Common::Rect(5, 2, 7, 5), Common::Rect(2, 5, 5, 7), Common::Rect(0, 2, 2, 5)
		};
		Common::Rect a = kArm[slot];
		a.translate(x, y);
		p.fill(a, kColGreenBright);
	}

	bool _weapons;
	int _boundSlot = -1;
	uint32 _boundAt = 0;
	Common::Array<Item *> _items;
	Common::Array<Common::Point> _pos; // each cell's centre, from the screen's
	int _sel = 0;
	int _cx = 0, _cy = 0;
	double _x = 0, _y = 0;
};

} // anonymous namespace

} // End of namespace UI

void openItemWheel() {
	using namespace Ultima::Ultima8;
	MainActor *av = getMainActor();
	if (!av || av->hasActorFlags(Actor::ACT_DEAD))
		return;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	if (!desktop || desktop->FindGump<ModalGump>())
		return;
	UI::TemplarMenuGump::open(new UI::RadialScreen(false));
}

void openWeaponWheel() {
	using namespace Ultima::Ultima8;
	MainActor *av = getMainActor();
	if (!av || av->hasActorFlags(Actor::ACT_DEAD))
		return;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	if (!desktop || desktop->FindGump<ModalGump>())
		return;
	UI::TemplarMenuGump::open(new UI::RadialScreen(true));
}

} // End of namespace Templar
