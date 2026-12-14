/* Templar: No Misgivings
 *
 * In-game controller controls: twin-stick movement and aiming, and the
 * remappable button actions (fire, aim, roll, crouch, use, weapon and item
 * switching, ...).
 *
 * The sticks are fixed: the left stick moves, the right stick aims. Every
 * other action is bound to one controller input (a button or a trigger) and
 * can be changed in Options > Controls > Controller buttons. Bindings live in
 * templar.ini's [controller] section.
 *
 * Movement rules (CruAvatarMoverProcess::runPad does the moving):
 *  - Left stick alone: walk, or run when pushed most of the way.
 *  - Right stick: aim. Alone, the Silencer stands and turns to aim. With the
 *    left stick, he keeps facing the aim and steps relative to it (advance,
 *    retreat, side step).
 *  - Tactical (the Aim action, left trigger) held: weapon drawn. The left
 *    stick's four directions step forward, back off, and side step left or
 *    right relative to where he faces (crouched: crawl forward and back, roll
 *    left and right); the right stick turns him. LB and RB roll left and
 *    right, and the left stick click crouches or stands.
 *  - Fire (right trigger) held: shoots. Walking and running stop while it is
 *    held, but either stick still turns him to aim.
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

#ifndef TEMPLAR_GAME_PAD_CONTROLS_H
#define TEMPLAR_GAME_PAD_CONTROLS_H

#include "common/events.h"
#include "common/str.h"

namespace Templar {

/** The remappable in-game controller actions, in the order the menu lists them. */
enum PadAction {
	kPadFire,
	kPadAim,
	kPadUse,
	kPadSearch,
	kPadRoll,
	kPadCrouch,
	kPadNextWeapon,
	kPadNextItem,
	kPadUseItem,
	kPadMedikit,
	kPadEnergyCube,
	kPadBomb,
	kPadDrawWeapon,
	kPadCamera,
	kPadHighlight,
	kPadMenu,
	kPadDropWeapon,
	kPadGrab,
	kPadLoadout,
	kPadMap,
	kPadWalkToggle,
	kPadFullMap,
	kPadJump,
	kPadHolster,
	kPadTacticalRoll,
	kPadActionCount
};

/**
 * A controller input an action can be bound to: a Common::JOYSTICK_BUTTON_*
 * value, or one of the triggers. kPadInputNone leaves the action unbound.
 */
enum {
	kPadInputNone = -1,
	kPadInputLeftTrigger = 100,
	kPadInputRightTrigger = 101
};

/** The menu's name for an action ("FIRE"). */
const char *padActionLabel(int action);
/** A sentence on what the action does, for the menu's help panel. */
const char *padActionHelp(int action);
/** templar.ini key in [controller] ("fire"); the config key is "pad_" + this. */
const char *padActionKey(int action);

/** The input bound to an action, or kPadInputNone. */
int padBinding(int action);
int padDefaultBinding(int action);
/**
 * Bind input to action. An action that already had that input gets this
 * action's old input, so the two swap and nothing is lost.
 */
void padSetBinding(int action, int input);
void padResetBindings();
/** The action bound to input, or -1. */
int padActionForInput(int input);

/** The input's name as printed on the controller in use ("RT", "R2", "ZR"). */
Common::String padInputName(int input);
/** templar.ini spelling of an input ("rt", "a", "dpad_up", "none"). */
const char *padInputKey(int input);
int padInputFromKey(const Common::String &key);

/** Register the default bindings with the config manager. */
void padRegisterDefaults();

/**
 * A controller event (button, stick, trigger). The raw state is always kept
 * up to date; actions only fire when inGame is true (no menu or dialog open).
 * Returns true if the event was used.
 */
bool padHandleEvent(const Common::Event &ev, bool inGame);
/**
 * "D-pad movement" option: the D-pad moves the Silencer and the left stick
 * presses the D-pad's actions instead (pushed up, down, left or right).
 */
bool padDpadMoves();

/**
 * "Tank movement" option: left and right on the moving stick turn the
 * Silencer, forward walks (or runs) the way he faces and back steps back,
 * like the PC arrow keys.
 */
bool padTankMode();

/**
 * "Relative movement" option for tactical mode (LT held): on, the left
 * stick's up/down/left/right mean his forward/back/left/right whatever way he
 * faces. Off (default), the stick points on screen and he steps the nearest
 * of his four ways.
 */
bool padTacticalRelative();

/** How far the stick must be pushed to count (0..1), and to run. */
double padStickDeadzone();
double padRunAt();

/** Walk mode: the left stick always walks. Off: pushed most of the way, it runs. */
bool padWalkMode();
/** The Aim action (left trigger: tactical mode) is held. */
bool padAimHeld();
/** Tactical roll (RB) is held: in tactical mode, left or right on the stick rolls. */
bool padTacticalRollHeld();
void padSetWalkMode(bool on);

/** How long a button with a hold job must be held, in kernel ticks (60 a second); 0 if none. */
uint32 padHoldTicks(int action);
/**
 * How far a held button is towards its hold job, 0..1 (0 when not held,
 * 1 once the hold has happened). Drawn as the ring round the search icon.
 */
float padHoldProgress(int action);
/** search_hold_ms: how long Search / Use must be held to search, in ms (default 500). */
uint32 padSearchHoldMs();
/**
 * search_press = tap (Options > Gameplay > SEARCH BUTTON): Search / Use's tap
 * searches and its hold marks the next item, the other way round from the default.
 */
bool padTapSearches();
/** The action whose hold opens the weapon wheel (its release picks the weapon). */
int padWeaponWheelAction();

/** Forget held inputs (a new game or a load). */
void padReset();

/** What the controller wants the Silencer to do this tick. */
struct PadIntent {
	bool move = false;      // left stick out of the deadzone
	int32 moveAngle = 0;    // world direction, centidegrees (0 = north, clockwise)
	bool run = false;       // left stick pushed most of the way
	bool aim = false;       // right stick out of the deadzone
	int32 aimAngle = 0;
	bool aimHeld = false;   // the Aim action (left trigger) is held: tactical mode
	bool fireHeld = false;  // the Fire action (right trigger) is held
	double moveX = 0, moveY = 0; // the moving stick (or D-pad), -1..1, y down; 0 in the deadzone
};

/** True while the Silencer is under the player's control: a game is running and no menu or dialog is open. */
bool padGameplayActive();

/** Once a game tick: held-button timing (holding Jump long jumps). */
void padTick();

/** False when the controller is idle, so the keyboard and mouse controls apply. */
bool padIntent(PadIntent &out);

/**
 * Turn a screen-space stick vector (x right, y down) into the world direction
 * it points at on the isometric map, in centidegrees.
 */
int32 padScreenToWorldAngle(double sx, double sy);

} // End of namespace Templar

#endif
