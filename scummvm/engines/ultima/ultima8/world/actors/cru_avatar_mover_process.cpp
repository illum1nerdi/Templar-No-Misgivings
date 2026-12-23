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

#include "ultima/ultima8/world/actors/cru_avatar_mover_process.h"

#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/misc/direction_util.h"
#include "ultima/ultima8/audio/audio_process.h"

#ifdef TEMPLAR
#include "game/combat-logic.h"
#include "game/weapon-tweaks.h"
#include "game/falling.h"
#include "ultima/ultima8/world/actors/animation_tracker.h"
#include "game/movement.h"
#include "platform/held-input.h"
#include "game/templar-search.h"
#include "game/movement-logic.h"
#include "game/pad-controls.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/anim_dat.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/world/actors/anim_action.h"
#endif

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(CruAvatarMoverProcess)

static const int REBEL_BASE_MAP = 40;

CruAvatarMoverProcess::CruAvatarMoverProcess() : AvatarMoverProcess(),
_avatarAngle(-1), _SGA1Loaded(false), _nextFireTick(0), _lastNPCAlertTick(0) {
}


CruAvatarMoverProcess::~CruAvatarMoverProcess() {
}

#ifdef TEMPLAR
bool CruAvatarMoverProcess::_cruSideLog = false;
#endif

static bool _isAnimRunningWalking(Animation::Sequence anim) {
	return (anim == Animation::run || anim == Animation::combatRunSmallWeapon ||
			anim == Animation::walk);
}

#ifdef TEMPLAR
// Templar: the engine only notices that the floor under the Silencer has gone when an
// animation step checks for support, so standing on a floor panel that falls away left him
// hanging in the air until he moved again. Check his footing every frame while he isn't
// animating. "instant_falling" (default on) drops him at once (Item::hurl skips its first
// sleep for him too); off waits about as long as the DOS original (game/falling.h).
void CruAvatarMoverProcess::checkFooting() {
	Actor *avatar = getControlledActor();
	const uint32 now = Kernel::get_instance()->getFrameNum();
	if (!avatar || avatar->isBusy() || avatar->getGravityPID() || avatar->isDead() ||
	        avatar->getZ() <= 0 || !avatar->hasFlags(Item::FLG_FASTAREA) ||
	        avatar->getLastAnim() == Animation::hang) {
		_unsupportedSince = 0;
		return;
	}

	const Box box = avatar->getWorldBox();
	const PositionInfo info = World::get_instance()->getCurrentMap()->getPositionInfo(
		box, box, avatar->getShapeInfo()->_flags, avatar->getObjId());
	const Point3 at = avatar->getLocation();
	if (info.supported || Templar::atRestSpot(at.x, at.y, at.z)) {
		_unsupportedSince = 0;
		return;
	}

	if (!_unsupportedSince) {
		_unsupportedSince = now;
		return; // a frame's grace, for platforms that move their riders a frame later
	}

	const uint32 wait = Templar::instantFalling() ? 1 : kClassicFallFrames;
	if (now - _unsupportedSince < wait)
		return;

	_unsupportedSince = 0;
	avatar->fall();
}
#endif

void CruAvatarMoverProcess::run() {

	// Even when we are not doing anything (because we're waiting for an anim)
	// we check if the combat angle needs updating - this keeps it smooth.

	const Actor *avatar = getControlledActor();

	// Controlled actor may have gone
	if (!avatar)
		return;

#ifdef TEMPLAR
	// A turn to set off (checkTurn) is over once the mover runs again.
	Templar::moveSetStartTurn(false);
	Templar::moveSetKeyTurn(false);
	checkFooting();

	// The rest of a burst goes whether fire is still held or not (CRUSADER.EXE 1130:01a5).
	if (_burstLeft > 0 && Kernel::get_instance()->getTickNum() >= _burstNextTick)
		tryAttack(true);

	// Templar: the controller's twin-stick moves, when it is in use.
	Templar::padTick();
	modernInterrupt();
	if (runPadJump() || runPad())
		return;

	// Keyboard: the original (1130:12d6) runs on Shift XOR CapsLock, so
	// CapsLock is a run lock and Shift then walks (move_caps_run_lock).
	struct CapsRunFlip {
		uint32 &_flags;
		bool _on;
		CapsRunFlip(uint32 &flags, bool on) : _flags(flags), _on(on) {
			if (_on)
				_flags ^= MOVE_RUN;
		}
		~CapsRunFlip() {
			if (_on)
				_flags ^= MOVE_RUN;
		}
	} capsRunFlip(_movementFlags, Templar::capsLockOn() && Templar::moveTuning().capsRunLock);
#endif

	// When in combat and not running, update the angle.
	// Otherwise, angle is kept as -1 and direction is just actor dir.
	if (avatar->isInCombat() && (avatar->getLastAnim() != Animation::run)) {
		if (_avatarAngle < 0) {
			_avatarAngle = Direction_ToCentidegrees(avatar->getDir());
		}
		if (!hasMovementFlags(MOVE_FORWARD | MOVE_JUMP | MOVE_STEP)) {
			// See comment on _avatarAngle in header about these constants
			bool fastTurn = hasMovementFlags(MOVE_RUN);
#ifdef TEMPLAR
			// Modern: the keyboard turns fast with the weapon out, Shift
			// slows it for fine aiming (Illuminerdi).
			if (Templar::moveTuning().modern && Templar::moveTuning().shiftSlowsAim && keyboardTurning())
				fastTurn = !fastTurn;
#endif
			if (hasMovementFlags(MOVE_TURN_LEFT)) {
				if (fastTurn)
					_avatarAngle -= 375;
				else
					_avatarAngle -= 150;

				if (_avatarAngle < 0)
					_avatarAngle += 36000;
			}
			if (hasMovementFlags(MOVE_TURN_RIGHT)) {
				if (fastTurn)
					_avatarAngle += 375;
				else
					_avatarAngle += 150;

				_avatarAngle = _avatarAngle % 36000;
			}
		}
	} else {
		_avatarAngle = -1;
		// Check for a turn request while running or walking.  This only happens
		// once per arrow keydown, so clear the flag.
		if (_isAnimRunningWalking(avatar->getLastAnim())
			&& hasMovementFlags(MOVE_FORWARD)
			&& (hasMovementFlags(MOVE_TURN_LEFT) || hasMovementFlags(MOVE_TURN_RIGHT) ||
				hasMovementFlags(MOVE_PENDING_TURN_LEFT) || hasMovementFlags(MOVE_PENDING_TURN_RIGHT))) {
			Kernel *kernel = Kernel::get_instance();
#ifdef TEMPLAR
			// The original (1130:12d6 -> 1150:31d9) re-aims the walk or run
			// already playing: the stride goes on the new way, no restart.
			if (Templar::moveTuning().turnInStride) {
				for (auto *p : kernel->getProcesses()) {
					ActorAnimProcess *ap = dynamic_cast<ActorAnimProcess *>(p);
					if (!ap || ap->getItemNum() != avatar->getObjId() || ap->is_terminated() ||
						!_isAnimRunningWalking(ap->getAction()))
						continue;
					Animation::Sequence anim = ap->getAction();
					Direction dir = getTurnDirForTurnFlags(avatar->getDir(), avatar->animDirMode(anim));
					clearMovementFlag(MOVE_TURN_LEFT | MOVE_TURN_RIGHT |
									  MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);
					ap->cruSetDir(dir);
					if (_cruSideLog)
						Templar::logEvent("turn in stride: anim %d to dir %d", static_cast<int>(anim), static_cast<int>(dir));
					return;
				}
			}
#endif
			// Stop the current animation and turn now.
			kernel->killProcesses(avatar->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);

			Direction curdir = avatar->getDir();
			Animation::Sequence anim = hasMovementFlags(MOVE_RUN) ? Animation::run : Animation::walk;
			DirectionMode dirmode = avatar->animDirMode(anim);
			Direction dir = getTurnDirForTurnFlags(curdir, dirmode);
			clearMovementFlag(MOVE_TURN_LEFT | MOVE_TURN_RIGHT |
							  MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);
			step(anim, dir);
			return;
		}
	}

	// Pending turns shouldn't stick around.
	clearMovementFlag(MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);

	// Now do the regular process
	AvatarMoverProcess::run();
}

void CruAvatarMoverProcess::clearMovementFlag(uint32 mask) {
	// Set a pending turn if we haven't already cleared the turn
	if ((mask & MOVE_TURN_LEFT) && hasMovementFlags(MOVE_TURN_LEFT))
		setMovementFlag(MOVE_PENDING_TURN_LEFT);
	else if ((mask & MOVE_TURN_RIGHT) && hasMovementFlags(MOVE_TURN_RIGHT))
		setMovementFlag(MOVE_PENDING_TURN_RIGHT);

	AvatarMoverProcess::clearMovementFlag(mask);
}

void CruAvatarMoverProcess::handleHangingMode() {
	// No hanging in crusader, this shouldn't happen?
	assert(false);
}

static bool _isAnimRunningJumping(Animation::Sequence anim) {
	return (anim == Animation::run || anim == Animation::combatRunSmallWeapon ||
			anim == Animation::combatRunLargeWeapon || anim == Animation::jumpForward);
}

static bool _isAnimStartRunning(Animation::Sequence anim) {
	return (anim == Animation::startRun || anim == Animation::startRunSmallWeapon /*||
			// don't test this as it overlaps with kneel :(
			anim == Animation::startRunLargeWeapon*/);
}

bool CruAvatarMoverProcess::checkOneShotMove(Direction direction) {
	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);

	static const MovementFlags oneShotFlags[] = {
		MOVE_ROLL_LEFT, MOVE_ROLL_RIGHT,
		MOVE_STEP_LEFT, MOVE_STEP_RIGHT,
		MOVE_STEP_FORWARD, MOVE_STEP_BACK,
		MOVE_SHORT_JUMP, MOVE_TOGGLE_CROUCH
	};

	static const Animation::Sequence oneShotAnims[] = {
		Animation::combatRollLeft, Animation::combatRollRight,
		Animation::slideLeft, Animation::slideRight,
		Animation::advance, Animation::retreat,
		Animation::jumpForward, Animation::kneelStartCru
	};

	static const Animation::Sequence oneShotKneelingAnims[] = {
		Animation::kneelCombatRollLeft, Animation::kneelCombatRollRight,
		Animation::slideLeft, Animation::slideRight,
		Animation::kneelingAdvance, Animation::kneelingRetreat,
		Animation::jumpForward, Animation::kneelEndCru
	};

#ifdef TEMPLAR
	// The original's key handler (1130:12d6) offers only walk, run and turn
	// in the rebel base (map 40): no rolls, slides, steps or hops
	// (move_rebel_base_no_oneshots).
	if (avatar && avatar->getMapNum() == REBEL_BASE_MAP && Templar::moveTuning().rebelBaseNoOneShots) {
		for (int i = 0; i < ARRAYSIZE(oneShotFlags); i++)
			clearMovementFlag(oneShotFlags[i]);
		return false;
	}
#endif

	for (int i = 0; i < ARRAYSIZE(oneShotFlags); i++) {
		if (hasMovementFlags(oneShotFlags[i])) {
			Animation::Sequence anim = (avatar->isKneeling() ?
							oneShotKneelingAnims[i] : oneShotAnims[i]);
#ifdef TEMPLAR
			// Classic: the grey step keys (Home/End/Del/PgDn) while kneeling
			// stand him up (0x29) in the original (1130:12d6).
			if (avatar->isKneeling() && i >= 2 && i <= 5 &&
				!Templar::modernMovement() && Templar::moveTuning().kneelToWalk) {
				anim = Animation::kneelEndCru;
				avatar->clearActorFlag(Actor::ACT_KNEELING);
			}
			// Classic: the original's roll keys (1130:12d6) play 0x17/0x18
			// standing and 0x3d/0x3e kneeling, the other way round from
			// ScummVM (checked in DOS: standing PgUp = 0x18, which rolls
			// sideways and ends kneeling). move_roll_anims_original.
			if (i < 2 && !Templar::modernMovement() && Templar::moveTuning().rollAnimsOriginal)
				anim = (avatar->isKneeling() ? oneShotAnims[i] : oneShotKneelingAnims[i]);
#endif

			// All the animations should finish with gun drawn, *except*
			// jump which should finish with gun stowed.  For other cases we should
			// toggle.
			bool incombat = avatar->isInCombat();
			bool isjump = (anim == Animation::jumpForward);
			if (mainactor && (incombat == isjump)) {
				mainactor->toggleInCombat();
			}

			clearMovementFlag(oneShotFlags[i]);

#ifdef TEMPLAR
			// A controller roll says which way he faces for it (padRoll).
			if ((oneShotFlags[i] == MOVE_ROLL_LEFT || oneShotFlags[i] == MOVE_ROLL_RIGHT) && _padRollFace >= 0) {
				direction = Direction_FromCentidegrees(_padRollFace);
				if (avatar->animDirMode(anim) == dirmode_8dirs)
					direction = static_cast<Direction>(direction - (static_cast<uint32>(direction) % 2));
				_avatarAngle = _padRollFace;
			}
			_padRollFace = -1;
#endif

			if (anim == Animation::advance || anim == Animation::retreat ||
				anim == Animation::kneelingAdvance || anim == Animation::kneelingRetreat) {
				step(anim, direction);
			} else {
				avatar->doAnim(anim, direction);
			}
			return true;
		}
	}

	return false;
}

void CruAvatarMoverProcess::handleCombatMode() {
	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const Animation::Sequence lastanim = avatar->getLastAnim();
	Direction direction = (_avatarAngle >= 0 ? Direction_FromCentidegrees(_avatarAngle) : avatar->getDir());
	const Direction curdir = avatar->getDir();
	const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();

	if (avatar->getMapNum() == REBEL_BASE_MAP) {
		avatar->clearInCombat();
		return;
	}

	// never idle when in combat
	_idleTime = 0;

	if (stasis)
		return;

	if (checkOneShotMove(direction))
		return;

	if (hasMovementFlags(MOVE_FORWARD)) {
		Animation::Sequence nextanim;
		if (hasMovementFlags(MOVE_STEP)) {
			nextanim = avatar->isKneeling() ?
							Animation::kneelingAdvance : Animation::advance;
#ifdef TEMPLAR
			// Classic: Alt+Up while kneeling is the standing advance 0x24 in
			// the original (1130:12d6).
			if (avatar->isKneeling() && !Templar::modernMovement() && Templar::moveTuning().kneelToWalk) {
				nextanim = Animation::advance;
				avatar->clearActorFlag(Actor::ACT_KNEELING);
			}
#endif
		} else if (hasMovementFlags(MOVE_RUN) && avatar->hasAnim(Animation::combatRunSmallWeapon)) {
			// Take a step before running
			if (lastanim == Animation::walk || _isAnimRunningJumping(lastanim) || _isAnimStartRunning(lastanim))
				nextanim = Animation::combatRunSmallWeapon;
			else
				nextanim = Animation::startRunSmallWeapon;
#ifdef TEMPLAR
			if (nextanim == Animation::startRunSmallWeapon)
				nextanim = modernStartAnim(nextanim, Animation::combatRunSmallWeapon);
#endif
#ifdef TEMPLAR
		} else if (hasMovementFlags(MOVE_JUMP) && avatar->isKneeling() &&
				   !Templar::modernMovement() && Templar::moveTuning().kneelToWalk) {
			// Classic: Ctrl+Up while kneeling stands him up (0x29) in the
			// original's key handler (1130:12d6), no jump.
			avatar->doAnim(Animation::kneelEndCru, direction);
			avatar->clearActorFlag(Actor::ACT_KNEELING);
			return;
#endif
		} else if (hasMovementFlags(MOVE_JUMP) && avatar->hasAnim(Animation::jumpForward)) {
#ifdef TEMPLAR
			// Running toward a ledge: keep running and jump from the edge
			// (jump_at_edge, Illuminerdi).
			if ((lastanim == Animation::run || lastanim == Animation::combatRunSmallWeapon) &&
				cruJumpWait(direction)) {
				step(lastanim, direction);
				return;
			}
#endif
			if (lastanim == Animation::walk || lastanim == Animation::run || lastanim == Animation::combatRunSmallWeapon)
				nextanim = Animation::jumpForward;
			else
				nextanim = Animation::jump;
			// Jump always ends out of combat
			avatar->clearInCombat();
#ifdef TEMPLAR
		} else if (avatar->isKneeling() && !Templar::modernMovement() && Templar::moveTuning().kneelToWalk) {
			// Classic: the original's key handler (1130:12d6) starts the
			// walk straight from kneeling, with no kneel-end first
			// (move_kneel_to_walk).
			avatar->clearActorFlag(Actor::ACT_KNEELING);
			nextanim = Animation::walk;
			if (mainactor)
				mainactor->toggleInCombat();
#endif
		} else if (avatar->isKneeling()) {
			avatar->doAnim(Animation::kneelEndCru, direction);
			avatar->clearActorFlag(Actor::ACT_KNEELING);
			return;
		} else {
			// moving forward from combat stows weapon
			nextanim = Animation::walk;
			if (mainactor)
				mainactor->toggleInCombat();
		}

		// Ensure the dir we are about to use is valid
		if (avatar->animDirMode(nextanim) == dirmode_8dirs)
			direction = static_cast<Direction>(direction - (static_cast<uint32>(direction) % 2));

		// don't check weapon here, Avatar can go straight from drawn-weapon to
		// walking forward.
		step(nextanim, direction);
		return;
	} else if (hasMovementFlags(MOVE_BACK)) {
		Animation::Sequence nextanim;
		if (hasMovementFlags(MOVE_JUMP)) {
			if (!avatar->isKneeling() && avatar->hasAnim(Animation::kneelStartCru)) {
				nextanim = Animation::kneelStartCru;
				avatar->setActorFlag(Actor::ACT_KNEELING);
			} else {
#ifdef TEMPLAR
				// Classic: Ctrl+Down while kneeling stands him up (0x29) in
				// the original (1130:12d6).
				if (avatar->isKneeling() && !Templar::modernMovement() && Templar::moveTuning().kneelToWalk) {
					avatar->doAnim(Animation::kneelEndCru, direction);
					avatar->clearActorFlag(Actor::ACT_KNEELING);
				}
#endif
				// Do nothing if already kneeling
				return;
			}
		} else {
			nextanim = Animation::retreat;
		}
		step(nextanim, direction);
		return;
	} else if (hasMovementFlags(MOVE_STEP)) {
#ifdef TEMPLAR
		// Classic: Alt+Left/Right while kneeling slides in the original
		// (1130:12d6, no kneel check) instead of standing up.
		if (avatar->isKneeling() && !Templar::modernMovement() && Templar::moveTuning().kneelToWalk &&
			hasMovementFlags(MOVE_TURN_LEFT | MOVE_TURN_RIGHT)) {
			avatar->clearActorFlag(Actor::ACT_KNEELING);
			avatar->doAnim(hasMovementFlags(MOVE_TURN_LEFT) ? Animation::slideLeft : Animation::slideRight, direction);
			return;
		}
#endif
		if (avatar->isKneeling()) {
			avatar->doAnim(Animation::kneelEndCru, direction);
			return;
		} else {
			if (hasMovementFlags(MOVE_TURN_LEFT)) {
				avatar->doAnim(Animation::slideLeft, direction);
				return;
			} else if (hasMovementFlags(MOVE_TURN_RIGHT)) {
				avatar->doAnim(Animation::slideRight, direction);
				return;
			}
		}
	} else if (hasMovementFlags(MOVE_JUMP)) {
		if (hasMovementFlags(MOVE_TURN_LEFT)) {
			if (avatar->isKneeling())
				avatar->doAnim(Animation::kneelCombatRollLeft, direction);
			else
				avatar->doAnim(Animation::combatRollLeft, direction);
			return;
		} else if (hasMovementFlags(MOVE_TURN_RIGHT)) {
			if (avatar->isKneeling())
				avatar->doAnim(Animation::kneelCombatRollRight, direction);
			else
				avatar->doAnim(Animation::combatRollRight, direction);
			return;
		}
	}

	int x, y;
	getMovementFlagAxes(x, y);
	if (x != 0 || y != 0) {
		Direction nextdir = (_avatarAngle >= 0 ? Direction_FromCentidegrees(_avatarAngle) : avatar->getDir());

		// (With the weapon out the turn keys move _avatarAngle at a set rate
		// above, so the turn animations play at the setting-off speed and
		// don't hold that rate back.)
		if (checkTurn(nextdir, true))
			return;

		Animation::Sequence nextanim = Animation::combatStand;
		if ((lastanim == Animation::run || lastanim == Animation::combatRunSmallWeapon) && !hasMovementFlags(MOVE_RUN)) {
			// want to go back to combat mode  from run
			nextanim = Animation::stopRunningAndDrawSmallWeapon;
#ifdef TEMPLAR
			nextanim = modernStopAnim(nextanim);
#endif
		} else if (hasMovementFlags(MOVE_BACK)) {
			nextanim = Animation::retreat;
			nextdir = Direction_Invert(direction);
		}

		if (hasMovementFlags(MOVE_RUN)) {
			nextanim = Animation::combatRunSmallWeapon;
		}

		Animation::Sequence wpnanim = Animation::checkWeapon(nextanim, lastanim);
		step(wpnanim, nextdir);
		return;
	}

	Animation::Sequence idleanim = avatar->isKneeling() ?
						Animation::kneel : Animation::combatStand;

	if (curdir != direction) {
		// Slight hack: don't "wait" for this - we want to keep turning smooth,
		// and the process will not do anything else if an anim is active, so
		// it's safe.
		avatar->doAnim(idleanim, direction);
		return;
	}

	if (hasMovementFlags(MOVE_ATTACKING) && !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
		tryAttack();
		return;
	}

	if (_isAnimRunningJumping(lastanim) || _isAnimStartRunning(idleanim)) {
		idleanim = Animation::stopRunningAndDrawSmallWeapon;
#ifdef TEMPLAR
		idleanim = modernStopAnim(idleanim);
#endif
	}

	// Not doing anything in particular? stand.
	if (lastanim != idleanim) {
		Animation::Sequence nextanim = Animation::checkWeapon(idleanim, lastanim);
#ifdef TEMPLAR
		// Straight from a run into the stance (no stop-and-draw): the weapon is already out.
		if (idleanim == Animation::combatStand && _isAnimRunningJumping(lastanim))
			nextanim = idleanim;
		modernWait(avatar->doAnim(nextanim, direction));
#else
		waitFor(avatar->doAnim(nextanim, direction));
#endif
	}
}

void CruAvatarMoverProcess::handleNormalMode() {
	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const Animation::Sequence lastanim = avatar->getLastAnim();
	Direction direction = avatar->getDir();
	const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();
	const bool rebelBase = (avatar->getMapNum() == REBEL_BASE_MAP);

	if (!rebelBase && hasMovementFlags(MOVE_STEP | MOVE_JUMP) && hasMovementFlags(MOVE_ANY_DIRECTION | MOVE_TURN_LEFT | MOVE_TURN_RIGHT)) {
		// All jump and step movements in crusader are handled identically
		// whether starting from combat mode or not.
		avatar->setInCombat(0);
		handleCombatMode();
		return;
	}

	// Store current idle time. (Also see end of function.)
	uint32 currentIdleTime = _idleTime;
	_idleTime = 0;

	// User toggled combat while in combatRun
	if (avatar->isInCombat()) {
		if (mainactor)
			mainactor->toggleInCombat();
	}

#ifdef TEMPLAR
	// Templar: in Modern, a run that ended against something (the step fell
	// back to standing), was cut during its wind-up, or slowed to a walking
	// step for a moment as the stick passed through the walk zone on its way
	// back to the centre, still stops with the weapon out, as a run does; only
	// walking stops holstered (see modernInterrupt).
	// Classic: the original (1130:12d6) plays the stop-and-draw 0x27 when the
	// keys are let go during the run start (0x26/0x22) too, not only while
	// running (move_run_start_stop).
	const bool ranLast = lastanim == Animation::run ||
		(!Templar::modernMovement() && Templar::moveTuning().armedRun && lastanim == Animation::combatRunSmallWeapon) ||
		(Templar::modernMovement() && _modernRan &&
		 (lastanim == Animation::startRun || lastanim == Animation::stand || lastanim == Animation::walk)) ||
		(!Templar::modernMovement() && Templar::moveTuning().runStartStop &&
		 (lastanim == Animation::startRun || lastanim == Animation::startRunSmallWeapon));
	if (!hasMovementFlags(MOVE_ANY_DIRECTION) && ranLast) {
		_modernRan = false;
#else
	if (!hasMovementFlags(MOVE_ANY_DIRECTION) && lastanim == Animation::run) {
#endif
		// if we were running, slow to a walk before stopping
		// (even in stasis)
		Animation::Sequence nextanim;
		if (rebelBase) {
			nextanim = Animation::stand;
		} else {
			nextanim = Animation::stopRunningAndDrawSmallWeapon;
			// Robots don't slow down from  running
			if (!avatar->hasAnim(nextanim))
				nextanim = Animation::stand;
		}
#ifdef TEMPLAR
		// Templar: Modern movement can stop with the weapon holstered, or
		// play only the end of the stop-and-draw (game/movement.h). A run
		// begun with the weapon holstered also ends holstered (Illuminerdi).
		if (!rebelBase && (Templar::moveTuning().stopHolstered ||
			(Templar::modernMovement() && !_modernRunDrawn))) {
			modernWait(avatar->doAnim(Animation::stand, direction));
			return;
		}
		if (nextanim == Animation::stopRunningAndDrawSmallWeapon)
			nextanim = modernStopAnim(nextanim);
		modernWait(avatar->doAnim(nextanim, direction));
#else
		waitFor(avatar->doAnim(nextanim, direction));
#endif
		avatar->setInCombat(0);
		return;
	}

	// can't do any new actions if in stasis
	if (stasis)
		return;

	if (checkOneShotMove(direction))
		return;

	bool moving = (lastanim == Animation::step || lastanim == Animation::run || lastanim == Animation::walk);

	DirectionMode dirmode = avatar->animDirMode(Animation::step);

	//  if we are trying to move, allow change direction only after move occurs to avoid spinning
	if (moving || !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
		direction = getTurnDirForTurnFlags(direction, dirmode);
	}

	Animation::Sequence nextanim = Animation::walk;

	if (hasMovementFlags(MOVE_RUN)) {
		if (lastanim == Animation::run
			|| lastanim == Animation::startRun
			|| lastanim == Animation::startRunSmallWeapon
			|| lastanim == Animation::combatRunSmallWeapon
			|| lastanim == Animation::walk) {
			// keep running
			nextanim = Animation::run;
		} else {
			// start running
			nextanim = Animation::startRun;
#ifdef TEMPLAR
			nextanim = modernStartAnim(nextanim, Animation::run);
#endif
		}
#ifdef TEMPLAR
		// Classic: with a weapon in the active slot the original runs with
		// it in hand even holstered (0x22 start, 0x30 run; checked in DOS),
		// move_armed_run.
		if (!Templar::modernMovement() && Templar::moveTuning().armedRun && !rebelBase &&
			avatar->getActiveWeapon() && avatar->hasAnim(Animation::combatRunSmallWeapon)) {
			if (nextanim == Animation::run)
				nextanim = Animation::combatRunSmallWeapon;
			else if (nextanim == Animation::startRun)
				nextanim = Animation::startRunSmallWeapon;
		}
#endif
	}

	if (hasMovementFlags(MOVE_FORWARD)) {
		step(nextanim, direction);
		return;
	}

	if (!rebelBase && hasMovementFlags(MOVE_BACK)) {
		if (mainactor)
			mainactor->toggleInCombat();
		step(Animation::retreat, direction);
		return;
	}

	int x, y;
	getMovementFlagAxes(x, y);

	if (x != 0 || y != 0) {
		direction = Direction_Get(y, x, dirmode_8dirs);
		step(nextanim, direction);
		return;
	}

#ifdef TEMPLAR
	// The keyboard's turn keys turn at their own speed (game/movement.h).
	Templar::moveSetKeyTurn(keyboardTurning());
#endif
	if (checkTurn(direction, moving))
		return;
#ifdef TEMPLAR
	Templar::moveSetKeyTurn(false);
#endif

	// doing another animation?
	if (avatar->isBusy())
		return;

	if (hasMovementFlags(MOVE_ATTACKING) && !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
		tryAttack();
		return;
	}

	// not doing anything in particular? stand
	if (lastanim != Animation::stand && currentIdleTime == 0) {
#ifdef TEMPLAR
		// Templar: in Modern, holstering from the combat stance (the holster
		// action, Draw weapon / Combat) plays the holster animation in full,
		// at its own speed, before he stands (the port snapped straight to
		// standing).
		if (Templar::modernMovement() && (lastanim == Animation::combatStand ||
			lastanim == Animation::stopRunningAndDrawSmallWeapon || lastanim == Animation::stopRunningAndDrawLargeWeapon) &&
			avatar->hasAnim(Animation::unreadyWeapon)) {
			modernWait(avatar->doAnim(Animation::unreadyWeapon, direction));
			return;
		}
		modernWait(avatar->doAnim(Animation::stand, direction));
#else
		waitFor(avatar->doAnim(Animation::stand, direction));
#endif
		return;
	}

	// idle
	_idleTime = currentIdleTime + 1;
}

void CruAvatarMoverProcess::step(Animation::Sequence action, Direction direction,
							  bool adjusted) {
	Actor *avatar = getControlledActor();

	// For "start run" animations, don't call it a success unless we can actually run
	Animation::Sequence testaction = _isAnimStartRunning(action) ? Animation::run : action;

	Animation::Result res = avatar->tryAnim(testaction, direction);
	Animation::Result initialres = res;

#ifdef TEMPLAR
	// Templar: slide sideways only around things in the way. Sliding when the step
	// would leave the floor (END_OFF_LAND) carried the Silencer around holes in the
	// floor instead of letting him walk into them, as he does in the original.
	if (res == Animation::FAILURE) {
#else
	if (res != Animation::SUCCESS) {
#endif
		World *world = World::get_instance();
		const CurrentMap *currentmap = world->getCurrentMap();

		// Search right/left gradually increasing distance to see if we can make the move work.

		Direction dir_right = Direction_TurnByDelta(direction, 4, dirmode_16dirs);
		Direction dir_left = Direction_TurnByDelta(direction, -4, dirmode_16dirs);
		Point3 origpt = avatar->getLocation();

		int32 dims[3];
		avatar->getFootpadWorld(dims[0], dims[1], dims[2]);

		// Double the values in original to match our coordinate space
		static const int ADJUSTMENTS[] = {0x20, 0x20, 0x40, 0x40, 0x60, 0x60,
			0x80, 0x80, 0xA0, 0xA0};

		for (int i = 0; i < ARRAYSIZE(ADJUSTMENTS); i++) {
#ifdef TEMPLAR
			// The original (1150:016f) tries the left side (dir - 4) first on
			// each distance, then the right; ScummVM tried the right first.
			Direction testdir = Templar::moveTuning().sideOrderOriginal ? (i % 2 ? dir_right : dir_left)
				: (i % 2 ? dir_left : dir_right);
#else
			Direction testdir = (i % 2 ? dir_left : dir_right);
#endif
			int32 x = origpt.x + Direction_XFactor(testdir) * ADJUSTMENTS[i];
			int32 y = origpt.y + Direction_YFactor(testdir) * ADJUSTMENTS[i];
			int32 z = origpt.z;

			//
			// Check if we can slide from the original point to a different
			// start point (otherwise we might pop through walls, lasers, etc).
			// This is like Item::collideMove, but we want to stop on any blockers
			// and not trigger any events
			//
			bool startvalid = true;
			Common::List<CurrentMap::SweepItem> collisions;
			Point3 end(x, y, z);
			avatar->setLocation(origpt);
			currentmap->sweepTest(origpt, end, dims, avatar->getShapeInfo()->_flags,
								  avatar->getObjId(), true, &collisions);
			for (const auto &collision : collisions) {
				if (!collision._touching && collision._blocking) {
					startvalid = false;
					break;
				}
			}

			if (startvalid) {
				avatar->setLocation(x, y, z);
				res = avatar->tryAnim(testaction, direction);
				if (res == Animation::SUCCESS) {
#ifdef TEMPLAR
					if (CruAvatarMoverProcess::_cruSideLog)
						Templar::logEvent("side step: dir %d try %d to dir %d (%d,%d)",
							static_cast<int>(direction), i, static_cast<int>(testdir),
							static_cast<int>(x - origpt.x), static_cast<int>(y - origpt.y));
#endif
					// move to starting point for real (trigger fast area updates etc)
					avatar->setLocation(origpt);
					avatar->move(x, y, z);
					break;
				}
			}
		}

		if (res != Animation::SUCCESS) {
			// reset location and result (in case it's END_OFF_LAND now)
			// couldn't find a better move.
			avatar->setLocation(origpt);
			res = initialres;
		}
	}

#ifdef TEMPLAR
	// Ledge stop (Illuminerdi): at the very edge, where even the first frames
	// would leave the floor, don't start the step at all (the walk itself
	// stops at the edge, AnimationTracker::_cruLedgeStop).
	// A small step down (a crate top) still starts: the tracker's ledge
	// stop only blocks real drops.
	if (res == Animation::END_OFF_LAND && Templar::ledgeStop()) {
		AnimationTracker first;
		if (first.init(avatar, testaction, direction, nullptr)) {
			first._cruLedgeStop = true;
			for (int n = 0; n < 2 && first.step(); n++) {
			}
			if (first.isBlocked())
				res = Animation::FAILURE;
		}
	}
#endif
	if ((action == Animation::step || action == Animation::run ||
		 action == Animation::startRun || action == Animation::walk)
		&& res == Animation::FAILURE) {
		action = Animation::stand;
	}
	else if ((action == Animation::advance || action == Animation::retreat ||
		 action == Animation::combatRunSmallWeapon ||
		 action == Animation::startRunSmallWeapon)
		&& res == Animation::FAILURE) {
		action = Animation::combatStand;
	}

	bool moving = _isAnimRunningWalking(action);

	if (checkTurn(direction, moving))
		return;

	//debug(6, "Cru avatar step: picked action %d dir %d (test result %d)", action, direction, res);
	avatar->doAnim(action, direction);
}

void CruAvatarMoverProcess::tryAttack(bool burstShot) {
	// Don't do it while this process is waiting
	if (is_suspended())
		return;

	Actor *avatar = getControlledActor();
	if (!avatar || avatar->getMapNum() == REBEL_BASE_MAP || avatar->isBusy())
		return;

	Item *wpn = getItem(avatar->getActiveWeapon());
	if (!wpn || !wpn->getShapeInfo() || !wpn->getShapeInfo()->_weaponInfo)
		return;

	Kernel *kernel = Kernel::get_instance();
#ifdef TEMPLAR
	// A burst finishes on its own (run()); only then does the trigger count again.
	if (!burstShot && (_burstLeft > 0 || kernel->getTickNum() < _nextFireTick))
		return;
#else
	if (kernel->getTickNum() < _nextFireTick)
		return;
#endif

	if (!avatar->isInCombat()) {
		avatar->setInCombat(0);
	}

	AudioProcess *audio = AudioProcess::get_instance();
	const WeaponInfo *wpninfo = wpn->getShapeInfo()->_weaponInfo;

	if (avatar->getObjId() != kMainActorId) {
		// Non-avatar NPCs never need to reload or run out of energy.
		Animation::Sequence fireanim = (avatar->isKneeling() ?
										Animation::kneelAndFire : Animation::attack);
		waitFor(avatar->doAnim(fireanim, avatar->getDir()));
		return;
	}

	int shotsleft;
	if (wpninfo->_ammoShape) {
		shotsleft = wpn->getQuality();
	} else if (wpninfo->_energyUse) {
		shotsleft = avatar->getMana() / wpninfo->_energyUse;
	} else {
		shotsleft = 1;
	}

	if (!shotsleft) {
		Item *ammo = avatar->getFirstItemWithShape(wpninfo->_ammoShape, true);
		if (ammo) {
			// reload now
			// SGA1 is special, it reloads every shot.
			if (wpn->getShape() == 0x332)
				_SGA1Loaded = true;

			wpn->setQuality(wpninfo->_clipSize);
			ammo->setQuality(ammo->getQuality() - 1);
			if (ammo->getQuality() == 0)
				ammo->destroy();

			if (wpninfo->_reloadSound) {
				audio->playSFX(0x2a, 0x80, avatar->getObjId(), 1);
			}
			if (avatar->getObjId() == kMainActorId && !avatar->isKneeling()) {
				avatar->doAnim(Animation::reloadSmallWeapon, dir_current);
			}

#ifdef TEMPLAR
			// CRUSADER.EXE 1130:2790 sleeps 15 ticks, waking as after a shot.
			_nextFireTick = kernel->getTickNum() + Templar::fireWaitTicks(15);
			_burstLeft = 0;
#else
			_nextFireTick = kernel->getTickNum() + 15;
#endif
		} else {
			// no shots left
			audio->playSFX(0x2a, 0x80, avatar->getObjId(), 1);
#ifdef TEMPLAR
			_nextFireTick = kernel->getTickNum() + Templar::fireWaitTicks(20);
			_burstLeft = 0;
#else
			_nextFireTick = kernel->getTickNum() + 20;
#endif
		}
	} else {
		// Check for SGA1 reload anim (which happens every shot)
		if (wpn->getShape() == 0x332 && !avatar->isKneeling() && !_SGA1Loaded) {
			if (wpninfo->_reloadSound) {
				audio->playSFX(0x2a, 0x80, avatar->getObjId(), 1);
			}
			if (avatar->getObjId() == kMainActorId) {
				avatar->doAnim(Animation::reloadSmallWeapon, dir_current);
			}
			_SGA1Loaded = true;
		} else {
			Direction dir = avatar->getDir();
			// Fire event happens from animation
			Animation::Sequence fireanim = (avatar->isKneeling() ?
											Animation::kneelAndFire : Animation::attack);
			uint16 fireanimpid = avatar->doAnim(fireanim, dir);

			if (wpn->getShape() == 0x332)
				_SGA1Loaded = false;

			// Use a shot up
			if (wpninfo->_ammoShape) {
				wpn->setQuality(shotsleft - 1);
			} else if (wpninfo->_energyUse) {
				avatar->setMana(avatar->getMana() - wpninfo->_energyUse);
			}

			// Check if we should alert nearby NPCs
			checkForAlertingNPCs();

#ifdef TEMPLAR
			// The original's pace (see combat-logic.h): delay + 2 ticks between
			// shots, bursts of 2 or 3 rounds 4 ticks apart.
			const uint32 now = kernel->getTickNum();
			if (burstShot)
				_burstLeft--;
			else
				_burstLeft = wpninfo->_burst > 1 ? wpninfo->_burst - 1 : 0;
			_burstNextTick = now + Templar::kBurstGapTicks;
			if (wpninfo->_shotDelay) {
				int wait = Templar::fireWaitTicks(wpninfo->_shotDelay);
				// Weapon tweaks: crouched, the shotgun skips its pump in the
				// original and fires twice as fast; wait as long as the pump.
				if (wpn->getShape() == Templar::kShotgunShape && avatar->isKneeling() && Templar::weaponTweaks())
					wait = Templar::crouchedShotgunWaitTicks(wpninfo->_shotDelay, shotgunPumpTicks());
				_nextFireTick = now + wait;
			} else {
				waitFor(fireanimpid);
			}
			debug(1, "Silencer fires 0x%X at tick %u%s", wpn->getShape(), now, burstShot ? " (burst)" : "");
#else
			if (wpninfo->_shotDelay) {
				_nextFireTick = kernel->getTickNum() + wpninfo->_shotDelay;
			} else {
				waitFor(fireanimpid);
			}
#endif
		}
	}
}

#ifdef TEMPLAR
int CruAvatarMoverProcess::shotgunPumpTicks() const {
	// The pump is the small-weapon reload animation (tryAttack plays it after
	// every standing SG-A1 shot): every frame shows for repeat + 1 ticks.
	const Actor *avatar = getControlledActor();
	if (!avatar)
		return 0;
	const uint32 action = AnimDat::getActionNumberForSequence(Animation::reloadSmallWeapon, avatar);
	const AnimAction *anim = GameData::get_instance()->getMainShapes()->getAnim(avatar->getShape(), action);
	if (!anim)
		return 0;
	return (int)anim->getSize() * (anim->getFrameRepeat() + 1);
}
#endif

void CruAvatarMoverProcess::checkForAlertingNPCs() {
	uint32 nowtick = Kernel::get_instance()->getTickNum();
	if (nowtick - _lastNPCAlertTick < 240)
		return;

	_lastNPCAlertTick = nowtick;
	uint16 controllednpc = World::get_instance()->getControlledNPCNum();
#ifdef TEMPLAR
	// CRUSADER.EXE 1130:2db6. NPCs at least partly on screen (10a0:40c8; ScummVM
	// wanted them wholly on screen). In combat, or idle in their default
	// activity, or surrendering (NPC record +0x5a bit 0), only guards
	// (activity 8) start attacking; the others go back to their default
	// activity, workers only if they can see the Silencer.
	for (int i = 2; i < 256; i++) {
		if (i == controllednpc)
			continue;
		Actor *a = getActor(i);
		if (!a || a->isDead() || !a->isPartlyOnScreen())
			continue;
		const uint16 currentactivity = a->getCurrentActivityNo();
		const bool surrendering = GAME_IS_REMORSE && Kernel::get_instance()->findProcess(a->getObjId(), 0x25f);
		if (a->isInCombat() || currentactivity == a->getDefaultActivity(2) || surrendering) {
			if (currentactivity == 8)
				a->setActivity(5);
			continue;
		}
		uint16 range = 0;
		uint32 npcshape = a->getShape();
		if (npcshape == 0x2f5 || npcshape == 0x2f6 || npcshape == 0x2f7 ||
			(GAME_IS_REMORSE && (npcshape == 0x595 || npcshape == 0x597)) ||
			(GAME_IS_REGRET && (npcshape == 0x344 || npcshape == 0x384))) {
			Actor *c = getActor(controllednpc);
			if (c)
				range = a->getRangeIfVisible(*c);
		} else {
			range = 1;
		}
		if (range)
			a->setActivity(a->getDefaultActivity(2));
	}
#else
	for (int i = 2; i < 256; i++) {
		if (i == controllednpc)
			continue;

		Actor *a = getActor(i);
		if (!a || a->isDead() || !a->isOnScreen())
			continue;

		if (!a->isInCombat()) {
			uint16 currentactivity = a->getCurrentActivityNo();
			uint16 activity2 = a->getDefaultActivity(2);
			if (currentactivity == activity2) {
				// note: original game also seems to check surrendering flag here?
				if (currentactivity == 8) {
					// Was guarding, attack!
					a->setActivity(5);
				}
			} else {
				uint16 range = 0;
				uint32 npcshape = a->getShape();
				if (npcshape == 0x2f5 || npcshape == 0x2f6 || npcshape == 0x2f7 ||
					(GAME_IS_REMORSE && (npcshape == 0x595 || npcshape == 0x597)) ||
					(GAME_IS_REGRET && (npcshape == 0x344 || npcshape == 0x384))) {
					Actor *c = getActor(controllednpc);
					if (c)
						range = a->getRangeIfVisible(*c);
				} else {
					range = 1;
				}
				if (range) {
					a->setActivity(a->getDefaultActivity(2));
				}
			}
		} else {
			// Was guarding, attack!
			a->setActivity(5);
		}
	}
#endif
}

#ifdef TEMPLAR

// Signed difference to - from, in (-18000, 18000] centidegrees.
static int32 angleDiff(int32 to, int32 from) {
	int32 d = (to - from) % 36000;
	if (d > 18000)
		d -= 36000;
	if (d <= -18000)
		d += 36000;
	return d;
}

// The nearest of the 8 directions walking and running use.
static Direction dir8FromCentidegrees(int32 cd) {
	return static_cast<Direction>((((cd + 2250) / 4500) % 8) * 2);
}

int32 CruAvatarMoverProcess::facingCentidegrees() const {
	const Actor *avatar = getControlledActor();
	if (_avatarAngle >= 0)
		return _avatarAngle;
	return avatar ? Direction_ToCentidegrees(avatar->getDir()) : 0;
}

void CruAvatarMoverProcess::turnAngleToward(int32 target) {
	// Stick aiming turns 9 degrees a tick (180 degrees in a third of a
	// second), faster than the keyboard's 1.5 or 3.75.
	static const int32 kTurnPerTick = 900;
	if (_avatarAngle < 0)
		_avatarAngle = facingCentidegrees();
	const int32 d = angleDiff(target, _avatarAngle);
	if (ABS(d) <= kTurnPerTick)
		_avatarAngle = target;
	else
		_avatarAngle += d > 0 ? kTurnPerTick : -kTurnPerTick;
	_avatarAngle = ((_avatarAngle % 36000) + 36000) % 36000;
}

void CruAvatarMoverProcess::padRoll(bool haveDir, int32 moveAngle, bool aiming) {
	if (!getControlledActor())
		return;
	const int32 face = facingCentidegrees();
	if (!haveDir) {
		padRollSide(1);
		return;
	}
	const int32 rel = angleDiff(moveAngle, face);
	if (aiming) {
		padRollSide(rel < 0 ? -1 : 1);
		return;
	}
	// A roll carries him to his side: rolling left while facing moveAngle + 90
	// (or right while facing moveAngle - 90) takes him the way the stick
	// points. Take the one that turns him less.
	const int32 faceLeft = (moveAngle + 9000) % 36000;
	const int32 faceRight = (moveAngle + 27000) % 36000;
	const bool left = ABS(angleDiff(faceLeft, face)) < ABS(angleDiff(faceRight, face));
	clearMovementFlag(MOVE_ROLL_LEFT | MOVE_ROLL_RIGHT);
	_padRollFace = left ? faceLeft : faceRight;
	setMovementFlag(left ? MOVE_ROLL_LEFT : MOVE_ROLL_RIGHT);
}

void CruAvatarMoverProcess::padRollSide(int side) {
	if (!getControlledActor())
		return;
	clearMovementFlag(MOVE_ROLL_LEFT | MOVE_ROLL_RIGHT);
	_padRollFace = facingCentidegrees();
	setMovementFlag(side < 0 ? MOVE_ROLL_LEFT : MOVE_ROLL_RIGHT);
}

bool CruAvatarMoverProcess::padFaceAim(Animation::Sequence idleanim) {
	Actor *avatar = getControlledActor();
	const Animation::Sequence lastanim = avatar->getLastAnim();
	if (!avatar->isInCombat())
		avatar->setInCombat(0);

	// Running: stop first (this also draws the weapon).
	if (_isAnimRunningJumping(lastanim) || _isAnimStartRunning(lastanim)) {
		const Animation::Sequence stop = modernStopAnim(Animation::stopRunningAndDrawSmallWeapon);
		modernWait(avatar->doAnim(stop, avatar->getDir()));
		return true;
	}

	const Direction dir = Direction_FromCentidegrees(_avatarAngle);
	const Animation::Sequence ready = Animation::checkWeapon(idleanim, lastanim);
	if (ready != idleanim) {
		modernWait(avatar->doAnim(ready, dir));
		return true;
	}
	if (avatar->getDir() != dir) {
		// As in handleCombatMode: don't wait, so turning stays smooth.
		avatar->doAnim(idleanim, dir);
		return true;
	}
	return false;
}

void CruAvatarMoverProcess::padJump(bool longJump) {
	// Buffered for a third of a second, so a press during a step counts.
	_padJumpUntil = Kernel::get_instance()->getTickNum() + 20;
	_padJumpLong = longJump;
}

static bool isRunAnim(Animation::Sequence a) {
	return a == Animation::run || a == Animation::startRun || a == Animation::combatRunSmallWeapon ||
		a == Animation::combatRunLargeWeapon || a == Animation::startRunSmallWeapon;
}

bool CruAvatarMoverProcess::keyboardTurning() const {
	// Turn keys held (or a turn still pending from a tap) that the
	// controller's tank mode didn't set.
	const uint32 turn = MOVE_TURN_LEFT | MOVE_TURN_RIGHT;
	if (_padTankFlags & turn)
		return false;
	return hasMovementFlags(turn | MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);
}

bool CruAvatarMoverProcess::padRunning() const {
	const Actor *avatar = getControlledActor();
	return avatar && isRunAnim(avatar->getLastAnim());
}

bool CruAvatarMoverProcess::cruJumpWait(Direction dir) {
	if (!Templar::jumpAtEdge())
		return false;
	Actor *avatar = getControlledActor();
	if (!avatar)
		return false;
	// Is there a ledge ahead within the reach (default one floor tile)?
	// Probe his footprint along the way he faces: a wall first means no.
	const int32 reach = Templar::jumpAtEdgeReach();
	const Point3 pt = avatar->getLocation();
	int32 xd, yd, zd;
	avatar->getFootpadWorld(xd, yd, zd);
	const Box start(pt.x, pt.y, pt.z, xd, yd, zd);
	const CurrentMap *cm = World::get_instance()->getCurrentMap();
	bool ledge = false;
	for (int32 d = 16; d <= reach && !ledge; d += 16) {
		const Box target(pt.x + Direction_XFactor(dir) * d, pt.y + Direction_YFactor(dir) * d, pt.z, xd, yd, zd);
		const PositionInfo info = cm->getPositionInfo(target, start, avatar->getShapeInfo()->_flags, avatar->getObjId());
		if (!info.valid)
			return false;
		ledge = !info.supported;
	}
	if (!ledge)
		return false;
	// Still floor under the next frames: keep running, jump at the edge.
	const bool wait = avatar->tryAnim(Animation::run, dir, 2) == Animation::SUCCESS;
	if (wait && AnimationTracker::_cruLedgeLog)
		Templar::logEvent("jump waits for the edge at %d %d", static_cast<int>(pt.x), static_cast<int>(pt.y));
	return wait;
}

bool CruAvatarMoverProcess::runPadJump() {
	if (!_padJumpUntil)
		return false;
	if (Kernel::get_instance()->getTickNum() > _padJumpUntil) {
		_padJumpUntil = 0;
		return false;
	}
	Actor *avatar = getControlledActor();
	if (avatar->getMapNum() == REBEL_BASE_MAP || Ultima8Engine::get_instance()->isAvatarInStasis()) {
		_padJumpUntil = 0;
		return false;
	}
	// A long jump out of a run toward a ledge waits for the edge
	// (jump_at_edge, Illuminerdi): an early press still jumps from the edge.
	if (_padJumpLong && isRunAnim(avatar->getLastAnim()) && !avatar->getGravityPID() &&
		cruJumpWait(avatar->getDir())) {
		_padJumpUntil = Kernel::get_instance()->getTickNum() + 20;
		return false;
	}
	// A long jump out of a run cuts the running step short: no waiting for it.
	if (_padJumpLong && avatar->isBusy() && isRunAnim(avatar->getLastAnim()) && !avatar->getGravityPID())
		Kernel::get_instance()->killProcesses(avatar->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);
	if (avatar->isBusy() || avatar->getGravityPID() != 0 || !avatar->hasFlags(Item::FLG_FASTAREA))
		return false; // try again next tick
	if (avatar->isKneeling()) {
		avatar->doAnim(Animation::kneelEndCru, avatar->getDir());
		avatar->clearActorFlag(Actor::ACT_KNEELING);
		return true;
	}
	_padJumpUntil = 0;

	// A tap hops (jumpForward), a hold jumps long (jump).
	Animation::Sequence anim = _padJumpLong ? Animation::jump : Animation::jumpForward;
	if (!avatar->hasAnim(anim))
		anim = avatar->hasAnim(Animation::jumpForward) ? Animation::jumpForward : Animation::jump;

	// Jump the way the left stick points, else the way he faces.
	Direction dir = avatar->getDir();
	Templar::PadIntent pad;
	if (Templar::padIntent(pad) && pad.move)
		dir = Direction_FromCentidegrees(pad.moveAngle);
	if (avatar->animDirMode(anim) == dirmode_8dirs)
		dir = static_cast<Direction>(dir - (static_cast<uint32>(dir) % 2));

	// A jump always ends out of combat (as with the keyboard).
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	if (avatar->isInCombat() && mainactor)
		mainactor->toggleInCombat();
	_avatarAngle = -1;
	step(anim, dir);
	return true;
}

void CruAvatarMoverProcess::setPadTankFlags(uint32 flags) {
	if (flags == _padTankFlags)
		return;
	const uint32 off = _padTankFlags & ~flags;
	const uint32 on = flags & ~_padTankFlags;
	_padTankFlags = flags;
	if (off)
		clearMovementFlag(off);
	if (on)
		setMovementFlag(on);
}

bool CruAvatarMoverProcess::runPad() {
	Templar::PadIntent pad;
	const bool active = Templar::padIntent(pad);
	Actor *avatar = getControlledActor();

	// Tank movement (the option; not in tactical mode):
	// the stick works like the PC arrow keys, so it sets the same movement
	// flags and the keyboard code does the rest.
	const bool tank = active && !pad.fireHeld && !pad.aimHeld && Templar::padTankMode();
	uint32 flags = 0;
	if (tank && pad.move) {
		if (pad.moveX <= -0.5)
			flags |= MOVE_TURN_LEFT;
		else if (pad.moveX >= 0.5)
			flags |= MOVE_TURN_RIGHT;
		if (pad.moveY <= -0.5)
			flags |= MOVE_FORWARD | (pad.run ? MOVE_RUN : 0);
		else if (pad.moveY >= 0.5)
			flags |= MOVE_BACK;
	}
	setPadTankFlags(flags);
	if (!active || tank)
		return false;

	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const bool rebelBase = (avatar->getMapNum() == REBEL_BASE_MAP);
	// Fire and Aim hold the Silencer in place; he can still turn.
	const bool hold = !rebelBase && (pad.fireHeld || pad.aimHeld);
	// Outside tactical mode (and not firing) the left stick overrides the
	// right: while it moves him he just walks or runs, the right stick
	// ignored (Illuminerdi: mixing them stuttered between run and advance).
	const bool aiming = !rebelBase && (hold || (pad.aim && !pad.move));
	if (!aiming && !pad.move)
		return false; // only the right stick, in the rebel base

	// The aim keeps turning even while an animation plays (as run() does
	// for the keyboard), so it stays smooth.
	if (aiming) {
		int32 target = facingCentidegrees();
		if (pad.aim)
			target = pad.aimAngle;
		else if (pad.fireHeld && pad.move)
			target = pad.moveAngle;
		turnAngleToward(target);
	} else {
		_avatarAngle = -1;
	}

	// The same reasons not to move as AvatarMoverProcess::run().
	if (avatar->isBusy()) {
		_idleTime = 0;
		return true;
	}
	if (avatar->getGravityPID() != 0 || avatar->getLastAnim() == Animation::hang)
		return false;
	if (!avatar->hasFlags(Item::FLG_FASTAREA))
		return true;
	if (Ultima8Engine::get_instance()->isAvatarInStasis())
		return false;

	clearMovementFlag(MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);
	_idleTime = 0;

	const bool kneeling = avatar->isKneeling();
	const Animation::Sequence lastanim = avatar->getLastAnim();
	Direction onedir = avatar->getDir();
	if (aiming)
		onedir = Direction_FromCentidegrees(_avatarAngle);
	else if (pad.move)
		onedir = Direction_FromCentidegrees(pad.moveAngle);
	if (checkOneShotMove(onedir))
		return true;

	const Animation::Sequence idleanim = kneeling ? Animation::kneel : Animation::combatStand;

	if (!rebelBase && pad.aimHeld && !pad.fireHeld && pad.move)
		return runPadTactical(pad);

	if (aiming && (hold || !pad.move)) {
		// Stand (or kneel) and aim; fire when facing the aim.
		if (padFaceAim(idleanim))
			return true;
		if (pad.fireHeld) {
			tryAttack();
			return true;
		}
		if (lastanim != idleanim)
			modernWait(avatar->doAnim(idleanim, Direction_FromCentidegrees(_avatarAngle)));
		return true;
	}

	if (aiming) {
		// Moving while aiming: keep facing the aim and step relative to it.
		if (padFaceAim(idleanim))
			return true;
		const Direction dir = Direction_FromCentidegrees(_avatarAngle);
		const int32 rel = angleDiff(pad.moveAngle, _avatarAngle);
		if (ABS(rel) <= 4500) {
			Animation::Sequence anim = kneeling ? Animation::kneelingAdvance : Animation::advance;
			if (!kneeling && pad.run && avatar->hasAnim(Animation::combatRunSmallWeapon)) {
				anim = (lastanim == Animation::combatRunSmallWeapon || _isAnimStartRunning(lastanim))
					? Animation::combatRunSmallWeapon : modernStartAnim(Animation::startRunSmallWeapon, Animation::combatRunSmallWeapon);
			}
			step(anim, dir);
		} else if (ABS(rel) >= 13500) {
			step(kneeling ? Animation::kneelingRetreat : Animation::retreat, dir);
		} else {
			avatar->doAnim(rel < 0 ? Animation::slideLeft : Animation::slideRight, dir);
		}
		return true;
	}

	// Left stick alone: walk or run the way it points.
	if (kneeling) {
		avatar->doAnim(Animation::kneelEndCru, avatar->getDir());
		avatar->clearActorFlag(Actor::ACT_KNEELING);
		return true;
	}
	if (avatar->isInCombat() && mainactor)
		mainactor->toggleInCombat();

	if (runAnalog(pad))
		return true;

	Animation::Sequence nextanim = Animation::walk;
	if (pad.run) {
		if (lastanim == Animation::run || lastanim == Animation::startRun ||
			lastanim == Animation::startRunSmallWeapon || lastanim == Animation::combatRunSmallWeapon ||
			lastanim == Animation::walk)
			nextanim = Animation::run;
		else
			nextanim = modernStartAnim(Animation::startRun, Animation::run);
	}
	Direction dir = Direction_FromCentidegrees(pad.moveAngle);
	if (avatar->animDirMode(nextanim) == dirmode_8dirs)
		dir = dir8FromCentidegrees(pad.moveAngle);
	step(nextanim, dir);
	return true;
}


bool CruAvatarMoverProcess::runPadTactical(const Templar::PadIntent &pad) {
	Actor *avatar = getControlledActor();
	const bool kneeling = avatar->isKneeling();
	const Animation::Sequence idleanim = kneeling ? Animation::kneel : Animation::combatStand;
	if (padFaceAim(idleanim))
		return true;
	const Direction dir = Direction_FromCentidegrees(_avatarAngle);
	// Which of his four directions the stick asks for: forward, back, left or
	// right. "Relative movement" on: the stick's own four directions, taken
	// relative to where he faces (up forward, left his left). Off (default):
	// camera relative, the stick points on screen and he steps whichever of
	// his four ways is nearest (facing right, up is his left).
	bool sideways, negative; // negative = forward or left
	if (Templar::padTacticalRelative()) {
		sideways = ABS(pad.moveY) < ABS(pad.moveX);
		negative = sideways ? pad.moveX < 0 : pad.moveY < 0;
	} else {
		const int32 rel = angleDiff(pad.moveAngle, facingCentidegrees());
		sideways = ABS(rel) > 4500 && ABS(rel) < 13500;
		negative = sideways ? rel < 0 : ABS(rel) <= 4500;
	}
	// Tactical roll (RB) held: left or right rolls that way, standing too
	// (he ends up crouched).
	if (sideways && !kneeling && Templar::padTacticalRollHeld()) {
		padRollSide(negative ? -1 : 1);
		return true;
	}
	// Crouched, left and right roll; forward and back stand him up first (the
	// game's kneeling advance and retreat don't move him).
	if (!sideways) {
		if (kneeling) {
			avatar->doAnim(Animation::kneelEndCru, dir);
			avatar->clearActorFlag(Actor::ACT_KNEELING);
		} else {
			step(negative ? Animation::advance : Animation::retreat, dir);
		}
	} else if (kneeling) {
		avatar->doAnim(negative ? Animation::kneelCombatRollLeft : Animation::kneelCombatRollRight, dir);
	} else {
		avatar->doAnim(negative ? Animation::slideLeft : Animation::slideRight, dir);
	}
	return true;
}

// ---------------------------------------------------------------------------
// Templar: Modern movement (game/movement.h)
// ---------------------------------------------------------------------------

static const AnimAction *avatarAnimAction(const Actor *avatar, Animation::Sequence anim) {
	const MainShapeArchive *shapes = GameData::get_instance()->getMainShapes();
	if (!avatar || !shapes)
		return nullptr;
	return shapes->getAnim(avatar->getShape(), AnimDat::getActionNumberForSequence(anim, avatar));
}

static bool isPlainWalkRun(Animation::Sequence a) {
	return a == Animation::walk || a == Animation::step || a == Animation::run || a == Animation::startRun;
}

static bool isCombatRun(Animation::Sequence a) {
	return a == Animation::combatRunSmallWeapon || a == Animation::combatRunLargeWeapon ||
		a == Animation::startRunSmallWeapon;
}

static bool isStopAndDraw(Animation::Sequence a) {
	return a == Animation::stopRunningAndDrawSmallWeapon || a == Animation::stopRunningAndDrawLargeWeapon;
}

Animation::Sequence CruAvatarMoverProcess::modernStopAnim(Animation::Sequence stop) const {
	const Templar::MoveTuning &t = Templar::moveTuning();
	if (!t.modern || t.stopFrames > 0)
		return stop;
	return Animation::combatStand;
}

Animation::Sequence CruAvatarMoverProcess::modernStartAnim(Animation::Sequence start, Animation::Sequence run) const {
	const Templar::MoveTuning &t = Templar::moveTuning();
	if (!t.modern || t.startSkip <= 0)
		return start;
	const AnimAction *a = avatarAnimAction(getControlledActor(), start);
	if (a && t.startSkip >= (int)a->getSize())
		return run;
	return start;
}

void CruAvatarMoverProcess::modernWait(ProcId pid) {
	// Not waiting keeps the mover running every tick, so modernInterrupt()
	// can see the controls; while the animation plays, the rest of the mover
	// still does nothing new (the Silencer is busy).
	if (Templar::modernMovement())
		return;
	waitFor(pid);
}

bool CruAvatarMoverProcess::modernInterrupt() {
	const Templar::MoveTuning &t = Templar::moveTuning();
	if (!t.modern)
		return false;
	Actor *avatar = getControlledActor();
	if (!avatar)
		return false;
	const Animation::Sequence cur = avatar->getLastAnim();
	const bool rebelBase = avatar->getMapNum() == REBEL_BASE_MAP;
	// Remember he was running until he does something other than stand
	// (blocked steps and turns on the spot are stands), or walks for longer
	// than a let-go of the stick takes to pass the walk zone: see
	// handleNormalMode.
	const uint32 tick = Kernel::get_instance()->getTickNum();
	if (cur == Animation::run || cur == Animation::startRun) {
		_modernRan = true;
		_modernRunTick = tick;
	} else if (cur == Animation::walk && tick - _modernRunTick <= kModernRunGraceTicks) {
		// still counts as running
	} else if (cur != Animation::stand) {
		_modernRan = false;
	}

	// What the controls ask for: 0 stand still, 1 plain walk or run, 2 move
	// while aiming (advance, combat run, side steps), 3 something else.
	int want = 0;
	bool dirKnown = false, wantRun = false, padAnalog = false;
	Direction wantDir = avatar->getDir();
	Templar::PadIntent pad;
	const bool padActive = Templar::padIntent(pad);
	const bool tank = padActive && !pad.fireHeld && !pad.aimHeld && Templar::padTankMode();
	if (padActive && !tank) {
		const bool hold = !rebelBase && (pad.fireHeld || pad.aimHeld);
		const bool aiming = !rebelBase && (hold || (pad.aim && !pad.move)); // as runPad
		// Tactical mode (Aim without Fire) steps with the left stick too.
		if (pad.move && !pad.fireHeld) {
			want = aiming ? 2 : 1;
			if (want == 1) {
				dirKnown = true;
				wantDir = dir8FromCentidegrees(pad.moveAngle);
				wantRun = pad.run;
				padAnalog = t.analog && !avatar->isKneeling();
			}
		}
	} else if (hasMovementFlags(MOVE_ANY_DIRECTION)) {
		want = hasMovementFlags(MOVE_BACK | MOVE_STEP | MOVE_JUMP) ? 3 : 1;
		int x, y;
		getMovementFlagAxes(x, y);
		if ((x || y) && !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
			dirKnown = true;
			wantDir = Direction_Get(y, x, dirmode_8dirs);
		}
		wantRun = hasMovementFlags(MOVE_RUN);
	}

	const int lastWant = _modernLastWant;
	_modernLastWant = want;
	// The stance he stands in while the controls are idle: a run begun from
	// it ends the same way (drawn: stop-and-draw; holstered: holstered).
	// Drawing or holstering with the stick held counts too.
	if (want == 0 && !_modernRan)
		_modernRunDrawn = avatar->isInCombat();
	else if (cur == Animation::readyWeapon)
		_modernRunDrawn = true;
	else if (cur == Animation::unreadyWeapon)
		_modernRunDrawn = false;
	if (!avatar->isBusy() || avatar->getGravityPID() || avatar->isDead() ||
		Ultima8Engine::get_instance()->isAvatarInStasis())
		return false;
	bool cut = false, stride = false;
	if (isStopAndDraw(cur)) {
		cut = t.stopCancel && want != 0;
	} else if (cur == Animation::stand || cur == Animation::combatStand) {
		// The idle poses (a tenth of a second each), when he has just been
		// told to move again (not when a blocked step fell back to one).
		cut = t.interrupt && want != 0 && lastWant == 0;
	} else if (isPlainWalkRun(cur)) {
		if (!t.interrupt)
			return false;
		if (want != 1 || padAnalog) {
			cut = true;
		} else if (dirKnown && wantDir != avatar->getDir()) {
			cut = true;
			stride = (cur == Animation::run) == wantRun && cur != Animation::startRun;
		} else if (padActive && !tank && cur != Animation::startRun && (cur == Animation::run) != wantRun) {
			cut = true;
		}
	} else if (isCombatRun(cur)) {
		cut = t.interrupt && want != 2 && !(want == 1 && !padActive);
	}
	if (!cut)
		return false;

	Kernel *kernel = Kernel::get_instance();
	if (stride && t.keepStride) {
		for (const auto *p : kernel->getProcesses()) {
			const ActorAnimProcess *ap = dynamic_cast<const ActorAnimProcess *>(p);
			if (ap && ap->getItemNum() == avatar->getObjId() && !ap->is_terminated() && ap->getCurrentAnimFrame() >= 0) {
				Templar::moveSetStride(avatar->getObjId(), cur, (unsigned)ap->getCurrentAnimFrame());
				break;
			}
		}
	}
	kernel->killProcesses(avatar->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);
	return true;
}

bool CruAvatarMoverProcess::analogStep(int32 mx, int32 my, Direction face) {
	Actor *avatar = getControlledActor();
	const Point3 pt = avatar->getLocation();
	int32 xd, yd, zd;
	avatar->getFootpadWorld(xd, yd, zd);
	CurrentMap *cm = World::get_instance()->getCurrentMap();
	int32 tx = pt.x + mx, ty = pt.y + my, tz = pt.z;
	const Box target(tx, ty, tz, xd, yd, zd);
	const Box start(pt.x, pt.y, pt.z, xd, yd, zd);
	const PositionInfo info = cm->getPositionInfo(target, start, avatar->getShapeInfo()->_flags, avatar->getObjId());
	if (!info.valid || !info.supported) {
		// Up or down a step, or round a corner, as the walk animation would.
		int32 ax, ay, az;
		if (cm->scanForValidPosition(tx, ty, tz, avatar, face, true, ax, ay, az)) {
			tx = ax;
			ty = ay;
			tz = az;
		} else if (!info.valid) {
			return false;
		}
		// Otherwise nothing holds him up there: step anyway and let him fall
		// (checkFooting), as walking into a hole does.
	}
	avatar->collideMove(tx, ty, tz, false, true);
	return avatar->getLocation() != pt;
}

bool CruAvatarMoverProcess::runAnalog(const Templar::PadIntent &pad) {
	const Templar::MoveTuning &t = Templar::moveTuning();
	Actor *avatar = getControlledActor();
	if (!t.analog || !avatar || avatar->isKneeling() || !pad.move)
		return false;

	const double mag = MIN(1.0, sqrt(pad.moveX * pad.moveX + pad.moveY * pad.moveY));
	const double v = Templar::analogSpeed(mag, Templar::padStickDeadzone(), Templar::padRunAt(),
		t.analogWalk, t.analogRun, t.analogProportional, Templar::padWalkMode());
	if (v <= 0)
		return false;
	const bool running = v > (t.analogWalk + t.analogRun) / 2.0 && !Templar::padWalkMode();
	const Animation::Sequence anim = running ? Animation::run : Animation::walk;
	const AnimAction *action = avatarAnimAction(avatar, anim);
	if (!action || action->getSize() < 2)
		return false;
	const Direction face = static_cast<Direction>(Templar::analogFacing8(pad.moveAngle));

	// Move at the stick's exact angle, carrying the fractions between ticks.
	double dx, dy;
	Templar::analogVector(pad.moveAngle, v, dx, dy);
	_analogFx += dx;
	_analogFy += dy;
	const int32 mx = (int32)_analogFx, my = (int32)_analogFy;
	_analogFx -= mx;
	_analogFy -= my;
	const Point3 before = avatar->getLocation();
	if ((mx || my) && !analogStep(mx, my, face)) {
		// Blocked: slide along the wall on whichever axis is free.
		if (!(mx && analogStep(mx, 0, face)) && !(my && analogStep(0, my, face))) {
			_analogFx = _analogFy = 0;
		}
	}
	const Point3 after = avatar->getLocation();
	const double moved = sqrt((double)(after.x - before.x) * (after.x - before.x) +
		(double)(after.y - before.y) * (after.y - before.y));

	// The legs: the walk or run frames for the nearest facing, advanced by
	// the distance covered, at the animation's own stride length.
	const bool diagonal = (static_cast<int>(face) / 2) % 2 == 1;
	double total = 0;
	for (unsigned int i = 1; i < action->getSize(); i++)
		total += ABS(action->getFrame(face, i)._deltaDir) * 4.0 * (diagonal ? 1.41421356 : 1.0);
	const double frameLength = total / (action->getSize() - 1);
	if (_analogAnim != (int)anim) {
		_analogAnim = (int)anim;
		_analogPhase = 1;
	}
	const int oldFrame = (int)_analogPhase;
	const int frame = Templar::advanceStride(_analogPhase, moved, frameLength, 1, action->getSize());
	const AnimFrame &f = action->getFrame(face, frame);
	avatar->setFrame(f._frame);
	if (f.is_cruflipped())
		avatar->setFlag(Item::FLG_FLIPPED);
	else
		avatar->clearFlag(Item::FLG_FLIPPED);
	if (frame != oldFrame && f._sfx) {
		AudioProcess *audio = AudioProcess::get_instance();
		if (audio)
			audio->playSFX(f._sfx, 0x60, avatar->getObjId(), 0);
	}
	avatar->setLastAnim(anim);
	avatar->setDir(face);
	_idleTime = 0;
	return true;
}

#endif // TEMPLAR

void CruAvatarMoverProcess::saveData(Common::WriteStream *ws) {
	AvatarMoverProcess::saveData(ws);
	ws->writeSint32LE(_avatarAngle);
	ws->writeByte(_SGA1Loaded ? 1 : 0);

	// We don't bother saving _lastNPCAlertTick or _nextFireTick, they both
	// will get reset to 0 which will behave almost identically in practice.
}

bool CruAvatarMoverProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!AvatarMoverProcess::loadData(rs, version)) return false;
	_avatarAngle = rs->readSint32LE();
	_SGA1Loaded = (rs->readByte() != 0);
	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
