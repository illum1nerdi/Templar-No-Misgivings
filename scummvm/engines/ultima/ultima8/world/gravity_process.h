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

#ifndef ULTIMA8_WORLD_GRAVITYPROCESS_H
#define ULTIMA8_WORLD_GRAVITYPROCESS_H

#include "ultima/ultima8/kernel/process.h"
#include "ultima/ultima8/world/actors/animation.h"

namespace Ultima {
namespace Ultima8 {

class UCList;

class Item;
class Actor;

class GravityProcess : public Process {
public:
#ifdef TEMPLAR
	int getGravity() const { return _gravity; }
#endif
#ifdef TEMPLAR
	static const uint32 kCruTicksPerRun = 5; // see the constructor
#endif
#ifdef TEMPLAR
	//! Throw down every body (an NPC's container left on death) that
	//! nothing holds up: what an older save left in the air.
	static void dropFloatingBodies();
private:
	static const uint32 kKeycardShape = 0x111;
	static void rescueKeycards(Item *falling);
	static void itemsOnTop(Item *item, UCList &list);
	static void dropItemsOnTop(UCList &list);
public:
#endif
	GravityProcess();
	GravityProcess(Item *item, int gravity);

	// add (xs,ys,zs) to current speed vector
	void move(int xs, int ys, int zs);
	void setGravity(int gravity);

	void init();

	ENABLE_RUNTIME_CLASSTYPE()

	void run() override;
	void terminate() override;

	Common::String dumpInfo() const override;

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

#ifdef TEMPLAR
	//! No Remorse: whether a fall ending at this height plays the landing
	//! (CRUSADER.EXE 1038:04bc).
	static bool cruLandsWithAnim(ObjId actor, Animation::Sequence lastanim, int height);
	static bool _logLanding; //!< log landings (input script "do landing")
#endif

protected:
	void fallStopped();

	void actorFallStoppedU8(Actor *actor, int height);
	void actorFallStoppedCru(Actor *actor, int height);

	int _gravity;
	int _xSpeed, _ySpeed, _zSpeed;
#ifdef TEMPLAR
	// How many times this fall has tried to slide off an edge, and how many
	// of those slides ran into something.
	int _slipCount = 0;
	int _slipBlocked = 0;
	//! Stop a slide that can't get off the edge: the item rests there.
	//! CRUSADER.EXE 1038:06d2: speeds after a hit that is not only the floor.
	void cruWallHit(Item *item, bool isNpc, uint8 dirs);
	void restOnEdge(Item *item);
	//! The original's fall for the controlled NPC (1038:06d2), unless
	//! fall_original is off.
	bool cruFall(const Actor *actor) const;
	void cruFallHit(Actor *actor, uint8 dirs);
public:
	//! CRUSADER.EXE 1038:0072: support under each quarter of the footprint.
	static uint8 cruCornerSupport(const Item *item);
protected:
#endif
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
