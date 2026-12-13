/* Templar: No Misgivings
 *
 * Keyboard rebinding for the in-game actions (Options > Controls > Keyboard
 * keys). The keys live in the engine's own keymap (the keymapper's game
 * keymap); Templar picks the actions shown, swaps keys between actions, and
 * keeps the changes in templar.ini's [keyboard] section.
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

#ifndef TEMPLAR_GAME_KEY_BINDINGS_H
#define TEMPLAR_GAME_KEY_BINDINGS_H

#include "common/str.h"

namespace Templar {

/** How many actions the keyboard screen lists. */
int keyActionCount();
/** The engine's action id (e.g. "ATTACK"); also the key in templar.ini's [keyboard]. */
const char *keyActionId(int i);
/** Menu label, e.g. "FIRE". */
const char *keyActionLabel(int i);
/** The keys bound to action i, e.g. "SPACE" or "W / KP *"; "NONE" if none. */
Common::String keyBindingName(int i);
/**
 * Bind action i to a key (replacing its keyboard keys; mouse inputs stay).
 * An action that had the key gets action i's old key instead. Returns the
 * index of that other action, or -1. Returns -2 if the key can't be bound.
 */
int keySetBinding(int i, int keycode, int mod);
/** Every listed action back on its standard keys. */
void keyResetBindings();
/** Write the keymap's changes into the game's config domain (templar.ini reads them from there). */
void keySaveBindings();
/** The config key the keymapper keeps action i's inputs under ("keymap_<game>_<ACTION>"). */
Common::String keyConfKey(int i);

// Extra mouse inputs (middle, side buttons, wheel) on in-game actions.
// They live in the same keymap as the keys, so they are saved with them.
int mouseInputCount();
const char *mouseInputLabel(int j);
/** The action index (keyActionId) input j does, or -1 for none. */
int mouseInputAction(int j);
/** Put input j on action i (-1: none), taking it off any other action. */
void mouseSetAction(int j, int i);

} // End of namespace Templar

#endif
