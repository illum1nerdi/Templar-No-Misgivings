# Templar - No Misgivings

A rebuild of the 1995 DOS game *Crusader: No Remorse* for modern systems, starting from
[ScummVM](https://www.scummvm.org)'s Ultima 8 / Crusader engine (which grew out of the
[Pentagram](https://pentagram.sourceforge.net) project). It builds as a standalone program on an
SDL3 platform layer of its own, with no ScummVM launcher or plugins. Licensed under the
GNU GPL, version 3 or later, the same as ScummVM.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

## How to play

You need your own copy of Crusader: No Remorse for DOS: the Steam release (2026), the GOG release
(its install folder or its `GAME.GOG` file) or the original CD (`.iso`, or `.cue` with its `.bin`).
The game's data is never included here. Templar finds a Steam or GOG install on its own (see
below).

1. Download the file for your system from the
   [latest release](https://github.com/illum1nerdi/Templar-No-Misgivings/releases/latest):
   - **Windows** (10 or later): the `windows-x64.zip`. Unzip the whole folder and run `templar.exe`.
   - **Linux**: the `.AppImage` (make it executable, then run it), or the `linux-x64.tar.xz` folder.
   - **macOS** (11 or later): the `macos-universal.zip`. The app isn't notarized, so the first
     start needs right-click > Open.
   - **Android** (8 or later, arm64): the `.apk`.
2. Start it. It imports the data from a Steam or GOG install by itself; if it can't find one,
   point it at your copy (see [Running](#running); on Android it asks).

RecompLauncher can do this for you as well: see [docs/RECOMPLAUNCHER.md](docs/RECOMPLAUNCHER.md).

## Building

You need CMake 3.20+, a C++17 compiler and SDL3. zlib, libpng and FreeType are optional but
recommended. If CMake can't find SDL3 it downloads and builds it (`-DTEMPLAR_BUNDLED_SDL3=ON`
forces that).

Windows with [MSYS2](https://www.msys2.org) (the setup CI uses):

```
pacman -S mingw-w64-x86_64-{gcc,cmake,ninja,sdl3,zlib,libpng,freetype}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

Linux: install your distribution's compiler, CMake, Ninja, and SDL3 (or the X11/Wayland/ALSA/
PulseAudio development packages so the bundled SDL3 can build), then the same two `cmake`
commands. The program is `build/templar(.exe)` with `ultima8.dat` beside it.

### Always-current local Windows build

```
powershell -ExecutionPolicy Bypass -File scripts\install_local_autobuild.ps1
```

builds `origin/master` now and installs a scheduled task (every 10 minutes and at logon, no
window) that rebuilds it whenever master moves. The result is a standalone folder,
`build-latest\` (templar.exe, ultima8.dat and the MSYS2 DLLs it needs; `BUILD_INFO.txt` names the
commit). It builds in a private worktree, `build-auto\`, so your checkout and uncommitted changes
are never touched; files you add to `build-latest\` (such as `portable.txt`) are kept. If the
game is running the update waits for the next run. Log: `build-auto\update.log`. Remove the task
with `-Uninstall`.

## Running

```
templar --prepare --game=<Steam or GOG folder, GAME.GOG, GAME.BIN, .iso, .cue or CD folder> --data=<folder>
templar --data=<folder>
```

`--game=auto` imports from a Steam or GOG install on this computer, and `templar --find-game` lists
the ones it sees. A plain `templar` with nothing imported yet does the same by itself. Steam
libraries come from Steam's `libraryfolders.vdf` (app id 3066890, or 3066900 for No Regret; set
`TEMPLAR_STEAM_DIR` for a Steam folder in an unusual place), GOG installs from GOG's registry entries,
GOG's default folders and a look one folder deep on each drive (`D:\Games\Crusader No Remorse`, with
GOG's `goggame-*.info` or `GAME.GOG` in it). A folder that holds only the CD image (the Steam release's
`GAME.BIN`, GOG's `GAME.GOG`) is read through the image. A CD image copied straight into
`<folder>/game` is extracted there on the next launch (the image stays). GOG's installed files are
version 1.21; its `GAME.GOG` holds version 1.01, which runs but is less tested, so installs are tried first. The
credits files are only on the CD (the DOS game reads them from the CD drive): an import from a GOG
folder takes them from its `GAME.GOG`, and Credits in the menu copies them out of a CD image on
first use when they are missing.

`--prepare` copies the game's files into `<folder>/game` and checks they are a version the
engine knows. Settings live in `<folder>/templar.ini`, saves in `<folder>/saves`, logs in
`<folder>/logs`. Without `--data` the folder is `$RECOMPLAUNCHER_DATA`, then `data/` beside the
program if a `portable.txt` is there, then your user data folder. `--game-dir=<dir>` plays straight
from an install folder instead.

Options for testing and debugging (`templar --help` lists them all):

| Option | What it does |
| --- | --- |
| `--mute` | no sound |
| `--headless` | no window and no sound (implies `--mute`) |
| `--windowed`, `--fullscreen`, `--scale=N` | window mode for this run |
| `--resolution=WxH` | game resolution for this run (the options menu sets it for good) |
| `--safe-insets=L,T,R,B` | stand-in display cutouts in pixels (tests): the game stays inside the rest, as it does in a phone's safe area |
| `--virtual-time` | the clock moves one frame at a time, as fast as the PC allows: runs are repeatable |
| `--play-input=<script>` | replay recorded keyboard, mouse and controller input |
| `--record-input=<script>` | record your input to a script |
| `--screenshot-dir=<dir>` | where screenshots from scripts go |
| `--exit-after-frames=N`, `--exit-after-ms=N` | quit on their own |
| `--load-slot=N` | load a save on start |
| `-d N`, `--debug-flags=a,b` | engine debug output |
| `--set key=value` | a `templar.ini` setting for this run only (repeatable), e.g. `--set search_highlight=outline` |
| `--log-events` | print `Event:` lines (search target changes) for the tests |
| `--profile=FILE` | write logic/draw time (sorting, sprites, presenting) and process count per frame (see `docs/performance.md`) |
| `--dump-gumps=<dir>` | write every menu shape and font in the game data as PNGs (for building new art; keep the output out of the repo) |
| `--storage-anywhere` | the loadout screen opens the base locker on any map (for tests) |

Several copies can run at once, each with its own `--data` folder.

## Menus and controllers

The menus (difficulty, game menu, save/load, options, dialogs) are Templar's own, in `src/ui/`,
drawn from the game's own art and fonts and laid out for both 640x480 and widescreen. They work
with a controller, keyboard or mouse: D-pad or left stick to move, A to choose, B to go back,
LB/RB to change tabs, X to delete a save, Start to open or close the game menu. The button
prompts at the bottom follow whatever you last used, and show Xbox, PlayStation or Nintendo
buttons to match the controller (Options > Controls > Button prompts, or `button_prompts` in
`templar.ini`, picks one for good). The game menu's Status panel shows total kills, humans killed,
robots destroyed, explosions and rounds fired for the current save; they are stored in the save file. At higher resolutions the menus are drawn
at the largest whole-number scale that fits (2x at 1080p) with square pixels, never stretched.

### Loadout and base storage

The controller's Back / Select button (or L on the keyboard; it can be rebound in Options > Controls;
held for half a second it opens the full map instead, and Start opens the game menu) pauses the game and opens the loadout: a
grid of every weapon and item the Silencer carries, each cell the size of the HUD's weapon box.
A equips the weapon (or selects the item) and goes straight back to the game; Y uses an item
such as a medikit. Under the selected weapon it shows its numbers from the game data: damage per
hit (and pellets for the shotgun), blast radius, how fast it fires, and its clip or energy cost. Click the right stick (or press I) to hide or
show the stats; the choice is remembered. On the rebel base the storage locker opens beside it as a second grid (14
weapons, 40 equipment slots). A moves a weapon or a whole stack to the other side, Y moves one,
X picks a thing up so you can put it where you want (in the locker, that swaps two cells), LB/RB
jump between the grids, and B closes. The original carry limits still apply (one of each weapon,
20 clips, 10 of most items). The locker is kept in the save file (`TPLLOCKER`).

## HUD meters

The health and energy meters at the bottom show their numbers, current/max (hit points out of
150, energy out of the battery's 2500, 5000 or 10000), in the grey of the meter border. To fit
10000/10000 the two meters are 20 pixels wider and the gaps between the five boxes narrower; the
extra width repeats the border's own pixels, nothing is stretched. Options > Gameplay > Meter
numbers (`hud_meter_numbers` in `templar.ini`) turns them off and brings back the original layout.

The heart beside the health meter shows how many medikits the Silencer carries. Options >
Gameplay > Medikit count (`hud_medikit_count`) turns it off.

Card readers on the walls show the letter of the keycard that opens them (A, B, C... per
mission; the colour alone doesn't tell two cards apart), on a bigger plate in place of the coloured
triangle. The loadout keyring shows the same letters on its cards, and the pickup notice names the
card with its letter ("KEYCARD F"). The art is
rebuilt at runtime from the game's own reader and keycard pictures; `keycard_letters=false` in
`templar.ini` brings back the original art.

## Camera

**Camera follows Silencer** (Options > Gameplay, on by default) keeps the view on the Silencer instead
of the original's snapping between areas. The game moves him 30 times a second in uneven steps, so a
camera locked to him jerks the screen; instead the view trails him on a soft spring, updated at the
display's rate, so the map scrolls evenly and eases in and out as he starts and stops. It moves in
whole game pixels (nothing is drawn between pixels or stretched) and only changes what is drawn:
the game itself, what wakes up and what is "on screen" to the game, still follow the Silencer
exactly. Teleports and cuts to other cameras jump at once; earthquakes still shake.
**Camera smoothing** (Options > Gameplay, right under it) sets how softly it follows, from LOCKED to
300 ms in 20 ms steps (default 200, about how many ms behind him it runs); it takes effect at once,
no restart. In `templar.ini` it is `camera_smoothing_ms`.

Wherever the view reaches past a level's edge, the space beyond is plain black. (An experiment that
stopped the camera at level edges is mothballed: the code is kept, off, behind `camera_keep_in_level`
in `templar.ini`; see src/game/edge-camera.h.)

## Autosaves

The game saves by itself every 5 minutes of play and keeps the last three autosaves, apart from your
own saves. Each new autosave goes to the top and pushes the others down; the oldest is dropped. They
are listed first in **Load game** (Autosave 1 is the newest) and never shown in **Save game**, so
they can't be overwritten by hand. Only play counts: time in menus, movies and pauses doesn't. A due
autosave waits for a safe moment: not while he is falling or dead, during a cutscene, or in the five
seconds after he is hit. On Android the game also autosaves when it goes to the background (after
at least 30 seconds of play since the last one). **Autosave** in Options > Gameplay sets the interval
(off, 5, 10, 15 or 30 minutes); in `templar.ini` it is `autosave_minutes` (0 = off).

## Updates

When it starts, the game looks for a newer stable release on this project's GitHub page and offers it
in the main menu (at boot, or the next time you pause). **UPDATE** downloads it in the background and
then restarts the game by itself into the new version; if you were in a mission it autosaves first and
the new version loads that save, so you carry on where you were. **LATER** asks again next start,
**SKIP** never offers that version again. Windows, Linux (folder or AppImage), macOS and Android update
themselves; a copy in a folder the game can't write to gets a link to the download page instead.
RecompLauncher, Steam, Flatpak and Snap keep the game up to date themselves, so the game doesn't check
there. **Check for updates** in Options > Gameplay (`update_check`) turns it off; `templar --check-update`
and `templar --update` do the same from a terminal. Details: [docs/updates.md](docs/updates.md).

## Touch controls

On Android the game shows on-screen controls: a move stick on the left, an aim stick on the right
and buttons for fire, stand, use, roll, crouch, search, weapons, items, the loadout and the menu.
They hide while a controller is connected. **Touch control size** (60 to 160%) and **Touch control
opacity** (20 to 100%) in Options > Controls change how big and how solid they are; in
`templar.ini` they are `touch_size` and `touch_opacity`. On a PC, `TEMPLAR_TOUCH=1` shows them.

## Pausing when you switch away

On Android, going to the background (another app, the home button, the screen turning off) opens
the game menu, so you come back to a paused game and pick **Resume** when ready. It does this while
you're playing, not during a cutscene or with a menu, keypad or terminal already open. On a PC the
same can happen when the window loses focus. In `templar.ini` these are `pause_on_background`
(on by default) and `pause_on_focus_loss` (off by default). Input scripts test them with
`app background`, `app foreground`, `app focus-lost` and `app focus-gained`, which go through SDL
like the real events.

While the game is in the background nothing runs: the game loop waits, the timer thread stops and
the sound is paused, so a phone or handheld can sleep. The game keeps the screen on while you play
(a controller doesn't count as activity for the system's screen timeout), but after 5 minutes with
no input at all it lets the system turn the screen off again, following the system's own timeout.
`idle_screen_sleep` in `templar.ini` sets the minutes (0 keeps the screen on).

## Searching

With **Auto search target** on (Options > Gameplay, on by default), the game always marks the
nearest item you can search or use, so you don't have to press search first. The marker sticks
to an item for half a second before moving to a nearer one, so it doesn't flicker between two
items as you walk past them (`search_sticky_ms` in `templar.ini` changes the time). The search
button (Y on a controller, S on the keyboard) steps through every item in reach, nearest
first; an item you pick stays picked while it is in reach. A (or Enter) uses the marked item.
**Search highlight** chooses an outline traced around the item's own sprite (the default) or the
game's triangles, and **Outline colour** picks one of six colours for it: Crusader red (the default), yellow,
cyan, white, green or magenta, for players who find red hard to see (`search_outline_color`).

## Testing

```
python tests/run_tests.py --smoke-only                       # no game data needed
TEMPLAR_GAME_DIR="D:/Games/Crusader No Remorse" python tests/run_tests.py
```

The full run replays every script in `tests/scripts/` headless with `--virtual-time` and compares
its screenshots with the hashes in `tests/expected/` (made from the GOG release, v1.21).
The game folder needs the CD's credits files (`static/credits.dat`, `cred.dat`, `cred.pal`) for the
`credits-*` scripts: an import from a GOG folder with its `GAME.GOG` has them.
`--update` accepts new screenshots. The script format is described at the top of
[src/platform/input-script.h](src/platform/input-script.h).

## Credits

The engine is ScummVM's `engines/ultima/ultima8`, by the ScummVM team and, before it, the
Pentagram team; see [scummvm/AUTHORS](scummvm/AUTHORS) and
[scummvm/COPYRIGHT](scummvm/COPYRIGHT). Every file taken from ScummVM keeps its original
copyright and licence header. [UPSTREAM.md](UPSTREAM.md) records the ScummVM commit this is
based on and every change made to its files. *Crusader: No Remorse* is a trademark of Electronic
Arts; this project is not affiliated with EA or Origin Systems.

The controller drawings on the Controls screen are "Controller style 1, 3 and 4" by xUMR
(OpenGameArt, CC-BY 4.0), recoloured; see [data/pad-art/CREDITS.txt](data/pad-art/CREDITS.txt).
