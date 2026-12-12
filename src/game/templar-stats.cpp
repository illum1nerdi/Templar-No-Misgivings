/* Templar: No Misgivings
 *
 * Per-save statistics (see templar-stats.h).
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

#include "game/templar-stats.h"

#include "common/stream.h"

namespace Templar {

// Save members have 11-character names at most.
const char *const kStatsSaveMember = "TPLSTATS";

// Version 1: humans, robots, explosions (uint32 LE each).
// Version 2: adds rounds fired.
static const uint32 kStatsVersion = 2;

static GameStats g_stats;

GameStats &gameStats() {
	return g_stats;
}

void statsReset() {
	g_stats = GameStats();
}

void statsActorDied(bool isRobot) {
	if (isRobot)
		g_stats.robotsDestroyed++;
	else
		g_stats.humansKilled++;
}

void statsExplosion() {
	g_stats.explosions++;
}

void statsRoundFired() {
	g_stats.roundsFired++;
}

void statsSave(Common::WriteStream *ws) {
	ws->writeUint32LE(kStatsVersion);
	ws->writeUint32LE(g_stats.humansKilled);
	ws->writeUint32LE(g_stats.robotsDestroyed);
	ws->writeUint32LE(g_stats.explosions);
	ws->writeUint32LE(g_stats.roundsFired);
}

void statsLoad(Common::ReadStream *rs) {
	statsReset();
	if (!rs)
		return;
	uint32 version = rs->readUint32LE();
	if (rs->eos() || version < 1)
		return;
	GameStats s;
	s.humansKilled = rs->readUint32LE();
	s.robotsDestroyed = rs->readUint32LE();
	s.explosions = rs->readUint32LE();
	if (version >= 2)
		s.roundsFired = rs->readUint32LE();
	if (!rs->eos() && !rs->err())
		g_stats = s;
}

} // End of namespace Templar
