/* Templar: No Misgivings
 *
 * The data folder and templar.ini (see docs/RECOMPLAUNCHER.md, "The program's contract").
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

#ifndef TEMPLAR_SETTINGS_H
#define TEMPLAR_SETTINGS_H

#include "common/str.h"

namespace Templar {

/**
 * Where Templar keeps settings, saves, logs, cache and the imported game.
 * Order: --data, RECOMPLAUNCHER_DATA, portable.txt beside the program, SDL_GetPrefPath().
 * Called before the OSystem exists, so it uses SDL and the C library only.
 */
Common::String resolveDataDir(const Common::String &fromCommandLine);

/** Create the folder (and parents) if it doesn't exist. Returns false on failure. */
bool makeDirs(const Common::String &path);

/** Join two native paths. */
Common::String joinPath(const Common::String &a, const Common::String &b);

/**
 * templar.ini: write it with comments when missing, then copy the
 * [settings] keys into the config manager's active game domain.
 */
void loadSettings(const Common::String &dataDir);

/** The config manager key for a templar.ini [settings] key (unknown keys are used as they are). */
Common::String confKeyForSetting(const Common::String &iniKey);

/** Copy the config manager's values back into templar.ini's [settings]. */
void saveSettings(const Common::String &dataDir);

} // End of namespace Templar

#endif
