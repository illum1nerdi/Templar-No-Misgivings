# Roadmap

Templar - No Misgivings is a GPL-3.0 rebuild of the 1995 DOS game *Crusader: No Remorse* for
modern systems. It starts from ScummVM's Ultima 8 engine (`engines/ultima/ultima8`, the Pentagram
lineage), which already plays the game through to the end, and turns it into a standalone
program. From there the work goes in this order: match ScummVM, then match the original DOS game
as measured against it, then add the base features (widescreen, controllers, no engine
slowdowns), then ship on more platforms and add further enhancements.

The game's data is never part of this repository. Players supply their own copy (GOG or the
original CD); `game-data/` is gitignored for local testing.

Each phase lists what "done" means. Items move to the **Done** table when they land, with the PR
that landed them.

## Done

| Item | Where |
| --- | --- |
| Repository, GPL-3.0 licence, gitignored `game-data/` | initial commits |
| RecompLauncher manifest, release packaging script and checks | #3 |
| Standalone CMake build of ScummVM's engine on our own SDL3 backend; `--prepare` import (GOG folder, GAME.GOG, .iso, .bin/.cue); `templar.ini` settings; headless, muted, virtual-time runs; input-script test harness | #4 |
| Zoom setting with sharp-bilinear square pixels; bigger screens show more of the map. Reworked: 1x is the original's size (480 lines top to bottom, window height / 480 screen pixels per game pixel), 0.25x-1.5x in quarter steps; menus hold it at 1x | #9, this PR |
| Search auto-target (nearest item marked, half a second of stickiness), search button cycles every item in reach (Y on a controller), triangles or outline highlight | #10 |
| Android APK (SDL3 activity, Gradle/NDK, arm64) with CI build and emulator smoke test; game import through the file picker; on-screen touch controls as a virtual gamepad | #14 |
| Keypads and terminals by controller: cursor over the keypad's buttons, button prompts under both | #18 |
| Controller rumble on hits and explosions (fades with distance), strength setting in Options > Controls | #25 |
| Keyboard rebinding in Options > Controls > Keyboard keys (30 actions, keys swap, saved to templar.ini's [keyboard]) | #27 |
| Tank movement option (classic controls: the stick works like the PC arrow keys), LT while holstered = tank, hold A to draw/holster | #31 |
| Frame profiler (`--profile`: logic/draw time and processes per frame, slowest process classes) and a chained-explosion stress scene; first measurements in docs/performance.md | #37 |
| Widescreen activation area: a wider view or zoom draws more of the map but wakes enemies, eggs and triggers only in a 1280x720 area (the original's was 640x480); Options > Display > Wake the whole view turns that off | #39, #117 |
| Mouse button rebinding: middle, side buttons and wheel each get an action (Options > Controls > Keyboard keys > Mouse buttons) | #40 |
| Chained explosions: processes indexed by item, so usecode's "process exclude" check no longer walks every process; the 400-barrel stall drops from 354 ms to 76 ms with the same results | #41 |
| Chained explosions: pid lookups from a table instead of a list walk; the stall is now 41 ms | #42 |
| Explosion drawing: the item sorter's draw-order lists append directly instead of walking to the end; drawing ~800 overlapping sprites 43 → 17 ms per frame, identical pictures | #43 |
| Sprite painting copies runs of opaque pixels (built when a shape loads) instead of testing each pixel: paint time ~20% lower in explosions, ~30% in ordinary frames, identical pictures | #54 |
| Frame profiler splits drawing into sorting, sprite painting and presenting (`sort_us`, `sprites_us`, `present_us`); during explosions sorting is now two thirds of the drawing. docs/performance.md | #66 |
| Going to the background on Android opens the game menu, so the player comes back to a paused game (`pause_on_background`); `pause_on_focus_loss` does the same on a PC when the window loses focus (off by default); input script `app background|foreground|focus-lost|focus-gained` | #72 |
| Display cutouts: the game and its HUD stay inside the window's safe area (SDL3), black bands over notches and punch holes; `--safe-insets` stands in for a phone in tests | #78 |
| Touch controls sized and faded by the player: Options > Controls > Touch control size (60-160%) and opacity (20-100%), shown when touch controls are in use; `touch_size` / `touch_opacity` in templar.ini | #82 |
| State dumps for Phase 2: input script `state NAME` writes dbxxtender's `dbxx-state 1` format (tick, Silencer and awake NPCs); docs/state-dumps.md | #44 |
| docs/accuracy.md: first checks against the DOS original through dbxxtender's NE support (start position, hit points, maximum energy per battery, shields before hit points) and where the original keeps item and NPC data | #55 |
| A new game starts with a full battery (2500 instead of mission 1's 2400); `full_battery_start` in templar.ini turns it off | #57 |
| Spare pistol clips at the start of a new game depend on the difficulty: 3 on the two easiest, 2 on Loose Cannon, 1 on No Remorse (the original gives 1 on all); no setting. docs/accuracy.md | #100 |
| Targeting reticle and shot aim placed as the original does (reticle on the chest, not the feet; shots compare against the target's base z); docs/accuracy.md | #61 |
| Release workflow: a tag v<version> builds, packs (RecompLauncher names) and publishes Windows, Linux and Android to GitHub Releases; pull requests that touch it do a dry run | #45 |
| Version 0.X for prereleases (X + 1 for each new version, `scripts/bump_version.py`), shown in the main menu's bottom left corner | #158 |
| Linux AppImage in releases (AppRun, desktop file, project-drawn icon) | #47 |
| Windows program icon: the Android launcher's red "T", built into templar.exe (Explorer, taskbar, window) | #161 |
| macOS: universal build (arm64 + x86_64) in CI, Templar.app in releases | #48 |
| Audio quality: 48 kHz float output, sinc resampling instead of the sample-repeating staircase, cubic music interpolation, music stereo spread and room options, Remastered samples (8-bit hiss removed, built in half a second from the player's files); Original choice kept. docs/audio.md | #50 |
| Steam release (2026, app 3066890): Steam and GOG installs found on their own (`--find-game`, `--prepare --game=auto`, first start), folders holding only a CD image (Steam's `GAME.BIN`) read through it | #52 |
| Screen filters in Options > Video: Clean, Smooth, Scanlines, and CRT (a 90s PC monitor at 640x480: thin scanlines, a faint RGB aperture grille, a little bloom), all inside the zoom's square pixels; `screen_filter` in templar.ini | #51 |
| Camera follows Silencer scrolls smoothly: the view trails him on a critically damped spring at display rate in whole game pixels instead of jumping with his uneven 30 Hz steps; drawing only (logic camera, events unchanged); `camera_smoothing_ms` (default 120, 0 = locked); Options > Gameplay > Camera smoothing slider (#65) | #59 |
| Smooth Silencer motion (mothballed with turn blending: always off, out of the debug menu, code dormant): drawn along his path averaged over `actor_motion_window_ms` (133) instead of the game's uneven 30 Hz steps, averaging his head and shoulders while he moves so the art doesn't sway; turns while moving pass through the in-between facings (`turn_blend`, `turn_blend_ms`); drawing only | #119, mothballed #132 and after |
| Level edges: the screen is cleared to black every frame, so the view past a level's edge is black instead of a hall of mirrors; debug menu > CAMERA > Stop at level edges (`camera_stop_at_edges`, off): the camera stops where it would show more empty space (a floor grid read from the map and its globs) and slides along walls, keeping the Silencer in the middle 70% of the view | #79 |
| Camera keeps to the level by default (`camera_keep_in_level`, was `camera_stop_at_edges`, off): what counts is what the Silencer can see from where he stands (rays to the first wall or door at his height on the minimap's grid), so the camera stops before showing border props and scenery behind walls, not only the empty space past the level; debug menu > CAMERA > EDGE MARGIN (`camera_edge_margin`) grows or shrinks it | PR |
| Black frame insertion in Options > Video (`bfi`, `bfi_boost`): one game frame lit, then black for as long (1:1 at 60 Hz, 2+2 at 120 Hz, 4+4 at 240 Hz); the display paces the game, so every 30 Hz frame is painted once on its lit refreshes (camera sampled there); off with an explanation at rates that aren't a multiple of 60 Hz; brightness boost doubles linear light with a roll-off; photosensitivity warning; black frames only during gameplay (none over menus, loadout, map, wheels, terminals or movies, #114). Reworked: a 60 Hz strobe (1 lit + 1 black refresh at 120 Hz, 2+2 at 240 Hz; 60 Hz displays no longer get a visible 30 Hz flicker), and the game keeps its own clock instead of being paced by the display. The minimap finds its rooms on a worker thread, so no frame runs long enough to miss a refresh (a missed refresh showed as a flash every second or two), and on Windows (Direct3D 11) one more frame may wait for the display while BFI is on (three buffers, frame latency 2), so a short hold-up in the system or driver no longer misses a refresh, for 8 ms more input lag at 120 Hz | #70, #153, #166, #167 |
| Rate of fire as the DOS original for all 13 weapons (shot delay + 2 ticks; BA-41/RP-22/RP-32 bursts of 2/2/3 rounds); weapon and damage tables checked against `CRUSADER.EXE` (identical); **Weapon Tweaks and Fixes** in Options > Gameplay (`weapon_tweaks`): the crouched SG-A1 waits as long as its pump | #153 |
| Refresh rate in Options > Video (`refresh_rate`): DESKTOP or any rate the display offers at its desktop resolution, set as an exclusive full screen mode of that same size (never scaled); BFI's help follows the rate; windows keep the desktop's rate | #76 |
| Aspect ratio in Options > Video (`aspect_ratio`): full screen (one mode: borderless, exclusive only with a chosen refresh rate) draws the game in DISPLAY, 4:3, 5:4, 3:2, 16:10, 16:9, 21:9 or 32:9 with black pillarboxes (letterboxes for a ratio wider than the display), never stretched: the zoom works inside the box with square pixels. `--fullscreen`/`--windowed` now win over the setting | #135 |
| Rotating autosaves: every 5 minutes of play into three slots of their own (newest first, oldest dropped), at a safe moment (not falling, hurt, dead or in a cutscene); listed first in Load game, never in Save game; Android also autosaves on going to the background; `autosave_minutes`, Options > Gameplay > Autosave | #68 |
| HUD keeps a readable size at any zoom: its 1x is the original's size on the screen (as at 1x zoom), scaled on its own (nearest neighbour, sharp bilinear for half steps) instead of shrinking with the zoom; Options > Video > HUD zoom and Minimap zoom, 0.5x-3x each (`hud_zoom`, `minimap_zoom`); minimap 20% smaller under 720p, no dotted view frame | #71 |
| HUD meter numbers: health and energy as current/max in the border's grey, meters 20 px wider (border pixels repeated, never stretched) with narrower gaps; energy bar measured against the battery while they're on; Options > Gameplay > Meter numbers (`hud_meter_numbers`) brings back the original meters | #74 |
| Medikit count on the HUD heart: the medikits carried, in white digits with a black outline; Options > Gameplay > Medikit count (`hud_medikit_count`, on by default); `do give`/`do hp` script commands, test hud-medikits | #162 |
| Movement: Modern (default) cuts the stop-and-draw to its end and lets moving cancel it, cuts walking and running steps short to stop or turn (keeping the stride), turns sharply without slowing to a walk, skips the run wind-up, speeds up draw, holster, kneel, rolls and turns; optional free analog movement (off); Classic keeps the original; every value tunable live in a debug menu (L3 + R3 / Ctrl+Alt+D, debug builds only). docs/movement.md | #73 |
| Jumping onto a chest no longer freezes the Silencer (solid tops hold him like land; a slide off an edge that can't finish ends); the minimap stays on the floor he jumped from while he is in the air and changes only if he lands on another | #84 |
| Drop on the loadout screen (X / Delete) for the weapon under the cursor, same rule as Drop weapon (the pistol only on the two harder difficulties); dropping the last weapon empties his hands; debug menu moved to Ctrl+Alt+D so Drop weapon keeps Ctrl+D | #77 |
| Movement tuning round 2: stop-and-draw 5 frames at 125%; turn to face before setting off from a standstill (150%, switchable); side step distance (150%) and back step distance settings; a run that ends against something stops with the weapon out; free analog movement mothballed | #80 |
| Movement: setting-off turn 300%; letting go of the stick after a run (passing the walk zone) no longer stops holstered | #97 |
| Movement: a run begun holstered ends holstered; holstering plays the holster animation in full at normal speed; forward step (weapon drawn) speed and distance settings | #105 |
| Controller: jump while running is a long jump at once (even a tap), cutting the running step short and played in full | #112 |
| Camera smoothing defaults to 200 ms; a run ends holstered after holstering with the stick held or mid-run | #112 |
| Controller button glyphs redrawn as pixel art (scripts/pad_glyphs.py, no outside art): bevelled metal buttons and key caps, bumper/trigger shapes, Xbox buttons in their colours (`--set pad_glyphs=dark` for dark ones), own 5x7 letters so labels sit in the exact centre; HUD item box glyph centred on the box's top-left corner | #101 |
| HUD: Use item and Medikit button glyphs half a glyph inside the item and health boxes' top-left corners; both follow remapping (test hud-glyphs-remap) | #103 |
| Starting inventory checked against the DOS original (same items); a newly picked-up item becomes the selected one, as in the original (a new game starts on the energy cube, not the datalink); input script `do inventory`; docs/accuracy.md | #88 |
| Actors stepping off a ledge are thrown with their whole last step, as in the original (ScummVM used a quarter); docs/accuracy.md | #90 |
| Pickup notice as wide as the original's: the item name plus 15 pixels in whole 28-pixel pieces, plus two (ScummVM always drew five); docs/accuracy.md | #92 |
| Palette cycling pauses during fades and after "jump to all black", and resumes when the fade ends or the normal palette returns, as in the original; docs/accuracy.md | #93 |
| Script sounds as in the original: "play sound" no longer cuts off the item's other sounds, and the second variant restarts the same sound on the item (ScummVM stopped every sound of the item for both); docs/accuracy.md | #94 |
| Sound volume by distance as in the original: full on screen, then four steps by distance to the Silencer, never silent (ScummVM faded to nothing over 350 pixels); stereo balance kept; `do sounds` script command, test sound-volume-steps | #128 |
| Egg hatch area checked against the original (`1090:0718`): the lowest height (egg z − 48) now counts as in range; `do eggs` script command, test egg-hatch-range | #130 |
| Usecode "can exist at" as in the original (`1148:0b67`): every shape is tested as a solid block of its size (shape 0x31A's flags), so non-solid shapes no longer fit anywhere; `do canexist` script command, test can-exist-at | #133 |
| Usecode "can exist at point" as in the original (`10a0:406b`); both placement tests now share the original's `10e0:00d9`: zero-height shapes count as 1 high unless fixed, shape numbers from 0x800 fail | #138 |
| Big shield zap sprite as in the original (`1128:026b`, `10a8:1df5`): placed +32 +48 from the Silencer (ScummVM +16 +24) and moved by his offset when he moves (ScummVM: onto his position); `do shieldhit` / `do shieldmove`, test shield-zap-sprite | #143 |
| Small shields' zap sprites at the hit point as in the original (`1128:026b`): shots hand over their point (`1138:1098`), splashes their centre (`1120:039c`); `do shieldhit TYPE DX DY DZ`, test shield-zap-sprite | #151 |
| Pathfinder solid-target stop as in the original (`1110:0000`, `1110:08e4`, `10e0:0228`): target's shape decides, stop only when the test step hits the target; guards no longer give up at their first detour step | #154 |
| NPC attack sounds as in the original (`1108:14f6`): same tables, but starting one ends the NPC's tick; set target (`10e8:1e7e`) checked, same | #160 |
| NPC idle random turn as in the original (`1148:009c`): any of 16 directions, a lowered weapon stays down while turning; weapon ready/lower toggles checked, same | #165 |
| NPC hit reactions as in the original (`1128:026b`): scream on the hit NPC, robot stun one time in 3 via attack timer 3, Silencer stun ends his animations, pathfinding stop range and line of fire | #168 |
| Which way killed NPCs fall, as in the original (`1128:0cc7`): forwards only when hit from the front half (sixteenths, not eighths); death branch otherwise checked, same | #170 |
| Shot items run their gotHit script only when the original does (`10a0:275f`): every hit without damage info, only destroying hits with damage-info flag 0x10, never for plain damage-taking items | #178 |
| Shots and blasts knock items about as in the original (`1138:135e`, `1120:039c`, `1128:1036`): unscaled shot damage plus the second hit, blasts push away from the centre, original hurl speed | #179 |
| Blast range and damage falloff as in the original (`1148:0957`, `1120:039c`): range divided before scaling, damage clipped to 250 before the falloff, height at full weight | #180 |
| Fire type 5 shots bounce off "roof"-flagged items up to 5 times as in the original (`1138:151d`): x or y travel flipped by the face hit, re-aimed flat; ScummVM dropped the shot | #181 |
| Item explosions as in the original (`1148:0891`): an item explodes only once, the sprite sits at its centre, and it is destroyed after the blast damage | #182 |
| Landing after a fall as in the original (`1038:04bc`): only the Silencer, once per fall, and the "running" exclusion is running (ScummVM skipped the landing after walking instead) | #183 |
| Gravity at the original rate: a gravity process runs every 5th tick of the 60 Hz clock (12 times a second, measured in DOS), not every tick, so falls, ledge jumps and thrown items no longer move 5 times too fast; spewer bombs back to 100% | #187 |
| Physics after the gravity fix: no hop when stepping onto a lift edge (the middle-of-feet rule allows 16 units), a ledge slide moves on in the same run (half the hang), bodies and loose items fall when what holds them up falls (old saves drop floating bodies on load), and a falling body or card hands its keycards to the Silencer so none ends up out of reach | #207 |
| Lift-edge step reach traced in the DOS original: its ground step (10e0:162f) looks for support up to 9 below and steps up by 8 or 9, so the middle-of-feet rule allows 9 units (was 16) | #211 |
| Shots blocked at the muzzle blast from the muzzle point as in the original (`1128:11da`), not from the blocking item's corner | #184 |
| Shots end as in the original (`1138:1098`): only between their last and new point (ScummVM flew on to whatever lay ahead), the big-item splash clamp at the right scale, NPC hit directions by the original's rule | #185 |
| In-game update checker: the newest stable GitHub release is offered in the menus; UPDATE downloads and checks it (SHA-256) in the background, then the game restarts into it by itself and loads an autosave taken just before (Windows, Linux folder and AppImage, macOS; Android through its package installer, reopening by itself or from a notification); `update_check`, `--check-update`, `--update`; never under RecompLauncher, Steam, Flatpak or Snap. docs/updates.md | #196 |
| NPCs coming into view as in the original (`10a0:2b30`): reset and restart the activity they had, so a guard or attacker that left the area round the camera carries on when it comes back (ScummVM left it with no process); leaving (`10a0:2dad`) ends its activity processes and calls the event only for living NPCs and noisy shapes | #188 |
| Accuracy tracker: every engine function (2,321) listed in `docs/accuracy-functions.tsv` with its status against the original, seeded from `docs/accuracy.md` and the intrinsic table's addresses; `scripts/accuracy_tracker.py` (update, check in CI, summary, next, set); process in `docs/accuracy-tracker.md` | #189 |
| Sound intrinsics checked (tracker): ambient sounds as in the original (`1450:02c5`): a sample with no loop in its header plays once instead of looping forever, and a looping sound plays on one item at a time; stop, is-playing, play and stop-all match | #192 |
| Actor script commands checked (tracker, 30 functions): changing an NPC's activity as in the original (`10e8:2cfa`): allowed while its weapon is out (ScummVM refused), the default activity resolved first, surrender always restarts; clearing combat puts the weapon away (`10e8:31a1`) | #195 |
| Faster accuracy runs: `scripts/accuracy_setup.sh` (prebuilt DOSBox-X instead of a 12-minute build, Ghidra project from private files, Templar build; idempotent) and `scripts/accuracy_batch.py` (next N functions decompiled with their callees in one Ghidra run next to ScummVM's code; `record` applies a batch's results); Ghidra helpers in `scripts/ghidra/` | #197 |
| Accuracy batch (80 intrinsics, 52 settled, rest noted): "jump to all white" and "jump to grey scale" stop the palette cycler as in the original (`1440:0853`, `1028:0605`); the random range takes its ends either way round (`12d8:0293`; ScummVM returned the low end); seven wrong demo-table addresses cleared; test palette-jumps-rnd | #199 |
| Accuracy batch 2 (80 functions: item and world intrinsics, audio glue; 63 settled): set quality changes only quality-family items (`10a0:0cee`; ScummVM: any family but 0); Vargas's shield reset only while it isn't used up (`1128:0000`); test setquality-vargas | #200 |
| Accuracy batch 3 (80 audio and music functions, 79 settled; most U8 MIDI/speech or port glue): mission music track 16 steps m16b, m16c, m16a as in the original (`11f8:0143`; ScummVM played the credits music every fourth time); test music-track16 | #201 |
| Accuracy batches 4-5 (160 functions, 153 settled, tracker only): file/archive/save glue, fonts, game info and data loading marked `na`, U8 speech/treasure/start `u8`; palette cycler run and constructor checked (`1438:011b`/`001c`); game start (`1020:0000`) left as one item for its own slice | #202 |
| Accuracy batches 6-7 (168 functions settled; fonts, palette storage, shapes and render surfaces marked `na`, U8 fades/inverter/SKF `u8`): get type flag reads the raw shape record bit as in the original (`10a0:0fef`; ScummVM's bit mapping was off for y, z and several ranges); test typeflags | #203 |
| Accuracy batch 8 (80 gump functions, 73 settled, tracker only): U8 gumps `u8`, HUD/credits/demo gumps `na`; the computer terminal (`1398:0034`, run `1398:08d2`, print `1398:0487`) differs in wrapping, page size and print timing, noted for a DOS timing run | #204 |
| Accuracy batch 9 (80 HUD and menu gump functions, 76 settled): HUD health and energy bars fill as the original (`11b0:0192`; ScummVM's were one pixel short below full); test hud-bars, `do energy N` | #208 |
| Accuracy batch 10 (80 gump framework, world view and difficulty menu functions, all settled, tracker only): port-side glue `na`, U8 drag and drop `u8` | #209 |
| Accuracy batch 11 (80 keypad, menu and U8 gump functions, all settled): keypad entry as the original (`13c0:0646`: Enter needs a digit, Esc closes with 0, 8 digits with leading zeros shown); test keypad-original | #213 |
| Accuracy batch 12 (80 minimap, modal, movie, quit and U8 gump functions, all settled, tracker only): Templar UI and glue `na`, U8 gumps `u8`, movie gump rows tied to the cutscene fixes (#95, #176) | #214 |
| Accuracy batch 13 (80 weapon shop and gump functions, 58 settled): weapon shop buying as the original (`13e0:174a`: exact credits are enough; 1 per weapon, 20 per ammo type, 10 otherwise); test weasel-buy | #215 |
| Accuracy batch 14 (80 widget, kernel and delay functions, 78 settled, tracker only): UI widgets and process bookkeeping `na`; the kernel's per-type run schedule (`11d0:0255`) and kill by item/type (`11d0:0d0e`) left for a comparison | #216 |
| Accuracy batch 15 (160 functions settled, tracker only): ScummVM debugger console, mouse/cursor glue, object id and process bookkeeping and engine glue `na`; seven time/cheat intrinsics found only in the Ultima 8 table `u8` | #217 |
| Accuracy batch 16 (80 engine and usecode-VM functions, 76 settled, tracker only): engine glue, usecode list/string/set containers and VM bookkeeping `na`; three Ultima 8-only intrinsics `u8`; left with notes: the usecode interpreter's per-opcode check, new game vs `1020:0127`, and moveKeyDownRecently (the original returns a key-down flag, `1478:31a2`, not a 2 s window) | #218 |
| Accuracy batch 17 (80 usecode-VM and actor functions, 76 settled, tracker only): VM process/stack/file glue `na`; 29 actor intrinsics and the Ultima 8 combat helpers `u8`; max energy, getEquip, isBusy and default activities checked; left with notes: createActor (with I_createActor), die, fire-origin offsets, and max HP (the original reads NPC data directly, ScummVM 2*str loses 1 on odd values) | #219 |
| Accuracy batch 18 (80 actor, animation and attack functions, 60 settled, tracker only): tactic-interpreter and firing-timer helpers checked against the earlier AI work, isFalling and default activities checked, dispatchers and glue `na`, Ultima 8-only combat/bark/ambush code `u8`; 20 left with notes (animation stepping vs `1150:1906`, turnTowardDir, setInCombatCru, setEquip, the missing default weapon on NPC load, kill lists) | #220 |
| Accuracy batch 19 (80 actor-process and movement functions, 64 settled, 2 fixes): the energy charger now keeps the Silencer in stasis until it ends and both chargers clear stasis however they end (`1128:1f1a`/`1fbe`/`1e14`); Crusader max HP is 150 for the Silencer and the NPC data value otherwise (`10e8:336d`). Test charger-stasis. Ultima 8 CombatProcess `u8`, Templar pad/modern movement `na`; movement core, death, ledge hang and auto-firer left with notes | #221 |
| Accuracy batch 20 (80 mover, pathfinder, AI-process and main-actor functions, 66 settled, tracker only): pathfinder, guard and pace pieces tied to their earlier checks, keycards and combat flags checked, Ultima 8 stats/heal/grant-peace `u8`, Templar mover helpers and glue `na`; left with notes: Silencer step, pathfinder run, loiter, can-carry (`13e8:00c8`), death, key actions, switchMap, spawn weapon upgrades | #222 |
| Accuracy batch 21 (80 pathfinder, AI-process and camera functions, 75 settled, tracker only): pace, surrender and teleport-to-egg pieces tied to their earlier checks, surrender sounds checked (`1100:04ab`); the generic A* pathfinder, resurrection, scheduler and targeted anims `u8`; No Regret processes and the debug mover `na`; camera ctors, follow and roof left with notes | #223 |
| Accuracy batch 22 (80 camera, container, map and damage functions, 61 settled, tracker only): item-hit damage rules and placement tied to their fixes (#178, #138), black roofs checked, the Templar wake-zone rules recorded as deviations, Ultima 8 weight/volume and weapon specials `u8`, list bookkeeping `na`; left with notes: camera run, map searches and sweeps, fast-area chunks (cache-in), auto-aim target list, destroy, crosshair, can-carry | #224 |
| Accuracy batch 23 (80 egg, fire-type, gravity and item functions, 72 settled, tracker only): egg hatch/unhatch and hatcher, landing and 12 Hz gravity, bullet splash tied to their earlier work; 31 item/egg intrinsics found only in the Ultima 8 table and Ultima 8 fireballs/barks `u8`; usecode event dispatch and glue `na`; left with notes: gravity move/init/setGravity/fallStopped, item animation types, glob expansion, damage roll, egg leaving the fast area | #225 |
| Accuracy batch 24 (80 Item functions, 68 settled, tracker only): explosion, hits, shots, hurl and fast-area entry tied to their fix PRs; isOn family, robot test, setShape, equip/unequip and egg events checked; Ultima 8 drag/gump/weight/bark helpers `u8`; accessors, glue and save `na`; wake area a deviation; left with notes: collideMove, move, fall, gravity start, destroy, use event, leaving the fast area, damage scaling, range/fire distance, stack merging | #226 |
| Accuracy batch 25 (80 item selection, sorter, map, minimap, missile, egg and snap functions, 66 settled, tracker only): Templar search targeting and outline `deviation`; FIXED.DAT records checked; Ultima 8 map patches, monster eggs, stack splitting and drag paths `u8`; minimap, glue and save `na`; left with notes: draw order, camera snap eggs, I_shoot trajectory, Crusader item init, search candidates/use | #227 |
| Accuracy batch 26 (sprites, shots, reticle, teleport eggs, world; 51 settled, 2 fixes): `I_use` gives no use event to a dead NPC or an NPC in combat other than the Silencer (`10a0:2667`); turning stasis on takes an in-combat Silencer out of combat (`10e8:3696`); test use-stasis-combat. Templar reticle options `deviation`; left with notes: sprite process, shot frames/search/end, controlled NPC setter, map switch | #228 |
| Accuracy batch 27 (leftover todos, shop UI, audio, game; 12 settled, 1 fix): usecode `I_destroyContents` works on families 6 and 7 only and empties a spawner's data item, so it never spawns (`10a0:14af`); test destroy-contents. Notes for later: ethereal pops (`10a8:2369`/`2533`/`24a8`: insert order, family 7 pop-to-end), kill-process flags, sound channel stealing, shop UI flow | #229 |
| Accuracy batch 28 (5 settled, 4 fixes): ethereal pops (`10a8:2369`/`2533`): only family 6 (or 7 for pop-to-end) takes the item, never a popped NPC, and an item popped onto a spawner becomes the NPC data it spawns; legal create at coords/point (`10a0:10db`/`104e`) uses canExistAtPoint's placement test; tests ethereal-pop, legal-create | #230 |
| Accuracy batch 29 (2 settled, 1 fix): Crusader equipment slots (`10e8:27c0`/`27f3`): usecode can equip weapons on NPCs (ScummVM's Ultima 8 equip types refused them), a taken slot refuses, and a weapon on an NPC without one becomes its active weapon; test set-equip | #231 |
| Accuracy batch 30 (3 settled, 1 fix): usecode direction intrinsics getDirToCoords/getDirToItem/getDirFromItem (`10a0:19e9`/`1a74`/`1a3f` → `10d0:0120`) use the original's halved points and 2:1 diagonal rule, 16 for the same point, and getDirFromItem's (dir + 4) % 8; test dir-intrinsics | #232 |
| Accuracy batch 31 (2 settled, 1 fix): getDirFromTo16 (`10d0:01c7`) uses the original's fixed-point ratio thresholds (4, 4/3, 3/4, 1/4) and getClosestDirectionInRange (`10d0:0000`) its 8-direction rule; test dir16-intrinsics | #233 |
| Accuracy batch 32 (7 settled, 1 fix): usecode hurl on a falling item only adds the speeds and keeps its gravity (`1038:12a6`); fall, create, movie overlay, setControlledNPCNum wrapper checked; test hurl-gravity | #234 |
| Accuracy batch 33 (3 settled, 1 fix): usecode destroy (`10a0:1365`) of eight box shapes makes what stands on them fall first; turnToward checked; test destroy-drops | #235 |
| Accuracy batch 34 (4 settled, tracker only): playMusic, getRangeIfVisible intrinsic checked, getRange U8-only, shot destroy helper is port glue; notes on killProcesses flags and the 27fe sprite branch | #236 |
| Accuracy batch 35 (7 settled, 2 fixes): weapon shop (segment `13e0`): ammo shapes 0x341/0x340 only from shop level 5/6, item stepping skips them, No restores the credits; tests weasel-ammo-list, weasel-cancel-credits | #237 |
| Accuracy batch 36 (3 settled, 1 fix): weapon shop flow (`13e0:0e9a`, `1098`): 17A on the first shop of a run, leaving movie and "anything else?" on Exit, 21E/21F after a cancelled purchase, Yes returns to browsing; test weasel-flow | #238 |
| Accuracy batch 38 (2 settled, 1 fix): weapon shop keys (`13e0:13b6`): Esc = Exit or No, Enter/Space = Buy, Tab = ammo/weapons, Y/J/O = Yes, N = No; test weasel-keys | #239 |
| Accuracy batch 39 (10 settled, 1 fix): weapon shop layout (`13e0:005c`, `07bb`): panel raised 15 px so it clears the HUD, original button/text/picture positions, two-line questions; test weasel-layout | #240 |
| Accuracy batch 40 (15 settled, 1 fix): computer terminals (`1398:03c8`, `0487`, `0a2a`, `0887`): original wrap, 20x13 grid ('*' takes no column), Esc/Enter/any-key and click rules; controller A/B unchanged; test terminal-original | #241 |
| Accuracy batch 41 (4 settled, 1 fix): HUD boxes vs `11b0:0192`: the item box shows with no item selected; weapon/ammo boxes checked; test hud-item-box | #242 |
| Accuracy batch 42 (1 settled, 1 fix): controlled NPC switch (`1130:2c09`) is a no-op for the NPC already controlled, so the Silencer stays in combat; test control-same-npc | #243 |
| Accuracy batch 43 (2 settled, tracker only): process kill priorities and the original's edge-scrolling camera recorded as deliberate deviations | #244 |
| Accuracy batch 44 (3 settled, tracker only): avatar stasis, credits and difficulty getters match the original | #245 |
| Accuracy batch 45 (5 settled, 1 fix): camera snap eggs use the original range (twice ScummVM's), test the footprint on the right side, first egg wins (snapping camera option) | #246 |
| Accuracy batch 46 (3 settled, tracker only): gravity process start and landing match the original; bounce step noted for a later pass | #247 |
| Accuracy batch 47 (3 settled, tracker only): sprite process create and shot sprite cleanup match the original; sprite frame timing noted for a DOS timing run | #248 |
| Accuracy batch 48 (4 settled, 1 fix): effect sprites (explosions, smoke, sparks, teleport flash) play at the original speed: a frame per `delay` ticks, not twice that | #249 |
| Accuracy batch 49 (tracker notes only): the original auto-firer and Silencer death process located and described for later DOS checks | #250 |
| Accuracy batch 50 (4 settled, 1 fix): inventory slots as the original: 5 weapons, 5 ammo kinds, 15 other items; a new weapon counts as taken | #251 |
| Accuracy batch 51 (3 settled, 1 fix): detonate key reaches DETPACs up to 0x1000 world units away, as the original (ScummVM half that); inventory key notes | #252 |
| Accuracy batch 52 (4 settled, tracker only): fire type table identical to the original, damage roll, container destroy; notes on item delete | #253 |
| Accuracy batch 53 (2 settled, 1 fix): teleport-to-egg stops his animations and honours its stasis argument, as the original | #254 |
| Accuracy batch 54 (1 settled, 1 fix): sound effects use the original's 8 + 4 voices and take the next voice in turn when all are busy, so new sounds are never dropped | #255 |
| Accuracy batch 55 (2 settled, 1 fix): loitering NPCs stay around the spot where they started, as the original (ScummVM let them drift) | #256 |
| Accuracy batch 56 (3 settled, 1 fix): standing NPCs on screen switch to their alert activity when they see the Silencer, as the original (ScummVM's stand never looked) | #257 |
| Accuracy batch 57 (3 settled, 1 fix): fire distance measured from the gun to the target as the original (usecode and NPC aim checks) | #258 |
| Accuracy batch 58 (9 settled, tracker only): U8-only helpers marked, ethereal stack peek checked; the original turn routine (1148:009c) mapped for a later fix | #259 |
| Accuracy batch 59 (2 settled, 1 fix): NPCs turn as the original out of combat (kneeling NPCs stay down, steps start at the current facing) | #260 |
| Accuracy batch 60 (3 settled, tracker only): item animation loop (1190:162b) and usecode move checked, U8-only setEquip marked | #261 |
| Accuracy batch 61 (2 settled, tracker only): leave-fast-area event and container contents destroy checked; egg reset on leaving the fast area noted | #262 |
| Accuracy batch 62 (1 settled, tracker only): egg reset on leaving the fast area matches the original (per-egg hatcher process) | #263 |
| Accuracy batch 63 (5 settled, 1 fix): usecode shoot flies to its target with the original's speeds (ScummVM aimed at the wrong point); legal move checked | #264 |
| Accuracy batch 64 (2 settled): combat start and difficulty damage scaling checked against the original | #265 |
| Accuracy batch 65 (2 settled, 1 fix): a deleted item leaves the auto-aim target list and the reticle re-picks at once, as the original; NPC death checked | #266 |
| Accuracy batch 66 (5 settled, 1 fix): NPCs made by usecode createActor get their NPC-data weapon, as the original; melee hit box marked unused in Crusader | #267 |
| Accuracy batch 67 (1 settled, 1 fix): hardest-difficulty spawn weapon table matches v1.21 (shape 0x57A takes the default type) | #268 |
| Accuracy batch 68 (1 settled, 1 fix): usecode doAnim honours its priority and kill arguments and refuses dead NPCs, as the original | #269 |
| Accuracy batch 69 (3 settled): usecode "true" slots are fixed-string tests that always pass in v1.21, timer tick and shot sprite frames checked | #270 |
| Accuracy batch 70 (1 settled, 1 fix): the attack process waits on its pathfinder directly, without ScummVM's extra 10-tick pause | #271 |
| Accuracy batch 71 (3 settled, 1 fix): the auto-aim target picker is the original's (directions by slope ratios, NPCs win over nearer items, none past 0x400) | #272 |
| Accuracy batch 72 (2 settled, 1 fix): a weapon switch sets the new weapon's kneeling or combat stand pose at once, as the original | #273 |
| Accuracy batch 73 (1 settled, 1 fix): fade to a colour takes VGA 0-63 levels (full brightness) and uses the original's step fade | #274 |
| Accuracy batch 74 (2 settled, tracker only): the search list and selection keys found in the original (13e8:33d9, 13e8:14b4) and match | #275 |
| Accuracy batch 75 (1 settled, tracker only): endgame intrinsic is Ultima 8 only; PL-1 auto-firer and death menu traced (notes) | #276 |
| Accuracy batch 76 (2 settled, 1 fix): the PL-1 auto-fires every 10 ticks while fire is held, as measured in the DOS original (ScummVM fired about twice as often) | #277 |
| Accuracy batch 77 (1 settled, 1 change): Silencer death traced in DOS ("Silencer terminated" 3 s after the hit, then only Esc opens the menu); by Illuminerdi's choice the menu still opens by itself, now 5 s after the sound (ScummVM 2 s) | #278 |
| Accuracy batch 78 (2 settled, 1 fix): the combat crosshair (and untargeted shots aimed at it) is measured from the middle of the Silencer, as the original (ScummVM was 48 units off to one side) | #282 |
| Accuracy batch 79 (1 settled, 1 fix): "Silencer terminated" plays 181 ticks after the killing hit, as measured in the DOS original (ScummVM waited for the death animation, then 150 ticks) | #283 |
| Accuracy batch 80 (1 settled, tracker only): combat keyboard turning measured in DOS (2 degrees per key event, 1.5 degrees per tick: same as ScummVM) | #284 |
| Accuracy batch 81 (1 settled, tracker only): the NPC hit reaction (look-around anims, robot explosion, pain sounds) matches the original 1158:01f0 | #285 |
| Accuracy batch 82 (tracker only): "move key down recently" traced in DOS: the original counts keys held right now (keyboard interrupt), not a 2 s window (notes) | #286 |
| Accuracy batch 83 (tracker only): only the wall security cameras' scripts use "move key down recently" (a camera cut held until a key is pressed; notes) | #287 |
| Accuracy batch 84: next inventory item goes by the original's inventory slots (pickup order, first free slot), not by item kind | #288 |
| Accuracy batch 85: next weapon goes by the original's weapon slots 1-5 (a new weapon fills the first free slot) | #289 |
| Accuracy batch 86 (tracker only): animation frame timing checked against a DOS run (a frame every repeat-byte ticks, as in the port); the original's off-screen frame skip noted | #291 |
| Accuracy batch 87 (tracker only): the original process scheduler checked in a DOS run (run levels for modal loops, no time slots; same effect as the port) | #292 |
| Accuracy batch 88 (tracker only): animated scenery timing checked in a DOS run (a step every typeflag-speed frames at 30 Hz, as in the port) | #293 |
| Accuracy batch 89 (tracker only): falling/thrown item physics compared line by line with the original (wall and floor bounces differ; port plan in the tracker) | #294 |
| Accuracy batch 90: thrown and falling items hitting a wall lose speed and rebound as in the original (a quarter, not half) | #295 |
| Accuracy batch 91: falling and thrown items stop where they land, as in the original, instead of sliding off an edge they only partly rest on | #296 |
| Accuracy batch 92: NPCs other than the one you control stop against walls and where they land when falling or thrown, as in the original | #297 |
| Accuracy batch 93: the game's "is a key held" check (security camera views) works as in the original: a key or pad button held right now, not a move in the last 2 seconds | #298 |
| Accuracy batch 94 (tracker only): the item move's side effects checked; the original's camera follow scroll (inside the item move) mapped for a later port | #299 |
| Accuracy batch 95: the classic camera (CAMERA FOLLOWS SILENCER off) follows as the original: it jumps ahead when he nears the edge of the screen, and camera smoothing glides those jumps | #300 |
| Accuracy batch 96: the classic camera frames snap egg and scripted views as the original (the camera point 60 px below the middle), matching a DOS screenshot | #301 |
| Accuracy batch 97: no roof cut in Crusader (the original draws everything over the Silencer's head); camera and fast-area rows settled, the original's fast area measured in DOS | #302 |
| The awake area is the original's fast area (about 1800x1400 around the camera, matched to DOS), as Illuminerdi asked | #303 |
| Accuracy batch 98 (tracker only): chunks entering and leaving the fast area and glob expansion compared with the original (10a8:02c7/0386/01e7) | #304 |
| The Silencer lands on ledges as in DOS: slows on the first hit, is pushed off by the edge he hangs over and slides off slowly, or comes to rest when two opposite corners are supported (`1038:06d2`); test fall-edge-slide | #305 |
| Accuracy batch 100 (tracker only): no ledge hang in Crusader, as in DOS (the Silencer has no climb animation, so the hang check never fires) | #306 |
| Accuracy batch 101 (tracker only): the original map sweep (10e0:0b39 with its per-item face test and hit recorder) compared with ScummVM's sweep and collideMove; port plan in the tracker | #307 |
| Collision sweep step 1: a move's blocked directions come from every blocker it crosses, as in DOS (10e0:032e); test sweep-dirs-all | #308 |
| Accuracy batch 103 (tracker only): sweep notes corrected (the support search counts solid items; the original's blocker choice equals ScummVM's earliest hit in effect; the flat-item height rule showed no effect in tests) | #309 |
| Accuracy batch 104 (tracker only): where a blocked move stops matches the original (touching on the hit axis, other axes within 2 units of rounding); CurrentMap::sweepTest settled | #310 |
| Accuracy batch 105 (tracker only): map searches settled (surfaceSearch and areaSearch match the original's search structs; getPositionInfo is a ScummVM helper compared at its callers) | #311 |
| Accuracy batch 106 (tracker only): the original ground step (10e0:162f) read: steps down onto support up to 9 below or up 8/9, with no sideways nudge round corners; port left for later (walking feel) | #312 |
| Collision sweep: the hit force passed to hit events matches DOS (10e0:123a); the teleport-egg search checked; test gravity-wall-hit logs the force | #313 |
| Collision sweep: the same-shape item combine after a blocked move (1080:0000) checked; no Crusader shape uses it (tracker only) | #314 |
| Enemy pathfinder: a new pathfinder replaces a running one and the end pose needs the weapon ready for combat stand, as DOS (1110:0000, 1110:072e); step loop checked; corner nudge kept by choice; test pathfinder-restart | #315 |
| NPC animations queue behind each other as in DOS (1150:0000 -> 11d0:17db), so a replaced guard route walks; test pathfinder-restart | #316 |
| Enemy pathfinder turns: original stand-step turn (1148:009c noCombat) traced; held back, it stalls a mission 1 guard attack (tracker only) | #317 |
| Enemy pathfinder turns as DOS: stand steps even in combat, one-step turns skipped unless forced (1148:009c noCombat); test pathfinder-restart | #318 |
| Attack tactic "pathfind to target" follows the moving target as DOS (1108:09a1 item pathfinder); other route starts checked; test attack-tactic-follow | #319 |
| Animation stepping: off-screen guards skipping frames (1150:1906) checked; it drops no shots, hits or sounds and keeps the anim length, so it stays out by choice; anim start and frame move noted (tracker only) | #320 |
| Hovering robot (shape 0x33C) drifts toward its target's height in combat, one unit per frame, as DOS (1150:1906 raw action flag 0x80); test anim-height-nudge | #321 |
| NPC unstoppable animations (death falls, attacks) stop moving for the rest once blocked, as DOS (1150:1906 +0x3b); test anim-blocked-unstoppable | #322 |
| Animation tracker start frame, next frame, actor flags checked against DOS (1150:17b2, 1150:1906): same in effect; U8-only and glue rows settled (tracker only) | #323 |
| Walk/run two-step animations checked in a DOS run: each walk process plays one half, as in Templar; ground step = the checked scanForValidPosition (tracker only) | #324 |
| Animation step move checked against DOS (1150:1906): fixes in #321/#322; off-ground sweep and z-only retry noted (only the hover robot and Silencer jumps use them); animation stepping focus done (tracker only) | #325 |
| Draw order: the DOS painter (1180:06dd) and its pair test (1198:0000) read and noted; port planned as an option (tracker only) | #326 |
| Draw order: the DOS pair test (1198:0000) ported as the option draw_order_original (off by default); test draw-order-original | #327 |
| Draw order: the Silencer's screen box takes in his weapon overlay as the DOS box 1198:095d (occlusion and clipping keep a protruding gun); test overlay-box | #328 |
| Draw order: the DOS paint (persistent sort graph, dirty-rect repaint 1198:13d5) compared with PaintDisplayList: same picture for the same pair order; draw order focus done (tracker only) | #329 |
| Silencer movement vs DOS: key handler 1130:12d6, anim start 1150:016f and fall starts read; differences noted on 8 mover functions (tracker only) | #330 |
| A blocked Silencer step tries the left side first, as DOS 1150:016f (debug switch move_side_order_original), and keyboard turns while walking or running re-aim the stride instead of restarting it (1150:31d9, move_turn_in_stride); tests side-step-order, turn-in-stride | #331 |
| The Silencer stops at the very edge of a real drop instead of walking off (ledge_stop), and an early jump while running at a ledge waits for the edge (jump_at_edge, reach one floor tile); tests ledge-stop, jump-at-edge | #332 |
| Accuracy tracker: super sprite shot sweep (1138:0ee8) checked, legal-create fast chunk (setFastAtPoint) recorded as a deviation | #333 |
| Accuracy tracker: animation step start (stepFrom, 1150:1906) checked, teleport target-list clear (10e8:29f2) recorded as a deviation | #335 |
| Accuracy tracker: new-game start (1020:0000, 10e8:3854) compared with CruGame::startGame, StartCrusaderProcess and newGame: same in effect | #336 |
| Accuracy tracker: map switch leads (teleport-to-egg process 1090:011f/022d) noted on World::switchMap and MainActor::I_switchMap | #337 |
| Map switch compared with the original (10a8:13dd unload 04c9 / load 05e3): NPCs are added to a new map and sent their cachein event from 255 down to 1, like DOS; keeping dropped items for a return visit stays a noted deviation | #338 |
| Script interpreter compared opcode by opcode with the original (1418:038b): "process exclude" (0x78) counts other processes like DOS (type 0xC = any, item 0 literal), and reading past the end of a list pushes 0 instead of unbalancing the stack | #339 |
| Script spawns like the original (usecode 0x57, 1418:038b): a spawned function that already finished hands back its result at once, so the script that spawned it carries on in the same tick instead of one tick late | #340 |
| Accuracy tracker: the original's switch-map script command found (1020:0861, from the intrinsic table read out of the running DOS game) and its mission-change reset noted | #341 |
| NPCs are numbered like the original: a freed NPC number is reused first, and each map load hands out the lowest free numbers again, so a new mission's guards start at 2 (10a8:05e3/1aef/2759); `do switchmap N`, `do npcs`, test mission-switch-npcs | #342 |
| Script interpreter list edge cases like the original: an empty (0) list is an empty list for subtract, "in list" and foreach instead of an error or a crash, subtract removes only the first match per element, and the popped temp word is sign-extended | #343 |
| Tracker notes: Silencer Down-while-walking, jump keys and blocked-run stance checked in DOS | #348 |
| Mission change rebuilds the item cache like the original: items created or dropped in a mission are gone afterwards, and a mission change to the current map reloads it | #351 |
| Fix a crash at a mission change after the pistol is handed over from the map (it stayed in the map's item lists while carried) | #352 |
| Tracker notes: mission change stop step (processes, crosshair, reticle, sound, target list) checked against the original | #353 |
| RecompLauncher's pad type (`RECOMPLAUNCHER_PAD`) picks the button prompts while they're on auto | #354 |
| macOS program icon: `templar.icns` drawn from the same SVG as the Windows and Linux icons, named in the app bundle | #355 |
| Silencer rolls look for room first as DOS 1150:016f (start ahead/behind, else kneel; debug switch move_roll_search); test roll-search | #334 |
| Classic movement: letting go during the run start plays the stop-and-draw like the original (switch `move_run_start_stop`) | #344 |
| Classic movement: forward from kneeling walks off at once like the original (switch `move_kneel_to_walk`) | #345 |
| No rolls, slides, steps or hops in the rebel base, like the original (switch `move_rebel_base_no_oneshots`) | #346 |
| Keyboard Caps Lock locks running and Shift then walks, like the original (switch `move_caps_run_lock`) | #347 |
| Classic movement: the roll keys play the original's rolls (switch `move_roll_anims_original`) | #349 |
| Classic movement: runs with the selected weapon in hand like the original (switch `move_armed_run`) | #350 |
| HUD ZOOM and MINIMAP ZOOM step by 0.25 (0.5x-3x in quarters; too big a zoom is lowered to the largest quarter step that fits) | #279 |
| Cutscenes as in the original: the game fades to grey over 40 ticks before a cutscene starts and snaps back when it ends; intrinsic 00F is the same call as the plain cutscene one (ScummVM used the no-fade variant for it and faded nowhere); docs/accuracy.md | #95 |
| Briefing backdrop as in the original: black while the grey fade runs at a mission start (no glimpse of the map), then flat dark grey (8,8,8) around the movie over the whole window at any size; tests briefing-backdrop-640/-1080p | #109 |
| Enemy spawners in missions 2 and later (shape 0x24F, 199 of them) hatch their NPC once when they come into view, as in the original (`10a0:2b30` → `10d8:0247`): difficulty check, template from the spawner's data item, default activity started; saves keep the data (save version 7); `do map N x y z` script command; test spawner-hatch | #124 |
| Crusader pathfinder step choice checked against the original (`1110:08e4`): skipped and last detour directions, both direction tables, blocked/turn flags and the shot check all match; no code change; docs/accuracy.md | #96 |
| Loading a save straight after starting the game sets the difficulty's BA-40 ammo data (the ammo box was missing and the pistol never ran out); test load-after-restart, with `#= first` setup runs in tests/run_tests.py | #110 |
| Stance icon above the HUD boxes (walk, run, tactical with the BA-40, crouch), built at runtime from the Silencer's own frames: white edge, grey fill, smoothed at screen resolution; Options > Gameplay > Stance icon (`stance_icon`); minimap top left by default | #89 |
| Line of sight as in the DOS original: security cameras raise the alarm and drop the turret panels, guards spot the Silencer (ScummVM's check ran along the floor and always failed); the reticle skips targets with no clear shot, such as turrets still behind their panels; docs/accuracy.md | #111 |
| Floor-hatch spewer bombs fly at 70% speed along the same arc (`bomb_speed`, debug menu AIM page) and never get the reticle; `do hurl`/`do find` script commands, test spewer-bombs | #144 |
| Accuracy reticle: the targeting reticle's size follows the chance the next shot hits (the game's own spread rules against the target's box), with no lock-on animation; MODERN RETICLE SHAPE draws it from shapes (Silencer red, smooth at screen resolution), off = the original sprite pieced from its lock-on frames; `reticle_accuracy`, sizes, "largest at" chance and opacity on the debug menu AIM page; `do reticle`, test reticle-accuracy | #152, #177 |
| Version rule: every merged fix or update adds 1 to the 0.X on the title screen; `bump_version.py --after/--check`, CI job `version`; screenshot tests show V0.X | #169 |
| Keyboard turning on the spot (arrow keys, tank controls) has its own Modern speed, 150% by default (debug menu TURNS: KEYBOARD TURN SPEED); the controller keeps its faster turns | #171 |
| Mouse pointer in play: the game's red arrow shows on mouse movement or a click and hides 5 seconds after the mouse was last used, or at once on controller input (never for touch); `expect pointer`, test mouse-pointer | #172 |
| Weapon out, the keyboard turns at the fast rate by default and Shift slows it for fine aiming (debug menu TURNS: SHIFT SLOWS WEAPON-OUT TURNS, on); the original is the other way round | #173 |
| Mission 1 fade-in matches DOS: no extra fade from white at a new game, the briefing puts back the black palette it found, and fades to the game palette or to black step every colour one level of 63 per tick (pale first, colour last); test mission1-fade-in | #176 |
| Minimap wall corners: wall ends closer than the Silencer is wide (96) are joined, so corners are drawn and the fog of war and the room search no longer see or walk through them; the room search keeps below the top of his floor (no way round over roofs or the floor above) and no longer counts the edge of the area as reachable, so scenery outside the buildings stays hidden; test minimap-corners | #175 |
| Bullet tracers: a glowing streak (white-hot core, orange glow) along each bullet the Silencer fires (BA-40/41, RP-22/32, SG-A1 and AC-88 pellets, at most 4 streaks a blast), moving at the shot's own speed and draining into the hit; drawing only, shots unchanged; Options > Gameplay **BULLET TRACERS** (`bullet_tracers`, on); src/game/bullet-tracers.h, tests tracers + bullet-tracers | #174 |
| Keycards on the loadout screen: after the equipment, one cell per colour (in the order first picked up, with a count), not counted against the slots; the engine remembers each card's colour (save version 9); `do keycard FRAME BIT` | #186 |
| Keyring: keycards share one loadout cell; highlighting it lists every card with the letter of the door ID it opens in this mission (IDs of the map's keycards and card readers, A, B, C...; colour alone doesn't tell cards apart). Credits out of the item wheel (no usecode: only the rebel base's shops spend them). `--dump-gumps` also writes the keycard and card reader shapes; tests loadout-keycards, item-wheel-credits | #190 |
| Lettered card readers: each wall reader (CARD_NS/CARD_EW) shows the letter of the door ID it opens on a plate 3 px bigger each way, slanted with the wall, in place of the coloured triangle; the keycard pickup notice and keyring cards carry the same letter. Frames rebuilt at runtime from the player's own reader/keycard art and added to the shapes; drawn in place of the item's frame (usecode still sees the original); `keycard_letters` (on); src/game/keycard-art.h, test keycard-readers | #193 |
| Keycard pickup notice: the original card picture, named with its letter ("KEYCARD F", the label's own font); each keycard gets its own notice instead of a count. Off with `keycard_letters` | #194 |
| Pickup notice layout: picture and name centred together with equal space each side, 10 px apart (closer if the box is narrow; the box grows by whole pieces if even 4 px won't fit), instead of the fixed 60 px picture slot; deviation from the original (docs/accuracy.md) | #198 |
| Battery: after `idle_screen_sleep` minutes (5) with no input the game lets the system turn the screen off (it keeps it on while played, as controllers don't reset the system timeout); in the background the timer thread does nothing and the audio device is paused; test screen-sleep | #205 |
| Aim: **AIM** in Options > Gameplay (`aim_mode`, PRECISE by default): the Silencer's shots leave his gun's barrel (found in each weapon's own overlay picture for the facing and stance) and land very close to the aim crosshair (spread 20% of the original, shotgun pellets 50%: a narrow cone around it); ORIGINAL keeps the game's. **AUTO AIM** (`auto_aim`, on): off drops lock-on and the targeting reticle, shots go to the crosshair. Tracers start at the barrel and stay lit there for their first frames; tests aim-no-auto, bullet-tracers | #206 |
| Tracers fade in over their first 20 game pixels from the barrel (the Silencer's 16 poses vs all-round aim) and are 30% shorter (tail 1.4 ticks, at most 224 units) | #210 |
| Debug menu AIM page: TRACER FADE-IN (`tracer_fade_px`, 0-60 game px, default 20) and TRACER LENGTH (`tracer_length`, 20-200%, default 100%) | #212 |
| Scanlines and CRT between whole zooms (1.25x, 1x at 1080p ...): the lines are a smooth wave per screen row instead of a shrunk pattern, so no slow bands; whole zooms unchanged; unit test `tests/filter` | #281 |
| Options > Video WINDOW SIZE offers only sizes that fit on the current display, plus the display's own size (e.g. 2400x1080 on a phone); `--display-size` stands in for the display in tests; test window-size-display | #280 |
| AUTO AIM off: shots keep the line the Silencer aims along but take the height of the first target it crosses (the auto aim's own targets and aim height), so short robots and wall turrets are hit like guards; before, level shots at gun height flew over them. `do shotlog on`; test aim-no-auto-heights | #290 |
| First public release: release notes file per version (`docs/release-notes/`), README downloads, RecompLauncher settings that match the game's own defaults (its camera setting was mislabelled and off) | this PR |

## Phase 1: standalone port, parity with ScummVM

Goal: a program that runs No Remorse on Windows, Linux and macOS without ScummVM, and plays the
same as ScummVM's engine does today.

1. **Lift the engine out of ScummVM** (done, #4). Keep `engines/ultima/ultima8` and replace
   the ScummVM services it uses (`common/`, `graphics/`, `audio/`, `video/`, `OSystem`, the config
   manager, the save-file manager) with a thin platform layer of our own. Keep ScummVM's copyright
   notices on every file taken from it.
   **Platform layer: SDL3** (decided 2026-12-12). We write our own SDL3 backend (window, renderer,
   audio stream, input, gamepad, file paths) rather than carrying over ScummVM's SDL2 backend.
2. **Build and CI**: CMake for Windows (MSVC), Linux (GCC/Clang) and macOS (Clang), with GitHub
   Actions building all three on every PR.
3. **Game data**: find and check the user's install (GOG folder, `game.gog` ISO or CD), with
   the data versions ScummVM's detector knows (English, German, French, Spanish, Japanese, demo).
   Report clearly when the data is missing or is a version we don't support.
4. **Audio and video**: the game's own sound effects and music (ScummVM plays Crusader music
   through its own mixer), and the cutscene movies (`MovieGump`, the game's `.avi`-style
   flics).
5. **Settings and saves**: an `.ini` style config in the user's config folder (resolution,
   scaling, volume, keys, cheats), and saves in the user's data folder. Reading ScummVM save
   games is a nice-to-have, not a requirement.
6. **Parity check**: play through all 15 missions on the GOG data with no crashes and no
   behaviour that differs from ScummVM. Keep a short list of scripted test saves (one per
   mission start) in `docs/test-plan.md` and the steps to reach them, since the saves themselves
   are game data and can't be committed.
7. **No Regret** stays out of scope for now. The engine supports it, so keep it building, but
   test and fix only No Remorse until Phase 2 is done.

## Phase 2: accuracy against the original DOS game

Goal: where ScummVM's engine is a "first approximation" of the original, replace it with what the
DOS game really does. The tool for this is
[dbxxtender](https://github.com/illum1nerdi/dbxxtender): it runs the original in a headless
DOSBox-X, stops at breakpoints, reads memory, records and replays fixed input, and compares state
dumps between the original and a rebuild.

1. **Comparison harness**: a native writer for dbxxtender's `dbxx-state 1` dumps (it ships a C
   header, `include/dbxx_state.h`) built into a debug build, so the same named values (avatar
   position, health, ammo, NPC states, active processes, RNG state) can be dumped from both games
   at the same moment and compared with `dbxxtender compare`. (Started: input script
   `state NAME` writes the Templar side natively, see `docs/state-dumps.md`, #44; the DOS spec
   file is next.)
2. **Repeatable runs**: record input against an original save state with fixed cycles, replay it
   in the original and feed the same input to the rebuild, then compare. Start with combat and
   movement, where timing differences are easiest to see.
3. **Known gaps in ScummVM's engine** (found in its source; each needs checking against the
   original before changing it):
   - `MainActor::removeItemCru` is not implemented (it only logs a warning). (Checked: only No
     Regret's intrinsic table uses it, so No Remorse never calls it.)
   - The intrinsic tables for the original v1.01 release and the Japanese release are
     placeholders that reuse the patched English table.
   - `I_playSFXCru` stands in for two different sound intrinsics that the source says are "not
     exactly the same". (Done for No Remorse, #94: Intrinsic015 starts the sound without stopping
     the item's others; Intrinsic045 restarts the same sound if the item already has it.)
   - `PaletteFaderProcess::I_jumpToAllBlack` / `I_jumpToNormalPalette` don't resume or stop the
     palette cycler, and `I_playMovieCutsceneAlt` doesn't do the original's fade (Cutscene fade done, #95: the grey fade belongs to the plain cutscene call, which intrinsic 00F also is; 093/0AA have none. Palette cycler done, #93: the original
     pauses it for fades and all-black and resumes it after, the other way round from the source
     comments.)
   - Placement checks (`CurrentMap` "is valid position" for a shape) approximate the original's
     method of swapping in a test shape. (Done for "can exist at", #133: the original tests any shape
     as a solid block of its size; "can exist at point", #138: own flags, zero height counts as 1.)
   - Item family 7 is not treated as a container, and items aren't popped into containers
     for type 7, both of which the original does. (Done, #124: the note in #91 was wrong. Each
     spawner shape 0x24F holds one data item, and the original's enterFastArea hatches an NPC
     from it; ScummVM never spawned these 199 enemies in missions 2 and later.)
   - Egg reset, NPC info reset and the avatar-move checks in `Item::move` are marked as
     differing from the original. (Egg hatching checked, #130: the same as the original's egg
     process `1090:0718` except the lowest height, now included. The "NPC info reset" global is
     `1478:085f`, cleared only while the developer cheat screen is open, so it never applies in
     play. Avatar move, #143: the big shield's zap sprite moves by his offset, as in `10a8:1df5`.)
   - Actor hurl distance is reduced by a hack ("hurl people a bit less hard in crusader")
     until the real values are known. (Done: the original throws with the whole step, #90.)
   - Pathfinder flag handling in `CruPathfinderProcess` is marked "double-check in disasm".
     (Checked, #96: the same as the original's `1110:08e4`, including both direction tables; docs/accuracy.md. Solid-target stop fixed, #154: the flag is the target's, and the stop needs the test step to hit the target.)
   - Loading a save calls every item's cache-in event, and the source isn't sure that matches.
     (Checked, #102: ScummVM calls cache-in for the whole map on map entry and never on a save load.
     The original caches items in chunk by chunk around the camera (`10a8:13dd` → `10a8:02c7` →
     `10a8:2b30`), on map entry and again as the view moves. After a load, `10a8:1612` resets the
     map number so the view area is cached in again. Matching it means cache-in by view area,
     which is still open; docs/accuracy.md.)
   - The pickup gump uses a fixed number of text boxes where the original varies it by text
     length (Done, #92.)
4. **Mission-breaking bugs**: ScummVM has fixed several (for example the Mission 12 softlocks,
   ticket #14680). Re-run every mission's critical path after each accuracy change so fixes
   from either side don't regress.
5. **Documentation**: every behaviour changed in this phase gets a line in `docs/accuracy.md`
   saying what the original does, how it was measured (dbxxtender run, address, dump), and
   where the rebuild does it now. This is also what we can offer back to ScummVM.
6. **Every function, systematically** (Illuminerdi, 2026-12-15): bring the whole ScummVM engine as
   close to the original as possible, not only the known gaps above. Every function in
   `scummvm/engines/ultima/ultima8` has a row in `docs/accuracy-functions.tsv` (status, original
   address, notes; `scripts/accuracy_tracker.py`, process and progress in
   `docs/accuracy-tracker.md`). Work through the `todo` rows: find the original routine (Ghidra,
   the intrinsic tables' addresses, callers), compare, run it in dbxxtender where the behaviour
   depends on timing or data, then mark the row `checked`, `fixed` (with a test) or `deviation`.
   Order: what the player sees most (combat, movement, NPC AI, items, usecode intrinsics), then
   gumps and the rest. Each hourly run takes the next functions and lands them as one PR.

## Phase 3: base features

Goal: the features that make this the best way to play the game today. Each one is a setting,
and with all of them off the game behaves as in Phase 2.

1. **Widescreen and high resolution**. ScummVM's engine already renders the world at any
   `width`/`height` (it has 320x200 and 640x480 modes and grows the visible map). Work left:
   - 16:9, 16:10 and 21:9 presets plus window resizing, with integer and smooth scaling.
   - HUD and menus anchored to screen edges instead of the 640x480 frame, with an option to keep
     them centred.
   - Make sure the wider view doesn't wake NPCs or eggs early: the original activates things
     by what's on screen, so the activation area stays the original size unless the player
     turns that off. (Done: Options > Display > Wake the whole view, off by default; `do fastarea`
     test, #39.)
   - Cutscenes and fullscreen screens stay 4:3, pillarboxed.
2. **Controller support** (SDL3 gamepad API):
   - Twin-stick style: left stick moves, right stick aims, triggers fire and use. Also a classic
     mode that maps the original keyboard controls to the pad.
     (Done: left stick moves, right stick aims, RT fires, LT holds still to aim; see
     `docs/controls.md`. Classic mode done as tank movement: Options > Controls, the stick
     works like the PC arrow keys, #31.)
   - Combat rolls, side steps, crouch, weapon and item cycling, inventory and datalink on
     buttons, with rumble on hits and explosions. (Done. In No Remorse the datalink is an
     inventory item, so the item buttons cycle to it and use it.)
   - Menus and the keypad/terminal screens navigable by pad, with on-screen button prompts.
     (Done: difficulty, game menu, save/load, options, dialogs, keypads and terminals.)
   - Rebinding for keyboard, mouse and pad in the settings menu. (Done: Options > Controls >
     Controller buttons / Keyboard keys, with Mouse buttons under Keyboard keys.)
3. **No engine slowdowns**. The original slows down or stalls when a lot happens at once, for
   example when many explosions go off together or when floor panels fall after being walked
   over or destroyed. Plan:
   - Measure first: build scenes that trigger each case (chained explosions, collapsing floors,
     many crates destroyed, many NPCs pathfinding) and log frame time and process counts per
     tick. (Started: `--profile`, the `do barrels` chained-explosion scene and first numbers in
     `docs/performance.md`; a 400-barrel chain stalled one tick for ~0.35 s, now 41 ms after indexing processes by item and pid (#41, #42); drawing the ~800 overlapping explosion sprites afterwards went from 43 ms to 17 ms per frame (#43); falling catwalk panels cost
     about 3 ms, scene in `tests/stress/catwalk.txt`, #38.) Find each in the original with dbxxtender too, to see whether the stall comes from
     CPU load in DOS (gone on modern hardware) or from game logic that runs work in a series
     of ticks (which a port reproduces exactly).
   - Explosions: `Item::explode`, `FireballProcess`, `SpriteProcess` and the damage pass spawn
     one process each and search the map for everything nearby. Batch the damage searches
     and sprite updates so a chain reaction costs about the same as one blast.
     (Done for now, 2026-12-14: after #41-#43, #54 and #66 a 400-barrel chain stalls one tick
     for ~41 ms and draws at ~16 ms per frame, which is fast enough. No more explosion, sorter
     or drawing-speed work unless it becomes a problem again.)
   - The Silencer reacting late to the floor going away: in the original he falls freely about
     1.4 s after the panel under him (measured in DOSBox-X from a real save); the engine never
     noticed while he stood still. (Done: he falls at once; Options > Gameplay > Instant
     falling off restores the original's wait. He also walks into holes left by fallen panels
     now, instead of resting on the thin beams around them. Chests and crates still hold him:
     jumping onto one no longer leaves him stuck in a fall that never ends.)
   - Falling panels and gravity: `GravityProcess` moves each falling item and tests collisions
     against the whole nearby map every tick. Use a spatial grid for the collision tests, settle
     items that have stopped, and let a whole collapsing floor fall as one group.
   - Item sorting and drawing (`ItemSorter`) at high resolution with many sprites on screen.
     (Parked with the explosions above: fast enough now.)
   - Keep game logic at the original tick rate (fixed timestep) so speed changes never change
     gameplay. Rendering runs at the display's refresh rate with interpolated positions.
   - Done means: the stress scenes hold 60 fps on a low-end laptop with no visible pause, and
     the gameplay result (who dies, what breaks, where things land) still matches the original.
4. **Multithreading**, so the game holds its frame rate on a wide range of Android phones and
   TV boxes (many cores, each slow, with big and little cores and thermal throttling) and on
   low-end PCs. Today the engine is single-threaded, like ScummVM's: one main thread polls
   input, runs the game logic (the kernel's processes and usecode), sorts and paints every
   sprite into the software frame buffer (`ItemSorter`, `RenderSurface`), converts that frame
   and uploads it, and presents it. The only other threads are SDL's: the audio thread, which
   runs ScummVM's mixer (sound effect and music decoding happen there), and a 10 ms timer
   thread for the timer manager. Zoom and scaling already run on the GPU. Plan:
   - Measure first: a per-frame timing breakdown (logic, sort, paint, convert and upload,
     present) in the debug overlay and logs, recorded on a few reference devices (a low-end and
     a mid-range phone, an Android TV box, a low-end laptop), so each change is chosen and
     checked by numbers.
   - Rendering off the main thread: when a frame's logic is done, the main thread hands a
     snapshot of what to draw (the sorted sprite list, palette, camera, gumps) to a render
     thread, which paints, converts, uploads and presents while the next tick's logic runs.
     The snapshot is double buffered and read-only, so the game state is never touched by two
     threads.
   - Parallel painting: split the frame into horizontal strips painted by a small worker pool.
     Each worker writes only its own rows, so the picture is the same whatever the thread
     count or timing. This matters most at high resolutions and wide views.
   - Audio decode ahead of time: decode music and long sound effects into buffers on a worker,
     so the audio callback only mixes and never underruns on a slow core.
   - Asset loading on workers: decompress shapes, flex archives and movie frames in the
     background, and prefetch the next map's shapes during loading screens and mission
     briefings. Save game compression too.
   - Deterministic by design: game logic stays on one thread at the original fixed tick rate.
     Worker output never depends on scheduling (fixed work splits, no shared random numbers,
     results joined in a fixed order). A `threads` setting (auto, off, or a count) and a
     `--threads=N` flag let the tests run every input-replay script with threads off and on and
     require the same game state, the same dumps and the same screenshots, byte for byte.
   - Android: size the worker pool from the number of cores (`SDL_GetNumLogicalCPUCores`), keep
     the logic and render threads on the fast cores where the system allows it, and pace frames
     to the display's refresh rate.
   - Done means: the Phase 3 stress scenes hold 60 fps on the low-end reference phone, and every
     replay test gives identical results with threads off and on.

## Phase 4: more platforms and distribution

1. **Android**:
   - SDL3 Android project (Gradle, NDK) building an APK from the same CMake tree, with a
     CI job that builds it.
   - Game data picked by the player through Android's file picker (Storage Access Framework)
     and copied into app storage, since we can't ship it.
   - Touch controls: virtual twin sticks and buttons, sized and placed by the player, with
     controller support from Phase 3 working on Android too.
     (Done in #14: APK and CI, file-picker import, touch controls in a fixed layout and
     controllers. Release signing key done in #46. Sizing done: Options > Controls > Touch control
     size and opacity, #82. Left: placing the controls.)
   - Performance on slower phones depends on Phase 3 multithreading.
   - Phone screens are widescreen, so this depends on Phase 3 widescreen and HUD anchoring.
   - Lifecycle: autosave on going to the background, and the game menu opens so the player comes
     back paused (#72); the game and HUD stay inside the display's safe area, clear of notches and
     punch holes (#78). (Done.)
2. **RecompLauncher**: list the game in RecompLauncher, so players can install and update it
   from there. `recomplauncher.json`, the packaging script and their CI checks are in the repo
   ([docs/RECOMPLAUNCHER.md](docs/RECOMPLAUNCHER.md) has the program's contract and the steps).
   Still to do: submitting the repo on recomplauncher.com once the first release is out (a form
   that needs a developer account signed in with the repo owner's GitHub, not a pull request to
   their repo).
3. **Releases**: tagged builds for Windows, Linux (AppImage), macOS (universal) and Android on
   GitHub Releases, made by CI, with release notes. (Done: Windows, Linux .tar.xz and AppImage, macOS
   universal and Android; a tag `v<version>` publishes them, see `docs/RELEASES.md`, #45, #47, #48.
   Mac icon done (#355). Left: notarizing.)

## Phase 5: further enhancements

Ideas to take on once the base is solid, each behind a setting:

- Higher quality audio: resampled sound effects, optional replacement music packs.
- Better lighting and effects: smooth palette fades, optional smooth sprite scaling. (Screen
  filters done: Options > Video > Screen filter, Clean, Smooth, Scanlines or CRT.)
- Quality of life: quick save and load at any time, an aim assist option for controllers,
  difficulty options, a level select for completed missions, achievements.
- Modding: loading replacement shapes, sounds and usecode from a mods folder.
- No Regret support, brought to the same level as No Remorse.
- Speedrun and accessibility options: a timer, colour-blind friendly reticle and HUD, subtitles
  for cutscenes and barks.

## References

- ScummVM's engine: `engines/ultima/ultima8` in
  [scummvm/scummvm](https://github.com/scummvm/scummvm) (GPL-3.0-or-later). ScummVM rates No
  Remorse "Good": playable all the way through, with minor issues
  ([compatibility page](https://www.scummvm.org/compatibility/DEV/ultima:remorse/)).
- ScummVM bug tracker, component "Engine: Ultima": <https://bugs.scummvm.org>.
- dbxxtender: <https://github.com/illum1nerdi/dbxxtender>.
