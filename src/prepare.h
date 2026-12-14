/* Templar: No Misgivings
 *
 * The windowless setup step: templar --prepare --game=<copy> --data=<dir>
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

#ifndef TEMPLAR_PREPARE_H
#define TEMPLAR_PREPARE_H

#include "common/str.h"

namespace Templar {

/**
 * Called with each progress step (0..1 and what is happening) and with each
 * message for the player, besides printing them. Android's import screen uses
 * these; they may be called from the thread running runPrepare().
 */
extern void (*g_prepareProgressHook)(double fraction, const char *text);
extern void (*g_prepareMessageHook)(const char *text);

/** Import the game into <dataDir>/game. Returns the process exit code. */
int runPrepare(const Common::String &dataDir, const Common::String &gameCopy, const Common::String &gameId);

/** The name of a CD image (GAME.GOG, GAME.BIN, .iso, .cue) directly in dir, or "". */
Common::String findDiscImageIn(const Common::String &dir);

/** The path of a CD image in dir or up to three folders below it (Steam keeps GAME.BIN in DOSBOX/data), or "". */
Common::String findDiscImageUnder(const Common::String &dir);

/**
 * Files the installed game leaves on the CD, such as the credits (static/credits.dat,
 * cred.dat, cred.pal): copy each file of the image's static folder that haveDir/static
 * lacks into outDir/static. Returns how many were copied, or -1 if the image can't be read.
 */
int copyCdOnlyFiles(const Common::String &image, const Common::String &haveDir, const Common::String &outDir);

} // End of namespace Templar

#endif
