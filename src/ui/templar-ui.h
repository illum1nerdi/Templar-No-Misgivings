/* Templar: No Misgivings
 *
 * Entry points from the engine (behind #ifdef TEMPLAR) into Templar's own
 * user interface code in src/ui/.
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

#ifndef TEMPLAR_UI_TEMPLAR_UI_H
#define TEMPLAR_UI_TEMPLAR_UI_H

#include "common/events.h"
#include "common/rect.h"
#include "common/str.h"

namespace Ultima {
namespace Ultima8 {
class Gump;
class RenderSurface;
}
}

namespace Templar {

/** The game menu (replaces CruMenuGump). */
void openMainMenu();
/** The difficulty choice at the start of a new game (replaces DifficultyGump). */
void openDifficultyMenu();
/**
 * Called by the start process (StartCrusaderProcess) while no menu is open:
 * true once a difficulty has been chosen. Until then it opens the main menu
 * (at boot) or the difficulty choice (a new game from the game menu).
 */
bool startMenuDone();
/** The save or load screen on its own (the save/load hotkeys). */
void openSaveLoadMenu(bool save);
/** "Quit the game?" over the paused game (replaces QuitGump). */
void verifyQuit();
/**
 * The loadout grid (the weapons and equipment he carries). On the rebel
 * base it opens with the storage locker beside it.
 */
void openLoadout();
/** The full map screen: the level as far as he has seen it (fog of war). */
void openMapScreen();

/** True in builds with the debug menu (TEMPLAR_DEBUG_MENU; every build but releases). */
extern const bool kDebugMenuBuilt;
/**
 * The debug menu (movement tuning) over the game: L3 + R3, or Ctrl+Alt+D. Does
 * nothing in release builds or when a menu or dialog is already open.
 */
bool openDebugMenu();
/** Open the debug menu, or close it when it is the screen showing. */
bool toggleDebugMenu();
/** True while the debug menu is the screen showing. */
bool debugMenuShowing();

/** The item wheel (hold the Use item button): pick the active item. */
void openItemWheel();
/** The weapon wheel (hold the Use button): pick the weapon in hand. */
void openWeaponWheel();
/**
 * Controller and mouse wheel events the engine doesn't handle itself.
 * Returns true if the event was used.
 */
bool handleEngineEvent(const Common::Event &event, Ultima::Ultima8::Gump *modal);
/**
 * Set by the platform layer: whether the last input came from a controller.
 * Menus opened by a game action (Start) show controller prompts from the start.
 */
extern bool g_lastInputWasPad;
/** Set by the platform layer: on-screen touch controls are in use (Options > Controls shows their size and opacity). */
extern bool g_touchControlsOn;

/** Which controller's button art the prompts show. */
enum PadStyle { kPadXbox, kPadPlayStation, kPadNintendo };
/** The style of the controller used last (set by the backend). */
extern PadStyle g_detectedPadStyle;
/** The style to draw: the "button_prompts" setting, or the detected one on "auto". */
PadStyle padStyle();
/** Set by the launcher: writes templar.ini (called when the options close). */
extern void (*g_saveSettingsHook)();

/**
 * Controller help for the engine's keypad (KeypadGump): a frame around the
 * selected button (sel, in the keypad's coordinates) and the button prompts
 * centred on cx with their top at y.
 */
void paintKeypadPad(Ultima::Ultima8::RenderSurface *surf, const Common::Rect &sel, int cx, int y);
/**
 * Controller prompts for a computer terminal (ComputerGump). state: 0 text
 * still typing (A skips), 1 another page waits (A: more), 2 last page (A: done).
 */
void paintTerminalPad(Ultima::Ultima8::RenderSurface *surf, int cx, int y, int state);
/**
 * A controller input's button prompt (game/pad-controls.h input values) with
 * its top-left at x,y in the surface's current coordinates: the face and
 * shoulder buttons and Start as drawn in the menus, anything else as a cap
 * with its name.
 */
void paintInputGlyph(Ultima::Ultima8::RenderSurface *surf, int x, int y, int input);
/**
 * paintInputGlyph for a HUD box whose button has a hold job (action): a ring
 * round the glyph fills while it is held. roundBumpers: LB/RB drawn as round
 * buttons.
 */
void paintInputGlyphHold(Ultima::Ultima8::RenderSurface *surf, int x, int y, int input, int action, bool roundBumpers = false);
/** search_icon in templar.ini (Options > Gameplay > SEARCH ICON), default on. */
bool searchIconOn();
/**
 * The search prompt on the marked item: the Search / Use button's glyph,
 * see-through, centred on cx,cy (the surface's current coordinates), with a
 * ring that fills while the button is held. Only while the controller was
 * used last and SEARCH ICON is on.
 */
void paintSearchIcon(Ultima::Ultima8::RenderSurface *surf, int cx, int cy);
/** bullet_tracers in templar.ini (Options > Gameplay > BULLET TRACERS), default on. */
bool bulletTracersOn();
/**
 * The Silencer's bullet tracers (game/bullet-tracers.h) over the game map:
 * camera cx,cy,cz is the world point drawn at the surface's 0,0, tick the
 * logic time being shown (fractional kernel ticks).
 */
void paintBulletTracers(Ultima::Ultima8::RenderSurface *surf, int32 cx, int32 cy, int32 cz, double tick);
/** What the last keypad closed with (-1 cancelled, -2 none yet); for test scripts. */
extern int g_lastKeypadResult;

/** What a save is called in the save/load lists, e.g. "Map 3, LOOSE CANNON". */
Common::String currentSaveDescription();

/** --dump-gumps: write every gump shape and font sample to PNGs in dir. */
void dumpGumpShapes(const Common::String &dir);

} // End of namespace Templar

#endif
