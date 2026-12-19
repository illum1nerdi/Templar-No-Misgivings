/* Templar: No Misgivings
 *
 * The data folder and templar.ini.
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

#include "settings.h"
#include "game/key-bindings.h"
#include "game/movement.h"
#include "game/pad-controls.h"
#include "game/templar-search.h"

#include "common/config-manager.h"
#include "common/formats/ini-file.h"
#include "common/fs.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/textconsole.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef WIN32
#include <direct.h>
#endif

namespace Templar {

#ifdef WIN32
static const char kSep = '\\';
#else
static const char kSep = '/';
#endif

Common::String joinPath(const Common::String &a, const Common::String &b) {
	if (a.empty())
		return b;
	char last = a.lastChar();
	if (last == '/' || last == '\\')
		return a + b;
	return a + kSep + b;
}

static bool dirExists(const Common::String &path) {
	struct stat st;
	return stat(path.c_str(), &st) == 0 && (st.st_mode & S_IFDIR);
}

bool makeDirs(const Common::String &pathIn) {
	Common::String path = pathIn;
	while (path.size() > 1 && (path.lastChar() == '/' || path.lastChar() == '\\'))
		path.deleteLastChar();
	if (path.empty() || dirExists(path))
		return true;
	int cut = MAX<int>((int)path.findLastOf('/'), (int)path.findLastOf('\\'));
	if (cut > 0 && !(cut == 2 && path[1] == ':'))
		makeDirs(Common::String(path.c_str(), cut));
#ifdef WIN32
	_mkdir(path.c_str());
#else
	mkdir(path.c_str(), 0755);
#endif
	return dirExists(path);
}

Common::String resolveDataDir(const Common::String &fromCommandLine) {
	if (!fromCommandLine.empty())
		return fromCommandLine;

	const char *env = getenv("RECOMPLAUNCHER_DATA");
	if (env && *env)
		return env;

	const char *base = SDL_GetBasePath();
	if (base) {
		Common::String portable = Common::String(base) + "portable.txt";
		struct stat st;
		if (stat(portable.c_str(), &st) == 0)
			return Common::String(base) + "data";
	}

	char *pref = SDL_GetPrefPath("Templar", "No Misgivings");
	if (pref) {
		Common::String dir(pref);
		SDL_free(pref);
		return dir;
	}
	return "data";
}

// [settings] keys (RecompLauncher contract) and the config manager keys they map to.
struct SettingKey {
	const char *iniKey;
	const char *confKey;
	const char *type; // "bool" or "int"
	const char *comment;
};

static const SettingKey kSettings[] = {
	{ "fullscreen", "fullscreen", "bool", "Start in full screen (Alt+Enter toggles it while playing). Borderless, filling the desktop;\n"
	                                      "# exclusive only when refresh_rate picks a rate other than the desktop's." },
	{ "high_resolution", "usehighres", "bool", "Render at a higher resolution than the original 640x480." },
	{ "wide_activation", "wide_activation", "bool", "Wake enemies, traps and triggers across the whole view. Off (default) wakes them in a\n"
	                                                  "# 1280x720 area around the centre (the original woke 640x480), so a wider view or zoom shows more\n"
	                                                  "# without waking things early." },
	{ "full_battery_start", "full_battery_start", "bool", "Start a new game with the battery full (2500). Off keeps the original's 2400 from mission 1's start." },
	{ "frame_limiting", "frameLimit", "bool", "Limit the game's speed so it doesn't run too fast." },
	{ "frame_skipping", "frameSkip", "bool", "Skip animation frames when the computer is too slow." },
	{ "camera_with_silencer", "camera_on_player", "bool", "The camera follows the Silencer. Off: the original's camera (holds still, snaps to set\n"
	                                                    "# views in some areas, jumps ahead when he nears the edge of the screen)." },
	{ "camera_smoothing_ms", "camera_smoothing_ms", "int", "How softly the camera moves, in ms (0-1000; about how far behind him it runs).\n"
	                                                    "# It scrolls evenly at the display's rate instead of jumping with his steps, and glides the\n"
	                                                    "# original camera's jumps. 0 = locked to him, or the original camera jumps at once." },
	{ "camera_keep_in_level", "camera_keep_in_level", "bool", "Mothballed experiment, off: keep the camera in the level (it stops scrolling where it\n"
	                                                    "# would show more of what's behind the walls round the Silencer). The camera_edge_ settings tune it." },
	{ "camera_edge_margin", "camera_edge_margin", "int", "Debug, with camera_keep_in_level: how far past what he can see (the floor and walls round him)\n"
	                                                  "# the camera may still look, in world units. Below 0 stops it sooner. Default 0." },
	{ "camera_edge_box", "camera_edge_box", "int", "Debug, with camera_keep_in_level: the tracking box, in percent of the view's width and height. If the\n"
	                                          "# Silencer leaves it the camera follows him whatever the level's edges say. Default 50." },
	{ "camera_edge_box_show", "camera_edge_box_show", "bool", "Debug: draw the tracking box on screen." },
	{ "camera_edge_return_ms", "camera_edge_return_ms", "int", "Debug, with camera_keep_in_level: once an edge stops holding the camera back, it eases back onto the\n"
	                                                      "# Silencer over about this many ms instead of snapping (0 = at once). Default 400." },
	{ "crouch_aim_bonus", "crouch_aim_bonus", "int", "Templar tweak (also in the debug menu): how much steadier the Silencer's aim is while crouched, in percent\n"
	                                              "# (0-200, default 50). His shot spread is divided by 1 + this/100, so 50 leaves two thirds of it.\n"
	                                              "# 0 = the original, where crouching doesn't change his aim." },
	{ "tracer_fade_px", "tracer_fade_px", "int", "Debug menu COMBAT > TRACER FADE-IN: bullet tracers fade in over this many game pixels from the gun's\n"
	                                          "# barrel (0-60, default 20; 0 = no fade)." },
	{ "tracer_length", "tracer_length", "int", "Debug menu COMBAT > TRACER LENGTH: bullet tracer length in percent of the default (20-200, default 100)." },
	{ "bomb_speed", "bomb_speed", "int", "Templar tweak (also in the debug menu): how fast the bombs thrown by the floor-hatch spewer fly,\n"
	                                  "# in percent (30-100, default 100) along the same arc, so they land in the same place. 100 = the original speed." },
	{ "reticle_accuracy", "reticle_accuracy", "bool", "Options > Gameplay > ACCURACY RETICLE (also in the debug menu): the targeting reticle grows when the Silencer's next shot is\n"
	                                              "# unlikely to hit the target and shrinks when it is likely to (range, weapon spread, crouching, target size).\n"
	                                              "# Shown at once, with no lock-on animation. false = the original reticle and its lock-on." },
	{ "reticle_min_size", "reticle_min_size", "int", "With reticle_accuracy: the reticle's size for a sure hit, in percent of the original reticle\n"
	                                              "# once locked on (50-100, default 100: as the original shows it once locked on)." },
	{ "reticle_max_size", "reticle_max_size", "int", "With reticle_accuracy: the reticle's largest size, for a hit chance at or under reticle_max_at,\n"
	                                              "# in percent of the original reticle once locked on (100-300, default 200)." },
	{ "reticle_max_at", "reticle_max_at", "int", "With reticle_accuracy: the hit chance in percent (0-90, default 50) at or under which the reticle is\n"
	                                          "# at its largest. Between this and a sure hit its size follows the chance." },
	{ "reticle_modern_shape", "reticle_modern_shape", "bool", "Options > Gameplay > MODERN RETICLE SHAPE: draw the targeting reticle from shapes in the Silencer's red,\n"
	                                                      "# smooth at any size (default true). false = the original reticle's picture." },
	{ "reticle_opacity", "reticle_opacity", "int", "With reticle_modern_shape: how solid the reticle is drawn, in percent (30-100, default 100)." },
	{ "autosave_minutes", "autosave_minutes", "int", "Autosave every this many minutes of play (0 = off). The last 3 autosaves are kept, apart\n"
	                                              "# from your own saves: each new one pushes the others down and the oldest is dropped." },
	{ "touch_size", "touch_size", "int", "Size of the on-screen touch controls in percent (60-160, default 100)." },
	{ "touch_opacity", "touch_opacity", "int", "Opacity of the on-screen touch controls in percent (20-100, default 100)." },
	{ "pause_on_background", "pause_on_background", "bool", "Open the game menu (pausing the game) when the app goes to the background on a phone or tablet." },
	{ "idle_screen_sleep", "idle_screen_sleep", "int", "Let the screen turn off (and a phone or handheld go to sleep) after this many minutes with no\n"
	                                             "# input at all, following the system's screen timeout (default 5, 0 = keep the screen on)." },
	{ "pause_on_focus_loss", "pause_on_focus_loss", "bool", "Open the game menu (pausing the game) when the game's window loses focus on a PC." },
	{ "update_check", "update_check", "bool", "Look for a newer stable release on GitHub when the game starts and offer it in the menus\n"
	                                       "# (never when RecompLauncher starts the game: it keeps the game up to date itself)." },
	{ "update_skip_version", "update_skip_version", "text", "A version the update prompt was told to SKIP: it isn't offered again (a newer one is)." },
	{ "cheats", "cheat", "bool", "Allow cheats (debug console commands and the cheat menu)." },
	{ "screen_filter", "screen_filter", "text", "How pixels are drawn: clean (sharp), smooth (blended), scanlines, or crt (a 90s PC monitor\n"
	                                              "# at 640x480: fine scanlines, an RGB grille and a little glow). Scanlines and crt want 2 or more screen pixels per game pixel." },
	{ "bfi", "bfi", "bool", "Black frame insertion: each game frame is shown, then a black frame as long, for clearer motion.\n"
	                        "# Needs vsync and a display at a multiple of 60 Hz (60, 120, 240 ...). It flickers 30 times a\n"
	                        "# second: leave it off if flicker bothers you (photosensitive epilepsy)." },
	{ "bfi_boost", "bfi_boost", "bool", "With black frame insertion: brighten the picture to make up for the black frames." },
	{ "refresh_rate", "refresh_rate", "int", "Full screen refresh rate in Hz (one the display offers at its desktop resolution), 0 = the desktop's.\n"
	                                        "# Black frame insertion wants 60, 120 or 240. Windows always run at the desktop's rate." },
	{ "aspect_ratio", "fullscreen_aspect", "text", "Full screen only: the shape the game is drawn in: display (the whole screen), 4:3, 5:4, 3:2,\n"
	                                               "# 16:10, 16:9, 21:9 or 32:9. The rest of the screen is black (pillarboxes at the sides, or bars\n"
	                                               "# above and below for a ratio wider than the screen). Never stretched: pixels stay square." },
	{ "view_zoom", "view_zoom", "text", "How big the game is drawn: 0.5 to 2 in steps of 0.25. 1 = the original's size: 480 game\n"
	                                      "# lines top to bottom, as 640x480 filled the screen's height (3 screen pixels per game pixel\n"
	                                      "# at 1440p, 2.25 at 1080p). A wider screen shows more at the sides; lower shows more, higher less." },
	{ "minimap_zoom", "minimap_zoom", "text", "How big the minimap is drawn, separately from the HUD: 0.5 to 3 in steps of 0.25 (default 1)." },
	{ "hud_zoom", "hud_zoom", "text", "How big the HUD (status bar, pickups) is drawn: 0.5 to 3 in steps of 0.25 (default 1).\n"
	                                    "# 1 is the original's size on the screen (as at zoom 1), whatever the zoom." },
	{ "music_volume", "music_volume", "int", "Music volume, 0-256." },
	{ "sfx_volume", "sfx_volume", "int", "Sound effects volume, 0-256." },
	{ "speech_volume", "speech_volume", "int", "Speech volume, 0-256." },
	{ "mute", "mute", "bool", "Turn all sound off." },
	{ "audio_quality", "audio_quality", "text", "original (the 8-bit samples played as the DOS game did), enhanced (high-quality 48 kHz\n"
	                                             "# resampling and smoother music) or remastered (enhanced, plus samples cleaned of 8-bit hiss,\n"
	                                             "# built once from your own game files and kept in cache/)." },
	{ "music_stereo", "music_stereo", "int", "Spread the music's channels left and right, 0-100 (percent; 0 = the original, all in the middle)." },
	{ "music_reverb", "music_reverb", "bool", "A small, quiet room reverb on the music." },
	{ "instant_falling", "instant_falling", "bool", "The Silencer falls as soon as the floor under him gives way. Off waits about 1.4 s first,\n"
	                                                 "# as the original does." },
	{ "weapon_tweaks", "weapon_tweaks", "bool", "Weapon tweaks and fixes: the SG-A1 shotgun fired crouched waits as long as its pump takes standing\n"
	                                             "# (the original skips the pump crouched and fires about twice as fast). Off: every weapon as the original." },
	{ "aim_mode", "aim_mode", "text", "precise (default: the Silencer's shots leave his gun's barrel and land very close to the aim crosshair,\n"
	                                   "# shotgun blasts in a narrow cone around it) or original (from near his feet, the original's wide spread)." },
	{ "auto_aim", "auto_aim", "bool", "Shots go to the best target ahead, marked by the targeting reticle (the original). Off: no lock-on, no reticle; shots go along the aim crosshair's line, at the height of the first target on it (so short robots and wall turrets can be hit)." },
	{ "bullet_tracers", "bullet_tracers", "bool", "A glowing streak along each bullet the Silencer fires (drawing only). Off: as the original, only the splash where it lands." },
	{ "search_auto_target", "search_auto_target", "bool", "Always mark the nearest item you can search or use. The search button steps through the rest in reach." },
	{ "search_highlight", "search_highlight", "text", "How the search marks an item: outline (traced around the item, the default) or triangles (the game's own marker)." },
	{ "search_outline_color", "search_outline_color", "text", "Colour of the outline highlight: red (Crusader red), yellow, cyan, white, green or magenta." },
	{ "search_sticky_ms", "search_sticky_ms", "int", "How long (in ms, 0-5000) a nearer item must stay nearer before the auto-target moves to it." },
	{ "search_hold_ms", "search_hold_ms", "int", "How long (in ms, 50-3000) the controller's Search / Use button is held to search the marked item. A tap marks the next one." },
	{ "search_press", "search_press", "text", "The controller's Search / Use button: hold (default: a tap marks the next item, a hold searches) or tap (a tap searches, a hold marks the next item)." },
	{ "search_icon", "search_icon", "bool", "While playing with a controller, show the Search / Use button (see-through, with a ring that fills while it is held) on the marked item." },
	{ "button_prompts", "button_prompts", "text", "Controller button prompts: auto (match the controller), xbox, playstation or nintendo." },
	{ "movement", "movement", "text", "How the Silencer moves: modern (quicker stops, starts and turns; tuned in [movement]) or classic (the original)." },
	{ "pad_tank", "pad_tank", "bool", "Tank movement: left/right on the stick turn the Silencer, forward walks the way he faces, back steps back (like the PC arrow keys)." },
	{ "pad_dpad_move", "pad_dpad_move", "bool", "The D-pad moves the Silencer and the left stick presses the D-pad's actions (medikit, items) instead." },
	{ "pad_rumble", "pad_rumble", "int", "Controller rumble when the Silencer is hit or something explodes nearby, 0-100 (percent; 0 = off)." },
	{ "hud_meter_numbers", "hud_meter_numbers", "bool", "Show health and energy as current/max numbers on the HUD meters (drawn wider to fit). Off keeps the original meters." },
	{ "hud_medikit_count", "hud_medikit_count", "bool", "Show the number of medikits carried on the HUD heart." },
	{ "tactical_relative", "tactical_relative", "bool", "Tactical mode (LT held) stick: true = up/down/left/right relative to the Silencer's facing; false (default) = camera relative, he steps the way the stick points on screen." },
	{ "stance_icon", "stance_icon", "bool", "Show the stance icon (walk, run, tactical, crouch) above the bottom left HUD box." },
	{ "stance_icon_border", "stance_icon_border", "int", "Stance icon grey edge outside the figure: 1 (default) or 2 pixels." },
	{ "quick_items_style", "quick_items_style", "text", "D-pad quick items under the minimap: border (default, 1 px black round each icon) or shadow." },
	{ "stance_icon_opacity", "stance_icon_opacity", "int", "Stance icon opacity in percent, 10 to 100 (default 60)." },
	{ "stance_icon_scale", "stance_icon_scale", "int", "Stance icon size in percent of the Silencer's sprite height (default: 77 at 720p and up, 75 below)." },
	{ "minimap", "minimap", "bool", "Show the helmet HUD minimap in a corner of the screen (N, or a controller button, toggles it)." },
	{ "minimap_corner", "minimap_corner", "text", "Where the minimap sits: top_left, top_right, bottom_left or bottom_right." },
	{ "minimap_size", "minimap_size", "text", "How big the minimap is: small, medium or large (each 20% smaller on screens under 720 pixels tall)." },
	{ "minimap_opacity", "minimap_opacity", "int", "How solid the minimap is drawn, 20-100 (percent)." },
	{ "minimap_blips", "minimap_blips", "bool", "Show the people the Silencer can see on the minimap (red for enemies, grey for others)." },
	{ "minimap_fog", "minimap_fog", "bool", "Fog of war: the minimap only shows what the Silencer has seen (walls block his view)." },
	{ nullptr, nullptr, nullptr, nullptr }
};

static const char *kSection = "settings";
// [controller]: one key per in-game controller action (see game/pad-controls.h).
static const char *kPadSection = "controller";
// [controller] layout: 2 since Start opens the game menu and Back/Select the inventory.
static const char *kPadLayoutKey = "layout";
static const int kPadLayout = 6;
// [keyboard]: changed in-game keys only, one line per action (game/key-bindings.h).
static const char *kKeySection = "keyboard";
// [movement]: Modern movement's tuning (game/movement.h; the debug menu changes it).
static const char *kMoveSection = "movement";

static Common::String padConfKey(int action) {
	return Common::String("pad_") + padActionKey(action);
}

Common::String confKeyForSetting(const Common::String &iniKey) {
	for (const SettingKey *k = kSettings; k->iniKey; k++)
		if (iniKey == k->iniKey)
			return k->confKey;
	return iniKey;
}

static bool loadIni(Common::INIFile &ini, const Common::String &path) {
	// Common::File only looks in the search paths; read the absolute path directly.
	Common::FSNode node(Common::Path(path, Common::Path::kNativeSeparator));
	Common::ScopedPtr<Common::SeekableReadStream> in(node.createReadStream());
	return in && ini.loadFromStream(*in);
}

static Common::String iniPath(const Common::String &dataDir) {
	return joinPath(dataDir, "templar.ini");
}

static void writeDefaultIni(const Common::String &path) {
	FILE *f = fopen(path.c_str(), "w");
	if (!f) {
		warning("Could not create %s", path.c_str());
		return;
	}
	fputs("# Templar: No Misgivings settings.\n"
	      "# Values are true/false unless noted. Unknown keys and sections are kept.\n\n", f);
	fprintf(f, "[%s]\n", kSection);
	for (const SettingKey *k = kSettings; k->iniKey; k++) {
		Common::String value = ConfMan.get(k->confKey);
		if (!strcmp(k->type, "bool"))
			value = ConfMan.getBool(k->confKey) ? "true" : "false";
		fprintf(f, "# %s\n%s=%s\n", k->comment, k->iniKey, value.c_str());
	}
	fprintf(f, "\n[%s]\n"
	           "# The controller buttons for each in-game action (Options > Controls changes them too).\n"
	           "# Inputs: a b x y lb rb lt rt ls rs back start dpad_up dpad_down dpad_left dpad_right none\n"
	           "# (Xbox names; a is the bottom face button on every controller). The left stick always\n"
	           "# moves and the right stick always aims.\n", kPadSection);
	fprintf(f, "%s=%d\n", kPadLayoutKey, kPadLayout);
	for (int a = 0; a < kPadActionCount; a++)
		fprintf(f, "%s=%s\n", padActionKey(a), padInputKey(padDefaultBinding(a)));
	fprintf(f, "\n[%s]\n"
	           "# Keyboard keys you changed (Options > Controls > Keyboard keys). Actions not listed\n"
	           "# keep their standard keys. Example: ATTACK=SPACE  or  MAP_SCREEN=S+m\n"
	           "# (several keys: separate them with spaces; S+ shift, C+ ctrl, A+ alt).\n", kKeySection);
	fprintf(f, "\n[%s]\n"
	           "# Tuning for movement=modern (the debug menu changes these too). Speeds are percent.\n", kMoveSection);
	for (const MoveSetting *m = moveSettings(); m->key; m++) {
		const int v = moveSettingValue(*m);
		fprintf(f, "# %s\n%s=%s\n", m->help, m->key, m->kind == kMoveToggle ? (v ? "true" : "false") : Common::String::format("%d", v).c_str());
	}
	fclose(f);
}

void loadSettings(const Common::String &dataDir) {
	Common::String path = iniPath(dataDir);
	struct stat st;
	if (stat(path.c_str(), &st) != 0)
		writeDefaultIni(path);

	Common::INIFile ini;
	ini.allowNonEnglishCharacters();
	ini.suppressValuelessLineWarning();
	if (!loadIni(ini, path)) {
		warning("Could not read %s, using defaults", path.c_str());
		return;
	}
	for (const SettingKey *k = kSettings; k->iniKey; k++) {
		Common::String value;
		if (!ini.getKey(k->iniKey, kSection, value))
			continue;
		int hash = value.findFirstOf('#');
		if (hash >= 0)
			value = Common::String(value.c_str(), hash);
		value.trim();
		if (!strcmp(k->type, "bool")) {
			bool b = false;
			if (!parseBool(value, b)) {
				warning("templar.ini: %s=%s is not true/false", k->iniKey, value.c_str());
				continue;
			}
			ConfMan.setBool(k->confKey, b);
		} else {
			ConfMan.set(k->confKey, value);
		}
	}
	// Settings files from before screen_filter: filtering=true was Smooth.
	{
		Common::String value;
		bool b = false;
		if (!ini.hasKey("screen_filter", kSection) && ini.getKey("filtering", kSection, value) && parseBool(value, b) && b)
			ConfMan.set("screen_filter", "smooth");
	}
	for (int a = 0; a < kPadActionCount; a++) {
		Common::String value;
		if (!ini.getKey(padActionKey(a), kPadSection, value))
			continue;
		int hash = value.findFirstOf('#');
		if (hash >= 0)
			value = Common::String(value.c_str(), hash);
		value.trim();
		value.toLowercase();
		if (padInputFromKey(value) == kPadInputNone && value != "none") {
			warning("templar.ini: [%s] %s=%s is not a controller input", kPadSection, padActionKey(a), value.c_str());
			continue;
		}
		ConfMan.set(padConfKey(a), value);
	}
	// templar.ini's [controller] layout says which default layout the file was
	// written with; move bindings that still have an older default over.
	int layout = 0;
	{
		Common::String v;
		if (ini.getKey(kPadLayoutKey, kPadSection, v))
			layout = atoi(v.c_str());
	}
	// Before layout 2 the game menu was on Back and the loadout on Start. Illuminerdi
	// swapped them (Start: menu, Select/Back: inventory).
	if (layout < 2 && padBinding(kPadMenu) == Common::JOYSTICK_BUTTON_BACK &&
	    padBinding(kPadLoadout) == Common::JOYSTICK_BUTTON_START) {
		ConfMan.set(padConfKey(kPadMenu), padInputKey(Common::JOYSTICK_BUTTON_START));
		ConfMan.set(padConfKey(kPadLoadout), padInputKey(Common::JOYSTICK_BUTTON_BACK));
	}
	// Before layout 3, LB was Next item, RB Next weapon and the D-pad down
	// Medikit. Now LB holsters and RB uses a medikit.
	if (layout < 3) {
		auto is = [](int a, const char *in) {
			return ConfMan.hasKey(padConfKey(a)) && ConfMan.get(padConfKey(a)) == in;
		};
		if (is(kPadNextItem, "lb"))
			ConfMan.set(padConfKey(kPadNextItem), "none");
		if (is(kPadNextWeapon, "rb") && (is(kPadMedikit, "dpad_down") || !ConfMan.hasKey(padConfKey(kPadMedikit)))) {
			ConfMan.set(padConfKey(kPadNextWeapon), "none");
			ConfMan.set(padConfKey(kPadMedikit), "rb");
		}
	}
	// Before layout 4: Y jump, A use, X use item, B roll, RB medikit. Now A
	// jumps, X uses (hold: weapon wheel), B uses the item (hold: item wheel),
	// Y is the medikit (hold: detonate) and Roll has no button. Moved only
	// when all five still had the old defaults, so nothing ends up doubled.
	if (layout < 4) {
		static const struct { int action; const char *from, *to; } kMoves[] = {
			{ kPadJump, "y", "a" }, { kPadUse, "a", "x" }, { kPadUseItem, "x", "b" },
			{ kPadRoll, "b", "none" }, { kPadMedikit, "rb", "y" }
		};
		bool all = true;
		for (const auto &m : kMoves)
			all &= padInputKey(padBinding(m.action)) == Common::String(m.from);
		if (all)
			for (const auto &m : kMoves)
				ConfMan.set(padConfKey(m.action), m.to);
	}
	// Before layout 5 the D-pad had Detonate, Energy cube and Search: it is
	// the quick items now (set from the item wheel). Cleared where they still
	// had those defaults.
	if (layout < 5) {
		static const struct { int action; const char *from; } kClears[] = {
			{ kPadBomb, "dpad_up" }, { kPadEnergyCube, "dpad_left" }, { kPadSearch, "dpad_right" }, { kPadMedikit, "dpad_down" }
		};
		for (const auto &c : kClears)
			if (padInputKey(padBinding(c.action)) == Common::String(c.from))
				ConfMan.set(padConfKey(c.action), "none");
	}
	// Layout 6 added Tactical roll on RB (and moved Detonate to holding
	// Holster). Where RB already does something else, it stays unbound.
	if (layout < 6) {
		for (int a = 0; a < kPadActionCount; a++)
			if (a != kPadTacticalRoll && padBinding(a) == Common::JOYSTICK_BUTTON_RIGHT_SHOULDER)
				ConfMan.set(padConfKey(kPadTacticalRoll), "none");
	}
	// The keymapper reads its changes from the game's config domain (the
	// active one) when the game's keymap is added.
	for (int i = 0; i < keyActionCount(); i++) {
		Common::String value;
		if (!ini.getKey(keyActionId(i), kKeySection, value))
			continue;
		int hash = value.findFirstOf('#');
		if (hash >= 0)
			value = Common::String(value.c_str(), hash);
		value.trim();
		if (!value.empty())
			ConfMan.set(keyConfKey(i), value);
	}
	for (const MoveSetting *m = moveSettings(); m->key; m++) {
		Common::String value;
		if (!ini.getKey(m->key, kMoveSection, value))
			continue;
		int hash = value.findFirstOf('#');
		if (hash >= 0)
			value = Common::String(value.c_str(), hash);
		value.trim();
		value.toLowercase();
		if (m->kind == kMoveToggle)
			ConfMan.setBool(m->key, value == "true" || value == "1" || value == "on" || value == "yes");
		else if (!value.empty())
			ConfMan.setInt(m->key, atoi(value.c_str()));
	}
	moveTuningChanged();
}

void saveSettings(const Common::String &dataDir) {
	Common::String path = iniPath(dataDir);
	Common::INIFile ini;
	ini.allowNonEnglishCharacters();
	ini.suppressValuelessLineWarning();
	loadIni(ini, path);
	for (const SettingKey *k = kSettings; k->iniKey; k++) {
		Common::String value = ConfMan.get(k->confKey);
		if (!strcmp(k->type, "bool"))
			value = ConfMan.getBool(k->confKey) ? "true" : "false";
		ini.setKey(k->iniKey, kSection, value);
	}
	ini.setKey(kPadLayoutKey, kPadSection, Common::String::format("%d", kPadLayout));
	for (int a = 0; a < kPadActionCount; a++)
		ini.setKey(padActionKey(a), kPadSection, padInputKey(padBinding(a)));
	for (int i = 0; i < keyActionCount(); i++) {
		const Common::String key = keyConfKey(i);
		if (ConfMan.hasKey(key)) {
			ini.setKey(keyActionId(i), kKeySection, ConfMan.get(key));
			logEvent("ini [%s] %s=%s", kKeySection, keyActionId(i), ConfMan.get(key).c_str());
		}
		else
			ini.removeKey(keyActionId(i), kKeySection);
	}
	for (const MoveSetting *m = moveSettings(); m->key; m++) {
		const int v = moveSettingValue(*m);
		ini.setKey(m->key, kMoveSection, m->kind == kMoveToggle ? (v ? "true" : "false") : Common::String::format("%d", v));
	}
	ini.removeKey("filtering", kSection); // now screen_filter
	ini.saveToFile(Common::Path(path, Common::Path::kNativeSeparator));
}

} // End of namespace Templar
