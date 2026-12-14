/* Templar: No Misgivings
 *
 * The zoom setting: how many screen pixels each game pixel covers.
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

#ifndef TEMPLAR_PLATFORM_ZOOM_H
#define TEMPLAR_PLATFORM_ZOOM_H

#include "common/str.h"

namespace Templar {

/**
 * Zoom steps are counted in halves: 2 = 1x (the original pixel size),
 * 3 = 1.5x, ... 8 = 4x. kZoomAuto picks a step from the display's DPI.
 */
enum {
	kZoomAuto = 0,
	kZoomMinHalves = 2,
	kZoomMaxHalves = 8
};

/** "auto", "1", "1.5", "2x" ... "4" -> halves (or kZoomAuto). -1 if not a zoom step. */
int parseZoom(const Common::String &s);
/** The ini spelling: "auto", "1", "1.5" ... */
Common::String formatZoom(int halves);
/** The menu spelling: "AUTO", "1X", "1.5X" ... */
Common::String zoomLabel(int halves);

/**
 * Auto zoom for a display whose scale is displayScale (1.0 = 96 dpi, the
 * OS's own measure of pixel density, which it picks from the panel's real
 * DPI). The original ran 640x480 on a 14-15 inch CRT, about 60 pixels per
 * inch; auto picks the step nearest that size, preferring a little smaller,
 * and only going up a step when that is within 5% of the CRT size.
 */
int autoZoomHalves(float displayScale);

/**
 * The step actually used for an output (window or full screen) of outW x
 * outH: the setting (or auto), lowered until the game still gets at least
 * 640x480 game pixels to draw in.
 */
int effectiveZoomHalves(int setting, float displayScale, int outW, int outH);

/*
 * The platform layer's display state, for the engine and the menus.
 * Implemented in sdl3-system.cpp.
 */

/** The size the engine should draw at: the output size divided by the zoom. */
void displayGameViewSize(int &w, int &h);
/** The window (or full screen) size in pixels. */
void displayOutputSize(int &w, int &h);
/** The zoom setting (halves, or kZoomAuto) and the step in use right now. */
int displayZoomSetting();
int displayZoomHalves();
/** The zoom auto picks for this display (whatever the setting): the HUD's 1x. */
int displayReadableZoomHalves();
/** Change the zoom; the engine is told to resize through EVENT_SCREEN_CHANGED. */
void displaySetZoomSetting(int halves);
/** Resize the window (ignored while full screen, which uses the whole display). */
void displaySetWindowSize(int w, int h);

/**
 * A HUD image drawn over the game at the output's own resolution (not
 * zoomed), its top left corner at game pixel (gameX, gameY). It shows only
 * with the game picture it was set with: set it again every frame the game
 * draws that should keep it.
 * pixels are ARGB8888 (alpha 0 = transparent), w * h, rows of pitch pixels.
 * Used for HUD parts smoothed at screen resolution (the stance icon).
 */
void displaySetHudImage(const uint32 *pixels, int w, int h, int pitch, int gameX, int gameY);
/** Output pixels per game pixel (the zoom in use). */
float displayZoom();

} // End of namespace Templar

#endif
