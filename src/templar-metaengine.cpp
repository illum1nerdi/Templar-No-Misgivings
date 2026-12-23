/* Templar: No Misgivings
 *
 * The MetaEngine for the Crusader games. Engine option defaults and the
 * save-state handling follow ScummVM's engines/ultima/metaengine.cpp.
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

#include "templar-metaengine.h"
#include "game/pad-controls.h"

#include "common/config-manager.h"
#include "common/md5.h"
#include "common/translation.h"
#include "engines/advancedDetector.h"
#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"

#include "ultima/detection.h"
#include "ultima/detection_tables.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/metaengine.h"

namespace Templar {

void registerEngineDefaults() {
	// The extra GUI options of ScummVM's Ultima metaengine (optionsList[]).
	ConfMan.registerDefault("originalsaveload", false);
	ConfMan.registerDefault("frameSkip", false);
	ConfMan.registerDefault("frameLimit", true);
	ConfMan.registerDefault("full_battery_start", true);
	ConfMan.registerDefault("pause_on_background", true);
	ConfMan.registerDefault("idle_screen_sleep", 5);
	ConfMan.registerDefault("pause_on_focus_loss", false);
	ConfMan.registerDefault("cheat", false);
	ConfMan.registerDefault("usehighres", false);
	ConfMan.registerDefault("footsteps", true);
	ConfMan.registerDefault("targetedjump", true);
	ConfMan.registerDefault("font_override", false);
	ConfMan.registerDefault("font_antialiasing", false);
	ConfMan.registerDefault("camera_on_player", true);
	// Templar: the Silencer falls as soon as the floor goes (src/game/falling.h).
	ConfMan.registerDefault("instant_falling", true);
	// Templar: smooth scrolling for the follow camera (src/game/smooth-camera.h).
	ConfMan.registerDefault("camera_smoothing_ms", 200);
	// Templar: keep the camera in the level, the part he can get to (src/game/edge-camera.h).
	ConfMan.registerDefault("camera_keep_in_level", false); // mothballed (Illuminerdi, 2026-12-15)
	ConfMan.registerDefault("camera_edge_margin", 0);
	ConfMan.registerDefault("camera_edge_return_ms", 400);
	ConfMan.registerDefault("camera_edge_box", 50);
	ConfMan.registerDefault("camera_edge_box_show", false);
	ConfMan.registerDefault("actor_motion_smoothing", false);
	ConfMan.registerDefault("actor_motion_all", false);
	ConfMan.registerDefault("actor_motion_window_ms", 133);
	ConfMan.registerDefault("turn_blend", 0);
	ConfMan.registerDefault("turn_blend_ms", 120);
	// Templar: steadier aim while crouched, percent (src/game/combat-logic.h).
	ConfMan.registerDefault("crouch_aim_bonus", 50);
	// Templar: the floor-hatch spewer's bombs fly at this percent of their speed.
	ConfMan.registerDefault("bomb_speed", 100);
	// Templar: "Weapon Tweaks and Fixes" (src/game/weapon-tweaks.h).
	ConfMan.registerDefault("weapon_tweaks", true);
	ConfMan.registerDefault("bullet_tracers", true);
	ConfMan.registerDefault("tracer_fade_px", 20);
	ConfMan.registerDefault("tracer_length", 100);
	ConfMan.registerDefault("aim_mode", "precise");
	ConfMan.registerDefault("auto_aim", true);
	// Templar: the reticle grows and shrinks with the chance to hit (game/combat-logic.h).
	ConfMan.registerDefault("reticle_accuracy", true);
	ConfMan.registerDefault("reticle_min_size", 100);
	ConfMan.registerDefault("reticle_max_size", 200);
	ConfMan.registerDefault("reticle_max_at", 50);
	ConfMan.registerDefault("reticle_opacity", 100);
	ConfMan.registerDefault("reticle_modern_shape", true);
	// Templar: rotating autosaves (src/game/autosave.h).
	ConfMan.registerDefault("autosave_minutes", 5);
	// Templar: search auto-target and highlight (src/game/templar-search.h).
	ConfMan.registerDefault("search_auto_target", true);
	ConfMan.registerDefault("search_highlight", "outline");
	ConfMan.registerDefault("search_sticky_ms", 500);
	ConfMan.registerDefault("search_outline_color", "red");
	ConfMan.registerDefault("search_hold_ms", 500);
	ConfMan.registerDefault("search_icon", true);
	ConfMan.registerDefault("search_press", "hold");
	// Templar's helmet HUD minimap (src/ui/minimap-hud.h).
	ConfMan.registerDefault("hud_meter_numbers", true);
	ConfMan.registerDefault("hud_medikit_count", true);
	ConfMan.registerDefault("minimap", true);
	ConfMan.registerDefault("minimap_corner", "top_left");
	ConfMan.registerDefault("stance_icon", true);
	ConfMan.registerDefault("tactical_relative", false);
	ConfMan.registerDefault("minimap_size", "medium");
	ConfMan.registerDefault("minimap_opacity", 90);
	ConfMan.registerDefault("minimap_blips", true);
	ConfMan.registerDefault("minimap_fog", true);
	ConfMan.registerDefault("always_christmas", false);
	padRegisterDefaults();
}

static bool isCrusader(const Ultima::UltimaGameDescription &d) {
	return d.gameId == Ultima::GAME_CRUSADER_REM || d.gameId == Ultima::GAME_CRUSADER_REG;
}

const Ultima::UltimaGameDescription *detectGame(const Common::FSNode &gameDir, const Common::String &wantedGameId,
                                                Common::String *foundFile, Common::String *foundMd5) {
	if (!gameDir.isDirectory())
		return nullptr;
	Common::FSDirectory dir(gameDir, 3);

	for (const Ultima::UltimaGameDescription *d = Ultima::GAME_DESCRIPTIONS; d->desc.gameId; d++) {
		if (!isCrusader(*d))
			continue;
		if (!wantedGameId.empty() && wantedGameId != d->desc.gameId)
			continue;

		const ADGameFileDescription &f = d->desc.filesDescriptions[0];
		Common::ScopedPtr<Common::SeekableReadStream> s(dir.createReadStreamForMember(Common::Path(f.fileName, '/')));
		if (!s)
			continue;
		// ScummVM's AdvancedDetector hashes the first 5000 bytes.
		Common::String md5 = Common::computeStreamMD5AsString(*s, 5000);
		if (foundFile)
			*foundFile = f.fileName;
		if (foundMd5)
			*foundMd5 = Common::String::format("%s (%u bytes)", md5.c_str(), (uint)s->size());
		if (md5 == f.md5 && (f.fileSize == AD_NO_SIZE || (int64)f.fileSize == s->size()))
			return d;
	}
	return nullptr;
}

Common::Array<Common::String> detectionFiles(const Common::String &wantedGameId) {
	Common::Array<Common::String> files;
	for (const Ultima::UltimaGameDescription *d = Ultima::GAME_DESCRIPTIONS; d->desc.gameId; d++) {
		if (!isCrusader(*d) || (!wantedGameId.empty() && wantedGameId != d->desc.gameId))
			continue;
		Common::String f = d->desc.filesDescriptions[0].fileName;
		bool seen = false;
		for (const auto &e : files)
			seen = seen || e == f;
		if (!seen)
			files.push_back(f);
	}
	return files;
}

const Ultima::UltimaGameDescription *matchDetectionFile(const Common::String &fileName, const Common::String &md5,
                                                        int64 size, const Common::String &wantedGameId) {
	for (const Ultima::UltimaGameDescription *d = Ultima::GAME_DESCRIPTIONS; d->desc.gameId; d++) {
		if (!isCrusader(*d) || (!wantedGameId.empty() && wantedGameId != d->desc.gameId))
			continue;
		const ADGameFileDescription &f = d->desc.filesDescriptions[0];
		if (fileName.equalsIgnoreCase(f.fileName) && md5 == f.md5 && (f.fileSize == AD_NO_SIZE || (int64)f.fileSize == size))
			return d;
	}
	return nullptr;
}

Common::String describeGame(const Ultima::UltimaGameDescription *d) {
	Common::String name = d->gameId == Ultima::GAME_CRUSADER_REG ? "Crusader: No Regret" : "Crusader: No Remorse";
	if (d->desc.extra && *d->desc.extra)
		name += Common::String::format(" (%s)", d->desc.extra);
	name += Common::String::format(" [%s]", Common::getLanguageCode(d->desc.language));
	if (d->desc.flags & ADGF_UNSTABLE)
		name += " - not fully supported version";
	return name;
}

Common::Error CrusaderMetaEngine::createInstance(OSystem *syst, Engine **engine, const DetectedGame &gameDescriptor, const void *meDescriptor) {
	const Ultima::UltimaGameDescription *gd = (const Ultima::UltimaGameDescription *)meDescriptor;
	if (!gd || !isCrusader(*gd))
		return Common::kUnsupportedGameidError;
	*engine = new Ultima::Ultima8::Ultima8Engine(syst, gd);
	return Common::kNoError;
}

bool CrusaderMetaEngine::hasFeature(MetaEngineFeature f) const {
	switch (f) {
	case kSavesUseExtendedFormat:
	case kSimpleSavesNames:
	case kSupportsListSaves:
	case kSupportsDeleteSave:
	case kSavesSupportMetaInfo:
	case kSavesSupportThumbnail:
	case kSavesSupportCreationDate:
	case kSavesSupportPlayTime:
	case kSupportsLoadingDuringStartup:
		return true;
	default:
		return false;
	}
}

SaveStateDescriptor CrusaderMetaEngine::querySaveMetaInfos(const char *target, int slot) const {
	SaveStateDescriptor desc = MetaEngine::querySaveMetaInfos(target, slot);
	if (!desc.isValid() && slot > 0) {
		// Saves without the extended header (as ScummVM's Ultima metaengine does).
		Common::String filename = getSavegameFile(slot, target);
		desc = SaveStateDescriptor(this, slot);
		if (!Ultima::Ultima8::MetaEngine::querySaveMetaInfos(filename, desc))
			return SaveStateDescriptor();
	}
	return desc;
}

Common::KeymapArray CrusaderMetaEngine::initKeymaps(const char *target) const {
	Common::String gameId = ConfMan.get("gameid", target);
	Common::KeymapArray engineMaps = Ultima::Ultima8::MetaEngine::initKeymaps(gameId);
	// The controller is handled by Templar's own in-game controls
	// (game/pad-controls.h) with their own remappable bindings, so the
	// engine's keymaps keep only their keyboard and mouse inputs.
	Common::KeymapArray maps;
	for (Common::Keymap *km : engineMaps) {
		Common::Keymap *copy = new Common::Keymap(km->getType(), km->getId(), km->getDescription());
		for (const Common::Action *a : km->getActions()) {
			Common::Action *na = new Common::Action(a->id, a->description);
			na->setEvent(a->event);
			if (a->shouldTriggerOnKbdRepeats())
				na->allowKbdRepeats();
			for (const Common::String &input : a->getDefaultInputMapping())
				if (!input.hasPrefix("JOY_"))
					na->addDefaultInputMapping(input);
			copy->addAction(na);
		}
		delete km;
		maps.push_back(copy);
	}
	return maps;
}

} // End of namespace Templar
