/* Templar: No Misgivings
 *
 * Black frame insertion (Options > Video > Black frame insertion, templar.ini
 * bfi and bfi_boost): every game frame is shown, then the screen goes black
 * for as long again, the way a CRT's picture fades between refreshes. Motion
 * looks much clearer on a sample-and-hold LCD or OLED.
 *
 * The game runs at 30 frames a second, so one game frame lasts N display
 * refreshes (2 at 60 Hz, 4 at 120 Hz, 8 at 240 Hz). The first half of them
 * show the frame and the second half are black: an even 1:1 split. That
 * needs N to be a whole, even number, so the display must run at a multiple
 * of 60 Hz (59.94 Hz and the like are fine). At 144 Hz or 165 Hz a game frame
 * would not fit a whole number of refreshes, the black frames would drift
 * and flicker, so BFI stays off there and the menu says why.
 *
 * While BFI is on, the display paces the game: the engine runs one game
 * frame and paints it at the first refresh of every N, and the other
 * refreshes only re-show that picture or show black (see bfiFrameLocked()).
 * So the follow camera (src/game/smooth-camera.h) is sampled once per game
 * frame, on the lit refresh, and every lit refresh shows the same picture.
 *
 * This file has no SDL or engine dependencies: tests/bfi checks it.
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

#ifndef TEMPLAR_PLATFORM_BFI_H
#define TEMPLAR_PLATFORM_BFI_H

#include <stdint.h>

namespace Templar {

/** Game frames per second: Crusader's animation rate (100 "fast ticks" of 1/3000 s). */
enum { kBfiGameHz = 30 };
/** The most refreshes per game frame handled (480 Hz). */
enum { kBfiMaxRefreshes = 16 };

enum BfiProblem {
	kBfiOk = 0,
	kBfiUnknownRate, ///< the display didn't say its refresh rate
	kBfiTooSlow,     ///< under 60 Hz: no room for a black frame
	kBfiNotMultiple  ///< not a multiple of 60 Hz (144, 165, 90 Hz ...)
};

/** How BFI fits a display. */
struct BfiPlan {
	BfiProblem problem = kBfiUnknownRate;
	float refreshHz = 0.0f;    ///< as the display reported it (0 = unknown)
	int refreshesPerFrame = 0; ///< N: refreshes per game frame (0 when !ok())
	int litRefreshes = 0;      ///< N / 2: refreshes showing the picture

	bool ok() const { return problem == kBfiOk; }
};

/**
 * How a display refreshing refreshHz times a second fits 30 game frames:
 * ok when the rate is within 0.5% of an even multiple of 30 Hz (60, 120,
 * 180, 240 ... up to 480 Hz).
 */
BfiPlan bfiPlan(float refreshHz);

/**
 * Which refresh of the game frame comes next, from how long each present
 * took. A present that spans two or more refreshes (a missed vsync) moves
 * through the pattern as far as the screen did, so the picture stays lit
 * or dark for at most the missed refreshes longer; a late lit present still
 * gets one black refresh after it, and past the last refresh the next game
 * frame starts.
 */
class BfiPacer {
public:
	BfiPacer() { reset(BfiPlan()); }

	/** Start over with a plan (the next present starts a game frame). */
	void reset(const BfiPlan &plan);

	/** The refresh the next present fills: 0 .. refreshesPerFrame-1. */
	int phase() const { return _phase; }
	/** The next present starts a new game frame: run the game and paint. */
	bool startsFrame() const { return _phase == 0; }
	/** The next present shows the picture (else black). */
	bool lit() const { return _phase < _plan.litRefreshes; }

	/**
	 * A present returned at nowUs (any steady clock, microseconds).
	 * Returns how many refreshes it took (1 normally, more after a miss).
	 */
	int presented(uint64_t nowUs);

	/**
	 * Several presents in a row came back much sooner than a refresh: the
	 * display isn't waiting for vsync (a hidden window, or a driver that
	 * ignores it), and pacing the game by presents would run it too fast.
	 */
	bool vsyncBroken() const { return _early >= kEarlyLimit; }
	/** Refreshes skipped by late presents since reset(). */
	uint32_t missedRefreshes() const { return _missed; }
	/** Game frames started since reset(). */
	uint32_t framesStarted() const { return _frames; }
	const BfiPlan &plan() const { return _plan; }

private:
	enum { kEarlyLimit = 6 };
	BfiPlan _plan;
	int _early;
	int _phase;
	bool _haveLast;
	uint64_t _lastUs;
	uint32_t _missed;
	uint32_t _frames;
};

/**
 * The brightness boost for lit frames (bfi_boost): the picture is lit half
 * the time, so it looks half as bright. Each channel is doubled in linear
 * light (sRGB gamma 2.2) and rolled off towards white instead of clipping
 * (y = 2x - x^2), so dark and mid tones get back the brightness BFI took and
 * bright parts keep their detail. Black stays black and white stays white.
 */
void bfiBoostTable(uint8_t table[256]);

/**
 * Refresh rate choices (Options > Video > Refresh rate, templar.ini
 * refresh_rate): the display's full screen modes at the desktop resolution
 * offer these rates. Rounded to whole Hz, without repeats, lowest first;
 * returns how many went to out (at most maxOut).
 */
int refreshRateChoices(const float *rates, int count, int *out, int maxOut);
/**
 * The mode to use for a refresh_rate of wantHz: the index of the rate that
 * rounds to wantHz, the one nearest it if several do (60.00 over 59.94);
 * -1 if none does (0 = the desktop's own mode, also -1).
 */
int pickRefreshRate(const float *rates, int count, int wantHz);

// The platform layer's BFI state, for the engine and the menus
// (sdl3-system.cpp).

/**
 * BFI is on, working and the game is being played: the display paces the
 * game (see the top of the file). Menus, the loadout, the map, the item and
 * weapon wheels, terminals, keypads and movies get no black frames.
 */
bool bfiFrameLocked();
/** The engine, every loop: is the game being played (no modal gump: menu, map, wheel, movie ...)? */
void bfiSetGameplay(bool gameplay);
/** While bfiFrameLocked(): the next present starts a game frame. */
bool bfiStartsFrame();
/** While bfiFrameLocked(): show the next refresh without a new picture from the engine. */
void bfiPresentHeld();
/** The plan for the display the window is on now (refreshHz 0 in headless runs). */
BfiPlan displayBfiPlan();
/** The bfi and bfi_boost settings changed: apply them. */
void displayBfiSettingsChanged();
/** Rates the refresh rate setting can choose, in whole Hz (empty when unknown). */
int displayRefreshRateChoices(int *out, int maxOut);
/** The refresh rate can be chosen now: full screen (or stand-in rates from --refresh-rates). */
bool displayRefreshRateSelectable();
/** Use refresh_rate (0 = the desktop's) for full screen now. */
void displayRefreshRateChanged();
/** The rate the display runs at now, whole Hz (0 = unknown). */
int displayCurrentRefreshHz();

} // End of namespace Templar

#endif
