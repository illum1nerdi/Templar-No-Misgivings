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

#ifndef WORLD_ACTORS_CRUAVATARMOVERPROCESS_H
#define WORLD_ACTORS_CRUAVATARMOVERPROCESS_H

#include "ultima/ultima8/world/actors/avatar_mover_process.h"
#include "ultima/ultima8/world/actors/animation.h"

#ifdef TEMPLAR
namespace Templar {
struct PadIntent;
}
#endif

namespace Ultima {
namespace Ultima8 {

/**
 * Mover process that replicates the feel of Crusader - moving, combat, jumps, etc.
 * Tries sliding left and right if movement is blocked.  Walking cancels combat.
 * TODO: Support combat rolls and side-steps.
 */
class CruAvatarMoverProcess : public AvatarMoverProcess {
public:
#ifdef TEMPLAR
	static bool _cruSideLog; //!< "do sidestep log"
#endif
	CruAvatarMoverProcess();
	~CruAvatarMoverProcess() override;

	ENABLE_RUNTIME_CLASSTYPE()

	void run() override;

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

	double getAvatarAngleDegrees() const {
		return static_cast<double>(_avatarAngle) / 100.0;
	}

	void clearMovementFlag(uint32 mask) override;

#ifdef TEMPLAR
	/**
	 * Templar: the controller's roll button. With the left stick pushed and
	 * no aim, he rolls the way it points (turning side-on to it, whichever
	 * way is nearer his facing). Aiming with the right stick, he keeps facing
	 * the aim and rolls to the side the left stick is on. No stick: to his right.
	 */
	void padRoll(bool haveDir, int32 moveAngle, bool aiming);
	/** Templar: roll to his own left (side < 0) or right, keeping his facing. */
	void padRollSide(int side);

	/**
	 * Templar: the controller's jump button. A tap is a short hop
	 * (jumpForward), a hold a long jump (jump). Kept for a moment if he is busy.
	 */
	void padJump(bool longJump);
	//! Templar: the keyboard's turn keys (not the controller's tank mode) are turning him.
	bool keyboardTurning() const;
	//! Templar: running (or starting to): a jump press goes straight into a long jump.
	bool padRunning() const;
	// The holster button was pressed: a run under way ends holstered.
	void padHolstered() { _modernRunDrawn = false; }
#endif

private:
#ifdef TEMPLAR
	/** Templar: start falling when the floor under the Silencer has gone (see the .cpp). */
	void checkFooting();

	/** Frame the Silencer was first seen standing on nothing; 0 while he has support. */
	uint32 _unsupportedSince = 0;

	/**
	 * Frames the classic setting waits before he falls. With Item::hurl's own 10-frame
	 * sleep he drops about 1.45 s after the floor panel does, as in the DOS original.
	 */
	static constexpr uint32 kClassicFallFrames = 33;

	// Templar: Modern movement (game/movement.h).
	/** Cut a walking or running step, a pose or the stop-and-draw short when the controls want something else. */
	bool modernInterrupt();
	/** The animation for stopping a run (the stop-and-draw, or straight to the stance). */
	Animation::Sequence modernStopAnim(Animation::Sequence stop) const;
	/** The animation for starting to run (the wind-up, or straight into the run when it is all skipped). */
	Animation::Sequence modernStartAnim(Animation::Sequence start, Animation::Sequence run) const;
	/** waitFor(pid), except in Modern movement, where the mover keeps watching the controls. */
	void modernWait(ProcId pid);
	/** Free analog movement for the left stick alone. False when it doesn't apply. */
	bool runAnalog(const Templar::PadIntent &pad);
	bool analogStep(int32 mx, int32 my, Direction face);
	double _analogFx = 0, _analogFy = 0, _analogPhase = 0;
	int _analogAnim = -1;
	bool _modernRan = false; // ran, then only stood since (a blocked run): stops like a run
	uint32 _modernRunTick = 0; // the last tick he was running
	bool _modernRunDrawn = true; // the weapon was out before this run (it ends the same way)
	// A walk this soon after running is the stick passing the walk zone on
	// its way back to the centre (a third of a second).
	static const uint32 kModernRunGraceTicks = 20;
	int _modernLastWant = 0; // what the controls asked for last tick (see modernInterrupt)
#endif

	/** Try readying or firing weapon. */
	/** Fire if the weapon is ready. Templar: burstShot fires the next round of a burst. */
	void tryAttack(bool burstShot = false);

	/** Check if we need to alert NPCs after firing. */
	void checkForAlertingNPCs();

	/**
	* Angle of avatar in centidegrees (1/100deg).  The original game runs the keyboard
	* process 45 times per second and rotates the crosshair by 2 (regular) or
	* 5 ('run') degrees each time. This process runs 60 times per second, so we choose a
	* multiplier that can use integers - rotating 3.75 or 1.5 degrees each time.
	*/
	int32 _avatarAngle;

	/**
	 * Whether we've reloaded the SGA1 yet (it needs to happen every shot)
	 */
	bool _SGA1Loaded;

	/**
	 * Next tick the avatar can fire a weapon again.
	 */
	uint32 _nextFireTick;

	/**
	 * Last time we alerted NPCs on a shot.
	 */
	uint32 _lastNPCAlertTick;

	void handleHangingMode() override;
	void handleCombatMode() override;
	void handleNormalMode() override;

	void step(Animation::Sequence action, Direction direction, bool adjusted = false);

	bool checkOneShotMove(Direction direction);

#ifdef TEMPLAR
	/** Templar: twin-stick controller moves. False when the controller is idle. */
	bool runPad();
	int32 facingCentidegrees() const;
	void turnAngleToward(int32 target);
	/** Draw the weapon and turn to _avatarAngle. True while that is still going on. */
	bool padFaceAim(Animation::Sequence idleanim);
	/** Do a pending padJump() when he can. True when it took this tick. */
	bool runPadJump();
#ifdef TEMPLAR
	bool cruJumpWait(Direction dir);
#endif
	uint32 _padJumpUntil = 0; // kernel tick; 0 = no jump pending
	bool _padJumpLong = false;
	int32 _padRollFace = -1; // facing (centidegrees) for a pending controller roll; -1 = his own
	/** Tactical mode (Aim held) with the left stick pushed: step, back off, side step or roll. */
	bool runPadTactical(const Templar::PadIntent &pad);
	uint32 _padTankFlags = 0; // movement flags tank mode set for the controller
	void setPadTankFlags(uint32 flags);
	/** Burst weapons (BA-41, RP-22, RP-32): rounds still to fire, and the tick the next may go. */
	int _burstLeft = 0;
	uint32 _burstNextTick = 0;
	/** Kernel ticks the SG-A1's pump animation takes the Silencer (weapon tweaks). */
	int shotgunPumpTicks() const;
#endif
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
