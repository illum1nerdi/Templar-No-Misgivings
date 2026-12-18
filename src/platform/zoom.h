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
#include "platform/zoom-math.h"

namespace Templar {

/** "1", "1.25", "0.5x" ... -> quarters (zoom-math.h). -1 if not a zoom step. */
int parseZoom(const Common::String &s);
/** The ini spelling: "1", "1.25" ... */
Common::String formatZoom(int quarters);
/** The menu spelling: "1X", "1.25X" ... */
Common::String zoomLabel(int quarters);
/** A pixel scale (sixteenths) as the menu shows it: "2.25", "3" ... */
Common::String scaleLabel(int scale16);

/**
 * The first window's size only: how many screen pixels per game pixel a
 * 640x480 window should get on a display whose scale is displayScale (1.0 =
 * 96 dpi), in halves, so it is about as big as 640x480 was on a 14-15 inch
 * CRT (about 60 pixels per inch). The zoom itself follows the window.
 */
int autoZoomHalves(float displayScale);

/*
 * The platform layer's display state, for the engine and the menus.
 * Implemented in sdl3-system.cpp.
 */

/** The size the engine should draw at: the output size divided by the zoom. */
void displayGameViewSize(int &w, int &h);
/** The window (or full screen) size in pixels. */
void displayOutputSize(int &w, int &h);
/** The zoom setting (quarters, 4 = 1x). */
int displayZoomSetting();
/** Screen pixels per game pixel in use right now, in sixteenths. */
int displayZoomScale16();
/** The original's size on this output (sixteenths): the HUD's 1x. */
int displayOriginalScale16();
/** The zoom settings the output draws as asked (outside them it is lowered or raised). */
int displayMaxZoomSetting();
int displayMinZoomSetting();
/** Change the zoom; the engine is told to resize through EVENT_SCREEN_CHANGED. */
void displaySetZoomSetting(int quarters);
/**
 * While a menu is open the zoom is held at 1x or below: menus are laid out
 * for at least 640x480 game pixels, and a zoom over 1x leaves fewer lines.
 */
void displaySetMenuOpen(bool open);
/** Resize the window (ignored while full screen, which uses the whole display). */
void displaySetWindowSize(int w, int h);
/** The display's own size in pixels: WINDOW SIZE offers nothing bigger. 0, 0 if not known. */
void displaySize(int &w, int &h);
/** Full screen aspect ratio (platform/aspect.h index, 0 = the display's) and setting it now. */
int displayAspectRatio();
void displaySetAspectRatio(int index);
bool displayFullscreen();

/**
 * A HUD image drawn over the game at the output's own resolution (not
 * zoomed), its top left corner at game pixel (gameX, gameY). It shows only
 * with the game picture it was set with: set it again every frame the game
 * draws that should keep it.
 * pixels are ARGB8888 (alpha 0 = transparent), w * h, rows of pitch pixels.
 * Used for HUD parts smoothed at screen resolution: one image per slot
 * (kHudImageReticle, kHudImageStance, kHudImageMinimap), drawn in slot
 * order, so the targeting reticle goes under the HUD's own parts.
 */
enum { kHudImageReticle = 0, kHudImageStance = 1, kHudImageMinimap = 2, kHudImageSlots = 3 };
void displaySetHudImage(const uint32 *pixels, int w, int h, int pitch, int gameX, int gameY, int slot = kHudImageStance);
/** Output pixels per game pixel (the zoom in use). */
float displayZoom();

} // End of namespace Templar

#endif
