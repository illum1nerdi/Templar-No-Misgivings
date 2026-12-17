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

#ifndef ULTIMA8_WORLD_SNAPPROCESS_H
#define ULTIMA8_WORLD_SNAPPROCESS_H

#include "ultima/ultima8/kernel/process.h"
#include "common/rect.h"

namespace Ultima {
namespace Ultima8 {

class Item;

class SnapProcess : public Process {
public:
	SnapProcess();
	~SnapProcess();

	ENABLE_RUNTIME_CLASSTYPE()

	void run() override;

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

	void addEgg(Item *item);
	void removeEgg(Item *item);
	void clearEggs();

	static SnapProcess *get_instance();

#ifdef TEMPLAR
	//! Snap egg range as the DOS original measures it (1058:0137): the
	//! original keeps x/y halved, so quality and offsets step 0x40 world
	//! units; right/bottom are inclusive.
	static Common::Rect32 cruSnapEggRange(const Item *egg);
	//! Range test of 1058:037e / 04c6: the actor's footprint (which ends at
	//! its location) overlaps the range and z is within 0x30 of the egg.
	static bool cruInSnapRange(const Common::Rect32 &r, int32 eggZ, const Item *actor);
	ObjId getCurrentSnapEgg() const { return _currentSnapEgg; }
#endif

protected:
	static SnapProcess *_instance;

	void getSnapEggRange(const Item *egg, Common::Rect32 &rect) const;
	void updateCurrentEgg();
	bool isNpcInRangeOfCurrentEgg() const;

	ObjId   _currentSnapEgg;
	Common::Rect32 _currentSnapEggRange;
	Common::List<ObjId> _snapEggs;
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
