/* Templar: No Misgivings
 *
 * Keyboard rebinding (see key-bindings.h).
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

#include "game/key-bindings.h"

#include "backends/keymapper/action.h"
#include "backends/keymapper/hardware-input.h"
#include "backends/keymapper/keymap.h"
#include "backends/keymapper/keymapper.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/system.h"

namespace Templar {

namespace {

struct KeyAction {
	const char *id;
	const char *label;
};

// The in-game actions worth rebinding, in the order the screen shows them
// (two columns). Escape always opens the game menu, so MENU isn't listed.
const KeyAction kActions[] = {
	{ "ATTACK", "FIRE" },
	{ "COMBAT", "DRAW / HOLSTER" },
	{ "MOVE_FORWARD", "FORWARD" },
	{ "MOVE_BACK", "BACK" },
	{ "TURN_LEFT", "TURN LEFT" },
	{ "TURN_RIGHT", "TURN RIGHT" },
	{ "MOVE_RUN", "RUN" },
	{ "MOVE_STEP", "STEP" },
	{ "JUMP", "JUMP" },
	{ "SHORT_JUMP", "SHORT JUMP" },
	{ "ROLL_LEFT", "ROLL LEFT" },
	{ "ROLL_RIGHT", "ROLL RIGHT" },
	{ "STEP_LEFT", "STEP LEFT" },
	{ "STEP_RIGHT", "STEP RIGHT" },
	{ "TOGGLE_CROUCH", "CROUCH" },
	{ "NEXT_WEAPON", "NEXT WEAPON" },
	{ "NEXT_INVENTORY", "NEXT ITEM" },
	{ "USE_INVENTORY", "USE ITEM" },
	{ "USE_MEDIKIT", "MEDIKIT" },
	{ "USE_ENERGYCUBE", "ENERGY CUBE" },
	{ "DETONATE_BOMB", "DETONATE" },
	{ "SELECT_ITEM", "SEARCH" },
	{ "USE_SELECTION", "USE" },
	{ "GRAB_ITEM", "GRAB" },
	{ "DROP_WEAPON", "DROP WEAPON" },
	{ "CAMERA_AVATAR", "CENTER CAMERA" },
	{ "LOADOUT", "LOADOUT" },
	{ "MINIMAP", "MINIMAP" },
	{ "MAP_SCREEN", "FULL MAP" },
	{ "QUICKSAVE", "QUICK SAVE" },
};

Common::String gameId() {
	Common::String id = ConfMan.get("gameid");
	return id.empty() ? Common::String("remorse") : id;
}

Common::Keymapper *keymapper() {
	return g_system->getEventManager()->getKeymapper();
}

Common::Keymap *gameKeymap() {
	Common::Keymapper *km = keymapper();
	return km ? km->getKeymap(gameId()) : nullptr;
}

Common::Action *findAction(Common::Keymap *km, const char *id) {
	if (!km)
		return nullptr;
	for (Common::Action *a : km->getActions())
		if (!strcmp(a->id, id))
			return a;
	return nullptr;
}

bool isKeyboard(const Common::HardwareInput &hw) {
	return hw.type == Common::kHardwareInputTypeKeyboard;
}

/** Replace action's keyboard inputs with keys (other inputs kept). */
void setKeys(Common::Keymap *km, Common::Action *action, const Common::Array<Common::HardwareInput> &keys) {
	Common::Array<Common::HardwareInput> keep;
	for (const Common::HardwareInput &hw : km->getActionMapping(action))
		if (!isKeyboard(hw))
			keep.push_back(hw);
	km->unregisterMapping(action);
	for (const Common::HardwareInput &hw : keep)
		km->registerMapping(action, hw);
	for (const Common::HardwareInput &hw : keys)
		km->registerMapping(action, hw);
}

Common::Array<Common::HardwareInput> keysOf(Common::Keymap *km, Common::Action *action) {
	Common::Array<Common::HardwareInput> out;
	for (const Common::HardwareInput &hw : km->getActionMapping(action))
		if (isKeyboard(hw))
			out.push_back(hw);
	return out;
}

} // namespace

int keyActionCount() {
	return ARRAYSIZE(kActions);
}

const char *keyActionId(int i) {
	return kActions[i].id;
}

const char *keyActionLabel(int i) {
	return kActions[i].label;
}

Common::String keyBindingName(int i) {
	Common::Keymap *km = gameKeymap();
	Common::Action *action = findAction(km, kActions[i].id);
	if (!action)
		return "NONE";
	Common::String s;
	for (const Common::HardwareInput &hw : keysOf(km, action)) {
		if (!s.empty())
			s += " / ";
		s += hw.description.encode();
	}
	if (s.empty())
		return "NONE";
	s.toUppercase();
	// Shorter names so two keys fit beside the longest labels.
	static const char *const kShort[][2] = {
		{ "LEFT CONTROL", "L CTRL" }, { "RIGHT CONTROL", "R CTRL" },
		{ "LEFT SHIFT", "L SHIFT" }, { "RIGHT SHIFT", "R SHIFT" },
		{ "LEFT ALT", "L ALT" }, { "RIGHT ALT", "R ALT" },
		{ "KP ENTER", "KP ENT" }, { "RETURN", "ENTER" },
	};
	for (const auto &r : kShort) {
		const char *at = strstr(s.c_str(), r[0]);
		if (at)
			s = Common::String(s.c_str(), at) + r[1] + (at + strlen(r[0]));
	}
	return s;
}

int keySetBinding(int i, int keycode, int mod) {
	Common::Keymap *km = gameKeymap();
	Common::Action *action = findAction(km, kActions[i].id);
	if (!action)
		return -2;
	Common::Event ev;
	ev.type = Common::EVENT_KEYDOWN;
	ev.kbd = Common::KeyState((Common::KeyCode)keycode, 0, mod);
	const Common::HardwareInput hw = keymapper()->findHardwareInput(ev);
	if (!isKeyboard(hw))
		return -2;

	const Common::Array<Common::HardwareInput> old = keysOf(km, action);
	// Whoever has the key now gets our old key(s): a swap, so nothing is
	// left without a key by accident.
	int other = -1;
	for (int j = 0; j < keyActionCount(); j++) {
		if (j == i)
			continue;
		Common::Action *a = findAction(km, kActions[j].id);
		if (!a)
			continue;
		Common::Array<Common::HardwareInput> keys = keysOf(km, a);
		bool had = false;
		for (uint k = 0; k < keys.size(); k++) {
			if (keys[k].id == hw.id) {
				keys.remove_at(k);
				had = true;
				break;
			}
		}
		if (!had)
			continue;
		for (const Common::HardwareInput &o : old)
			if (o.id != hw.id)
				keys.push_back(o);
		setKeys(km, a, keys);
		other = j;
	}
	Common::Array<Common::HardwareInput> mine;
	mine.push_back(hw);
	setKeys(km, action, mine);
	return other;
}

void keyResetBindings() {
	Common::Keymap *km = gameKeymap();
	for (int i = 0; i < keyActionCount(); i++)
		if (Common::Action *a = findAction(km, kActions[i].id))
			km->resetMapping(a);
}

void keySaveBindings() {
	if (Common::Keymap *km = gameKeymap())
		km->saveMappings();
}

namespace {

struct MouseInput {
	Common::EventType type;
	const char *label;
};

const MouseInput kMouseInputs[] = {
	{ Common::EVENT_MBUTTONDOWN, "MIDDLE BUTTON" },
	{ Common::EVENT_X1BUTTONDOWN, "BACK SIDE BUTTON" },
	{ Common::EVENT_X2BUTTONDOWN, "FRONT SIDE BUTTON" },
	{ Common::EVENT_WHEELUP, "WHEEL UP" },
	{ Common::EVENT_WHEELDOWN, "WHEEL DOWN" },
};

Common::HardwareInput mouseHardware(int j) {
	Common::Event ev;
	ev.type = kMouseInputs[j].type;
	Common::Keymapper *km = keymapper();
	return km ? km->findHardwareInput(ev) : Common::HardwareInput();
}

/** Take hardware input hw off action (other inputs kept). */
void dropInput(Common::Keymap *km, Common::Action *action, const Common::String &id) {
	const Common::Array<Common::HardwareInput> all = km->getActionMapping(action);
	bool had = false;
	for (const Common::HardwareInput &hw : all)
		had |= hw.id == id;
	if (!had)
		return;
	km->unregisterMapping(action);
	for (const Common::HardwareInput &hw : all)
		if (hw.id != id)
			km->registerMapping(action, hw);
}

} // namespace

int mouseInputCount() {
	return ARRAYSIZE(kMouseInputs);
}

const char *mouseInputLabel(int j) {
	return kMouseInputs[j].label;
}

int mouseInputAction(int j) {
	Common::Keymap *km = gameKeymap();
	const Common::HardwareInput hw = mouseHardware(j);
	if (!km || hw.id.empty())
		return -1;
	for (int i = 0; i < keyActionCount(); i++) {
		Common::Action *a = findAction(km, kActions[i].id);
		if (!a)
			continue;
		for (const Common::HardwareInput &m : km->getActionMapping(a))
			if (m.id == hw.id)
				return i;
	}
	return -1;
}

void mouseSetAction(int j, int i) {
	Common::Keymap *km = gameKeymap();
	const Common::HardwareInput hw = mouseHardware(j);
	if (!km || hw.id.empty())
		return;
	for (Common::Action *a : km->getActions())
		dropInput(km, a, hw.id);
	if (i >= 0 && i < keyActionCount())
		if (Common::Action *a = findAction(km, kActions[i].id))
			km->registerMapping(a, hw);
}

Common::String keyConfKey(int i) {
	return "keymap_" + gameId() + "_" + kActions[i].id;
}

} // End of namespace Templar
