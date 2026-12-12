#!/usr/bin/env bash
# Smoke test of the APK on an Android emulator (CI job android-emulator).
# With no game data the app must start, unpack its support files, and show
# the import screen, which asks for the player's copy. It is started several
# times (cold starts), since a start that fails only now and then is a bug too.
# Usage: android/ci/emulator-test.sh <apk> <output dir> [starts]
set -u
apk=$1
out=$2
starts=${3:-3}
pkg=io.github.illum1nerdi.templar
mkdir -p "$out"
fail=0

adb wait-for-device
# Let the system finish starting (launcher, package scans) before installing.
for i in $(seq 1 60); do
	[ "$(adb shell getprop sys.boot_completed | tr -d '\r')" = "1" ] && break
	sleep 1
done
adb shell input keyevent KEYCODE_WAKEUP
adb shell wm dismiss-keyguard 2>/dev/null
sleep 5
adb install -r "$apk" || { echo "FAIL: install"; exit 1; }
sleep 3

show_log() {
	echo "--- logcat of start $1 (app and activity manager lines) ---"
	grep -iE "templar|SDL|AndroidRuntime|DEBUG   :|ActivityTaskManager|ActivityManager|Displayed|config" "$2" \
		| grep -vE "Access denied finding property|Requested dump" | head -150
	echo "---"
}

for n in $(seq 1 "$starts"); do
	adb shell am force-stop "$pkg"
	sleep 1
	adb logcat -c
	adb shell am start -W -n "$pkg/.TemplarActivity"

	# Wait for the import screen (up to 60 s).
	for i in $(seq 1 60); do
		adb logcat -d | grep -q "game data missing" && break
		sleep 1
	done
	sleep 3
	log="$out/logcat-start$n.txt"
	adb logcat -d > "$log"
	adb exec-out screencap -p > "$out/import-screen-start$n.png"

	bad=0
	if grep -q "game data missing" "$log"; then
		echo "ok: start $n: the import screen asked for the game"
	else
		echo "FAIL: start $n: no import screen"
		bad=1
	fi
	if adb shell pidof "$pkg" > /dev/null; then
		echo "ok: start $n: the app is running"
	else
		echo "FAIL: start $n: the app is not running"
		bad=1
	fi
	if grep -E "FATAL EXCEPTION|SIGSEGV|SIGABRT|UnsatisfiedLinkError" "$log"; then
		echo "FAIL: start $n: crash in logcat"
		bad=1
	fi
	if [ $bad -ne 0 ] || [ "$n" -eq 1 ]; then
		show_log "$n" "$log"
	fi
	[ $bad -ne 0 ] && fail=1
done

if adb shell run-as "$pkg" ls files/support/ultima8.dat > /dev/null 2>&1; then
	echo "ok: ultima8.dat unpacked from the APK"
else
	echo "FAIL: ultima8.dat was not unpacked"
	fail=1
fi

# Back out of the dialog (Quit is its Escape button): the app must close cleanly.
adb logcat -c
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
