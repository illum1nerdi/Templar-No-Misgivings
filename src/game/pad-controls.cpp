/* Templar: No Misgivings
 *
 * In-game controller controls (see pad-controls.h).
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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "platform/held-input.h"
#include "game/pad-controls.h"
#include "ui/stance-hud.h"
#include "game/frame-profile.h"
#include "game/quick-items.h"
#include "game/combat-logic.h"
#include "game/templar-search.h"
#include "game/templar-stats.h"
#include "platform/script-probe.h"
#include "ui/map-data.h"
#include "ui/map-rooms.h"
#include "ui/templar-ui.h"

#include "common/config-manager.h"
#include "common/system.h"
#include "common/util.h"

#include "ultima/ultima8/world/actors/guard_process.h"
#include "ultima/ultima8/world/actors/loiter_process.h"
#include "ultima/ultima8/audio/audio_mixer.h"
#include "ultima/ultima8/gumps/computer_gump.h"
#include "ultima/ultima8/gumps/desktop_gump.h"
#include "ultima/ultima8/gumps/keypad_gump.h"
#include "ultima/ultima8/gumps/weasel_gump.h"
#include "ultima/ultima8/misc/point3.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/world/missile_tracker.h"
#include "ultima/ultima8/world/container.h"
#include "ultima/ultima8/world/monster_egg.h"
#include "ultima/ultima8/world/weapon_info.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/world/actors/npc_dat.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/world/actors/cru_pathfinder_process.h"
#include "ultima/ultima8/world/damage_info.h"
#include "ultima/ultima8/usecode/usecode.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/metaengine.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/cru_avatar_mover_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/actors/animation_tracker.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/misc/direction_util.h"
#include "ultima/ultima8/world/sprite_process.h"
#include "ultima/ultima8/world/gravity_process.h"
#include "ultima/ultima8/world/super_sprite_process.h"
#include "ultima/ultima8/world/actors/attack_process.h"
#include "ultima/ultima8/world/actors/pathfinder_process.h"
#include "ultima/ultima8/world/fire_type.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/camera_process.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/world/egg.h"
#include "ultima/ultima8/world/egg_hatcher_process.h"
#include "ultima/ultima8/world/position_info.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/gfx/anim_dat.h"
#include "ultima/ultima8/world/item_sorter.h"
#include "ultima/ultima8/world/actors/battery_charger_process.h"
#include "ultima/ultima8/world/actors/cru_healer_process.h"
#include "ultima/ultima8/world/camera_process.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/world/target_reticle_process.h"
#include "ultima/ultima8/world/item_selection_process.h"
#include "ultima/ultima8/gfx/palette_fader_process.h"
#include "ultima/ultima8/gfx/palette.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/cycle_process.h"
#include "ultima/ultima8/usecode/uc_machine.h"
#include "ultima/ultima8/audio/cru_music_process.h"
#include "ultima/ultima8/world/snap_process.h"

#include <math.h>
#include "ultima/ultima8/world/crosshair_process.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

namespace Templar {

using namespace Ultima::Ultima8;

struct PadActionInfo {
	const char *key;
	const char *label;
	const char *help;
	int defaultInput;
};

static const PadActionInfo kActions[kPadActionCount] = {
	{ "fire", "FIRE", "Hold to shoot. The Silencer stops walking while he fires, but either stick still turns him to aim.", kPadInputRightTrigger },
	{ "aim", "TACTICAL", "Hold for tactical mode: weapon drawn, the left stick steps forward, backs off and side steps relative to where he faces (rolls when crouched), the right stick turns him, RB with the stick left or right rolls, and the left stick click crouches.", kPadInputLeftTrigger },
	{ "use", "SEARCH / USE", "Tap to mark the next item in reach. Hold until the ring round the button fills (half a second) to search or use the marked item: doors, switches, terminals and pickups.", Common::JOYSTICK_BUTTON_X },
	{ "search", "SEARCH", "Select the next item in reach.", kPadInputNone },
	{ "roll", "ROLL", "Combat roll the way the left stick points (with no stick, to his right). He ends up crouched, as in the original. In tactical mode RB with the stick left or right rolls too.", kPadInputNone },
	{ "crouch", "CROUCH", "Kneel, or stand up again. Clicking the left stick while holding Tactical does this too.", kPadInputNone },
	{ "next_weapon", "NEXT WEAPON", "Switch to the next weapon you carry.", kPadInputNone },
	{ "next_item", "NEXT ITEM", "Select the next item in your inventory.", kPadInputNone },
	{ "use_item", "USE ITEM", "Use the inventory item that is selected. Hold for half a second to bring up the item wheel: point the left stick at an item and let go to select it.", Common::JOYSTICK_BUTTON_B },
	{ "medikit", "MEDIKIT", "Use a medikit.", Common::JOYSTICK_BUTTON_Y },
	{ "energy_cube", "ENERGY CUBE", "Use an energy cube.", kPadInputNone },
	{ "bomb", "DETONATE", "Set off the DetPacs you placed.", kPadInputNone },
	{ "draw_weapon", "DRAW WEAPON", "Draw or holster your weapon.", kPadInputNone },
	{ "camera", "CAMERA", "Center the screen on the Silencer.", kPadInputNone },
	{ "highlight", "HIGHLIGHT", "Hold to highlight the items around you.", kPadInputNone },
	{ "menu", "GAME MENU", "Pause and open the game menu.", Common::JOYSTICK_BUTTON_START },
	{ "drop_weapon", "DROP WEAPON", "Drop the weapon in your hands.", kPadInputNone },
	{ "grab", "GRAB", "Select the next item in reach that can be picked up.", kPadInputNone },
	{ "loadout", "INVENTORY", "Tap to open the grid of your weapons and items to switch quickly (on the rebel base, the storage locker too). Hold for half a second to open the full map.", Common::JOYSTICK_BUTTON_BACK },
	{ "map", "MINIMAP", "Show or hide the helmet minimap in the corner of the screen.", kPadInputNone },
	{ "walk_toggle", "WALK / RUN", "Switch between walk mode (the left stick always walks) and run mode (pushed most of the way, it runs).", Common::JOYSTICK_BUTTON_LEFT_STICK },
	{ "full_map", "FULL MAP", "Open the full-size map of the mission.", Common::JOYSTICK_BUTTON_RIGHT_STICK },
	{ "jump", "JUMP", "Tap for a short hop, hold for a long jump, the way the left stick points (else the way he faces).", Common::JOYSTICK_BUTTON_A },
	{ "holster", "HOLSTER", "Put the weapon away. Holding Tactical draws it again. Hold for half a second to set off the DetPacs you placed.", Common::JOYSTICK_BUTTON_LEFT_SHOULDER },
	{ "tactical_roll", "TACTICAL ROLL", "In tactical mode, hold and push the left stick left or right to roll that way (standing too). He ends up crouched, as in the original. Out of tactical mode, hold for half a second to bring up the weapon wheel: point the left stick at a weapon and let go to take it.", Common::JOYSTICK_BUTTON_RIGHT_SHOULDER },
};

static const struct { int input; const char *key; } kInputKeys[] = {
	{ Common::JOYSTICK_BUTTON_A, "a" }, { Common::JOYSTICK_BUTTON_B, "b" },
	{ Common::JOYSTICK_BUTTON_X, "x" }, { Common::JOYSTICK_BUTTON_Y, "y" },
	{ Common::JOYSTICK_BUTTON_BACK, "back" }, { Common::JOYSTICK_BUTTON_START, "start" },
	{ Common::JOYSTICK_BUTTON_LEFT_STICK, "ls" }, { Common::JOYSTICK_BUTTON_RIGHT_STICK, "rs" },
	{ Common::JOYSTICK_BUTTON_LEFT_SHOULDER, "lb" }, { Common::JOYSTICK_BUTTON_RIGHT_SHOULDER, "rb" },
	{ Common::JOYSTICK_BUTTON_DPAD_UP, "dpad_up" }, { Common::JOYSTICK_BUTTON_DPAD_DOWN, "dpad_down" },
	{ Common::JOYSTICK_BUTTON_DPAD_LEFT, "dpad_left" }, { Common::JOYSTICK_BUTTON_DPAD_RIGHT, "dpad_right" },
	{ kPadInputLeftTrigger, "lt" }, { kPadInputRightTrigger, "rt" },
	{ kPadInputNone, "none" },
};

const char *padActionLabel(int a) {
	return a >= 0 && a < kPadActionCount ? kActions[a].label : "";
}

const char *padActionHelp(int a) {
	return a >= 0 && a < kPadActionCount ? kActions[a].help : "";
}

const char *padActionKey(int a) {
	return a >= 0 && a < kPadActionCount ? kActions[a].key : "";
}

int padDefaultBinding(int a) {
	return a >= 0 && a < kPadActionCount ? kActions[a].defaultInput : kPadInputNone;
}

const char *padInputKey(int input) {
	for (const auto &k : kInputKeys)
		if (k.input == input)
			return k.key;
	return "none";
}

int padInputFromKey(const Common::String &keyIn) {
	Common::String key = keyIn;
	key.trim();
	key.toLowercase();
	for (const auto &k : kInputKeys)
		if (key == k.key)
			return k.input;
	return kPadInputNone;
}

static Common::String confKey(int a) {
	return Common::String("pad_") + kActions[a].key;
}

void padRegisterDefaults() {
	for (int a = 0; a < kPadActionCount; a++)
		ConfMan.registerDefault(confKey(a), padInputKey(kActions[a].defaultInput));
}

int padBinding(int a) {
	if (a < 0 || a >= kPadActionCount)
		return kPadInputNone;
	const Common::String k = confKey(a);
	if (!ConfMan.hasKey(k))
		return kActions[a].defaultInput;
	return padInputFromKey(ConfMan.get(k));
}

int padActionForInput(int input) {
	if (input == kPadInputNone)
		return -1;
	for (int a = 0; a < kPadActionCount; a++)
		if (padBinding(a) == input)
			return a;
	return -1;
}

void padSetBinding(int a, int input) {
	if (a < 0 || a >= kPadActionCount)
		return;
	const int old = padBinding(a);
	const int other = padActionForInput(input);
	if (other >= 0 && other != a)
		ConfMan.set(confKey(other), padInputKey(old));
	ConfMan.set(confKey(a), padInputKey(input));
}

void padResetBindings() {
	for (int a = 0; a < kPadActionCount; a++)
		ConfMan.set(confKey(a), padInputKey(kActions[a].defaultInput));
}

Common::String padInputName(int input) {
	const PadStyle style = padStyle();
	const int s = style == kPadPlayStation ? 1 : (style == kPadNintendo ? 2 : 0);
	switch (input) {
	case Common::JOYSTICK_BUTTON_A: { static const char *n[] = { "A", "CROSS", "B" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_B: { static const char *n[] = { "B", "CIRCLE", "A" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_X: { static const char *n[] = { "X", "SQUARE", "Y" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_Y: { static const char *n[] = { "Y", "TRIANGLE", "X" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_BACK: { static const char *n[] = { "BACK", "SHARE", "MINUS" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_START: { static const char *n[] = { "START", "OPTIONS", "PLUS" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_LEFT_STICK: { static const char *n[] = { "LS CLICK", "L3", "LS CLICK" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_RIGHT_STICK: { static const char *n[] = { "RS CLICK", "R3", "RS CLICK" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_LEFT_SHOULDER: { static const char *n[] = { "LB", "L1", "L" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_RIGHT_SHOULDER: { static const char *n[] = { "RB", "R1", "R" }; return n[s]; }
	case kPadInputLeftTrigger: { static const char *n[] = { "LT", "L2", "ZL" }; return n[s]; }
	case kPadInputRightTrigger: { static const char *n[] = { "RT", "R2", "ZR" }; return n[s]; }
	case Common::JOYSTICK_BUTTON_DPAD_UP: return "D-PAD UP";
	case Common::JOYSTICK_BUTTON_DPAD_DOWN: return "D-PAD DOWN";
	case Common::JOYSTICK_BUTTON_DPAD_LEFT: return "D-PAD LEFT";
	case Common::JOYSTICK_BUTTON_DPAD_RIGHT: return "D-PAD RIGHT";
	default: return "NONE";
	}
}

// ---------------------------------------------------------------------------
// Controller state
// ---------------------------------------------------------------------------

static const int kAxisCount = 6;
static int16 g_axes[kAxisCount];
static bool g_buttons[Common::JOYSTICK_BUTTON_DPAD_CENTER + 1];
static bool g_triggers[2]; // left, right: past the press threshold
// Inputs pressed while the game had control, so a release that follows a
// press made in a menu (A to close it) doesn't count.
static bool g_pressedInGame[kPadInputRightTrigger + 1];

static const double kStickDeadzone = 0.25;
static const double kRunAt = 0.80;

double padStickDeadzone() {
	return kStickDeadzone;
}

double padRunAt() {
	return kRunAt;
}
static const int kTriggerOn = Common::JOYAXIS_MAX / 2;
static const int kTriggerOff = Common::JOYAXIS_MAX * 3 / 10;

static bool g_walkMode = false;
// Buttons that do one thing on a tap (on release) and another when held:
// Jump (tap: short hop, hold: long jump), Use (tap: mark the next item in
// reach, hold: search / use it), Use item (hold: item wheel), Holster (hold:
// detonate) and Tactical roll (hold, out of tactical mode: weapon wheel).
// Times are kernel ticks, 60 a second (Kernel::getTickNum; getFrameNum
// counts 30 a second). Inventory (Select) held for half a second opens the
// full map instead. Search's hold is search_hold_ms (kTicksSearch).
static const int kHoldWheel = -2, kHoldWeaponWheel = -3, kHoldLongJump = -4, kHoldSearch = -5;
static const uint32 kTicksSearch = 0xFFFFFFFF;
struct HoldAction { int action, holdAction; uint32 ticks; };
static const HoldAction kHoldActions[] = {
	{ kPadJump, kHoldLongJump, 15 }, { kPadUse, kHoldSearch, kTicksSearch }, { kPadUseItem, kHoldWheel, 30 },
	{ kPadHolster, kPadBomb, 30 }, { kPadLoadout, kPadFullMap, 0 }, { kPadTacticalRoll, kHoldWeaponWheel, 30 }
};
// Holds timed in milliseconds rather than kernel ticks (ticks == 0 above).
static const uint32 kHoldMapMs = 500;
static uint32 g_heldSinceMs[ARRAYSIZE(kHoldActions)];

uint32 padSearchHoldMs() {
	const int ms = ConfMan.hasKey("search_hold_ms") ? ConfMan.getInt("search_hold_ms") : 500;
	return (uint32)CLIP(ms, 50, 3000);
}

static uint32 holdTicks(const HoldAction &h) {
	if (h.ticks == kTicksSearch)
		return MAX<uint32>(1, (padSearchHoldMs() * 60 + 500) / 1000);
	return h.ticks ? h.ticks : kHoldMapMs * 60 / 1000;
}

uint32 padHoldTicks(int action) {
	for (const HoldAction &h : kHoldActions)
		if (h.action == action)
			return holdTicks(h);
	return 0;
}

int padWeaponWheelAction() {
	return kPadTacticalRoll;
}
// For each: the kernel tick it went down (0 = not held), and whether it
// has been held long enough for the hold action.
static uint32 g_heldSince[ARRAYSIZE(kHoldActions)];
static bool g_heldLong[ARRAYSIZE(kHoldActions)];

static int holdIndex(int action) {
	for (int i = 0; i < (int)ARRAYSIZE(kHoldActions); i++)
		if (kHoldActions[i].action == action)
			return i;
	return -1;
}
// With "D-pad movement" on, the left stick stands in for the D-pad's buttons:
// pushed past halfway in one of the four directions, it presses that D-pad
// input (and so its action). -1 when centred.
static int g_stickDpad = -1;

bool padTankMode() {
	return ConfMan.hasKey("pad_tank") && ConfMan.getBool("pad_tank");
}

bool padTacticalRelative() {
	return ConfMan.hasKey("tactical_relative") && ConfMan.getBool("tactical_relative");
}

bool padDpadMoves() {
	return ConfMan.hasKey("pad_dpad_move") && ConfMan.getBool("pad_dpad_move");
}

static bool isDpad(int input) {
	return input == Common::JOYSTICK_BUTTON_DPAD_UP || input == Common::JOYSTICK_BUTTON_DPAD_DOWN ||
	       input == Common::JOYSTICK_BUTTON_DPAD_LEFT || input == Common::JOYSTICK_BUTTON_DPAD_RIGHT;
}

bool padWalkMode() {
	return g_walkMode;
}

static bool actionHeld(int action);

bool padAimHeld() {
	return actionHeld(kPadAim);
}

bool padTacticalRollHeld() {
	return actionHeld(kPadTacticalRoll);
}

void padSetWalkMode(bool on) {
	g_walkMode = on;
}

// The debug menu chord (debug builds): both stick clicks together. A stick
// click's own job (walk / run, full map) waits a moment for the other one, so
// the chord doesn't also do them.
static const uint32 kChordWaitMs = 150;
static int g_chordPending = -1;     // the stick click waiting for its partner
static uint32 g_chordPendingAt = 0;
static bool g_chordInGame = false;
static bool g_chordUsed[2] = { false, false }; // left, right: part of a chord, until released
static void chordTick();

void padReset() {
	memset(g_axes, 0, sizeof(g_axes));
	memset(g_buttons, 0, sizeof(g_buttons));
	memset(g_triggers, 0, sizeof(g_triggers));
	memset(g_pressedInGame, 0, sizeof(g_pressedInGame));
	g_stickDpad = -1;
	memset(g_heldSince, 0, sizeof(g_heldSince));
	memset(g_heldLong, 0, sizeof(g_heldLong));
	g_chordPending = -1;
	g_chordUsed[0] = g_chordUsed[1] = false;
}

static bool inputHeld(int input) {
	if (input == kPadInputLeftTrigger)
		return g_triggers[0];
	if (input == kPadInputRightTrigger)
		return g_triggers[1];
	if (isDpad(input) && padDpadMoves())
		return g_stickDpad == input;
	if (input >= 0 && input < (int)ARRAYSIZE(g_buttons))
		return g_buttons[input];
	return false;
}

static bool actionHeld(int action) {
	return inputHeld(padBinding(action));
}

int32 padScreenToWorldAngle(double sx, double sy) {
	// The map is drawn with screen x = (x - y) / 4 and screen y = (x + y) / 8,
	// so a screen vector comes from the world vector (sx + 2sy, 2sy - sx).
	const double wx = sx + 2 * sy;
	const double wy = 2 * sy - sx;
	// North is -y and east is +x; angles go clockwise from north.
	double deg = atan2(wx, -wy) * 180.0 / M_PI;
	int32 cd = (int32)lround(deg * 100.0);
	return ((cd % 36000) + 36000) % 36000;
}

static bool stick(int ax, int ay, int32 &angle, double &mag) {
	const double x = g_axes[ax] / (double)Common::JOYAXIS_MAX;
	const double y = g_axes[ay] / (double)Common::JOYAXIS_MAX;
	mag = sqrt(x * x + y * y);
	if (mag < kStickDeadzone)
		return false;
	angle = padScreenToWorldAngle(x, y);
	return true;
}

static ObjId g_lastSpawned = 0; // input script "spawn", for "item last"
static ObjId g_lastEgg = 0;

static CruAvatarMoverProcess *cruMover() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	return engine ? dynamic_cast<CruAvatarMoverProcess *>(engine->getAvatarMoverProcess()) : nullptr;
}

static bool modalOpen() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !engine->getDesktopGump())
		return true;
	return engine->getDesktopGump()->FindGump<ModalGump>() != nullptr;
}

bool padGameplayActive() {
	return !modalOpen() && cruMover() != nullptr;
}

bool padIntent(PadIntent &out) {
	out = PadIntent();
	if (modalOpen())
		return false;
	double mag = 0;
	if (padDpadMoves()) {
		// The D-pad walks or runs in 8 directions; run unless in walk mode.
		const int sx = (g_buttons[Common::JOYSTICK_BUTTON_DPAD_RIGHT] ? 1 : 0) - (g_buttons[Common::JOYSTICK_BUTTON_DPAD_LEFT] ? 1 : 0);
		const int sy = (g_buttons[Common::JOYSTICK_BUTTON_DPAD_DOWN] ? 1 : 0) - (g_buttons[Common::JOYSTICK_BUTTON_DPAD_UP] ? 1 : 0);
		out.move = sx != 0 || sy != 0;
		if (out.move)
			out.moveAngle = padScreenToWorldAngle(sx, sy);
		out.run = out.move && !g_walkMode;
		out.moveX = sx;
		out.moveY = sy;
	} else {
		out.move = stick(Common::JOYSTICK_AXIS_LEFT_STICK_X, Common::JOYSTICK_AXIS_LEFT_STICK_Y, out.moveAngle, mag);
		out.run = out.move && !g_walkMode && mag >= kRunAt;
		if (out.move) {
			out.moveX = g_axes[Common::JOYSTICK_AXIS_LEFT_STICK_X] / (double)Common::JOYAXIS_MAX;
			out.moveY = g_axes[Common::JOYSTICK_AXIS_LEFT_STICK_Y] / (double)Common::JOYAXIS_MAX;
		}
	}
	out.aim = stick(Common::JOYSTICK_AXIS_RIGHT_STICK_X, Common::JOYSTICK_AXIS_RIGHT_STICK_Y, out.aimAngle, mag);
	out.aimHeld = actionHeld(kPadAim);
	out.fireHeld = actionHeld(kPadFire);
	return out.move || out.aim || out.aimHeld || out.fireHeld;
}

static void engineAction(KeybindingAction a, bool down) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine)
		return;
	if (down)
		engine->handleActionDown(a);
	else
		engine->handleActionUp(a);
}

static void actionDown(int action) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	CruAvatarMoverProcess *mover = cruMover();
	switch (action) {
	case kPadFire:
	case kPadAim:
		// Held: the mover reads them every tick. A press also ends the
		// "press a key" pauses (stasis) like a move key does.
		if (engine)
			engine->moveKeyEvent();
		break;
	case kPadRoll:
		if (mover && engine && !engine->isAvatarInStasis()) {
			PadIntent pad;
			padIntent(pad);
			if (pad.aimHeld) {
				// Tactical mode: his own left or right, from the stick's x.
				mover->padRollSide(pad.moveX < -0.3 ? -1 : 1);
			} else {
				mover->padRoll(pad.move, pad.moveAngle, pad.aim);
			}
			engine->moveKeyEvent();
		}
		break;
	case kPadCrouch:
		if (mover && engine && !engine->isAvatarInStasis()) {
			mover->setMovementFlag(AvatarMoverProcess::MOVE_TOGGLE_CROUCH);
			engine->moveKeyEvent();
		}
		break;
	case kPadUse: engineAction(ACTION_USE_SELECTION, true); break;
	case kPadSearch: engineAction(ACTION_SELECT_ITEMS, true); break;
	case kPadNextWeapon: engineAction(ACTION_NEXT_WEAPON, true); break;
	case kPadNextItem: engineAction(ACTION_NEXT_INVENTORY, true); break;
	case kPadUseItem: engineAction(ACTION_USE_INVENTORY, true); break;
	case kPadMedikit: engineAction(ACTION_USE_MEDIKIT, true); break;
	case kPadEnergyCube: engineAction(ACTION_USE_ENERGYCUBE, true); break;
	case kPadBomb: engineAction(ACTION_DETONATE_BOMB, true); break;
	case kPadDrawWeapon: engineAction(ACTION_COMBAT, true); break;
	case kPadCamera: engineAction(ACTION_CAMERA_AVATAR, true); break;
	case kPadHighlight: engineAction(ACTION_HIGHLIGHT_ITEMS, true); break;
	case kPadMenu: engineAction(ACTION_MENU, true); break;
	case kPadMap: engineAction(ACTION_MINIMAP, true); break;
	case kPadWalkToggle:
		// Tactical mode: the left stick click crouches instead.
		if (actionHeld(kPadAim) && padBinding(kPadAim) != Common::JOYSTICK_BUTTON_LEFT_STICK)
			actionDown(kPadCrouch);
		else
			padSetWalkMode(!padWalkMode());
		break;
	case kPadFullMap: engineAction(ACTION_MAP_SCREEN, true); break;
	case kPadJump: // a tap (the hold is a long jump: padTick)
		if (mover)
			mover->padJump(false);
		break;
	case kPadDropWeapon: engineAction(ACTION_DROP_WEAPON, true); break;
	case kPadHolster:
		if (mover)
			mover->padHolstered(); // also mid-run, when the weapon looks away already
		if (engine && getControlledActor() && getControlledActor()->isInCombat())
			engineAction(ACTION_COMBAT, true);
		break;
	case kPadGrab: engineAction(ACTION_GRAB_ITEMS, true); break;
	case kPadLoadout: engineAction(ACTION_LOADOUT, true); break;
	default: break;
	}
}

static void searchHeld();
bool padTapSearches();

static void actionUp(int action) {
	if (action == kPadHighlight)
		engineAction(ACTION_HIGHLIGHT_ITEMS, false);
	const int h = holdIndex(action);
	if (h >= 0) {
		const bool tap = g_heldSince[h] && !g_heldLong[h];
		g_heldSince[h] = 0;
		if (tap && !modalOpen()) { // the tap's own job: Use's is marking the next item
			if (action == kPadUse && padTapSearches())
				searchHeld();
			else
				actionDown(action == kPadUse ? (int)kPadSearch : action);
		}
	}
}

bool padTapSearches() {
	return ConfMan.hasKey("search_press") && ConfMan.get("search_press") == "tap";
}

float padHoldProgress(int action) {
	const int h = holdIndex(action);
	if (h < 0 || !g_heldSince[h])
		return 0.0f;
	if (g_heldLong[h])
		return 1.0f;
	if (action == kPadTacticalRoll && actionHeld(kPadAim))
		return 0.0f; // a roll, not the weapon wheel
	const uint32 need = holdTicks(kHoldActions[h]);
	const uint32 held = Kernel::get_instance()->getTickNum() - g_heldSince[h];
	return need ? MIN(1.0f, (float)held / need) : 1.0f;
}

/** Hold X: search (use) the marked item, marking the nearest first if none is. */
static void searchHeld() {
	ItemSelectionProcess *sel = ItemSelectionProcess::get_instance();
	if (!sel) {
		engineAction(ACTION_USE_SELECTION, true);
		return;
	}
	if (!sel->getSelectedItem())
		sel->selectNextItem(false);
	engineAction(ACTION_USE_SELECTION, true);
}

/** A hold button went down: its job waits for the release (or the hold). */
static bool holdPressed(int action) {
	const int h = holdIndex(action);
	if (h < 0)
		return false;
	g_heldSince[h] = MAX<uint32>(1, Kernel::get_instance()->getTickNum());
	g_heldSinceMs[h] = g_system->getMillis();
	g_heldLong[h] = false;
	// Tactical roll with Tactical held rolls: no weapon wheel from that press.
	if (action == kPadTacticalRoll && actionHeld(kPadAim))
		g_heldLong[h] = true;
	// Jump while running: a long jump at once, the whole of it, however
	// short the press (Illuminerdi). Counted as the hold, so the release does nothing.
	if (action == kPadJump && !modalOpen()) {
		CruAvatarMoverProcess *m = cruMover();
		if (m && m->padRunning()) {
			g_heldLong[h] = true;
			m->padJump(true);
		}
	}
	return true;
}

void padTick() {
	chordTick();
	for (int h = 0; h < (int)ARRAYSIZE(kHoldActions); h++) {
		if (!g_heldSince[h] || g_heldLong[h])
			continue;
		if (kHoldActions[h].ticks == 0) {
			if (g_system->getMillis() - g_heldSinceMs[h] < kHoldMapMs)
				continue;
		} else if (Kernel::get_instance()->getTickNum() - g_heldSince[h] < holdTicks(kHoldActions[h]))
			continue;
		g_heldLong[h] = true;
		if (modalOpen())
			continue;
		// Tactical mode came on during the hold: a roll, not the wheel.
		if (kHoldActions[h].holdAction == kHoldWeaponWheel && actionHeld(kPadAim))
			continue;
		if (kHoldActions[h].holdAction == kHoldSearch) {
			if (padTapSearches()) // swapped (Options > Gameplay > SEARCH BUTTON)
				actionDown(kPadSearch);
			else
				searchHeld();
			continue;
		}
		if (kHoldActions[h].holdAction == kHoldWheel)
			openItemWheel();
		else if (kHoldActions[h].holdAction == kHoldWeaponWheel)
			openWeaponWheel();
		else if (kHoldActions[h].holdAction == kHoldLongJump) {
			if (CruAvatarMoverProcess *m = cruMover())
				m->padJump(true);
		}
		else
			actionDown(kHoldActions[h].holdAction);
	}
}

static void inputChanged(int input, bool down, bool inGame) {
	if (input < 0 || input >= (int)ARRAYSIZE(g_pressedInGame))
		return;
	int action = padActionForInput(input);
	// A D-pad direction with no action of its own: its quick item (selected, not used).
	if (action < 0 && quickSlotForInput(input) >= 0) {
		if (down && inGame)
			quickSelect(quickSlotForInput(input));
		g_pressedInGame[input] = false;
		return;
	}
	if (down) {
		g_pressedInGame[input] = inGame;
		if (inGame && action >= 0 && !holdPressed(action))
			actionDown(action);
	} else {
		if (g_pressedInGame[input] && action >= 0)
			actionUp(action);
		g_pressedInGame[input] = false;
	}
}

// D-pad movement: the left stick as four D-pad buttons, with some hysteresis.
static void stickAsDpad(bool inGame) {
	const double x = g_axes[Common::JOYSTICK_AXIS_LEFT_STICK_X] / (double)Common::JOYAXIS_MAX;
	const double y = g_axes[Common::JOYSTICK_AXIS_LEFT_STICK_Y] / (double)Common::JOYAXIS_MAX;
	int now = g_stickDpad;
	auto along = [&](int b) {
		switch (b) {
		case Common::JOYSTICK_BUTTON_DPAD_UP: return -y;
		case Common::JOYSTICK_BUTTON_DPAD_DOWN: return y;
		case Common::JOYSTICK_BUTTON_DPAD_LEFT: return -x;
		default: return x;
		}
	};
	if (now >= 0 && along(now) < 0.4)
		now = -1;
	if (now < 0 && MAX(fabs(x), fabs(y)) > 0.6) {
		if (fabs(x) > fabs(y))
			now = x > 0 ? Common::JOYSTICK_BUTTON_DPAD_RIGHT : Common::JOYSTICK_BUTTON_DPAD_LEFT;
		else
			now = y > 0 ? Common::JOYSTICK_BUTTON_DPAD_DOWN : Common::JOYSTICK_BUTTON_DPAD_UP;
	}
	if (now == g_stickDpad)
		return;
	const int old = g_stickDpad;
	g_stickDpad = now;
	if (old >= 0)
		inputChanged(old, false, inGame);
	if (now >= 0)
		inputChanged(now, true, inGame);
}


static bool isStickClick(int b) {
	return b == Common::JOYSTICK_BUTTON_LEFT_STICK || b == Common::JOYSTICK_BUTTON_RIGHT_STICK;
}

static int chordIndex(int b) {
	return b == Common::JOYSTICK_BUTTON_LEFT_STICK ? 0 : 1;
}

static void chordFirePending() {
	if (g_chordPending < 0)
		return;
	const int b = g_chordPending;
	g_chordPending = -1;
	inputChanged(b, true, g_chordInGame && !modalOpen());
}

/** A stick click went up or down. True if the chord logic used it. */
static bool chordButton(int b, bool down, bool inGame) {
	if (!kDebugMenuBuilt || !isStickClick(b))
		return false;
	const int other = b == Common::JOYSTICK_BUTTON_LEFT_STICK ? Common::JOYSTICK_BUTTON_RIGHT_STICK : Common::JOYSTICK_BUTTON_LEFT_STICK;
	if (down) {
		if (g_buttons[other]) {
			// Both clicks held: the chord. Whatever the first one was going to do is dropped.
			if (g_chordPending == other)
				g_chordPending = -1;
			else if (g_pressedInGame[other])
				g_pressedInGame[other] = false; // its job already ran; don't run the release half
			g_chordUsed[0] = g_chordUsed[1] = true;
			toggleDebugMenu();
			return true;
		}
		if (!inGame)
			return false;
		g_chordPending = b;
		g_chordPendingAt = g_system->getMillis();
		g_chordInGame = inGame;
		return true;
	}
	if (g_chordUsed[chordIndex(b)]) {
		g_chordUsed[chordIndex(b)] = false;
		return true;
	}
	if (g_chordPending == b) {
		// A quick click on its own: do its job now.
		chordFirePending();
		inputChanged(b, false, inGame);
		return true;
	}
	return false;
}

static void chordTick() {
	if (g_chordPending >= 0 && g_system->getMillis() - g_chordPendingAt >= kChordWaitMs)
		chordFirePending();
}

bool padHandleEvent(const Common::Event &ev, bool inGame) {
	switch (ev.type) {
	case Common::EVENT_JOYAXIS_MOTION: {
		const int axis = ev.joystick.axis;
		if (axis < 0 || axis >= kAxisCount)
			return false;
		g_axes[axis] = (int16)ev.joystick.position;
		if (axis == Common::JOYSTICK_AXIS_LEFT_TRIGGER || axis == Common::JOYSTICK_AXIS_RIGHT_TRIGGER) {
			const int t = axis == Common::JOYSTICK_AXIS_LEFT_TRIGGER ? 0 : 1;
			const bool was = g_triggers[t];
			const bool now = was ? ev.joystick.position > kTriggerOff : ev.joystick.position > kTriggerOn;
			if (now != was) {
				g_triggers[t] = now;
				inputChanged(t == 0 ? kPadInputLeftTrigger : kPadInputRightTrigger, now, inGame);
			}
		} else if (padDpadMoves() && (axis == Common::JOYSTICK_AXIS_LEFT_STICK_X || axis == Common::JOYSTICK_AXIS_LEFT_STICK_Y)) {
			stickAsDpad(inGame);
		} else if (inGame) {
			// Moving a stick ends the "press a key" pauses too.
			PadIntent pad;
			if (padIntent(pad) && (pad.move || pad.aim) && Ultima8Engine::get_instance())
				Ultima8Engine::get_instance()->moveKeyEvent();
		}
		return inGame;
	}
	case Common::EVENT_JOYBUTTON_DOWN:
	case Common::EVENT_JOYBUTTON_UP: {
		const int b = ev.joystick.button;
		if (b < 0 || b >= (int)ARRAYSIZE(g_buttons))
			return false;
		const bool down = ev.type == Common::EVENT_JOYBUTTON_DOWN;
		if (g_buttons[b] == down)
			return inGame;
		g_buttons[b] = down;
		if (isDpad(b) && padDpadMoves()) {
			// The D-pad is moving the Silencer: its actions are on the left stick.
			if (down && inGame && Ultima8Engine::get_instance())
				Ultima8Engine::get_instance()->moveKeyEvent();
			return inGame;
		}
		if (chordButton(b, down, inGame))
			return true;
		inputChanged(b, down, inGame);
		return inGame;
	}
	default:
		return false;
	}
}

bool probeControlledActor(ScriptProbe &out) {
	out = ScriptProbe();
	const Actor *a = getControlledActor();
	if (!a)
		return false;
	const Point3 p = a->getLocation();
	out.x = p.x;
	out.y = p.y;
	out.z = p.z;
	out.dir = (int)a->getDir();
	out.anim = (int)a->getLastAnim();
	out.combat = a->isInCombat();
	out.kneeling = a->isKneeling();
	out.busy = a->isBusy();
	out.roundsFired = gameStats().roundsFired;
	out.keypadResult = g_lastKeypadResult;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	if (desktop && desktop->FindGump<KeypadGump>())
		out.openDialog = 1;
	else if (desktop && desktop->FindGump<ComputerGump>())
		out.openDialog = 2;
	else if (debugMenuShowing())
		out.openDialog = 3;
	return true;
}

// Shape of the item "do explode" creates and blows up (it is never seen: it
// is destroyed in the same tick). Any small world shape works.
static const uint32 kScriptExplodeShape = 0x31C;

// Log the Silencer's shield zap sprite (MainActor::_shieldSpriteProc)
// relative to his position, for the shieldhit / shieldmove commands.
static bool shieldSpriteLog(MainActor *av) {
	const Point3 a = av->getLocation();
	SpriteProcess *sp = dynamic_cast<SpriteProcess *>(Kernel::get_instance()->getProcess(av->getShieldSpriteProc()));
	if (!sp) {
		logEvent("shield sprite: none (Silencer at %d %d %d)", a.x, a.y, a.z);
		return true;
	}
	const Point3 p = sp->getPosition();
	logEvent("shield sprite at %+d %+d %+d from the Silencer", p.x - a.x, p.y - a.y, p.z - a.z);
	return true;
}

bool scriptOpenDialog(const char *what, const char *arg) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !engine->getDesktopGump() || !getControlledActor())
		return false;
	// The same gumps the game's usecode opens (KeypadGump::I_showKeypad,
	// ComputerGump::I_readComputer), without a usecode process to wake.
	Gump *gump = nullptr;
	if (!strcmp(what, "keypad"))
		gump = new KeypadGump(atoi(arg), 0);
	else if (!strcmp(what, "terminal"))
		gump = new ComputerGump(Common::String(arg));
	else if (!strcmp(what, "hurt")) {
		Actor *a = getControlledActor();
		a->receiveHit(0, a->getDir(), atoi(arg), WeaponInfo::DMG_NORMAL);
		return true;
	} else if (!strcmp(what, "explode")) {
		// A throwaway item at the offset, blown up the way a barrel is
		// (Item::explode), without damage so the test stays repeatable.
		int dx = 0, dy = 0;
		if (sscanf(arg, "%d %d", &dx, &dy) != 2)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		Item *item = ItemFactory::createItem(kScriptExplodeShape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		item->move(p.x + dx, p.y + dy, p.z);
		item->explode(0, true, false);
		return true;
	}
	else if (!strcmp(what, "barrels")) {
		// Stress scene: an n x n field of the game's own explosive items
		// (the first shape whose damage info explodes with damage when it
		// is destroyed) at the offset, 64 units apart, then the corner one
		// blown up with damage so the rest go off as a chain reaction.
		int n = 0, dx = 0, dy = 0;
		if (sscanf(arg, "%d %d %d", &n, &dx, &dy) != 3 || n < 1 || n > 20)
			return false;
		static int shape = -2;
		if (shape == -2) {
			shape = -1;
			MainShapeArchive *shapes = GameData::get_instance()->getMainShapes();
			for (uint32 i = 0; shapes && i < shapes->getCount() && shape < 0; i++) {
				const ShapeInfo *si = shapes->getShapeInfo(i);
				if (si && si->_damageInfo && si->_damageInfo->takesDamage() && si->_damageInfo->explodeWithDamage() &&
				    si->_damageInfo->explodeDestroysItem() && si->_damageInfo->damagePoints() > 0 &&
				    !si->is_fixed() && si->_x <= 4 && si->_y <= 4)
					shape = (int)i;
			}
			logEvent("barrels shape 0x%X", shape < 0 ? 0 : shape);
		}
		if (shape < 0)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		Item *first = nullptr;
		for (int y = 0; y < n; y++) {
			for (int x = 0; x < n; x++) {
				Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
				if (!item)
					return false;
				item->move(p.x + dx + x * 64, p.y + dy + y * 64, p.z);
				if (!first)
					first = item;
			}
		}
		profileNote(Common::String::format("barrels:%d", n * n).c_str());
		// The chain runs right here; count it as this frame's game logic.
		profileBegin(kProfileLogic);
		first->explode(0, true, true);
		profileEnd(kProfileLogic);
		return true;
	}
	else if (!strcmp(what, "teleport")) {
		// Move the Silencer on the current map (world coordinates: twice the
		// ones in FIXED.DAT), camera and active area with him. Unlike the
		// debugger's MainActor::teleport this needs no cheats. An optional
		// fourth number turns him to that direction (0-15, 0 is north).
		int x = 0, y = 0, z = 0, dir = -1;
		if (sscanf(arg, "%d %d %d %d", &x, &y, &z, &dir) < 3)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		av->teleport(av->getMapNum(), x, y, z);
		if (dir >= 0 && dir < 16)
			av->setDir(static_cast<Direction>(dir));
		const Point3 p(x, y, z);
		World::get_instance()->getCurrentMap()->updateFastArea(p, p);
		return true;
	}
	else if (!strcmp(what, "map")) {
		// Load another map with the Silencer at x y z (world coordinates).
		// Things in view enter the fast area as on any map change.
		int map = 0, x = 0, y = 0, z = 0;
		if (sscanf(arg, "%d %d %d %d", &map, &x, &y, &z) < 4)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		av->teleport(map, x, y, z);
		if (av->getMapNum() != map)
			return false;
		CameraProcess *cam = CameraProcess::GetCameraProcess();
		if (cam)
			cam->moveToLocation(x, y, z);
		const Point3 p(x, y, z);
		World::get_instance()->getCurrentMap()->updateFastArea(p, p);
		logEvent("map %d at %d %d %d", map, x, y, z);
		return true;
	}
	else if (!strcmp(what, "stance")) {
		// Show one stance icon whatever the Silencer is doing ("off": the real one).
		return forceStance(arg);
	}
	else if (!strcmp(what, "fastarea")) {
		// Log how many map chunks are in view (fast) and how many of them
		// are inside the activation area, where things wake up.
		int fast = 0, active = 0;
		World::get_instance()->getCurrentMap()->countChunks(fast, active);
		logEvent("chunks in view %d active %d", fast, active);
		// The original's fast area (10a8:0048) around the camera point.
		int32 smin, smax, dmin, dmax;
		World::get_instance()->getCurrentMap()->getOriginalArea(smin, smax, dmin, dmax);
		const Point3 cam = CameraProcess::GetCameraLocation();
		logEvent("original area cx+cy %d..%d cx-cy %d..%d camera %d %d %d", smin, smax, dmin, dmax, cam.x, cam.y, cam.z);
		return true;
	}
	else if (!strcmp(what, "targets")) {
		// Log where the reticle and the Silencer's shots go on each live NPC
		// within the given range (world units), as the DOS original places
		// them (TargetReticleProcess::getReticlePoint, Item::getTargetPoint-
		// ForAttackerZ).
		int range = atoi(arg);
		const Actor *av = getControlledActor();
		const Point3 a = av->getLocation();
		logEvent("targets from %d %d %d", a.x, a.y, a.z);
		for (uint32 id = 2; id < 0x10000; id++) {
			const Actor *npc = dynamic_cast<const Actor *>(getObject(id));
			if (!npc || npc->isDead() || npc->getParent())
				continue;
			const Point3 p = npc->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			const ShapeInfo *si = npc->getShapeInfo();
			const Point3 r = TargetReticleProcess::getReticlePoint(npc);
			const Point3 t = npc->getTargetPointForAttackerZ(a.z);
			logEvent("target %u shape 0x%X footpad %d %d %d at %d %d %d reticle %d %d %d aim %d %d %d",
			         id, npc->getShape(), si ? si->_x : 0, si ? si->_y : 0, si ? si->_z : 0,
			         p.x, p.y, p.z, r.x, r.y, r.z, t.x, t.y, t.z);
		}
		return true;
	}
	else if (!strcmp(what, "reticle")) {
		// Log the accuracy reticle: the Silencer's chance to hit with his
		// next shot and the reticle size it asks for (game/combat-logic.h).
		// With an item number, the chance against that item instead.
		TargetReticleProcess *trp = TargetReticleProcess::get_instance();
		const Actor *av = getControlledActor();
		if (!trp || !av)
			return false;
		const uint32 id = *arg ? strtoul(arg, nullptr, 0) : 0;
		if (id) {
			const Item *it = getItem(id);
			if (!it)
				return false;
			const double c = TargetReticleProcess::hitChance(av, it);
			logEvent("hit chance on %u: %d%% (size %d%%)", id, (int)(c * 100 + 0.5),
			         reticleSizePct(c, ConfMan.getInt("reticle_min_size"), ConfMan.getInt("reticle_max_size"),
			                        ConfMan.getInt("reticle_max_at")));
			return true;
		}
		logEvent("reticle on %u hit %d%% size %d%% drawn %d%%", trp->getTargetItem(),
		         (int)(TargetReticleProcess::getLastChance() * 100 + 0.5), TargetReticleProcess::getTargetSizePct(),
		         TargetReticleProcess::getDrawSizePct());
		return true;
	}
	else if (!strcmp(what, "sight")) {
		// Log whether an item (a camera, a guard, a turret) can see the
		// Silencer and he can shoot it: the range the usecode intrinsic
		// I_getRangeIfVisible gives cameras (0: not visible), and his fire
		// distance in the direction he faces, which the reticle needs
		// (0: no clear shot).
		const uint32 id = strtoul(arg, nullptr, 0);
		const Item *it = getItem(id);
		const Actor *av = getControlledActor();
		if (!it || !av)
			return false;
		int range = it->getRangeIfVisible(*av) / 32;
		if ((range & 0xf) != 0)
			range++;
		if (range > 48)
			range = 0;
		logEvent("sight %u shape 0x%X frame %u range %d fire %u", id, it->getShape(), it->getFrame(),
		         range, av->fireDistance(it, av->getDir(), 0, 0, 0));
		return true;
	}
	else if (!strcmp(what, "guards")) {
		// Log, for each live NPC within range (world units), what the guards'
		// sight check (Actor::canSeeControlledActor, CRUSADER.EXE 1100:00c2)
		// sees: on screen (fully, mostly, partly, in the logic view), the
		// direction, whether a line of fire was found and the result.
		int range = atoi(arg);
		Actor *av = getControlledActor();
		const Point3 a = av->getLocation();
		logEvent("guards from %d %d %d", a.x, a.y, a.z);
		for (uint32 id = 2; id < 256; id++) {
			Actor *npc = getActor(id);
			if (!npc || npc->isDead() || npc->getParent())
				continue;
			const Point3 p = npc->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			const bool fully = npc->isOnScreen(), mostly = npc->isMajorityOnScreen(), partly = npc->isPartlyOnScreen();
			const bool sees = npc->canSeeControlledActor(false);
			logEvent("guard %u shape 0x%X at %d %d %d dir %d activity %u (default %u %u %u) screen %s sees %d", id, npc->getShape(), p.x, p.y, p.z,
			         (int)npc->getDir(), npc->getCurrentActivityNo(), npc->getDefaultActivity(0),
			         npc->getDefaultActivity(1), npc->getDefaultActivity(2), fully ? "full" : mostly ? "most" : partly ? "part" : "off",
			         sees ? 1 : 0);
		}
		return true;
	}
	else if (!strcmp(what, "roofs")) {
		// Log each item within range (world units) of the Silencer that is
		// under a black roof piece (shape 0x21A: an unopened room) and does
		// not wake with the view (NPCs, eggs, pickups...), and whether it is
		// awake (in the fast area): a count of those awake, a line for each
		// one asleep.
		int range = atoi(arg);
		Actor *av = getControlledActor();
		CurrentMap *map = World::get_instance()->getCurrentMap();
		const Point3 a = av->getLocation();
		int awake = 0, asleep = 0, roofs = 0;
		for (uint32 id = 2; id < 0x10000; id++) {
			const Item *it = dynamic_cast<const Item *>(getObject(id));
			if (!it || it->getParent())
				continue;
			const Point3 p = it->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			if (it->getShape() == 0x21A) {
				roofs++;
				continue;
			}
			if (CurrentMap::wakesWithView(it) || !map->isUnderBlackRoof(it))
				continue;
			const bool on = it->hasFlags(Item::FLG_FASTAREA);
			(on ? awake : asleep)++;
			if (on)
				continue;
			const ShapeInfo *si = it->getShapeInfo();
			const int32 cs = map->getChunkSize();
			logEvent("asleep under roof %u shape 0x%X family %u at %d %d %d original area %d", id, it->getShape(),
			         si ? si->_family : 0, p.x, p.y, p.z,
			         map->isChunkInOriginalArea(p.x / cs, p.y / cs) ? 1 : 0);
		}
		logEvent("roofed items from %d %d %d awake %d asleep %d (black roof pieces %d)", a.x, a.y, a.z, awake, asleep, roofs);
		return true;
	}
	else if (!strcmp(what, "splash")) {
		// "splash TYPE DAMAGE DIV DX DY": blast damage of fire type TYPE
		// around the Silencer's position plus DX DY (FireType::
		// applySplashDamageAround, range divisor DIV), logging each item hit.
		int type = 0, damage = 0, div = 1, dx = 0, dy = 0;
		if (sscanf(arg, "%d %d %d %d %d", &type, &damage, &div, &dx, &dy) != 5 || div < 1)
			return false;
		const FireType *ft = GameData::get_instance()->getFireType(type);
		if (!ft)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		FireType::_logSplash = true;
		ft->applySplashDamageAround(Point3(p.x + dx, p.y + dy, p.z), damage, div, nullptr, nullptr);
		FireType::_logSplash = false;
		return true;
	}
	else if (!strcmp(what, "fireblocked")) {
		// "fireblocked SHAPE TYPE": a new item of SHAPE 256 units east of the
		// Silencer, and a shot of fire type TYPE fired by him with its muzzle
		// inside that item (Item::fireWeapon's blocked case), logging the
		// blocker and every item the blast hits.
		unsigned shape = 0;
		int type = 0;
		if (sscanf(arg, "%i %d", (int *)&shape, &type) != 2)
			return false;
		Actor *av = getControlledActor();
		const Point3 p = av->getLocation();
		Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		item->move(p.x + 256, p.y, p.z);
		const uint32 guard = av->hasActorFlags(Actor::ACT_INVINCIBLE) ? Actor::ACT_INVINCIBLE : 0;
		av->clearActorFlag(guard);
		FireType::_logSplash = true;
		av->fireWeapon(256 - 8, -8, 8, dir_east, type, false);
		FireType::_logSplash = false;
		av->setActorFlag(guard);
		return true;
	}
	else if (!strcmp(what, "landing")) {
		// "landing NPC ANIM HEIGHT": whether a fall of HEIGHT ending after
		// action ANIM plays the landing for NPC (GravityProcess::
		// cruLandsWithAnim, CRUSADER.EXE 1038:04bc). "landing on" logs every
		// real landing from then on.
		if (!strcmp(arg, "on")) {
			GravityProcess::_logLanding = true;
			return true;
		}
		unsigned npc = 0;
		int anim = 0, height = 0;
		if (sscanf(arg, "%u %i %d", &npc, &anim, &height) != 3)
			return false;
		const bool lands = GravityProcess::cruLandsWithAnim(static_cast<ObjId>(npc),
		                                                    static_cast<Animation::Sequence>(anim), height);
		logEvent("landing npc %u anim 0x%X height %d: %s", npc, anim, height, lands ? "land" : "none");
		return true;
	}
	else if (!strcmp(what, "explodeitem")) {
		// "explodeitem SHAPE TYPE DESTROY": a new item of SHAPE 256 units east
		// of the Silencer explodes twice (Item::explode, explosion TYPE, with
		// damage; DESTROY 0 keeps it), logging the sprite's place and whether
		// the second call does anything.
		unsigned shape = 0;
		int type = 0, destroy = 1;
		if (sscanf(arg, "%i %d %d", (int *)&shape, &type, &destroy) != 3)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		item->move(p.x + 256, p.y, p.z);
		const ObjId id = item->getObjId();
		Item::_logExplode = true;
		item->explode(type, destroy != 0);
		if (Item *again = getItem(id))
			again->explode(type, destroy != 0);
		Item::_logExplode = false;
		return true;
	}
	else if (!strcmp(what, "ambient")) {
		// "ambient SFX [NPC]": the ambient sound intrinsic (No Remorse
		// Intrinsic02A, CRUSADER.EXE 1450:02c5) plays SFX on NPC (default the
		// Silencer), logging whether it loops, plays once or is skipped.
		// "ambient on" logs the game's own calls from then on.
		if (!strcmp(arg, "on")) {
			AudioProcess::_logAmbient = true;
			return true;
		}
		int sfx = 0;
		unsigned npc = 1;
		if (sscanf(arg, "%d %u", &sfx, &npc) < 1)
			return false;
		AudioProcess *ap = AudioProcess::get_instance();
		if (!ap || !getObject(static_cast<ObjId>(npc)))
			return false;
		logEvent("ambient sfx %d on item %u: %s", sfx, npc, ap->playAmbientSFXCru(sfx, static_cast<ObjId>(npc)));
		return true;
	}
	else if (!strcmp(what, "palette")) {
		// "palette black|white|grey|normal": the palette jump intrinsics
		// (CRUSADER.EXE 1440:07da, 1440:0853, 1028:0605, 1440:0a7c), logging
		// whether the palette cycler runs afterwards.
		uint32 (*fn)(const uint8 *, unsigned int) = nullptr;
		if (!strcmp(arg, "black"))
			fn = PaletteFaderProcess::I_jumpToAllBlack;
		else if (!strcmp(arg, "white"))
			fn = PaletteFaderProcess::I_jumpToAllWhite;
		else if (!strcmp(arg, "grey"))
			fn = PaletteFaderProcess::I_jumpToGreyScale;
		else if (!strcmp(arg, "normal"))
			fn = PaletteFaderProcess::I_jumpToNormalPalette;
		if (!fn)
			return false;
		fn(nullptr, 0);
		CycleProcess *cp = CycleProcess::get_instance();
		logEvent("palette %s: cycler %s", arg, !cp ? "none" : cp->isCycleRunning() ? "running" : "paused");
		return true;
	}
	else if (!strcmp(what, "fadecolor")) {
		// "fadecolor R G B N": the fade-to-colour intrinsic (CRUSADER.EXE
		// 1440:0ab2, VGA levels 0-63); "fadecolor log": the game palette's
		// transform now (red scale and the r/g/b offsets, 0x800 = full).
		if (!strcmp(arg, "log")) {
			const Ultima::Ultima8::Palette *pal = Ultima::Ultima8::PaletteManager::get_instance()->getPalette(Ultima::Ultima8::PaletteManager::Pal_Game);
			logEvent("fadecolor scale %d offsets %d %d %d", pal->_matrix[0], pal->_matrix[3], pal->_matrix[7],
			         pal->_matrix[11]);
			return true;
		}
		int r = 0, g = 0, b = 0, n = 0;
		if (sscanf(arg, "%d %d %d %d", &r, &g, &b, &n) != 4)
			return false;
		const uint8 args[10] = {static_cast<uint8>(r), 0, static_cast<uint8>(g), 0, static_cast<uint8>(b), 0,
		                        static_cast<uint8>(n), static_cast<uint8>(n >> 8), 0, 0};
		PaletteFaderProcess::I_fadeToGivenColor(args, sizeof(args));
		return true;
	}
	else if (!strcmp(what, "rnd")) {
		// "rnd LO HI N": the random range intrinsic (CRUSADER.EXE 12d8:0293)
		// N times, logging the smallest and largest result.
		int lo = 0, hi = 0, n = 0;
		if (sscanf(arg, "%d %d %d", &lo, &hi, &n) != 3 || n <= 0)
			return false;
		uint8 args[4] = {static_cast<uint8>(lo), static_cast<uint8>(lo >> 8),
		                 static_cast<uint8>(hi), static_cast<uint8>(hi >> 8)};
		int mn = 0x7fffffff, mx = -0x7fffffff;
		for (int i = 0; i < n; i++) {
			const int v = static_cast<int16>(UCMachine::I_rndRange(args, 4));
			mn = MIN(mn, v);
			mx = MAX(mx, v);
		}
		logEvent("rnd %d %d x%d: min %d max %d", lo, hi, n, mn, mx);
		return true;
	}
	else if (!strcmp(what, "setquality")) {
		// "setquality SHAPE Q": the set-quality intrinsic (CRUSADER.EXE
		// 10a0:0cee) on a new item of SHAPE, logging its family and quality.
		unsigned shape = 0, q = 0;
		if (sscanf(arg, "%i %i", &shape, &q) != 2)
			return false;
		Item *item = ItemFactory::createItem(shape, 0, 7, 0, 0, 0, 0, true);
		if (!item)
			return false;
		const uint16 before = item->getQuality();
		const uint32 ptr = UCMachine::objectToPtr(item->getObjId());
		uint8 args[6] = {static_cast<uint8>(ptr), static_cast<uint8>(ptr >> 8),
		                 static_cast<uint8>(ptr >> 16), static_cast<uint8>(ptr >> 24),
		                 static_cast<uint8>(q), static_cast<uint8>(q >> 8)};
		Item::I_setQuality(args, 6);
		logEvent("setquality shape 0x%X family %u: quality %u -> %u", shape, item->getFamily(), before, item->getQuality());
		item->destroy();
		return true;
	}
	else if (!strcmp(what, "weaselopen") || !strcmp(what, "weaselbtn")) {
		// "weaselopen LEVEL" opens the weapon shop as the game does;
		// "weaselbtn N|skip|key:NAME" presses its button N (0 left, 1 blank, 2 right,
		// 3 yes, 4 no, 5 buy, 6 ammo, 7 weapons, 8 exit) or ends the movie, and
		// logs the shop's state (or that it closed).
		static ObjId shopId = 0;
		if (!strcmp(what, "weaselopen")) {
			WeaselGump *g = new WeaselGump(static_cast<uint16>(atoi(arg)));
			g->InitGump(nullptr, true);
			shopId = g->getObjId();
			return true;
		}
		WeaselGump *g = dynamic_cast<WeaselGump *>(getObject(shopId));
		if (!g) {
			logEvent("weasel shop closed");
			return true;
		}
		static const struct { const char *name; int code; } kKeys[] = {
			{ "esc", Common::KEYCODE_ESCAPE }, { "enter", Common::KEYCODE_RETURN }, { "space", Common::KEYCODE_SPACE },
			{ "tab", Common::KEYCODE_TAB }, { "y", Common::KEYCODE_y }, { "j", Common::KEYCODE_j },
			{ "o", Common::KEYCODE_o }, { "n", Common::KEYCODE_n }, { "left", Common::KEYCODE_LEFT },
			{ "right", Common::KEYCODE_RIGHT } };
		if (!strcmp(arg, "skip")) {
			g->cruSkipMovie();
		} else if (!strncmp(arg, "key:", 4)) {
			int code = -1;
			for (const auto &k : kKeys)
				if (!strcmp(arg + 4, k.name))
					code = k.code;
			if (code < 0)
				return false;
			g->cruKey(code);
		} else {
			g->cruClick(atoi(arg));
		}
		logEvent("weasel state %d", g->cruState());
		return true;
	}
	else if (!strcmp(what, "weaselshop")) {
		// "weaselshop LEVEL ammo|weapons STEPS [cancel]": opens the weapon shop
		// of that level, switches list and logs the shapes shown over STEPS
		// presses of the right button (CRUSADER.EXE 13e0:0b1c list filter, 1939
		// stepping); "cancel" then buys the item shown and answers No.
		int level = 0, steps = 0;
		char mode[16] = {0};
		if (sscanf(arg, "%d %15s %d", &level, mode, &steps) != 3)
			return false;
		WeaselGump *g = new WeaselGump(level);
		g->InitGump(nullptr, false);
		const Common::String shown = g->cruBrowse(!strcmp(mode, "ammo"), steps);
		logEvent("weaselshop level %d %s: %s", level, mode, shown.c_str());
		if (strstr(arg, " cancel"))
			logEvent("weaselshop buy then No: %s", g->cruBuyAndCancel().c_str());
		g->Close();
		return true;
	}
	else if (!strcmp(what, "weaselbuy")) {
		// "weaselbuy SHAPE COST CREDITS PURCHASED": the weapon shop's buy test
		// (CRUSADER.EXE 13e0:174a/166d) on what the Silencer carries now.
		unsigned shape = 0;
		int cost = 0, credits = 0, purchased = 0;
		if (sscanf(arg, "%i %d %d %d", &shape, &cost, &credits, &purchased) != 4)
			return false;
		logEvent("weaselbuy shape 0x%X cost %d credits %d bought %d: %s", shape, cost, credits, purchased,
		         WeaselGump::cruCanBuy(shape, cost, credits, purchased) ? "yes" : "no");
		return true;
	}
	else if (!strcmp(what, "typeflags")) {
		// "typeflags SHAPE": asks the get-type-flag intrinsic (CRUSADER.EXE
		// 10a0:0fef) for flags 0-71 of a new item of SHAPE and logs them as
		// bits, one group of 8 per byte of the shape's record.
		unsigned shape = 0;
		if (sscanf(arg, "%i", &shape) != 1)
			return false;
		Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		const uint32 ptr = UCMachine::objectToPtr(item->getObjId());
		char bits[72 + 9 + 1];
		int pos = 0;
		for (unsigned f = 0; f < 72; f++) {
			if (f && !(f & 7))
				bits[pos++] = ' ';
			uint8 args[6] = {static_cast<uint8>(ptr), static_cast<uint8>(ptr >> 8),
			                 static_cast<uint8>(ptr >> 16), static_cast<uint8>(ptr >> 24),
			                 static_cast<uint8>(f), 0};
			bits[pos++] = Item::I_getTypeFlag(args, 6) ? '1' : '0';
		}
		bits[pos] = 0;
		logEvent("typeflags shape 0x%X: %s", shape, bits);
		item->destroy();
		return true;
	}
	else if (!strcmp(what, "vargas")) {
		// "vargas N": sets Vargas's shield to N, calls the reset intrinsic
		// (CRUSADER.EXE 1128:0000) and logs the result.
		unsigned n = 0;
		if (sscanf(arg, "%u", &n) != 1)
			return false;
		World *w = World::get_instance();
		w->setVargasShield(n);
		World::I_resetVargasShield(nullptr, 0);
		logEvent("vargas shield %u -> %u", n, w->getVargasShield());
		return true;
	}
	else if (!strcmp(what, "music")) {
		// "music N": the play-music intrinsic (CRUSADER.EXE 11f8:0143), logging
		// the track that plays (track 16 steps through m16b, m16c, m16a).
		unsigned n = 0;
		if (sscanf(arg, "%u", &n) != 1)
			return false;
		uint8 args[2] = {static_cast<uint8>(n), 0};
		MusicProcess::I_playMusic(args, 2);
		CruMusicProcess *mp = dynamic_cast<CruMusicProcess *>(MusicProcess::get_instance());
		logEvent("music %u: track %d", n, mp ? mp->currentTrack() : -1);
		return true;
	}
	else if (!strcmp(what, "npcact")) {
		// "npcact NPC ACTIVITY": setActivity (CRUSADER.EXE 10e8:2cfa);
		// "npcact NPC ready": the weapon-ready flag on; "npcact NPC clear":
		// the clrInCombat intrinsic (10e8:31a1). Logs the NPC's activity,
		// combat and weapon state, animation and processes afterwards.
		unsigned npc = 0;
		char word[16] = "";
		if (sscanf(arg, "%u %15s", &npc, word) != 2)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		if (!strcmp(word, "clear"))
			a->clearInCombat();
		else if (!strcmp(word, "ready"))
			a->setActorFlag(Actor::ACT_WEAPONREADY);
		else
			a->setActivity(atoi(word));
		static const uint16 types[] = {0xF0, 0x255, 0x257, 0x25e, 0x25f, AttackProcess::ATTACK_PROC_TYPE};
		Kernel *k = Kernel::get_instance();
		char procs[64] = "";
		for (uint16 t : types)
			if (k->findProcess(a->getObjId(), t))
				snprintf(procs + strlen(procs), sizeof(procs) - strlen(procs), " 0x%X", t);
		const ActorAnimProcess *anim = dynamic_cast<const ActorAnimProcess *>(k->findProcess(a->getObjId(), 0xF0));
		logEvent("npcact %u %s: activity %u last %u combat %d ready %d anim %d procs%s", npc, word,
		         a->getCurrentActivityNo(), a->getLastActivityNo(), a->isInCombat() ? 1 : 0,
		         a->hasActorFlags(Actor::ACT_WEAPONREADY) ? 1 : 0, anim ? static_cast<int>(anim->getAction()) : -1,
		         procs[0] ? procs : " none");
		return true;
	}
	else if (!strcmp(what, "fastnpc")) {
		// "fastnpc NPC [ACTIVITY]": NPC (after starting ACTIVITY, if given)
		// leaves the fast area and enters it again (Item::leaveFastArea /
		// enterFastArea, CRUSADER.EXE 10a0:2dad / 2b30), logging its
		// activity, combat state and activity process before and after.
		unsigned npc = 0;
		int activity = -1;
		if (sscanf(arg, "%u %d", &npc, &activity) < 1)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		if (activity >= 0)
			a->setActivity(activity);
		auto report = [&](const char *when) {
			static const uint16 types[] = {0x255, 0x257, 0x25e, 0x25f, AttackProcess::ATTACK_PROC_TYPE};
			Kernel *k = Kernel::get_instance();
			char procs[64] = "";
			for (uint16 t : types)
				if (k->findProcess(a->getObjId(), t))
					snprintf(procs + strlen(procs), sizeof(procs) - strlen(procs), " 0x%X", t);
			logEvent("fastnpc %u %s: activity %u last %u combat %d ready %d procs%s", npc, when,
			         a->getCurrentActivityNo(), a->getLastActivityNo(), a->isInCombat() ? 1 : 0,
			         a->hasActorFlags(Actor::ACT_WEAPONREADY) ? 1 : 0, procs[0] ? procs : " none");
		};
		report("before");
		Item::_logFastArea = true;
		a->leaveFastArea();
		a->enterFastArea();
		Item::_logFastArea = false;
		report("after");
		return true;
	}
	else if (!strcmp(what, "shotlog")) {
		// "shotlog on|off": log what each shot hits (SuperSpriteProcess) and,
		// with AUTO AIM off, where the Silencer's shots aim (Item::fireWeapon).
		SuperSpriteProcess::_logBounce = !strcmp(arg, "on");
		return true;
	}
	else if (!strcmp(what, "shootat")) {
		// "shootat SHAPE TYPE": a new item of SHAPE 160 units east of the
		// Silencer (none for 0) and a shot of fire type TYPE from him toward
		// a point 1024 east (SuperSpriteProcess), logging where it ends and
		// what it hits.
		unsigned shape = 0;
		int type = 0;
		if (sscanf(arg, "%i %d", (int *)&shape, &type) != 2)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		if (shape) {
			Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
			if (!item)
				return false;
			item->move(p.x + 160, p.y, p.z);
			logEvent("shootat item %u shape 0x%X at %d %d %d", item->getObjId(), shape, p.x + 160, p.y, p.z);
		}
		SuperSpriteProcess::_logBounce = true;
		Process *ssp = new SuperSpriteProcess(0x1d9, 0, p.x + 32, p.y, p.z + 16, p.x + 1024, p.y, p.z + 16,
		                                      static_cast<uint16>(type), 1,
		                                      static_cast<uint16>(getControlledActor()->getObjId()), 0, false);
		Kernel::get_instance()->addProcess(ssp);
		return true;
	}
	else if (!strcmp(what, "bounce")) {
		// "bounce SHAPE": a new item of SHAPE 160 units east of the Silencer
		// and a fire type 5 shot from him toward it (SuperSpriteProcess), so
		// a "roof" shape bounces it back; bounces are logged from then on.
		// "bounce SHAPE n" does it north of him instead. "bounce 0" lists the
		// first solid shapes with the roof flag.
		unsigned shape = 0;
		char way[8] = "e";
		if (sscanf(arg, "%i %7s", (int *)&shape, way) < 1)
			return false;
		const bool north = way[0] == 'n';
		MainShapeArchive *msf = GameData::get_instance()->getMainShapes();
		if (shape == 0) {
			int found = 0;
			for (uint32 s = 1; s < msf->getCount() && found < 6; s++) {
				const ShapeInfo *si = msf->getShapeInfo(s);
				if (!si || !si->is_roof() || !si->is_solid() || si->_x < 2 || si->_y < 2 || si->_z < 2)
					continue;
				found++;
				logEvent("bounce shape 0x%X footpad %d %d %d fixed %d", s, si->_x, si->_y, si->_z, si->is_fixed() ? 1 : 0);
			}
			return true;
		}
		const Point3 p = getControlledActor()->getLocation();
		Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		// East (x grows) by default, "n" for north (y shrinks).
		const int ex = north ? 0 : 1, ny = north ? -1 : 0;
		item->move(p.x + 160 * ex, p.y + 160 * ny, p.z);
		SuperSpriteProcess::_logBounce = true;
		Process *ssp = new SuperSpriteProcess(0x1d9, static_cast<int>(north ? dir_north : dir_east) + 1,
		                                      p.x + 32 * ex, p.y + 32 * ny, p.z + 16,
		                                      p.x + 1024 * ex, p.y + 1024 * ny, p.z + 16, 5, 1,
		                                      static_cast<uint16>(getControlledActor()->getObjId()), 0, false);
		Kernel::get_instance()->addProcess(ssp);
		logEvent("bounce test item %u shape 0x%X at %d %d %d", item->getObjId(), shape, p.x + 160 * ex, p.y + 160 * ny, p.z);
		return true;
	}
	else if (!strcmp(what, "shootitem")) {
		// "shootitem SHAPE DAMAGE TYPE": a shot hits a new item of SHAPE 256
		// units east of the Silencer (Item::receiveShotCru), logging the
		// gotHit/damage choice and any hurl.
		unsigned shape = 0;
		int damage = 0, type = 0;
		if (sscanf(arg, "%i %d %d", (int *)&shape, &damage, &type) != 3)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		item->move(p.x + 256, p.y, p.z);
		Item::_logItemHits = true;
		item->receiveShotCru(dir_east, damage, static_cast<uint16>(type));
		Item::_logItemHits = false;
		return true;
	}
	else if (!strcmp(what, "hititem")) {
		// "hititem SHAPE DAMAGE TYPE": a new item of SHAPE 256 units east of
		// the Silencer takes a hit (Item::receiveHitCru); logs whether its
		// damage info takes damage, has flag 0x10, its class has gotHit,
		// and what the hit did. "hititem 0" lists the first shapes of each
		// kind instead.
		unsigned shape = 0;
		int damage = 0, type = 0;
		const int nargs = sscanf(arg, "%i %d %d", (int *)&shape, &damage, &type);
		MainShapeArchive *msf = GameData::get_instance()->getMainShapes();
		if (nargs == 1 && shape == 0) {
			int found[4] = {0, 0, 0, 0};
			for (uint32 s = 1; s < msf->getCount(); s++) {
				const ShapeInfo *si = msf->getShapeInfo(s);
				if (!si || si->_family == ShapeInfo::SF_UNKEGG)
					continue;
				const DamageInfo *di = si->_damageInfo;
				const bool takes = di && di->takesDamage();
				Usecode *uc = GameData::get_instance()->getMainUsecode();
				const bool movable = !si->is_fixed() && si->_weight != 0 && !(uc && uc->get_class_event(s, 6));
				const int kind = movable ? 3 : !takes ? 0 : di->usecodeOnDestroy() ? 1 : 2;
				if (found[kind] >= 3)
					continue;
				found[kind]++;
				logEvent("hititem shape 0x%X takes %d flag10 %d points %d movable without gotHit %d", s, takes ? 1 : 0,
				         takes && di->usecodeOnDestroy() ? 1 : 0, takes ? di->damagePoints() : 0, movable ? 1 : 0);
			}
			return true;
		}
		if (nargs != 3)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
		if (!item)
			return false;
		item->move(p.x + 256, p.y, p.z);
		const ShapeInfo *si = item->getShapeInfo();
		const DamageInfo *di = si ? si->_damageInfo : nullptr;
		const ObjId id = item->getObjId();
		logEvent("hititem 0x%X takes %d flag10 %d gotHit %d points %d", shape, di && di->takesDamage() ? 1 : 0,
		         di && di->usecodeOnDestroy() ? 1 : 0, item->hasUsecodeEvent(6) ? 1 : 0, item->getDamagePoints());
		Item::_logItemHits = true;
		item->receiveHit(1, dir_east, damage, static_cast<uint16>(type));
		Item::_logItemHits = false;
		Item *after = getItem(id);
		logEvent("hititem 0x%X after: %s points %d", shape, after ? "exists" : "gone", after ? after->getDamagePoints() : 0);
		return true;
	}
	else if (!strcmp(what, "hitnpc")) {
		// The Silencer hits NPC N for DAMAGE of damage type TYPE
		// (Actor::receiveHitCru); logs what the NPC does and its hit points.
		// Optional SHAPE: hit it as if it had that shape (robots 0x338,
		// 0x385, 0x383 and 0x4E6 can be stunned), then put its shape back.
		// Optional REL: the hit comes from REL sixteenths off the way the
		// NPC faces (the direction receiveHit gets); otherwise dir_current.
		unsigned npc = 0, shape = 0;
		int damage = 0, type = 0, rel = 0;
		const int nargs = sscanf(arg, "%u %d %d %i %d", &npc, &damage, &type, (int *)&shape, &rel);
		if (nargs < 3)
			return false;
		Actor *a = getActor(npc);
		if (!a)
			return false;
		// The Silencer's shield would take the hit from his energy: empty
		// it. He can also be invincible at this point: lift that for the hit.
		const uint32 guard = a->hasActorFlags(Actor::ACT_IMMORTAL | Actor::ACT_INVINCIBLE) ?
			(a->hasActorFlags(Actor::ACT_IMMORTAL) ? Actor::ACT_IMMORTAL : 0) |
			(a->hasActorFlags(Actor::ACT_INVINCIBLE) ? Actor::ACT_INVINCIBLE : 0) : 0;
		if (npc == 1)
			a->setMana(0);
		a->clearActorFlag(guard);
		const uint32 oldShape = a->getShape();
		if (nargs >= 4 && shape)
			a->setShape(shape);
		const Direction from = nargs == 5 ? static_cast<Direction>((static_cast<int>(a->getDir()) + rel) & 0xf) : dir_current;
		Actor::_logHits = true;
		a->receiveHit(1, from, damage, static_cast<uint16>(type));
		Actor::_logHits = false;
		if (nargs >= 4 && shape)
			a->setShape(oldShape);
		a->setActorFlag(guard);
		AttackProcess *attack = dynamic_cast<AttackProcess *>(Kernel::get_instance()->findProcess(npc, AttackProcess::ATTACK_PROC_TYPE));
		logEvent("hit npc %u hp %d attack process %d anim %d", npc, a->getHP(), attack ? 1 : 0,
		         Kernel::get_instance()->findProcess(npc, ActorAnimProcess::ACTOR_ANIM_PROC_TYPE) ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "attackturn")) {
		// Put NPC N in combat with its weapon ready or down, then make the
		// attack process's idle random turn toward DIR (0-15) and log the
		// stand animation and the directions it steps through.
		unsigned npc = 0;
		int dir = 0;
		char state[16] = {0};
		if (sscanf(arg, "%u %d %15s", &npc, &dir, state) != 3 || dir < 0 || dir > 15)
			return false;
		Actor *a = getActor(npc);
		if (!a)
			return false;
		a->setActorFlag(Actor::ACT_INCOMBAT);
		if (!strcmp(state, "ready"))
			a->setActorFlag(Actor::ACT_WEAPONREADY);
		else
			a->clearActorFlag(Actor::ACT_WEAPONREADY);
		AttackProcess::_logTurns = true;
		AttackProcess::randomTurnCru(a, static_cast<Direction>(dir));
		AttackProcess::_logTurns = false;
		logEvent("attack turn npc %u weapon %s", npc, a->hasActorFlags(Actor::ACT_WEAPONREADY) ? "ready" : "down");
		return true;
	}
	else if (!strcmp(what, "attacksounds")) {
		// Log NPC attack sounds (AttackProcess::checkRandomAttackSound): on|off
		AttackProcess::_logSounds = !strcmp(arg, "on");
		return true;
	}
	else if (!strcmp(what, "shieldhit")) {
		// Give the Silencer shield type T and full energy, then hit him with
		// the first fire type that shield stops (MainActor::receiveShieldHit),
		// and log where the zap sprite sits relative to him.
		// Optional DX DY DZ: where the hit lands, from the Silencer
		// (shields 1 and 2 put their sprite there).
		int type = 0, hx = 0, hy = 0, hz = 0;
		const int nargs = sscanf(arg, "%d %d %d %d", &type, &hx, &hy, &hz);
		if (nargs != 1 && nargs != 4)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		av->setShieldType(type);
		av->setMana(av->getMaxMana());
		const int want = type == 3 ? 4 : type;
		const FireType *ft = nullptr;
		for (uint16 i = 1; i < 0x40 && !ft; i++) {
			const FireType *f = GameData::get_instance()->getFireType(i);
			if (f && f->getShieldCost() && (f->getShieldMask() & want))
				ft = f;
		}
		if (!ft)
			return false;
		const uint16 before = av->getMana();
		if (nargs == 4) {
			const Point3 a = av->getLocation();
			av->setHitPoint(Point3(a.x + hx, a.y + hy, a.z + hz));
		}
		MainActor::_logShieldSprites = true;
		av->receiveHit(0, av->getDir(), 10, ft->getTypeNo());
		MainActor::_logShieldSprites = false;
		av->clearHitPoint();
		logEvent("shield %d hit by fire type %u: energy %u -> %u", type, ft->getTypeNo(), before, av->getMana());
		return shieldSpriteLog(av);
	}
	else if (!strcmp(what, "shieldmove")) {
		// Move the Silencer by DX DY and log the shield zap sprite again.
		int dx = 0, dy = 0;
		if (sscanf(arg, "%d %d", &dx, &dy) != 2)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		const Point3 a = av->getLocation();
		av->move(a.x + dx, a.y + dy, a.z);
		return shieldSpriteLog(av);
	}
	else if (!strcmp(what, "canexist")) {
		// Log what usecode's "can exist at" (Intrinsic0BC) and "can exist at
		// point" (Intrinsic032) answer for a shape at an offset from the
		// Silencer, next to ScummVM's old test with the shape's own flags.
		unsigned shape = 0;
		int dx = 0, dy = 0, dz = 0;
		if (sscanf(arg, "%i %d %d %d", (int *)&shape, &dx, &dy, &dz) != 4)
			return false;
		const Point3 a = getMainActor()->getLocation();
		const CurrentMap *cm = World::get_instance()->getCurrentMap();
		const int32 x = a.x + dx, y = a.y + dy, z = a.z + dz;
		logEvent("can exist shape 0x%X at %d %d %d: original %d, at point %d, own flags %d", shape, x, y, z,
		         cm->canExistAtCru(shape, x, y, z) ? 1 : 0, cm->canExistAtPointCru(shape, x, y, z) ? 1 : 0,
		         shape < 0x800 && cm->getPositionInfo(x, y, z, shape, 0).valid ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "dirs16")) {
		// "dirs16 X1 Y1 X2 Y2 N MIN MAX": usecode getDirFromTo16 (CRUSADER.EXE
		// 10d0:01c7) and getClosestDirectionInRange (10d0:0000) on raw
		// usecode coordinates.
		int v[7] = {};
		if (sscanf(arg, "%d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) != 7)
			return false;
		uint8 a[14];
		for (int i = 0; i < 7; i++) {
			a[2 * i] = static_cast<uint8>(v[i]);
			a[2 * i + 1] = static_cast<uint8>(v[i] >> 8);
		}
		logEvent("dirs16 (%d,%d)->(%d,%d): from-to16 %u, closest in %d dirs [%d,%d] %u", v[0], v[1], v[2], v[3],
		         Item::I_getDirFromTo16(a, 8), v[4], v[5], v[6], Item::I_getClosestDirectionInRange(a, 14));
		return true;
	}
	else if (!strcmp(what, "shoot")) {
		// "shoot ID|last DX DY DZ SPEED GRAVITY": usecode I_shoot (CRUSADER.EXE
		// 10a0:38d1) on that item toward a point DX/DY/DZ world units away,
		// logging the hurl speeds.
		char who[16] = {0};
		int dx = 0, dy = 0, dz = 0, speed = 0, grav = 0;
		if (sscanf(arg, "%15s %d %d %d %d %d", who, &dx, &dy, &dz, &speed, &grav) != 6)
			return false;
		const ObjId id = !strcmp(who, "last") ? g_lastSpawned : static_cast<ObjId>(atoi(who));
		Item *item = getItem(id);
		if (!item)
			return false;
		const Point3 p = item->getLocation();
		const uint16 tx = static_cast<uint16>((p.x + dx) / 2), ty = static_cast<uint16>((p.y + dy) / 2);
		MissileTracker::_cruLog = true;
		Item::cruShoot(item, tx, ty, static_cast<uint8>(p.z + dz), static_cast<uint16>(speed), static_cast<uint16>(grav));
		MissileTracker::_cruLog = false;
		return true;
	}
	else if (!strcmp(what, "turn")) {
		// "turn NPC DIR": Actor::turnTowardDir (CRUSADER.EXE 1148:009c),
		// logging the animation and the direction of every step.
		int npc = 0, dir = 0;
		if (sscanf(arg, "%d %d", &npc, &dir) != 2)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		logEvent("turn npc %d from %d (kneeling %d)", npc, static_cast<int>(a->getDir()), a->isKneeling() ? 1 : 0);
		Actor::_cruTurnLog = true;
		a->turnTowardDir(static_cast<Direction>(dir & 15));
		Actor::_cruTurnLog = false;
		return true;
	}
	else if (!strcmp(what, "firedist")) {
		// "firedist ID|last": Item::fireDistance (usecode I_fireDistance,
		// CRUSADER.EXE 1128:1755) from the Silencer to that item, facing it.
		const ObjId id = !strcmp(arg, "last") ? g_lastSpawned : static_cast<ObjId>(atoi(arg));
		const Item *t = getItem(id);
		MainActor *av = getMainActor();
		if (!t || !av)
			return false;
		const Direction dir = av->getDirToItemCentre(*t);
		const Point3 tp = t->getLocation(), ap = av->getLocation();
		logEvent("firedist to %u (dx %d dy %d) facing %d: %u", id, tp.x - ap.x, tp.y - ap.y,
		         static_cast<int>(dir), av->fireDistance(t, dir, 0, 0, 0));
		return true;
	}
	else if (!strcmp(what, "dirs")) {
		// "dirs ID|last": usecode direction intrinsics from the Silencer to an NPC:
		// getDirToItem (CRUSADER.EXE 10a0:1a74), getDirFromItem (1a3f) and
		// getDirToCoords (19e9) at the NPC's point.
		const ObjId npc = !strcmp(arg, "last") ? g_lastSpawned : static_cast<ObjId>(atoi(arg));
		const Item *t = getItem(npc);
		if (!t)
			return false;
		const uint32 ptr = UCMachine::objectToPtr(kMainActorId);
		const Point3 tp = t->getLocationAbsolute();
		const uint16 ux = static_cast<uint16>(tp.x / 2), uy = static_cast<uint16>(tp.y / 2);
		const uint8 a1[6] = {static_cast<uint8>(ptr), static_cast<uint8>(ptr >> 8), static_cast<uint8>(ptr >> 16),
		                     static_cast<uint8>(ptr >> 24), static_cast<uint8>(npc), static_cast<uint8>(npc >> 8)};
		const uint8 a2[8] = {a1[0], a1[1], a1[2], a1[3], static_cast<uint8>(ux), static_cast<uint8>(ux >> 8),
		                     static_cast<uint8>(uy), static_cast<uint8>(uy >> 8)};
		const Point3 ap = getMainActor()->getLocation();
		logEvent("dirs to npc %u (dx %d dy %d): to item %u, from item %u, to coords %u", npc, tp.x - ap.x, tp.y - ap.y,
		         Item::I_getDirToItem(a1, 6), Item::I_getDirFromItem(a1, 6), Item::I_getDirToCoords(a2, 8));
		return true;
	}
	else if (!strcmp(what, "setequip")) {
		// "setequip NPC SHAPE SLOT": usecode I_setEquip (CRUSADER.EXE
		// 10e8:27f3) with a new item of that shape; logs the NPC's active
		// weapon before and after. SHAPE 0 logs only.
		int npc = 0, slot = 0;
		unsigned shape = 0;
		if (sscanf(arg, "%d %i %d", &npc, (int *)&shape, &slot) != 3)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		const Item *before = getItem(a->getActiveWeapon());
		uint32 r = 0;
		ObjId newId = 0;
		if (shape) {
			Item *item = ItemFactory::createItem(shape, 0, 0, 0, 0, 0, 0, true);
			if (!item)
				return false;
			newId = item->getObjId();
			const uint32 ptr = UCMachine::objectToPtr(static_cast<uint16>(npc));
			const uint8 args[8] = {static_cast<uint8>(ptr), static_cast<uint8>(ptr >> 8), static_cast<uint8>(ptr >> 16),
			                       static_cast<uint8>(ptr >> 24), static_cast<uint8>(slot), static_cast<uint8>(slot >> 8),
			                       static_cast<uint8>(newId), static_cast<uint8>(newId >> 8)};
			r = Actor::I_setEquip(args, 8);
		}
		const Item *after = getItem(a->getActiveWeapon());
		logEvent("setequip npc %d shape 0x%X slot %d: %u, active weapon 0x%X -> 0x%X%s", npc, shape, slot, r,
		         before ? before->getShape() : 0, after ? after->getShape() : 0,
		         after && after->getObjId() == newId ? " (the new item)" : "");
		return true;
	}
	else if (!strcmp(what, "legalcreate")) {
		// "legalcreate SHAPE DX DY DZ": usecode I_legalCreateAtCoords
		// (CRUSADER.EXE 10a0:10db) at an offset from the Silencer; logs
		// whether it created the item.
		unsigned shape = 0;
		int dx = 0, dy = 0, dz = 0;
		if (sscanf(arg, "%i %d %d %d", (int *)&shape, &dx, &dy, &dz) != 4)
			return false;
		const Point3 a = getMainActor()->getLocation();
		const int32 x = a.x + dx, y = a.y + dy, z = a.z + dz;
		const uint16 ux = static_cast<uint16>(x / 2), uy = static_cast<uint16>(y / 2);
		// Item pointer 0: the intrinsic can't store the new id, which only
		// warns; shape, frame 0, x, y (usecode halves), z.
		const uint8 args[13] = {0, 0, 0, 0, static_cast<uint8>(shape & 0xff), static_cast<uint8>(shape >> 8), 0, 0,
		                        static_cast<uint8>(ux & 0xff), static_cast<uint8>(ux >> 8),
		                        static_cast<uint8>(uy & 0xff), static_cast<uint8>(uy >> 8), static_cast<uint8>(z)};
		logEvent("legal create shape 0x%X at %d %d %d: %u", shape, x, y, z, Item::I_legalCreateAtCoords(args, 13));
		return true;
	}
	else if (!strcmp(what, "eggs")) {
		// Log each egg within range (world units) of the Silencer and whether
		// he would be in its hatch area (EggHatcherProcess::inHatchRange,
		// CRUSADER.EXE 1090:0718) standing on the egg at heights from 49
		// below to 49 above it.
		int range = atoi(arg);
		const MainActor *av = getMainActor();
		if (!av)
			return false;
		int32 axs, ays, azs;
		av->getFootpadWorld(axs, ays, azs);
		const Point3 a = av->getLocation();
		for (uint32 id = 2; id < 0x10000; id++) {
			const Egg *egg = dynamic_cast<const Egg *>(getObject(id));
			if (!egg || egg->getParent())
				continue;
			const Point3 p = egg->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			Common::String in;
			for (int dz : { -49, -48, 48, 49 }) {
				const Point3 at(p.x, p.y, p.z + dz);
				in += Common::String::format(" %+d:%d", dz, EggHatcherProcess::inHatchRange(egg, at, axs, ays) ? 1 : 0);
			}
			logEvent("egg %u shape 0x%X at %d %d %d range %d %d in range by height%s", id, egg->getShape(), p.x, p.y, p.z,
			         egg->getXRange(), egg->getYRange(), in.c_str());
		}
		return true;
	}
	else if (!strcmp(what, "sounds")) {
		// Log the volume (0-255) and balance a sound on each live NPC within
		// range (world units) would play at, to check the DOS original's
		// distance steps (CRUSADER.EXE 1450:0000, docs/accuracy.md).
		int range = atoi(arg);
		AudioProcess *ap = AudioProcess::get_instance();
		const MainActor *av = getMainActor();
		if (!ap || !av)
			return false;
		const Point3 a = av->getLocation();
		for (uint32 id = 2; id < 256; id++) {
			const Actor *npc = getActor(id);
			if (!npc || npc->getParent())
				continue;
			const Point3 p = npc->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			int16 vol = 0;
			int8 bal = 0;
			ap->soundVolumeFor(id, vol, bal);
			logEvent("sound on %u at %d %d (dx %d dy %d) volume %d balance %d", id, p.x, p.y, p.x - a.x, p.y - a.y,
			         vol, bal);
		}
		return true;
	}
	else if (!strcmp(what, "inventory")) {
		// Log what the Silencer carries (shape, frame, quality = count for
		// ammo and items) and which weapon and item are selected, to compare
		// with the DOS original's arrays (docs/accuracy.md).
		const MainActor *av = getMainActor();
		if (!av)
			return false;
		logEvent("inventory difficulty %u weapon 0x%X item 0x%X", World::get_instance()->getGameDifficulty(), av->getActiveWeapon() ? getItem(av->getActiveWeapon())->getShape() : 0,
		         av->getActiveInvItem() ? getItem(av->getActiveInvItem())->getShape() : 0);
		for (uint32 id = 2; id < 0x10000; id++) {
			const Item *it = getItem(id);
			if (it && it->getParent() == kMainActorId)
				logEvent("carries shape 0x%X frame %u quality %u", it->getShape(), it->getFrame(), it->getQuality());
		}
		return true;
	}
	else if (!strcmp(what, "noitem")) {
		// No item selected, as before he picks one up (the HUD item box).
		MainActor *av = getMainActor();
		if (!av)
			return false;
		av->setActiveInvItem(0);
		logEvent("no item selected");
		return true;
	}
	else if (!strcmp(what, "items")) {
		// Log the items within the given range (world units) that are not
		// flat floor or walls: containers, crates, movable things.
		int range = atoi(arg);
		const Actor *av = getControlledActor();
		const Point3 a = av->getLocation();
		for (uint32 id = 2; id < 0x10000; id++) {
			const Item *it = dynamic_cast<const Item *>(getObject(id));
			if (!it || it == av || it->getParent() || dynamic_cast<const Actor *>(it))
				continue;
			const Point3 p = it->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			const ShapeInfo *si = it->getShapeInfo();
			if (!si || !si->is_solid())
				continue;
			logEvent("item %u shape 0x%X frame %u family %u footpad %d %d %d at %d %d %d screen %+d %+d%s%s", id, it->getShape(),
			         it->getFrame(), si->_family, si->_x, si->_y, si->_z, p.x, p.y, p.z, (p.x - a.x - p.y + a.y) / 4,
			         (p.x - a.x + p.y - a.y) / 8 - (p.z - a.z), si->is_solid() ? " solid" : "",
			         dynamic_cast<const Container *>(it) ? " container" : "");
		}
		return true;
	}
	else if (!strcmp(what, "spawnin")) {
		// "spawnin SHAPE FRAME QUALITY": an item put inside the container the
		// last "spawn" made (a keycard in a body).
		unsigned shape = 0, frame = 0, quality = 0;
		if (sscanf(arg, "%i %u %u", (int *)&shape, &frame, &quality) != 3)
			return false;
		Container *c = dynamic_cast<Container *>(getObject(g_lastSpawned));
		Item *item = c ? ItemFactory::createItem(shape, frame, quality, 0, 0, 0, 0, true) : nullptr;
		if (!item)
			return false;
		item->moveToContainer(c);
		return true;
	}
	else if (!strcmp(what, "sprite")) {
		// "sprite SHAPE FIRST LAST DELAY": an effect sprite at the Silencer,
		// as I_createSprite makes it. "sprite log": the tick and the frame on
		// show (or gone), to compare sprite timing with the original.
		static ProcId spritePid = 0;
		static ObjId spriteItem = 0;
		if (!strcmp(arg, "log")) {
			const Item *it = dynamic_cast<const Item *>(getObject(spriteItem));
			const bool alive = Kernel::get_instance()->getProcess(spritePid) != nullptr;
			if (it && alive)
				logEvent("sprite frame %u tick %u", it->getFrame(), Kernel::get_instance()->getTickNum());
			else
				logEvent("sprite gone tick %u", Kernel::get_instance()->getTickNum());
			return true;
		}
		int shape = 0, first = 0, last = 0, delay = 0;
		if (sscanf(arg, "%i %d %d %d", &shape, &first, &last, &delay) != 4)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		SpriteProcess *sp = new SpriteProcess(shape, first, last, 1, delay, p.x, p.y, p.z);
		spritePid = Kernel::get_instance()->addProcess(sp);
		spriteItem = sp->getItemNum();
		return true;
	}
	else if (!strcmp(what, "snap")) {
		// "snap log": the camera snap egg the snap process picked, and for
		// the last spawned item (a snap egg, shape 0x4FE) its range as the
		// DOS original measures it (1058:0137) and whether the Silencer is in it.
		SnapProcess *snap = SnapProcess::get_instance();
		if (!snap)
			return false;
		const Item *egg = dynamic_cast<const Item *>(getObject(g_lastSpawned));
		const Actor *av = getControlledActor();
		if (egg && av) {
			const Common::Rect32 r = SnapProcess::cruSnapEggRange(egg);
			const Point3 e = egg->getLocation();
			const Point3 p = av->getLocation();
			logEvent("snap egg at %+d %+d range x %+d..%+d y %+d..%+d in %d", e.x - p.x, e.y - p.y,
			         r.left - p.x, r.right - p.x, r.top - p.y, r.bottom - p.y,
			         SnapProcess::cruInSnapRange(r, egg->getZ(), av) ? 1 : 0);
		}
		logEvent("snap current %s", snap->getCurrentSnapEgg() && snap->getCurrentSnapEgg() == g_lastSpawned ? "spawned egg" : (snap->getCurrentSnapEgg() ? "other egg" : "none"));
		return true;
	}
	else if (!strcmp(what, "item")) {
		// Log one item by id: where it is and whether it is falling.
		// "item last": the item the last "spawn" made.
		const ObjId want = !strcmp(arg, "last") ? g_lastSpawned : (ObjId)atoi(arg);
		const Item *it = dynamic_cast<const Item *>(getObject(want));
		if (!it) {
			logEvent("item %s: gone", arg);
			return true;
		}
		const Point3 p = it->getLocation();
		logEvent("item %u shape 0x%X at %d %d %d gravity %u", it->getObjId(), it->getShape(), p.x, p.y, p.z, it->getGravityPID());
		return true;
	}
	else if (!strcmp(what, "switchmap")) {
		// "switchmap N": usecode I_switchMap (intrinsic 0CB, CRUSADER.EXE
		// 1020:0861), the mission change to map N, egg 0x1e.
		const unsigned map = atoi(arg);
		const uint8 args[2] = {static_cast<uint8>(map & 0xff), static_cast<uint8>(map >> 8)};
		MainActor::I_switchMap(args, 2);
		logEvent("switchmap %u", map);
		return true;
	}
	else if (!strcmp(what, "npcs")) {
		// Every NPC record 1..255 that exists: map, place, alive or dead.
		const MainActor *av = getMainActor();
		logEvent("npcs on map %u", av ? av->getMapNum() : 0);
		int n = 0;
		for (uint16 id = 1; id < 256; id++) {
			const Actor *ac = getActor(id);
			if (!ac)
				continue;
			n++;
			const Point3 p = ac->getLocation();
			logEvent("npc %u shape 0x%X map %u at %d %d %d %s hp %d", id, ac->getShape(), ac->getMapNum(), p.x, p.y, p.z,
			         ac->isDead() ? "dead" : "alive", ac->getHP());
		}
		logEvent("npcs: %d", n);
		return true;
	}
	else if (!strcmp(what, "actors")) {
		// Log the actors (NPCs, alive or dead) within the given range: where
		// they are, whether something holds them up, and their gravity.
		int range = atoi(arg);
		const Actor *av = getControlledActor();
		const Point3 a = av->getLocation();
		CurrentMap *cm = World::get_instance()->getCurrentMap();
		logEvent("actors from %d %d %d", a.x, a.y, a.z);
		for (uint32 id = 2; id < 0x10000; id++) {
			const Item *it = dynamic_cast<const Item *>(getObject(id));
			if (!it || it == av || it->getParent())
				continue;
			const Actor *ac = dynamic_cast<const Actor *>(it);
			if (!ac) {
				// Bodies left by dead NPCs are items (containers), not actors.
				const Point3 q = it->getLocation();
				if (dynamic_cast<const Container *>(it) && ABS(q.x - a.x) <= range && ABS(q.y - a.y) <= range) {
					Box box = it->getWorldBox();
					Box empty;
					PositionInfo info = cm->getPositionInfo(box, empty, it->getShapeInfo()->_flags, id);
					const ShapeInfo *csi = it->getShapeInfo();
					logEvent("container %u shape 0x%X frame %u at %d %d %d gravity %u %s family %u solid %d fixed %d footpad %d %d %d",
					         id, it->getShape(), it->getFrame(), q.x, q.y, q.z, it->getGravityPID(),
					         info.supported ? "supported" : "unsupported", csi->_family, csi->is_solid(), csi->is_fixed(),
					         csi->_x, csi->_y, csi->_z);
				}
				continue;
			}
			const Point3 p = ac->getLocation();
			if (ABS(p.x - a.x) > range || ABS(p.y - a.y) > range)
				continue;
			Box box = ac->getWorldBox();
			Box empty;
			PositionInfo info = cm->getPositionInfo(box, empty, ac->getShapeInfo()->_flags, id);
			logEvent("actor %u shape 0x%X at %d %d %d %s anim %u gravity %u %s", id, ac->getShape(), p.x, p.y, p.z,
			         ac->isDead() ? "dead" : "alive", (unsigned)ac->getLastAnim(), ac->getGravityPID(),
			         info.supported ? "supported" : "unsupported");
		}
		return true;
	}
	else if (!strcmp(what, "room") || !strcmp(what, "roomstate")) {
		// "room X Y Z" flips the room with floor at world X Y Z between shown
		// and hidden on the maps, as Ctrl+A does over it; "roomstate X Y Z"
		// logs whether it is reachable and shown.
		int x = 0, y = 0, z = 0;
		if (sscanf(arg, "%d %d %d", &x, &y, &z) != 3)
			return false;
		if (!strcmp(what, "room"))
			return roomsToggleAt(x, y, z);
		roomsLogState(x, y, z);
		return true;
	}
	else if (!strcmp(what, "roof")) {
		// The roof the map is cut at (everything at or above its height is
		// left out of the drawing), or "none". Same call as GameMapGump.
		CameraProcess *cam = CameraProcess::GetCameraProcess();
		const Item *roof = cam ? getItem(cam->findRoof(256)) : nullptr;
		if (roof) {
			const Box b = roof->getWorldBox();
			logEvent("roof item %u shape 0x%X frame %u box %d %d %d size %d %d %d", roof->getObjId(), roof->getShape(),
			         roof->getFrame(), b._x, b._y, b._z, b._xd, b._yd, b._zd);
		} else {
			logEvent("roof none");
		}
		return true;
	}
	else if (!strcmp(what, "minimap")) {
		// The height the minimap was last drawn for.
		logEvent("minimap floor %d", minimapDrawnZ());
		return true;
	}
	else if (!strcmp(what, "nextitem")) {
		// "nextitem log|next": the next inventory item (CRUSADER.EXE 13e8:0dc0,
		// slot order 11-24) and the original's slots 11-25; "log" only logs.
		MainActor *av = getMainActor();
		if (!av)
			return false;
		if (!strcmp(arg, "next"))
			av->nextInvItem();
		const Item *cur = getItem(av->getActiveInvItem());
		Common::String slots;
		for (int s = 11; s <= 25; s++)
			for (uint32 id = 2; id < 0x10000; id++) {
				const Item *it = getItem(id);
				if (it && it->getParent() == kMainActorId && av->cruInvSlotOf(id) == s) {
					slots += Common::String::format(" %d:0x%X/%u", s, it->getShape(), it->getShapeInfo()->_family);
					break;
				}
			}
		logEvent("nextitem %s active slot %d shape 0x%X slots%s", arg, av->cruActiveInvSlot(),
		         cur ? cur->getShape() : 0, slots.c_str());
		return true;
	}
	else if (!strcmp(what, "nextweapon")) {
		// "nextweapon log|switch": the next weapon (W key, CRUSADER.EXE
		// 13e8:0c72) and the pose it leaves; "log" only logs.
		MainActor *av = getMainActor();
		if (!av)
			return false;
		if (!strcmp(arg, "switch"))
			av->nextWeapon();
		const Item *wpn = getItem(av->getActiveWeapon());
		if (!strcmp(arg, "slots") || !strcmp(arg, "next") || !strcmp(arg, "drop")) {
			// "nextweapon slots|next|drop": the original's weapon slots 1-5
			// (next switches first, drop drops the active weapon first).
			if (!strcmp(arg, "next") || !strcmp(arg, "drop")) {
				if (!strcmp(arg, "next"))
					av->nextWeapon();
				else
					av->dropWeapon();
				wpn = getItem(av->getActiveWeapon());
			}
			Common::String slots;
			for (int s = 1; s <= 5; s++)
				for (uint32 id = 2; id < 0x10000; id++) {
					const Item *it = getItem(id);
					if (it && it->getParent() == kMainActorId && av->cruWeaponSlotOf(id) == s) {
						slots += Common::String::format(" %d:0x%X", s, it->getShape());
						break;
					}
				}
			logEvent("nextweapon %s active slot %d weapon 0x%X slots%s", arg, av->cruWeaponSlotOf(av->getActiveWeapon()),
			         wpn ? wpn->getShape() : 0, slots.c_str());
			return true;
		}
		logEvent("nextweapon %s weapon 0x%X raw anim %u frame %u busy %d", arg, wpn ? wpn->getShape() : 0,
		         AnimDat::getActionNumberForSequence(av->getLastAnim(), av), av->getFrame(), av->isBusy() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "where")) {
		// The Silencer's position, direction, animation, falling process,
		// footing and the processes working on him.
		const Actor *av = getControlledActor();
		const Point3 p = av->getLocation();
		Common::String procs;
		for (const Process *proc : Kernel::get_instance()->getProcesses())
			if (proc->getItemNum() == av->getObjId() && !proc->is_terminated())
				procs += Common::String::format(" %s%s", proc->GetClassType()._className,
				                                proc->is_suspended() ? "(waiting)" : "");
		const Box box = av->getWorldBox();
		const PositionInfo info = World::get_instance()->getCurrentMap()->getPositionInfo(
			box, box, av->getShapeInfo()->_flags, av->getObjId());
		Common::String pos = info.supported ? "supported" : "unsupported";
		if (info.land)
			pos += Common::String::format(" land 0x%X", info.land->getShape());
		logEvent("where %d %d %d dir %d anim %d gravity %u %s procs%s", p.x, p.y, p.z, (int)av->getDir(),
		         (int)av->getLastAnim(), av->getGravityPID(), pos.c_str(), procs.c_str());
		return true;
	}
	else if (!strcmp(what, "hurl") || !strcmp(what, "find")) {
		// "hurl SHAPE XS YS ZS GRAVITY" throws the nearest item of that shape
		// (within 4096 world units) as the usecode hurl intrinsic does; "find
		// SHAPE" logs where the nearest one is (one in flight first) and
		// whether it is still flying.
		unsigned shape = 0;
		int xs = 0, ys = 0, zs = 0, grav = 0;
		const bool hurl = !strcmp(what, "hurl");
		if (sscanf(arg, "%i %d %d %d %d", (int *)&shape, &xs, &ys, &zs, &grav) != (hurl ? 5 : 1))
			return false;
		const Point3 a = getControlledActor()->getLocation();
		Item *best = nullptr;
		int bestDist = 4097;
		for (uint32 id = 2; id < 0x10000; id++) {
			Item *it = dynamic_cast<Item *>(getObject(id));
			if (!it || it->getShape() != shape || it->getParent() || it->hasFlags(Item::FLG_BROKEN))
				continue;
			const Point3 p = it->getLocation();
			int d = MAX(ABS(p.x - a.x), ABS(p.y - a.y));
			if (!hurl && it->getGravityPID())
				d -= 8192; // find: one in flight first
			if (d < bestDist) {
				best = it;
				bestDist = d;
			}
		}
		if (!best)
			return false;
		if (hurl) {
			best->hurl(xs, ys, zs, grav);
			GravityProcess *gp = dynamic_cast<GravityProcess *>(Kernel::get_instance()->getProcess(best->getGravityPID()));
			if (gp)
				logEvent("hurl 0x%X: %u gravity %d", shape, best->getObjId(), gp->getGravity());
		} else {
			const Point3 p = best->getLocation();
			logEvent("find 0x%X: %u at %+d %+d %d%s", shape, best->getObjId(), p.x - a.x, p.y - a.y, p.z,
			         best->getGravityPID() ? " flying" : "");
		}
		return true;
	}
	else if (!strcmp(what, "weapon")) {
		// "weapon SHAPE": the weapon in the Silencer's hands becomes that
		// weapon, loaded with 200 rounds, and his energy is filled (fire rate tests).
		unsigned shape = 0;
		if (sscanf(arg, "%i", (int *)&shape) != 1)
			return false;
		Actor *av = getControlledActor();
		Item *wpn = av ? getItem(av->getActiveWeapon()) : nullptr;
		if (!wpn)
			return false;
		wpn->setShape(shape);
		wpn->setQuality(200);
		av->setMana(av->getMaxMana());
		return true;
	}
	else if (!strcmp(what, "give")) {
		// "give SHAPE COUNT": that many of an item picked up straight into
		// the Silencer's inventory, one at a time as the game adds pickups.
		unsigned shape = 0, count = 0;
		if (sscanf(arg, "%i %u", (int *)&shape, &count) != 2)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		for (unsigned i = 0; i < count; i++) {
			Item *item = ItemFactory::createItem(shape, 0, 1, 0, 0, 0, 0, true);
			if (!item)
				return false;
			if (!av->addItemCru(item, false)) {
				logEvent("give 0x%X refused", shape);
				item->destroy();
			}
		}
		return true;
	}
	else if (!strcmp(what, "detonate")) {
		// "detonate": the Silencer's detonate key (B in the original):
		// every DETPAC (0x55F) in range goes off.
		MainActor *av = getMainActor();
		if (!av)
			return false;
		av->detonateBomb();
		return true;
	}
	else if (!strcmp(what, "slots")) {
		// "slots log": inventory items by original slot kind (weapons,
		// ammo, everything else) and whether one more of SHAPE would fit.
		MainActor *av = getMainActor();
		if (!av)
			return false;
		int n[3] = {0, 0, 0};
		static const uint16 kFamilies[4] = { ShapeInfo::SF_CRUWEAPON, ShapeInfo::SF_CRUAMMO, ShapeInfo::SF_CRUBOMB, ShapeInfo::SF_CRUINVITEM };
		for (int k = 0; k < 4; k++) {
			Common::Array<Item *> items;
			av->getItemsWithShapeFamily(items, kFamilies[k], false);
			n[k < 2 ? k : 2] += items.size();
		}
		if (av->getFirstItemWithShape(0x4ed, false))
			n[2]++;
		logEvent("slots weapons %d ammo %d other %d", n[0], n[1], n[2]);
		return true;
	}
	else if (!strcmp(what, "keycard")) {
		// "keycard FRAME BIT": a keycard (shape 0x111) of that colour and
		// door bit picked up straight into the Silencer's inventory.
		unsigned frame = 0, bit = 0;
		if (sscanf(arg, "%u %u", &frame, &bit) != 2)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		Item *item = ItemFactory::createItem(0x111, frame, bit, 0, 0, 0, 0, true);
		if (!item)
			return false;
		if (!av->addItemCru(item, false))
			item->destroy();
		return true;
	}
	else if (!strcmp(what, "hp")) {
		// "hp N": set the Silencer's hit points (the shield can't take it).
		Actor *a = getControlledActor();
		if (!a)
			return false;
		a->setHP(atoi(arg));
		return true;
	}
	else if (!strcmp(what, "charger")) {
		// "charger battery|heal|stop|log": start the energy charger or the
		// healer process (CRUSADER.EXE 1128:1f1a / 1128:1d70), kill it
		// (type 0x254), or log the Silencer's stasis, hp and energy.
		Kernel *kernel = Kernel::get_instance();
		MainActor *av = getMainActor();
		if (!av)
			return false;
		if (!strcmp(arg, "battery"))
			kernel->addProcess(new BatteryChargerProcess());
		else if (!strcmp(arg, "heal"))
			kernel->addProcess(new CruHealerProcess());
		else if (!strcmp(arg, "stop"))
			kernel->killProcesses(av->getObjId(), 0x254, true);
		else if (!strcmp(arg, "log"))
			logEvent("charger: stasis %d hp %d energy %d", Ultima8Engine::get_instance()->isAvatarInStasis() ? 1 : 0,
			         av->getHP(), av->getMana());
		else
			return false;
		return true;
	}
	else if (!strcmp(what, "maxhp")) {
		// "maxhp NPC": log Actor::getMaxHP (CRUSADER.EXE 10e8:336d).
		Actor *a = getActor(static_cast<ObjId>(atoi(arg)));
		if (!a)
			return false;
		logEvent("maxhp npc %d shape 0x%X: %d", atoi(arg), a->getShape(), a->getMaxHP());
		return true;
	}
	else if (!strcmp(what, "pathfinder")) {
		// "pathfinder log": log the pathfinder's kills of older pathfinders
		// and its end pose (CruPathfinderProcess, CRUSADER.EXE 1110).
		// "pathfinder NPC DX DY": start a pathfinder (12 steps, stop 0x40,
		// turn at end, as the attack tactics do) to a point DX/DY from the NPC.
		if (!strncmp(arg, "log", 3)) {
			CruPathfinderProcess::_logStarts = true;
			Actor::_cruTurnLog = true; // and its turns
			return true;
		}
		int npc = 0, dx = 0, dy = 0;
		if (sscanf(arg, "%d %d %d", &npc, &dx, &dy) != 3)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		const Point3 p = a->getLocation();
		const ProcId pid = Kernel::get_instance()->addProcess(new CruPathfinderProcess(a, Point3(p.x + dx, p.y + dy, p.z), 12, 0x80, true));
		logEvent("pathfinder npc %d to %d %d: pid %s, in combat %d, ready %d", npc, p.x + dx, p.y + dy, pid ? "made" : "none",
		         a->isInCombat() ? 1 : 0, a->hasActorFlags(Actor::ACT_WEAPONREADY) ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "incombat")) {
		// "incombat NPC 0|1": set or clear the NPC's in-combat flag directly.
		int npc = 0, on = 0;
		if (sscanf(arg, "%d %d", &npc, &on) != 2)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		if (on)
			a->setActorFlag(Actor::ACT_INCOMBAT);
		else
			a->clearActorFlag(Actor::ACT_INCOMBAT);
		logEvent("incombat npc %d: %d", npc, a->isInCombat() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "control")) {
		// "control NPC": make NPC the controlled one (World::setControlledNPCNum,
		// CRUSADER.EXE 1130:2c09) and log it and its in-combat flag.
		World *w = World::get_instance();
		const int npc = atoi(arg);
		if (!w || !getActor(static_cast<ObjId>(npc)))
			return false;
		w->setControlledNPCNum(static_cast<uint16>(npc));
		const Actor *a = getActor(static_cast<ObjId>(npc));
		logEvent("control npc %d: controlled %u incombat %d", npc, w->getControlledNPCNum(), a->isInCombat() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "use")) {
		// "use NPC": would I_use run the use event (CRUSADER.EXE 10a0:2667)?
		Actor *a = getActor(static_cast<ObjId>(atoi(arg)));
		if (!a)
			return false;
		logEvent("use npc %d: incombat %d dead %d allowed %d", atoi(arg), a->isInCombat() ? 1 : 0,
		         a->isDead() ? 1 : 0, a->cruUseAllowed() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "stand")) {
		// "stand log": log when a standing NPC's stand process (CRUSADER.EXE
		// 1100:02ed) sees the Silencer and switches activity.
		GuardProcess::_cruStandLog = true;
		return true;
	}
	else if (!strcmp(what, "loiter")) {
		// "loiter log": log each loiter target NPCs pick (LoiterProcess,
		// CRUSADER.EXE 1100:0bfa).
		LoiterProcess::_cruLog = true;
		return true;
	}
	else if (!strcmp(what, "voices")) {
		// "voices BUSYMASK AMBIENT N": the sound effect voice pick (CRUSADER.EXE
		// 12e8:0367) for N new sounds, starting with the voices in BUSYMASK
		// (bit v = voice v, 0-7 effects, 8-11 looping) playing; logs each pick.
		unsigned mask = 0, ambient = 0, n = 0;
		if (sscanf(arg, "%i %u %u", (int *)&mask, &ambient, &n) != 3)
			return false;
		bool busy[AudioMixer::kCruVoices];
		for (int v = 0; v < AudioMixer::kCruVoices; v++)
			busy[v] = (mask >> v) & 1;
		int nextNormal = 0, nextAmbient = AudioMixer::kCruNormalVoices;
		Common::String picks;
		for (unsigned i = 0; i < n; i++) {
			const int v = AudioMixer::cruPickChannel(busy, ambient != 0, nextNormal, nextAmbient);
			busy[v] = true;
			picks += Common::String::format(" %d", v);
		}
		logEvent("voices busy 0x%X %s:%s", mask, ambient ? "looping" : "effects", picks.c_str());
		return true;
	}
	else if (!strcmp(what, "tpegg")) {
		// "tpegg EGG STASIS": usecode I_teleportToEgg (CRUSADER.EXE 1090:04ce)
		// on the current map with that put_in_stasis argument; logs the
		// stasis state right after the call (the teleport runs next tick).
		unsigned egg = 0, stasis = 0;
		if (sscanf(arg, "%u %u", &egg, &stasis) != 2)
			return false;
		MainActor *av = getMainActor();
		if (!av)
			return false;
		const uint16 map = av->getMapNum();
		const uint8 args[6] = {static_cast<uint8>(map & 0xff), static_cast<uint8>(map >> 8),
		                       static_cast<uint8>(egg & 0xff), static_cast<uint8>(egg >> 8),
		                       static_cast<uint8>(stasis), 0};
		MainActor::I_teleportToEgg(args, 6);
		logEvent("tpegg: stasis %d, silencer anims %d", Ultima8Engine::get_instance()->isAvatarInStasis() ? 1 : 0,
		         av->isBusy() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "stasis")) {
		// "stasis 0|1": the stasis setter (CRUSADER.EXE 10e8:3696);
		// "stasis log" only logs the state.
		if (strncmp(arg, "log", 3) != 0)
			Ultima8Engine::get_instance()->setAvatarInStasis(atoi(arg) != 0);
		const Actor *av = getActor(kMainActorId);
		logEvent("stasis %d: silencer incombat %d", Ultima8Engine::get_instance()->isAvatarInStasis() ? 1 : 0,
		         av && av->isInCombat() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "pop")) {
		// "pop end|container TARGET SHAPE NPCNUM QUALITY": put a new item in
		// the ethereal void and pop it with usecode I_popToEnd (CRUSADER.EXE
		// 10a8:2533) or I_popToContainer (10a8:2369). TARGET is an id, "last"
		// (last spawned) or "egg" (the spawner "destroycontents" last used).
		char mode[16] = {}, target[16] = {};
		unsigned shape = 0, npcnum = 0, quality = 0;
		if (sscanf(arg, "%15s %15s %i %u %u", mode, target, (int *)&shape, &npcnum, &quality) != 5)
			return false;
		const ObjId tid = !strcmp(target, "last") ? g_lastSpawned
		                  : !strcmp(target, "egg") ? g_lastEgg : static_cast<ObjId>(atoi(target));
		Item *t = getItem(tid);
		Item *item = ItemFactory::createItem(shape, 0, quality, 0, npcnum, 0, 0, true);
		if (!t || !item)
			return false;
		item->moveToEtherealVoid();
		uint8 args[6] = {0, 0, 0, 0, static_cast<uint8>(tid & 0xff), static_cast<uint8>(tid >> 8)};
		if (!strcmp(mode, "end"))
			Item::I_popToEnd(args, 6);
		else
			Item::I_popToContainer(args, 6);
		const Point3 p = item->getLocation();
		const Point3 tp = t->getLocation();
		const MonsterEgg *egg = dynamic_cast<const MonsterEgg *>(t);
		logEvent("pop %s to %u (shape 0x%X family %u): item %s%s, at target %d%s", mode, tid, t->getShape(), t->getFamily(),
		         item->getParent() == tid ? "inside" : (item->getParent() ? "in another" : "in the world"),
		         (item->getFlags() & Item::FLG_ETHEREAL) ? " (still ethereal)" : "",
		         p.x == tp.x && p.y == tp.y && p.z == tp.z ? 1 : 0,
		         egg ? (egg->hasCruSpawnData() ? ", spawn data set" : ", no spawn data") : "");
		return true;
	}
	else if (!strcmp(what, "animblock")) {
		// "animblock log": log NPC unstoppable animations that got blocked
		// and play on in place (CRUSADER.EXE 1150:1906 +0x3b).
		if (strcmp(arg, "log"))
			return false;
		ActorAnimProcess::_cruNoMoveLog = true;
		logEvent("animblock log on");
		return true;
	}
	else if (!strcmp(what, "sidestep")) {
		// "sidestep log": log the side tries of a blocked Silencer step
		// (CRUSADER.EXE 1150:016f).
		if (strcmp(arg, "log"))
			return false;
		CruAvatarMoverProcess::_cruSideLog = true;
		logEvent("sidestep log on");
		return true;
	}
	else if (!strcmp(what, "overlaybox")) {
		// "overlaybox log": log the Silencer's screen box when his weapon
		// overlay widens it (CRUSADER.EXE 1198:095d).
		if (strcmp(arg, "log"))
			return false;
		ItemSorter::_cruOverlayBoxLog = true;
		logEvent("overlaybox log on");
		return true;
	}
	else if (!strcmp(what, "ledgestop")) {
		// "ledgestop log": log where the Silencer's walk or run stops at a ledge.
		if (strcmp(arg, "log"))
			return false;
		AnimationTracker::_cruLedgeLog = true;
		logEvent("ledgestop log on");
		return true;
	}
	else if (!strcmp(what, "rollsearch")) {
		// "rollsearch log": log the original's search for room before a roll.
		if (strcmp(arg, "log"))
			return false;
		ActorAnimProcess::_cruRollLog = true;
		logEvent("rollsearch log on");
		return true;
	}
	else if (!strcmp(what, "heightnudge")) {
		// "heightnudge log": log the in-combat height nudge of actions with
		// raw flag 0x80 (CRUSADER.EXE 1150:1906, shape 0x33C).
		if (strcmp(arg, "log"))
			return false;
		AnimationTracker::_cruHeightLog = true;
		logEvent("heightnudge log on");
		return true;
	}
	else if (!strcmp(what, "createactor")) {
		// "createactor SHAPE [DX DY DZ]": usecode createActor (CRUSADER.EXE
		// 10e8:25b1); logs the new NPC's hit points and active weapon. With
		// an offset, it is also put there from the Silencer ("item last").
		unsigned shape = 0;
		int dx = 0, dy = 0, dz = 0;
		const int nargs = sscanf(arg, "%i %d %d %d", &shape, &dx, &dy, &dz);
		if (nargs != 1 && nargs != 4)
			return false;
		uint8 args[8] = {0, 0, 0, 0, static_cast<uint8>(shape), static_cast<uint8>(shape >> 8), 0, 0};
		const ObjId id = static_cast<ObjId>(Actor::I_createActor(args, sizeof(args)));
		const Actor *npc = getActor(id);
		if (!npc) {
			logEvent("createactor shape 0x%X failed", shape);
			return true;
		}
		if (nargs == 4) {
			const Point3 p = getControlledActor()->getLocation();
			getActor(id)->move(p.x + dx, p.y + dy, p.z + dz);
			g_lastSpawned = id;
		}
		const Item *weapon = getItem(npc->getActiveWeapon());
		logEvent("createactor shape 0x%X hp %d weapon 0x%X", shape, npc->getHP(), weapon ? weapon->getShape() : 0);
		return true;
	}
	else if (!strcmp(what, "strongerweapon")) {
		// "strongerweapon SHAPE N": N picks of the hardest-difficulty spawn
		// weapon type for an NPC shape (CRUSADER.EXE 10a0:3b10), as counts.
		unsigned shape = 0;
		int n = 0;
		if (sscanf(arg, "%i %d", &shape, &n) != 2 || n < 1)
			return false;
		int counts[16] = {};
		for (int i = 0; i < n; i++)
			counts[NPCDat::randomlyGetStrongerWeaponTypes(shape) & 15]++;
		for (int t = 0; t < 16; t++)
			if (counts[t])
				logEvent("strongerweapon shape 0x%X type %d count %d", shape, t, counts[t]);
		return true;
	}
	else if (!strcmp(what, "doanim")) {
		// "doanim NPC ANIM PRIORITY KILL": usecode doAnim (CRUSADER.EXE
		// 10e8:0252) in the NPC's own direction; logs the process it started
		// (0 = refused) and how many animations the NPC then runs.
		int npc = 0, anim = 0, prio = 0, kill = 0;
		if (sscanf(arg, "%d %i %d %d", &npc, &anim, &prio, &kill) != 4)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		if (!a)
			return false;
		const uint32 ptr = UCMachine::objectToPtr(a->getObjId());
		const uint16 dir = static_cast<uint16>(Direction_ToUsecodeDir(a->getDir()));
		uint8 args[12] = {static_cast<uint8>(ptr), static_cast<uint8>(ptr >> 8),
		                  static_cast<uint8>(ptr >> 16), static_cast<uint8>(ptr >> 24),
		                  static_cast<uint8>(anim), static_cast<uint8>(anim >> 8),
		                  static_cast<uint8>(dir), static_cast<uint8>(dir >> 8),
		                  static_cast<uint8>(prio), static_cast<uint8>(prio >> 8),
		                  static_cast<uint8>(kill), static_cast<uint8>(kill >> 8)};
		const uint32 pid = Actor::I_doAnim(args, sizeof(args));
		logEvent("doanim npc %d anim 0x%X priority %d kill %d: %s, %u running", npc, anim, prio, kill,
		         pid ? "started" : "refused",
		         Kernel::get_instance()->getNumProcesses(a->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE));
		return true;
	}
	else if (!strcmp(what, "attackpath")) {
		// "attackpath NPC": the attack process walks to its target as its
		// tactics do (AttackProcess::pathfindToItemInNPCData, CRUSADER.EXE
		// 1108:141b), the pathfinder is ended at once, and the attack process
		// is logged as waiting or not. "attackpath NPC state" logs it again.
		int npc = 0;
		char mode[16] = "";
		if (sscanf(arg, "%d %15s", &npc, mode) < 1)
			return false;
		Actor *a = getActor(static_cast<ObjId>(npc));
		AttackProcess *ap = a ? a->getAttackProcess() : nullptr;
		if (!ap)
			return false;
		if (!strcmp(mode, "tactic")) {
			// "attackpath NPC tactic": tactic opcode 0x8E (1108:09a1), the
			// pathfinder after the target itself; left running.
			ap->pathfindToTargetTactic();
		} else if (strcmp(mode, "state")) {
			ap->pathfindForScript();
			Kernel::get_instance()->killProcesses(a->getObjId(), PathfinderProcess::PATHFINDER_PROC_TYPE, true);
		}
		logEvent("attackpath npc %d tick %u: attack process %s", npc, Kernel::get_instance()->getTickNum(),
		         ap->is_suspended() ? "waiting" : "running");
		return true;
	}
	else if (!strcmp(what, "crosshair")) {
		// "crosshair log": the combat crosshair relative to the Silencer's
		// footprint middle (CRUSADER.EXE 1130:0708: centre + 400 along the aim).
		CrosshairProcess *chp = CrosshairProcess::get_instance();
		const Item *ch = chp ? getItem(chp->getItemNum()) : nullptr;
		Actor *a = getControlledActor();
		if (!a)
			return false;
		if (!ch) {
			logEvent("crosshair none");
			return true;
		}
		int32 fx, fy, fz;
		a->getFootpadWorld(fx, fy, fz);
		const Point3 p = a->getLocation(), c = ch->getLocation();
		logEvent("crosshair dir %d from middle %d %d z %d", static_cast<int>(a->getDir()),
		         c.x - (p.x - fx / 2), c.y - (p.y - fy / 2), c.z - p.z);
		return true;
	}
	else if (!strcmp(what, "camfollow")) {
		// "camfollow log": log the classic camera's follow jumps
		// (Item::cruCameraFollow, CRUSADER.EXE 10a8:1df5).
		Item::s_logCameraFollow = true;
		return true;
	}
	else if (!strcmp(what, "keyheld")) {
		// "keyheld log": the usecode key check I_moveKeyDownRecently
		// (CRUSADER.EXE 10a0:433a = a key held now) and how many are held.
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		logEvent("keyheld %u (held %u)", engine->moveKeyDownRecently() ? 1u : 0u, Templar::heldInputCount());
		return true;
	}
	else if (!strcmp(what, "besttarget")) {
		// "besttarget DIR [8]": the auto-aim pick from the Silencer facing
		// DIR (0-15; 8 = eight-direction mode), CRUSADER.EXE 1120:0158.
		int dir = 0, mode = 16;
		if (sscanf(arg, "%d %d", &dir, &mode) < 1 || dir < 0 || dir > 15)
			return false;
		const Actor *av = getControlledActor();
		if (!av)
			return false;
		const Point3 p = av->getLocation();
		const Item *it = World::get_instance()->getCurrentMap()->findBestTargetItem(p.x, p.y, p.z,
			static_cast<Direction>(dir), mode == 8 ? dirmode_8dirs : dirmode_16dirs);
		if (it)
			logEvent("besttarget dir %d %d: %u shape 0x%X", dir, mode, it->getObjId(), it->getShape());
		else
			logEvent("besttarget dir %d %d: none", dir, mode);
		return true;
	}
	else if (!strcmp(what, "targetlist")) {
		// "targetlist ID|last": whether an object number is in the auto-aim
		// target list (CRUSADER.EXE 1120:00fe removes from it; Item::destroy).
		const ObjId id = !strcmp(arg, "last") ? g_lastSpawned : static_cast<ObjId>(atoi(arg));
		const Item *it = dynamic_cast<const Item *>(getObject(id));
		const ShapeInfo *si = it ? it->getShapeInfo() : nullptr;
		logEvent("targetlist %u %s item %s targetable %d", id,
		         World::get_instance()->getCurrentMap()->isTargetItem(id) ? "in" : "out",
		         it ? "yes" : "gone", si && si->is_targetable() ? 1 : 0);
		return true;
	}
	else if (!strcmp(what, "destroy")) {
		// "destroy ID|last": usecode I_destroy (CRUSADER.EXE 10a0:1365) on an item.
		const ObjId id = !strcmp(arg, "last") ? g_lastSpawned : static_cast<ObjId>(atoi(arg));
		Item *it = dynamic_cast<Item *>(getObject(id));
		if (!it)
			return false;
		const Point3 p = it->getLocation();
		int32 dx, dy, dz;
		it->getFootpadWorld(dx, dy, dz);
		logEvent("destroy %u shape 0x%X at %d %d %d size %d %d %d", id, it->getShape(), p.x, p.y, p.z, dx, dy, dz);
		uint8 args[4];
		const uint32 ptr = UCMachine::objectToPtr(id);
		for (int i = 0; i < 4; i++)
			args[i] = static_cast<uint8>(ptr >> (8 * i));
		Item::I_destroy(args, sizeof(args));
		return true;
	}
	else if (!strcmp(what, "destroycontents")) {
		// "destroycontents ID|last|egg": usecode I_destroyContents (CRUSADER.EXE
		// 10a0:14af, families 6 and 7 only) on an item or NPC.
		// "spawner" picks the nearest family 7 spawner that has not hatched yet.
		ObjId id = !strcmp(arg, "last") ? g_lastSpawned : !strcmp(arg, "egg") ? g_lastEgg : static_cast<ObjId>(atoi(arg));
		if (!strcmp(arg, "spawner")) {
			const Point3 a = getControlledActor()->getLocation();
			int best = 0x7fffffff;
			id = 0;
			for (uint32 i = 256; i < 0x10000; i++) {
				const MonsterEgg *e = dynamic_cast<const MonsterEgg *>(getObject(i));
				if (!e || !e->hasCruSpawnData() || e->getFrame() != 0)
					continue;
				const Point3 p = e->getLocation();
				const int d = MAX(ABS(p.x - a.x), ABS(p.y - a.y));
				if (d < best) {
					best = d;
					id = static_cast<ObjId>(i);
				}
			}
		}
		Item *it = dynamic_cast<Item *>(getObject(id));
		if (!it)
			return false;
		const Container *c = dynamic_cast<const Container *>(it);
		const int before = c ? c->contentsCount() : 0;
		const int n = Container::destroyContentsCru(it);
		const int after = c ? c->contentsCount() : 0;
		const MonsterEgg *egg = dynamic_cast<const MonsterEgg *>(it);
		if (egg)
			g_lastEgg = id;
		if (egg)
			logEvent("spawner %u at %d,%d,%d frame %u", id, it->getLocation().x, it->getLocation().y,
			         it->getLocation().z, it->getFrame());
		logEvent("destroycontents %u shape 0x%X family %u: children %d -> %d, destroyed %d%s", id, it->getShape(),
		         it->getFamily(), before, after, n, egg ? (egg->hasCruSpawnData() ? ", spawn data kept" : ", spawn data gone") : "");
		return true;
	}
	else if (!strcmp(what, "energy")) {
		// "energy N": set the Silencer's energy (mana).
		Actor *a = getControlledActor();
		if (!a)
			return false;
		a->setMana(atoi(arg));
		return true;
	}
	else if (!strcmp(what, "spawn")) {
		// Any item by shape, frame and quality at an offset from the Silencer.
		unsigned shape = 0, frame = 0, quality = 0;
		int dx = 0, dy = 0, dz = 0;
		if (sscanf(arg, "%i %u %u %d %d %d", (int *)&shape, &frame, &quality, &dx, &dy, &dz) != 6)
			return false;
		const Point3 p = getControlledActor()->getLocation();
		Item *item = ItemFactory::createItem(shape, frame, quality, 0, 0, 0, 0, true);
		if (!item)
			return false;
		item->move(p.x + dx, p.y + dy, p.z + dz);
		g_lastSpawned = item->getObjId();
		return true;
	}
	if (!gump)
		return false;
	gump->InitGump(nullptr);
	gump->setRelativePosition(Gump::CENTER);
	return true;
}

} // End of namespace Templar
