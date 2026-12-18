/* Templar: No Misgivings
 *
 * Program entry point: command line, data folder, game detection and the
 * engine run loop (the parts of ScummVM's base/main.cpp that Templar needs).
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

#include "platform/sdl3-system.h"
#include "platform/script-probe.h"
#include "platform/touch-controls.h"
#include "platform/android.h"
#include "platform/updater.h"
#include "platform/zoom.h"
#include "game/frame-profile.h"
#include "game/movement.h"
#include "game/pad-controls.h"
#include "game/pad-rumble.h"
#include "settings.h"
#include "audio/remaster.h"
#include "audio/templar-audio.h"
#include "templar-metaengine.h"
#include "prepare.h"
#include "installs.h"
#include "ui/credits.h"
#include "ui/map-rooms.h"
#include "ui/templar-ui.h"
#include "game/templar-search.h"

#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"
#include "backends/keymapper/keymapper.h"
#include "common/config-manager.h"
#include "common/debug-channels.h"
#include "common/fs.h"
#include "common/textconsole.h"
#include "engines/engine.h"
#include "engines/game.h"

#include "ultima/detection.h"
#include "ultima/ultima.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Templar {

enum ExitCode {
	kExitOk = 0,
	kExitError = 1,
	kExitUsage = 2,
	kExitGameDataMissing = 3
};

static const DebugChannelDef kDebugChannels[] = {
	{ Ultima::kDebugPath, "Path", "Pathfinding debug level" },
	{ Ultima::kDebugGraphics, "Graphics", "Graphics debug level" },
	{ Ultima::kDebugVideo, "Video", "Video playback debug level" },
	{ Ultima::kDebugActor, "Actor", "Actor debug level" },
	{ Ultima::kDebugObject, "Object", "Object debug level" },
	{ Ultima::kDebugCollision, "Collision", "Collision debug level" },
	DEBUG_CHANNEL_END
};

static void printUsage() {
	printf(
	"Templar: No Misgivings %s\n"
	"A rebuild of Crusader: No Remorse, based on ScummVM's Ultima 8 engine.\n\n"
	"Usage: templar [options]\n\n"
	"Game and data:\n"
	"  --data=DIR             Settings, saves, logs and the imported game live here\n"
	"  --game-dir=DIR         Play straight from a folder of game files (e.g. the GOG install)\n"
	"  --game-id=ID           remorse (default) or regret\n"
	"  --prepare --game=COPY  Import the game from COPY (Steam or GOG folder, CD folder,\n"
	"                         GAME.GOG, GAME.BIN, .iso or .bin/.cue) into DIR/game,\n"
	"                         without a window. --game=auto: the Steam or GOG install\n"
	"  --find-game            List Steam and GOG installs of the game on this computer\n"
	"  --load-slot=N          Load save slot N at start\n\n"
	"Updates (from the project's GitHub releases; stable releases only):\n"
	"  --check-update         Say whether a newer release is out, then exit\n"
	"  --update               Download the newer release into this copy's folder, then exit\n"
	"                         (the game also offers it in its menus; update_check in templar.ini)\n\n"
	"Display and sound:\n"
	"  --fullscreen / --windowed\n"
	"  --scale=N              Initial window size as a multiple of the game resolution\n"
	"  --resolution=WxH       Window size for this run (e.g. 640x480, 1920x1080)\n"
	"  --display-size=WxH     Pretend the display is WxH pixels (tests): caps the WINDOW SIZE list\n"
	"  --safe-insets=L,T,R,B  Stand-in display cutouts in pixels (tests): the game stays inside\n"
	"  --zoom=Z               Zoom for this run: 0.5 to 2 in steps of 0.25 (1 = the original's size)\n"
	"  --display-scale=F      Pretend the display's scale is F (1.0 = 96 dpi) for the first window size\n"
	"  --refresh-rate=HZ      Pretend the display refreshes HZ times a second (black frame insertion)\n"
	"  --refresh-rates=A,B    Pretend the display's full screen modes offer these rates\n"
	"  --mute                 No sound at all (no audio device is opened)\n\n"
	"Debugging and automated testing:\n"
	"  --headless             No window (SDL dummy video driver); implies --mute\n"
	"  --virtual-time         The game clock only advances when the game waits, so runs\n"
	"                         are repeatable (with a fixed random seed) and go as fast\n"
	"                         as the CPU allows\n"
	"  --play-input=FILE      Replay an input script (see src/platform/input-script.h)\n"
	"  --record-input=FILE    Record keyboard, mouse and controller input to a script\n"
	"  --screenshot-dir=DIR   Where scripted and F12-less screenshots go\n"
	"  --exit-after-frames=N  Quit after N presented frames\n"
	"  --exit-after-ms=N      Quit once the game clock reaches N ms\n"
	"  --dump-gumps=DIR       Write every menu/gump shape and font sample to PNGs in DIR\n"
	"  --set KEY=VALUE        Use a templar.ini setting for this run only (repeatable)\n"
	"  --log-events           Print \"Event:\" lines (search target changes) for tests\n"
	"  --profile=FILE         Write logic/draw time and process count per frame to FILE (TSV)\n"
	"  --storage-anywhere     The loadout screen opens the base locker on any map (tests)\n"
	"  -d N, --debug-level=N  Debug output level (0-11)\n"
	"  --debug-flags=A,B      Engine debug channels: Path,Graphics,Video,Actor,Object,Collision\n"
	"  --help, --version\n\n"
	"Exit codes: 0 normal quit, 1 error, 2 bad command line, 3 game data missing or damaged.\n",
	TEMPLAR_VERSION);
}

static bool takeValue(int &i, int argc, char **argv, const char *name, Common::String &out) {
	const char *a = argv[i];
	size_t n = strlen(name);
	if (strncmp(a, name, n) != 0)
		return false;
	if (a[n] == '=') {
		out = a + n + 1;
		return true;
	}
	if (a[n] == '\0' && i + 1 < argc) {
		out = argv[++i];
		return true;
	}
	return false;
}

struct CommandLine {
	LaunchOptions opts;
	bool prepare = false;
	bool findGame = false;
	bool haveGameCopy = false;
	Common::String gameCopy;
	bool help = false;
	bool version = false;
	bool checkUpdate = false;
	bool update = false;
};

static bool parseCommandLine(int argc, char **argv, CommandLine &cl) {
	LaunchOptions &o = cl.opts;
	for (int i = 1; i < argc; i++) {
		Common::String v;
		const char *a = argv[i];
		if (!strcmp(a, "--help") || !strcmp(a, "-h") || !strcmp(a, "/?")) cl.help = true;
		else if (!strcmp(a, "--version")) cl.version = true;
		else if (!strcmp(a, "--check-update")) cl.checkUpdate = true;
		else if (!strcmp(a, "--update")) cl.update = true;
		else if (!strcmp(a, "--prepare")) cl.prepare = true;
		else if (!strcmp(a, "--find-game")) cl.findGame = true;
		else if (!strcmp(a, "--mute")) o.mute = true;
		else if (!strcmp(a, "--headless")) { o.headless = true; o.mute = true; }
		else if (!strcmp(a, "--windowed")) o.windowed = true;
		else if (!strcmp(a, "--fullscreen")) o.fullscreen = true;
		else if (!strcmp(a, "--virtual-time")) o.virtualTime = true;
		else if (!strcmp(a, "--storage-anywhere")) o.storageAnywhere = true;
		else if (takeValue(i, argc, argv, "--data", v)) o.dataDir = v;
		else if (takeValue(i, argc, argv, "--game-dir", v)) o.gameDir = v;
		else if (takeValue(i, argc, argv, "--game-id", v)) o.gameId = v;
		else if (takeValue(i, argc, argv, "--game", v)) { cl.gameCopy = v; cl.haveGameCopy = true; }
		else if (takeValue(i, argc, argv, "--scale", v)) o.scale = atoi(v.c_str());
		else if (takeValue(i, argc, argv, "--load-slot", v)) o.saveSlot = atoi(v.c_str());
		else if (takeValue(i, argc, argv, "--resolution", v)) {
			if (sscanf(v.c_str(), "%dx%d", &o.width, &o.height) != 2 || o.width < 320 || o.height < 200) {
				fprintf(stderr, "--resolution wants WIDTHxHEIGHT, e.g. 1920x1080\n");
				return false;
			}
		}
		else if (takeValue(i, argc, argv, "--display-size", v)) {
			if (sscanf(v.c_str(), "%dx%d", &o.displayWidth, &o.displayHeight) != 2 || o.displayWidth < 320 || o.displayHeight < 200) {
				fprintf(stderr, "--display-size wants WIDTHxHEIGHT, e.g. 2400x1080\n");
				return false;
			}
		}
		else if (takeValue(i, argc, argv, "--safe-insets", v)) {
			int *in = o.safeInsets;
			if (sscanf(v.c_str(), "%d,%d,%d,%d", &in[0], &in[1], &in[2], &in[3]) != 4 ||
			    in[0] < 0 || in[1] < 0 || in[2] < 0 || in[3] < 0) {
				fprintf(stderr, "--safe-insets wants LEFT,TOP,RIGHT,BOTTOM in pixels, e.g. 96,0,0,0\n");
				return false;
			}
		}
		else if (takeValue(i, argc, argv, "--zoom", v)) {
			if (parseZoom(v) < 0) {
				fprintf(stderr, "--zoom wants 0.5, 0.75, 1, 1.25, 1.5, 1.75 or 2\n");
				return false;
			}
			o.zoom = v;
		}
		else if (takeValue(i, argc, argv, "--display-scale", v)) o.displayScale = (float)atof(v.c_str());
		else if (takeValue(i, argc, argv, "--refresh-rates", v)) o.refreshRates = v;
		else if (takeValue(i, argc, argv, "--refresh-rate", v)) o.bfiRefreshHz = (float)atof(v.c_str());
		else if (takeValue(i, argc, argv, "--dump-gumps", v)) o.dumpGumpsDir = v;
		else if (!strcmp(a, "--log-events")) o.logEvents = true;
		else if (takeValue(i, argc, argv, "--profile", v)) o.profilePath = v;
		else if (takeValue(i, argc, argv, "--set", v)) {
			if (v.findFirstOf('=') <= 0) {
				fprintf(stderr, "--set wants KEY=VALUE, e.g. --set search_highlight=outline\n");
				return false;
			}
			o.setValues.push_back(v);
		}
		else if (takeValue(i, argc, argv, "--play-input", v)) o.scriptPath = v;
		else if (takeValue(i, argc, argv, "--record-input", v)) o.recordPath = v;
		else if (takeValue(i, argc, argv, "--screenshot-dir", v)) o.screenshotDir = v;
		else if (takeValue(i, argc, argv, "--exit-after-frames", v)) o.exitAfterFrames = (uint32)atol(v.c_str());
		else if (takeValue(i, argc, argv, "--exit-after-ms", v)) o.exitAfterMs = (uint32)atol(v.c_str());
		else if (takeValue(i, argc, argv, "--debug-level", v) || takeValue(i, argc, argv, "-d", v)) o.debugLevel = atoi(v.c_str());
		else if (takeValue(i, argc, argv, "--debug-flags", v)) o.debugFlags = v;
		else {
			fprintf(stderr, "Unknown option: %s (try --help)\n", a);
			return false;
		}
	}
	const char *env = getenv("RECOMPLAUNCHER");
	o.underLauncher = env && !strcmp(env, "1");
	env = getenv("RECOMPLAUNCHER_MODE");
	o.bigPicture = env && !strcmp(env, "bigpicture");
	if (o.bigPicture && !o.windowed)
		o.fullscreen = true;
	if (o.gameId.empty())
		o.gameId = "remorse";
	return true;
}

static void registerBaseDefaults() {
	// The subset of ScummVM's Base::registerDefaults() (base/commandLine.cpp) that applies.
	ConfMan.registerDefault("fullscreen", false);
	ConfMan.registerDefault("button_prompts", "auto");
	ConfMan.registerDefault("pad_rumble", 100);
	ConfMan.registerDefault("pad_dpad_move", false);
	ConfMan.registerDefault("pad_tank", false);
	Templar::moveRegisterDefaults();
	ConfMan.registerDefault("filtering", false);
	ConfMan.registerDefault("screen_filter", "clean");
	ConfMan.registerDefault("bfi", false);
	ConfMan.registerDefault("bfi_boost", true);
	ConfMan.registerDefault("refresh_rate", 0);
	ConfMan.registerDefault("view_zoom", "1");
	ConfMan.registerDefault("fullscreen_aspect", "display");
	ConfMan.registerDefault("aspect_ratio", false);
	ConfMan.registerDefault("gfx_mode", "normal");
	ConfMan.registerDefault("render_mode", "default");
	ConfMan.registerDefault("stretch_mode", "default");
	ConfMan.registerDefault("show_fps", false);
	ConfMan.registerDefault("update_check", true);
	ConfMan.registerDefault("update_skip_version", "");
	ConfMan.registerDefault("vsync", true);

	ConfMan.registerDefault("music_volume", 192);
	ConfMan.registerDefault("sfx_volume", 192);
	ConfMan.registerDefault("speech_volume", 192);
	ConfMan.registerDefault("music_mute", false);
	ConfMan.registerDefault("sfx_mute", false);
	ConfMan.registerDefault("speech_mute", false);
	ConfMan.registerDefault("mute", false);
	ConfMan.registerDefault("audio_quality", "remastered");
	ConfMan.registerDefault("music_stereo", 0);
	ConfMan.registerDefault("music_reverb", false);
	ConfMan.registerDefault("multi_midi", false);
	ConfMan.registerDefault("native_mt32", false);
	ConfMan.registerDefault("enable_gs", false);
	ConfMan.registerDefault("midi_gain", 100);
	ConfMan.registerDefault("music_driver", "auto");
	ConfMan.registerDefault("mt32_device", "null");
	ConfMan.registerDefault("gm_device", "auto");
	ConfMan.registerDefault("opl_driver", "auto");

	ConfMan.registerDefault("path", Common::Path());
	ConfMan.registerDefault("platform", Common::kPlatformDOS);
	ConfMan.registerDefault("language", "en");
	ConfMan.registerDefault("subtitles", false);
	ConfMan.registerDefault("save_slot", -1);
	ConfMan.registerDefault("autosave_period", 0); // the game has its own saves
	ConfMan.registerDefault("talkspeed", 60);
	ConfMan.registerDefault("copy_protection", false);

	ConfMan.registerDefault("joystick_num", 0);
	ConfMan.registerDefault("confirm_exit", false);
	ConfMan.registerDefault("gui_return_to_launcher_at_exit", false);
	ConfMan.registerDefault("enable_unsupported_game_warning", false);
}

static void setupKeymapper(OSystem &system) {
	Common::Keymapper *mapper = system.getEventManager()->getKeymapper();
	mapper->clear();
	mapper->registerHardwareInputSet(system.getHardwareInputSet(), system.getKeymapperDefaultBindings());
	Common::Keymap *global = system.getEventManager()->getGlobalKeymap();
	if (global) {
		mapper->addGlobalKeymap(global);
		// ScummVM's global keymap puts its main menu on Start and a virtual
		// mouse on the left stick and right shoulder. Templar's menus use the
		// controller directly, so the global keymap keeps only its keyboard keys.
		for (Common::Action *act : global->getActions()) {
			for (const Common::String &input : act->getDefaultInputMapping()) {
				if (input.hasPrefix("JOY_")) {
					global->unregisterMapping(act);
					break;
				}
			}
		}
	}
	for (auto &km : system.getGlobalKeymaps())
		mapper->addGlobalKeymap(km);
}

static void reportFatal(const LaunchOptions &o, const Common::String &msg) {
	fprintf(stderr, "%s\n", msg.c_str());
	if (!o.headless && !o.underLauncher)
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Templar: No Misgivings", msg.c_str(), nullptr);
}

static Common::String g_settingsDir;
static int g_argc = 0;
static char **g_argv = nullptr; // for the restart after an update

// Called by the in-game options menu when it closes, so changes survive a crash.
// Launch-only overrides (--mute) are kept out of the saved file.
static void saveSettingsFromMenu() {
	Common::ConfigManager::Domain *transient = ConfMan.getDomain(Common::ConfigManager::kTransientDomain);
	bool hadMute = transient && transient->contains("mute");
	Common::String mute = hadMute ? transient->getVal("mute") : Common::String();
	if (hadMute)
		transient->erase("mute");
	saveSettings(g_settingsDir);
	ConfMan.flushToDisk();
	if (hadMute)
		transient->setVal("mute", mute);
}

static int runGame(CommandLine &cl) {
	LaunchOptions &o = cl.opts;

	OSystem_SDL3 *system = new OSystem_SDL3(o);
	g_system = system;

	registerBaseDefaults();
	registerEngineDefaults();
	ConfMan.loadDefaultConfigFile(Common::Path());

	gDebugLevel = o.debugLevel;
	DebugMan.addAllDebugChannels(kDebugChannels);
	if (!o.debugFlags.empty()) {
		Common::String flags = o.debugFlags;
		for (char &c : flags)
			if (c == ';')
				c = ',';
		int start = 0;
		while (start <= (int)flags.size()) {
			int comma = flags.find(',', start);
			if (comma < 0)
				comma = flags.size();
			Common::String name(flags.c_str() + start, comma - start);
			if (!name.empty() && !DebugMan.enableDebugChannel(name))
				warning("Unknown debug channel '%s'", name.c_str());
			start = comma + 1;
		}
	}

	// Find the game.
	Common::String gameDirStr = !o.gameDir.empty() ? o.gameDir : joinPath(o.dataDir, "game");
	Common::FSNode gameDir(Common::Path(gameDirStr, Common::Path::kNativeSeparator));
	Common::String file, md5;
	const Ultima::UltimaGameDescription *desc = detectGame(gameDir, o.gameId, &file, &md5);
	// Android has no command line: ask for the player's copy with the file picker.
	while (!desc && o.gameDir.empty() && androidImportGame(o.dataDir, o.gameId)) {
		gameDir = Common::FSNode(Common::Path(gameDirStr, Common::Path::kNativeSeparator));
		desc = detectGame(gameDir, o.gameId, &file, &md5);
	}
	// Nothing imported yet: set up from a Steam or GOG install on this computer.
	// Not under RecompLauncher (it runs --prepare itself) or in headless test runs.
	std::vector<InstalledCopy> storeCopies;
	if (!desc && o.gameDir.empty() && file.empty())
		storeCopies = findInstalledCopies(o.gameId.c_str());
	if (!desc && !storeCopies.empty() && !o.headless && !o.underLauncher) {
		for (const auto &c : storeCopies) {
			printf("Importing the game from your %s copy in %s\n", c.store.c_str(), c.path.u8string().c_str());
			fflush(stdout);
			if (runPrepare(o.dataDir, Common::String(c.path.u8string().c_str()), o.gameId) != 0)
				continue;
			gameDir = Common::FSNode(Common::Path(gameDirStr, Common::Path::kNativeSeparator));
			desc = detectGame(gameDir, o.gameId, &file, &md5);
			if (desc)
				break;
		}
	}
	// A CD image (GAME.GOG, GAME.BIN, .iso) dropped into the game folder: extract it there.
	// Store installs go first: GOG's installed files are version 1.21, its GAME.GOG is 1.01.
	Common::String imageName, imageProblem;
	if (!desc && o.gameDir.empty() && file.empty() && !o.underLauncher)
		imageName = findDiscImageIn(gameDirStr);
	if (!imageName.empty()) {
		printf("Setting up the game from %s in %s\n", imageName.c_str(), gameDirStr.c_str());
		fflush(stdout);
		static Common::String lastMessage;
		lastMessage.clear();
		g_prepareMessageHook = [](const char *text) { lastMessage = text; };
		if (runPrepare(o.dataDir, Common::String(), o.gameId) == 0) {
			gameDir = Common::FSNode(Common::Path(gameDirStr, Common::Path::kNativeSeparator));
			desc = detectGame(gameDir, o.gameId, &file, &md5);
		} else {
			imageProblem = lastMessage;
			if (imageProblem.hasPrefix("wrong-input game "))
				imageProblem = Common::String(imageProblem.c_str() + strlen("wrong-input game "));
		}
		g_prepareMessageHook = nullptr;
	}
	if (!desc) {
		Common::String msg;
		if (!imageProblem.empty())
			msg = Common::String::format("Could not set up the game from %s in %s:\n%s",
			      imageName.c_str(), gameDirStr.c_str(), imageProblem.c_str());
		else if (!gameDir.isDirectory() && !storeCopies.empty())
			msg = Common::String::format("The game's files were not found in %s.\n"
			      "Your %s copy is in %s: import it with templar --prepare --game=auto",
			      gameDirStr.c_str(), storeCopies[0].store.c_str(), storeCopies[0].path.u8string().c_str());
		else if (!gameDir.isDirectory())
			msg = Common::String::format("The game's files were not found in %s.\n"
			      "Import your copy with: templar --prepare --game=<Steam or GOG folder, CD folder, GAME.GOG,\n"
			      "GAME.BIN or .iso> (--game=auto finds a Steam or GOG install)\n"
			      "or play from a folder with --game-dir=<folder>.", gameDirStr.c_str());
		else if (file.empty())
			msg = Common::String::format("%s does not hold Crusader's files (no usecode/eusecode.flx).\n"
			      "Put your GOG or Steam install's files there, or its CD image (GAME.GOG, GAME.BIN or an .iso),\n"
			      "or import your copy with: templar --prepare --game=<folder or CD image>.", gameDirStr.c_str());
		else
			msg = Common::String::format("%s is not a version of Crusader that this build knows (%s %s).",
			      gameDirStr.c_str(), file.c_str(), md5.c_str());
		reportFatal(o, msg);
		delete system;
		g_system = nullptr;
		return kExitGameDataMissing;
	}
	debug("Game: %s in %s", describeGame(desc).c_str(), gameDirStr.c_str());

	const Common::String target = desc->desc.gameId;
	if (!ConfMan.hasGameDomain(target))
		ConfMan.addGameDomain(target);
	ConfMan.setActiveDomain(target);
	ConfMan.set("gameid", target);
	ConfMan.setPath("path", gameDir.getPath());
	ConfMan.set("description", describeGame(desc));
	ConfMan.set("language", Common::getLanguageCode(desc->desc.language));
	// Restarted by an update: load the autosave it took (unless --load-slot says otherwise).
	{
		std::string updatedFrom;
		const int resumeSlot = updaterTakeResume(o.dataDir.c_str(), &updatedFrom);
		if (resumeSlot >= 0 && o.saveSlot < 0) {
			o.saveSlot = resumeSlot;
			// Straight back into the mission: no intro movies first.
			ConfMan.setBool("skip_intro", true, Common::ConfigManager::kTransientDomain);
		}
		if (!updatedFrom.empty())
			ConfMan.set("templar_updated_from", updatedFrom.c_str(), Common::ConfigManager::kTransientDomain);
	}
	if (o.saveSlot >= 0)
		ConfMan.setInt("save_slot", o.saveSlot, Common::ConfigManager::kTransientDomain);
	if (o.mute)
		ConfMan.setBool("mute", true, Common::ConfigManager::kTransientDomain);
	// Repeatable runs (tests): a fixed random seed too, not the time of day.
	if (o.virtualTime && !ConfMan.hasKey("random_seed"))
		ConfMan.setInt("random_seed", 12345, Common::ConfigManager::kTransientDomain);
	// ...and the same version tag on the main menu whatever the version (screenshot hashes).
	if (o.virtualTime)
		ConfMan.setBool("fixed_version_tag", true, Common::ConfigManager::kTransientDomain);

	loadSettings(o.dataDir);
	g_settingsDir = o.dataDir;
	setCreditsDataDir(o.dataDir);
	Templar::roomsSetDataDir(o.dataDir);
	Templar::g_saveSettingsHook = saveSettingsFromMenu;
	if (o.width > 0) {
		ConfMan.setInt("width", o.width, Common::ConfigManager::kTransientDomain);
		ConfMan.setInt("height", o.height, Common::ConfigManager::kTransientDomain);
	}
	if (!o.zoom.empty())
		ConfMan.set("view_zoom", o.zoom, Common::ConfigManager::kTransientDomain);
	// --fullscreen / --windowed win over the setting (the engine applies
	// "fullscreen" when it starts, which would otherwise undo them).
	if (o.windowed || o.fullscreen)
		ConfMan.setBool("fullscreen", !o.windowed, Common::ConfigManager::kTransientDomain);
	if (o.storageAnywhere)
		ConfMan.setBool("templar_storage_anywhere", true, Common::ConfigManager::kTransientDomain);
	if (!o.dumpGumpsDir.empty())
		ConfMan.set("templar_dump_gumps", o.dumpGumpsDir, Common::ConfigManager::kTransientDomain);
	Templar::g_logEvents = o.logEvents;
	Templar::g_checkProcessIndex = getenv("TEMPLAR_CHECK_PROCESS_INDEX") != nullptr;
	Templar::profileOpen(o.profilePath);
	for (const Common::String &kv : o.setValues) {
		const int eq = kv.findFirstOf('=');
		ConfMan.set(confKeyForSetting(Common::String(kv.c_str(), eq)), kv.c_str() + eq + 1, Common::ConfigManager::kTransientDomain);
	}

	// Audio quality; the remastered samples are built once (a few seconds, on a
	// background thread) the first time the game starts with sound.
	Templar::reloadAudioSettings();
	Templar::startRemaster(gameDirStr.c_str(), joinPath(joinPath(o.dataDir, "cache"), "remaster-audio.bin").c_str(),
		!o.mute && Templar::audioSettings().quality == Templar::kAudioRemastered);

	g_scriptProbe = probeControlledActor;
	g_scriptOpen = scriptOpenDialog;
	g_padRumbleHook = sdl3RumbleAllPads;
	g_touchGameplayProbe = padGameplayActive;
	g_touchLookProbe = [](int &size, int &opacity) {
		size = ConfMan.hasKey("touch_size") ? ConfMan.getInt("touch_size") : 100;
		opacity = ConfMan.hasKey("touch_opacity") ? ConfMan.getInt("touch_opacity") : 100;
	};
	g_touchControlsOn = touchControlsWanted();
	system->initBackend();
	setupKeymapper(*system);

	// Newer releases on GitHub (src/platform/updater.h): checked on a thread of its own.
	{
		// Test runs never check, unless a test points the checker at its own server.
		const bool testRun = (o.headless || o.virtualTime || !o.scriptPath.empty() || !o.recordPath.empty() ||
		                      o.exitAfterFrames > 0 || o.exitAfterMs > 0) && !getenv("TEMPLAR_UPDATE_URL");
		const std::string blocked = updaterBlockedReason(o.underLauncher, testRun);
		UpdaterConfig uc;
		uc.dataDir = o.dataDir.c_str();
		uc.currentVersion = TEMPLAR_VERSION;
		uc.enabled = blocked.empty() && ConfMan.getBool("update_check");
		uc.skipVersion = ConfMan.get("update_skip_version").c_str();
		uc.argc = g_argc;
		uc.argv = g_argv;
		if (!blocked.empty())
			debug("Update check off: %s", blocked.c_str());
		updaterStart(uc);
	}

	CrusaderMetaEngine metaEngine;
	DetectedGame detected("ultima", target, describeGame(desc), desc->desc.language, desc->desc.platform);
	Engine *engine = nullptr;
	Common::Error err = metaEngine.createInstance(system, &engine, detected, desc);
	if (err.getCode() != Common::kNoError || !engine) {
		reportFatal(o, Common::String::format("Could not start the engine: %s", err.getDesc().c_str()));
		return kExitError;
	}
	engine->setMetaEngine(&metaEngine);
	system->setWindowCaption(Common::U32String(desc->gameId == Ultima::GAME_CRUSADER_REG
		? "Templar: No Misgivings - Crusader: No Regret" : "Templar: No Misgivings"));
	engine->initializePath(gameDir);

	Common::Keymapper *keymapper = system->getEventManager()->getKeymapper();
	for (auto &km : metaEngine.initKeymaps(target.c_str()))
		keymapper->addGameKeymap(km);

	system->applyBackendSettings();
	system->engineInit();
	system->getEventManager()->purgeKeyboardEvents();
	system->getEventManager()->purgeMouseEvents();

	Common::Error result = engine->run();
	Templar::profileClose();

	system->engineDone();
	keymapper->cleanupGameKeymaps();
	delete engine;
	SearchMan.clear();

	// The game's own options menu may have changed settings.
	ConfMan.removeKey("mute", Common::ConfigManager::kTransientDomain);
	ConfMan.removeKey("width", Common::ConfigManager::kTransientDomain);
	ConfMan.removeKey("height", Common::ConfigManager::kTransientDomain);
	ConfMan.removeKey("view_zoom", Common::ConfigManager::kTransientDomain);
	ConfMan.removeKey("fullscreen", Common::ConfigManager::kTransientDomain);
	for (const Common::String &kv : o.setValues)
		ConfMan.removeKey(confKeyForSetting(Common::String(kv.c_str(), kv.findFirstOf('='))), Common::ConfigManager::kTransientDomain);
	saveSettings(o.dataDir);
	ConfMan.flushToDisk();
	Templar::waitForRemaster();

	int code = kExitOk;
	if (result.getCode() != Common::kNoError) {
		warning("The game stopped with an error: %s", result.getDesc().c_str());
		code = (result.getCode() == Common::kPathDoesNotExist || result.getCode() == Common::kNoGameDataFoundError)
		       ? kExitGameDataMissing : kExitError;
	}

	if (code == kExitOk && scriptFailures() > 0) {
		warning("%d input script check(s) failed", scriptFailures());
		code = kExitError;
	}
	system->destroy();
	g_system = nullptr;
	return code;
}

} // End of namespace Templar

#ifdef WIN32
// templar.exe is a GUI program (no console window for players). When it is
// started from a terminal, write to that terminal; when the launcher pipes
// its output, the inherited handles are used as they are.
static void attachParentConsole() {
	HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
	if (out && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN)
		return;
	if (AttachConsole(ATTACH_PARENT_PROCESS)) {
		freopen("CONOUT$", "w", stdout);
		freopen("CONOUT$", "w", stderr);
	}
}
#endif

int main(int argc, char **argv) {
	using namespace Templar;
#ifdef WIN32
	attachParentConsole();
#endif

	CommandLine cl;
	if (!parseCommandLine(argc, argv, cl))
		return kExitUsage;
	g_argc = argc;
	g_argv = argv;
	if (cl.help) {
		printUsage();
		return kExitOk;
	}
	if (cl.version) {
		printf("templar %s (ScummVM %s)\n", TEMPLAR_VERSION, SCUMMVM_UPSTREAM_COMMIT);
		return kExitOk;
	}

	if (cl.checkUpdate)
		return updaterCommandLineCheck(TEMPLAR_VERSION);
	if (cl.update)
		return updaterCommandLineUpdate(TEMPLAR_VERSION);

	if (cl.findGame) {
		std::vector<InstalledCopy> found = findInstalledCopies(cl.opts.gameId.c_str());
		for (const auto &c : found)
			printf("found %s %s\n", c.store.c_str(), c.path.u8string().c_str());
		if (found.empty())
			printf("No Steam or GOG install of the game was found.\n");
		return found.empty() ? kExitGameDataMissing : kExitOk;
	}

	cl.opts.dataDir = resolveDataDir(cl.opts.dataDir);
	if (!makeDirs(cl.opts.dataDir)) {
		fprintf(stderr, "Can't create the data folder %s\n", cl.opts.dataDir.c_str());
		return kExitError;
	}
	makeDirs(joinPath(cl.opts.dataDir, "saves"));
	makeDirs(joinPath(cl.opts.dataDir, "logs"));
	makeDirs(joinPath(cl.opts.dataDir, "cache"));
	androidInstallSupportFiles(cl.opts.dataDir);

	if (cl.prepare)
		return runPrepare(cl.opts.dataDir, cl.haveGameCopy ? cl.gameCopy : Common::String(), cl.opts.gameId);

	const int code = runGame(cl);
	// UPDATE in the menus: the engine is down, so put the new version's files
	// in place and start it (it loads the autosave taken just before).
	if (updaterRestartPending() && !updaterApplyAndRelaunch())
		fprintf(stderr, "The update couldn't be finished; this version stays.\n");
	updaterShutdown();
	return code;
}
