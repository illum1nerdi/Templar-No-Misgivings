/* Templar: No Misgivings
 *
 * The Silencer's loadout and the rebel base storage locker (see loadout.h).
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

#include "game/loadout.h"

#include "common/config-manager.h"
#include "common/stream.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/world/weapon_info.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/filesys/raw_archive.h"
#include "ultima/ultima8/world/fire_type.h"

namespace Templar {

using namespace Ultima::Ultima8;

const char *const kLockerSaveMember = "TPLLOCKER";
static const uint32 kLockerVersion = 1;

// The rebel base (CruAvatarMoverProcess uses the same number).
static const int kRebelBaseMap = 40;
static const uint16 kCreditsShape = 0x4ed;
static const uint16 kMedikitShape = 0x351; // MainActor::useMedikit

static Locker g_locker;

Locker &locker() {
	return g_locker;
}

void lockerReset() {
	g_locker = Locker();
}

static void writeList(Common::WriteStream *ws, const Common::Array<StoredItem> &l) {
	ws->writeUint16LE(l.size());
	for (const StoredItem &e : l) {
		ws->writeUint16LE(e.shape);
		ws->writeUint16LE(e.quality);
	}
}

static bool readList(Common::ReadStream *rs, Common::Array<StoredItem> &l, uint max) {
	uint n = rs->readUint16LE();
	if (rs->eos() || n > max)
		return false;
	for (uint i = 0; i < n; i++) {
		StoredItem e;
		e.shape = rs->readUint16LE();
		e.quality = rs->readUint16LE();
		l.push_back(e);
	}
	return !rs->eos() && !rs->err();
}

void lockerSave(Common::WriteStream *ws) {
	ws->writeUint32LE(kLockerVersion);
	writeList(ws, g_locker.weapons);
	writeList(ws, g_locker.items);
}

void lockerLoad(Common::ReadStream *rs) {
	lockerReset();
	if (!rs)
		return;
	uint32 version = rs->readUint32LE();
	if (rs->eos() || version < 1)
		return;
	Locker l;
	if (readList(rs, l.weapons, kLockerWeaponSlots) && readList(rs, l.items, kLockerItemSlots))
		g_locker = l;
}

bool atRebelBase() {
	if (ConfMan.hasKey("templar_storage_anywhere") && ConfMan.getBool("templar_storage_anywhere"))
		return true;
	MainActor *av = getMainActor();
	return av && av->getMapNum() == kRebelBaseMap;
}

static const ShapeInfo *infoFor(uint16 shape) {
	GameData *gd = GameData::get_instance();
	if (!gd || !gd->getMainShapes())
		return nullptr;
	return gd->getMainShapes()->getShapeInfo(shape);
}

static int familyOf(uint16 shape) {
	const ShapeInfo *si = infoFor(shape);
	return si ? si->_family : -1;
}

void carriedWeapons(Common::Array<Item *> &out) {
	out.clear();
	MainActor *av = getMainActor();
	if (av)
		av->getItemsWithShapeFamily(out, ShapeInfo::SF_CRUWEAPON, true);
}

void carriedItems(Common::Array<Item *> &out) {
	out.clear();
	MainActor *av = getMainActor();
	if (!av)
		return;
	// The order the item box cycles them, then ammo.
	av->getItemsWithShapeFamily(out, ShapeInfo::SF_CRUINVITEM, true);
	av->getItemsWithShapeFamily(out, ShapeInfo::SF_CRUBOMB, true);
	Item *credits = av->getFirstItemWithShape(kCreditsShape, true);
	if (credits)
		out.push_back(credits);
	av->getItemsWithShapeFamily(out, ShapeInfo::SF_CRUAMMO, true);
}

int medikitCount() {
	MainActor *av = getMainActor();
	if (!av)
		return 0;
	Common::Array<Item *> items;
	av->getItemsWithShapeFamily(items, ShapeInfo::SF_CRUINVITEM, true);
	int n = 0;
	for (const Item *it : items)
		if (it->getShape() == kMedikitShape)
			n += it->getQuality();
	return n;
}

int carryLimit(uint16 shape) {
	// MainActor::addItemCru's limits.
	if (shape == kCreditsShape)
		return 64000;
	if (familyOf(shape) == ShapeInfo::SF_CRUAMMO)
		return 0x14;
	if (shape == 0x560)
		return 0x14;
	return 10;
}

bool isAmmo(uint16 shape) {
	return familyOf(shape) == ShapeInfo::SF_CRUAMMO;
}

bool isStackable(uint16 shape) {
	int f = familyOf(shape);
	return f == ShapeInfo::SF_CRUAMMO || f == ShapeInfo::SF_CRUBOMB || f == ShapeInfo::SF_CRUINVITEM ||
	       shape == kCreditsShape;
}

int stackCount(uint16 shape, uint16 quality) {
	if (!isStackable(shape))
		return 0;
	// Tools that are never used up (datalink, scanner, shields) still count 1.
	return quality;
}

static const WeaponInfo *weaponInfo(uint16 shape) {
	const ShapeInfo *si = infoFor(shape);
	return si ? si->_weaponInfo : nullptr;
}

int weaponRounds(const Item *weapon) {
	const WeaponInfo *wi = weapon ? weaponInfo(weapon->getShape()) : nullptr;
	if (!wi || wi->_ammoType == 0)
		return -1;
	return weapon->getQuality();
}

int weaponClips(const Item *weapon) {
	const WeaponInfo *wi = weapon ? weaponInfo(weapon->getShape()) : nullptr;
	if (!wi || wi->_ammoType == 0)
		return -1;
	MainActor *av = getMainActor();
	Item *ammo = av ? av->getFirstItemWithShape(wi->_ammoShape, true) : nullptr;
	return ammo ? ammo->getQuality() : 0;
}

bool weaponStats(uint16 shape, WeaponStats &out) {
	const WeaponInfo *wi = weaponInfo(shape);
	if (!wi || familyOf(shape) != ShapeInfo::SF_CRUWEAPON)
		return false;
	out = WeaponStats();
	const FireType *ft = GameData::get_instance()->getFireType(wi->_damageType);
	if (ft) {
		out.minDamage = ft->getMinDamage();
		out.maxDamage = ft->getMaxDamage();
		out.shots = MAX<int>(1, ft->getNumShots());
		out.range = ft->getRange();
	}
	out.clipSize = wi->_ammoType ? wi->_clipSize : 0;
	out.energy = wi->_energyUse;
	out.shotDelay = wi->_shotDelay;
	return true;
}

Common::String itemName(uint16 shape) {
	if (shape == kCreditsShape)
		return "CREDITS";
	const WeaponInfo *wi = weaponInfo(shape);
	return wi ? wi->_name : Common::String();
}

bool itemIcon(uint16 shape, uint16 &gumpShape, uint16 &gumpFrame) {
	const WeaponInfo *wi = weaponInfo(shape);
	if (!wi)
		return false;
	gumpShape = wi->_displayGumpShape;
	gumpFrame = wi->_displayGumpFrame;
	return true;
}

char keycardLetter(int id) {
	using namespace Ultima::Ultima8;
	static int cachedMap = -1;
	static Common::Array<uint8> ids;
	World *world = World::get_instance();
	GameData *gd = GameData::get_instance();
	if (!world || !world->getCurrentMap() || !gd || !gd->getFixed())
		return '?';
	const int map = world->getCurrentMap()->getNum();
	if (map != cachedMap) {
		cachedMap = map;
		ids.clear();
		// The map's own item file (16-byte records: shape at 5, quality at 10).
		Common::SeekableReadStream *rs = gd->getFixed()->get_datasource(map);
		if (rs) {
			uint8 rec[16];
			bool seen[256] = {};
			while (rs->read(rec, 16) == 16) {
				const uint16 shape = rec[5] | (rec[6] << 8);
				if (shape == 0x111 || shape == 0x31d || shape == 0x31e)
					seen[rec[10]] = true;
			}
			delete rs;
			for (int i = 0; i < 256; i++)
				if (seen[i])
					ids.push_back(i);
		}
	}
	for (uint i = 0; i < ids.size() && i < 26; i++)
		if (ids[i] == id)
			return 'A' + i;
	return '?';
}

void equipWeapon(Item *weapon) {
	MainActor *av = getMainActor();
	if (av && weapon)
		av->setActiveWeapon(weapon->getObjId());
}

void selectInvItem(Item *item) {
	MainActor *av = getMainActor();
	if (av && item && familyOf(item->getShape()) != ShapeInfo::SF_CRUAMMO)
		av->setActiveInvItem(item->getObjId());
}

void useItem(Item *item) {
	MainActor *av = getMainActor();
	if (av && item && familyOf(item->getShape()) != ShapeInfo::SF_CRUAMMO)
		av->useItemFromLoadout(item);
}

bool canDropWeapon(const Item *weapon) {
	MainActor *av = getMainActor();
	if (!av || !weapon || familyOf(weapon->getShape()) != ShapeInfo::SF_CRUWEAPON || weapon->getParent() != av->getObjId())
		return false;
	// MainActor::dropWeapon's rule: no dropping the pistol on the easier difficulties.
	return !(weapon->getShape() == 0x32e && World::get_instance()->getGameDifficulty() < 2);
}

bool dropCarriedWeapon(Item *weapon) {
	if (!canDropWeapon(weapon))
		return false;
	MainActor *av = getMainActor();
	if (weapon->getObjId() == av->getActiveWeapon()) {
		av->dropWeapon();
		return weapon->getParent() != av->getObjId();
	}
	av->removeItem(weapon);
	weapon->move(av->getLocation());
	return true;
}

int storeCarried(Item *item, int count) {
	MainActor *av = getMainActor();
	if (!av || !item)
		return 0;
	const uint16 shape = item->getShape();
	const uint16 q = item->getQuality();

	if (familyOf(shape) == ShapeInfo::SF_CRUWEAPON) {
		if (g_locker.weapons.size() >= kLockerWeaponSlots)
			return 0;
		StoredItem e;
		e.shape = shape;
		e.quality = q;
		g_locker.weapons.push_back(e);
		const bool active = av->getActiveWeapon() == item->getObjId();
		if (active)
			av->nextWeapon();
		item->destroy();
		// It was his only weapon: nextWeapon() picked it again.
		if (active && !getItem(av->getActiveWeapon()))
			av->setActiveWeapon(0);
		return 1;
	}

	int n = count < 0 ? q : MIN<int>(count, q);
	if (n <= 0)
		return 0;
	// Join a stack of the same thing, or take a free slot.
	StoredItem *stack = nullptr;
	for (StoredItem &e : g_locker.items)
		if (e.shape == shape && e.quality < kLockerStackMax)
			stack = &e;
	if (stack) {
		n = MIN<int>(n, kLockerStackMax - stack->quality);
		stack->quality += n;
	} else {
		if (g_locker.items.size() >= kLockerItemSlots)
			return 0;
		StoredItem e;
		e.shape = shape;
		e.quality = n;
		g_locker.items.push_back(e);
	}
	if (n >= q) {
		const ObjId id = item->getObjId();
		item->destroy();
		if (id == av->getActiveInvItem())
			av->nextInvItem();
	} else {
		item->setQuality(q - n);
		item->callUsecodeEvent_combine();
	}
	return n;
}

int takeStored(bool weapon, int index, int count) {
	MainActor *av = getMainActor();
	Common::Array<StoredItem> &list = weapon ? g_locker.weapons : g_locker.items;
	if (!av || index < 0 || index >= (int)list.size())
		return 0;
	StoredItem e = list[index];

	if (weapon) {
		// The original limit: one of each weapon.
		if (av->getFirstItemWithShape(e.shape, true))
			return 0;
		Item *item = ItemFactory::createItem(e.shape, 0, e.quality, 0, 0, 0, 0, true);
		if (!item)
			return 0;
		item->moveToContainer(av);
		if (!av->getActiveWeapon())
			av->setActiveWeapon(item->getObjId());
		list.remove_at(index);
		return 1;
	}

	int n = count < 0 ? e.quality : MIN<int>(count, e.quality);
	const int limit = carryLimit(e.shape);
	Item *existing = av->getFirstItemWithShape(e.shape, true);
	if (existing) {
		n = MIN<int>(n, limit - existing->getQuality());
		if (n <= 0)
			return 0;
		existing->setQuality(existing->getQuality() + n);
		existing->callUsecodeEvent_combine();
	} else {
		n = MIN(n, limit);
		if (n <= 0)
			return 0;
		Item *item = ItemFactory::createItem(e.shape, 0, n, 0, 0, 0, 0, true);
		if (!item)
			return 0;
		item->moveToContainer(av);
		item->callUsecodeEvent_combine();
		const int f = familyOf(e.shape);
		if (!av->getActiveInvItem() && (f == ShapeInfo::SF_CRUINVITEM || f == ShapeInfo::SF_CRUBOMB))
			av->setActiveInvItem(item->getObjId());
	}
	if (n >= e.quality)
		list.remove_at(index);
	else
		list[index].quality -= n;
	return n;
}

} // End of namespace Templar
