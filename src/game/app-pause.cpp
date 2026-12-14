/* Templar: No Misgivings
 *
 * Pausing when the app leaves the screen (see app-pause.h).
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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "game/app-pause.h"
#include "game/autosave.h"
#include "game/templar-search.h"

#include "common/config-manager.h"

#include "ultima/ultima8/gumps/menu_gump.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

namespace Templar {

using namespace Ultima::Ultima8;

bool pauseGameWithMenu(const char *why) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !engine->getDesktopGump() || !Kernel::get_instance())
		return false;
	MainActor *av = getMainActor();
	// Only while playing: not on the title screen, not when a menu, dialog,
	// keypad or movie (all modal) is already up, and not in a cutscene,
	// where the menu key skips it.
	if (!av || av->hasActorFlags(Actor::ACT_DEAD))
		return false;
	if (engine->getDesktopGump()->FindGump<ModalGump>())
		return false;
	if (engine->isAvatarInStasis() || engine->isCruStasis())
		return false;
	MenuGump::showMenu();
	logEvent("paused (%s) tick %u", why, Kernel::get_instance()->getTickNum());
	return true;
}

void appEnteringBackground() {
	// Save first: Android may stop the app once it's in the background.
	autosaveOnBackground();
	if (ConfMan.getBool("pause_on_background"))
		pauseGameWithMenu("background");
}

void appFocusLost() {
	if (ConfMan.getBool("pause_on_focus_loss"))
		pauseGameWithMenu("focus lost");
}

} // End of namespace Templar
