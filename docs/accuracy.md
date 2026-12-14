# Accuracy against the DOS original

Phase 2 of [ROADMAP.md](../ROADMAP.md): every behaviour checked against the original DOS game
(v1.21) gets a line here, saying what the original does, how it was measured and where the
rebuild stands. The original runs in a headless DOSBox-X driven by
[dbxxtender](https://github.com/illum1nerdi/dbxxtender) (its NE support maps the program's 16-bit
segments to the addresses Ghidra shows); Templar's side comes from input-script state dumps
(`state NAME`, see [state-dumps.md](state-dumps.md)). Addresses below are Ghidra's NE addresses
for `CRUSADER.EXE` v1.21 (segment N at selector `0x1000 + 8*(N-1)`). No game data or memory dumps
are kept in this repository.

## How the original keeps its data

- Item data is a set of parallel arrays indexed by object number (object 1 is the Silencer),
  each in its own segment, reached through far pointers in the data segment (`1478:xxxx`):
  `7DED` x/2 (u16), `7DF1` y/2 (u16), `7DF5` z (u8), `7DF9` shape (u16), `7DFD` frame (u8),
  then more arrays. The save game stores the same arrays in the same order.
- NPC data: a far pointer at `1478:7E1E` to 256 records of 0x79 bytes, indexed by object
  number; hit points (u16) at +0, energy (u16) at +0x57.

## Checked

| Behaviour | Original | How it was measured | Templar |
| --- | --- | --- | --- |
| Silencer's position and shape at the start of mission 1 | x/2 30328, y/2 29656, z 16, shape 1 | item arrays read after the briefing | same (`state-dump` test) |
| Silencer's hit points at the start of mission 1 | 150 | NPC record | 150 |
| Maximum energy per battery type | none 0, chemical 2500, fission 5000, fusion 10000 (battery type in `1478:7E33`) | decompiled `10e8:3483` | same (`MainActor::getMaxEnergy`; ScummVM's comment "docs say 2500, code says otherwise" is wrong: the code says 2500 too) |
| Targeting reticle position | item's x, y (moved back `(fx>>1)*16` along the longer footpad side only), z + 8·h', where h' = h for footpad height h < 2, h/2 for 2-3, h/2+1 for 4 and up, and 2 less again for items that aren't NPCs (object number above 255). Guards (h 10): 48 up, on the chest | decompiled `1130:0459` (picks the target, sprite shape 0x59A) and `10a0:1531` (moves it with the target) | same (`TargetReticleProcess::getReticlePoint`, `reticle-aim` test). ScummVM used the footpad centre at the item's base z minus 8, so the reticle sat at the guards' feet |
| Line of sight (`I_getRangeIfVisible`, intrinsic 042; security cameras, guards' `canSeeControlledActor`, surrendering NPCs) | `1128:1c01`: sweep the looker's whole box (footpad x·32, y·32, z·8, from its shape) from its location to the other item's location with z raised by 8·(h−1) for footpad height h ≥ 2 (`10e0:0b39`); seen if the first solid item the box runs into is the other one (`10e0:032e` → `10e0:0228`, flags +0x31/+0x32). Range: largest of \|dx\|/2, \|dy\|/2, \|dz\| over 16, +1 if that has low bits, 0 above 48. `1128:1b09` (guards) checks distance first, then calls `1128:1c01` | decompiled | same since this check (`Item::getRangeIfVisible`; the original's "first hit" also depends on the order it visits items, Templar takes the earliest hit). ScummVM swept a point from centre to centre at both items' base z, so on level ground the line ran along the floor and the floor blocked it: cameras never saw the Silencer (no alarm, no turrets) and guards never spotted him; `camera-alarm-turrets` test |
| Which target gets the reticle | the picker (`1120:0158`) takes NPCs first, then items with shape flag 0x10, then the nearest, in the facing direction, within 0x400 (x and y halved); `1130:0459` then places the reticle only if the fire-distance check (`1128:1755`) finds a clear shot from where he stands, else none | decompiled | same range limit and shot check since this check (`TargetReticleProcess::findTargetItem`). ScummVM had neither, so the reticle found turrets still hidden behind wall panels; `camera-alarm-turrets` test |
| Where shots aim at a target | x − fx·8, y − fy·8 (footpad from the shape, flip ignored), z from footpad height h: base + 8h, −8 for h 1-2, −16 for h ≥ 3, then +8 if the attacker's z is more than 0x2F below the target's base z, or −16 (h 6) / −24 (h ≥ 7) if more than 0x2F above it | decompiled `1128:00ee` (used by firing, `1128:11da`, and the fire-distance check, `1128:1755`) | same (`Item::getTargetPointForAttackerZ`). ScummVM compared the attacker's z with the top of the target instead of its base, so on level ground shots at guards aimed 8 higher, and took x and y from its centre with half the height added to y (`Item::getCentre`) |
| Energy is drained by shield hits before hit points | energy 2000 → 1440 → 960 → 320 → 0, then hit points 150 → 68 → 0 while guards fire | NPC record sampled every 3 s | same order (`MainActor::receiveShieldHit`) |
| Silencer's inventory at the start of mission 1 | datalink, a hidden 0x598 item, pistol (20 rounds), one spare clip, blastpac, energy cube; the energy cube is selected | item arrays read right after the briefing (no input); mission 1's start egg (`MISS1EGG`) creates pistol, clip, blastpac, battery, shield and cube | same items, except the number of spare clips, which depends on the difficulty (see Deliberate differences; `start-inventory` tests, `do inventory`) |
| Which item is selected after picking one up | every newly added inventory item becomes the selected one (also new credits); a new weapon is made active only when none is | decompiled `13e8:0330` (add item): it calls `10e8:3671` (store the selected item, NPC record +0x19) unconditionally, `10e8:362d` (active weapon, +0x15) only if `10e8:33b0` returns none | same since this check (`MainActor::addItemCru`). ScummVM selected a new item only when nothing was selected, so a new game started on the datalink instead of the energy cube |
| How hard an actor is thrown when an animation step leaves him unsupported (stepping off a ledge or chest edge) | the whole last step: hurl with current minus previous position, gravity 2, after switching to the fall animation unless already in one | decompiled `1150:3090` (calls hurl, `1038:12a6`, which starts a gravity process with a 0x14 sleep or adds to a running one) | same since this check (`ActorAnimProcess::run`). ScummVM threw actors with a quarter of the step ("hurl people a bit less hard ... until the movement bugs are fixed") |
| Items inside family 7 items (shape 0x24F, 199 placed in missions 2 and later) | "pop to end" (`10a8:2533`) puts items into family 6 and 7 items, "pop to container" (`10a8:2369`) into family 6 only; the fixed-item loader (`10a8:05e3`, ITEMCACH.C) uses pop to end, so each 0x24F holds the one shape-2 data item that follows it in FIXED.DAT. Nothing else tests for family 7 (decompiled every function) and no usecode names shape 0x24F or family 7 | static analysis | no difference in play: ScummVM's `MonsterEgg` holds no items, so those data items load loose at the map's corner (x 2, y 0), where nothing uses them |
| Width of the pickup notice (top left, when an item is picked up) | the item name's width plus 15, rounded down to whole 28-pixel pieces, plus two pieces; 28 high; notices stacked 32 pixels apart from (4, 4) | decompiled `1188:049c` | same since this check (`CruPickupGump::InitGump`; the background piece in the data is 28 wide). ScummVM always drew 5 pieces (140 pixels), so short names got a box much wider than the original's |
| Palette cycling (the blinking and flowing colours) during fades and black screens | the cycler (`1438:001c`, its process is at `1478:6828`) runs only while its paused flag (+0x40) is clear; a fade process sets it when created (`1440:0000`) and clears it when it ends (`1440:0f2f`); "jump to all black" (`1440:07da`) sets it, "jump to normal palette" (`1440:0a7c`) clears it | decompiled | same since this check (`PaletteFaderProcess`). ScummVM kept cycling through every fade and black screen, so the cycling colours were a few steps further on when play started (2 pixels differ in the first frame of mission 1) |
| Script sounds (`I_playSFXCru`, intrinsics 015 and 045) | 015 (`10a0:3934` → `1450:021e`) frees finished slots, takes a free one (table at `1478:69ac`, 11 bytes: channel, item, sound, volume) and starts the sound; it stops nothing. 045 (`10a0:3991` → `1450:03ad`) looks for a slot with the same item and sound and plays it again on that channel, else does what 015 does. Volume by distance from the avatar (`1450:0000`) | decompiled | same since this check for No Remorse. ScummVM used one intrinsic for both and stopped every sound of the item first, so overlapping script sounds on one item (e.g. a machine's hum and its clank) cut each other off. Volume not compared yet |
| Cutscene fade (`I_playMovieCutscene`, intrinsics 00F, 0D2, 093, 0AA) | 00F (`10a0:3abb`) and 0D2 (`10a0:3a5b`) both call `1468:3f77` and ignore the item. Its player (`1468:3abc`) pauses the palette cycler, fades the game palette to grey over 0x28 ticks and waits (`1440:0ea3` → `1440:05be`, Y = 0.299R + 0.587G + 0.114B), then plays; at the end (`1468:3c23`) it puts the saved palette straight back. 093/0AA (`10a0:3a9f` → `1468:4060`) skip the fade and the palette swap | decompiled | same since this check for No Remorse (fade, wait, snap back). ScummVM mapped 00F to the no-fade variant and never faded. The original also shows the background in the movie's palette with a grey ramp (`1468:354a`); Templar leaves it grey |
| Pathfinder step choice (`CruPathfinderProcess::nextDirection`) | `1110:08e4`. Detour mode (+0x3e) starts at the second entry, skips entry 2 and stops before entry 7. Its directions step by ±2 from the last direction + 8, with the sign set by the random flag (+0x4f) and the turn flag (+0x3f). The direct tables are `1478:1ff7` {0,2,-2,4,-4,6,-6,-8} when the random flag is set, else `1478:1fff` (the same, mirrored). On a detour the turn flag = index & 1. Shoot-instead check: in combat, not controlled, target set, on screen, `fireDistance` → stand, attack process told, turn at end | decompiled | same as ScummVM, no change. Open: the original's solid-object stop tests bit 1 of the test animation's result (process result +0x12) where ScummVM tests `SUCCESS`; the result's bit meanings in `1150` aren't mapped yet |
| Item cache-in (event 4) on map entry and save load | `10a8:13dd` (map + camera chunk window `1478:7dd4..7dda`): on a map change it loads the map's items (`10a8:05e3`, ITEMCACH.C), then for each newly visible chunk it adds family-3 items to the egg hatcher (`10a8:01e7`) and caches in the rest (`10a8:02c7` → `10a8:2b30`: sets item flag 0x2000, then runs the per-family cache-in work). Chunks that leave the window are cached out (`10a8:0386`). `10a8:1612` sets the map number to -1 and recentres, so the whole view area is cached in again | decompiled | differs, not changed yet. ScummVM caches in every item of the map once on map entry (`CurrentMap::loadMap`) and none on a save load (`World::load` only calls `setMap`) |

Input script `do inventory` logs the active weapon, the selected item and every item the
Silencer carries (shape, frame, quality); `tests/scripts/start-inventory.txt` checks mission 1's start.

Input script `do targets <range>` logs both points (reticle and shot aim) for every live NPC
within range of the Silencer, and the game logs a `reticle on` event when the reticle picks a
target; `tests/scripts/reticle-aim.txt` checks them on mission 1's first room.

## Deliberate differences

- Energy at the start of a new game: mission 1's start egg (`MISS1EGG`) sets the Silencer's
  energy to 2400, below the starting battery's 2500. Templar starts a new game with the battery
  full (setting `full_battery_start`, on by default; off keeps 2400). The original read 2000 in a
  state saved after the briefing, likely after a shield hit; not confirmed at the moment of
  control.
- Spare pistol clips at the start of a new game: mission 1's start egg (`MISS1EGG`) gives the
  Silencer one spare clip (shape 0x33D, quality 1) on every difficulty. Templar gives 3 on
  Mama's Boy and Weekend Warrior, 2 on Loose Cannon and 1 (as the original) on No Remorse. There
  is no setting for it. Only the start of a new game changes; loaded saves keep what they hold.
  Tests `start-inventory` (Loose Cannon), `start-inventory-mama`, `-easy` and `-hardest`.
