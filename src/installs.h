/* Templar: No Misgivings
 *
 * Finding copies of the game that a store installed on this computer: the
 * Steam release (2026, a DOSBox package of the GOG 1.21 files whose CD image
 * is named GAME.BIN) and the GOG release.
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

#ifndef TEMPLAR_INSTALLS_H
#define TEMPLAR_INSTALLS_H

#include <filesystem>
#include <string>
#include <vector>

namespace Templar {

struct InstalledCopy {
	std::string store;           // "Steam" or "GOG"
	std::filesystem::path path;  // the install folder, as --prepare --game= takes it
};

/** Steam's app id for a game id ("remorse" or "regret"), 0 if unknown. */
unsigned steamAppId(const std::string &gameId);

/**
 * Store installs of the game on this computer, Steam first. Steam libraries
 * come from each Steam folder's steamapps/libraryfolders.vdf; Steam folders
 * from $TEMPLAR_STEAM_DIR (one or more, separated like PATH), the registry on
 * Windows and the usual places elsewhere. GOG installs come from the registry
 * (by name or product id), GOG's default folders and a look one folder deep on
 * each fixed drive (the home folder elsewhere; $TEMPLAR_SEARCH_ROOTS replaces
 * the list) for a folder with goggame-<id>.info or GAME.GOG.
 * $TEMPLAR_NO_STORE_SEARCH=1 turns all of it off.
 */
std::vector<InstalledCopy> findInstalledCopies(const std::string &gameId);

/** Parse the "path" entries of a libraryfolders.vdf (exposed for tests). */
std::vector<std::string> parseSteamLibraryFolders(const std::string &vdf);

/** The "installdir" of an appmanifest_<id>.acf, or "" (exposed for tests). */
std::string parseSteamInstallDir(const std::string &acf);

} // End of namespace Templar

#endif
