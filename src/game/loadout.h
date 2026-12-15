/* Templar: No Misgivings
 *
 * The Silencer's loadout (the weapons and equipment he carries) and the
 * storage locker at the rebel base, for the loadout / storage screen.
 *
 * What he carries stays in the engine as before: real items inside the main
 * actor, with the original limits (one of each weapon, 20 clips of each
 * ammo, 10 of most items). The locker is Templar's own: a list of
 * (shape, quality) entries kept in the TPLLOCKER save member. Storing an
 * item records it and destroys the carried item; taking it back creates a
 * new item of that shape and quality.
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

#ifndef TEMPLAR_GAME_LOADOUT_H
#define TEMPLAR_GAME_LOADOUT_H

#include "common/array.h"
#include "common/scummsys.h"
#include "common/str.h"

namespace Common {
class ReadStream;
class WriteStream;
}

namespace Ultima {
namespace Ultima8 {
class Item;
}
}

namespace Templar {

using Ultima::Ultima8::Item;

// Grid sizes. The weapon cells are the HUD's weapon box (108x28).
enum {
	kCarriedWeaponSlots = 14, // 2 x 7: every weapon in the game fits
	kCarriedItemSlots = 12,   // 4 x 3 visible, scrolls if he carries more kinds
	kLockerWeaponSlots = 14,
	kLockerItemSlots = 40,
	kLockerStackMax = 999
};

/** One thing in the locker: a shape and its quality (rounds, clips or count). */
struct StoredItem {
	uint16 shape = 0;
	uint16 quality = 0;
};

struct Locker {
	Common::Array<StoredItem> weapons;
	Common::Array<StoredItem> items;
};

Locker &locker();
void lockerReset();

extern const char *const kLockerSaveMember;
void lockerSave(Common::WriteStream *ws);
void lockerLoad(Common::ReadStream *rs);

/** True on the rebel base map, where the locker can be used. */
bool atRebelBase();

/** The weapons the Silencer carries, in the order he cycles them. */
void carriedWeapons(Common::Array<Item *> &out);
/** Everything else he carries that the item box can show: items, bombs, credits, ammo. */
void carriedItems(Common::Array<Item *> &out);

/** Medikits he carries (all stacks); 0 without a Silencer. */
int medikitCount();
/** How many of a shape he can carry in one stack (the original limits). */
int carryLimit(uint16 shape);
/** The count shown for a stack (clips, items); 0 for a weapon or a one-off. */
int stackCount(uint16 shape, uint16 quality);
/** Ammo clips: shown with a count, but never selected or used by hand. */
bool isAmmo(uint16 shape);
/** True for items that are shown with a count. */
bool isStackable(uint16 shape);

/** Weapon: rounds left in the clip, or -1 for an energy weapon. */
int weaponRounds(const Item *weapon);
/** Clips carried for a weapon's ammo, or -1 for an energy weapon. */
int weaponClips(const Item *weapon);
/** A weapon's numbers from the game data. */
struct WeaponStats {
	int minDamage = 0, maxDamage = 0; // per hit, from its fire type
	int shots = 1;      // projectiles per shot (the shotgun's spread)
	int range = 0;      // fire type range: the radius of its blast (0: none)
	int clipSize = 0;   // rounds per clip (0 for energy weapons)
	int energy = 0;     // energy per shot (energy weapons)
	int shotDelay = 0;  // the data's delay between shots (smaller is faster)
};
bool weaponStats(uint16 shape, WeaponStats &out);

/** The name of a weapon or item from the weapon data ("AR-7", "MEDICAL KIT"). */
Common::String itemName(uint16 shape);
/** Its picture in the HUD: gump shape and frame. False if there is none. */
bool itemIcon(uint16 shape, uint16 &gumpShape, uint16 &gumpFrame);

/**
 * The letter that names a keycard's door ID in the current mission: the
 * IDs of the keycards (0x111) and card readers (0x31d/0x31e) the map places,
 * in order, are A, B, C... (14 at most in No Remorse). '?' for an ID the map
 * doesn't place. Colour alone doesn't tell cards apart: each opens only the
 * doors of its own ID, and the same ID can come in two colours.
 */
char keycardLetter(int id);

void equipWeapon(Item *weapon);
void selectInvItem(Item *item);
/** Use an item from the loadout (a medikit, an energy cube...). */
void useItem(Item *item);
/**
 * Drop a carried weapon at the Silencer's feet, as the Drop weapon key does
 * for the one in his hands (which then switches to the next). Like the
 * original, the pistol can't be dropped below the hardest two difficulties.
 * False if it can't be dropped.
 */
bool canDropWeapon(const Item *weapon);
bool dropCarriedWeapon(Item *weapon);

/**
 * Move count (or all, if count < 0) of a carried weapon or stack to the
 * locker. Returns how many moved (0: the locker is full).
 */
int storeCarried(Item *item, int count);
/**
 * Move count (or all) of locker entry index to the Silencer. Returns how
 * many moved (0: he can't carry it - already has that weapon, or the
 * stack is full).
 */
int takeStored(bool weapon, int index, int count);

} // End of namespace Templar

#endif
