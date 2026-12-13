/* Templar: No Misgivings
 *
 * Rotating autosaves in the game (see autosave.h).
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

#include "game/autosave.h"
#include "game/templar-search.h"
#include "ui/templar-ui.h"

#include "common/config-manager.h"
#include "common/savefile.h"
#include "common/system.h"

#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

namespace Templar {

using namespace Ultima::Ultima8;

static AutosaveTimer g_timer;

// Play since the last autosave that the app going to the background needs
// before it takes one (switching apps back and forth shouldn't push the
// older autosaves out).
static const uint32_t kBackgroundMinTicks = 30 * Kernel::TICKS_PER_SECOND;

static uint32_t periodTicks() {
	if (ConfMan.hasKey("autosave_seconds")) {
		const int s = ConfMan.getInt("autosave_seconds");
		if (s > 0)
			return (uint32_t)s * Kernel::TICKS_PER_SECOND;
	}
	const int m = ConfMan.hasKey("autosave_minutes") ? ConfMan.getInt("autosave_minutes") : 5;
	return m > 0 ? (uint32_t)m * 60 * Kernel::TICKS_PER_SECOND : 0;
}

namespace {
class SaveManagerSlots : public AutosaveSlots {
public:
	SaveManagerSlots() : _sfm(g_system->getSavefileManager()) {}
	bool exists(int slot) override { return _sfm->exists(name(slot)); }
	bool remove(int slot) override { return _sfm->removeSavefile(name(slot)); }
	bool rename(int from, int to) override { return _sfm->renameSavefile(name(from), name(to)); }

private:
	static Common::String name(int slot) { return g_engine->getSaveStateName(slot); }
	Common::SaveFileManager *_sfm;
};
} // namespace

void autosaveReset() {
	g_timer.reset();
}

bool autosaveNow(const char *why) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !engine->canSaveGameStateCurrently())
		return false;
	SaveManagerSlots slots;
	const int slot = rotateAutosaves(slots);
	const Common::Error err = engine->saveGameState(slot, currentSaveDescription(), true);
	g_timer.saved();
	if (err.getCode() != Common::kNoError) {
		warning("Autosave failed: %s", err.getDesc().c_str());
		return false;
	}
	logEvent("autosave (%s) tick %u", why, Kernel::get_instance()->getTickNum());
	return true;
}

void autosaveFrame() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Kernel *kernel = Kernel::get_instance();
	MainActor *av = getMainActor();
	if (!engine || !kernel || !av)
		return;
	AutosaveFrame f;
	f.tick = kernel->getTickNum();
	f.paused = kernel->isPaused();
	f.canSave = !f.paused && engine->canSaveGameStateCurrently();
	f.falling = av->getGravityPID() != 0;
	f.hp = av->getHP();
	if (g_timer.update(f, periodTicks()))
		autosaveNow("timer");
}

void autosaveOnBackground() {
	if (g_timer.played() < kBackgroundMinTicks)
		return;
	if (periodTicks() == 0)
		return;
	autosaveNow("background");
}

} // End of namespace Templar
