/* Templar: No Misgivings
 *
 * SDL3 keyboard to ScummVM (Common::KeyCode) translation.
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

#include "platform/sdl3-keys.h"
#include "common/str.h"

#include <SDL3/SDL.h>

namespace Templar {

struct KeyMapEntry {
	SDL_Keycode sdl;
	Common::KeyCode key;
	const char *name;
};

static const KeyMapEntry kKeyMap[] = {
	{ SDLK_BACKSPACE, Common::KEYCODE_BACKSPACE, "backspace" },
	{ SDLK_TAB, Common::KEYCODE_TAB, "tab" },
	{ SDLK_CLEAR, Common::KEYCODE_CLEAR, "clear" },
	{ SDLK_RETURN, Common::KEYCODE_RETURN, "return" },
	{ SDLK_PAUSE, Common::KEYCODE_PAUSE, "pause" },
	{ SDLK_ESCAPE, Common::KEYCODE_ESCAPE, "escape" },
	{ SDLK_SPACE, Common::KEYCODE_SPACE, "space" },
	{ SDLK_DELETE, Common::KEYCODE_DELETE, "delete" },
	{ SDLK_KP_0, Common::KEYCODE_KP0, "kp0" },
	{ SDLK_KP_1, Common::KEYCODE_KP1, "kp1" },
	{ SDLK_KP_2, Common::KEYCODE_KP2, "kp2" },
	{ SDLK_KP_3, Common::KEYCODE_KP3, "kp3" },
	{ SDLK_KP_4, Common::KEYCODE_KP4, "kp4" },
	{ SDLK_KP_5, Common::KEYCODE_KP5, "kp5" },
	{ SDLK_KP_6, Common::KEYCODE_KP6, "kp6" },
	{ SDLK_KP_7, Common::KEYCODE_KP7, "kp7" },
	{ SDLK_KP_8, Common::KEYCODE_KP8, "kp8" },
	{ SDLK_KP_9, Common::KEYCODE_KP9, "kp9" },
	{ SDLK_KP_PERIOD, Common::KEYCODE_KP_PERIOD, "kp_period" },
	{ SDLK_KP_DIVIDE, Common::KEYCODE_KP_DIVIDE, "kp_divide" },
	{ SDLK_KP_MULTIPLY, Common::KEYCODE_KP_MULTIPLY, "kp_multiply" },
	{ SDLK_KP_MINUS, Common::KEYCODE_KP_MINUS, "kp_minus" },
	{ SDLK_KP_PLUS, Common::KEYCODE_KP_PLUS, "kp_plus" },
	{ SDLK_KP_ENTER, Common::KEYCODE_KP_ENTER, "kp_enter" },
	{ SDLK_KP_EQUALS, Common::KEYCODE_KP_EQUALS, "kp_equals" },
	{ SDLK_UP, Common::KEYCODE_UP, "up" },
	{ SDLK_DOWN, Common::KEYCODE_DOWN, "down" },
	{ SDLK_RIGHT, Common::KEYCODE_RIGHT, "right" },
	{ SDLK_LEFT, Common::KEYCODE_LEFT, "left" },
	{ SDLK_INSERT, Common::KEYCODE_INSERT, "insert" },
	{ SDLK_HOME, Common::KEYCODE_HOME, "home" },
	{ SDLK_END, Common::KEYCODE_END, "end" },
	{ SDLK_PAGEUP, Common::KEYCODE_PAGEUP, "pageup" },
	{ SDLK_PAGEDOWN, Common::KEYCODE_PAGEDOWN, "pagedown" },
	{ SDLK_F1, Common::KEYCODE_F1, "f1" },
	{ SDLK_F2, Common::KEYCODE_F2, "f2" },
	{ SDLK_F3, Common::KEYCODE_F3, "f3" },
	{ SDLK_F4, Common::KEYCODE_F4, "f4" },
	{ SDLK_F5, Common::KEYCODE_F5, "f5" },
	{ SDLK_F6, Common::KEYCODE_F6, "f6" },
	{ SDLK_F7, Common::KEYCODE_F7, "f7" },
	{ SDLK_F8, Common::KEYCODE_F8, "f8" },
	{ SDLK_F9, Common::KEYCODE_F9, "f9" },
	{ SDLK_F10, Common::KEYCODE_F10, "f10" },
	{ SDLK_F11, Common::KEYCODE_F11, "f11" },
	{ SDLK_F12, Common::KEYCODE_F12, "f12" },
	{ SDLK_F13, Common::KEYCODE_F13, "f13" },
	{ SDLK_F14, Common::KEYCODE_F14, "f14" },
	{ SDLK_F15, Common::KEYCODE_F15, "f15" },
	{ SDLK_NUMLOCKCLEAR, Common::KEYCODE_NUMLOCK, "numlock" },
	{ SDLK_CAPSLOCK, Common::KEYCODE_CAPSLOCK, "capslock" },
	{ SDLK_SCROLLLOCK, Common::KEYCODE_SCROLLOCK, "scrolllock" },
	{ SDLK_RSHIFT, Common::KEYCODE_RSHIFT, "rshift" },
	{ SDLK_LSHIFT, Common::KEYCODE_LSHIFT, "lshift" },
	{ SDLK_RCTRL, Common::KEYCODE_RCTRL, "rctrl" },
	{ SDLK_LCTRL, Common::KEYCODE_LCTRL, "lctrl" },
	{ SDLK_RALT, Common::KEYCODE_RALT, "ralt" },
	{ SDLK_LALT, Common::KEYCODE_LALT, "lalt" },
	{ SDLK_LGUI, Common::KEYCODE_LSUPER, "lsuper" },
	{ SDLK_RGUI, Common::KEYCODE_RSUPER, "rsuper" },
	{ SDLK_MODE, Common::KEYCODE_MODE, "mode" },
	{ SDLK_HELP, Common::KEYCODE_HELP, "help" },
	{ SDLK_PRINTSCREEN, Common::KEYCODE_PRINT, "print" },
	{ SDLK_SYSREQ, Common::KEYCODE_SYSREQ, "sysreq" },
	{ SDLK_MENU, Common::KEYCODE_MENU, "menu" },
	{ SDLK_POWER, Common::KEYCODE_POWER, "power" },
	{ SDLK_UNDO, Common::KEYCODE_UNDO, "undo" },
	{ 0, Common::KEYCODE_INVALID, nullptr }
};

Common::KeyCode sdlKeyToCommon(uint32 sdlKey) {
	// Printable ASCII keys share their values with Common::KeyCode.
	if (sdlKey >= 32 && sdlKey < 127)
		return (Common::KeyCode)sdlKey;
	for (const KeyMapEntry *e = kKeyMap; e->name; e++)
		if (e->sdl == (SDL_Keycode)sdlKey)
			return e->key;
	return Common::KEYCODE_INVALID;
}

byte sdlModToCommon(uint16 mod) {
	byte flags = 0;
	if (mod & SDL_KMOD_SHIFT)
		flags |= Common::KBD_SHIFT;
	if (mod & SDL_KMOD_CTRL)
		flags |= Common::KBD_CTRL;
	if (mod & SDL_KMOD_ALT)
		flags |= Common::KBD_ALT;
	if (mod & SDL_KMOD_GUI)
		flags |= Common::KBD_META;
	if (mod & SDL_KMOD_CAPS)
		flags |= Common::KBD_CAPS;
	if (mod & SDL_KMOD_NUM)
		flags |= Common::KBD_NUM;
	if (mod & SDL_KMOD_SCROLL)
		flags |= Common::KBD_SCRL;
	return flags;
}

uint16 keyToAscii(Common::KeyCode key, byte flags) {
	if (key >= 32 && key < 127) {
		char c = (char)key;
		bool shift = (flags & Common::KBD_SHIFT) != 0;
		if (c >= 'a' && c <= 'z') {
			if (shift != ((flags & Common::KBD_CAPS) != 0))
				c = c - 'a' + 'A';
			return (uint16)c;
		}
		if (shift) {
			static const char from[] = "1234567890-=[]\\;',./`";
			static const char to[]   = "!@#$%^&*()_+{}|:\"<>?~";
			for (int i = 0; from[i]; i++)
				if (from[i] == c)
					return (uint16)to[i];
		}
		return (uint16)c;
	}
	switch (key) {
	case Common::KEYCODE_BACKSPACE: return Common::ASCII_BACKSPACE;
	case Common::KEYCODE_TAB:       return Common::ASCII_TAB;
	case Common::KEYCODE_RETURN:
	case Common::KEYCODE_KP_ENTER:  return Common::ASCII_RETURN;
	case Common::KEYCODE_ESCAPE:    return Common::ASCII_ESCAPE;
	case Common::KEYCODE_DELETE:    return 127;
	case Common::KEYCODE_F1: case Common::KEYCODE_F2: case Common::KEYCODE_F3: case Common::KEYCODE_F4:
	case Common::KEYCODE_F5: case Common::KEYCODE_F6: case Common::KEYCODE_F7: case Common::KEYCODE_F8:
	case Common::KEYCODE_F9: case Common::KEYCODE_F10: case Common::KEYCODE_F11: case Common::KEYCODE_F12:
		return (uint16)(Common::ASCII_F1 + (key - Common::KEYCODE_F1));
	default:
		break;
	}
	if (key >= Common::KEYCODE_KP0 && key <= Common::KEYCODE_KP9 && (flags & Common::KBD_NUM))
		return (uint16)('0' + (key - Common::KEYCODE_KP0));
	return 0;
}

Common::KeyCode keyFromName(const Common::String &nameIn) {
	Common::String name = nameIn;
	name.toLowercase();
	if (name.size() == 1 && name[0] >= 32 && name[0] < 127)
		return (Common::KeyCode)name[0];
	for (const KeyMapEntry *e = kKeyMap; e->name; e++)
		if (name == e->name)
			return e->key;
	return Common::KEYCODE_INVALID;
}

Common::String keyName(Common::KeyCode key) {
	if (key > 32 && key < 127)
		return Common::String((char)key);
	for (const KeyMapEntry *e = kKeyMap; e->name; e++)
		if (e->key == key)
			return e->name;
	return Common::String::format("%d", (int)key);
}

} // End of namespace Templar
