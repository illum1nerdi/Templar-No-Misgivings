/* Templar: No Misgivings
 *
 * What an input script's "mark" and "expect" commands can see of the game.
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

#ifndef TEMPLAR_PLATFORM_SCRIPT_PROBE_H
#define TEMPLAR_PLATFORM_SCRIPT_PROBE_H

#include "common/scummsys.h"

namespace Templar {

/** The controlled actor (the Silencer) at one moment. */
struct ScriptProbe {
	int32 x = 0, y = 0, z = 0;
	int dir = 0;          // 0-15, 0 = north, clockwise
	int anim = 0;         // last animation (Animation::Sequence)
	bool combat = false;  // weapon drawn
	bool kneeling = false;
	bool busy = false;     // playing an animation (not ready for a new move)
	uint32 roundsFired = 0;
	int openDialog = 0;   // 0 none, 1 keypad, 2 terminal, 3 debug menu
	int32 keypadResult = -2; // value the last keypad closed with (-1 cancelled, -2 none yet)
};

/** Set by the launcher; null or false when no game is running. */
extern bool (*g_scriptProbe)(ScriptProbe &out);

/** The game's side of the probe (game/pad-controls.cpp). */
bool probeControlledActor(ScriptProbe &out);
/** Set by the launcher: an input script's "open <what> <arg>" command. */
extern bool (*g_scriptOpen)(const char *what, const char *arg);
/**
 * The game's side of "open" and "do" (game/pad-controls.cpp): keypad <code>,
 * terminal <text>, hurt <damage> or explode <dx> <dy>.
 */
bool scriptOpenDialog(const char *what, const char *arg);

/** How many "expect" checks failed in the input script so far. */
int scriptFailures();

} // End of namespace Templar

#endif
