# Upstream

The `scummvm/` folder is a copy of part of the [ScummVM](https://github.com/scummvm/scummvm)
source tree, kept in ScummVM's own layout so its `#include` paths work unchanged and later
ScummVM changes can be merged in.

| | |
| --- | --- |
| Repository | https://github.com/scummvm/scummvm |
| Commit | `97e43e8f72ad73a2e43c0b0e7cb57c798ec91ffc` (also `SCUMMVM_UPSTREAM_COMMIT` in CMakeLists.txt) |
| Licence | GPL-3.0-or-later (see `scummvm/COPYING` notices in each file, `LICENSE`, `scummvm/LICENSES/`) |

## What is copied

- `engines/ultima/ultima8/` whole, plus `engines/ultima/{detection.h,detection_tables.h,ultima.h}`.
- The parts of `common/`, `graphics/`, `audio/`, `video/`, `image/`, `math/`, `engines/`,
  `backends/` and `gui/debugger.*` that the build uses (found with `ninja -t deps`; the lists are in
  `cmake/Sources.cmake`).
- `devtools/create_ultima8` data, as `data/ultima8/`; the build zips it into `ultima8.dat`.
- `AUTHORS`, `COPYRIGHT`, `LICENSES/`.

Not copied: ScummVM's launcher and GUI (`gui/` apart from the debugger), its plugin system, its
SDL2 backend, the other engines. `src/shims/` stands in for the GUI headers the engine includes,
and `src/platform/` is Templar's own SDL3 backend.

## Changes to ScummVM's files

Every change is wrapped in `#ifdef TEMPLAR` / `#ifndef TEMPLAR` so it is easy to find and to
carry across a resync.

| File | Change |
| --- | --- |
| `engines/engine.cpp` | `Engine::updateAddOns` returns at once: there is no plugin manager or add-on cache. |
| `engines/ultima/ultima8/ultima8.cpp` | No Pentagram splash at startup; a start without `--load-slot` doesn't load `lastSave`; gamepad, wheel and main-menu events go to Templar's menus (`src/ui/`); save/load keys open Templar's save screen for Crusader; the keymap type (menu or game) is set before an event is mapped, not after; `--dump-gumps` hook after the data loads; Templar's per-save stats are reset with the engine and kept in a `TPLSTATS` save member, and the base locker in `TPLLOCKER`; `ACTION_LOADOUT` opens the loadout screen; the search settings are reloaded with the game settings; the game's size is the window's divided by the zoom, and `EVENT_SCREEN_CHANGED` resizes it; `--profile` times each frame's logic and `paint()`, and the frame's hand-over to the screen at the end of `paint()`; with vsync the loop doesn't sleep 5 ms after a frame unless the present returned at once. |
| `engines/ultima/ultima8/gumps/widgets/text_widget.cpp` | `TextWidget::getFont` falls back to game font 0 when a TrueType font is missing (a build without FreeType), instead of a null font crash. |
| `engines/ultima/ultima8/gfx/render_surface.cpp` | `fillBlended` has a table-driven fast path for 32-bit pixels with 8-bit channels (same results; the darkening behind modal menus was most of a frame at 4K). |
| `engines/ultima/ultima8/kernel/kernel.cpp` | With `--profile`, each process's `run()` is timed per process class. |
| `engines/ultima/ultima8/world/actors/actor.cpp` | `Actor::die` counts NPC deaths (humans and robots) for Templar's stats; `Actor::receiveHitCru` rumbles the controller when the controlled actor is hit. |
| `engines/ultima/ultima8/world/current_map.cpp`, `.h`, `world/item.cpp` | With a view bigger than 640x480 the whole view stays fast (drawn, globs expanded), but other items only get `enterFastArea` inside the original 640x480 activation area around the camera, unless `wide_activation` is set (`isChunkActive`, `wakesWithView`, `countChunks`). |
| `engines/ultima/ultima8/world/item.cpp`, `world/target_reticle_process.cpp`, `world/world.cpp` | `Item::getRangeIfVisible` sweeps the looker's box to the target raised near its top, as the DOS original, instead of centre to centre along the floor (cameras and guards can see the Silencer); the reticle skips targets with no clear shot or out of the picker's range; `World::setAlertActive` logs `alert on/off` for input-script tests. |
| `engines/ultima/ultima8/world/item.cpp` | `Item::explode` rumbles the controller (by distance) and counts explosions and `Item::fireWeapon` counts the Silencer's shots for Templar's stats. |
| `engines/ultima/ultima8/world/actors/cru_avatar_mover_process.{h,cpp}`, `world/item.cpp` | Falling (`instant_falling`, src/game/falling.h): the Silencer's footing is checked every frame while he isn't animating, so he falls when the floor under him goes instead of hanging in the air until he moves; with the setting on, `Item::hurl` skips Crusader's first 1/3 s gravity sleep for him, and off waits about as long as the DOS original. |
| `engines/ultima/ultima8/world/current_map.cpp`, `world/actors/cru_avatar_mover_process.cpp` | Holes in the floor: the Silencer needs land or a solid top (a chest, a crate) under the middle of his feet (ScummVM accepts any support for Crusader, so his 96x96 footprint rested on the thin beams around a hole), and `CruAvatarMoverProcess::step` slides sideways only when blocked, not when the step leaves the floor. |
| `engines/ultima/ultima8/world/gravity_process.{h,cpp}`, `world/actors/cru_avatar_mover_process.cpp` | Sliding off an edge after a fall: the slide starts from the middle of the footprint (`getCentre()` is shifted by the item's height, so a tall actor just past an edge got no slide speed and hung there for ever), and a slide that keeps running into something (or lasts 30 tries) ends with the item resting where it is; for the Silencer that spot is remembered (`Templar::setRestSpot`) so the footing check doesn't start the same slide again. |
| `engines/ultima/ultima8/gumps/menu_gump.cpp` | Crusader's game menu opens Templar's controller-friendly menu. |
| `engines/ultima/ultima8/gumps/quit_gump.cpp` | Crusader's quit question uses Templar's confirm dialog. |
| `engines/ultima/ultima8/games/start_crusader_process.cpp` | At boot Templar's main menu opens after the intro (New Game leads to its difficulty screen); a new game from the game menu opens the difficulty screen alone (`Templar::startMenuDone`). |
| `engines/ultima/ultima8/world/item_selection_process.{h,cpp}` | Templar's search auto-target: the nearest searchable item is selected on its own, with stickiness; the search button steps through every item in reach (ScummVM's loop only reached the first two); the selector sprite is no longer the process's item, because cleaning up the disposable sprite killed the process; outline mode has no sprite. Saves keep ScummVM's layout. |
| `engines/ultima/ultima8/world/item_sorter.{h,cpp}`, `gfx/render_surface.{h,cpp}`, `gumps/game_map_gump.cpp` | The outline search highlight, traced from the selected item's shape frame and drawn over the scene. |
| `engines/ultima/ultima8/world/{sort_item.h,item_sorter.{h,cpp}}`, `gfx/render_surface.{h,cpp}`, `gumps/game_map_gump.cpp`, `world/actors/actor_anim_process.{h,cpp}` | Smooth motion and turn drawing for actors (`src/game/actor-smoothing.h`): a sort item can be painted a few whole pixels from where it sorts, with another frame faded over it (`PaintFaded`); the map gump picks the offset and the facing to draw from the actor's playing animation (`ActorAnimProcess::getAnimAction`). Drawing only. |
| `engines/ultima/ultima8/gumps/game_map_gump.cpp` | With `--profile`, gathering and sorting the map's items and painting them are timed separately. |
| `engines/ultima/ultima8/gumps/game_map_gump.cpp` | The view camera trails the logic camera smoothly and, with `camera_keep_in_level` (mothballed, off by default), stops where it would show more of what's behind the walls round the Silencer (`smoothViewCamera`, `levelGrid`: src/game/smooth-camera.h, src/game/edge-camera.h). |
| `gui/debugger.h` | `parseCommand` is public, so input scripts can run debugger commands (`console`). |
| `engines/ultima/ultima8/gumps/cru_status_gump.cpp` | The status bar stays anchored to the bottom left when the screen size changes (zoom, window size, or a save made at another size). |
| `engines/ultima/ultima8/gumps/gump.{h,cpp}`, `gumps/cru_status_gump.{h,cpp}`, `gumps/cru_pickup_area_gump.h`, `ultima8.cpp` | The HUD's own scale: HUD gumps on the desktop lay out in HUD pixels and are painted at 1x, then scaled onto the screen (nearest neighbour, or sharp bilinear for half steps), so the HUD stays readable at any zoom (`src/game/hud-scale.h`, `hud_zoom`). |
| `engines/ultima/ultima8/gumps/keypad_gump.{h,cpp}` | A controller cursor over the keypad's buttons (`padMove`/`padPress`/`padDelete`/`padEnter`), drawn with its button prompts; the value it closes with is kept for test scripts. |
| `engines/ultima/ultima8/gumps/computer_gump.cpp` | Controller prompts under the terminal. |
| `engines/ultima/ultima8/metaengine.cpp` | The pad's Start button opens the menu (was Y); a Loadout action (L) opens Templar's loadout / base storage screen (the pad's Back button reaches it through Templar's pad controls). |
| `engines/ultima/ultima8/metaengine.h` | `ACTION_LOADOUT` for that action. |
| `engines/ultima/ultima8/world/actors/actor_anim_process.{h,cpp}`, `animation_tracker.{h,cpp}`, `avatar_mover_process.cpp`, `cru_avatar_mover_process.{h,cpp}` | Modern movement (src/game/movement.h, docs/movement.md): the controlled actor's animations can play faster (extra ticks of the animation per game tick) and skip start frames, a cut walking step carries its stride into the next one, the mover cuts steps, poses and the stop-and-draw short when the controls change, turns sharply without the slow-down walk, picks shortened stop and start animations and does free analog movement. Classic (`movement=classic`) runs the original code paths. An actor left unsupported by a step is hurled with the whole step, as the original does (ScummVM divided it by 4). |
| `engines/ultima/ultima8/ultima8.cpp`, `backends/events/default/default-events.cpp` | Debug builds (`TEMPLAR_DEBUG_MENU`): Ctrl+Alt+D (the backend's Open Debugger key) opens the debug menu instead of the debugger. |
| `engines/ultima/ultima8/ultima8.cpp` | Minimap rooms (`src/ui/map-rooms.h`): the cells the Silencer has stood on are kept in a `TPLROOMS` save member and reset with the engine; in debug builds Ctrl+A flips the room under the mouse between shown and hidden on the maps. |
| `engines/ultima/ultima8/world/actors/main_actor.h`, `.cpp` | Setters for the active weapon and inventory item, and a public way to use an item, for the loadout screen. `dropWeapon` empties his hands when the dropped weapon was his only one (it stayed active and kept firing). `addItemCru` selects every newly added inventory item, as the original does (ScummVM only when nothing was selected). `I_addItemCru`: the spare pistol clip that mission 1's start egg (`MISS1EGG`) gives becomes 3 clips on the two easiest difficulties, 2 on Loose Cannon, 1 on No Remorse (`newGameSpareClips`). |
| `engines/ultima/ultima8/kernel/process.h`, `process.cpp`, `kernel.h`, `kernel.cpp` | `Process::_itemNum` is a `ProcItemNum` that tells the kernel when it changes; the kernel keeps its processes indexed by item, so `getNumProcesses` (the usecode "process exclude" check) counts one item's processes instead of walking the whole list, and `getProcess` finds a pid in a table (a walk only for pids shared by several processes). `TEMPLAR_CHECK_PROCESS_INDEX` checks every count against the list walk (the tests set it). Debug/warning format arguments that passed `_itemNum` cast it to `ObjId` (`uc_machine.cpp`, `actor_anim_process.cpp`, `combat_process.cpp`, `pathfinder_process.cpp`, `gravity_process.cpp`). |
| `engines/ultima/ultima8/world/world.cpp` | `World::load` sets the difficulty through `setGameDifficulty`, so the BA-40's ammo data (limited above the easiest level) matches the save; ScummVM only stored the number, so a save loaded right after starting the program had an unlimited BA-40 and no ammo box. |
| `engines/ultima/ultima8/world/sort_item.h` | `DependsList::insert_sorted` appends directly when nothing at the end of the (sorted) list sorts after the new entry, instead of walking the whole list to find the same place. |
| `engines/ultima/ultima8/gfx/shape_frame.{h,cpp}`, `gfx/render_surface.cpp` | Each `ShapeFrame` keeps its rows as runs of non-key pixels (built at load); `RenderSurface::Paint` (`paintLogic`) copies only those runs instead of testing every pixel against the key colour. Same pixels, ~20-30% less paint time. |
| `engines/ultima/ultima8/world/actors/actor.cpp` | `Actor::I_setMana`: when mission 1's start egg (`MISS1EGG`) sets the Silencer's energy below the battery's maximum and `full_battery_start` is on (default), it sets the maximum instead, so a new game starts with a full battery. |
| `audio/rate.cpp` | `makeRateConverter` returns Templar's resamplers (`src/audio/templar-audio.h`): a held sample (Original) or a windowed sinc (Enhanced). |
| `audio/mods/mod_xm_s3m.cpp` | Cubic interpolation in Enhanced (reading across the loop point) and the music stereo spread added to each channel's pan. |
| `audio/mods/module_mod_xm_s3m.cpp` | `loadAmf` swaps in remastered instrument samples when that mode is on and cached. |
| `engines/ultima/ultima8/audio/sound_flex.{h,cpp}` | `getSample` returns the remastered 16-bit sample (`RemasteredAudioSample`) when that mode is on and cached; the original stays cached beside it. |
| `engines/ultima/ultima8/audio/cru_music_process.cpp` | The music stream is wrapped in Templar's room reverb stage. |
| `engines/ultima/ultima8/gfx/palette_fader_process.{h,cpp}` | Crusader: fades pause the palette cycler until they end (`terminate` override), `I_jumpToAllBlack` pauses it and `I_jumpToNormalPalette` resumes it, as the original does. |
| `engines/ultima/ultima8/gumps/cru_credits_gump.cpp` | The credits fill the screen in black with the 640x480 credits picture and text in its middle (they were drawn at the top left on screens larger than 640x480). |
| `engines/ultima/ultima8/gumps/cru_pickup_gump.cpp` | The pickup notice is as wide as the original's (item name width plus 15 in whole 28-pixel pieces, plus two) instead of always five pieces. |
| `engines/ultima/ultima8/audio/audio_process.{h,cpp}`, `usecode/remorse_intrinsics.h` | No Remorse: `I_playSFXCru` (Intrinsic015) no longer stops the item's other sounds; new `I_playSFXCruRestart` for Intrinsic045 restarts only the same sound on the item, as the original does. |
| `engines/ultima/ultima8/gumps/movie_gump.{h,cpp}`, `gfx/palette_fader_process.{h,cpp}`, `usecode/remorse_intrinsics.h` | No Remorse: `I_playMovieCutscene` (intrinsics 00F and 0D2) fades the game palette to grey over 40 ticks before the movie starts and restores it when the movie closes (`PaletteFaderProcess::makeGreyFade`); 00F no longer uses `I_playMovieCutsceneAlt`. While the movie plays the whole window is filled with 8,8,8, and during a fade right after a map load it is black (`CurrentMap::getLoadTick`). |

## Resyncing

1. Check out the new ScummVM commit next to this repo.
2. Copy the files listed above over `scummvm/` (`engines/ultima/ultima8` whole; the framework files
   that already exist here), keeping the `TEMPLAR` changes in the table.
3. Build. A link error for a missing symbol means a new framework file is needed: add it to
   `cmake/Sources.cmake`.
4. Run `python tests/run_tests.py` against the GOG data and look at any screenshot that changed.
5. Update the commit in this file and in `CMakeLists.txt`.
| `engines/ultima/ultima8/world/{map,monster_egg,item}.cpp`, `world/monster_egg.h`, `world/actors/actor.{h,cpp}`, `filesys/savegame.cpp` | No Remorse: the map loader stores the data item that follows a spawner (family 7) on the `MonsterEgg`; `Item::enterFastArea` hatches it once (frame 1 afterwards) through `Actor::createActorCru`, the body of `I_createActorCru`, and starts the NPC's default activity, as the original does. The spawn data is saved (save version 7). |
| `engines/ultima/ultima8/audio/audio_process.{h,cpp}` | No Remorse: `calculateSoundVolume` uses the original's volume steps (full while partly on screen, then 0x32/0x20/0x10/8 of 0x40 by the larger axis distance to the Silencer) instead of a 350-pixel fade from the camera; balance kept. The on-screen test uses logic positions, as `Item::isPartlyOnScreen` sets up drawing interpolation. `soundVolumeFor` exposes it to test scripts. |
| `engines/ultima/ultima8/world/egg_hatcher_process.{h,cpp}` | Crusader: `inHatchRange` (the hatch test, also used by test scripts) counts the lowest height (egg z − 48) as in range, as CRUSADER.EXE `1090:0718` does. |
| `engines/ultima/ultima8/world/current_map.{h,cpp}` | No Remorse: `I_canExistAt` uses `canExistAtCru`, the target shape's size with shape 0x31A's flags (CRUSADER.EXE `1148:0b67` swaps the size into 0x31A's type info), instead of the target shape's own flags. `I_canExistAtPoint` uses `canExistAtPointCru` (`10a0:406b`). Both run `placementFreeCru`, the original's `10e0:00d9`/`1010:00fd` in halved units: zero-height shapes and items count as 1 high unless fixed. |
| `engines/ultima/ultima8/world/actors/actor.cpp`, `world/super_sprite_process.cpp` | Crusader: `Actor::doAnim` opens the dodge window by the Crusader action number played, with CRUSADER.EXE `10e8:0252`'s table (`src/game/combat-logic.cpp`), not by U8 sequence numbers. `SuperSpriteProcess` divides the Silencer's own shot spread by 1 + `crouch_aim_bonus`/100 while he kneels (a Templar tweak; 0 = the original), with the divisors shared with the accuracy reticle (`Templar::playerShotSpreadUncapped`). |
| `engines/ultima/ultima8/world/target_reticle_process.*`, `world/item_sorter.cpp` | Crusader (Templar tweak, `reticle_accuracy`): the reticle skips its lock-on animation and is drawn at a size that follows the Silencer's chance to hit (`TargetReticleProcess::hitChance`, `Templar::shotHitChance`), using the nearest lock-on frame with its quarters moved by whole pixels. Off = unchanged. |
| `engines/ultima/ultima8/world/item.cpp`, `world/current_map.cpp` | Crusader (Templar tweaks): `Item::hurl` flies the floor-hatch spewer's bombs (MINELET 0x29E) at `bomb_speed` percent of their speed along the same arc (speeds × s, gravity × s², `Templar::slowedHurl` in `src/game/combat-logic.cpp`; 100 = unchanged). `findBestTargetItem` never puts the reticle on those bombs. |
| `engines/ultima/ultima8/world/actors/main_actor.{h,cpp}`, `world/sprite_process.h` | No Remorse big shield (type 3) zap sprite: offset +0x20, +0x30 (the original's halved +0x10, +0x18, `1128:026b`), and `MainActor::move` moves it by the Silencer's offset instead of onto him (`10a8:1df5`); `SpriteProcess::getPosition`, `MainActor::getShieldSpriteProc`. |
| `engines/ultima/ultima8/world/super_sprite_process.cpp`, `world/fire_type.cpp`, `world/actors/main_actor.{h,cpp}` | No Remorse shields 1 and 2: shots and splashes hand the hit point to `MainActor` (`setHitPoint`/`clearHitPoint`) so the zap sprite goes there, as `1128:026b` does with its point argument. |
| `engines/ultima/ultima8/world/actors/cru_pathfinder_process.cpp`, `actor.{h,cpp}`, `animation_tracker.{h,cpp}` | Crusader pathfinder solid stop: `_solidObject` from the target's shape (none for point targets) and the stop only when the test step's blocker is the target (`AnimationTracker::getBlocker`, `Actor::tryAnim(..., ObjId *blocker)`), as `1110:0000`/`1110:08e4` do. |
| `engines/ultima/ultima8/world/actors/attack_process.{h,cpp}` | No Remorse: `checkRandomAttackSound` returns whether it started a sound and `genericAttack` then ends the tick, as `1108:14f6` does; `_logSounds` for the `do attacksounds` script command. The idle random turn is `randomTurnCru` (original `1148:009c`: 16 directions, stand animation by weapon state; `_logTurns` for `do attackturn`). |
