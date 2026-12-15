/* Templar: No Misgivings
 *
 * Lettered card readers and keycard pictures. A keycard opens only the card
 * readers with its own door ID, whatever its colour, so readers and the
 * card pictures (pickup notice, loadout) show the ID's letter for the
 * mission (keycardLetter in game/loadout.h). The art is rebuilt at runtime
 * from the game's own shapes: the triangle and its black window give way to
 * a flat plate 3 pixels bigger each way, slanted with the wall, and a 6x10
 * letter in a bright version of the card's colour. Nothing from the game
 * data is stored.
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

#ifndef TEMPLAR_GAME_KEYCARD_ART_H
#define TEMPLAR_GAME_KEYCARD_ART_H

#include "common/scummsys.h"

namespace Ultima {
namespace Ultima8 {
class Item;
}
}

namespace Templar {

/** Whether readers and card pictures show letters (`keycard_letters`, default on). */
bool keycardLettersEnabled();

/**
 * The frame to draw a world item with: for a card reader (0x31d/0x31e,
 * frames 0-3), its lettered frame; any other item keeps its own frame.
 */
uint32 keycardDrawFrame(const Ultima::Ultima8::Item *item);

/**
 * The gump frame of a keycard's picture (gump shape 5) for card colour
 * \p cardFrame (0-3) and door \p id: lettered when letters are on, else the
 * original picture (display frame + colour).
 */
uint16 keycardGumpFrame(uint16 cardFrame, int id);

} // End of namespace Templar

#endif
