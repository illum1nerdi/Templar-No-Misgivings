/* Templar: No Misgivings
 *
 * Input scripts: record and replay input for automated testing.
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

#include "platform/input-script.h"
#include "game/state-dump.h"
#include "platform/script-probe.h"
#include "platform/sdl3-keys.h"
#include "platform/sdl3-system.h"
#include <SDL3/SDL.h>

#include "common/file.h"
#include "common/fs.h"
#include "common/stream.h"
#include "common/textconsole.h"
#include "common/tokenizer.h"
#include "engines/engine.h"
#include "gui/debugger.h"

#include <math.h>
#include <string.h>

namespace Templar {

bool (*g_scriptProbe)(ScriptProbe &out) = nullptr;
bool (*g_scriptOpen)(const char *what, const char *arg) = nullptr;
static int g_scriptFailures = 0;

int scriptFailures() {
	return g_scriptFailures;
}

InputScript::InputScript(OSystem_SDL3 &system)
	: _system(system), _next(0), _recording(nullptr), _lastRecordedFrame(0), _mouseX(0), _mouseY(0) {
	memset(_recordedAxis, 0, sizeof(_recordedAxis));
}

InputScript::~InputScript() {
	if (_recording) {
		_recording->writeString("+1 quit\n");
		_recording->finalize();
		delete _recording;
	}
}

static bool parseButton(const Common::String &s, bool down, Common::EventType &type) {
	if (s == "left")
		type = down ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
	else if (s == "right")
		type = down ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP;
	else if (s == "middle")
		type = down ? Common::EVENT_MBUTTONDOWN : Common::EVENT_MBUTTONUP;
	else
		return false;
	return true;
}

static const struct { const char *name; int button; } kPadButtons[] = {
	{ "a", Common::JOYSTICK_BUTTON_A }, { "b", Common::JOYSTICK_BUTTON_B },
	{ "x", Common::JOYSTICK_BUTTON_X }, { "y", Common::JOYSTICK_BUTTON_Y },
	{ "back", Common::JOYSTICK_BUTTON_BACK }, { "guide", Common::JOYSTICK_BUTTON_GUIDE },
	{ "start", Common::JOYSTICK_BUTTON_START },
	{ "ls", Common::JOYSTICK_BUTTON_LEFT_STICK }, { "rs", Common::JOYSTICK_BUTTON_RIGHT_STICK },
	{ "lb", Common::JOYSTICK_BUTTON_LEFT_SHOULDER }, { "rb", Common::JOYSTICK_BUTTON_RIGHT_SHOULDER },
	{ "up", Common::JOYSTICK_BUTTON_DPAD_UP }, { "down", Common::JOYSTICK_BUTTON_DPAD_DOWN },
	{ "left", Common::JOYSTICK_BUTTON_DPAD_LEFT }, { "right", Common::JOYSTICK_BUTTON_DPAD_RIGHT },
	{ nullptr, 0 }
};

static const struct { const char *name; int axis; } kPadAxes[] = {
	{ "lx", Common::JOYSTICK_AXIS_LEFT_STICK_X }, { "ly", Common::JOYSTICK_AXIS_LEFT_STICK_Y },
	{ "rx", Common::JOYSTICK_AXIS_RIGHT_STICK_X }, { "ry", Common::JOYSTICK_AXIS_RIGHT_STICK_Y },
	{ "lt", Common::JOYSTICK_AXIS_LEFT_TRIGGER }, { "rt", Common::JOYSTICK_AXIS_RIGHT_TRIGGER },
	{ nullptr, 0 }
};

static int padButtonFromName(const Common::String &n) {
	for (int i = 0; kPadButtons[i].name; i++)
		if (n.equalsIgnoreCase(kPadButtons[i].name))
			return kPadButtons[i].button;
	return -1;
}

static const char *padButtonName(int b) {
	for (int i = 0; kPadButtons[i].name; i++)
		if (kPadButtons[i].button == b)
			return kPadButtons[i].name;
	return nullptr;
}

static int padAxisFromName(const Common::String &n) {
	for (int i = 0; kPadAxes[i].name; i++)
		if (n.equalsIgnoreCase(kPadAxes[i].name))
			return kPadAxes[i].axis;
	return -1;
}

static const char *padAxisName(int a) {
	for (int i = 0; kPadAxes[i].name; i++)
		if (kPadAxes[i].axis == a)
			return kPadAxes[i].name;
	return nullptr;
}

bool InputScript::load(const Common::Path &path) {
	Common::FSNode node(path);
	Common::SeekableReadStream *in = node.createReadStream();
	if (!in)
		return false;
	_baseDir = node.getParent().getPath();

	uint32 lastFrame = 0;
	int lineNo = 0;
	bool ok = true;
	while (!in->eos() && !in->err()) {
		Common::String line = in->readLine();
		lineNo++;
		if (!parseLine(line, lineNo, lastFrame))
			ok = false;
	}
	delete in;
	debug(1, "Input script: %u commands from %s", _commands.size(), path.toString(Common::Path::kNativeSeparator).c_str());
	return ok;
}

bool InputScript::parseLine(const Common::String &lineIn, int lineNo, uint32 &lastFrame) {
	Common::String line = lineIn;
	int hash = line.findFirstOf('#');
	if (hash >= 0)
		line = Common::String(line.c_str(), hash);
	line.trim();
	if (line.empty())
		return true;

	Common::StringTokenizer tok(line, " \t");
	Common::Array<Common::String> w;
	while (!tok.empty())
		w.push_back(tok.nextToken());
	if (w.size() < 2) {
		warning("Input script line %d: expected '<when> <command>'", lineNo);
		return false;
	}

	Command c;
	c.line = lineNo;
	c.kind = kEvent;
	const Common::String &when = w[0];
	if (when[0] == 'f') {
		c.byTime = false;
		c.when = (uint32)atol(when.c_str() + 1);
		lastFrame = c.when;
	} else if (when[0] == 't') {
		c.byTime = true;
		c.when = (uint32)atol(when.c_str() + 1);
	} else if (when[0] == '+') {
		c.byTime = false;
		c.when = lastFrame + (uint32)atol(when.c_str() + 1);
		lastFrame = c.when;
	} else {
		warning("Input script line %d: bad time '%s'", lineNo, when.c_str());
		return false;
	}

	const Common::String &cmd = w[1];
	if (cmd == "quit") {
		c.kind = kQuit;
		_commands.push_back(c);
		return true;
	}
	if (cmd == "screenshot" && w.size() >= 3) {
		c.kind = kScreenshot;
		c.arg = w[2];
		_commands.push_back(c);
		return true;
	}
	if (cmd == "state" && w.size() >= 3) {
		c.kind = kState;
		c.arg = w[2];
		_commands.push_back(c);
		return true;
	}
	if (cmd == "console" && w.size() >= 3) {
		c.kind = kConsole;
		for (uint i = 2; i < w.size(); i++)
			c.arg += (i > 2 ? " " : "") + w[i];
		_commands.push_back(c);
		return true;
	}
	if ((cmd == "mark" && w.size() == 3) || (cmd == "expect" && w.size() >= 3)) {
		c.kind = cmd == "mark" ? kMark : kExpect;
		for (uint i = 2; i < w.size(); i++)
			c.arg += (i > 2 ? " " : "") + w[i];
		_commands.push_back(c);
		return true;
	}
	if ((cmd == "open" && w.size() >= 4 && (w[2] == "keypad" || w[2] == "terminal")) ||
	    (cmd == "do" && w.size() >= 4 && (w[2] == "hurt" || w[2] == "shotlog" || w[2] == "explode" || w[2] == "barrels" || w[2] == "spawn" || w[2] == "teleport" || w[2] == "map" || w[2] == "targets" || w[2] == "sight" || w[2] == "guards" || w[2] == "sounds" || w[2] == "eggs" || w[2] == "canexist" || w[2] == "shieldhit" || w[2] == "attacksounds" || w[2] == "attackturn" || w[2] == "hitnpc" || w[2] == "hititem" || w[2] == "shootitem" || w[2] == "splash" || w[2] == "bounce" || w[2] == "explodeitem" || w[2] == "landing" || w[2] == "fireblocked" || w[2] == "shootat" || w[2] == "fastnpc" || w[2] == "ambient" || w[2] == "palette" || w[2] == "rnd" || w[2] == "setquality" || w[2] == "typeflags" || w[2] == "weaselbuy" || w[2] == "weaselshop" || w[2] == "weaselopen" || w[2] == "weaselbtn" || w[2] == "vargas" || w[2] == "music" || w[2] == "npcact" || w[2] == "shieldmove" || w[2] == "roofs" || w[2] == "items" || w[2] == "actors" || w[2] == "item" || w[2] == "spawnin" || w[2] == "hurl" || w[2] == "find" || w[2] == "room" || w[2] == "roomstate" || w[2] == "stance" || w[2] == "weapon" || w[2] == "give" || w[2] == "keycard" || w[2] == "hp" || w[2] == "energy" || w[2] == "charger" || w[2] == "maxhp" || w[2] == "incombat" || w[2] == "control" || w[2] == "use" || w[2] == "stasis" || w[2] == "destroycontents" || w[2] == "destroy" || w[2] == "targetlist" || w[2] == "besttarget" || w[2] == "keyheld" || w[2] == "camfollow" || w[2] == "nextitem" || w[2] == "crosshair" || w[2] == "fadecolor" || w[2] == "nextweapon" || w[2] == "attackpath" || w[2] == "pathfinder" || w[2] == "doanim" || w[2] == "strongerweapon" || w[2] == "createactor" || w[2] == "pop" || w[2] == "legalcreate" || w[2] == "setequip" || w[2] == "dirs" || w[2] == "firedist" || w[2] == "turn" || w[2] == "shoot" || w[2] == "dirs16" || w[2] == "snap" || w[2] == "sprite" || w[2] == "slots" || w[2] == "tpegg" || w[2] == "voices" || w[2] == "loiter" || w[2] == "stand" || w[2] == "heightnudge" || w[2] == "animblock" || w[2] == "overlaybox" || w[2] == "sidestep" || w[2] == "ledgestop" || w[2] == "switchmap" || w[2] == "rollsearch")) ||
	    (cmd == "do" && w.size() >= 3 && (w[2] == "fastarea" || w[2] == "where" || w[2] == "roof" || w[2] == "minimap" || w[2] == "inventory" || w[2] == "noitem" || w[2] == "reticle" || w[2] == "detonate" || w[2] == "npcs"))) {
		c.kind = kOpen;
		c.arg = w[2];
		// Keep the rest of the line as written (terminal text has spaces).
		const char *rest = strstr(strstr(line.c_str(), cmd.c_str()), w[2].c_str()) + w[2].size();
		while (*rest == ' ' || *rest == '\t')
			rest++;
		c.text = rest;
		_commands.push_back(c);
		return true;
	}
	if (cmd == "app" && w.size() >= 3 && (w[2] == "background" || w[2] == "foreground" || w[2] == "focus-lost" || w[2] == "focus-gained")) {
		// The window system's app events, through SDL like real ones.
		c.kind = kApp;
		c.arg = w[2];
		_commands.push_back(c);
		return true;
	}
	if (cmd == "log") {
		c.kind = kLog;
		for (uint i = 2; i < w.size(); i++)
			c.arg += (i > 2 ? " " : "") + w[i];
		_commands.push_back(c);
		return true;
	}
	if (cmd == "key" && w.size() >= 4) {
		Common::KeyCode key = keyFromName(w[3]);
		if (key == Common::KEYCODE_INVALID) {
			warning("Input script line %d: unknown key '%s'", lineNo, w[3].c_str());
			return false;
		}
		byte flags = 0;
		for (uint i = 4; i < w.size(); i++) {
			if (w[i] == "shift") flags |= Common::KBD_SHIFT;
			else if (w[i] == "ctrl") flags |= Common::KBD_CTRL;
			else if (w[i] == "alt") flags |= Common::KBD_ALT;
		}
		c.event.kbd = Common::KeyState(key, keyToAscii(key, flags), flags);
		if (w[2] == "down" || w[2] == "press") {
			c.event.type = Common::EVENT_KEYDOWN;
			_commands.push_back(c);
		}
		if (w[2] == "up" || w[2] == "press") {
			c.event.type = Common::EVENT_KEYUP;
			if (w[2] == "press")
				c.when += c.byTime ? 50 : 2;
			_commands.push_back(c);
		}
		if (w[2] != "down" && w[2] != "up" && w[2] != "press") {
			warning("Input script line %d: expected key down|up|press", lineNo);
			return false;
		}
		if (!c.byTime)
			lastFrame = c.when;
		return true;
	}
	if (cmd == "mouse" && w.size() >= 3) {
		if (w[2] == "move" && w.size() >= 5) {
			_mouseX = atoi(w[3].c_str());
			_mouseY = atoi(w[4].c_str());
			c.event.type = Common::EVENT_MOUSEMOVE;
			c.event.mouse = Common::Point(_mouseX, _mouseY);
			_commands.push_back(c);
			return true;
		}
		if (w.size() >= 4 && (w[2] == "down" || w[2] == "up" || w[2] == "click")) {
			if (w.size() >= 6) {
				_mouseX = atoi(w[4].c_str());
				_mouseY = atoi(w[5].c_str());
				Command m = c;
				m.event.type = Common::EVENT_MOUSEMOVE;
				m.event.mouse = Common::Point(_mouseX, _mouseY);
				_commands.push_back(m);
			}
			c.event.mouse = Common::Point(_mouseX, _mouseY);
			if (w[2] == "down" || w[2] == "click") {
				if (!parseButton(w[3], true, c.event.type)) {
					warning("Input script line %d: unknown button '%s'", lineNo, w[3].c_str());
					return false;
				}
				_commands.push_back(c);
			}
			if (w[2] == "up" || w[2] == "click") {
				parseButton(w[3], false, c.event.type);
				if (w[2] == "click")
					c.when += c.byTime ? 50 : 2;
				_commands.push_back(c);
			}
			if (!c.byTime)
				lastFrame = c.when;
			return true;
		}
	}
	if (cmd == "pad" && w.size() >= 4) {
		if (w[2] == "axis" && w.size() >= 5) {
			int axis = padAxisFromName(w[3]);
			if (axis < 0) {
				warning("Input script line %d: unknown pad axis '%s'", lineNo, w[3].c_str());
				return false;
			}
			double v = atof(w[4].c_str());
			c.event.type = Common::EVENT_JOYAXIS_MOTION;
			c.event.joystick.axis = (byte)axis;
			c.event.joystick.position = (int16)CLIP<double>(v * Common::JOYAXIS_MAX, -Common::JOYAXIS_MAX, Common::JOYAXIS_MAX);
			_commands.push_back(c);
			return true;
		}
		int button = padButtonFromName(w[3]);
		if (button < 0) {
			warning("Input script line %d: unknown pad button '%s'", lineNo, w[3].c_str());
			return false;
		}
		c.event.joystick.button = (byte)button;
		if (w[2] == "down" || w[2] == "press") {
			c.event.type = Common::EVENT_JOYBUTTON_DOWN;
			_commands.push_back(c);
		}
		if (w[2] == "up" || w[2] == "press") {
			c.event.type = Common::EVENT_JOYBUTTON_UP;
			if (w[2] == "press")
				c.when += c.byTime ? 50 : 2;
			_commands.push_back(c);
		}
		if (w[2] != "down" && w[2] != "up" && w[2] != "press") {
			warning("Input script line %d: expected pad down|up|press|axis", lineNo);
			return false;
		}
		if (!c.byTime)
			lastFrame = c.when;
		return true;
	}
	if (cmd == "wheel" && w.size() >= 3) {
		c.event.type = w[2] == "up" ? Common::EVENT_WHEELUP : Common::EVENT_WHEELDOWN;
		c.event.mouse = Common::Point(_mouseX, _mouseY);
		_commands.push_back(c);
		return true;
	}

	warning("Input script line %d: can't parse '%s'", lineNo, line.c_str());
	return false;
}

bool InputScript::due(const Command &c, uint32 frame, uint32 millis) const {
	return c.byTime ? millis >= c.when : frame >= c.when;
}

void InputScript::onFrame(uint32 frame, uint32 millis) {
	while (_next < _commands.size() && due(_commands[_next], frame, millis)) {
		const Command &c = _commands[_next];
		if (c.kind == kScreenshot) {
			Common::Path p(c.arg, '/');
			if (!_system.getOptions().screenshotDir.empty())
				p = Common::Path(_system.getOptions().screenshotDir, Common::Path::kNativeSeparator).join(c.arg);
			else if (!_baseDir.empty() && !Common::FSNode(p).getParent().exists())
				p = _baseDir.join(c.arg);
			if (_system.writeScreenshot(p))
				debug("Script: screenshot %s at frame %u", p.toString(Common::Path::kNativeSeparator).c_str(), frame);
			else
				warning("Script: could not write screenshot %s", p.toString(Common::Path::kNativeSeparator).c_str());
			_next++;
		} else if (c.kind == kState) {
			// A dbxx-state dump of the game at this frame, beside the screenshots.
			Common::Path p(c.arg, '/');
			if (!_system.getOptions().screenshotDir.empty())
				p = Common::Path(_system.getOptions().screenshotDir, Common::Path::kNativeSeparator).join(c.arg);
			else if (!_baseDir.empty() && !Common::FSNode(p).getParent().exists())
				p = _baseDir.join(c.arg);
			const int n = writeStateDump(p.toString(Common::Path::kNativeSeparator), Common::String::format("frame %u", frame));
			if (n >= 0)
				debug("Script: state %s (%d values) at frame %u", p.toString(Common::Path::kNativeSeparator).c_str(), n, frame);
			else
				warning("Script: could not write state %s", p.toString(Common::Path::kNativeSeparator).c_str());
			_next++;
		} else if (c.kind == kLog) {
			debug("Script: %s (frame %u, %u ms)", c.arg.c_str(), frame, millis);
			_next++;
		} else if (c.kind == kMark || c.kind == kExpect) {
			runCheck(c, frame);
			_next++;
		} else if (c.kind == kOpen) {
			const Common::String &text = c.text;
			if (!g_scriptOpen || !g_scriptOpen(c.arg.c_str(), text.c_str())) {
				warning("Script line %d: %s failed (frame %u)", c.line, c.arg.c_str(), frame);
				g_scriptFailures++;
			} else {
				debug("Script: %s %s (frame %u)", c.arg.c_str(), text.c_str(), frame);
			}
			_next++;
		} else {
			break; // input and quit are delivered through pump()
		}
	}
}

void InputScript::pump(uint32 frame, uint32 millis, Common::Queue<Common::Event> &out) {
	while (_next < _commands.size() && due(_commands[_next], frame, millis)) {
		const Command &c = _commands[_next];
		if (c.kind == kEvent) {
			out.push(c.event);
		} else if (c.kind == kQuit) {
			debug("Script: quit at frame %u", frame);
			Common::Event ev;
			ev.type = Common::EVENT_QUIT;
			out.push(ev);
		} else if (c.kind == kApp) {
			// Pushed into SDL's queue, so they arrive through the same
			// translation as the real ones (and in the same order).
			Common::Array<Uint32> types;
			if (c.arg == "background")
				types = {SDL_EVENT_WILL_ENTER_BACKGROUND, SDL_EVENT_DID_ENTER_BACKGROUND};
			else if (c.arg == "foreground")
				types = {SDL_EVENT_WILL_ENTER_FOREGROUND, SDL_EVENT_DID_ENTER_FOREGROUND};
			else if (c.arg == "focus-lost")
				types = {SDL_EVENT_WINDOW_FOCUS_LOST};
			else
				types = {SDL_EVENT_WINDOW_FOCUS_GAINED};
			for (Uint32 t : types) {
				SDL_Event ev;
				SDL_zero(ev);
				ev.type = t;
				SDL_PushEvent(&ev);
			}
			debug("Script: app %s at frame %u", c.arg.c_str(), frame);
		} else if (c.kind == kConsole) {
			// An engine debugger command, run between frames like input.
			GUI::Debugger *dbg = g_engine ? g_engine->getDebugger() : nullptr;
			if (dbg) {
				debug("Script: console %s at frame %u", c.arg.c_str(), frame);
				dbg->parseCommand(c.arg.c_str());
			} else {
				warning("Script: no engine for console command '%s'", c.arg.c_str());
			}
		} else {
			break; // screenshots wait for the next presented frame
		}
		_next++;
	}
}

void InputScript::runCheck(const Command &c, uint32 frame) {
	Common::StringTokenizer tok(c.arg, " ");
	Common::Array<Common::String> w;
	while (!tok.empty())
		w.push_back(tok.nextToken());

	ScriptProbe now;
	if (!g_scriptProbe || !g_scriptProbe(now)) {
		warning("Script line %d: %s %s: no game to look at (frame %u)", c.line, c.kind == kMark ? "mark" : "expect", c.arg.c_str(), frame);
		g_scriptFailures++;
		return;
	}
	const Common::String state = Common::String::format("at %d,%d,%d dir %d anim %d%s%s%s rounds %u dialog %d keypad %d clock %u",
		now.x, now.y, now.z, now.dir, now.anim, now.combat ? " combat" : "", now.kneeling ? " kneeling" : "", now.busy ? " busy" : "", now.roundsFired,
		now.openDialog, now.keypadResult, _system.getMillis());

	if (c.kind == kMark) {
		for (uint i = 0; i < _markNames.size(); i++) {
			if (_markNames[i] == w[0]) {
				_marks[i] = now;
				debug("Script: mark %s %s (frame %u)", w[0].c_str(), state.c_str(), frame);
				return;
			}
		}
		_markNames.push_back(w[0]);
		_marks.push_back(now);
		debug("Script: mark %s %s (frame %u)", w[0].c_str(), state.c_str(), frame);
		return;
	}

	const Common::String &check = w[0];
	bool ok = false, known = true;
	if (check == "pointer" && w.size() >= 2) {
		ok = _system.cursorShown() == (w[1] == "shown");
	} else if (check == "open" && w.size() >= 2) {
		static const char *const names[] = { "none", "keypad", "terminal", "debug" };
		ok = now.openDialog >= 0 && now.openDialog < 4 && w[1] == names[now.openDialog];
	} else if (check == "anim" && w.size() >= 2) {
		ok = now.anim == (int)atol(w[1].c_str());
	} else if (check == "dir" && w.size() >= 2) {
		ok = now.dir == (int)atol(w[1].c_str());
	} else if (check == "z" && w.size() >= 2) {
		ok = now.z == (int32)atol(w[1].c_str());
	} else if (check == "keypad" && w.size() >= 2) {
		ok = now.keypadResult == (int32)atol(w[1].c_str());
	} else if (check == "combat" || check == "kneeling" || check == "busy") {
		const bool want = w.size() >= 2 && w[1] == "on";
		ok = (check == "combat" ? now.combat : check == "kneeling" ? now.kneeling : now.busy) == want;
	} else if (w.size() >= 2) {
		// "rounds <mark> <n>": exactly n rounds fired since the mark.
		const ScriptProbe *m = nullptr;
		for (uint i = 0; i < _markNames.size(); i++)
			if (_markNames[i] == w[1])
				m = &_marks[i];
		if (!m) {
			warning("Script line %d: expect %s: no mark called '%s'", c.line, c.arg.c_str(), w[1].c_str());
			g_scriptFailures++;
			return;
		}
		const int32 dx = now.x - m->x, dy = now.y - m->y, dz = now.z - m->z;
		const int32 dist = (int32)sqrt((double)dx * dx + (double)dy * dy + (double)dz * dz);
		if (check == "moved")
			ok = dist > 16;
		else if (check == "still")
			ok = dist <= 4;
		else if (check == "fell")
			ok = now.z < m->z - 8;
		else if (check == "level")
			ok = now.z == m->z;
		else if (check == "turned")
			ok = now.dir != m->dir;
		else if (check == "same-dir")
			ok = now.dir == m->dir;
		else if (check == "fired")
			ok = now.roundsFired > m->roundsFired;
		else if (check == "not-fired")
			ok = now.roundsFired == m->roundsFired;
		else if (check == "rounds" && w.size() >= 3)
			ok = now.roundsFired - m->roundsFired == (uint32)atol(w[2].c_str());
		else
			known = false;
	} else {
		known = false;
	}
	if (!known) {
		warning("Script line %d: unknown check 'expect %s'", c.line, c.arg.c_str());
		g_scriptFailures++;
	} else if (ok) {
		debug("Script: expect %s: ok, %s (frame %u)", c.arg.c_str(), state.c_str(), frame);
	} else {
		warning("Script line %d: expect %s FAILED, %s (frame %u)", c.line, c.arg.c_str(), state.c_str(), frame);
		g_scriptFailures++;
	}
}

bool InputScript::startRecording(const Common::Path &path) {
	Common::DumpFile *f = new Common::DumpFile();
	if (!f->open(path, true)) {
		delete f;
		return false;
	}
	_recording = f;
	_recording->writeString("# Templar input recording. Replay with --play-input=<this file>\n");
	return true;
}

void InputScript::record(uint32 frame, const Common::Event &event) {
	if (!_recording)
		return;

	Common::String cmd;
	switch (event.type) {
	case Common::EVENT_KEYDOWN:
	case Common::EVENT_KEYUP:
		if (event.kbdRepeat)
			return;
		cmd = Common::String::format("key %s %s", event.type == Common::EVENT_KEYDOWN ? "down" : "up",
		                             keyName(event.kbd.keycode).c_str());
		if (event.kbd.flags & Common::KBD_SHIFT) cmd += " shift";
		if (event.kbd.flags & Common::KBD_CTRL) cmd += " ctrl";
		if (event.kbd.flags & Common::KBD_ALT) cmd += " alt";
		break;
	case Common::EVENT_MOUSEMOVE:
		cmd = Common::String::format("mouse move %d %d", event.mouse.x, event.mouse.y);
		break;
	case Common::EVENT_LBUTTONDOWN: cmd = "mouse down left"; break;
	case Common::EVENT_LBUTTONUP:   cmd = "mouse up left"; break;
	case Common::EVENT_RBUTTONDOWN: cmd = "mouse down right"; break;
	case Common::EVENT_RBUTTONUP:   cmd = "mouse up right"; break;
	case Common::EVENT_MBUTTONDOWN: cmd = "mouse down middle"; break;
	case Common::EVENT_MBUTTONUP:   cmd = "mouse up middle"; break;
	case Common::EVENT_WHEELUP:     cmd = "wheel up"; break;
	case Common::EVENT_WHEELDOWN:   cmd = "wheel down"; break;
	case Common::EVENT_JOYBUTTON_DOWN:
	case Common::EVENT_JOYBUTTON_UP: {
		const char *name = padButtonName(event.joystick.button);
		if (!name)
			return;
		cmd = Common::String::format("pad %s %s", event.type == Common::EVENT_JOYBUTTON_DOWN ? "down" : "up", name);
		break;
	}
	case Common::EVENT_JOYAXIS_MOTION: {
		const char *name = padAxisName(event.joystick.axis);
		if (!name || event.joystick.axis >= ARRAYSIZE(_recordedAxis))
			return;
		// Sticks send a stream of tiny changes: keep steps of about 5%.
		int16 q = (int16)((event.joystick.position / 1638) * 1638);
		if (q == _recordedAxis[event.joystick.axis])
			return;
		_recordedAxis[event.joystick.axis] = q;
		cmd = Common::String::format("pad axis %s %.2f", name, q / (double)Common::JOYAXIS_MAX);
		break;
	}
	default:
		return;
	}
	if (event.type >= Common::EVENT_LBUTTONDOWN && event.type <= Common::EVENT_MBUTTONUP)
		cmd += Common::String::format(" %d %d", event.mouse.x, event.mouse.y);
	_recording->writeString(Common::String::format("f%u %s\n", frame, cmd.c_str()));
	_lastRecordedFrame = frame;
}

} // End of namespace Templar
