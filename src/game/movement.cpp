/* Templar: No Misgivings
 *
 * Movement styles and their tuning: see movement.h.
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

#include "game/movement.h"
#include "game/movement-logic.h"

#include "common/config-manager.h"
#include "common/util.h"
#include "ultima/ultima8/world/actors/animation.h"

namespace Templar {

using Ultima::Ultima8::Animation::Sequence;
namespace Anim = Ultima::Ultima8::Animation;

static const int kPercents[] = { 50, 75, 100, 125, 150, 175, 200, 250, 300, 400 };
static const int kStopFrames[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
static const int kStartSkip[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
static const int kTurnSpeed[] = { 0, 100, 125, 150, 200, 250, 300, 400 };
static const int kStartTurnSpeed[] = { 100, 125, 150, 175, 200, 250, 300, 400 };
static const int kKeyTurnSpeed[] = { 50, 75, 100, 125, 150, 175, 200, 250, 300, 400 };
static const int kDistance[] = { 100, 110, 125, 150, 175, 200, 250, 300 };

#define CHOICES(a) a, (int)ARRAYSIZE(a)

// Page 0: stopping and starting. Page 1: animation speeds. Page 2: turns and steps.
// Free analog movement is mothballed: not in the table, always off.
static const MoveSetting kSettings[] = {
	{ "move_stop_frames", "STOP-AND-DRAW FRAMES",
	  "How much of the stop-and-draw (stopping a run with the weapon out) plays, counted from its end. ALL is the original's 10 frames (half a second); NONE stops straight into the stance.",
	  kMoveChoice, 5, CHOICES(kStopFrames), "", 0 },
	{ "move_stop_speed", "STOP-AND-DRAW SPEED",
	  "How fast the stop-and-draw plays. 100% is the original speed.",
	  kMoveChoice, 125, CHOICES(kPercents), "%", 0 },
	{ "move_stop_holstered", "STOP HOLSTERED",
	  "On: stopping a run leaves the weapon holstered (no stop-and-draw at all; drawing it later takes its own animation). Off: he stops with the weapon out, as in the original.",
	  kMoveToggle, 0, nullptr, 0, "", 0 },
	{ "move_run_start_stop", "STOP AFTER A CUT RUN START",
	  "Classic movement. On: letting go while he winds up to run plays the stop-and-draw, as in the original. Off: he takes a walking step and stands (ScummVM). Modern has its own stop rules.",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ "move_kneel_to_walk", "WALK OFF FROM KNEELING",
	  "Classic movement. On: pressing forward while kneeling walks off at once, and jump (Ctrl+Up) while kneeling stands him up, as in the original. Off: he stands up first, then walks, and jump jumps (ScummVM).",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ "move_stop_cancel", "MOVING CANCELS STOP",
	  "On: moving again cuts the stop-and-draw short. Off: it always plays to the end.",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ "move_interrupt", "INTERRUPTIBLE STEPS",
	  "On: letting go of the stick or pointing it another way cuts a walking or running step short. Off: every step plays to its end before he stops or turns (the original).",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ "move_keep_stride", "KEEP STRIDE ON TURNS",
	  "With interruptible steps: a new direction carries on the step from the same leg position instead of starting it again.",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ "move_start_skip", "WIND-UP FRAMES SKIPPED",
	  "Frames left out at the start of starting to run, where he hasn't moved yet. The unarmed start is 6 frames, with a weapon out 11 (the first 6 don't move). Skipping them all goes straight into the run.",
	  kMoveChoice, 6, CHOICES(kStartSkip), "", 0 },
	{ "move_start_speed", "WIND-UP SPEED",
	  "How fast what is left of the wind-up of starting to run plays.",
	  kMoveChoice, 100, CHOICES(kPercents), "%", 0 },

	{ "move_walk_speed", "WALK ANIMATION SPEED",
	  "How fast walking plays. Faster also walks faster, since the animation carries him.",
	  kMoveChoice, 100, CHOICES(kPercents), "%", 1 },
	{ "move_run_speed", "RUN ANIMATION SPEED",
	  "How fast running plays. Faster also runs faster.",
	  kMoveChoice, 100, CHOICES(kPercents), "%", 1 },
	{ "move_draw_speed", "DRAW SPEED",
	  "How fast drawing the weapon plays (0.37 s for the pistol, 0.5 s for large weapons at 100%). Holstering always plays in full at the original speed.",
	  kMoveChoice, 150, CHOICES(kPercents), "%", 1 },
	{ "move_kneel_speed", "KNEEL / STAND SPEED",
	  "How fast kneeling down and standing up play (0.3 s each at 100%).",
	  kMoveChoice, 150, CHOICES(kPercents), "%", 1 },
	{ "move_roll_speed", "ROLL SPEED",
	  "How fast the combat rolls play (0.7 s at 100%). They cover the same ground, just quicker.",
	  kMoveChoice, 125, CHOICES(kPercents), "%", 1 },
	{ "move_step_speed", "SIDE / BACK STEP SPEED",
	  "How fast the side steps and the step back with the weapon out play (0.35-0.4 s at 100%).",
	  kMoveChoice, 100, CHOICES(kPercents), "%", 1 },
	{ "move_forward_step_speed", "FORWARD STEP SPEED",
	  "How fast the step forward with the weapon out plays (100% is the original's).",
	  kMoveChoice, 100, CHOICES(kPercents), "%", 1 },

	{ "move_start_turn", "TURN BEFORE SETTING OFF",
	  "On: setting off from a standstill in a new direction, he first turns to face it, as in the original. Off: he sets off at once.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_start_turn_speed", "SETTING-OFF TURN SPEED",
	  "How fast that turn plays (0.1 s per eighth of a turn at 100%, the original). The keyboard's turn keys use KEYBOARD TURN SPEED instead.",
	  kMoveChoice, 300, CHOICES(kStartTurnSpeed), "%", 2 },
	{ "move_turn_speed", "TURN-ON-THE-SPOT SPEED",
	  "How fast he turns on the spot without moving off, with the controller (0.1 s per eighth of a turn at 100%). INSTANT faces the new way at once. The keyboard's turn keys use KEYBOARD TURN SPEED instead.",
	  kMoveChoice, 200, CHOICES(kTurnSpeed), "%", 2 },
	{ "move_key_turn_speed", "KEYBOARD TURN SPEED",
	  "How fast he turns on the spot with the keyboard's turn keys (the arrow keys' tank controls), weapon holstered, walking or running (0.1 s per eighth of a turn at 100%). Slower than the controller's turns, which aim with a stick.",
	  kMoveChoice, 150, CHOICES(kKeyTurnSpeed), "%", 2 },
	{ "move_shift_slow_aim", "SHIFT SLOWS WEAPON-OUT TURNS",
	  "On: with the weapon out, the keyboard's turn keys turn at the fast rate (3.75 degrees a tick) and holding Shift slows them to the fine rate (1.5). Off: the original, slow unless Shift is held.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_quick_turns", "QUICK TURNS WHILE MOVING",
	  "On: a sharp turn while walking or running goes straight into the new direction. Off: he first slows to a walking step the old way, then turns on the spot (the original).",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_sidestep_distance", "SIDE STEP DISTANCE",
	  "How far a side step carries him. 100% is the original's.",
	  kMoveChoice, 150, CHOICES(kDistance), "%", 2 },
	{ "move_forward_step_distance", "FORWARD STEP DISTANCE",
	  "How far a step forward with the weapon out carries him. 100% is the original's.",
	  kMoveChoice, 100, CHOICES(kDistance), "%", 2 },
	{ "move_backstep_distance", "BACK STEP DISTANCE",
	  "How far a step back with the weapon out carries him. 100% is the original's.",
	  kMoveChoice, 100, CHOICES(kDistance), "%", 2 },
	{ "move_turn_in_stride", "TURN WITHOUT BREAKING STRIDE",
	  "On: turning with the keyboard while walking or running bends the stride already under way onto the new heading, as in the original. Off: the walk or run starts again from its first frame on each turn (ScummVM). Applies in both movement modes.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_side_order_original", "SIDE TRIES LEFT FIRST",
	  "When a step is blocked he slides sideways to get round. On: he tries his left side first at each distance, as in the original. Off: right first (ScummVM). Applies in both movement modes.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_roll_search", "ROLLS LOOK FOR ROOM",
	  "On: a roll that would hit something first tries starting a little ahead or behind him, and if none fits he kneels instead, as in the original. Off: he rolls straight into it (ScummVM). Applies in both movement modes.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_rebel_base_no_oneshots", "NO ROLLS IN THE REBEL BASE",
	  "On: in the rebel base he only walks, runs and turns; rolls, side slides, steps and hops do nothing, as in the original. Off: they work there too (ScummVM). Applies in both movement modes.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_caps_run_lock", "CAPS LOCK RUNS",
	  "Keyboard. On: with Caps Lock on he runs, and Shift walks, as in the original. Off: Caps Lock does nothing (ScummVM). Applies in both movement modes.",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ "move_roll_anims_original", "ROLLS LIKE THE ORIGINAL",
	  "Classic movement. On: the roll keys play the original's rolls: standing he rolls sideways and comes up kneeling, kneeling he plays the other roll (both checked in DOS). Off: ScummVM's choice, the other way round.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
	{ "move_armed_run", "RUN WITH THE GUN IN HAND",
	  "Classic movement. On: with a weapon selected he runs holding it even when it is put away, as in the original. Off: he runs empty-handed until he draws it (ScummVM).",
	  kMoveToggle, 1, nullptr, 0, "", 0 },
	{ nullptr, nullptr, nullptr, kMoveToggle, 0, nullptr, 0, nullptr, 0 }
};

const MoveSetting *moveSettings() {
	return kSettings;
}

int moveSettingValue(const MoveSetting &s) {
	if (!ConfMan.hasKey(s.key))
		return s.def;
	if (s.kind == kMoveToggle)
		return ConfMan.getBool(s.key) ? 1 : 0;
	return ConfMan.getInt(s.key);
}

void moveSetSettingValue(const MoveSetting &s, int value) {
	if (s.kind == kMoveToggle)
		ConfMan.setBool(s.key, value != 0);
	else
		ConfMan.setInt(s.key, value);
	moveTuningChanged();
}

Common::String moveChoiceLabel(const MoveSetting &s, int value) {
	if (!strcmp(s.key, "move_stop_frames")) {
		if (value <= 0)
			return "NONE";
		if (value >= 10)
			return "ALL";
	}
	if (!strcmp(s.key, "move_start_skip") && value == 0)
		return "NONE";
	if (!strcmp(s.key, "move_turn_speed") && value == 0)
		return "INSTANT";
	return Common::String::format("%d%s", value, s.unit);
}

void moveResetSettings() {
	for (const MoveSetting *s = kSettings; s->key; s++) {
		if (s->kind == kMoveToggle)
			ConfMan.setBool(s->key, s->def != 0);
		else
			ConfMan.setInt(s->key, s->def);
	}
	moveTuningChanged();
}

void moveRegisterDefaults() {
	ConfMan.registerDefault("movement", "modern");
	for (const MoveSetting *s = kSettings; s->key; s++) {
		if (s->kind == kMoveToggle)
			ConfMan.registerDefault(s->key, s->def != 0);
		else
			ConfMan.registerDefault(s->key, s->def);
	}
}

static int g_generation = 1, g_loaded = 0;
static MoveTuning g_tuning;

void moveTuningChanged() {
	g_generation++;
}

static int value(const char *key) {
	for (const MoveSetting *s = kSettings; s->key; s++) {
		if (!strcmp(s->key, key)) {
			int v = moveSettingValue(*s);
			if (s->kind == kMoveChoice && s->choiceCount)
				v = CLIP(v, s->choices[0], s->choices[s->choiceCount - 1]);
			return v;
		}
	}
	return 0;
}

const MoveTuning &moveTuning() {
	if (g_loaded == g_generation)
		return g_tuning;
	g_loaded = g_generation;
	g_tuning = MoveTuning();
	Common::String mode = ConfMan.hasKey("movement") ? ConfMan.get("movement") : Common::String("modern");
	mode.toLowercase();
	g_tuning.sideOrderOriginal = value("move_side_order_original") != 0;
	g_tuning.turnInStride = value("move_turn_in_stride") != 0;
	g_tuning.rollSearch = value("move_roll_search") != 0;
	g_tuning.runStartStop = value("move_run_start_stop") != 0;
	g_tuning.kneelToWalk = value("move_kneel_to_walk") != 0;
	g_tuning.rebelBaseNoOneShots = value("move_rebel_base_no_oneshots") != 0;
	g_tuning.capsRunLock = value("move_caps_run_lock") != 0;
	g_tuning.rollAnimsOriginal = value("move_roll_anims_original") != 0;
	g_tuning.armedRun = value("move_armed_run") != 0;
	if (mode == "classic")
		return g_tuning;
	MoveTuning &t = g_tuning;
	t.modern = true;
	t.stopFrames = value("move_stop_frames");
	t.stopSpeed = value("move_stop_speed");
	t.stopHolstered = value("move_stop_holstered") != 0;
	t.stopCancel = value("move_stop_cancel") != 0;
	t.interrupt = value("move_interrupt") != 0;
	t.keepStride = value("move_keep_stride") != 0;
	t.startSkip = value("move_start_skip");
	t.startSpeed = value("move_start_speed");
	t.walkSpeed = value("move_walk_speed");
	t.runSpeed = value("move_run_speed");
	t.drawSpeed = value("move_draw_speed");
	t.kneelSpeed = value("move_kneel_speed");
	t.rollSpeed = value("move_roll_speed");
	t.stepSpeed = value("move_step_speed");
	t.forwardStepSpeed = value("move_forward_step_speed");
	t.forwardStepDistance = value("move_forward_step_distance");
	t.turnSpeed = value("move_turn_speed");
	t.quickTurns = value("move_quick_turns") != 0;
	t.startTurn = value("move_start_turn") != 0;
	t.startTurnSpeed = value("move_start_turn_speed");
	t.keyTurnSpeed = value("move_key_turn_speed");
	t.shiftSlowsAim = value("move_shift_slow_aim") != 0;
	t.sidestepDistance = value("move_sidestep_distance");
	t.backstepDistance = value("move_backstep_distance");
	// Free analog movement: mothballed, the analog fields keep their defaults (off).
	return g_tuning;
}

static bool g_startTurn = false;

void moveSetStartTurn(bool on) {
	g_startTurn = on;
}

static bool g_keyTurn = false;

void moveSetKeyTurn(bool on) {
	g_keyTurn = on;
}

bool moveKeyTurn() {
	return g_keyTurn;
}

int moveAnimDistance(int action) {
	const MoveTuning &t = moveTuning();
	if (!t.modern)
		return 100;
	switch ((Sequence)action) {
	case Anim::slideLeft:
	case Anim::slideRight:
		return t.sidestepDistance;
	case Anim::retreat:
	case Anim::kneelingRetreat:
		return t.backstepDistance;
	case Anim::advance:
	case Anim::kneelingAdvance:
		return t.forwardStepDistance;
	default:
		return 100;
	}
}

int moveAnimSpeed(int action) {
	const MoveTuning &t = moveTuning();
	if (!t.modern)
		return 100;
	switch ((Sequence)action) {
	case Anim::stopRunningAndDrawSmallWeapon:
	case Anim::stopRunningAndDrawLargeWeapon:
		return t.stopSpeed;
	case Anim::startRun:
	case Anim::startRunSmallWeapon:
	// startRunLargeWeapon shares its number with kneel (35): not touched.
		return t.startSpeed;
	case Anim::walk:
	case Anim::step:
		return t.walkSpeed;
	case Anim::run:
	case Anim::combatRunSmallWeapon:
	case Anim::combatRunLargeWeapon:
		return t.runSpeed;
	case Anim::readyWeapon:
		return t.drawSpeed;
	// unreadyWeapon (holstering) plays at the original speed (Illuminerdi).
	case Anim::kneelStartCru:
	case Anim::kneelEndCru:
		return t.kneelSpeed;
	case Anim::combatRollLeft:
	case Anim::combatRollRight:
	case Anim::kneelCombatRollLeft:
	case Anim::kneelCombatRollRight:
		return t.rollSpeed;
	case Anim::stand:
	case Anim::combatStand:
		// Turning on the spot is a chain of these, one per eighth of a turn.
		if (g_keyTurn)
			return t.keyTurnSpeed;
		if (g_startTurn)
			return t.startTurnSpeed;
		return t.turnSpeed > 0 ? t.turnSpeed : 100;
	case Anim::advance:
	case Anim::kneelingAdvance:
		return t.forwardStepSpeed;
	case Anim::retreat:
	case Anim::slideLeft:
	case Anim::slideRight:
	case Anim::kneelingRetreat:
		return t.stepSpeed;
	default:
		return 100;
	}
}

int moveAnimStartSkip(int action, unsigned size) {
	const MoveTuning &t = moveTuning();
	if (!t.modern)
		return 0;
	switch ((Sequence)action) {
	case Anim::stopRunningAndDrawSmallWeapon:
	case Anim::stopRunningAndDrawLargeWeapon:
		return t.stopFrames >= (int)size ? 0 : (int)size - MAX(t.stopFrames, 1);
	case Anim::startRun:
	case Anim::startRunSmallWeapon:
		return t.startSkip;
	default:
		return 0;
	}
}

static uint16 g_strideActor = 0;
static int g_strideAction = -1;
static unsigned g_strideFrame = 0;

void moveSetStride(uint16 actor, int action, unsigned nextFrame) {
	g_strideActor = actor;
	g_strideAction = action;
	g_strideFrame = nextFrame;
}

bool moveTakeStride(uint16 actor, int action, unsigned &nextFrame) {
	if (g_strideAction < 0 || actor != g_strideActor || action != g_strideAction)
		return false;
	nextFrame = g_strideFrame;
	g_strideAction = -1;
	return true;
}

} // namespace Templar
