# Android

The Android build is SDL3's Android activity around the same CMake tree as the PC builds. The
game is `libmain.so`; SDL is `libSDL3.so`, built from the SDL release that `CMakeLists.txt`
pins (Gradle clones it into `android/build/SDL-<tag>` on the first build and uses it for both
the native code and SDL's Java classes).

## Building

Needs Java 17 and the Android SDK (platform 35, and the NDK that `app/build.gradle` names;
Gradle installs missing SDK parts when their licences are accepted).

```sh
cd android
./gradlew assembleRelease            # app/build/outputs/apk/release/app-release.apk (arm64)
./gradlew assembleDebug -Pabis=x86_64 # for an x86_64 emulator
```

Options (`-P`): `abis` (comma separated, default `arm64-v8a`), `versionCode` (default from the
CMake project version: x*1000000 + y*1000 + z), `ndkVersion`, `sdlDir` (an SDL checkout to use).

### Local debug builds with your game bundled

For testing on your own devices, a debug APK can carry your copy of the game, so a fresh install
imports it on first start without the file picker:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build_android_local.ps1 -Install
```

It finds the game in `TEMPLAR_GAME_DIR` or GOG's registry entry (or pass `-GameData <folder>`),
runs `./gradlew assembleDebug -PgameData=<folder>`, copies the APK to
`build-latest\templar-debug.apk` and, with `-Install`, installs it over adb (`-Clean` uninstalls
first, for replacing a release-signed install; that deletes the app's saves). `adb install -r`
keeps the app's data, so the import only runs again after an uninstall or a storage clear. The
scheduled local build can make one for every new master too: run
`scripts\install_local_autobuild.ps1 -Android -AndroidInstall` once.

The bundled files go into the debug source set only (`templar.gameData` in `local.properties`
works too), so release APKs never have them, and the option is refused in CI. The APK holds your
game files: keep it to your own devices and never share or upload it.

### Signing

Release builds are signed with the key in `TEMPLAR_KEYSTORE` (a `.jks` path), with
`TEMPLAR_KEYSTORE_PASSWORD`, `TEMPLAR_KEY_ALIAS` and `TEMPLAR_KEY_PASSWORD`. Without it they are
signed with the debug key, which is fine for testing but not for releases: RecompLauncher and
Android need every release signed with the same key. In CI the key comes from the repository
secrets `ANDROID_KEYSTORE_BASE64` (the `.jks`, base64), `ANDROID_KEYSTORE_PASSWORD`,
`ANDROID_KEY_ALIAS` and `ANDROID_KEY_PASSWORD`. Make the keystore once and keep a backup:
a lost key means players have to uninstall to update.

```sh
keytool -genkeypair -v -keystore templar-release.jks -alias templar -keyalg RSA -keysize 4096 -validity 36500
base64 -w0 templar-release.jks   # the ANDROID_KEYSTORE_BASE64 secret
```

## How it works on a device

- **Game data**: with no game imported, the app asks for the player's copy (the game is never
  in the APK). "Disc image" opens Android's file picker for GAME.GOG, an `.iso` or the `.bin` of
  a CD image; the file is read in place (`fd:N`, see `src/prepare.cpp`) and the game's folders
  are extracted into the app. "Folder" picks the GOG release's folder copied onto the device;
  its STATIC, USECODE, SOUND and FLICS folders are copied in. Both end in the same import as
  `templar --prepare` on PC. Code: `src/platform/android.cpp` and `TemplarActivity.java`.
- **Data folder**: the app's internal storage (`SDL_GetPrefPath`), with the same layout as on
  PC: `templar.ini`, `game/`, `saves/`, `logs/`, plus `support/ultima8.dat` unpacked from the
  APK's assets.
- **Controls**: controllers work as on PC. Touch shows on-screen controls
  (`src/platform/touch-controls.cpp`): a floating move stick on the left, a floating aim stick
  on the right, FIRE, STAND (aim mode), the face buttons, the shoulders, MENU (Back) and LOADOUT (Start). They drive a virtual
  SDL gamepad, so the game sees exactly what a controller sends and rebinding works the same.
  While a menu or dialog is open, every touch is a mouse click (MENU stays). The controls
  stay hidden while a controller is connected (TV boxes, phones with a pad), with every touch
  a mouse click, and hide after keyboard use until the next touch. The back button acts as Escape.
- **Testing without a device**: `TEMPLAR_TOUCH=1 templar ...` shows the touch controls on PC
  (with a touchscreen). `build/templar-touch-test` checks them with SDL's dummy video driver,
  and CI starts the APK on an emulator (`ci/emulator-test.sh`). Extra arguments for a test run:
  `adb shell am start -n io.github.illum1nerdi.templar/.TemplarActivity --es args "--mute"`.
- **RecompLauncher** starts the app with the extra `RECOMPLAUNCHER=1`, which the game sees as
  the environment variable of the same name, as on PC.
