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


#include "ultima/ultima8/world/monster_egg.h"
#include "ultima/ultima8/usecode/uc_machine.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/get_object.h"
#ifdef TEMPLAR
#include "ultima/ultima8/kernel/kernel.h"
#include "game/templar-search.h"
#endif

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(MonsterEgg)

MonsterEgg::MonsterEgg() {
}


MonsterEgg::~MonsterEgg() {
}

uint16 MonsterEgg::hatch() {
	//!! do we need to check probability here?
	//!! monster activity? combat? anything?

	int shapeNum = getMonsterShape();

	// CHECKME: why does this happen? (in the plane of Earth near the end)
	if (shapeNum == 0)
		return 0;

	Actor *newactor = ItemFactory::createActor(shapeNum, 0, 0,
	                  FLG_FAST_ONLY | FLG_DISPOSABLE | FLG_IN_NPC_LIST,
	                  0, 0, 0, true);
	if (!newactor) {
		warning("MonsterEgg::hatch failed to create actor (%d).", shapeNum);
		return 0;
	}
	uint16 objID = newactor->getObjId();

	// set stats
	if (!newactor->loadMonsterStats()) {
		warning("MonsterEgg::hatch failed to set stats for actor (%d).", shapeNum);
	}

	if (!newactor->canExistAt(_x, _y, _z)) {
		newactor->destroy();
		return 0;
	}

	// mapnum has to be set to the current map. Reason: Beren teleports to
	// newactor->getMapNum() when newactor is assaulted.
	newactor->setMapNum(World::get_instance()->getCurrentMap()->getNum());
	newactor->setNpcNum(objID);
	newactor->move(_x, _y, _z);
	newactor->setActivity(getActivity());

	return objID;
}

void MonsterEgg::saveData(Common::WriteStream *ws) {
	Item::saveData(ws);
#ifdef TEMPLAR
	// Templar save version 7: the spawner's data item.
	ws->writeByte(_cruSpawnSet ? 1 : 0);
	ws->writeUint16LE(_cruSpawnNpcNum);
	ws->writeUint16LE(_cruSpawnQuality);
	ws->writeUint16LE(_cruSpawnMapNum);
#endif
}

bool MonsterEgg::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Item::loadData(rs, version)) return false;
#ifdef TEMPLAR
	if (version >= 7) {
		_cruSpawnSet = rs->readByte() != 0;
		_cruSpawnNpcNum = rs->readUint16LE();
		_cruSpawnQuality = rs->readUint16LE();
		_cruSpawnMapNum = rs->readUint16LE();
	}
#endif

	return true;
}

#ifdef TEMPLAR
uint16 MonsterEgg::cruSpawn() {
	// 10d8:0247: frame 1 marks a spawner that has already run.
	if (!_cruSpawnSet || getFrame() == 1)
		return 0;
	setFrame(1);
	const uint16 id = Actor::createActorCru(this, _cruSpawnNpcNum, _cruSpawnQuality, _cruSpawnMapNum);
	// 10d8:04aa: the new NPC starts its default activity 0 (0x70) right
	// away; usecode spawns choose an activity themselves.
	Actor *npc = getActor(id);
	if (npc)
		npc->setActivity(0x70);
	Templar::logEvent("tick %u: spawner %u (npc data %u) -> %s %u", Kernel::get_instance()->getTickNum(),
					  getObjId(), _cruSpawnNpcNum, id ? "actor" : "nothing", id);
	return id;
}
#endif

uint32 MonsterEgg::I_monsterEggHatch(const uint8 *args, unsigned int /*argsize*/) {
	ARG_ITEM_FROM_PTR(item);
	MonsterEgg *megg = dynamic_cast<MonsterEgg *>(item);
	if (!megg) return 0;

	return megg->hatch();
}

uint32 MonsterEgg::I_getMonId(const uint8 *args, unsigned int /*argsize*/) {
	ARG_ITEM_FROM_PTR(item);
	MonsterEgg *megg = dynamic_cast<MonsterEgg *>(item);
	if (!megg) return 0;

	return megg->getMapNum() >> 3;
}

} // End of namespace Ultima8
} // End of namespace Ultima
