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

#include "common/util.h"

#include "common/stream.h"

namespace Templar {

// Save members have 11-character names at most.
const char *const kStatsSaveMember = "TPLSTATS";

// Version 1: humans, robots, explosions (uint32 LE each).
// Version 2: adds rounds fired.
// Version 3: adds the mission number.
static const uint32 kStatsVersion = 3;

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

void statsMovieStarted(const char *name) {
	// The game's mission movies are named for their mission: a number and a
	// letter (FLICS/01A.AVI, 04C.AVI; the usecode asks for "1a"), with or
	// without a folder or extension.
	if (!name)
		return;
	const char *base = name;
	for (const char *c = name; *c; c++)
		if (*c == '/' || *c == '\\')
			base = c + 1;
	uint32 n = 0;
	int digits = 0;
	while (digits < 3 && Common::isDigit(base[digits]))
		n = n * 10 + (base[digits++] - '0');
	if (digits < 1 || digits > 2 || !Common::isAlpha(base[digits]) || (base[digits + 1] && base[digits + 1] != '.'))
		return;
	if (n >= 1 && n <= 15)
		g_stats.mission = n;
}

void statsSave(Common::WriteStream *ws) {
	ws->writeUint32LE(kStatsVersion);
	ws->writeUint32LE(g_stats.humansKilled);
	ws->writeUint32LE(g_stats.robotsDestroyed);
	ws->writeUint32LE(g_stats.explosions);
	ws->writeUint32LE(g_stats.roundsFired);
	ws->writeUint32LE(g_stats.mission);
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
	if (version >= 3)
		s.mission = rs->readUint32LE();
	if (!rs->eos() && !rs->err())
		g_stats = s;
}

} // End of namespace Templar
