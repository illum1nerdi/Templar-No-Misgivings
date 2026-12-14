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


#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/item_selection_process.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/loop_script.h"
#include "ultima/ultima8/usecode/uc_list.h"
#ifdef TEMPLAR
#include "ultima/ultima8/kernel/kernel.h"
#include "game/templar-search.h"
#endif

namespace Ultima {
namespace Ultima8 {

ItemSelectionProcess *ItemSelectionProcess::_instance = nullptr;

static const uint32 SELECTOR_SHAPE = 0x5a3;
static const uint16 SELECT_FAILED_SFX_REMORSE = 0xb0;
static const uint16 SELECT_FAILED_SFX_REGRET = 0x1a7;

DEFINE_RUNTIME_CLASSTYPE_CODE(ItemSelectionProcess)

#ifdef TEMPLAR
static ObjId createSelectorSprite(const Point3 &pt);
#endif

ItemSelectionProcess::ItemSelectionProcess() : Process(), _selectedItem(0),
_ax(0), _ay(0), _az(0) {
	_instance = this;
	_type = 1; // persistent
}

ItemSelectionProcess::~ItemSelectionProcess() {
	if (_instance == this)
		_instance = nullptr;
}

void ItemSelectionProcess::run() {
#ifdef TEMPLAR
	// Templar: keep the selection on the nearest searchable item. A nearer
	// item takes over only once it has been nearer (by a few pixels) for the
	// stickiness time, so the marker doesn't jump between two items as the
	// Silencer walks past them. An item picked with the search button stays
	// selected until it is out of reach.
	syncHighlight();
	const Templar::SearchSettings &s = Templar::searchSettings();
	if (!s.autoTarget) {
		if (_selectedItem && !_manual)
			setSelection(nullptr, false, "auto-target off");
		_pending = 0;
		return;
	}
	if (!searchAllowed()) {
		if (_selectedItem)
			setSelection(nullptr, false, "no control");
		_pending = 0;
		return;
	}

	Common::Array<Item *> candidates;
	findCandidates(candidates, _selectedItem, false);

	Item *current = nullptr;
	Item *best = nullptr;
	int32 bestDist = 0;
	for (Item *c : candidates) {
		if (c->getObjId() == _selectedItem)
			current = c;
		const int32 d = distanceTo(c);
		if (!best || d < bestDist || (d == bestDist && c->getObjId() < best->getObjId())) {
			best = c;
			bestDist = d;
		}
	}

	if (current && _manual) {
		_pending = 0;
		return;
	}
	if (!best) {
		if (_selectedItem)
			setSelection(nullptr, false, "out of reach");
		_pending = 0;
		return;
	}
	if (!current) {
		setSelection(best, false, _selectedItem ? "previous out of reach" : "nearest");
		_pending = 0;
		return;
	}
	if (best == current) {
		_pending = 0;
		return;
	}

	// Another item is nearer. Ignore it unless it is clearly nearer...
	static const double kNearerBy = 8.0; // world units (2 screen pixels)
	if (sqrt((double)distanceTo(current)) - sqrt((double)bestDist) < kNearerBy) {
		_pending = 0;
		return;
	}
	// ...and the current item has not been the nearest for the stickiness
	// time. (The clock keeps running if a third item becomes the nearer one,
	// so walking quickly past a row of items doesn't leave the marker behind.)
	const uint32 now = Kernel::get_instance()->getTickNum();
	if (!_pending) {
		_pendingSince = now;
		Templar::logEvent("tick %u: search nearer %u shape 0x%x, waiting", now, best->getObjId(), best->getShape());
	}
	_pending = best->getObjId();
	const uint32 stickyTicks = s.stickyMs * Kernel::TICKS_PER_SECOND / 1000;
	if (now - _pendingSince >= stickyTicks) {
		setSelection(best, false, "nearer");
		_pending = 0;
	}
#endif
}

#ifdef TEMPLAR
bool ItemSelectionProcess::searchAllowed() const {
	const Ultima8Engine *engine = Ultima8Engine::get_instance();
	const MainActor *mainactor = getMainActor();
	return engine && mainactor && World::get_instance()->getCurrentMap() &&
		!engine->isAvatarInStasis() && engine->isAvatarControlled() && !mainactor->isDead();
}

int32 ItemSelectionProcess::distanceTo(const Item *item) const {
	const MainActor *mainactor = getMainActor();
	if (!mainactor || !item)
		return 0x7fffffff;
	const Point3 a = mainactor->getCentre();
	const Point3 c = item->getCentre();
	const int32 dx = c.x - a.x, dy = c.y - a.y, dz = c.z - a.z;
	return dx * dx + dy * dy + dz * dz;
}

void ItemSelectionProcess::findCandidates(Common::Array<Item *> &out, ObjId keep, bool sorted) {
	out.clear();
	MainActor *mainactor = getMainActor();
	CurrentMap *currentmap = World::get_instance()->getCurrentMap();
	if (!mainactor || !currentmap)
		return;

	const Point3 pt = mainactor->getCentre();
	const int32 az = mainactor->getZ();

	UCList uclist(2);
	LOOPSCRIPT(script, LS_TOKEN_TRUE); // we want all items
	currentmap->areaSearch(&uclist, script, sizeof(script), mainactor, 0x200, false);

	for (unsigned int i = 0; i < uclist.getSize(); ++i) {
		Item *item = getItem(uclist.getuint16(i));
		if (!item)
			continue;
		// The same test as selectNextItem (the game's own).
		const ShapeInfo *info = item->getShapeInfo();
		if (item->hasFlags(Item::FLG_HANGING))
			continue;
		const uint16 family = item->getFamily();
		if (!(item->getShape() == 0x4ed || family == ShapeInfo::SF_CRUWEAPON ||
			  family == ShapeInfo::SF_CRUAMMO || family == ShapeInfo::SF_CRUBOMB ||
			  family == ShapeInfo::SF_CRUINVITEM ||
			  (info && (info->_flags & ShapeInfo::SI_CRU_SELECTABLE))))
			continue;

		// The current selection gets a little more reach, so an item at the
		// edge doesn't flicker on and off as the Silencer moves.
		const int32 slack = (keep && item->getObjId() == keep) ? 0x20 : 0;
		const Point3 c = item->getCentre();
		const int32 iz = item->getZ();
		if (abs(c.x - pt.x) > 0x100 + slack || abs(c.y - pt.y) > 0x100 + slack ||
			(iz - az) >= 0x50 + slack / 4 || (az - iz) >= 0x18 + slack / 4)
			continue;
		out.push_back(item);
	}

	if (sorted) {
		// Nearest first; ties by object number so the order is stable.
		for (uint i = 1; i < out.size(); i++) {
			Item *it = out[i];
			const int32 d = distanceTo(it);
			int j = (int)i - 1;
			while (j >= 0) {
				const int32 dj = distanceTo(out[j]);
				if (dj < d || (dj == d && out[j]->getObjId() < it->getObjId()))
					break;
				out[j + 1] = out[j];
				j--;
			}
			out[j + 1] = it;
		}
	}
}

void ItemSelectionProcess::setSelection(Item *item, bool manual, const char *why) {
	const uint32 tick = Kernel::get_instance()->getTickNum();
	if (item)
		Templar::logEvent("tick %u: search %s %u shape 0x%x (%s)", tick, manual ? "manual" : "auto",
			item->getObjId(), item->getShape(), why);
	else if (_selectedItem)
		Templar::logEvent("tick %u: search none (%s)", tick, why);
	_selectedItem = 0; // already logged
	clearSelection();
	if (item) {
		putItemSelectionOnItem(item);
		_manual = manual;
	}
}

static ObjId createSelectorSprite(const Point3 &pt) {
	Item *sprite = ItemFactory::createItem(SELECTOR_SHAPE, 0, 0, Item::FLG_DISPOSABLE,
										   0, 0, Item::EXT_SPRITE, true);
	sprite->move(pt);
	return sprite->getObjId();
}

void ItemSelectionProcess::syncHighlight() {
	if (!_selectedItem)
		return;
	Item *item = getItem(_selectedItem);
	if (!item) {
		// The item went away (picked up, destroyed, or a new map).
		setSelection(nullptr, false, "item gone");
		return;
	}
	const bool outline = Templar::searchSettings().highlight == Templar::kHighlightOutline;
	Item *sprite = _spriteId ? getItem(_spriteId) : nullptr;
	if (outline && sprite) {
		sprite->destroy();
		_spriteId = 0;
	} else if (!outline && !sprite) {
		// Also puts it back if the sprite was cleaned up.
		_spriteId = createSelectorSprite(item->getCentre());
	}
}
#endif

bool ItemSelectionProcess::selectNextItem(bool grab) {
	MainActor *mainactor = getMainActor();
	CurrentMap *currentmap = World::get_instance()->getCurrentMap();

	if (!mainactor || !currentmap)
		return false;

	Point3 pt = mainactor->getCentre();
	_ax = pt.x;
	_ay = pt.y;
	_az = mainactor->getZ();

#ifdef TEMPLAR
	// Templar: the search button steps through every item in reach, nearest
	// first when the auto-target is on. (ScummVM's loop below only ever
	// reaches the first two.) Grabbing is unchanged.
	if (!grab) {
		Common::Array<Item *> candidates;
		findCandidates(candidates, _selectedItem, Templar::searchSettings().autoTarget);
		if (candidates.empty()) {
			AudioProcess *audio = AudioProcess::get_instance();
			uint16 sfxno = GAME_IS_REGRET ? SELECT_FAILED_SFX_REGRET : SELECT_FAILED_SFX_REMORSE;
			if (audio && !audio->isSFXPlaying(sfxno))
				audio->playSFX(sfxno, 0x10, 0, 1);
			setSelection(nullptr, false, "nothing in reach");
			return false;
		}
		uint next = 0;
		for (uint i = 0; i < candidates.size(); i++) {
			if (candidates[i]->getObjId() == _selectedItem) {
				next = (i + 1) % candidates.size();
				break;
			}
		}
		// Nothing else in reach to step to: the "beeboop" as for nothing at
		// all (Illuminerdi), the mark stays where it is.
		if (candidates[next]->getObjId() == _selectedItem) {
			AudioProcess *audio = AudioProcess::get_instance();
			uint16 sfxno = GAME_IS_REGRET ? SELECT_FAILED_SFX_REGRET : SELECT_FAILED_SFX_REMORSE;
			if (audio && !audio->isSFXPlaying(sfxno))
				audio->playSFX(sfxno, 0x10, 0, 1);
			Templar::logEvent("tick %u: search nothing else in reach", Kernel::get_instance()->getTickNum());
			return false;
		}
		setSelection(candidates[next], true, "search button");
		_pending = 0;
		return true;
	}
#endif

	UCList uclist(2);
	LOOPSCRIPT(script, LS_TOKEN_TRUE); // we want all items
	currentmap->areaSearch(&uclist, script, sizeof(script),
						   mainactor, 0x200, false);

	Common::Array<Item *> candidates;

	for (unsigned int i = 0; i < uclist.getSize(); ++i) {
		ObjId itemid = uclist.getuint16(i);
		Item *item = getItem(itemid);
		if (!item)
			continue;

		const ShapeInfo *info = item->getShapeInfo();

		// Maybe this can be done with a loopscript,
		// but this is how the game does it..
		if (item->hasFlags(Item::FLG_HANGING))
			continue;
		uint16 family = item->getFamily();
		if (item->getShape() == 0x4ed || family == ShapeInfo::SF_CRUWEAPON ||
			family == ShapeInfo::SF_CRUAMMO || family == ShapeInfo::SF_CRUBOMB ||
			family == ShapeInfo::SF_CRUINVITEM ||
			(info && (info->_flags & ShapeInfo::SI_CRU_SELECTABLE))) {

			Point3 c = item->getCentre();
			int32 iz = item->getZ();
			if (abs(c.x - _ax) > 0x100 || abs(c.y - _ay) > 0x100 ||
				(iz - _az) >= 0x50 || (_az - iz) >= 0x18)
				continue;

			candidates.push_back(item);
			if (grab) {
				const ShapeInfo *info_g = item->getShapeInfo();
				if (!info_g || !(info_g->_flags & ShapeInfo::SI_CRU_SELECTABLE)) {
					MainActor *actor = getMainActor();
					if (actor)
						actor->addItemCru(item, true);
				}
			}
		}
	}

	if (grab) {
		clearSelection();
		return false;
	}

	if (candidates.size() < 1) {
		AudioProcess *audio = AudioProcess::get_instance();
		assert(audio);
		// Play the "beeboop" selection failed sound.
		uint16 sfxno = GAME_IS_REGRET ? SELECT_FAILED_SFX_REGRET : SELECT_FAILED_SFX_REMORSE;
		if (!audio->isSFXPlaying(sfxno))
			audio->playSFX(sfxno, 0x10, 0, 1);
		clearSelection();
		return false;
	}
	Item *item = candidates[0];
	if (_selectedItem) {
		// Pick the next item
		int offset = 0;
		for (const auto *c : candidates) {
			ObjId num = c->getObjId();
			if (_selectedItem == num) {
				offset++;
				break;
			}
		}
		offset = offset % candidates.size();
		item = candidates[offset];
	}

	putItemSelectionOnItem(item);
	return true;
}

void ItemSelectionProcess::useSelectedItem() {
	if (!_selectedItem)
		return;
	Item *item = getItem(_selectedItem);
	if (item) {
		const ShapeInfo *info = item->getShapeInfo();
		if (info && (info->_flags & ShapeInfo::SI_CRU_SELECTABLE)) {
			item->callUsecodeEvent_use();
		} else {
			MainActor *actor = getMainActor();
			if (actor)
				actor->addItemCru(item, true);
		}
	}
	clearSelection();
}

void ItemSelectionProcess::avatarMoved() {
	if (!_selectedItem)
		return;
#ifdef TEMPLAR
	// With the auto-target on, run() decides when the selection changes.
	if (Templar::searchSettings().autoTarget)
		return;
#endif
	Item *item = getItem(_selectedItem);
	MainActor *mainactor = getMainActor();

	// Only clear if actor has moved a little
	if (item && mainactor) {
		Point3 a = mainactor->getCentre();
		uint32 range = MAX(abs(a.x - _ax), MAX(abs(a.y - _ay), abs(a.z - _az)));
		if (range > 16)
			clearSelection();
	}
}

void ItemSelectionProcess::clearSelection() {
#ifdef TEMPLAR
	// The outline highlight has no sprite, so clear the selection either way.
	if (_selectedItem)
		Templar::logEvent("tick %u: search none (cleared)", Kernel::get_instance()->getTickNum());
	_selectedItem = 0;
	_manual = false;
	_pending = 0;
	if (_spriteId) {
		Item *sprite = getItem(_spriteId);
		if (sprite)
			sprite->destroy();
		_spriteId = 0;
	}
	return;
#endif
	if (!getItemNum())
		return;
	Item *sprite = getItem(getItemNum());
	if (sprite) {
		sprite->destroy();
	}
	setItemNum(0);
	_selectedItem = 0;
}

void ItemSelectionProcess::putItemSelectionOnItem(Item *item) {
	assert(item);

	clearSelection();

	Point3 pt = item->getCentre();
	_selectedItem = item->getObjId();

#ifdef TEMPLAR
	// The outline is drawn by the item sorter; the triangles are a sprite.
	if (Templar::searchSettings().highlight != Templar::kHighlightOutline)
		_spriteId = createSelectorSprite(pt);
	return;
#endif
	Item *sprite = ItemFactory::createItem(SELECTOR_SHAPE, 0, 0, Item::FLG_DISPOSABLE,
										   0, 0, Item::EXT_SPRITE, true);
	sprite->move(pt);
	setItemNum(sprite->getObjId());
}

void ItemSelectionProcess::saveData(Common::WriteStream *ws) {
#ifdef TEMPLAR
	// Saves keep ScummVM's layout: the sprite is the process's item there.
	setItemNum(_spriteId);
	Process::saveData(ws);
	setItemNum(0);
#else
	Process::saveData(ws);
#endif
	ws->writeUint16LE(_selectedItem);
	ws->writeSint32LE(_ax);
	ws->writeSint32LE(_ay);
	ws->writeSint32LE(_az);
}

bool ItemSelectionProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;

	_selectedItem = rs->readUint16LE();
	_ax = rs->readSint32LE();
	_ay = rs->readSint32LE();
	_az = rs->readSint32LE();
	_type = 1; // should be persistent but older savegames may not know that.
#ifdef TEMPLAR
	_spriteId = getItemNum();
	setItemNum(0);
#endif
	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
