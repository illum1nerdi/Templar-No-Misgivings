# Updates

The game looks for a newer **stable** release of
[illum1nerdi/Templar-No-Misgivings](https://github.com/illum1nerdi/Templar-No-Misgivings/releases) when it
starts and offers it in its menus. Code: `src/platform/updater.h` (the flow), `update-logic.h` (versions,
release JSON, SHA-256, zips, the file swap), `http.h` (downloads), `src/ui/update-screen.cpp` (the prompt),
and on Android `TemplarActivity.java` and `UpdateReceiver.java`.

## What the player sees

1. When the game starts, a thread of its own asks GitHub's API for the latest release
   (`GET /repos/illum1nerdi/Templar-No-Misgivings/releases/latest`, which never returns drafts or
   pre-releases). Nothing shows if the game is up to date, offline, or GitHub's hourly limit for
   unauthenticated requests (60 per address) was reached; it tries again next start.
2. If the release is newer than this build (`0.X` numbers compared part by part, so 0.10 > 0.9), the main
   menu (at boot, or the next time the game is paused) shows **UPDATE AVAILABLE** with UPDATE, LATER and SKIP.
   LATER asks again next start; SKIP never offers that version again (`update_skip_version`; a newer one is
   offered).
3. UPDATE downloads the release file for this kind of install with a progress bar (CANCEL stops it), checks
   its size and its SHA-256 against the digest GitHub publishes for every release file, and unpacks it into
   a `.templar-update` folder beside the program, all off the game's thread.
4. Then the game restarts into the new version by itself. If a mission is under way it first takes an
   autosave (the newest of the three rotating ones), and the new version loads it straight away, without the
   intro movies. The new version says once, in the menu, which version it was updated from.

Options > Gameplay > CHECK FOR UPDATES (`update_check` in templar.ini) turns the check off.

## Why a restart

A running program's code can't be swapped for another's in place, on any of the systems: the old code is in
memory until the process ends. Everything that can happen while the game keeps running does (the check, the
download, the checks on it, unpacking); the restart is the last step only, the game does it itself, and
the player lands back where they were. Nobody reopens anything.

## Per system

| Install | Release file | How the new version goes in | Restart |
| --- | --- | --- | --- |
| Windows folder | `...-windows-x64.zip` | Each file the release has is renamed `NAME.old` (Windows lets a running program and its DLLs be renamed, not deleted) and the new one moved in. | `CreateProcess` on the new `templar.exe` with the same command line |
| Linux folder | `...-linux-x64.tar.xz` (unpacked with `tar`) | The same, folders too (`lib/`) | the new `templar` with the same arguments |
| Linux AppImage | `...-linux-x86_64.AppImage` | The `.AppImage` file itself (`$APPIMAGE`) renamed `.old`, the new one moved in | the new AppImage |
| macOS | `...-macos-universal.zip` | `Templar.app` swapped whole | `open -n Templar.app --args ...` |
| Android | `...-android-arm64.apk` | Android's package installer (the player confirms; the first time Android also asks to let the game install apps). Same package name and signing key, so saves and settings stay. | Android stops the app to install it. Up to Android 9 the game reopens itself; from Android 10 Android doesn't let an app in the background open, so a notification ("tap to carry on") opens it (on Android 13 and later if the player allowed notifications, which the game asks for when an update starts). |

The `.old` files are deleted the next time the game starts (they are listed in `.templar-update-old.txt`).
If a step fails before the restart, everything already moved is put back and the old version keeps running;
if the new version can't be started, the old files are put back the same way.

Files the release doesn't have are never touched: a portable `data/` folder (saves, settings, the
imported game) beside the program stays as it is.

## When it doesn't update itself

- **RecompLauncher** (`RECOMPLAUNCHER=1`, on Android the intent extra): no check at all; the launcher keeps
  the game up to date (`docs/RECOMPLAUNCHER.md`).
- **Flatpak, Snap, Steam** (`FLATPAK_ID`, `SNAP`, `SteamAppId`/`SteamGameId`): no check; the store updates it.
- **Test runs** (`--headless`, `--virtual-time`, input scripts, `--exit-after-*`): no check, unless
  `TEMPLAR_UPDATE_URL` points the checker at a test server. `TEMPLAR_NO_UPDATE_CHECK=1` turns it off too.
- **A build folder** (no `recomplauncher.json` beside the program, which every release folder has), a folder
  the game can't write to (`Program Files`, a system install), or a macOS app run from a read-only place
  (App Translocation): the prompt offers the release's web page (DOWNLOAD PAGE) instead of UPDATE.

## Command line

- `templar --check-update`: says whether a newer release is out, its page and the file this install would
  use.
- `templar --update`: downloads it and puts it in place, then exits (the next start uses it).

## Releases and the checker

- Only releases marked as full releases are offered. Publish a test build as a **pre-release** and the game
  ignores it.
- The checker finds its file by the names `scripts/package_release.py` gives them (the version in the name
  is the tag's without the `v`), so keep those names; any other file whose name ends the same way is used if
  the exact name is missing.
- GitHub computes the SHA-256 `digest` of every uploaded release file itself; nothing to do in the workflow.

## Tests

`python3 tests/update/test_update.py build` (CI on Windows, Linux and macOS; no game data, no network): the
logic, zips made with Python (including unsafe ones that must be refused), the swap and its undo, downloads
through redirects from a local server (libcurl, and the curl program on Linux and macOS), and the real
program in a fake release folder: `--check-update` and `--update` against a fake "latest release", a damaged
download, a pre-release, GitHub's rate limit, and on Linux an AppImage. The in-game prompt, download, autosave,
restart and resume were also run end to end against the real game files with the same fake server.
