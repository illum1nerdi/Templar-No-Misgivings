/* Templar: No Misgivings
 *
 * The MetaEngine for the Crusader games, standing in for ScummVM's
 * UltimaMetaEngine (engines/ultima/metaengine.cpp), which also covers the
 * other Ultima games and depends on ScummVM's plugin system.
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

#ifndef TEMPLAR_METAENGINE_H
#define TEMPLAR_METAENGINE_H

#include "engines/metaengine.h"
#include "common/fs.h"
#include "common/array.h"
#include "backends/keymapper/keymap.h"

namespace Ultima {
struct UltimaGameDescription;
}

namespace Templar {

/** The engine options (ConfMan keys) the Crusader games read, with defaults. */
void registerEngineDefaults();

/**
 * Identify the game in a folder by the MD5 of its usecode file, using
 * ScummVM's detection table. Returns nullptr if it isn't a known Crusader game.
 * If wantedGameId is non-empty only that game ("remorse"/"regret") matches.
 */
const Ultima::UltimaGameDescription *detectGame(const Common::FSNode &gameDir, const Common::String &wantedGameId,
                                                Common::String *foundFile = nullptr, Common::String *foundMd5 = nullptr);

/** Usecode files the detection table checks, e.g. "usecode/eusecode.flx". */
Common::Array<Common::String> detectionFiles(const Common::String &wantedGameId);

/** Match one usecode file (MD5 of its first 5000 bytes and its size) against the table. */
const Ultima::UltimaGameDescription *matchDetectionFile(const Common::String &fileName, const Common::String &md5,
                                                        int64 size, const Common::String &wantedGameId);

/** Human readable name of a detected game, e.g. "Crusader: No Remorse (GOG 1.21)". */
Common::String describeGame(const Ultima::UltimaGameDescription *desc);

class CrusaderMetaEngine : public MetaEngine {
public:
	const char *getName() const override { return "ultima"; }
	Common::Error createInstance(OSystem *syst, Engine **engine, const DetectedGame &gameDescriptor, const void *meDescriptor) override;
	bool hasFeature(MetaEngineFeature f) const override;
	// 1-99: the player's saves; 100-102: the rotating autosaves (src/game/autosave-logic.h).
	int getMaximumSaveSlot() const override { return 102; }
	SaveStateDescriptor querySaveMetaInfos(const char *target, int slot) const override;
	Common::KeymapArray initKeymaps(const char *target) const override;
};

} // End of namespace Templar

#endif
