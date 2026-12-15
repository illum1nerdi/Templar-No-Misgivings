/* Templar: No Misgivings
 *
 * The update checker. At start (off the game's thread) it asks GitHub for
 * the latest stable release of illum1nerdi/Templar-No-Misgivings; when that
 * is newer than this build the menus offer it (src/ui/update-screen.cpp).
 *
 * Updating downloads the release file for this kind of install, checks its
 * size and SHA-256 against GitHub's, and unpacks it next to the program
 * while the game goes on. A running program's code can't be swapped in
 * place, so the last step is a restart, done by the game itself: it takes
 * an autosave if a mission is under way, quits, puts the new files in
 * place and starts the new version with the same command line, which loads
 * that autosave. Players don't reopen anything.
 *
 *   Windows (zip)   files renamed NAME.old (allowed while running), new ones
 *                   moved in, new templar.exe started
 *   Linux tar.xz    the same (unpacked with tar), new program started
 *   AppImage        the new AppImage renamed over the old one and started
 *   macOS           Templar.app swapped whole, reopened with `open`
 *   Android         the APK handed to Android's package installer (it asks
 *                   the player to confirm); after the install Android stops
 *                   the app, and Templar reopens itself where Android lets
 *                   it, otherwise a notification opens it
 *
 * Never under RecompLauncher (RECOMPLAUNCHER=1: it updates the game itself),
 * in test runs (headless, virtual time, input scripts), in Flatpak or Snap
 * packages, or when `update_check` is false. Where the program's folder
 * can't be written (a system install) or the build isn't a release's
 * folder, the prompt offers the release's web page instead.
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

#ifndef TEMPLAR_PLATFORM_UPDATER_H
#define TEMPLAR_PLATFORM_UPDATER_H

#include <cstdint>
#include <string>

namespace Templar {

enum UpdateStage {
	kUpdateOff,         // not checking (settings, launcher, tests)
	kUpdateChecking,
	kUpdateUpToDate,
	kUpdateCheckFailed, // offline, rate limited...: silent, tried again next start
	kUpdateAvailable,
	kUpdateDownloading,
	kUpdateUnpacking,
	kUpdateReady,       // staged and checked: updaterFinish() restarts into it
	kUpdateInstalling,  // Android's installer is showing / the restart is under way
	kUpdateFailed       // the update itself failed: error says why
};

struct UpdateStatus {
	UpdateStage stage = kUpdateOff;
	std::string current;   // this build's version
	std::string version;   // the release's version
	std::string page;      // the release's web page
	std::string error;
	bool canInstall = false; // false: offer the web page instead
	double progress = 0.0;   // 0-1 while downloading
	int64_t total = 0;       // download size in bytes
};

struct UpdaterConfig {
	std::string dataDir;
	std::string currentVersion;
	bool enabled = true;        // update_check, and not a test or launcher run
	std::string skipVersion;    // update_skip_version
	int argc = 0;
	char **argv = nullptr;      // for the restart
};

/** Why updates are off for this run ("" if they aren't): launcher, Flatpak, Steam... */
std::string updaterBlockedReason(bool underLauncher, bool testRun);

/**
 * Set up and start the check on a thread of its own. Also deletes what the
 * last update left behind (NAME.old files).
 */
void updaterStart(const UpdaterConfig &cfg);
/** Stop the thread (cancelling a download). Called at exit. */
void updaterShutdown();

UpdateStatus updaterStatus();
/** A newer version is known and the player hasn't seen the prompt this run (nor skipped that version). */
bool updaterShouldPrompt();
void updaterMarkPrompted();
/** The version to skip from now on (the caller saves it as update_skip_version). */
std::string updaterSkippedVersion();

/** Download and unpack the update in the background. */
void updaterInstall();
/** Stop a download. */
void updaterCancel();
/** Open the release's page in the browser. */
void updaterOpenPage();

/**
 * Finish a Ready update. resumeSlot: the save slot to load after the
 * restart, or -1. On a PC this asks main() to swap the files and start the
 * new program once the engine has shut down: the caller then quits the
 * game. On Android it starts the system installer; returns true then too.
 * False if there is nothing to finish.
 */
bool updaterFinish(int resumeSlot);
/** updaterFinish() asked main() to restart (PC). */
bool updaterRestartPending();
/**
 * In main(), after the engine is gone: put the new files in place and start
 * the new version. Returns true if it started (main() returns then);
 * false if it failed, with everything put back.
 */
bool updaterApplyAndRelaunch();

/**
 * At start: the save slot an update asked to load (or -1) and the version
 * it updated from, from the note updaterFinish() left in the data folder.
 * Reading it removes the note.
 */
int updaterTakeResume(const std::string &dataDir, std::string *fromVersion);

/** templar --check-update: check now and print what was found. Returns the exit code. */
int updaterCommandLineCheck(const std::string &currentVersion);
/** templar --update: download and put in place the latest release (no restart). Returns the exit code. */
int updaterCommandLineUpdate(const std::string &currentVersion);

} // End of namespace Templar

#endif
