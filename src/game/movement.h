/* Templar: No Misgivings
 *
 * Movement styles. "Classic" is the original's: every move is a whole canned
 * animation and the game only reads the controls again when it ends (the
 * stop-and-draw when he stops running takes half a second and can't be cut short).
 * "Modern" (the default) keeps the same animations but:
 *  - plays only the end of the stop-and-draw, faster (or none of it),
 *  - lets a walking or running step be cut short to stop or turn, keeping
 *    the stride, and lets moving again cancel the stop animation,
 *  - skips the wind-up frames of starting to run,
 *  - plays the draw, holster, kneel, roll and step animations faster,
 *  - turns him to face the way he sets off from a standstill, faster,
 *  - carries him further with the side steps (and optionally the back step).
 * Free analog movement (any angle, speed from the stick) was tried and
 * mothballed (Illuminerdi, 2026-12-14): the code stays, switched off.
 * Every number and switch is a setting ([movement] in templar.ini), changed
 * live in the debug menu (L3 + R3 or Ctrl+Alt+D in debug builds, ui/debug-menu).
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
 */

#ifndef TEMPLAR_GAME_MOVEMENT_H
#define TEMPLAR_GAME_MOVEMENT_H

#include "common/scummsys.h"
#include "common/str.h"

namespace Templar {

/** The tuning in effect (all at Classic values when the movement setting is classic). */
struct MoveTuning {
	bool modern = false;
	int stopFrames = 10;       // frames of the stop-and-draw played, from its end (10 = all)
	int stopSpeed = 100;       // percent
	bool stopHolstered = false; // stopping a run leaves the weapon holstered
	bool stopCancel = false;   // moving again cuts the stop animation short
	bool interrupt = false;    // a walking or running step can be cut short to stop or turn
	bool keepStride = false;   // a new direction carries on the stride instead of restarting it
	int startSkip = 0;         // wind-up frames skipped when he starts to run
	int startSpeed = 100;
	int walkSpeed = 100, runSpeed = 100;
	int drawSpeed = 100, kneelSpeed = 100, rollSpeed = 100, stepSpeed = 100;
	int turnSpeed = 100;       // turning on the spot, percent; 0 = instant
	bool quickTurns = false;   // sharp turns while moving don't slow to a walk and turn on the spot
	bool startTurn = true;     // setting off from a standstill turns to face the new way first
	int startTurnSpeed = 100;  // that turn's speed, percent
	bool shiftSlowsAim = false; // weapon out: the keyboard turns fast, Shift (run) slows it (reversed from the original)
	int keyTurnSpeed = 100;    // turning on the spot with the keyboard's turn keys (tank controls), percent
	int sidestepDistance = 100; // how far the side steps carry him, percent
	int backstepDistance = 100; // the back step (retreat) with the weapon out, percent
	int forwardStepSpeed = 100;    // the step forward (advance) with the weapon out, percent
	int forwardStepDistance = 100; // and how far it carries him, percent
	bool analog = false;       // free analog movement (mothballed: always off)
	int analogWalk = 8, analogRun = 17; // world units per tick
	bool analogProportional = true;
	bool turnInStride = true;      // turning while walking/running re-aims the stride, as the original (both modes)
	bool sideOrderOriginal = true; // blocked step: try the left side first, as the original (both modes)
	bool rollSearch = true;        // blocked roll: try spots ahead/behind, else kneel, as the original (both modes)
	bool runStartStop = true;      // Classic: letting go during the run's wind-up plays the stop-and-draw, as the original
	bool kneelToWalk = true;       // Classic: forward from kneeling walks off at once, as the original
	bool rebelBaseNoOneShots = true; // no rolls, slides, steps or hops in the rebel base, as the original (both modes)
	bool capsRunLock = true;       // keyboard: CapsLock locks running and Shift then walks, as the original (both modes)
	bool rollAnimsOriginal = true; // Classic: the roll keys play the original's rolls (0x17/0x18 standing)
	bool armedRun = true;          // Classic: runs with the active weapon in hand even holstered, as the original
};

/** The current tuning; cheap, call it every tick. */
const MoveTuning &moveTuning();
/** Read the settings again (the debug menu calls this after a change). */
void moveTuningChanged();
inline bool modernMovement() { return moveTuning().modern; }

/**
 * How fast an animation of the controlled actor plays, in percent: 100
 * unless Modern movement speeds it up. action is an Animation::Sequence.
 */
int moveAnimSpeed(int action);
/** How far an animation of the controlled actor carries him, in percent (side and back steps). */
int moveAnimDistance(int action);
/**
 * The mover is turning him to face the way he sets off from a standstill:
 * the stand animations of that turn play at the start-turn speed. Cleared
 * when the mover runs again (the turn is over).
 */
void moveSetStartTurn(bool on);
/**
 * The mover is turning him on the spot for the keyboard's turn keys (tank
 * controls): the stand animations of that turn play at the keyboard turn
 * speed, which is slower than the controller's turns. Cleared when the mover
 * runs again.
 */
void moveSetKeyTurn(bool on);
bool moveKeyTurn();
/** Frames to leave out at the start of an animation of the controlled actor (size frames long). */
int moveAnimStartSkip(int action, unsigned size);

/**
 * Keep-stride hand-over: the mover cuts a walking step short and starts a new
 * one in another direction; the new one starts on the frame after the one
 * the old step reached. Taken (and cleared) by the next animation of that
 * actor and action.
 */
void moveSetStride(uint16 actor, int action, unsigned reachedFrame);
bool moveTakeStride(uint16 actor, int action, unsigned &reachedFrame);

// --- The settings, for templar.ini's [movement] section and the debug menu ---

enum MoveSettingKind { kMoveToggle, kMoveChoice };

struct MoveSetting {
	const char *key;    // config key and templar.ini key
	const char *label;  // debug menu label
	const char *help;   // debug menu help and templar.ini comment
	MoveSettingKind kind;
	int def;
	const int *choices; // kMoveChoice: the values offered
	int choiceCount;
	const char *unit;   // after the value ("%", " FRAMES")
	int page;           // debug menu page
};

/** The movement settings, ending with a null key. "movement" itself is not among them (it's in [settings]). */
const MoveSetting *moveSettings();
int moveSettingValue(const MoveSetting &s);
void moveSetSettingValue(const MoveSetting &s, int value);
/** The label for a value of a choice setting ("150%", "ALL"). */
Common::String moveChoiceLabel(const MoveSetting &s, int value);
/** Put every movement setting back to its default. */
void moveResetSettings();
/** Register the defaults with the config manager ("movement" too). */
void moveRegisterDefaults();

} // namespace Templar

#endif
