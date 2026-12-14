/* Templar: No Misgivings
 *
 * Black frame insertion (Options > Video > Black frame insertion, templar.ini
 * bfi and bfi_boost): the screen shows the picture, then black for as long,
 * 60 times a second, the way a CRT's picture fades between refreshes. Motion
 * looks much clearer on a sample-and-hold LCD or OLED.
 *
 * The strobe runs at 60 Hz, never slower: a 30 Hz strobe (one lit and one
 * black refresh per 30 Hz game frame on a 60 Hz display) is a visible
 * flicker. So BFI needs a display at an even multiple of 60 Hz: 120 Hz (one
 * lit, one black refresh per strobe), 240 Hz (two and two), 360 or 480 Hz
 * (119.88 Hz and the like are fine). Below 120 Hz, or at 144 Hz or 165 Hz
 * (a strobe wouldn't fit a whole number of refreshes and would drift), BFI
 * stays off and the menu says why. Each 30 Hz game frame is strobed twice,
 * as a CRT showed a 30 fps game.
 *
 * The game keeps its own clock (30 game frames, 60 ticks a second, whatever
 * the display does); BFI only decides what each refresh shows. With BFI on
 * the engine presents once per refresh (vsync paces the loop): it paints at
 * the first refresh of every strobe and the others re-show that picture or
 * show black (see bfiStartsStrobe()).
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

/** Strobes per second: one lit and one black stretch each. */
enum { kBfiStrobeHz = 60 };
/** The most refreshes per strobe handled (480 Hz). */
enum { kBfiMaxRefreshes = 8 };

enum BfiProblem {
	kBfiOk = 0,
	kBfiUnknownRate, ///< the display didn't say its refresh rate
	kBfiTooSlow,     ///< under 120 Hz: a black refresh would make a 30 Hz flicker
	kBfiNotMultiple  ///< not an even multiple of 60 Hz (144, 165, 180 Hz ...)
};

/** How BFI fits a display. */
struct BfiPlan {
	BfiProblem problem = kBfiUnknownRate;
	float refreshHz = 0.0f;    ///< as the display reported it (0 = unknown)
	int refreshesPerStrobe = 0; ///< N: refreshes per 60 Hz strobe (0 when !ok())
	int litRefreshes = 0;      ///< N / 2: refreshes showing the picture

	bool ok() const { return problem == kBfiOk; }
};

/**
 * How a display refreshing refreshHz times a second fits a 60 Hz strobe:
 * ok when the rate is within 0.5% of an even multiple of 60 Hz (120, 240,
 * 360 or 480 Hz).
 */
BfiPlan bfiPlan(float refreshHz);

/**
 * Which refresh of the strobe comes next, from how long each present took.
 * A present that spans two or more refreshes (a missed vsync) moves through
 * the pattern as far as the screen did, so the picture stays lit or dark
 * for at most the missed refreshes longer; a late lit present still gets
 * one black refresh after it, and past the last refresh the next strobe
 * starts.
 */
class BfiPacer {
public:
	BfiPacer() { reset(BfiPlan()); }

	/** Start over with a plan (the next present starts a strobe). */
	void reset(const BfiPlan &plan);

	/** The refresh the next present fills: 0 .. refreshesPerStrobe-1. */
	int phase() const { return _phase; }
	/** The next present starts a strobe: paint the game's latest picture. */
	bool startsStrobe() const { return _phase == 0; }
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
	 * ignores it), so the black refreshes aren't where they should be.
	 */
	bool vsyncBroken() const { return _early >= kEarlyLimit; }
	/** Refreshes skipped by late presents since reset(). */
	uint32_t missedRefreshes() const { return _missed; }
	/** Strobes started since reset(). */
	uint32_t strobes() const { return _strobes; }
	const BfiPlan &plan() const { return _plan; }

private:
	enum { kEarlyLimit = 6 };
	BfiPlan _plan;
	int _early;
	int _phase;
	bool _haveLast;
	uint64_t _lastUs;
	uint32_t _missed;
	uint32_t _strobes;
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
/**
 * Android: with BFI on and refresh_rate at DESKTOP, the game asks for the
 * lowest offered rate BFI can use (120 Hz over 240 Hz, for the battery), as
 * Android runs most apps at 60 Hz on a 120 Hz panel unless they ask. The
 * index of that rate, -1 if BFI can use none of them.
 */
int pickBfiRefreshRate(const float *rates, int count);

// The platform layer's BFI state, for the engine and the menus
// (sdl3-system.cpp).

/**
 * BFI is on, working and the game is being played: the engine presents
 * once per refresh (see the top of the file). Menus, the loadout, the map,
 * the item and weapon wheels, terminals, keypads and movies get no black frames.
 */
bool bfiRunning();
/** The engine, every loop: is the game being played (no modal gump: menu, map, wheel, movie ...)? */
void bfiSetGameplay(bool gameplay);
/** While bfiRunning(): the next present starts a strobe (the engine paints). */
bool bfiStartsStrobe();
/** While bfiRunning(): show the next refresh without a new picture from the engine. */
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
