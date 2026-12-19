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

#ifndef WORLD_ACTORS_MAINACTOR_H
#define WORLD_ACTORS_MAINACTOR_H

#include "ultima/ultima8/world/actors/actor.h"

namespace Ultima {
namespace Ultima8 {

class Debugger;
struct WeaponOverlayFrame;

class MainActor : public Actor {
	friend class Debugger;
	friend class Ultima8Engine;
public:
	enum CruBatteryType {
		NoBattery = 0,
		ChemicalBattery = 1,
		FissionBattery = 2,
		FusionBattery = 3
	};

	MainActor();
	~MainActor() override;

	bool CanAddItem(Item *item, bool checkwghtvol = false) override;
	bool addItem(Item *item, bool checkwghtvol = false) override;

	//! Get the ShapeInfo object for this MainActor.  Overridden because it changes
	//! when Crusader is kneeling.
	const ShapeInfo *getShapeInfoFromGameInstance() const override;

	void move(int32 X, int32 Y, int32 Z) override;

	//! Add item to avatar's inventory, but with some extra logic to do things like combine
	//! ammo and credits, use batteries, etc.
	int16 addItemCru(Item *item, bool showtoast);

	//! Remove a single item - only called from an intrinsic
	bool removeItemCru(Item *item);

	//! teleport to the given location on the given map
	void teleport(int mapNum, int32 x, int32 y, int32 z) override;

	//! teleport to a teleport-destination egg
	//! \param mapnum The map to teleport to
	//! \param teleport_id The ID of the egg to teleport to
	void teleport(int mapNum, int teleport_id); // to teleportegg

	bool hasJustTeleported() const {
		return _justTeleported;
	}
	void setJustTeleported(bool t) {
		_justTeleported = t;
	}

	//! accumulate a little bit of strength. When you reach 650 you gain
	//! one strength point. (There's a chance you gain strength sooner)
	void accumulateStr(int n);

	//! accumulate a little bit of dexterity. When you reach 650 you gain
	//! one dex. point. (There's a chance you gain dex. sooner)
	void accumulateDex(int n);

	//! accumulate a little bit of intelligence. When you reach 650 you gain
	//! one int. point. (There's a chance you gain int. sooner)
	void accumulateInt(int n);

	//! Get the GravityProcess of this Item, creating it if necessary
	GravityProcess *ensureGravityProcess() override;

	uint32 getArmourClass() const override;
	uint16 getDefenseType() const override;
	int16 getAttackingDex() const override;
	int16 getDefendingDex() const override;

	uint16 getDamageType() const override;
	int getDamageAmount() const override;

	void toggleInCombat() {
		if (isInCombat())
			clearInCombat();
		else
			setInCombat(0);
	}

	// Note: activity num parameter is ignored for Avatar.
	void setInCombat(int activity) override;
	void clearInCombat() override;

	ProcId die(uint16 damageType, uint16 damagePts, Direction srcDir) override;

	const Common::String &getName() const {
		return _name;
	}
	void setName(const Common::String &name) {
		_name = name;
	}

	int16 getMaxEnergy();

	CruBatteryType getBatteryType() const {
		return _cruBatteryType;
	}
	void setBatteryType(CruBatteryType newbattery) {
		_cruBatteryType = newbattery;
		setMana(getMaxEnergy());
	}

	void setShieldType(uint16 shieldtype) {
		_shieldType = shieldtype;
	}

#ifdef TEMPLAR
	uint16 getShieldSpriteProc() const {
		return _shieldSpriteProc;
	}
	//! Where the next hit lands (CRUSADER.EXE 1128:026b's point argument):
	//! shields 1 and 2 put their zap sprite there. Callers set it just
	//! before receiveHit and clear it after; without one, his centre.
	void setHitPoint(const Point3 &pt) {
		_hitPoint = pt;
		_hasHitPoint = true;
	}
	void clearHitPoint() {
		_hasHitPoint = false;
	}
	//! Log each shield zap sprite made (script command do shieldhit)
	static bool _logShieldSprites;
#endif
	uint16 getShieldType() {
		return _shieldType;
	}

	bool hasKeycard(int num) const;
	void addKeycard(int bitno);

	void clrKeycards() {
		_keycards = 0;
#ifdef TEMPLAR
		_keycardList.clear();
#endif
	}

#ifdef TEMPLAR
	//! Templar: add a keycard and remember its frame (the card's colour) for
	//! the loadout screen. The original only keeps the bit.
	void addKeycard(int bitno, uint16 frame);

	//! Templar: the keycards held, in the order they were picked up, as
	//! (bit << 8) | frame.
	const Common::Array<uint16> &getKeycardList() const {
		return _keycardList;
	}
#endif

	uint16 getActiveInvItem() const {
		return _activeInvItem;
	}

	//! Swap to the next active weapon (Crusader)
	void nextWeapon();

	//! Swap to the next inventory item (Crusader)
	void nextInvItem();

	//! Drop the current weapon (Crusader)
	void dropWeapon();

#ifdef TEMPLAR
	//! Templar's loadout screen: make this weapon the active one (0 for none).
	void setActiveWeapon(uint16 id);
	//! CRUSADER.EXE 13e8:0c72: the pose after a weapon switch (rawLast = raw anim before it).
	void cruWeaponPose(uint32 rawLast);
	//! Templar's loadout screen: make this the active inventory item.
	void setActiveInvItem(uint16 id);
	//! CRUSADER.EXE: the NPC record slot (11-25) holding this item, 0 if none.
	int cruInvSlotOf(uint16 id);
	//! CRUSADER.EXE: the NPC record weapon slot (1-5) holding this weapon, 0 if none.
	int cruWeaponSlotOf(uint16 id);
	//! The active item's slot (NPC record +0x19): it stays on an emptied slot.
	int cruActiveInvSlot() const {
		return _cruActiveInvSlot;
	}
	//! Templar's loadout screen: use an item he carries (a medikit...).
	void useItemFromLoadout(Item *item) {
		useInventoryItem(item);
	}
	//! Templar: spare pistol clips at the start of a new game for a difficulty
	//! (1-4): 3, 3, 2, 1. The original gives 1 on every level.
	static int newGameSpareClips(int difficulty);
	//! Inventory slots as in the original (13e8:0330: NPC record slots 1-5
	//! weapons, 6-10 ammo, 11-25 everything else incl. credits): is there
	//! room for one more item of this kind?
	bool cruSlotFree(const Item *item) const;
	//! Templar: is the running usecode process an event of this class (an egg)?
	static bool startedByEgg(const char *eggClass);
#endif

	//! Check if we can absorb a hit with the shield. Returns the modified damage value.
	int receiveShieldHit(int damage, uint16 damage_type) override;

	//! Detonate used bomb (Crusader)
	void detonateBomb();

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

	ENABLE_RUNTIME_CLASSTYPE()

	INTRINSIC(I_teleportToEgg);
	INTRINSIC(I_accumulateStrength);
	INTRINSIC(I_accumulateDexterity);
	INTRINSIC(I_accumulateIntelligence);
	INTRINSIC(I_clrAvatarInCombat);
	INTRINSIC(I_setAvatarInCombat);
	INTRINSIC(I_isAvatarInCombat);
	INTRINSIC(I_getMaxEnergy);
	INTRINSIC(I_hasKeycard);
	INTRINSIC(I_clrKeycards);
	INTRINSIC(I_addItemCru);
	INTRINSIC(I_getNumberOfCredits);
	INTRINSIC(I_switchMap);
	INTRINSIC(I_removeItemCru);

	void getWeaponOverlay(const WeaponOverlayFrame *&frame, uint32 &shape);


protected:
	void useInventoryItem(uint32 shapenum);
	void useInventoryItem(Item *item);

	bool _justTeleported;

	int _accumStr;
	int _accumDex;
	int _accumInt;

	uint32 _keycards;
#ifdef TEMPLAR
	Common::Array<uint16> _keycardList;
	//! Templar: the objects in the original's "other" NPC record slots
	//! 11-25 (index 0 = slot 11), 0 = free. Kept in step by cruSyncInvSlots.
	uint16 _cruInvSlots[15] = {};
	//! The same for the weapon slots 1-5 (index 0 = slot 1).
	uint16 _cruWpnSlots[5] = {};
	void cruSyncSlots(uint16 *slots, int n, int kind);
	uint8 _cruActiveInvSlot = 0;
	void cruSyncInvSlots();
#endif
	CruBatteryType _cruBatteryType;
	uint16 _activeInvItem;

	Common::String _name;

	//! Process for a shield zap animation sprite
	uint16 _shieldSpriteProc;
#ifdef TEMPLAR
	Point3 _hitPoint;
	bool _hasHitPoint = false;
#endif
	//! Type of shield (only used in Crusader)
	uint16 _shieldType;

	static ShapeInfo *_kneelingShapeInfo;

};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
