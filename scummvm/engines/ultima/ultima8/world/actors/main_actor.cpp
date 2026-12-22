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

#include "ultima/ultima8/world/actors/main_actor.h"

#include "ultima/ultima.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/audio/music_process.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/anim_dat.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gfx/wpn_ovlay_dat.h"
#include "ultima/ultima8/gumps/cru_pickup_area_gump.h"
#include "ultima/ultima8/kernel/delay_process.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/usecode/uc_list.h"
#include "ultima/ultima8/usecode/uc_machine.h"
#ifdef TEMPLAR
#include "game/templar-search.h"
#include "ultima/ultima8/usecode/uc_process.h"
#include "ultima/ultima8/usecode/usecode.h"
#endif
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/world/actors/avatar_death_process.h"
#include "ultima/ultima8/world/actors/avatar_gravity_process.h"
#include "ultima/ultima8/world/actors/teleport_to_egg_process.h"
#include "ultima/ultima8/world/camera_process.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/fire_type.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/loop_script.h"
#include "ultima/ultima8/world/sprite_process.h"
#include "ultima/ultima8/world/target_reticle_process.h"
#include "ultima/ultima8/world/teleport_egg.h"
#include "ultima/ultima8/world/world.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(MainActor)

ShapeInfo *MainActor::_kneelingShapeInfo = nullptr;

MainActor::MainActor() : _justTeleported(false), _accumStr(0), _accumDex(0),
	_accumInt(0), _cruBatteryType(ChemicalBattery), _keycards(0),
	_activeInvItem(0), _shieldType(0), _shieldSpriteProc(0) {
}

MainActor::~MainActor() {
	if (_kneelingShapeInfo) {
		delete _kneelingShapeInfo;
		_kneelingShapeInfo = nullptr;
	}
}

GravityProcess *MainActor::ensureGravityProcess() {
	AvatarGravityProcess *p;
	if (_gravityPid) {
		p = dynamic_cast<AvatarGravityProcess *>(
		        Kernel::get_instance()->getProcess(_gravityPid));
	} else {
		p = new AvatarGravityProcess(this, 0);
		Kernel::get_instance()->addProcess(p);
		p->init();
	}
	assert(p);
	return p;
}

bool MainActor::CanAddItem(Item *item, bool checkwghtvol) {

	if (!Actor::CanAddItem(item, checkwghtvol)) return false;
	if (item->getParent() == _objId) return true; // already in here

	// now check 'equipment slots'
	// we can have one item of each equipment type, plus one backpack

	if (GAME_IS_U8) {
		const unsigned int backpack_shape = 529; //!! *cough* constant
		uint32 equiptype = item->getShapeInfo()->_equipType;
		bool backpack = (item->getShape() == backpack_shape);

		// valid item type?
		if (equiptype == ShapeInfo::SE_NONE && !backpack) return false;

		for (const auto *i : _contents) {
			uint32 cet = i->getShapeInfo()->_equipType;
			bool cbackpack = (i->getShape() == backpack_shape);

			// already have an item with the same equiptype
			if (cet == equiptype || (cbackpack && backpack)) return false;
		}
	} else if (GAME_IS_CRUSADER) {
		// TODO: Enforce the number of slots by family here (weapon / ammo / other)
		// For now just enforce no limit.
		return true;
	}

	return true;
}

bool MainActor::addItem(Item *item, bool checkwghtvol) {
	if (!Actor::addItem(item, checkwghtvol)) return false;

	item->setFlag(FLG_EQUIPPED);

	uint32 equiptype = item->getShapeInfo()->_equipType;
	item->setZ(equiptype);

	return true;
}

int16 MainActor::addItemCru(Item *item, bool showtoast) {
	// This code is a little ugly, it's a somewhat close
	// re-implementation of the original and could do
	// with some cleanup.

	if (!item || !item->getShape())
		return 0;

	int shapeno = item->getShape();
	Point3 pt = getLocation();

	CruPickupAreaGump *pickupArea = CruPickupAreaGump::get_instance();
	assert(pickupArea);

	if (shapeno == 0x4ed) {
		Item *credits = getFirstItemWithShape(shapeno, true);
		if (credits) {
			uint16 q = item->getQuality();
			uint32 newq = credits->getQuality() + q;
			if (newq > 64000)
				newq = 64000;
			credits->setQuality(newq);
			credits->callUsecodeEvent_combine();
			if (showtoast)
				pickupArea->addPickup(item, true);
			item->destroy();
		} else {
#ifdef TEMPLAR
			if (!cruSlotFree(item))
				return 0;
#endif
			item->setFrame(0);
			item->moveToContainer(this);
#ifdef TEMPLAR
			// Templar: the original selects every newly added inventory item
			// (13e8:0330 calls 10e8:3671, the active item setter, unconditionally).
			setActiveInvItem(item->getObjId());
#else
			if (!_activeInvItem)
				_activeInvItem = item->getObjId();
#endif
			if (showtoast)
				pickupArea->addPickup(item, true);
		}
		return 1;
	}

	switch (static_cast<ShapeInfo::SFamily>(item->getShapeInfo()->_family)) {
	case ShapeInfo::SF_CRUWEAPON: {	// 0xa
		Item *weapon = getFirstItemWithShape(shapeno, true);
		if (!weapon) {
#ifdef TEMPLAR
			if (!cruSlotFree(item))
				break;
#endif
			// New weapon. Add it.
			const WeaponInfo *winfo = item->getShapeInfo()->_weaponInfo;
			assert(winfo);
			if (winfo->_ammoType == 0) {
				item->setQuality(0);
				item->callUsecodeEvent_combine();
			} else {
				item->setQuality(winfo->_clipSize);
			}
#ifdef TEMPLAR
			// Only for an item outside the map: setting the location of one
			// still in a map chunk list made moveToContainer look for it in
			// the wrong chunk, so it stayed in the list while carried (and a
			// map change then wrote the carried weapon back into the map).
			if (!item->hasExtFlags(Item::EXT_INCURMAP))
				item->setLocation(pt);
#else
			item->setLocation(pt);
#endif
			item->moveToContainer(this);
			if (!_activeWeapon)
				_activeWeapon = item->getObjId();
			if (showtoast)
				pickupArea->addPickup(item, false);
#ifdef TEMPLAR
			// 13e8:0330 reports a new weapon as taken (ScummVM returned 0).
			return 1;
#endif
		}
		break;
	}
	case ShapeInfo::SF_CRUAMMO:	{	// 0xb
		Item *ammo = getFirstItemWithShape(shapeno, true);
		if (!ammo) {
#ifdef TEMPLAR
			if (!cruSlotFree(item))
				break;
#endif
			// don't have this ammo yet, add it
			item->setQuality(1);
			item->callUsecodeEvent_combine();
			item->moveToContainer(this);
			if (showtoast)
				pickupArea->addPickup(item, false);
			return 1;
		} else {
			// already have this, add some ammo.
			uint16 q = ammo->getQuality();
			if (q < 0x14) {
				ammo->setQuality(q + 1);
				ammo->callUsecodeEvent_combine();
				if (showtoast)
					pickupArea->addPickup(item, false);
				item->destroy();
				return 1;
			}
		}
		break;
	}
	case ShapeInfo::SF_CRUBOMB:		// 0xc
	case ShapeInfo::SF_CRUINVITEM:	// 0xd
		if (shapeno == 0x111) {
#ifdef TEMPLAR
			addKeycard(item->getQuality() & 0xff, item->getFrame());
#else
			addKeycard(item->getQuality() & 0xff);
#endif
			if (showtoast) {
				pickupArea->addPickup(item, false);
			}
			item->destroy();
			return 1;
		} else if ((shapeno == 0x3a2) || (shapeno == 0x3a3) || (shapeno == 0x3a4)) {
			// Batteries
			if (showtoast)
				pickupArea->addPickup(item, false);
			item->destroy();
			int plusenergy = 0;
			CruBatteryType oldbattery = _cruBatteryType;
			if (shapeno == 0x3a2) {
				if (oldbattery == NoBattery) {
					setBatteryType(ChemicalBattery);
				} else {
					plusenergy = 0x9c4;
				}
			} else if (shapeno == 0x3a4) {
				if (oldbattery < FissionBattery) {
					setBatteryType(FissionBattery);
				} else {
					plusenergy = 5000;
				}
			} else if (shapeno == 0x3a3) {
				if (oldbattery < FusionBattery) {
					setBatteryType(FusionBattery);
				} else {
					plusenergy = 10000;
				}
			}
			if (plusenergy) {
				int newenergy = getMana() + plusenergy;
				if (newenergy > getMaxEnergy())
					newenergy = getMaxEnergy();
				setMana(newenergy);
			}
			return 1;
		} else {
			Item *existing = getFirstItemWithShape(shapeno, true);
			if (!existing) {
				// Shields. Note, these are the same in Remorse and Regret.
				if ((shapeno == 0x52e) || (shapeno == 0x52f) || (shapeno == 0x530)) {
					uint16 shieldtype;
					switch (shapeno) {
						default:
						case 0x52e:
							shieldtype = 1;
							break;
						case 0x52f:
							shieldtype = 2;
							break;
						case 0x530:
							shieldtype = 3;
							break;
					}
					if (_shieldType < shieldtype) {
						_shieldType = shieldtype;
					}
					if (showtoast)
						pickupArea->addPickup(item, false);
					item->destroy();
					return 1;
				} else {
#ifdef TEMPLAR
					if (!cruSlotFree(item))
						break;
#endif
					item->setFrame(0);
					item->setQuality(1);
					item->callUsecodeEvent_combine();
					item->moveToContainer(this);
					if (showtoast)
						pickupArea->addPickup(item, true);
#ifdef TEMPLAR
					// Templar: as in the original, a new inventory item becomes the selected one.
					setActiveInvItem(item->getObjId());
#else
					if (!_activeInvItem)
						_activeInvItem = item->getObjId();
#endif
					return 1;
				}
			} else {
				// Already have this item..
				if ((shapeno == 0x52e) || (shapeno == 0x52f) || (shapeno == 0x530)) {
					// shields, already have one, destroy the new one.
					item->destroy();
					return 1;
				} else if (shapeno == 0x560) {
					uint16 q = existing->getQuality();
					if (q < 0x14) {
						existing->setQuality(q + 1);
						existing->callUsecodeEvent_combine();
						item->setQuality(1); // Count of picked up item is always 1
						if (showtoast)
							pickupArea->addPickup(item, true);
						item->destroy();
						return 1;
					}
				} else {
					uint16 q = existing->getQuality();
					if (q < 10) {
						existing->setQuality(q + 1);
						existing->callUsecodeEvent_combine();
						item->setQuality(1); // Count of picked up item is always 1
						if (showtoast)
							pickupArea->addPickup(item, true);
						item->destroy();
						return 1;
					}
				}
			}
		}
		break;
	default:
		break;
	}

	return 0;
}

#ifdef TEMPLAR
static int cruSlotKind(const Item *item) {
	// 0 weapon, 1 ammo, 2 other (bombs, inventory items, credits), -1 none
	if (item->getShape() == 0x4ed)
		return 2;
	switch (item->getShapeInfo()->_family) {
	case ShapeInfo::SF_CRUWEAPON:
		return 0;
	case ShapeInfo::SF_CRUAMMO:
		return 1;
	case ShapeInfo::SF_CRUBOMB:
	case ShapeInfo::SF_CRUINVITEM:
		return 2;
	default:
		return -1;
	}
}

bool MainActor::cruSlotFree(const Item *item) const {
	// 13e8:0330 finds a free NPC record slot (10e8:2afb weapons 1-5,
	// 2b25 ammo 6-10, 2b5a the rest 11-25) and refuses the pickup when
	// there is none. ScummVM had no limit (its TODO).
	static const int kSlots[3] = { 5, 5, 15 };
	const int kind = cruSlotKind(item);
	if (kind < 0)
		return true;
	int used = 0;
	for (const Item *i : _contents)
		if (i != item && cruSlotKind(i) == kind)
			used++;
	return used < kSlots[kind];
}

void MainActor::cruSyncSlots(uint16 *slots, int n, int kind) {
	// The original keeps each carried weapon in an NPC record slot 1-5 and
	// each item of the "other" kind in a slot 11-25 (13e8:0330 takes the
	// first free one: 10e8:2afb weapons, 10e8:2b5a the rest). Free the
	// slots of items he no longer carries, then give new items the first
	// free slot, in the order he picked them up.
	for (int s = 0; s < n; s++) {
		const Item *it = slots[s] ? getItem(slots[s]) : nullptr;
		if (!it || it->getParent() != getObjId() || cruSlotKind(it) != kind)
			slots[s] = 0;
	}
	for (const Item *i : _contents) {
		if (cruSlotKind(i) != kind)
			continue;
		const uint16 id = i->getObjId();
		bool slotted = false;
		for (int s = 0; s < n && !slotted; s++)
			slotted = slots[s] == id;
		for (int s = 0; s < n && !slotted; s++) {
			if (!slots[s]) {
				slots[s] = id;
				slotted = true;
			}
		}
	}
}

void MainActor::cruSyncInvSlots() {
	cruSyncSlots(_cruInvSlots, 15, 2);
}

int MainActor::cruWeaponSlotOf(uint16 id) {
	if (!id)
		return 0;
	cruSyncSlots(_cruWpnSlots, 5, 0);
	for (int s = 0; s < 5; s++)
		if (_cruWpnSlots[s] == id)
			return s + 1;
	return 0;
}

int MainActor::cruInvSlotOf(uint16 id) {
	if (!id)
		return 0;
	cruSyncInvSlots();
	for (int s = 0; s < 15; s++)
		if (_cruInvSlots[s] == id)
			return s + 11;
	return 0;
}

void MainActor::setActiveInvItem(uint16 id) {
	_activeInvItem = id;
	_cruActiveInvSlot = static_cast<uint8>(cruInvSlotOf(id));
}
#endif

bool MainActor::removeItemCru(Item *item) {
	warning("TODO: Implement MainActor::removeItemCru");
	return false;
}

const ShapeInfo *MainActor::getShapeInfoFromGameInstance() const {
	const ShapeInfo *info = Item::getShapeInfoFromGameInstance();

	if (!(_actorFlags & ACT_KNEELING) || GAME_IS_U8)
		return info;

	// When kneeling in Crusader, return a modified shape with a lower height.
	if (!_kneelingShapeInfo) {
		_kneelingShapeInfo = new ShapeInfo();
		// Not great coupling here, we know most fields don't need filling out..
		_kneelingShapeInfo->_flags = info->_flags;
		_kneelingShapeInfo->_x = info->_x;
		_kneelingShapeInfo->_y = info->_y;
		_kneelingShapeInfo->_weight = info->_weight;
		_kneelingShapeInfo->_volume = info->_volume;
		_kneelingShapeInfo->_family = info->_family;
		_kneelingShapeInfo->_z = info->_z - 4;
	}

	return _kneelingShapeInfo;
}

#ifdef TEMPLAR
bool MainActor::_logShieldSprites = false;
#endif

void MainActor::move(int32 x, int32 y, int32 z) {
#ifdef TEMPLAR
	// CRUSADER.EXE 10a8:1df5 (the item move): when object 1 moves and the
	// big shield's zap sprite (1478:27eb) lives, the sprite moves by the same
	// offset (1138:0684), so it keeps its place beside him. ScummVM put it
	// on his position, losing the offset it was made with.
	const Point3 old = getLocation();
	Actor::move(x, y, z);
	if (_shieldSpriteProc != 0) {
		SpriteProcess *sprite = dynamic_cast<SpriteProcess *>(
			Kernel::get_instance()->getProcess(_shieldSpriteProc));
		if (sprite) {
			const Point3 sp = sprite->getPosition();
			sprite->move(sp.x + x - old.x, sp.y + y - old.y, sp.z + z - old.z);
		}
	}
#else
	Actor::move(x, y, z);
	if (_shieldSpriteProc != 0) {
		SpriteProcess *sprite = dynamic_cast<SpriteProcess *>(
			Kernel::get_instance()->getProcess(_shieldSpriteProc));
		if (sprite) {
			sprite->move(x, y, z);
		}
	}
#endif
}

void MainActor::teleport(int mapNum, int32 x, int32 y, int32 z) {
	World *world = World::get_instance();

	uint16 oldmap = getMapNum();

	// (attempt to) load the new map
	if (!world->switchMap(mapNum)) {
		warning("MainActor::teleport(): switchMap(%d) failed", mapNum);
		return;
	}

	Actor::teleport(mapNum, x, y, z);

	if (GAME_IS_CRUSADER && (x || y) && oldmap == mapNum) {
		// Keep the camera on the avatar (the snap process will update on next move)
		CameraProcess::GetCameraProcess()->moveToLocation(x, y, z);
	}

	_justTeleported = true;
}

// teleport to TeleportEgg
// NB: be careful when calling this from a process, as it might kill
// all running processes
void MainActor::teleport(int mapNum, int teleport_id) {
	int oldmap = getMapNum();
	Point3 old = getLocation();

	World *world = World::get_instance();
	CurrentMap *currentmap = world->getCurrentMap();

	debugC(kDebugActor, "MainActor::teleport(): teleporting to map %d, egg %d", mapNum, teleport_id);

	setMapNum(mapNum);

	// (attempt to) load the new map
	if (!world->switchMap(mapNum)) {
		warning("MainActor::teleport(): switchMap() failed");
		setMapNum(oldmap);
		return;
	}

	// find destination
	TeleportEgg *egg = currentmap->findDestination(teleport_id);
	if (!egg) {
		warning("MainActor::teleport(): destination egg not found");
		teleport(oldmap, old.x, old.y, old.z);
		return;
	}
	Point3 pt = egg->getLocation();

	debugC(kDebugActor, "Found destination: %d, %d, %d", pt.x, pt.y, pt.z);
	debugC(kDebugActor, "%s", egg->dumpInfo().c_str());

	if (GAME_IS_CRUSADER) {
		// Keep the camera on the avatar (the snap process will update on next move)
		// We don't add a new camera process here, as that would update the fast area
		// before the cachein calls above have run.
		CameraProcess::GetCameraProcess()->moveToLocation(pt);
	}

	Actor::teleport(mapNum, pt.x, pt.y, pt.z);

	_justTeleported = true;
}

uint16 MainActor::getDefenseType() const {
	uint16 type = 0;

	for (const auto *i : _contents) {
		uint32 frameNum = i->getFrame();
		const ShapeInfo *si = i->getShapeInfo();
		if (si->_armourInfo) {
			type |= si->_armourInfo[frameNum]._defenseType;
		}
	}

	return type;
}

uint32 MainActor::getArmourClass() const {
	uint32 armour = 0;

	for (const auto *i : _contents) {
		uint32 frameNum = i->getFrame();
		const ShapeInfo *si = i->getShapeInfo();
		if (si->_armourInfo) {
			armour += si->_armourInfo[frameNum]._armourClass;
		}
		if (si->_weaponInfo) {
			armour += si->_weaponInfo->_armourBonus;
		}
	}

	return armour;
}

int16 MainActor::getDefendingDex() const {
	int16 dex = getDex();

	Item *weapon = getItem(getEquip(ShapeInfo::SE_WEAPON));
	if (weapon) {
		const ShapeInfo *si = weapon->getShapeInfo();
		assert(si->_weaponInfo);
		dex += si->_weaponInfo->_dexDefendBonus;
	}

	if (dex <= 0) dex = 1;

	return dex;
}

int16 MainActor::getAttackingDex() const {
	int16 dex = getDex();

	Item *weapon = getItem(getEquip(ShapeInfo::SE_WEAPON));
	if (weapon) {
		const ShapeInfo *si = weapon->getShapeInfo();
		assert(si->_weaponInfo);
		dex += si->_weaponInfo->_dexAttackBonus;
	}

	return dex;
}

uint16 MainActor::getDamageType() const {
	Item *weapon = getItem(getEquip(ShapeInfo::SE_WEAPON));

	if (weapon) {
		// weapon equipped?

		const ShapeInfo *si = weapon->getShapeInfo();
		assert(si->_weaponInfo);

		return si->_weaponInfo->_damageType;
	}

	return Actor::getDamageType();
}

int MainActor::getDamageAmount() const {
	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
	int damage = 0;

	if (getLastAnim() == Animation::kick) {
		// kick

		int kick_bonus = 0;
		Item *legs = getItem(getEquip(ShapeInfo::SE_LEGS));
		if (legs) {
			const ShapeInfo *si = legs->getShapeInfo();
			assert(si->_armourInfo);
			kick_bonus = si->_armourInfo[legs->getFrame()]._kickAttackBonus;
		}

		damage = rs.getRandomNumber(getStr() / 2) + kick_bonus;

		return damage;

	}

	Item *weapon = getItem(getEquip(ShapeInfo::SE_WEAPON));


	if (weapon) {
		// weapon equipped?

		const ShapeInfo *si = weapon->getShapeInfo();
		assert(si->_weaponInfo);

		int base = si->_weaponInfo->_baseDamage;
		int mod = si->_weaponInfo->_damageModifier;

		damage = rs.getRandomNumber(mod) + base + getStr() / 5;

		return damage;
	}

	// no weapon?

	damage = rs.getRandomNumber(getStr() / 2) + 1;

	return damage;
}

void MainActor::setInCombat(int activity) {
	setActorFlag(ACT_INCOMBAT);
	if (GAME_IS_U8)
		MusicProcess::get_instance()->playCombatMusic(98); // CONSTANT!
}

void MainActor::clearInCombat() {
	clearActorFlag(ACT_INCOMBAT);
	if (GAME_IS_U8)
		MusicProcess::get_instance()->restoreMusic();
}

ProcId MainActor::die(uint16 damageType, uint16 damagePts, Direction srcDir) {
	ProcId animprocid = Actor::die(damageType, damagePts, srcDir);

	Ultima8Engine *app = Ultima8Engine::get_instance();
	assert(app);

	app->setAvatarInStasis(true);

	Process *deathproc = new AvatarDeathProcess();
	Kernel::get_instance()->addProcess(deathproc);

#ifdef TEMPLAR
	// Crusader: the original's DeathSilence process (1128:000e, made by the
	// killing hit in 1128:026b) plays "Silencer terminated" 181 ticks after
	// the hit (DOSBox-X), whatever the death animation does. ScummVM waited
	// for the animation, then 150 ticks.
	Process *delayproc = new DelayProcess(GAME_IS_CRUSADER ? AvatarDeathProcess::kCruDeathSoundDelay : 30 * 5);
	Kernel::get_instance()->addProcess(delayproc);
	Templar::logEvent("avatar dies tick %u", Kernel::get_instance()->getTickNum());

	Process *animproc = GAME_IS_CRUSADER ? nullptr : Kernel::get_instance()->getProcess(animprocid);
#else
	Process *delayproc = new DelayProcess(30 * 5); // 5 seconds
	Kernel::get_instance()->addProcess(delayproc);

	Process *animproc = Kernel::get_instance()->getProcess(animprocid);
#endif

	if (animproc)
		delayproc->waitFor(animproc);

	deathproc->waitFor(delayproc);

	MusicProcess *music = MusicProcess::get_instance();
	if (GAME_IS_U8 && music) {
		music->unqueueMusic();
		music->playCombatMusic(44); // CONSTANT!!
	}

	if (GAME_IS_CRUSADER) {
		// Force a reticle update
		TargetReticleProcess::get_instance()->avatarMoved();
	}

	return animprocid;
}

void MainActor::accumulateStr(int n) {
	// already max?
	if (_strength == 25) return; //!! constant

	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();

	_accumStr += n;
	if (_accumStr >= 650 || rs.getRandomNumber(650 - _accumStr) == 0) { //!! constant
		_strength++;
		_accumStr = 0;
		AudioProcess *audioproc = AudioProcess::get_instance();
		if (audioproc) audioproc->playSFX(0x36, 0x60, 1, 0); //constants!!
		debugC(kDebugActor, "Gained _strength!");
	}
}

void MainActor::accumulateDex(int n) {
	// already max?
	if (_dexterity == 25) return; //!! constant

	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();

	_accumDex += n;
	if (_accumDex >= 650 || rs.getRandomNumber(650 - _accumDex) == 0) { //!! constant
		_dexterity++;
		_accumDex = 0;
		AudioProcess *audioproc = AudioProcess::get_instance();
		if (audioproc) audioproc->playSFX(0x36, 0x60, 1, 0); //constants!!
		debugC(kDebugActor, "Gained _dexterity!");
	}
}

void MainActor::accumulateInt(int n) {
	// already max?
	if (_intelligence == 25) return; //!! constant

	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();

	_accumInt += n;
	if (_accumInt >= 650 || rs.getRandomNumber(650 - _accumInt) == 0) { //!! constant
		_intelligence++;
		_accumInt = 0;
		AudioProcess *audioproc = AudioProcess::get_instance();
		if (audioproc) audioproc->playSFX(0x36, 0x60, 1, 0); //constants!!
		debugC(kDebugActor, "Gained _intelligence!");
	}
}

void MainActor::getWeaponOverlay(const WeaponOverlayFrame *&frame, uint32 &shape) {
	shape = 0;
	frame = 0;

	if (!isInCombat() && _lastAnim != Animation::unreadyWeapon) return;

	uint32 action = AnimDat::getActionNumberForSequence(_lastAnim, this);

	ObjId weaponid;
	if (GAME_IS_U8)
		weaponid = getEquip(ShapeInfo::SE_WEAPON);
	else
		weaponid = getActiveWeapon();

	Item *weapon = getItem(weaponid);
	if (!weapon) return;

	const ShapeInfo *shapeinfo = weapon->getShapeInfo();
	if (!shapeinfo) return;

	const WeaponInfo *weaponinfo = shapeinfo->_weaponInfo;
	if (!weaponinfo) return;

	shape = weaponinfo->_overlayShape;

	const WpnOvlayDat *wpnovlay = GameData::get_instance()->getWeaponOverlay();
	frame = wpnovlay->getOverlayFrame(action, weaponinfo->_overlayType,
	                                  _direction, _animFrame);

	if (frame == nullptr)
		shape = 0;
}

int16 MainActor::getMaxEnergy() {
	switch (_cruBatteryType) {
		case ChemicalBattery:
			return 0x9c4; // docs say 2500, code says otherwise..
		case FissionBattery:
			return 5000;
		case FusionBattery:
			return 10000;
		default:
			return 0;
	}
}

bool MainActor::hasKeycard(int num) const {
	if (num > 31)
		return 0;

	return _keycards & (1 << num);
}

void MainActor::addKeycard(int bitno) {
	if (bitno > 31 || bitno < 0)
		return;
	_keycards |= (1 << bitno);
}

#ifdef TEMPLAR
void MainActor::addKeycard(int bitno, uint16 frame) {
	if (bitno > 31 || bitno < 0)
		return;
	if (!hasKeycard(bitno))
		_keycardList.push_back(static_cast<uint16>((bitno << 8) | (frame & 0xff)));
	addKeycard(bitno);
}
#endif

static uint16 getIdOfNextItemInList(const Common::Array<Item *> &items, uint16 current) {
	const int n = items.size();
	if (n == 0)
		return 0;
	if (n == 1)
		return items[0]->getObjId();

	int i;
	for (i = 0; i < n; i++) {
		if (items[i]->getObjId() == current) {
			i++;
			break;
		}
	}
	return items[i % n]->getObjId();
}

void MainActor::nextWeapon() {
	Common::Array<Item *> weapons;
	getItemsWithShapeFamily(weapons, ShapeInfo::SF_CRUWEAPON, true);
#ifdef TEMPLAR
	const uint32 rawLast = AnimDat::getActionNumberForSequence(_lastAnim, this);
#endif
#ifdef TEMPLAR
	// CRUSADER.EXE 13e8:0c72: the next filled weapon slot after the active
	// one, 1-5 wrapping. (With no active slot the original does nothing;
	// ScummVM's pick of the first weapon is kept for that case.)
	const int cur = GAME_IS_REMORSE ? cruWeaponSlotOf(_activeWeapon) : 0;
	if (cur) {
		int s = cur;
		do {
			if (++s > 5)
				s = 1;
		} while (!_cruWpnSlots[s - 1] && s != cur);
		_activeWeapon = _cruWpnSlots[s - 1];
	} else
#endif
	_activeWeapon = getIdOfNextItemInList(weapons, _activeWeapon);

#ifdef TEMPLAR
	if (GAME_IS_CRUSADER) {
		cruWeaponPose(rawLast);
		return;
	}
#endif
	// Update combat stance in case we switched big/small weapon.
	if (_lastAnim == Animation::combatStand) {
		if (isBusy()) {
			// Corner case - need to stop active "stand"
			// animation to correct it.
			Kernel::get_instance()->killProcesses(_objId, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);
		}
		doAnim(Animation::combatStand, dir_current);
	}
}

#ifdef TEMPLAR
// CRUSADER.EXE 13e8:0c72 (next weapon, W key): after the switch the
// Silencer takes the new weapon's pose at once, first frame, no animation
// process (1130:32af): kneeling -> kneeling with the weapon, otherwise the
// combat stand, unless his last anim was stand, walk, unready, teleport-in,
// electrocuted, jump or landing (1130:0014). Nothing while an anim process
// runs (10e8:0119): ScummVM killed it, and only re-posed from combat stand.
void MainActor::cruWeaponPose(uint32 rawLast) {
	Animation::Sequence pose;
	if (isKneeling())
		pose = Animation::kneel;
	else if (rawLast == Animation::standCru || rawLast == Animation::walkCru ||
	         rawLast == Animation::unreadySmallWeapon || rawLast == Animation::unreadyLargeWeapon ||
	         rawLast == Animation::teleportIn || rawLast == Animation::electrocuted ||
	         rawLast == Animation::quickJumpCru || rawLast == Animation::jumpLanding)
		return;
	else
		pose = Animation::combatStand;
	if (!isBusy())
		setToStartOfAnim(pose);
}

void MainActor::setActiveWeapon(uint16 id) {
	if (GAME_IS_CRUSADER) {
		const uint32 rawLast = AnimDat::getActionNumberForSequence(_lastAnim, this);
		_activeWeapon = id;
		cruWeaponPose(rawLast);
		return;
	}
	_activeWeapon = id;
	// Update combat stance in case we switched big/small weapon (as nextWeapon).
	if (_lastAnim == Animation::combatStand) {
		if (isBusy())
			Kernel::get_instance()->killProcesses(_objId, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);
		doAnim(Animation::combatStand, dir_current);
	}
}
#endif

void MainActor::dropWeapon() {
	uint16 oldweapon = _activeWeapon;
	Item *wpn = getItem(oldweapon);
	if (!wpn || (wpn->getShape() == 0x32e && World::get_instance()->getGameDifficulty() < 2))
		return;

	nextWeapon();
	removeItem(wpn);
	wpn->move(_x, _y, _z);
#ifdef TEMPLAR
	// Templar: with no other weapon, nextWeapon kept the dropped one active:
	// he would go on firing the gun lying on the floor. Empty hands instead.
	if (_activeWeapon == oldweapon)
		setActiveWeapon(0);
#endif
}

void MainActor::nextInvItem() {
#ifdef TEMPLAR
	if (GAME_IS_REMORSE) {
		// CRUSADER.EXE 13e8:0dc0: from the active slot on through slots
		// 11-24 (past 24 it wraps to 11, so slot 25 is never reached going
		// forward); nothing at all while no slot is active (before the
		// first pickup). ScummVM went by family (items, bombs, credits).
		const int cur = cruInvSlotOf(_activeInvItem);
		if (cur)
			_cruActiveInvSlot = static_cast<uint8>(cur);
		if (!_cruActiveInvSlot)
			return;
		cruSyncInvSlots();
		int s = _cruActiveInvSlot + 1;
		if (s > 24)
			s = 11;
		const int first = s;
		do {
			if (_cruInvSlots[s - 11]) {
				_cruActiveInvSlot = static_cast<uint8>(s);
				_activeInvItem = _cruInvSlots[s - 11];
				return;
			}
			if (++s > 24)
				s = 11;
		} while (s != first);
		return;
	}
#endif
	Common::Array<Item *> items;
	getItemsWithShapeFamily(items, ShapeInfo::SF_CRUINVITEM, true);
	getItemsWithShapeFamily(items, ShapeInfo::SF_CRUBOMB, true);
	if (GAME_IS_REMORSE) {
		Item *credits = getFirstItemWithShape(0x4ed, true);
		if (credits)
			items.push_back(credits);
	}
	_activeInvItem = getIdOfNextItemInList(items, _activeInvItem);
}

void MainActor::saveData(Common::WriteStream *ws) {
	Actor::saveData(ws);
	uint8 jt = _justTeleported ? 1 : 0;
	ws->writeByte(jt);
	ws->writeUint32LE(_accumStr);
	ws->writeUint32LE(_accumDex);
	ws->writeUint32LE(_accumInt);

	if (GAME_IS_CRUSADER) {
		ws->writeByte(static_cast<byte>(_cruBatteryType));
		ws->writeUint32LE(_keycards);
		ws->writeUint16LE(_activeInvItem);
		ws->writeUint16LE(_shieldType);
		ws->writeUint16LE(_shieldSpriteProc);
#ifdef TEMPLAR
		// Templar save version 9: the keycards' colours, in pickup order.
		ws->writeByte(static_cast<uint8>(_keycardList.size()));
		for (uint i = 0; i < _keycardList.size(); i++)
			ws->writeUint16LE(_keycardList[i]);
#endif
	}

	uint8 namelength = static_cast<uint8>(_name.size());
	ws->writeByte(namelength);
	for (unsigned int i = 0; i < namelength; ++i)
		ws->writeByte(static_cast<uint8>(_name[i]));

}

bool MainActor::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Actor::loadData(rs, version)) return false;

	_justTeleported = (rs->readByte() != 0);
	_accumStr = static_cast<int32>(rs->readUint32LE());
	_accumDex = static_cast<int32>(rs->readUint32LE());
	_accumInt = static_cast<int32>(rs->readUint32LE());

	if (GAME_IS_CRUSADER) {
		_cruBatteryType = static_cast<CruBatteryType>(rs->readByte());
		_keycards = rs->readUint32LE();
		_activeInvItem = rs->readUint16LE();
		_shieldType = rs->readUint16LE();
		_shieldSpriteProc = rs->readUint16LE();
#ifdef TEMPLAR
		_keycardList.clear();
		if (version >= 9) {
			const uint n = rs->readByte();
			for (uint i = 0; i < n; i++)
				_keycardList.push_back(rs->readUint16LE());
		}
		// Older saves only have the bits: show those cards in the first colour.
		for (int bit = 0; bit < 32; bit++) {
			bool listed = false;
			for (uint i = 0; i < _keycardList.size(); i++)
				listed |= (_keycardList[i] >> 8) == bit;
			if (hasKeycard(bit) && !listed)
				_keycardList.push_back(static_cast<uint16>(bit << 8));
		}
#endif
	}

	uint8 namelength = rs->readByte();
	_name.assign(namelength, ' ');
	for (unsigned int i = 0; i < namelength; ++i)
		_name[i] = rs->readByte();

	return true;
}

uint32 MainActor::I_teleportToEgg(const uint8 *args, unsigned int argsize) {
	uint16 mapnum;
	if (argsize == 6) {
		ARG_UINT16(map);
		mapnum = map;
	} else {
		// Crusader teleport intrinsic 096 uses main actor map.
		// Intrinsic 079 provides a map argument.
		assert(argsize == 4);
		MainActor *av = getMainActor();
		mapnum = av->getMapNum();
	}

	ARG_UINT16(teleport_id);
#ifdef TEMPLAR
	// Templar: as the original's teleport process ctor (1090:011f/019c ->
	// 1090:01f4): the Silencer's animations stop at once, and with
	// put_in_stasis set he stays in stasis until the teleport has run (a
	// stasis process waiting on it, 1090:0000/0047, restores the old state).
	ARG_UINT16(put_in_stasis);
	uint32 tpId = teleport_id;
	if (GAME_IS_CRUSADER) {
		MainActor *av = getMainActor();
		if (av)
			Kernel::get_instance()->killProcesses(av->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);
		if (put_in_stasis) {
			Ultima8Engine *engine = Ultima8Engine::get_instance();
			tpId |= TeleportToEggProcess::kCruStasis;
			if (engine->isAvatarInStasis())
				tpId |= TeleportToEggProcess::kCruWasInStasis;
			else
				engine->setAvatarInStasis(true);
		}
	}
	return Kernel::get_instance()->addProcess(
	           new TeleportToEggProcess(mapnum, tpId));
#else
	ARG_NULL16(); // TODO: put_in_stasis, 0/1

	return Kernel::get_instance()->addProcess(
	           new TeleportToEggProcess(mapnum, teleport_id));
#endif
}

uint32 MainActor::I_accumulateStrength(const uint8 *args,
									   unsigned int /*argsize*/) {
	ARG_SINT16(n);
	MainActor *av = getMainActor();
	av->accumulateStr(n);

	return 0;
}

uint32 MainActor::I_accumulateDexterity(const uint8 *args,
										unsigned int /*argsize*/) {
	ARG_SINT16(n);
	MainActor *av = getMainActor();
	av->accumulateDex(n);

	return 0;
}

uint32 MainActor::I_accumulateIntelligence(const uint8 *args,
		unsigned int /*argsize*/) {
	ARG_SINT16(n);
	MainActor *av = getMainActor();
	av->accumulateInt(n);

	return 0;
}

uint32 MainActor::I_clrAvatarInCombat(const uint8 * /*args*/,
									  unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	av->clearInCombat();

	return 0;
}

uint32 MainActor::I_setAvatarInCombat(const uint8 * /*args*/,
									  unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	// Note: only happens in U8, so activity num is not important.
	av->setInCombat(0);

	return 0;
}

uint32 MainActor::I_isAvatarInCombat(const uint8 * /*args*/,
									 unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	if (av->isInCombat())
		return 1;
	else
		return 0;
}

uint32 MainActor::I_getMaxEnergy(const uint8 *args,
								 unsigned int /*argsize*/) {
	ARG_ACTOR_FROM_PTR(actor);
	MainActor *av = getMainActor();
	if (!av || actor != av) {
		return 0;
	}
	return av->getMaxEnergy();
}

uint32 MainActor::I_hasKeycard(const uint8 *args,
								 unsigned int /*argsize*/) {
	ARG_UINT16(num);
	MainActor *av = getMainActor();
	if (!av)
		return 0;
	return av->hasKeycard(num);
}

uint32 MainActor::I_clrKeycards(const uint8 *args,
								 unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	if (!av)
		return 0;
	av->clrKeycards();
	return 0;
}

uint32 MainActor::I_addItemCru(const uint8 *args,
								 unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	ARG_ITEM_FROM_ID(item);
	ARG_UINT16(showtoast);

	if (!av || !item)
		return 0;

#ifdef TEMPLAR
	// Templar (deliberate difference, docs/accuracy.md): mission 1's start egg
	// (MISS1EGG) gives one spare pistol clip (shape 0x33D) on every difficulty.
	// A new game starts with 3 on the two easiest levels, 2 on Loose Cannon and
	// 1 (as the original) on No Remorse.
	const bool startClip = GAME_IS_REMORSE && item->getShape() == 0x33D &&
	                       !av->getFirstItemWithShape(0x33D, true) && startedByEgg("MISS1EGG");
#endif
	if (av->addItemCru(item, showtoast != 0)) {
#ifdef TEMPLAR
		if (startClip) {
			Item *clips = av->getFirstItemWithShape(0x33D, true);
			if (clips)
				clips->setQuality(newGameSpareClips(World::get_instance()->getGameDifficulty()));
		}
#endif
		return 1;
	}

	return 0;
}

#ifdef TEMPLAR
int MainActor::newGameSpareClips(int difficulty) {
	if (difficulty >= 4)
		return 1;
	if (difficulty == 3)
		return 2;
	return 3;
}

bool MainActor::startedByEgg(const char *eggClass) {
	UCProcess *up = dynamic_cast<UCProcess *>(Kernel::get_instance()->getRunningProcess());
	const char *cls = up ? GameData::get_instance()->getMainUsecode()->get_class_name(up->getClassId()) : nullptr;
	return cls && !strcmp(cls, eggClass);
}
#endif

uint32 MainActor::I_getNumberOfCredits(const uint8 *args,
									   unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	if (av) {
		Item *item = av->getFirstItemWithShape(0x4ed, true);
		if (item)
			return item->getQuality();
	}
	return 0;
}

uint32 MainActor::I_switchMap(const uint8 *args,
									   unsigned int /*argsize*/) {
	ARG_UINT16(mapnum);
	MainActor *av = getMainActor();
	if (av) {
#ifdef TEMPLAR
		if (GAME_IS_CRUSADER)
			World::get_instance()->setCruMissionReset();
#endif
		av->teleport(mapnum, 0x1e); // CONSTANT
	}
	return 0;
}

uint32 MainActor::I_removeItemCru(const uint8 *args,
								 unsigned int /*argsize*/) {
	MainActor *av = getMainActor();
	ARG_ITEM_FROM_ID(item);

	if (!av || !item)
		return 0;

	if (av->removeItemCru(item))
		return 1;

	return 0;
}


void MainActor::useInventoryItem(uint32 shapenum) {
	Item *item = getFirstItemWithShape(shapenum, true);
	useInventoryItem(item);
}

void MainActor::useInventoryItem(Item *item) {
	if (!item)
		return;
	if (Ultima8Engine::get_instance()->isAvatarInStasis()) {
		debugC(kDebugActor, "Can't use item: avatarInStasis");
		return;
	}
	const int32 shapenum = item->getShape();
	if (shapenum == 0x4ed && GAME_IS_CRUSADER) {
		// Do nothing for Credits
		return;
	}
	item->callUsecodeEvent_use();

	// 0x4d4 = datalink, 0x52d = scanner, 0x52e = ionic,
	// 0x52f = plasma, 0x530 = graviton
	// Note: These are the same in Remorse and Regret.
	if (GAME_IS_CRUSADER && (shapenum != 0x4d4 && shapenum != 0x52d &&
							 shapenum != 0x530 && shapenum != 0x52f &&
							 shapenum != 0x52e)) {
		uint16 q = item->getQuality();
		item->setQuality(q - 1);
		item->callUsecodeEvent_combine();
		q = item->getQuality();
		if (q == 0) {
			const ObjId id = item->getObjId();
			item->destroy();
			if (id == _activeInvItem)
				nextInvItem();
		}
	}
}

int MainActor::receiveShieldHit(int damage, uint16 damage_type) {
	uint16 shieldtype = getShieldType();
	if (shieldtype == 3) {
		shieldtype = 4;
	}

	const FireType *firetype = GameData::get_instance()->getFireType(damage_type);
	int energy = getMana();
	Kernel *kernel = Kernel::get_instance();

	if (shieldtype && firetype && firetype->getShieldCost() && (firetype->getShieldMask() & shieldtype)
			&& firetype->getShieldCost() <= energy) {
		setMana(energy - firetype->getShieldCost());
		damage = 0;
		AudioProcess *audio = AudioProcess::get_instance();
		audio->playSFX(0x48, 0x10, _objId, 1, true);

		// If there's no active shield sprite, create a new one.
		if (!_shieldSpriteProc || kernel->getProcess(_shieldSpriteProc) == nullptr) {
			// Create the shield damage sprite
			uint16 shieldsprite;
			uint16 shieldstartframe;
			uint16 shieldendframe;
			bool remembersprite;
			Point3 pt;

			switch (shieldtype) {
			case 1:
				shieldsprite = 0x5a9;
				shieldstartframe = 7;
				shieldendframe = 0xd;
				remembersprite = false;
				// NOTE: In the game, this is put in the location of the
				// hit.  For now just put in centre.
#ifdef TEMPLAR
				// Templar: the hit point when the caller knows it (1128:026b).
				pt = _hasHitPoint ? _hitPoint : getCentre();
#else
				pt = getCentre();
#endif
				break;
			case 2:
				shieldsprite = 0x5a9;
				shieldstartframe = 0;
				shieldendframe = 6;
				remembersprite = false;
#ifdef TEMPLAR
				pt = _hasHitPoint ? _hitPoint : getCentre();
#else
				pt = getCentre();
#endif
				break;
			default:
				shieldsprite = 0x52b;
				shieldstartframe = 0;
				shieldendframe = 8;
				pt = getLocation();
#ifdef TEMPLAR
				// CRUSADER.EXE 1128:026b adds 0x10, 0x18 to his halved x, y
				// (10a0:013e / 0176), so 0x20, 0x30 in world units.
				pt.x += 0x20;
				pt.y += 0x30;
#else
				pt.x += 0x10;
				pt.y += 0x18;
#endif
				remembersprite = true;
				break;
			}
			Process *p = new SpriteProcess(shieldsprite, shieldstartframe,
										   shieldendframe, 1, 4, pt.x, pt.y, pt.z);
#ifdef TEMPLAR
			if (_logShieldSprites) {
				const Point3 me = getLocation();
				Templar::logEvent("shield %u zap sprite 0x%X at %+d %+d %+d from the Silencer", shieldtype,
				                  shieldsprite, pt.x - me.x, pt.y - me.y, pt.z - me.z);
			}
#endif
			kernel->addProcess(p);
			if (remembersprite) {
				_shieldSpriteProc = p->getPid();
			} else {
				_shieldSpriteProc = 0;
			}
		}
	}
	return damage;
}

void MainActor::detonateBomb() {
	// search area for shape 0x55F (1375) - DETPAC
	UCList uclist(2);
	LOOPSCRIPT(script, LS_SHAPE_EQUAL(0x55F));
	CurrentMap *currentmap = World::get_instance()->getCurrentMap();
#ifdef TEMPLAR
	// Templar: the original's B key (13e8:1965) searches x/y +-0x800 in its
	// halved map coordinates, i.e. +-0x1000 world units, twice ScummVM's range.
	const uint16 range = 0x1000;
#else
	const uint16 range = 0x800;
#endif
	currentmap->areaSearch(&uclist, script, sizeof(script), nullptr,
							range, true, _x, _y);
	for (unsigned int i = 0; i < uclist.getSize(); ++i) {
		Item *founditem = getItem(uclist.getuint16(i));
		if (founditem->hasFlags(FLG_CONTAINED))
			continue;
#ifdef TEMPLAR
		{
			const Point3 fp = founditem->getLocation();
			Templar::logEvent("detonate %u at %d %d (%d %d from him)", founditem->getObjId(), fp.x, fp.y, fp.x - _x, fp.y - _y);
		}
#endif
		founditem->callUsecodeEvent_use();
	}
}

} // End of namespace Ultima8
} // End of namespace Ultima
