/* Templar: No Misgivings
 *
 * Per-save statistics: kills and explosions, kept with each save game.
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

#ifndef TEMPLAR_GAME_STATS_H
#define TEMPLAR_GAME_STATS_H

#include "common/scummsys.h"

namespace Common {
class ReadStream;
class WriteStream;
}

namespace Templar {

struct GameStats {
	uint32 humansKilled = 0;
	uint32 robotsDestroyed = 0;
	uint32 explosions = 0;
	uint32 roundsFired = 0;
	/** The mission under way (1-15), from its briefing movie; 0 = not known yet. */
	uint32 mission = 0;

	uint32 totalKills() const { return humansKilled + robotsDestroyed; }
};

/** The stats of the game being played. */
GameStats &gameStats();

/** Called by the engine. */
void statsReset();
void statsActorDied(bool isRobot);
void statsExplosion();
void statsRoundFired();
/** A cutscene movie started: briefings (01A, 02B, ...) carry their mission number. */
void statsMovieStarted(const char *name);

/** The save game member the stats are kept in; old saves don't have it. */
extern const char *const kStatsSaveMember;
void statsSave(Common::WriteStream *ws);
/** Reads the stats saved with a game; a null stream (older save) gives zeros. */
void statsLoad(Common::ReadStream *rs);

} // End of namespace Templar

#endif
