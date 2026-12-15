/* Templar: No Misgivings
 *
 * Input scripts: recorded keyboard/mouse input that can be replayed for
 * automated testing, plus test actions (screenshots, quitting).
 *
 * Format: one command per line, '#' starts a comment. Each command starts
 * with when it happens:
 *   f<N>   at presented frame N
 *   t<N>   once the game clock reaches N milliseconds
 *   +<N>   N frames after the previous command
 * followed by one of:
 *   key down|up|press <name> [shift] [ctrl] [alt]
 *   mouse move <x> <y>
 *   mouse down|up|click left|right|middle [<x> <y>]
 *   wheel up|down
 *   pad down|up|press <button>   a b x y back guide start ls rs lb rb up down left right
 *   pad axis <axis> <value>      lx ly rx ry lt rt; value from -1.0 to 1.0
 *   screenshot <file.png>
 *   log <text>
 *   console <command>            an engine debugger command, e.g.
 *                                MainActor::teleport <x> <y> <z> (needs --set cheat=true)
 *   mark <name>                  remember the Silencer's position, facing and rounds fired
 *   expect <check> [<name>]      fail the run (exit code 1) unless the check holds:
 *                                moved|still|turned|same-dir|fired|not-fired <name>,
 *                                rounds <name> <n> (exactly n rounds fired since the mark),
 *                                fell (more than 8 lower)|level (same height) <name>,
 *                                combat on|off, kneeling on|off, busy on|off (animating),
 *                                anim <n> (the animation playing, an Animation::Sequence number),
 *                                z <n> (the Silencer's height),
 *                                open keypad|terminal|debug|none (the dialog on screen),
 *                                pointer shown|hidden (the mouse pointer is drawn),
 *                                keypad <value> (what the last keypad closed with; -1 = cancelled)
 *   open keypad <code>           show the game's keypad (as a door would) expecting <code>
 *   open terminal <text>         show a computer terminal with <text> ('^' starts a new screen)
 *   do hurt <damage>             the Silencer takes a hit (as from a bullet)
 *   do explode <dx> <dy>         an explosion (no damage) at that offset from the Silencer
 *   do where                     log the Silencer's position, facing, animation, footing and processes
 *   do items <range>             log the solid items within <range> world units of him
 *   do hurl <shape> <xs> <ys> <zs> <g>  throw the nearest item of that shape, as the usecode hurl intrinsic
 *   do find <shape>              log the nearest item of that shape (flying ones first) and where it is
 *   do weapon <shape>            the weapon in his hands becomes that one (200 rounds, full energy)
 *   do minimap                   log the height the minimap was last drawn for
 *   do room <x> <y> <z>          flip the room with floor at world x y z between shown and hidden on the maps (as Ctrl+A)
 *   do roomstate <x> <y> <z>     log whether that room is reachable and shown
 *   quit
 * Example:
 *   f60   key press escape
 *   +30   mouse click left 320 240
 *   +30   pad press down
 *   +10   pad axis ly -1.0        # left stick up (held until set back to 0)
 *   +120  screenshot menu.png
 *   +1    quit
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

#ifndef TEMPLAR_PLATFORM_INPUT_SCRIPT_H
#define TEMPLAR_PLATFORM_INPUT_SCRIPT_H

#include "common/array.h"
#include "common/events.h"
#include "common/path.h"
#include "common/queue.h"
#include "common/str.h"
#include "platform/script-probe.h"

namespace Common {
class WriteStream;
}

namespace Templar {

class OSystem_SDL3;

class InputScript {
public:
	explicit InputScript(OSystem_SDL3 &system);
	~InputScript();

	bool load(const Common::Path &path);
	bool startRecording(const Common::Path &path);
	bool isPlaying() const { return _next < _commands.size(); }

	/** Called once per presented frame (screenshots are taken here). */
	void onFrame(uint32 frame, uint32 millis);
	/** Queue the input events that are due. */
	void pump(uint32 frame, uint32 millis, Common::Queue<Common::Event> &out);
	/** Append a live event to the recording, if recording. */
	void record(uint32 frame, const Common::Event &event);

private:
	enum Kind { kEvent, kScreenshot, kLog, kConsole, kMark, kExpect, kOpen, kQuit, kState, kApp };
	struct Command {
		bool byTime;
		uint32 when;
		Kind kind;
		Common::Event event;
		Common::String arg;
		Common::String text; // "open": the code or terminal text
		int line;
	};

	bool parseLine(const Common::String &line, int lineNo, uint32 &lastFrame);
	bool due(const Command &c, uint32 frame, uint32 millis) const;
	void runCheck(const Command &c, uint32 frame);

	OSystem_SDL3 &_system;
	Common::Array<Command> _commands;
	uint _next;
	Common::WriteStream *_recording;
	uint32 _lastRecordedFrame;
	Common::Path _baseDir;
	int _mouseX, _mouseY;
	int16 _recordedAxis[8];
	Common::Array<Common::String> _markNames;
	Common::Array<ScriptProbe> _marks;
};

} // End of namespace Templar

#endif
