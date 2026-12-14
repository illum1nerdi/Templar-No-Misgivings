/* Templar: No Misgivings
 *
 * Pausing when the app leaves the screen: on Android when it goes to the
 * background (another app, the home button, the screen turning off), and
 * optionally on a PC when the window loses focus. The game menu opens, so
 * the game is paused when the player comes back and resumes from the menu.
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

#ifndef TEMPLAR_GAME_APP_PAUSE_H
#define TEMPLAR_GAME_APP_PAUSE_H

namespace Templar {

/** The app is going to the background (Android): autosave, then pause if
 *  pause_on_background is on (default). */
void appEnteringBackground();
/** The window lost focus (PC): pause if pause_on_focus_loss is on (default off). */
void appFocusLost();
/** Open the game menu if the game is being played and nothing modal is open.
 *  Returns true if it opened. */
bool pauseGameWithMenu(const char *why);

} // End of namespace Templar

#endif
