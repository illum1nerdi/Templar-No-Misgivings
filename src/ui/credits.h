/* Templar: No Misgivings
 *
 * The Credits menu item: the game's credits, then Templar's.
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

#ifndef TEMPLAR_UI_CREDITS_H
#define TEMPLAR_UI_CREDITS_H

#include "common/str.h"

namespace Templar {

/** The data folder, where CD-only files copied on first use are kept (<data>/cache/cd). */
void setCreditsDataDir(const Common::String &dataDir);

/**
 * Make the game's credits files readable. They are on the game's CD: if they
 * aren't in the game folder they are copied out of a CD image in the game
 * folder or a Steam/GOG install. Returns false, with a message for the
 * player, if they can't be found.
 */
bool findCreditsFiles(Common::String &problem);

/**
 * Open the credits (the game's screens over its credits picture, then
 * Templar's). With reopenMenu the game menu opens again when they end.
 */
bool playCredits(bool reopenMenu);

} // End of namespace Templar

#endif
