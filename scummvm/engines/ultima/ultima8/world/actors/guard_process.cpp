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

#include "ultima/ultima8/world/actors/guard_process.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/kernel/delay_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#ifdef TEMPLAR
#include "game/templar-search.h"
#endif

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(GuardProcess)

GuardProcess::GuardProcess() : Process() {
}

GuardProcess::GuardProcess(Actor *actor) {
	assert(actor);
	_itemNum = actor->getObjId();
	_type = 0x25e;
}

#ifdef TEMPLAR
bool GuardProcess::_cruStandLog = false;

GuardProcess *GuardProcess::makeCruStand(Actor *actor) {
	GuardProcess *p = new GuardProcess(actor);
	p->_type = CRU_STAND_PROC_TYPE;
	return p;
}
#endif

void GuardProcess::run() {
	Actor *a = getActor(_itemNum);
	if (!a || a->isDead()) {
		// dead?
		terminate();
		return;
	}

#ifdef TEMPLAR
	if (_type == CRU_STAND_PROC_TYPE) {
		// CRUSADER.EXE 1100:0359 / 026e: at least partly on screen (10a0:40c8),
		// a default activity 1 that isn't the current one, and he sees the
		// Silencer (1100:00c2): switch to it. Otherwise look again in 60 ticks.
		// ScummVM only played the stand animation, so standing NPCs never
		// reacted to him.
		uint16 act = a->getDefaultActivity(1);
		if (act == 0x70 || act == 0x71 || act == 0x72)
			act = a->getDefaultActivity(act - 0x70);
		if (act != 0 && a->getCurrentActivityNo() != act && a->isPartlyOnScreen() && getMainActor() &&
				a->canSeeControlledActor(false)) {
			if (_cruStandLog)
				Templar::logEvent("stand npc %u sees him: activity %u", a->getObjId(), act);
			a->setActivity(act);
			return;
		}
		sleepFor(60);
		return;
	}
#endif

#ifdef TEMPLAR
	// CRUSADER.EXE 1100:0a0e. While busy the guard sleeps 60 ticks; when
	// he doesn't see the Silencer, half the time he sleeps 60, 120 or 180
	// ticks, else he looks left or right (1100:0913) if his shape has the
	// look animation. ScummVM checked every tick while busy and slept only
	// 30-90 ticks, so guards looked around and noticed him twice as often.
	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
	if (a->isBusy()) {
		sleepFor(60);
		return;
	}
	if (!getMainActor())
		return;
	if (!a->canSeeControlledActor(false)) {
		if (rs.getRandomNumber(1) == 0) {
			sleepFor(60 * rs.getRandomNumber(2) + 60);
			return;
		}
		if (!GameData::get_instance()->getMainShapes()->getAnim(a->getShape(), Animation::lookLeftCru))
			return;
		Animation::Sequence anim = Animation::absAnim(rs.getRandomNumber(1) == 0 ? Animation::lookLeftCru : Animation::lookRightCru);
		uint16 animproc = a->doAnim(anim, dir_current);
		a->doAnimAfter(Animation::stand, dir_current, animproc);
		return;
	}
	a->setActivity(5);
}

void GuardProcess::sleepFor(int ticks) {
	DelayProcess *dp = new DelayProcess(ticks);
	Kernel::get_instance()->addProcess(dp);
	waitFor(dp);
}
#else
	// Do nothing if busy
	if (a->isBusy())
		return;

	Actor *mainactor = getMainActor();
	if (!mainactor)
		return;

	if (!a->canSeeControlledActor(false)) {
		Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
		if (rs.getRandomBit()) {
			DelayProcess *dp = new DelayProcess(30 * rs.getRandomNumberRng(1, 3));
			Kernel::get_instance()->addProcess(dp);
			waitFor(dp);
		} else {
			Animation::Sequence anim = Animation::absAnim(rs.getRandomBit() ? Animation::lookLeftCru : Animation::lookRightCru);
			uint16 animproc = a->doAnim(anim, dir_current);
			a->doAnimAfter(Animation::stand, dir_current, animproc);
		}
		return;
	}

	// Saw the silencer, go to combat.
	a->setActivity(5);
}
#endif

void GuardProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);
}

bool GuardProcess::loadData(Common::ReadStream *rs, uint32 version) {
	return Process::loadData(rs, version);
}

} // End of namespace Ultima8
} // End of namespace Ultima
