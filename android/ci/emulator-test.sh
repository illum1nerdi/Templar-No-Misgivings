#!/usr/bin/env bash
# Smoke test of the APK on an Android emulator (CI job android-emulator).
# With no game data the app must start, unpack its support files, and show
# the import screen, which asks for the player's copy. Usage:
#   android/ci/emulator-test.sh <apk> <output dir>
set -u
apk=$1
out=$2
pkg=io.github.illum1nerdi.templar
mkdir -p "$out"
fail=0

adb wait-for-device
adb install -r "$apk" || { echo "FAIL: install"; exit 1; }
adb logcat -c
adb shell am start -W -n "$pkg/.TemplarActivity"

# Wait for the import screen (up to 60 s).
for i in $(seq 1 60); do
	if adb logcat -d | grep -q "game data missing"; then
		break
	fi
	sleep 1
done
sleep 3
adb exec-out screencap -p > "$out/import-screen.png"
adb logcat -d > "$out/logcat.txt"

echo "--- logcat (app lines) ---"
grep -E "Templar|SDL|AndroidRuntime|DEBUG   :|libc    :" "$out/logcat.txt" | tail -80
echo "---"
if grep -q "game data missing" "$out/logcat.txt"; then
	echo "ok: the import screen asked for the game"
else
	echo "FAIL: no import screen"
	fail=1
fi
if adb shell pidof "$pkg" > /dev/null; then
	echo "ok: the app is running"
else
	echo "FAIL: the app is not running"
	fail=1
fi
if adb shell run-as "$pkg" ls files/support/ultima8.dat > /dev/null 2>&1; then
	echo "ok: ultima8.dat unpacked from the APK"
else
	echo "FAIL: ultima8.dat was not unpacked"
	fail=1
fi
if grep -E "FATAL EXCEPTION|SIGSEGV|SIGABRT|UnsatisfiedLinkError" "$out/logcat.txt"; then
	echo "FAIL: crash in logcat"
	fail=1
fi

# Back out of the dialog (Quit is its Escape button): the app must close cleanly.
adb shell input keyevent KEYCODE_BACK
sleep 5
adb logcat -d > "$out/logcat-after-quit.txt"
if grep -E "FATAL EXCEPTION|SIGSEGV|SIGABRT" "$out/logcat-after-quit.txt"; then
	echo "FAIL: crash after quitting"
	fail=1
else
	echo "ok: no crash after quitting"
fi
exit $fail
