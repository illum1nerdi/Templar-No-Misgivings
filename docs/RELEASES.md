# Releases

`.github/workflows/release.yml` builds, packs and publishes a release.

## Making one

Versions are 0.X while the game is a prerelease: each new version adds 1 to X (0.1, 0.2, ...
0.9, 0.10, 0.11 and on, with no limit). The main menu shows it in its bottom left corner
("TEMPLAR: NO MISGIVINGS V0.X"), and `templar --version` prints it.

Every pull request merged to `master` that fixes or updates anything adds 1 to X (Illuminerdi's
rule), so the number on the title screen changes with every change. Before merging, after merging
`master` into the branch, run `python3 scripts/bump_version.py --after origin/master`: it sets the
version to one more than master's (it does nothing if the branch is already ahead). The `version`
job in `build.yml` fails a pull request whose version isn't ahead of its base branch's. Repeatable
runs (`--virtual-time`, the screenshot tests) show `V0.X`, so bumps don't change screenshot hashes.

1. The version on `master` is already new (see above).
2. Push a tag `v0.X` on that commit. The workflow refuses a tag that doesn't match the version.
3. CI builds Windows (MSYS2 MinGW), Linux (Ubuntu 22.04, bundled SDL3) and Android (arm64, signed
   with the release key from the repository secrets `ANDROID_KEYSTORE_BASE64`,
   `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASSWORD`; a tag without them
   fails), packs each with `scripts/package_release.py` and publishes a GitHub release. Its notes are
   `docs/release-notes/v0.X.md` if that file exists, otherwise GitHub's generated list of pull
   requests with a line saying the game files aren't included.

The files are named the way RecompLauncher looks for them (see `docs/RECOMPLAUNCHER.md`):

| File | Contents |
| --- | --- |
| `Templar-No-Misgivings-v<version>-windows-x64.zip` | `templar.exe`, `ultima8.dat`, every MinGW DLL it needs, directly or through another DLL (SDL3, libpng, FreeType, zlib, GCC runtime...), `recomplauncher.json` |
| `Templar-No-Misgivings-v<version>-linux-x64.tar.xz` | `templar`, `ultima8.dat`, `lib/` (libpng, FreeType), `recomplauncher.json`; SDL3 is built in |
| `Templar-No-Misgivings-v<version>-linux-x86_64.AppImage` | the same folder as one runnable file (AppRun, `templar.desktop` and the icon from `packaging/linux/`) |
| `Templar-No-Misgivings-v<version>-macos-universal.zip` | `Templar.app` (arm64 and x86_64 in one program, `ultima8.dat` in `Contents/Resources`, ad-hoc signed, macOS 11 or later), `recomplauncher.json`; SDL3 is built in |
| `Templar-No-Misgivings-v<version>-android-arm64.apk` | the signed APK |

The game's update checker (`docs/updates.md`) offers players the newest release that isn't a
pre-release or a draft, and finds its file by these names: publish test builds as pre-releases, and
keep the names.

## Dry runs

Run the workflow by hand (Actions > Release > Run workflow), or change the workflow or the
packaging scripts in a pull request: it builds and packs everything, checks that the staged
Windows program starts with only Windows' own folders on `PATH` and that the Linux one finds its
libraries, and uploads the files as the `release-dry-run` artifact. Nothing is published.

`scripts/stage_release.py` gathers a build into the folder that gets packed (program, data file
and the shared libraries a player's PC may lack; on Linux also the AppImage's AppRun, desktop
file and icon; on macOS the `Templar.app` bundle with `packaging/macos/Info.plist`). The icon is
drawn for this project, the same shapes as the Android one. On Windows the same icon is built into
templar.exe (`packaging/windows/templar.rc`): `scripts/app_icon.py` turns `packaging/linux/templar.svg`
into `packaging/windows/templar.ico`, and `tests/packaging/test_app_icon.py` checks the file is current
and that the built exe carries it.

The Mac build leaves out libpng and FreeType (Homebrew's are one architecture only); the game uses
neither, and screenshots it takes are BMP files there. The app is signed ad hoc, not notarized: the
first start needs right-click > Open (or `xattr -dr com.apple.quarantine Templar.app`).

On Windows it follows the PE import tables of templar.exe and of each DLL it picks up, and
`scripts/windows_dlls.py check <folder>` fails on any DLL that is imported but neither shipped nor
part of Windows (`tests/packaging/test_windows_dlls.py` checks both offline).

## Builds between releases

Every push to `master` runs the Build workflow, whose artifacts `templar-windows-x64` and
`templar-linux-x64` are the same staged folders a release packs (without the manifest), checked
the same way. Download one from the run's page (Actions > Build > the run > Artifacts) and unzip
it whole: templar.exe needs the DLLs beside it.

## Not yet

Notarizing the Mac app (needs an Apple Developer account).
