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

#ifndef WORLD_ACTORS_ACTORANIMPROCESS_H
#define WORLD_ACTORS_ACTORANIMPROCESS_H

#include "ultima/ultima8/kernel/process.h"
#include "ultima/ultima8/misc/direction.h"
#include "ultima/ultima8/world/actors/animation.h"

namespace Ultima {
namespace Ultima8 {

class Actor;
class AnimAction;
struct AnimFrame;
class AnimationTracker;
class Item;

class ActorAnimProcess : public Process {
public:
	ActorAnimProcess();
	ActorAnimProcess(Actor *actor, Animation::Sequence action, Direction dir,
	                 uint32 steps = 0);

	ENABLE_RUNTIME_CLASSTYPE()

	static const uint16 ACTOR_ANIM_PROC_TYPE = 0x00F0;
#ifdef TEMPLAR
	//! `do animblock log`: log blocked unstoppable animations (1150:1906)
	static bool _cruNoMoveLog;
	//! `do rollsearch log`: log the original's blocked-roll search (1150:016f)
	static bool _cruRollLog;
#endif

	void run() override;

	void terminate() override;

	Common::String dumpInfo() const override;

	Animation::Sequence getAction() const {
		return _action;
	}

#ifdef TEMPLAR
	//! Templar: the animation frame shown now (for keeping the stride when a
	//! step is cut short), or -1 before the first frame.
	int getCurrentAnimFrame() const;
#ifdef TEMPLAR
	//! Crusader: turn the running animation to a new direction in place, as
	//! the original's 1150:31d9 (the next frames go the new way).
	void cruSetDir(Direction dir);
	//! Crusader: the original's search for room before a roll (1150:016f).
	void cruRollSearch(Actor *actor);
#endif
	//! Templar: the animation being played (drawing a turn's in-between
	//! facings, src/game/actor-smoothing.h), or null.
	const AnimAction *getAnimAction() const;
#endif

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

protected:
	virtual bool init();

	//! perform special action for an animation
	void doSpecial();

	//! perform special action when hitting an opponent
	void doHitSpecial(Item *hit);

	//! Fire weapon
	void doFireWeaponCru(Actor *actor, const AnimFrame *frame);

	Animation::Sequence _action;
	Direction _dir;
	uint32 _steps;

	AnimationTracker *_tracker;
	int _repeatCounter;
	uint32 _currentStep;

	bool _firstFrame;

	bool _animAborted;

	bool _attackedSomething; // attacked and hit something with this animation

	//! Interpolate position on repeated frames
	bool _interpolate;

#ifdef TEMPLAR
	//! Templar: one tick of the animation (the original run()); run() calls
	//! it more or less often when Modern movement changes the speed.
	void runTick();
	int _speedAcc = 0;
#endif
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
