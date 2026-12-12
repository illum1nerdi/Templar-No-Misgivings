/* Templar: No Misgivings
 *
 * Android: support files from the APK and the game import screen, which asks
 * for the player's copy through Android's file picker.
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

#ifndef TEMPLAR_PLATFORM_ANDROID_H
#define TEMPLAR_PLATFORM_ANDROID_H

#include "common/str.h"

namespace Templar {

/**
 * Copy the support files packed in the APK (ultima8.dat) to <dataDir>/support,
 * where the engine looks for them. Does nothing on other systems.
 */
void androidInstallSupportFiles(const Common::String &dataDir);

/**
 * Ask for the player's copy of the game (a folder, GAME.GOG or a CD image)
 * with Android's file picker and import it into <dataDir>/game. Returns true
 * once a copy was imported, false when the player chose to quit. Always false
 * on other systems.
 */
bool androidImportGame(const Common::String &dataDir, const Common::String &gameId);

} // End of namespace Templar

#endif
