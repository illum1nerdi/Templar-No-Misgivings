# RecompLauncher support

[RecompLauncher](https://recomplauncher.com) installs, sets up, updates and starts game ports straight
from their GitHub releases, on Windows, Linux, macOS, Steam Deck and Android. Its rules live in
[elripalda/RecompLauncher `docs/`](https://github.com/elripalda/RecompLauncher/tree/main/docs), mainly
[ADD-SUPPORT.md](https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md),
[DEVELOPERS.md](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md) and
[ANDROID.md](https://github.com/elripalda/RecompLauncher/blob/main/docs/ANDROID.md). This page is how
Templar: No Misgivings meets them. Read it before changing the program's command line, where it
writes files, or the release workflow.

What's in this repo for it:

| File | What it does |
| --- | --- |
| [`recomplauncher.json`](../recomplauncher.json) | The manifest: what copy the player brings, the setup step, how to start, settings, saves |
| [`scripts/package_release.py`](../scripts/package_release.py) | Packs a build into correctly named release files, with the manifest at the top |
| [`tests/recomplauncher/test_recomplauncher.py`](../tests/recomplauncher/test_recomplauncher.py) | Schema check, the rules the schema can't check, and the packaging; CI job `RecompLauncher` |

## Submitting: no pull request to RecompLauncher

RecompLauncher doesn't take a file or a pull request in its repo. The manifest is only read from
**our own releases** (a `recomplauncher.json` that is only in our repo does nothing for players).
Getting listed is a form on their site. So the steps, once we have a working build:

1. Tag a release (`v0.1`) with the files `package_release.py` makes attached to it. Mark it a
   pre-release while it's a test build: RecompLauncher only installs full releases for normal
   players, and can open a pre-release as a beta.
2. Install RecompLauncher, turn on Settings → Developers → Developer tools, use "Add a build" on the
   unpacked Windows or Linux build and fix anything its Developer tab marks red or yellow. Set the
   game up once with a real copy and play it from the launcher.
3. Submit the repo at <https://recomplauncher.com/submit?platform=pc>: give
   `illum1nerdi/Templar-No-Misgivings`, say which parts it supports (Easy Setup, settings, saves) and
   switch on Android in the Builds step once there is an APK.
   This needs a free developer account (<https://recomplauncher.com/developers>, sign in with GitHub)
   on the GitHub account that owns the repo.
4. In that account, claim the listing to get the verified tick, edit the page and art, and read
   player reports with logs.
5. Change the README badge's link from `https://recomplauncher.com` to
   `https://recomplauncher.com/game/<id>` once listed (the id is in
   <https://recomplauncher.com/pc-catalog-web.json>, matched by `repo`).

After that every release we publish reaches players by itself. Don't tag releases for changes
players don't get (docs, CI): each one is a download and a new run of the setup step for everyone.

## The program's contract

The engine port provides exactly this; if it changes, the manifest must change with it (and the test
with it).

**One program**, `templar` (`templar.exe` on Windows, `Templar.app` on macOS), at the top of every
release. It is both the game and the setup step; never a separate builder or installer.

**Playing**: `templar --data=<dir>`

- Reads the game's data from `<dir>/game`, which the setup step filled.
- Writes everything it makes under `<dir>`: settings `<dir>/templar.ini`, saves `<dir>/saves`, logs
  `<dir>/logs/*.log` (keep the last few runs), caches `<dir>/cache`. Nothing in `%APPDATA%`,
  `~/.local/share`, Documents or the registry, and nothing next to the program (under the launcher on
  Linux that is `{install}/usr/bin`, which every update replaces).
- Without `--data`: use `RECOMPLAUNCHER_DATA` if set, otherwise `portable.txt` beside the program,
  otherwise the user's config and data folders that ROADMAP.md plans (`SDL_GetPrefPath()`). `RECOMPLAUNCHER_DATA` wins over portable mode.
- Without the launcher (no arguments, no `RECOMPLAUNCHER`), behaves as a normal desktop game.
- Exit codes: `0` on a normal quit, `3` when the game data is missing or damaged. Add new ones to
  `exit_codes` in the manifest.
- Settings are an INI file (as ROADMAP.md's Phase 1 plans) with a `[settings]` section holding these
  keys, each `true`/`false`, all written out with comments when the game creates the file: `fullscreen`, `high_resolution`, `frame_limiting`,
  `frame_skipping`, `camera_with_silencer`, `cheats` (the ScummVM ultima8 engine options for this
  game). Other keys and sections (volume, keys, resolution) can sit beside them; the launcher keeps
  keys it doesn't know as they are. The launcher edits these keys before each start and reads them back after; renaming one
  means changing `settings` in the manifest.

**Setup step**: `templar --prepare --game=<copy> --data=<dir>`

- No window, never waits for input. Prints UTF-8 lines `progress <0..1> <text>` as it goes and the
  reason for a failure last, in words a player can act on.
- `<copy>` is one of: the GOG or Steam install folder, a folder of the CD's files, GOG's `GAME.GOG` (a CD
  image), an `.iso`, or a CD's `.bin` (the launcher passes the `.bin` when the player picks a
  `.cue`). Raw 2352-byte sectors and 2048-byte ISO 9660 both have to work.
- Finds the game's data in it and copies what the engine reads into `<dir>/game`, so the game plays
  without the copy afterwards.
- Checks `usecode/eusecode.flx` against the versions ScummVM knows (its `detection_tables.h`). Not
  Crusader: No Remorse at all: print `wrong-input game <reason>` and exit non-zero, so the launcher
  asks for the copy again. A known but not fully supported version (CD 1.01/1.10, French) is
  accepted with a warning line.
- Keeps an import version of its own. When `<dir>/game` already holds the current import, prints
  `progress 1 Already built` and exits 0 (this step runs again after **every** release).
- Without `--game` (the launcher leaves it out with `keeps_copy` when the player deleted their copy),
  re-checks and re-imports from `<dir>/game` itself.
- Deletes `<dir>/game/templar-import.done` before it writes anything and writes it last, so a
  cancelled run never looks finished. Cleans up a half-finished run when it starts (the launcher
  kills the whole process tree on Cancel, so `finally` blocks don't run).

**Environment the launcher sets**: `RECOMPLAUNCHER=1`, `RECOMPLAUNCHER_DATA`,
`RECOMPLAUNCHER_MODE` (`bigpicture` → start full screen and fully usable on a controller) and
`RECOMPLAUNCHER_PAD` (`xbox`/`playstation` → button prompts: used while the game's button prompts setting is `auto`, before the connected pad's own look; test `launcher-pad-prompts`). With `RECOMPLAUNCHER=1` there must be
**no self-update or update check** of any kind, on any system.

**Never** ship game data: no ISO, no `GAME.GOG`, no files extracted from it, in the repo or a release.

## Release files

`scripts/package_release.py` makes these; keep the release workflow on it.

| System | File | Program at its top |
| --- | --- | --- |
| Windows | `Templar-No-Misgivings-v1.2.0-windows-x64.zip` | `templar.exe` |
| Linux | `Templar-No-Misgivings-v1.2.0-linux-x64.tar.xz` and `Templar-No-Misgivings-v1.2.0-linux-x86_64.AppImage` (the same folder) | `templar` / `AppRun` |
| macOS | `Templar-No-Misgivings-v1.2.0-macos-universal.zip` | `Templar.app` |
| Android | `Templar-No-Misgivings-v1.2.0-android-arm64.apk` | n/a |

- `recomplauncher.json` at the top of each zip and tarball and at the AppImage's root.
- Portable files only, never an installer; one folder on top inside a zip is fine.
- Linux: build once in an `ubuntu:22.04` container (that's the `glibc 2.35` in the manifest), pack
  that folder both ways, link with `-Wl,-rpath,'$ORIGIN/lib'`, and check the AppImage runs unpacked
  (`--appimage-extract`, then `env -u APPIMAGE squashfs-root/AppRun` from another folder).
- Debug symbols or a source archive go in their own files with `symbols` or `source` in the name.
- Tag every release `v<version>` and say what changed in the notes, even in one line.

## Android

RecompLauncher on Android installs the APK from the same (or its own) GitHub release; there is no
manifest inside the APK, it uses the PC release's `recomplauncher.json`. Requirements for our
Android build:

- Release APK **signed with one release key forever** (keystore as a base64 CI secret, never
  committed), `versionCode` up every release, the same `applicationId` every release.
- `arm64-v8a` (or universal); not a headset build.
- `MAIN`/`LAUNCHER` activity, plus `LEANBACK_LAUNCHER`, a banner and touchscreen not required, so it
  shows on Android TV boxes; fully playable on a controller.
- Pick the player's copy with `ACTION_OPEN_DOCUMENT` (the launcher offers the copy there).
- Cloud saves: add RecompLauncher's save door, `RecompSaveDoor.java` copied unchanged to
  `src/main/java/com/recomplauncher/savedoor/`, with the provider and `<queries>` entries from
  DEVELOPERS.md ("Save door"). If phone and PC saves are the same files in the same places, add
  `"android_saves_shared": true` to the manifest then, not before.
- Launched from the launcher it gets the intent extra `RECOMPLAUNCHER=1`: no update checks then
  either.

## Recomp Standards still open

From DEVELOPERS.md's "Recomp Standards", for when there is a build:

- A short "How to play" at the top of the README (the copy you need and where it goes): done.
- Settings in a commented INI file, logs in a known place, controllers through SDL with remapping,
  no admin rights, no downloads at first start: part of the contract above.
- Verified Copies: the manifest has no `check` or `dumps` yet. DOS discs have no ID the launcher reads,
  and `dumps` needs sizes and CRC32s from Redump for the CD release, which nobody has checked yet.
  Add them only from Redump, never guessed. Until then the setup step's own check does the job.
- [Recomp Achievements](https://github.com/elripalda/RecompAchievements): optional, events fired from
  our code.
