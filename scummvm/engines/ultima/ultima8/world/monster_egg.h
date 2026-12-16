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

#ifndef ULTIMA8_WORLD_MONSTEREGG_H
#define ULTIMA8_WORLD_MONSTEREGG_H

#include "ultima/ultima8/world/item.h"
#include "ultima/ultima8/usecode/intrinsics.h"

namespace Ultima {
namespace Ultima8 {

class MonsterEgg : public Item {
	friend class ItemFactory;
public:
	MonsterEgg();
	~MonsterEgg() override;

	ENABLE_RUNTIME_CLASSTYPE()

	int getProb() const {
		return (_quality >> 11) & 0x1F;
	}
	int getMonsterShape() const {
		return _quality & 0x7FF;
	}
	int getActivity() const {
		return _mapNum & 0x07;
	}

	uint16 hatch();

#ifdef TEMPLAR
	//! Crusader: the data item a family 7 spawner holds in FIXED.DAT
	//! (MonsterEgg isn't a Container here, so the map loader copies it).
	void setCruSpawnData(uint16 npcNum, uint16 quality, uint16 mapNum) {
		_cruSpawnSet = true;
		_cruSpawnNpcNum = npcNum;
		_cruSpawnQuality = quality;
		_cruSpawnMapNum = mapNum;
	}
	//! Crusader I_destroyContents (10a0:14af) on a spawner destroys its data item.
	void clearCruSpawnData() {
		_cruSpawnSet = false;
	}
	bool hasCruSpawnData() const {
		return _cruSpawnSet;
	}
	//! DOS original 10d8:0247: spawn the NPC once (frame 1 = done).
	uint16 cruSpawn();
#endif

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

	INTRINSIC(I_monsterEggHatch);
	INTRINSIC(I_getMonId);

#ifdef TEMPLAR
private:
	bool _cruSpawnSet = false;
	uint16 _cruSpawnNpcNum = 0;
	uint16 _cruSpawnQuality = 0;
	uint16 _cruSpawnMapNum = 0;
#endif
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
