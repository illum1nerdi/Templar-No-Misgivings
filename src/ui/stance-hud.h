/* Templar: No Misgivings
 *
 * Stance icon on the HUD (bottom left, before the status boxes): the
 * Silencer's movement state as a grey outline of his own sprite.
 *
 * Settings (templar.ini): stance_icon (true/false, default true),
 * stance_icon_border (outline width, 1 or 2).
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

#ifndef TEMPLAR_UI_STANCE_HUD_H
#define TEMPLAR_UI_STANCE_HUD_H

#include "game/stance-icon.h"
#include "ultima/ultima8/gumps/gump.h"

namespace Ultima { namespace Ultima8 { class RenderSurface; } }

namespace Templar {

/** stance_icon_border in templar.ini (1 or 2): the white edge outside the figure. */
int stanceIconBorder();

/** stance_icon in templar.ini. */
bool stanceIconOn();

/** The Silencer's stance now (or the one a script forced with "do stance"). */
Stance currentStance();
/** "walk", "run", "tactical", "crouch" or "off" (back to the real one): for test scripts. */
bool forceStance(const char *name);

/**
 * Icon size as a fraction of the Silencer's sprite height: 77% on outputs
 * 720 px tall and up, 75% below (stance_icon_scale overrides it).
 */
void stanceIconScale(int &num, int &den);

/** The icon for a stance at a scale, built from the game's shapes on first use. */
const StanceIcon *stanceIcon(Stance s, int num, int den);

/** The icon for a stance holding a weapon (item shape; 0 = empty-handed), built now. */
// Mockups: which frame of the stance's animation to draw, and how many it has.
void setStanceIconFrame(Stance s, int frame);
void setStanceIconAction(Stance s, unsigned int action);
int stanceAnimFrames(Stance s);
bool buildStanceIcon(Stance s, unsigned int weaponShape, int num, int den, int border, StanceIcon &icon);

/** Largest width and height of the four icons at a scale (the HUD keeps room for the widest). */
void stanceSlotSize(int num, int den, int &w, int &h);

/**
 * Paint the current stance's icon at the top left of owner (the status bar),
 * standing on the bottom of a slotH tall row: plain into surf, or smoothed
 * at screen resolution through the platform layer (displaySetHudImage).
 */
void paintStanceIcon(Ultima::Ultima8::Gump *owner, Ultima::Ultima8::RenderSurface *surf, int slotH, int num, int den);

/**
 * DetPacs placed and waiting (the ones Detonate would set off): how many.
 * Rechecked every few ticks.
 */
int placedBombCount();

/**
 * The placed-bombs indicator: the DetPac icon at half size with a pulsing
 * red glow, the count on top (outlined) and the Detonate button's glyph at
 * its top left (follows remapping). Bottom left corner at x,bottom in the
 * owner's coordinates. Nothing while no bomb is placed.
 */
void paintBombIndicator(Ultima::Ultima8::RenderSurface *surf, int x, int bottom);

} // End of namespace Templar

#endif
