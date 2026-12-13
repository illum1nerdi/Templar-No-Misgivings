/* Templar: No Misgivings
 *
 * Remastered samples: the game's 8-bit sound effects, speech and music
 * instruments cleaned up once (classic DSP: DC removal and spectral noise
 * reduction of the 8-bit hiss) and cached in the data folder as 16-bit.
 * Nothing is stored in the repository: the cache is built from the player's
 * own files and found again by a hash of each original sample.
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

#ifndef TEMPLAR_AUDIO_REMASTER_H
#define TEMPLAR_AUDIO_REMASTER_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Templar {

/** Bumped whenever the cleanup changes, so old caches are rebuilt. */
enum { kRemasterRecipe = 1 };

/** Hash of an 8-bit signed sample (its bytes and length). */
uint64_t remasterHash(const int8_t *data, size_t len);

/** Clean one 8-bit signed sample; returns 16-bit samples of the same length. */
std::vector<int16_t> remasterSample(const int8_t *data, size_t len);

struct RemasterStats {
	int samples = 0;       ///< samples cleaned
	size_t frames = 0;     ///< sample frames in all
	double seconds = 0;    ///< wall time
	int threads = 0;
};

/**
 * Build the cache file from the game folder (SOUND/SOUND.FLX and SOUND/*.AMF).
 * Returns false (and leaves no file) if the folder has neither.
 */
bool buildRemasterCache(const std::string &gameDir, const std::string &cacheFile, RemasterStats *stats = nullptr);

/** True if the cache file exists and was made by this recipe. */
bool remasterCacheValid(const std::string &cacheFile);

/**
 * At start-up: use the cache, building it on a background thread first if it is
 * missing or old. Remastered playback falls back to Enhanced until it is ready.
 */
void startRemaster(const std::string &gameDir, const std::string &cacheFile, bool buildIfMissing);
/** Start the build now if it was skipped at start-up (Remastered picked in the menu). */
void ensureRemasterBuilding();
bool remasterReady();
/** Wait for a background build (tests, shutdown). */
void waitForRemaster();

/** The cleaned version of a sample, if the cache has it. */
bool remasteredSample(const int8_t *data, size_t len, std::vector<int16_t> &out);

} // End of namespace Templar

#endif
