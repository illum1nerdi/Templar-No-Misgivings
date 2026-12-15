/* Templar: No Misgivings
 *
 * The loadout screen: a grid of the weapons and equipment the Silencer
 * carries, for switching quickly instead of cycling. Every weapon cell is
 * the HUD's weapon box (108x28) with the same picture; equipment cells are
 * half as wide. On the rebel base the storage locker opens beside it as a
 * second grid, and items move between the two. Keycards picked up in the
 * mission share one KEYRING cell after the equipment; on it, a card lists
 * every keycard with the letter of the doors it opens.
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

#include "ui/menu-gump.h"
#include "ui/templar-ui.h"
#include "game/loadout.h"
#include "game/keycard-art.h"

#include "common/config-manager.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item.h"

namespace Templar {
namespace UI {

using namespace Ultima::Ultima8;

namespace {

enum Side { kPlayer = 0, kLocker = 1 };
enum Section { kWeapons = 0, kItems = 1 };

const int kCellW = 108;  // the HUD's weapon box
const int kCellH = 28;
const int kHalfW = 52;   // equipment: two per weapon cell
const int kGap = 4;
const int kGridW = kCellW * 2 + kGap; // 220
const int kPanelW = kGridW + 24;
const int kWeaponRows = 7;
const int kStatLineH = 11; // a line of weapon stats under the name
const uint16 kKeycardShape = 0x111;

int cellId(int side, int sec, int slot) {
	return 1 + side * 1000 + sec * 100 + slot;
}
int idSide(int id) { return (id - 1) / 1000; }
int idSection(int id) { return ((id - 1) % 1000) / 100; }
int idSlot(int id) { return (id - 1) % 100; }

/** One cell's contents: a carried item, a locker entry or keycards. */
struct Entry {
	Item *item = nullptr;
	uint16 shape = 0;
	uint16 quality = 0;
	int keyFrame = -1;       // the keyring: its front card's frame (colour)
	bool valid() const { return shape != 0; }
	bool keycard() const { return keyFrame >= 0; }
};

/** The keycards held, (bit << 8) | frame, in the order picked up. */
const Common::Array<uint16> &keycards() {
	static const Common::Array<uint16> kNone;
	MainActor *av = getMainActor();
	return av ? av->getKeycardList() : kNone;
}


class LoadoutScreen : public MenuScreen {
public:
	LoadoutScreen() : _storage(atRebelBase()) {
		_scroll[0] = _scroll[1] = 0;
		_rows[0] = _rows[1] = 3;
	}

	Backdrop backdrop() const override { return _storage ? kBackdropTech : kBackdropWorld; }
	void tick(uint32 now) override { _now = now; }

	void layout(int w, int h) override {
		const int th = Painter::fontHeight(kFontTitle);
		const int avail = h - 20 - 16;
		const int sides = _storage ? 2 : 1;
		int tallest = 0;
		for (int s = 0; s < sides; s++) {
			int rows = s == kPlayer ? 3 : 5;
			while (rows > 2 && panelHeight(th, rows) > avail)
				rows--;
			_rows[s] = rows;
			_scroll[s] = CLIP(_scroll[s], 0, MAX(0, totalRows(s) - rows));
			tallest = MAX(tallest, panelHeight(th, rows));
		}
		const int mx = w <= 700 ? 10 : (_storage ? 40 : 24);
		const int top = MAX(8, (h - 20 - tallest) / 2);
		for (int s = 0; s < sides; s++) {
			const int x = s == kPlayer ? mx : w - mx - kPanelW;
			_panel[s] = Common::Rect(x, top, x + kPanelW, top + panelHeight(th, _rows[s]));
			int y = top + 10 + th + 12;
			_labelY[s][kWeapons] = y;
			y += 13;
			_grid[s][kWeapons] = Common::Point(x + 12, y);
			for (int i = 0; i < 2 * kWeaponRows; i++) {
				const int cx = x + 12 + (i % 2) * (kCellW + kGap), cy = y + (i / 2) * (kCellH + kGap);
				Widget &c = add(cellId(s, kWeapons, i), Widget::kSlot, Common::Rect(cx, cy, cx + kCellW, cy + kCellH), "");
				// Without the locker, empty cells are only in the way.
				c.focusable = _storage || i < count(s, kWeapons);
			}
			y += kWeaponRows * kCellH + (kWeaponRows - 1) * kGap + 8;
			_labelY[s][kItems] = y;
			y += 13;
			_grid[s][kItems] = Common::Point(x + 12, y);
			for (int i = 0; i < 4 * _rows[s]; i++) {
				const int cx = x + 12 + (i % 4) * (kHalfW + kGap), cy = y + (i / 4) * (kCellH + kGap);
				Widget &c = add(cellId(s, kItems, i), Widget::kSlot, Common::Rect(cx, cy, cx + kHalfW, cy + kCellH), "");
				c.focusable = _storage || _scroll[s] * 4 + i < count(s, kItems);
			}
			y += _rows[s] * kCellH + (_rows[s] - 1) * kGap + 8;
			_infoY[s] = y;
		}
		if (_focus < 0) {
			// Start on the weapon in his hands.
			MainActor *av = getMainActor();
			Common::Array<Item *> weapons;
			carriedWeapons(weapons);
			for (uint i = 0; av && i < weapons.size() && i < 2 * kWeaponRows; i++)
				if (weapons[i]->getObjId() == av->getActiveWeapon())
					setFocusId(cellId(kPlayer, kWeapons, i));
		}
	}

	void paint(Painter &p) override {
		const int fs = focusSide();
		for (int s = 0; s < (_storage ? 2 : 1); s++)
			paintPanel(p, s, s == fs);
		if (_carry) {
			// The carried thing floats over the cell the cursor is on.
			const Widget *w = const_cast<LoadoutScreen *>(this)->focused();
			uint16 gs, gf;
			if (w && itemIcon(_carryShape, gs, gf)) {
				Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
				Common::Point sz = Painter::shapeSize(sh, gf);
				int x = (w->rect.left + w->rect.right - sz.x) / 2 + 4, y = (w->rect.top + w->rect.bottom - sz.y) / 2 - 9;
				p.shape(sh, gf, x, y);
			}
			if (_storage && p.width() > 700)
				paintInHand(p);
		}
		const Widget *w = const_cast<LoadoutScreen *>(this)->focused();
		if (w && !_carry && const_cast<LoadoutScreen *>(this)->entryAt(w->id).keycard())
			paintKeyring(p, w->rect);
	}

	bool input(MenuInput in) override {
		Widget *w = focused();
		switch (in) {
		case kInUp:
		case kInDown:
			if (w && idSection(w->id) == kItems) {
				const int s = idSide(w->id), row = idSlot(w->id) / 4;
				if (in == kInDown && row == _rows[s] - 1 && _scroll[s] + _rows[s] < totalRows(s)) {
					_scroll[s]++;
					_menu->playSound(0);
					return true;
				}
				if (in == kInUp && row == 0 && _scroll[s] > 0) {
					_scroll[s]--;
					_menu->playSound(0);
					return true;
				}
			}
			return MenuScreen::input(in);
		case kInTabPrev:
		case kInTabNext:
			if (_storage && w) {
				jumpSide();
				_menu->playSound(0);
			}
			return true;
		case kInAccept:
			if (_carry) {
				place();
				return true;
			}
			if (!w)
				return true;
			if (_storage)
				move(-1);
			else
				equip();
			return true;
		case kInAction2:
			if (_storage)
				move(1);
			else
				use();
			return true;
		case kInAction:
			if (!_storage) {
				drop();
				return true;
			}
			if (!w)
				return true;
			if (_carry) {
				place();
			} else if (entryAt(w->id).valid()) {
				_carry = true;
				_carrySide = idSide(w->id);
				_carrySection = idSection(w->id);
				_carryIndex = indexOf(w->id);
				_carryShape = entryAt(w->id).shape;
				_menu->playSound(1);
			} else {
				_menu->playSound(3);
			}
			return true;
		case kInBack:
			if (_carry) {
				_carry = false;
				_menu->playSound(2);
				return true;
			}
			_menu->playSound(2);
			_menu->pop();
			return true;
		case kInStart:
			_menu->pop();
			return true;
		case kInAction3:
			// Show or hide the weapon stats; remembered in templar.ini.
			ConfMan.setBool("loadout_stats", !statsShown());
			if (g_saveSettingsHook)
				g_saveSettingsHook();
			_menu->playSound(0);
			relayout();
			return true;
		default:
			return MenuScreen::input(in);
		}
	}

	void prompts(Common::Array<Prompt> &out) const override {
		LoadoutScreen *self = const_cast<LoadoutScreen *>(this);
		const Widget *w = self->focused();
		const Entry e = w ? self->entryAt(w->id) : Entry();
		if (_carry) {
			out.push_back({kInTabNext, "SWITCH SIDE"});
			out.push_back({kInAction, "PLACE"});
			out.push_back({kInBack, "CANCEL"});
			return;
		}
		if (_storage) {
			out.push_back({kInTabNext, "SWITCH SIDE"});
			if (e.valid()) {
				out.push_back({kInAccept, "MOVE"});
				if (isStackable(e.shape) && e.quality > 1)
					out.push_back({kInAction2, "MOVE ONE"});
				out.push_back({kInAction, "PICK UP"});
			}
			out.push_back({kInAction3, statsShown() ? "HIDE STATS" : "SHOW STATS"});
			out.push_back({kInBack, "CLOSE"});
			return;
		}
		if (e.valid()) {
			if (w && idSection(w->id) == kWeapons) {
				out.push_back({kInAccept, "EQUIP"});
				if (canDropWeapon(e.item))
					out.push_back({kInAction, "DROP"});
			}
			else if (!isAmmo(e.shape) && !e.keycard()) {
				out.push_back({kInAccept, "SELECT"});
				out.push_back({kInAction2, "USE"});
			}
		}
		out.push_back({kInAction3, statsShown() ? "HIDE STATS" : "SHOW STATS"});
		out.push_back({kInBack, "CLOSE"});
	}

private:
	static bool statsShown() {
		return !ConfMan.hasKey("loadout_stats") || ConfMan.getBool("loadout_stats");
	}

	static int panelHeight(int th, int itemRows) {
		return 10 + th + 12 + 13 + kWeaponRows * kCellH + (kWeaponRows - 1) * kGap + 8 + 13 +
		       itemRows * kCellH + (itemRows - 1) * kGap + 8 + 5 + Painter::fontHeight(kFontItem) + 3 + (statsShown() ? 2 * kStatLineH : 0) + 11 + 6;
	}

	/** Cells in use, keycards included. */
	int count(int side, int sec) const {
		return carriedCount(side, sec) + (side == kPlayer && sec == kItems ? keyCells() : 0);
	}

	/** Things carried or stored, without the keycards. */
	int carriedCount(int side, int sec) const {
		if (side == kLocker)
			return sec == kWeapons ? locker().weapons.size() : locker().items.size();
		Common::Array<Item *> l;
		if (sec == kWeapons)
			carriedWeapons(l);
		else
			carriedItems(l);
		return l.size();
	}

	/** Keycards don't go in the locker: they show only away from the rebel base. */
	int keyCells() const {
		if (_storage)
			return 0;
		return keycards().empty() ? 0 : 1; // the keyring
	}

	int capacity(int side, int sec) const {
		if (sec == kWeapons)
			return side == kPlayer ? (int)kCarriedWeaponSlots : (int)kLockerWeaponSlots;
		return side == kPlayer ? MAX<int>(kCarriedItemSlots, carriedCount(side, sec)) : (int)kLockerItemSlots;
	}

	int totalRows(int side) const {
		const int cells = MAX(capacity(side, kItems), count(side, kItems));
		return MAX(_rows[side], (cells + 3) / 4);
	}

	int indexOf(int id) const {
		const int slot = idSlot(id);
		return idSection(id) == kItems ? _scroll[idSide(id)] * 4 + slot : slot;
	}

	Entry entry(int side, int sec, int index) const {
		Entry e;
		if (index < 0)
			return e;
		if (side == kPlayer) {
			Common::Array<Item *> l;
			if (sec == kWeapons)
				carriedWeapons(l);
			else
				carriedItems(l);
			if (index < (int)l.size()) {
				e.item = l[index];
				e.shape = e.item->getShape();
				e.quality = e.item->getQuality();
			} else if (sec == kItems && !_storage) {
				const Common::Array<uint16> &cards = keycards();
				if (index == (int)l.size() && !cards.empty()) {
					// The keyring: the newest card in front, the count of cards.
					e.shape = kKeycardShape;
					e.keyFrame = cards.back() & 0xff;
					e.quality = cards.size();
				}
			}
		} else {
			const Common::Array<StoredItem> &l = sec == kWeapons ? locker().weapons : locker().items;
			if (index < (int)l.size()) {
				e.shape = l[index].shape;
				e.quality = l[index].quality;
			}
		}
		return e;
	}

	Entry entryAt(int id) const {
		return entry(idSide(id), idSection(id), indexOf(id));
	}

	int focusSide() {
		Widget *w = focused();
		return w ? idSide(w->id) : kPlayer;
	}

	void message(const char *msg) {
		_msg = msg;
		_msgUntil = _now + 2000;
		_menu->playSound(3);
	}

	void jumpSide() {
		Widget *w = focused();
		const int other = 1 - idSide(w->id);
		const int cy = (w->rect.top + w->rect.bottom) / 2;
		int best = -1, bestD = 0x7FFFFFFF;
		for (uint i = 0; i < _widgets.size(); i++) {
			const Widget &o = _widgets[i];
			if (idSide(o.id) != other)
				continue;
			// Nearest row; the column nearest the middle of the screen.
			const int d = ABS((o.rect.top + o.rect.bottom) / 2 - cy) * 1000 +
			              (other == kLocker ? o.rect.left : 10000 - o.rect.right);
			if (d < bestD) {
				bestD = d;
				best = i;
			}
		}
		if (best >= 0)
			_focus = best;
	}

	void equip() {
		Widget *w = focused();
		Entry e = entryAt(w->id);
		if (!e.valid() || !e.item) {
			_menu->playSound(3);
			return;
		}
		if (idSection(w->id) == kWeapons) {
			equipWeapon(e.item);
		} else {
			if (isAmmo(e.shape)) {
				_menu->playSound(3);
				return;
			}
			selectInvItem(e.item);
		}
		// Quick switch: back to the fight.
		_menu->playSound(1);
		_menu->pop();
	}

	void use() {
		Widget *w = focused();
		Entry e = w ? entryAt(w->id) : Entry();
		if (!e.valid() || !e.item || idSection(w->id) != kItems || isAmmo(e.shape)) {
			_menu->playSound(3);
			return;
		}
		useItem(e.item);
		_menu->playSound(1);
	}

	/** Drop the focused weapon at his feet; the grid closes up behind it. */
	void drop() {
		Widget *w = focused();
		Entry e = w ? entryAt(w->id) : Entry();
		if (!e.valid() || !e.item || idSection(w->id) != kWeapons || !dropCarriedWeapon(e.item)) {
			_menu->playSound(3);
			return;
		}
		_menu->playSound(1);
		// Stay on the same cell, or the last weapon if that was the end.
		const int n = count(kPlayer, kWeapons);
		if (n > 0)
			requestFocus(cellId(kPlayer, kWeapons, MIN(idSlot(w->id), n - 1)));
		else
			relayout();
	}

	/** Move count (all if < 0) of the focused cell's contents to the other side. */
	bool moveFrom(int side, int sec, int index, int cnt) {
		Entry e = entry(side, sec, index);
		if (!e.valid()) {
			_menu->playSound(3);
			return false;
		}
		int moved;
		if (side == kPlayer) {
			moved = storeCarried(e.item, cnt);
			if (!moved) {
				message("THE LOCKER IS FULL");
				return false;
			}
		} else {
			moved = takeStored(sec == kWeapons, index, cnt);
			if (!moved) {
				message(sec == kWeapons ? "YOU ALREADY CARRY ONE" : "YOU CAN'T CARRY MORE");
				return false;
			}
		}
		_menu->playSound(1);
		relayout();
		return true;
	}

	void move(int cnt) {
		Widget *w = focused();
		if (w)
			moveFrom(idSide(w->id), idSection(w->id), indexOf(w->id), cnt);
	}

	void place() {
		Widget *w = focused();
		if (!w) {
			_carry = false;
			return;
		}
		const int side = idSide(w->id), sec = idSection(w->id);
		if (side != _carrySide) {
			moveFrom(_carrySide, _carrySection, _carryIndex, -1);
		} else if (side == kLocker && sec == _carrySection) {
			// Rearrange the locker: swap the two cells (or move to the end).
			Common::Array<StoredItem> &l = sec == kWeapons ? locker().weapons : locker().items;
			int to = MIN<int>(indexOf(w->id), l.size() - 1);
			if (_carryIndex < (int)l.size() && to >= 0) {
				SWAP(l[_carryIndex], l[to]);
				_menu->playSound(1);
			}
		} else {
			_menu->playSound(2);
		}
		_carry = false;
		relayout();
	}

	/**
	 * Two lines of a weapon's numbers: damage per hit (times the shots for a
	 * spread) and blast radius; how fast it fires, as a bar from the data's delay
	 * between shots, and its clip or the energy each shot costs.
	 */
	void paintStats(Painter &p, const WeaponStats &st, int x, int y) {
		const int vx = x + 50, x2 = x + 120, vx2 = x + 170;
		p.text(kFontLabel, "DAMAGE", x, y);
		Common::String dmg = st.minDamage == st.maxDamage ? Common::String::format("%d", st.minDamage)
		                                                  : Common::String::format("%d-%d", st.minDamage, st.maxDamage);
		if (st.shots > 1)
			dmg += Common::String::format(" X%d", st.shots);
		p.text(kFontSmall, dmg, vx, y, kAlignLeft, kColWhite);
		// The fire type's range is the radius of its blast (rockets, grenades).
		p.text(kFontLabel, "BLAST", x2, y);
		p.text(kFontSmall, st.range ? Common::String::format("%d", st.range) : Common::String("-"), vx2, y, kAlignLeft, kColWhite);
		y += kStatLineH;
		p.text(kFontLabel, "RATE", x, y);
		// The fastest weapons wait 6 between shots: that fills the bar.
		const int segs = 10;
		const int lit = st.shotDelay > 0 ? CLIP((6 * segs + st.shotDelay / 2) / st.shotDelay, 1, segs) : 0;
		for (int i = 0; i < segs; i++)
			p.fill(Common::Rect(vx + i * 5, y + 2, vx + i * 5 + 4, y + 8),
			       i < lit ? rgb(0x30, 0xB0, 0x30) : rgb(0x14, 0x30, 0x14));
		if (st.clipSize) {
			p.text(kFontLabel, "CLIP", x2, y);
			p.text(kFontSmall, Common::String::format("%d", st.clipSize), vx2, y, kAlignLeft, kColWhite);
		} else {
			p.text(kFontLabel, "ENERGY", x2, y);
			p.text(kFontSmall, Common::String::format("%d", st.energy), vx2, y, kAlignLeft, kColWhite);
		}
	}

	/**
	 * Beside the keyring: every keycard held, in pickup order, each with the
	 * letter of the doors (card readers) it opens in this mission.
	 */
	void paintKeyring(Painter &p, const Common::Rect &cell) {
		const Common::Array<uint16> &cards = keycards();
		uint16 gs, gf;
		if (cards.empty() || !itemIcon(kKeycardShape, gs, gf))
			return;
		Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
		const int entryW = 24, entryH = 21 + 4 + Painter::fontHeight(kFontItem);
		const int cols = MIN<int>(7, cards.size()), rows = (cards.size() + 6) / 7;
		const int th = Painter::fontHeight(kFontLabel);
		const int w = MAX<int>(cols * entryW + 20, Painter::textWidth(kFontLabel, "KEYCARDS") + 20);
		const int h = 8 + th + 6 + rows * entryH + (rows - 1) * 4 + 8;
		int x = _panel[kPlayer].right + 8, y = cell.top + cell.height() / 2 - h / 2;
		if (x + w > p.width() - 4)
			x = p.width() - 4 - w;
		y = CLIP(y, 4, p.height() - 24 - h);
		const Common::Rect r(x, y, x + w, y + h);
		p.panel(r, true);
		p.text(kFontLabel, "KEYCARDS", x + 10, y + 8);
		for (uint i = 0; i < cards.size(); i++) {
			const int cx = x + 10 + (i % 7) * entryW, cy = y + 8 + th + 6 + (i / 7) * (entryH + 4);
			const uint16 frame = keycardGumpFrame(cards[i] & 0xff, cards[i] >> 8);
			const Common::Point sz = Painter::shapeSize(sh, frame);
			p.shape(sh, frame, cx + (entryW - sz.x) / 2, cy);
			const char letter[2] = { keycardLetter(cards[i] >> 8), 0 };
			p.text(kFontItem, letter, cx + entryW / 2, cy + 21 + 4, kAlignCenter, kColGreenBright);
		}
	}

	/** Widescreen: a card between the grids naming what is in hand. */
	void paintInHand(Painter &p) {
		const int cw = 300, ch = 92;
		const int cx = (p.width() - cw) / 2, cy = _panel[kPlayer].top + 40;
		const Common::Rect r(cx, cy, cx + cw, cy + ch);
		p.panel(r, true);
		p.text(kFontLabel, "IN HAND", cx + 12, cy + 10);
		uint16 gs, gf;
		int tx = cx + 14;
		if (itemIcon(_carryShape, gs, gf)) {
			Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
			Common::Point sz = Painter::shapeSize(sh, gf);
			p.shape(sh, gf, cx + 14, cy + 28 + (48 - sz.y) / 2);
			tx += MAX<int>(sz.x, 40) + 12;
		}
		const Entry e = entry(_carrySide, _carrySection, _carryIndex);
		p.text(kFontItem, itemName(_carryShape), tx, cy + 32, kAlignLeft, kColGreenBright);
		if (isStackable(_carryShape))
			p.text(kFontYellow, Common::String::format("x%d", e.quality), tx, cy + 32 + Painter::fontHeight(kFontItem) + 5);
		p.text(kFontSmall, _carrySide == kPlayer ? "FROM LOADOUT  TO STORAGE" : "FROM STORAGE  TO LOADOUT", tx,
		       cy + 32 + Painter::fontHeight(kFontItem) + 20, kAlignLeft, kColGrey);
	}

	void paintCell(Painter &p, const Widget &w, bool focused) {
		const Common::Rect &r = w.rect;
		const int side = idSide(w.id), sec = idSection(w.id);
		const int index = indexOf(w.id);
		const Entry e = entry(side, sec, index);
		MainActor *av = getMainActor();
		const bool equipped = e.item && av && sec == kWeapons && e.item->getObjId() == av->getActiveWeapon();
		const bool selected = e.item && av && sec == kItems && e.item->getObjId() == av->getActiveInvItem();
		const bool ghost = _carry && side == _carrySide && sec == _carrySection && index == _carryIndex;
		const Common::Rect inner(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1);

		p.hudBox(r);
		if (equipped || selected) {
			p.blend(inner, rgba(40, 120, 40, 60));
			p.frame(r, kColGreen);
		}
		if (focused) {
			p.blend(inner, rgba(0xA0, 0x18, 0x0C, 90));
			p.brackets(Common::Rect(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2), kColRedBright, 6);
		}
		if (!e.valid())
			return;

		int shown = -1;
		if (sec == kWeapons)
			shown = side == kPlayer ? weaponClips(e.item) : -1;
		else if (e.keycard())
			shown = e.quality;
		else if (isStackable(e.shape) && (e.quality > 1 || isAmmo(e.shape)))
			shown = stackCount(e.shape, e.quality);

		uint16 gs, gf;
		if (itemIcon(e.shape, gs, gf)) {
			Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
			const int nudge = shown >= 0 ? (sec == kWeapons ? 6 : 5) : 0;
			if (e.keycard()) {
				// The keyring: up to three cards fanned, the newest in front.
				const Common::Array<uint16> &cards = keycards();
				const int n = MIN<int>(3, cards.size());
				const Common::Point sz = Painter::shapeSize(sh, gf);
				const int x0 = r.left + (r.width() - sz.x - (n - 1) * 5) / 2 - nudge;
				for (int i = 0; i < n; i++)
				{
					const uint16 card = cards[cards.size() - n + i];
					const uint16 f = keycardGumpFrame(card & 0xff, card >> 8);
					const Common::Point fsz = Painter::shapeSize(sh, f);
					p.shape(sh, f, x0 + i * 5, r.top + (r.height() - fsz.y) / 2);
				}
			} else {
				Common::Point sz = Painter::shapeSize(sh, gf);
				p.shape(sh, gf, r.left + (r.width() - sz.x) / 2 - nudge, r.top + (r.height() - sz.y) / 2);
			}
		}
		if (shown >= 0)
			p.text(kFontYellow, Common::String::format("%d", shown), r.right - 3,
			       r.bottom - Painter::fontHeight(kFontYellow) - 2, kAlignRight);
		if (equipped) {
			p.fill(Common::Rect(r.right - 11, r.top + 2, r.right - 2, r.top + 12), rgb(20, 70, 20));
			p.text(kFontSmall, "E", r.right - 6, r.top + 2, kAlignCenter, rgba(150, 255, 130, 0xFF));
		}
		if (ghost)
			p.blend(inner, rgba(0, 0, 0, 170));
	}

	void paintPanel(Painter &p, int side, bool active) {
		const Common::Rect &pr = _panel[side];
		p.panel(pr, active);
		const int x = pr.left + 12, right = pr.right - 12;
		const int th = Painter::fontHeight(kFontTitle);
		const char *title = side == kPlayer ? "LOADOUT" : "STORAGE";
		const int tw = p.text(kFontTitle, title, x, pr.top + 10);
		const char *sub = side == kLocker ? "REBEL BASE" : (_storage ? "CARRIED" : "PAUSED");
		if (12 + tw + 8 + Painter::textWidth(kFontSmall, sub) <= kPanelW - 24)
			p.text(kFontSmall, sub, right, pr.top + 10 + th - Painter::fontHeight(kFontSmall) - 2, kAlignRight, kColGrey);
		p.hline(x, right, pr.top + 10 + th + 6, rgb(90, 16, 16));

		static const char *const kLabels[] = { "WEAPONS", "EQUIPMENT" };
		for (int sec = 0; sec < 2; sec++) {
			p.text(kFontLabel, kLabels[sec], x, _labelY[side][sec]);
			p.text(kFontSmall, Common::String::format("%d/%d", carriedCount(side, sec), capacity(side, sec)), right,
			       _labelY[side][sec], kAlignRight, kColGrey);
		}

		for (uint i = 0; i < _widgets.size(); i++)
			if (idSide(_widgets[i].id) == side)
				paintCell(p, _widgets[i], (int)i == _focus);

		// Scroll bar beside the equipment, when there is more than fits.
		const int total = totalRows(side);
		if (total > _rows[side]) {
			const int gy = _grid[side][kItems].y, gh = _rows[side] * kCellH + (_rows[side] - 1) * kGap;
			p.fill(Common::Rect(pr.right - 8, gy, pr.right - 5, gy + gh), rgb(0x24, 0x06, 0x04));
			p.fill(Common::Rect(pr.right - 8, gy + gh * _scroll[side] / total, pr.right - 5,
			                    gy + gh * (_scroll[side] + _rows[side]) / total), kColRed);
		}

		// What the cursor is on.
		int y = _infoY[side];
		p.hline(x, right, y, rgb(90, 16, 16));
		y += 5;
		Common::String name, line;
		Widget *w = focused();
		WeaponStats stats;
		bool haveStats = false;
		if (active && w) {
			const Entry e = entryAt(w->id);
			haveStats = e.valid() && weaponStats(e.shape, stats);
			if (!e.valid()) {
				name = "EMPTY SLOT";
				line = _carry ? "PLACE IT HERE" : "";
			} else {
				name = e.keycard() ? Common::String("KEYRING") : itemName(e.shape);
				if (e.keycard()) {
					line = Common::String::format("%d KEYCARD%s", e.quality, e.quality == 1 ? "" : "S");
				} else if (idSection(w->id) == kWeapons) {
					const int rounds = side == kPlayer ? weaponRounds(e.item) : -1;
					if (side == kLocker)
						line = "IN STORAGE";
					else if (rounds < 0)
						line = "ENERGY WEAPON";
					else
						line = Common::String::format("ROUNDS %d   CLIPS %d", rounds, MAX(0, weaponClips(e.item)));
				} else if (side == kLocker) {
					line = Common::String::format("IN STORAGE  %d", e.quality);
				} else if (isStackable(e.shape)) {
					line = Common::String::format("CARRYING %d OF %d", e.quality, carryLimit(e.shape));
				} else {
					line = "CARRIED";
				}
			}
		} else {
			name = "";
			line = side == kPlayer ? "WHAT YOU TAKE ON MISSIONS" : "KEPT HERE BETWEEN MISSIONS";
		}
		if (!name.empty())
			p.text(kFontItem, name, x, y, kAlignLeft, active ? kColGreenBright : kColGreen);
		y += Painter::fontHeight(kFontItem) + 3;
		if (statsShown()) {
			if (haveStats)
				paintStats(p, stats, x, y);
			y += 2 * kStatLineH;
		}
		if (active && _now < _msgUntil)
			p.text(kFontSmall, _msg, x, y, kAlignLeft, kColAmber);
		else
			p.text(kFontSmall, line, x, y, kAlignLeft, kColGrey);
	}

	bool _storage;
	int _scroll[2];
	int _rows[2];
	Common::Rect _panel[2];
	int _labelY[2][2] = {};
	Common::Point _grid[2][2];
	int _infoY[2] = {};
	bool _carry = false;
	int _carrySide = 0, _carrySection = 0, _carryIndex = 0;
	uint16 _carryShape = 0;
	Common::String _msg;
	uint32 _msgUntil = 0, _now = 0;
};

} // End of anonymous namespace

MenuScreen *createLoadoutScreen() {
	return new LoadoutScreen();
}

} // End of namespace UI

void openLoadout() {
	using namespace Ultima::Ultima8;
	MainActor *av = getMainActor();
	if (!av || av->hasActorFlags(Actor::ACT_DEAD))
		return;
	Gump *desktop = Ultima8Engine::get_instance()->getDesktopGump();
	if (desktop && desktop->FindGump<ModalGump>())
		return;
	UI::TemplarMenuGump::open(new UI::LoadoutScreen());
}

} // End of namespace Templar
