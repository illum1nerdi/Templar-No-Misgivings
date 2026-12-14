/* Templar: No Misgivings
 *
 * D-pad quick items: each D-pad direction can hold an inventory item (bound
 * from the item wheel). Pressing the direction in the game makes that item
 * the selected one; it does not use it (the Use item button does).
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

#ifndef TEMPLAR_GAME_QUICK_ITEMS_H
#define TEMPLAR_GAME_QUICK_ITEMS_H

#include "common/scummsys.h"

namespace Common {
class ReadStream;
class WriteStream;
}

namespace Templar {

/** The four slots, in this order. */
enum QuickSlot { kQuickUp, kQuickRight, kQuickDown, kQuickLeft, kQuickSlotCount };

/** The slot for a D-pad input (Common::JOYSTICK_BUTTON_DPAD_*), or -1. */
int quickSlotForInput(int input);
const char *quickSlotName(int slot); // "D-PAD UP"

/** The item shape bound to a slot, or 0. */
uint16 quickSlotShape(int slot);
/** Bind a shape to a slot (0 clears it). A shape is only ever in one slot. */
void quickSetSlot(int slot, uint16 shape);
/** Make the slot's item the selected one if he carries it. True if it was. */
bool quickSelect(int slot);

/** The bindings are kept with the save game (member kQuickSaveMember). */
extern const char *const kQuickSaveMember;
void quickReset();
void quickSave(Common::WriteStream *ws);
void quickLoad(Common::ReadStream *rs);

/** Called every frame before painting: creates or removes the HUD element. */
/** HUD pixels the D-pad cross takes under the minimap (gap included), 0 when it isn't there. */
int quickItemsUnderMapHeight();
void quickItemsFrame();

} // End of namespace Templar

#endif
