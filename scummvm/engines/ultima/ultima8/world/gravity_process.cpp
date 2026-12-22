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

#include "ultima/ultima8/world/gravity_process.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/kernel/object_manager.h"
#include "ultima/ultima8/world/container.h"
#include "ultima/ultima8/usecode/uc_list.h"
#include "ultima/ultima8/world/loop_script.h"
#ifdef TEMPLAR
#include "common/config-manager.h"
#include "game/falling.h"
#include "game/templar-search.h"
#endif

#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/world.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(GravityProcess)

GravityProcess::GravityProcess()
	: Process(), _xSpeed(0), _ySpeed(0), _zSpeed(0), _gravity(0) {
#ifdef TEMPLAR
	if (GAME_IS_REMORSE)
		_ticksPerRun = kCruTicksPerRun; // loaded saves too (see below)
#endif

}

GravityProcess::GravityProcess(Item *item, int gravity)
	: _xSpeed(0), _ySpeed(0), _zSpeed(0), _gravity(gravity) {
	assert(item);

	_itemNum = item->getObjId();
	_type = 0x203; // CONSTANT!
#ifdef TEMPLAR
	// No Remorse runs a gravity process (1038:06d2) once every 5 ticks of
	// its 60 Hz clock (12 times a second; measured with a breakpoint in
	// DOS, falling Silencer and floor tiles alike), not every tick:
	// everything thrown or falling moved 5 times too fast.
	if (GAME_IS_REMORSE)
		_ticksPerRun = kCruTicksPerRun;
#endif
}

void GravityProcess::init() {
	Item *item = getItem(_itemNum);
	assert(item);

	item->setGravityPID(getPid());

	Actor *actor = dynamic_cast<Actor *>(item);
	if (actor) {
		actor->setFallStart(actor->getZ());
	}
}

void GravityProcess::move(int xs, int ys, int zs) {
	_xSpeed += xs;
	_ySpeed += ys;
	_zSpeed += zs;
}

void GravityProcess::setGravity(int gravity) {
	// only apply _gravity if stronger than current _gravity
	//!!! is this correct?
	if (gravity > _gravity)
		_gravity = gravity;
}

void GravityProcess::run() {
	// move item in (xs,ys,zs) direction
	Item *item = getItem(_itemNum);
	if (!item) {
		terminate();
		return;
	}

	// There should never be more than one gravity on an object
	assert(item->getGravityPID() == _pid);

	Actor *actor = dynamic_cast<Actor *>(item);
	if (actor && actor->getFallStart() < actor->getZ()) {
		actor->setFallStart(actor->getZ());
	}

	// What to do:
	//   - check if item can move to the given position
	//     (in intervals in the z direction, since the z movement
	//      can be quite large)
	//   - if item can move, move it
	//   - if item can't move, it hit something:
	//     - bounce off the item (need to consider FLG_LOW_FRICTION?)
	//     - call the relevant events: hit/gothit ?

	Point3 pt = item->getLocation();

	// Shouldn't go negative as original did not allow it
	if (pt.z <= 0 && _zSpeed < 0) {
		terminateDeferred();
		fallStopped();
		return;
	}

#ifdef TEMPLAR
	// CRUSADER.EXE 1038:06d2 (the controlled NPC's branch, see cruFall):
	// gravity is taken off before the move and given back on a floor hit.
	const bool cruFallNow = cruFall(actor);
	if (cruFallNow)
		_zSpeed -= _gravity;
#endif
	int32 tx, ty, tz;
	tx = pt.x + _xSpeed;
	ty = pt.y + _ySpeed;
	tz = pt.z + _zSpeed;

	if (tz < 0)
		tz = 0;

//#define BOUNCE_DIAG

	ObjId hititemid;
	uint8 dirs;
#ifdef TEMPLAR
	// What rests on top of a falling or thrown item (a body on a floor
	// panel) falls too, once the item has moved from under it.
	UCList onTop(2);
	if (GAME_IS_REMORSE && (tx != pt.x || ty != pt.y || tz < pt.z))
		itemsOnTop(item, onTop);
#endif
	int32 dist = item->collideMove(tx, ty, tz, false, false, &hititemid, &dirs);

#ifdef TEMPLAR
	if (onTop.getSize() && item->getLocation() != pt)
		dropItemsOnTop(onTop);
#endif
	if (dist == 0x4000 && !hititemid) {
		// didn't hit anything.
#ifdef TEMPLAR
		if (!cruFallNow)
#endif
		_zSpeed -= _gravity;
		return;
	}
#ifdef TEMPLAR
	if (cruFallNow) {
		cruFallHit(actor, dirs);
		return;
	}
#endif

	// TODO: after doing a partial move we may still want to do another
	// partial move in this ::run() call to move the full speed this frame.
	// The effect might not be visible enough to be worth the trouble though.

	// Item was blocked


	// We behave differently depending on which direction was blocked.
	// We only consider stopping to bounce when blocked purely in the
	// downward-Z direction. Other directions always bounce, reducing speed in
	// the blocked directions


#ifdef TEMPLAR
	// CRUSADER.EXE 1038:06d2: anything but the controlled NPC (10a0:00c1)
	// that hits the floor stops there, after any wall on the same hit has
	// changed its speeds. It neither bounces nor slips off an edge it only
	// partly rests on (ScummVM slid it off at 16 per run). The controlled
	// NPC keeps ScummVM's handling, which the Templar edge-slide fixes
	// (#84, #207) are built on.
	const bool cruOriginal = GAME_IS_REMORSE &&
		(!actor || actor->getObjId() != World::get_instance()->getControlledNPCNum());
	if (cruOriginal && (dirs & 4) && _zSpeed < 0) {
		if (dirs & 3)
			cruWallHit(item, actor != nullptr, dirs);
		if (_logLanding)
			Templar::logEvent("gravity floor stop %u dirs %u", item->getObjId(), dirs);
		item->clearFlag(Item::FLG_BOUNCING);
		terminateDeferred();
		fallStopped();
		return;
	}
#endif
	// only blocked going down?
	if (dirs == 4 && _zSpeed < 0) {

		// If it landed on top of hititem and hititem is not land, the item
		// should always bounce.

		bool termFlag = true;
		Item *hititem = getItem(hititemid);
		if (!hititem)
			return; // shouldn't happen..

		CurrentMap *cm = World::get_instance()->getCurrentMap();
		Box target = item->getWorldBox();
		Box empty;
		PositionInfo info = cm->getPositionInfo(target, empty, item->getShapeInfo()->_flags, _itemNum);
		if (!info.valid || !info.supported) {
			// Reset speed and continue to slip off
			termFlag = false;
			_zSpeed = 0;

#ifdef TEMPLAR
			// Templar: slide from the middle of the footprint. getCentre() is
			// shifted in y by the item's height (a screen centre), so a tall
			// actor whose middle was just off an edge got no slide speed at all
			// and hung there for ever (the Silencer after a jump onto a chest).
			pt = item->getLocation();
			{
				int32 fx, fy, fz;
				item->getFootpadWorld(fx, fy, fz);
				pt.x -= fx / 2;
				pt.y -= fy / 2;
			}
			// If the slide can't get him off (something blocks the open side,
			// so he bounces back each time), let him rest where he is. A real
			// slide is over in a few steps.
			if (++_slipCount >= 30) {
				restOnEdge(item);
				return;
			}
#else
			pt = item->getCentre();
#endif
			target = hititem->getWorldBox();
			if (ABS(_xSpeed) < 16) {
				if (pt.x + 16 > target._x)
					_xSpeed = 16;
				else if (pt.x - 16 < target._x - target._xd)
					_xSpeed = -16;
			}

			if (ABS(_ySpeed) < 16) {
				if (pt.y + 16 > target._y)
					_ySpeed = 16;
				else if (pt.y - 16 < target._y - target._yd)
					_ySpeed = -16;
			}
#ifdef TEMPLAR
			// Only the fall was blocked: slide on along the edge in this same
			// run (the original's collision reports each axis on its own).
			// Waiting for the next run as well halved the slide, so he hung
			// on a ledge for a third of a second before dropping.
			if (GAME_IS_REMORSE && (_xSpeed || _ySpeed)) {
				const Point3 at = item->getLocation();
				item->collideMove(at.x + _xSpeed, at.y + _ySpeed, at.z, false, false);
			}
#endif
		} else if (_zSpeed < -2 && !actor) {
#ifdef BOUNCE_DIAG
			debugC(kDebugObject, "item %u bounce [%u]: hit %u",
				_itemNum, Kernel::get_instance()->getFrameNum(), hititem->getObjId());
#endif

			if (GAME_IS_U8 && (!hititem->getShapeInfo()->is_land() || _zSpeed < -2 * _gravity)) {
				// Bounce!
				termFlag = false;
#ifdef BOUNCE_DIAG
				int xspeedold = _xSpeed;
				int yspeedold = _ySpeed;
				int zspeedold = _zSpeed;
#endif
				_zSpeed = 0 - _zSpeed / 3;
				int approx_v = ABS(_xSpeed) + ABS(_ySpeed) + _zSpeed;

				Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();

				// Apply an impulse on the x/y plane in a random direction
				// in a 180 degree pie around the original vector in x/y
				double heading_r = atan2((double)_ySpeed, (double)_xSpeed);
				double deltah_r = static_cast<double>(rs.getRandomNumber(UINT_MAX)) * M_PI / UINT_MAX - M_PI / 2.0;
#ifdef BOUNCE_DIAG
				double headingold_r = heading_r;
#endif
				heading_r += deltah_r;
				if (heading_r > M_PI) heading_r -= 2 * M_PI;
				if (heading_r < -M_PI) heading_r += 2 * M_PI;
				_ySpeed += static_cast<int>(sin(heading_r) *
				                           static_cast<double>(approx_v));
				_xSpeed += static_cast<int>(cos(heading_r) *
				                           static_cast<double>(approx_v));

				if (hititem->getShapeInfo()->is_land()) {
					// Bouncing off land; this bounce approximates what's
					// seen in the original U8 when the key thrown by
					// Kilandra's daughters ghost lands on the grass.
					_xSpeed /= 4;
					_ySpeed /= 4;
					_zSpeed /= 2;
					if (_zSpeed == 0)
						termFlag = true;
				} else {
					// Not on land; this bounce approximates what's seen
					// in the original U8 when Kilandra's daughters ghost
					// throws a key at the Avatar's head
					if (ABS(_ySpeed) > 2) _ySpeed /= 2;
					if (ABS(_xSpeed) > 2) _xSpeed /= 2;
				}
#ifdef BOUNCE_DIAG
				debugc(kDebugObject, "item %u bounce [%u]: speed was (%d, %d, %d) new _zSpeed %d heading %lf impulse %lf (%d, %d), termFlag: %d",
					  _itemNum, Kernel::get_instance()->getFrameNum(),
					  xspeedold, yspeedold, zspeedold
					  _zSpeed, headingold_r, heading_r,
					  (_xSpeed - xspeedold), (_ySpeed - yspeedold), termFlag);
#endif
			} else {
#ifdef BOUNCE_DIAG
				debugC(kDebugObject, "item %u bounce [%u]: no bounce",
					  _itemNum, Kernel::get_instance()->getFrameNum());
#endif
			}
		} else {
#ifdef BOUNCE_DIAG
			debugC(kDebugObject, "item %u bounce [%u]: slow hit",
				  _itemNum, Kernel::get_instance()->getFrameNum());
#endif
		}

		if (termFlag) {
			item->clearFlag(Item::FLG_BOUNCING);
			terminateDeferred();
		} else {
			item->setFlag(Item::FLG_BOUNCING);
		}

#ifdef TEMPLAR
		// No Remorse lands once, when the gravity process ends (1038:04bc),
		// not on every bounce.
		if (termFlag || !GAME_IS_REMORSE)
			fallStopped();
#else
		fallStopped();
#endif
	} else {

		// blocked in some other direction than strictly downward

#ifdef TEMPLAR
		// Templar: sliding off an edge into something solid: it would only
		// bounce back onto the edge and try again, for ever. Rest there.
		if (_slipCount > 0 && _zSpeed == 0 && (dirs & 3) && ++_slipBlocked >= 2) {
			restOnEdge(item);
			return;
		}
#endif

		// invert and decrease speed in all blocked directions

#ifdef BOUNCE_DIAG
		int xspeedold = _xSpeed;
		int yspeedold = _ySpeed;
		int zspeedold = _zSpeed;
#endif

#ifdef TEMPLAR
		// Not the controlled NPC: he keeps ScummVM's bounce (see above).
		if (cruOriginal) {
			cruWallHit(item, actor != nullptr, dirs);
		} else {
#endif
		if (dirs & 1)
			_xSpeed = -_xSpeed / 2;
		if (dirs & 2)
			_ySpeed = -_ySpeed / 2;
		if (dirs & 4)
			_zSpeed = -_zSpeed / 2;
#ifdef TEMPLAR
		}
#endif

#ifdef BOUNCE_DIAG
		debugC(kDebugObject, "item %u bounce [%u]: speed was (%d, %d, %d) new speed (%d, %d, %d)",
			  _itemNum, Kernel::get_instance()->getFrameNum(),
			  xspeedold, yspeedold, zspeedold ,
			  _xSpeed, _ySpeed, _zSpeed);
#endif

		item->setFlag(Item::FLG_BOUNCING);

	}
}


void GravityProcess::terminate() {
	//signal item GravityProcess is gone
	Item *item = getItem(_itemNum);
	if (item) {
		// This is strange, but not impossible (one terminates
		// and another starts before terminate() gets called).
		// Don't reset the item's gravityPID in this case.
		if (item->getGravityPID() != 0 && item->getGravityPID() != _pid)
			warning("GravityProcess::terminate %d on item %d which now has gravityPID %d",
					_pid, (ObjId)_itemNum, item->getGravityPID());
		else
			item->setGravityPID(0);

		// no longer bouncing
		item->clearFlag(Item::FLG_BOUNCING);
	}

	Process::terminate();
}

void GravityProcess::fallStopped() {
	// actors take a hit if they fall
	// CHECKME: might need to do a 'die' animation even if actor is dead

	Actor *actor = getActor(_itemNum);
	if (actor && !actor->isDead()) {
		int height = actor->getFallStart() - actor->getZ();
		if (GAME_IS_U8)
			actorFallStoppedU8(actor, height);
		else
			actorFallStoppedCru(actor, height);
	}
}

void GravityProcess::actorFallStoppedU8(Actor *actor, int height) {
	if (height >= 80) {
		int damage = 0;

		if (height < 104) {
			// medium fall: take some damage
			damage = (height - 72) / 4;
		} else {
			// high fall: die
			damage = actor->getHP();
		}

		actor->receiveHit(0, actor->getDir(), damage,
						  WeaponInfo::DMG_FALLING | WeaponInfo::DMG_PIERCE);

		// 'ooof'
		AudioProcess *audioproc = AudioProcess::get_instance();
		if (audioproc) audioproc->playSFX(51, 250, _itemNum, 0); // CONSTANT!
	}

	if (!actor->isDead() && actor->getLastAnim() != Animation::die && !actor->hasActorFlags(Actor::ACT_STUNNED)) {
		Kernel *kernel = Kernel::get_instance();

		// play land animation, overriding other animations
		kernel->killProcesses(_itemNum, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, false); // CONSTANT!
		ProcId lpid = actor->doAnim(Animation::land, dir_current);

		if (actor->isInCombat()) {
			// need to get back to a combat stance to prevent weapon from
			// being drawn again
			ProcId spid = actor->doAnim(Animation::combatStand, dir_current);
			Process *sp = kernel->getProcess(spid);
			sp->waitFor(lpid);
		}
	}
}

#ifdef TEMPLAR
void GravityProcess::itemsOnTop(Item *item, UCList &list) {
	LOOPSCRIPT(script, LS_TOKEN_TRUE);
	World::get_instance()->getCurrentMap()->surfaceSearch(&list, script, sizeof(script), item, true, false, false);
}

// Keycards are the only keys in No Remorse. A body (or a card) that falls
// may end up out of reach (in a pit, or the chemical pools that destroy what
// falls in), and with it the only card for a door: the Silencer gets the
// cards at once instead, as if he had searched the body.
void GravityProcess::rescueKeycards(Item *falling) {
	MainActor *av = getMainActor();
	if (!av || !falling)
		return;
	Common::Array<Item *> cards;
	if (falling->getShape() == kKeycardShape) {
		cards.push_back(falling);
	} else if (Container *c = dynamic_cast<Container *>(falling)) {
		while (Item *card = c->getFirstItemWithShape(kKeycardShape, true)) {
			// Taking a card destroys it (the keyring keeps its bit).
			Templar::logEvent("keycard %u (frame %u, door %u) on falling item %u: given to the Silencer",
			                  card->getObjId(), card->getFrame(), card->getQuality() & 0xff, falling->getObjId());
			if (!av->addItemCru(card, true))
				break;
		}
	}
	for (Item *card : cards) {
		Templar::logEvent("keycard %u (frame %u, door %u) falling: given to the Silencer", card->getObjId(),
		                  card->getFrame(), card->getQuality() & 0xff);
		av->addItemCru(card, true);
	}
}

void GravityProcess::dropFloatingBodies() {
	CurrentMap *cm = World::get_instance()->getCurrentMap();
	ObjectManager *om = ObjectManager::get_instance();
	for (uint32 id = 256; id < 0x10000; id++) {
		Container *body = dynamic_cast<Container *>(om->getObject(id));
		if (!body || dynamic_cast<Actor *>(body) || body->getParent() || body->getGravityPID())
			continue;
		const ShapeInfo *si = body->getShapeInfo();
		// Bodies are the containers you walk through; crates and chests are solid.
		if (!si || si->is_solid())
			continue;
		Box box = body->getWorldBox();
		Box empty;
		PositionInfo info = cm->getPositionInfo(box, empty, si->_flags, id);
		if (!info.supported) {
			const Point3 p = body->getLocation();
			Templar::logEvent("body %u shape 0x%X at %d %d %d: nothing holds it up, it falls", id, body->getShape(),
			                  p.x, p.y, p.z);
			body->hurl(0, 0, 0, 2);
		}
	}
}

void GravityProcess::dropItemsOnTop(UCList &list) {
	const ObjId avatar = World::get_instance()->getControlledNPCNum();
	for (uint32 i = 0; i < list.getSize(); i++) {
		Item *above = getItem(list.getuint16(i));
		// The Silencer checks his own footing (CruAvatarMoverProcess), and
		// live NPCs keep their own feet. Solid things (crates, walls) stay as
		// the original has them.
		if (!above || above->getObjId() == avatar || above->getGravityPID() || above->getParent() ||
			dynamic_cast<Actor *>(above))
			continue;
		const ShapeInfo *si = above->getShapeInfo();
		if (!si || si->is_solid())
			continue;
		Box box = above->getWorldBox();
		Box empty;
		PositionInfo info = World::get_instance()->getCurrentMap()->getPositionInfo(box, empty, si->_flags, above->getObjId());
		if (_logLanding)
			Templar::logEvent("item %u shape 0x%X on a moving item: %s", above->getObjId(), above->getShape(),
			                  info.supported ? "still held up" : "falls");
		// No Remorse's loose items (bodies, clips) have "fixed" shapes and no
		// weight, so Item::fall() would leave them in the air: throw directly.
		if (!info.supported) {
			rescueKeycards(above);
			if (getItem(above->getObjId()))
				above->hurl(0, 0, 0, 2);
		}
	}
}

#endif
#ifdef TEMPLAR
bool GravityProcess::_logLanding = false;

// CRUSADER.EXE 1038:04bc (the gravity process's destructor): only object 1,
// the Silencer, lands with an animation, when alive, after falling more than
// 2 steps of 8, unless his last animation was one of these: quick jump
// (0x3a), the combat rolls (0x3d, 0x3e, kneeling 0x17, 0x18), or (10e8:21ad)
// running (3), combat running (0x30, 0x31) or the forward jump (0x38).
// ScummVM let every NPC land, and listed Animation::run, which is action 1
// in Crusader (walking), instead of action 3 (runCru).
bool GravityProcess::cruLandsWithAnim(ObjId actor, Animation::Sequence lastanim, int height) {
	if (actor != 1)
		return false;
	if (height / 8 <= 2)
		return false;
	switch (lastanim) {
	case Animation::quickJumpCru:
	case Animation::combatRollLeft:
	case Animation::combatRollRight:
	case Animation::kneelCombatRollLeft:
	case Animation::kneelCombatRollRight:
	case Animation::runCru:
	case Animation::combatRunSmallWeapon:
	case Animation::combatRunLargeWeapon:
	case Animation::jumpForward:
		return false;
	default:
		return true;
	}
}
#endif

void GravityProcess::actorFallStoppedCru(Actor *actor, int height) {
	Animation::Sequence lastanim = actor->getLastAnim();
	Kernel *kernel = Kernel::get_instance();

#ifdef TEMPLAR
	if (GAME_IS_REMORSE) {
		const bool lands = cruLandsWithAnim(actor->getObjId(), lastanim, height);
		if (_logLanding)
			Templar::logEvent("landing npc %u anim 0x%X height %d: %s", actor->getObjId(), lastanim, height,
			                  lands ? "land" : "none");
		if (!lands)
			return; // the original wakes no animation here
		kernel->killProcesses(_itemNum, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, false);
		ProcId lpid = actor->doAnim(Animation::jumpLanding, dir_current);
		actor->doAnimAfter(actor->isInCombat() ? Animation::combatStand : Animation::stand, dir_current, lpid);
		AudioProcess *audioproc = AudioProcess::get_instance();
		if (audioproc)
			audioproc->playSFX(0x8f, 250, _itemNum, 0);
		return;
	}
#endif

	if (!actor->isDead() &&
		height / 8 > 2 &&
		(lastanim != Animation::quickJumpCru &&
		 lastanim != Animation::combatRollLeft &&
		 lastanim != Animation::combatRollRight &&
		 lastanim != Animation::kneelCombatRollLeft &&
		 lastanim != Animation::kneelCombatRollRight &&
		 lastanim != Animation::run &&
		 lastanim != Animation::jumpForward &&
		 lastanim != Animation::combatRunSmallWeapon &&
		 lastanim != Animation::combatRunLargeWeapon)) {
		// play land animation, overriding other animations
		kernel->killProcesses(_itemNum, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, false); // CONSTANT!
		ProcId lpid = actor->doAnim(Animation::jumpLanding, dir_current);

		Animation::Sequence nextanim = actor->isInCombat() ? Animation::combatStand : Animation::stand;
		actor->doAnimAfter(nextanim, dir_current, lpid);

		// 'ooof' (Note: same sound no is used in No Remorse and No Regret)
		AudioProcess *audioproc = AudioProcess::get_instance();
		if (audioproc) audioproc->playSFX(0x8f, 250, _itemNum, 0); // CONSTANT!
	} else {

		Process *currentanim = kernel->findProcess(_itemNum, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE);
		if (currentanim) {
			// TODO: Is this the right thing?
			currentanim->wakeUp(0);
		}
	}
}

Common::String GravityProcess::dumpInfo() const {
	return Process::dumpInfo() +
		Common::String::format(", _gravity: %d, speed: (%d, %d, %d)", _gravity, _xSpeed, _ySpeed, _zSpeed);
}


#ifdef TEMPLAR
// CRUSADER.EXE 1038:06d2 divides speeds by 4 as ((v < 0 ? v + 1 : v) >> 2).
static int32 cruQuarter(int32 v) {
	return (v < 0 ? v + 1 : v) >> 2;
}

void GravityProcess::cruWallHit(Item *item, bool isNpc, uint8 dirs) {
	// CRUSADER.EXE 1038:06d2, a hit that is not only the floor: a
	// low-friction item gets a random nudge (the original's "drop the wall
	// bits unless 0x400" is dead code: 0x400 is set on every hit just
	// before it); the others lose 3/4 of their x/y speed; z
	// keeps a quarter when z itself was not blocked; a wall reverses the
	// speed on its axis, but an NPC just stops there. ScummVM halved and
	// reversed the speed on each blocked axis.
	const int32 oldx = _xSpeed, oldy = _ySpeed, oldz = _zSpeed;
	const bool sliding = _slipCount > 0;
	if (!sliding) {
		if (item->hasFlags(Item::FLG_LOW_FRICTION)) {
			Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
			const int r = rs.getRandomNumber(11);
			if (r < 4)
				_xSpeed += (_xSpeed < 0) ? 1 : (_xSpeed > 0 ? -1 : 0);
			else if (r < 8)
				_ySpeed += (_ySpeed < 0) ? 1 : (_ySpeed > 0 ? -1 : 0);
			else if (r == 8)
				_xSpeed++;
			else if (r == 9)
				_xSpeed--;
			else if (r == 10)
				_ySpeed++;
			else
				_ySpeed--;
		}
		if (!item->hasFlags(Item::FLG_LOW_FRICTION) || (dirs & 3)) {
			_xSpeed = cruQuarter(_xSpeed);
			_ySpeed = cruQuarter(_ySpeed);
		}
	}
	if (!(dirs & 4))
		_zSpeed = cruQuarter(_zSpeed);
	else
		_zSpeed = -_zSpeed / 2; // upward hits only: floor hits stop in run()
	if (dirs & 1)
		_xSpeed = (isNpc && !sliding) ? 0 : -_xSpeed;
	if (dirs & 2)
		_ySpeed = (isNpc && !sliding) ? 0 : -_ySpeed;
	if (_logLanding)
		Templar::logEvent("gravity wall hit %u dirs %u speed %d %d %d -> %d %d %d", item->getObjId(), dirs,
		         oldx, oldy, oldz, _xSpeed, _ySpeed, _zSpeed);
}

bool GravityProcess::cruFall(const Actor *actor) const {
	if (!GAME_IS_REMORSE || !actor || actor->getObjId() != World::get_instance()->getControlledNPCNum())
		return false;
	return !ConfMan.hasKey("fall_original") || ConfMan.getBool("fall_original");
}

uint8 GravityProcess::cruCornerSupport(const Item *item) {
	// CRUSADER.EXE 1038:0072 (via 1038:0000): which quarters of the item's
	// footprint rest on something solid whose top is exactly at the item's
	// feet: 8 = low x low y, 4 = low x high y, 1 = high x low y, 2 = high x
	// high y; 0x10 when two opposite quarters do (fully supported). Support
	// needs the solid bit on both (or the damaging bit on both: 1010:0000).
	LOOPSCRIPT(script, LS_TOKEN_TRUE);
	UCList list(2);
	World::get_instance()->getCurrentMap()->surfaceSearch(&list, script, sizeof(script), item, false, true, false);
	const Box b = item->getWorldBox();
	const int32 x0 = b._x - b._xd + 1, y0 = b._y - b._yd + 1;
	const int32 loX = (x0 + b._x) >> 1, hiX = (x0 + b._x + 1) >> 1;
	const int32 loY = (y0 + b._y) >> 1, hiY = (y0 + b._y + 1) >> 1;
	const uint32 mask = ShapeInfo::SI_SOLID | ShapeInfo::SI_DAMAGING;
	const uint32 mine = item->getShapeInfo()->_flags & mask;
	uint8 c = 0;
	for (unsigned int i = 0; i < list.getSize(); i++) {
		const Item *s = getItem(list.getuint16(i));
		if (!s || !(s->getShapeInfo()->_flags & mine))
			continue;
		const Box sb = s->getWorldBox();
		const int32 sx0 = sb._x - sb._xd + 1, sy0 = sb._y - sb._yd + 1;
		if (sx0 <= loX) {
			if (sy0 <= loY)
				c |= 8;
			if (hiY <= sb._y)
				c |= 4;
		}
		if (hiX <= sb._x) {
			if (sy0 <= loY)
				c |= 1;
			if (hiY <= sb._y)
				c |= 2;
		}
	}
	if (((c & 8) && (c & 2)) || ((c & 4) && (c & 1)))
		c |= 0x10;
	return c;
}

// CRUSADER.EXE 1038:06d2 nudges a speed under 16 on a ledge 4 further on
// (a still one to 0 or -4 at random).
static int32 cruEdgeNudge(int32 v) {
	if (ABS(v) >= 16)
		return v;
	if (v > 0)
		return v + 4;
	if (v < 0)
		return v - 4;
	return Ultima8Engine::get_instance()->getRandomSource().getRandomNumber(1) ? 0 : -4;
}

void GravityProcess::cruFallHit(Actor *actor, uint8 dirs) {
	// CRUSADER.EXE 1038:06d2, the controlled NPC (10a0:00c1) hitting
	// something: before he starts sliding (+0x3a), x/y lose 3/4; z keeps a
	// quarter unless z itself was blocked; a wall stops him on its axis
	// (while sliding it sends him back). On the floor, the gravity taken
	// this run is given back and, falling, the quarters of his footprint
	// that rest on something push him 4 away from it; resting on two
	// opposite quarters ends the fall, else speeds under 16 grow 4 off the
	// ledge, z is 0 and he slides on until he drops. ScummVM slipped him
	// off at 16 at once, and only when his middle (Templar) was unsupported.
	const int32 oldx = _xSpeed, oldy = _ySpeed, oldz = _zSpeed;
	// The original's sweep blocks each axis on its own: when only the fall
	// was stopped, he still moves this run's x/y (ScummVM's move stops
	// whole at the first hit).
	if ((dirs & 4) && !(dirs & 3) && (oldx || oldy)) {
		const Point3 at = actor->getLocation();
		uint8 more = 0;
		ObjId hit = 0;
		actor->collideMove(at.x + oldx, at.y + oldy, at.z, false, false, &hit, &more);
		dirs |= more & 3;
	}
	const bool sliding = _slipCount > 0;
	if (!sliding) {
		_xSpeed = cruQuarter(_xSpeed);
		_ySpeed = cruQuarter(_ySpeed);
	}
	if (!(dirs & 4))
		_zSpeed = cruQuarter(_zSpeed);
	if (dirs & 1)
		_xSpeed = sliding ? -_xSpeed : 0;
	if (dirs & 2)
		_ySpeed = sliding ? -_ySpeed : 0;
	actor->setFlag(Item::FLG_BOUNCING);
	uint8 c = 0;
	if (dirs & 4) {
		_zSpeed += _gravity;
		if (_zSpeed < 1) {
			c = cruCornerSupport(actor);
			if ((c & 9) && !(c & 6))
				_ySpeed += 4;
			if ((c & 3) && !(c & 0xc))
				_xSpeed -= 4;
			if ((c & 6) && !(c & 9))
				_ySpeed -= 4;
			if ((c & 0xc) && !(c & 3))
				_xSpeed += 4;
		}
		if (c & 0x10) {
			if (_logLanding)
				Templar::logEvent("fall rests %u dirs %u support 0x%X", actor->getObjId(), dirs, c);
			actor->clearFlag(Item::FLG_BOUNCING);
			terminateDeferred();
			fallStopped();
			return;
		}
		_xSpeed = cruEdgeNudge(_xSpeed);
		_ySpeed = cruEdgeNudge(_ySpeed);
		_zSpeed = 0;
		// Templar safety (as before): a slide that never gets him off,
		// boxed in on a ledge, ends after 30 runs where he stands.
		if (++_slipCount >= 30) {
			restOnEdge(actor);
			return;
		}
	}
	if (_logLanding)
		Templar::logEvent("fall hit %u dirs %u support 0x%X speed %d %d %d -> %d %d %d", actor->getObjId(), dirs, c,
		         oldx, oldy, oldz, _xSpeed, _ySpeed, _zSpeed);
}

void GravityProcess::restOnEdge(Item *item) {
	if (_itemNum == World::get_instance()->getControlledNPCNum()) {
		const Point3 at = item->getLocation();
		Templar::setRestSpot(at.x, at.y, at.z);
	}
	item->clearFlag(Item::FLG_BOUNCING);
	terminateDeferred();
	fallStopped();
}
#endif

void GravityProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);

	ws->writeUint32LE(static_cast<uint32>(_gravity));
	ws->writeUint32LE(static_cast<uint32>(_xSpeed));
	ws->writeUint32LE(static_cast<uint32>(_ySpeed));
	ws->writeUint32LE(static_cast<uint32>(_zSpeed));
}

bool GravityProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;

	_gravity = static_cast<int>(rs->readUint32LE());
	_xSpeed = static_cast<int>(rs->readUint32LE());
	_ySpeed = static_cast<int>(rs->readUint32LE());
	_zSpeed = static_cast<int>(rs->readUint32LE());

	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
