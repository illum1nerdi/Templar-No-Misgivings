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
static const int kAnalogWalk[] = { 4, 5, 6, 7, 8, 9, 10, 11, 12, 14 };
static const int kAnalogRun[] = { 10, 12, 14, 15, 16, 17, 18, 19, 20, 22, 24, 27, 30 };

#define CHOICES(a) a, (int)ARRAYSIZE(a)

// Page 0: stopping and starting. Page 1: animation speeds. Page 2: free analog movement.
static const MoveSetting kSettings[] = {
	{ "move_stop_frames", "STOP-AND-DRAW FRAMES",
	  "How much of the stop-and-draw (stopping a run with the weapon out) plays, counted from its end. ALL is the original's 10 frames (half a second); NONE stops straight into the stance.",
	  kMoveChoice, 3, CHOICES(kStopFrames), "", 0 },
	{ "move_stop_speed", "STOP-AND-DRAW SPEED",
	  "How fast the stop-and-draw plays. 100% is the original speed.",
	  kMoveChoice, 150, CHOICES(kPercents), "%", 0 },
	{ "move_stop_holstered", "STOP HOLSTERED",
	  "On: stopping a run leaves the weapon holstered (no stop-and-draw at all; drawing it later takes its own animation). Off: he stops with the weapon out, as in the original.",
	  kMoveToggle, 0, nullptr, 0, "", 0 },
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
	{ "move_draw_speed", "DRAW / HOLSTER SPEED",
	  "How fast drawing and holstering the weapon play (0.37 s for the pistol, 0.5 s for large weapons at 100%).",
	  kMoveChoice, 150, CHOICES(kPercents), "%", 1 },
	{ "move_kneel_speed", "KNEEL / STAND SPEED",
	  "How fast kneeling down and standing up play (0.3 s each at 100%).",
	  kMoveChoice, 150, CHOICES(kPercents), "%", 1 },
	{ "move_roll_speed", "ROLL SPEED",
	  "How fast the combat rolls play (0.7 s at 100%). They cover the same ground, just quicker.",
	  kMoveChoice, 125, CHOICES(kPercents), "%", 1 },
	{ "move_step_speed", "SIDE STEP / ADVANCE SPEED",
	  "How fast the side steps, advance and retreat play (0.35-0.4 s at 100%).",
	  kMoveChoice, 100, CHOICES(kPercents), "%", 1 },

	{ "move_turn_speed", "TURN-ON-THE-SPOT SPEED",
	  "How fast he turns on the spot before moving off (0.1 s per eighth of a turn at 100%). INSTANT faces the new way at once.",
	  kMoveChoice, 200, CHOICES(kTurnSpeed), "%", 1 },
	{ "move_quick_turns", "QUICK TURNS WHILE MOVING",
	  "On: a sharp turn while walking or running goes straight into the new direction. Off: he first slows to a walking step the old way, then turns on the spot (the original).",
	  kMoveToggle, 1, nullptr, 0, "", 1 },

	{ "move_analog", "FREE ANALOG MOVEMENT",
	  "On: the left stick moves him at its exact angle and a steady speed set by how far you push it; the animation only shows the nearest of his 8 facings, so feet can slide a little. Off: he moves the way the animations carry him, in 8 directions.",
	  kMoveToggle, 0, nullptr, 0, "", 2 },
	{ "move_analog_walk", "ANALOG WALK SPEED",
	  "Walking speed in world units per tick. The walk animation averages about 8.",
	  kMoveChoice, 8, CHOICES(kAnalogWalk), "", 2 },
	{ "move_analog_run", "ANALOG RUN SPEED",
	  "Running speed in world units per tick. The run animation averages about 17.",
	  kMoveChoice, 17, CHOICES(kAnalogRun), "", 2 },
	{ "move_analog_proportional", "SPEED FOLLOWS THE STICK",
	  "On: the speed grows smoothly with how far you push. Off: two speeds, walk and run.",
	  kMoveToggle, 1, nullptr, 0, "", 2 },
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
	t.turnSpeed = value("move_turn_speed");
	t.quickTurns = value("move_quick_turns") != 0;
	t.analog = value("move_analog") != 0;
	t.analogWalk = value("move_analog_walk");
	t.analogRun = value("move_analog_run");
	t.analogProportional = value("move_analog_proportional") != 0;
	return g_tuning;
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
	case Anim::unreadyWeapon:
		return t.drawSpeed;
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
		return t.turnSpeed > 0 ? t.turnSpeed : 100;
	case Anim::advance:
	case Anim::retreat:
	case Anim::slideLeft:
	case Anim::slideRight:
	case Anim::kneelingAdvance:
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
