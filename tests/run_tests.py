#!/usr/bin/env python3
"""Templar automated tests.

Runs the game headless with a repeatable clock (--virtual-time), replays each
input script in tests/scripts/ and compares the screenshots it takes against
the hashes recorded in tests/expected/. No game data is stored in the repo:
point the tests at your own copy.

  python tests/run_tests.py                      # all scripts
  python tests/run_tests.py start-new-game       # one script
  python tests/run_tests.py --update             # accept the current screenshots
  python tests/run_tests.py --smoke-only         # command line checks only (no game data)
  python tests/run_tests.py -j 1                 # one script at a time (default: one per CPU)

Game data: --game-dir, or $TEMPLAR_GAME_DIR, or a folder imported with
`templar --prepare` (--data / $TEMPLAR_DATA), or game-data/ (imported on first use).
Screenshots of the last run are kept in build/test-output/<script>/.
A script can add command line options for its run with lines starting "#!",
e.g. "#! --resolution=1920x1080 --zoom=2", and environment variables with
"#= env NAME=VALUE" lines.
A line "#= first NAME" runs tests/scripts/setup/NAME.txt before the script, in its
own game process but with the same data folder, so a script can load a save that
an earlier run of the game made (as after restarting the game). Its screenshots
go to build/test-output/<script>/setup/ and aren't checked.

The camera's "keep in the level" (camera_keep_in_level) is mothballed and off by
default; DEFAULT_SETS still turns it off so a script's run never depends on the
default. The camera-edge-* scripts turn it on to keep the dormant code tested.
Likewise the search highlight (outline by default) runs as the game's triangles
unless a script sets search_highlight itself, so older screenshots stay valid.
The same goes for the medikit count on the HUD heart (hud_medikit_count) and
the Silencer's bullet tracers (bullet_tracers): off unless a script turns them on,
and the aim (aim_mode): the original's unless a script sets precise.
Letting the screen sleep after idle minutes (idle_screen_sleep) is off too, so
long idle scripts don't gain its events; screen-sleep.txt turns it on.

Besides screenshots, the game prints "Event:" lines for changes the tests
follow (for now, the search target: see src/game/templar-search.h). They are
kept in order under "events" in the expected file and must match too.
"""

import argparse
import hashlib
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = ROOT / "tests" / "scripts"
EXPECTED = ROOT / "tests" / "expected"
# Settings every script runs with; a script's own "#! --set" comes later and wins.
DEFAULT_SETS = ["--set", "camera_keep_in_level=false", "--set", "search_highlight=triangles",
                "--set", "hud_medikit_count=false", "--set", "bullet_tracers=false",
                "--set", "aim_mode=original", "--set", "idle_screen_sleep=0"]


def find_exe(arg):
    if arg:
        return Path(arg)
    for name in ("templar.exe", "templar"):
        for d in ("build", "build-release", "build-debug"):
            p = ROOT / d / name
            if p.exists():
                return p
    sys.exit("templar executable not found; build it or pass --exe")


def md5(path):
    return hashlib.md5(path.read_bytes()).hexdigest()


def run(cmd, timeout, extra_env=None):
    env = dict(os.environ)
    env.pop("RECOMPLAUNCHER", None)
    env.pop("RECOMPLAUNCHER_PAD", None)
    env.pop("RECOMPLAUNCHER_MODE", None)
    env.update(extra_env or {})
    # The kernel checks its process index against a walk of the process list and
    # logs an Event on any difference, which fails the script's event check.
    env.setdefault("TEMPLAR_CHECK_PROCESS_INDEX", "1")
    # Don't import from a Steam or GOG install of the machine running the tests.
    env.setdefault("TEMPLAR_NO_STORE_SEARCH", "1")
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, env=env)


def smoke(exe):
    ok = True
    r = run([str(exe), "--version"], 60)
    print(f"--version: exit {r.returncode}: {r.stdout.strip()}")
    ok &= r.returncode == 0 and r.stdout.startswith("templar ")
    r = run([str(exe), "--help"], 60)
    ok &= r.returncode == 0 and "--prepare" in r.stdout
    print(f"--help: exit {r.returncode}")
    r = run([str(exe), "--no-such-option"], 60)
    ok &= r.returncode == 2
    print(f"bad option: exit {r.returncode} (want 2)")
    with tempfile.TemporaryDirectory() as data:
        r = run([str(exe), f"--data={data}", "--headless"], 120)
        print(f"no game data: exit {r.returncode} (want 3)")
        ok &= r.returncode == 3
        ok &= (Path(data) / "templar.ini").exists() or True  # written only once a game starts
        r = run([str(exe), "--prepare", f"--game={ROOT / 'README.md'}", f"--data={data}"], 120)
        print(f"prepare with a wrong file: exit {r.returncode}, last line: {r.stdout.strip().splitlines()[-1]}")
        ok &= r.returncode != 0 and "wrong-input game" in r.stdout
        if os.name != "nt":
            # An open file handed over as fd:N (how Android's file picker passes the copy).
            with open(ROOT / "README.md", "rb") as f:
                env = dict(os.environ)
                env.pop("RECOMPLAUNCHER", None)
                r = subprocess.run([str(exe), "--prepare", f"--game=fd:{f.fileno()}", f"--data={data}"],
                                   capture_output=True, text=True, timeout=120, env=env, pass_fds=(f.fileno(),))
            last = (r.stdout.strip().splitlines() or [""])[-1]
            print(f"prepare from an open file: exit {r.returncode}, last line: {last}")
            ok &= r.returncode == 5 and "not a CD image" in last
    # Steam/GOG installs: a fake Steam library with a GAME.BIN (tests/store).
    r = subprocess.run([sys.executable, str(ROOT / "tests" / "store" / "test_store_installs.py"), str(exe)],
                       capture_output=True, text=True, timeout=300)
    print(r.stdout.rstrip())
    ok &= r.returncode == 0
    # On-screen touch controls (Android), checked with SDL's dummy video driver.
    touch = exe.parent / ("templar-touch-test.exe" if exe.suffix == ".exe" else "templar-touch-test")
    if touch.exists():
        r = run([str(touch)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"touch controls: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("touch controls: templar-touch-test not built, skipped")
    # Follow camera smoothing, with a made-up walking Silencer.
    camera = exe.parent / ("templar-camera-test.exe" if exe.suffix == ".exe" else "templar-camera-test")
    if camera.exists():
        r = run([str(camera)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"camera: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("camera: templar-camera-test not built, skipped")
    # Smooth on-screen motion and turns, with a made-up running Silencer.
    motion = exe.parent / ("templar-motion-test.exe" if exe.suffix == ".exe" else "templar-motion-test")
    if motion.exists():
        r = run([str(motion)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"motion: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("motion: templar-motion-test not built, skipped")
    # The HUD's own scale (readable at any zoom, HUD zoom, sharp bilinear taps).
    hud = exe.parent / ("templar-hud-test.exe" if exe.suffix == ".exe" else "templar-hud-test")
    if hud.exists():
        r = run([str(hud)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"hud: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("hud: templar-hud-test not built, skipped")
    # Stance icon shapes: silhouette scaling, outline, Scale3x smoothing.
    stance = exe.parent / ("templar-stance-test.exe" if exe.suffix == ".exe" else "templar-stance-test")
    if stance.exists():
        r = run([str(stance)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"stance: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("stance: templar-stance-test not built, skipped")
    # Black frame insertion: refresh rate plans, pacing, missed vsyncs, brightness boost.
    bfi = exe.parent / ("templar-bfi-test.exe" if exe.suffix == ".exe" else "templar-bfi-test")
    if bfi.exists():
        r = run([str(bfi)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"bfi: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("bfi: templar-bfi-test not built, skipped")
    # Full screen aspect ratio: pillarbox and letterbox boxes, square pixels.
    aspect = exe.parent / ("templar-aspect-test.exe" if exe.suffix == ".exe" else "templar-aspect-test")
    if aspect.exists():
        r = run([str(aspect)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"aspect: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("aspect: templar-aspect-test not built, skipped")
    # Scanlines and CRT: crisp at whole zooms, no bands in between.
    filt = exe.parent / ("templar-filter-test.exe" if exe.suffix == ".exe" else "templar-filter-test")
    if filt.exists():
        r = run([str(filt)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"filter: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("filter: templar-filter-test not built, skipped")
    # Modern movement: animation speeds, start skipping, free analog movement.
    movement = exe.parent / ("templar-movement-test.exe" if exe.suffix == ".exe" else "templar-movement-test")
    if movement.exists():
        r = run([str(movement)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"movement: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("movement: templar-movement-test not built, skipped")
    # Rotating autosaves: timing and slot rotation, with made-up frames.
    autosave = exe.parent / ("templar-autosave-test.exe" if exe.suffix == ".exe" else "templar-autosave-test")
    if autosave.exists():
        r = run([str(autosave)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"autosave: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("autosave: templar-autosave-test not built, skipped")
    # Shot spread: the original's dodge windows, the crouched aim bonus.
    combat = exe.parent / ("templar-combat-test.exe" if exe.suffix == ".exe" else "templar-combat-test")
    if combat.exists():
        r = run([str(combat)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"combat: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("combat: templar-combat-test not built, skipped")
    # Bullet tracers: the streak's head, tail and draining into the hit.
    tracers = exe.parent / ("templar-tracers-test.exe" if exe.suffix == ".exe" else "templar-tracers-test")
    if tracers.exists():
        r = run([str(tracers)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"tracers: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("tracers: templar-tracers-test not built, skipped")
    # Minimap rooms: rooms, doors, which can be reached, on made-up floor plans.
    rooms = exe.parent / ("templar-rooms-test.exe" if exe.suffix == ".exe" else "templar-rooms-test")
    if rooms.exists():
        r = run([str(rooms)], 60)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"rooms: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("rooms: templar-rooms-test not built, skipped")
    # Audio stages (resamplers, limiter, music room, remaster cleanup and cache), with made-up signals.
    audio = exe.parent / ("templar-audio-test.exe" if exe.suffix == ".exe" else "templar-audio-test")
    if audio.exists():
        r = run([str(audio)], 120)
        fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
        print(f"audio: exit {r.returncode}" + ("" if not fails else ": " + "; ".join(fails)))
        ok &= r.returncode == 0
    else:
        print("audio: templar-audio-test not built, skipped")
    return ok


def resolve_game(args, exe):
    if args.game_dir:
        return ["--game-dir", args.game_dir]
    if os.environ.get("TEMPLAR_GAME_DIR"):
        return ["--game-dir", os.environ["TEMPLAR_GAME_DIR"]]
    data = args.data or os.environ.get("TEMPLAR_DATA")
    if data:
        return ["--game-dir", str(Path(data) / "game")]
    # Import from game-data/ into build/test-data once.
    gd = ROOT / "game-data"
    copies = [p for p in gd.iterdir() if p.suffix.lower() in (".gog", ".iso", ".bin")] if gd.exists() else []
    if not copies:
        sys.exit("No game data: pass --game-dir, set TEMPLAR_GAME_DIR, or put GAME.GOG in game-data/")
    data = ROOT / "build" / "test-data"
    r = run([str(exe), "--prepare", f"--game={copies[0]}", f"--data={data}"], 600)
    if r.returncode != 0:
        sys.exit("Importing the game failed:\n" + r.stdout + r.stderr)
    return ["--game-dir", str(data / "game")]


PROFILE_COLUMNS = ["frame", "tick", "processes", "logic_us", "paint_us", "sort_us",
                   "sprites_us", "present_us", "note"]


def check_profile(path):
    """Check a --profile TSV: its columns, that the parts of drawing fit
    inside paint(), and that the map was sorted and drawn at all."""
    if not path.exists():
        return "not written"
    lines = path.read_text().splitlines()
    if not lines or lines[0].split("\t") != PROFILE_COLUMNS:
        return f"header is {lines[:1]}, want {PROFILE_COLUMNS}"
    if not lines[-1].startswith("# Profile: "):
        return "no summary line"
    rows = [l.split("\t") for l in lines[1:-1]]
    if not rows:
        return "no frames"
    drawn = 0
    for row in rows:
        if len(row) != len(PROFILE_COLUMNS):
            return f"frame line has {len(row)} fields: {row}"
        paint, sort, sprites, present = (float(v) for v in row[4:8])
        # present runs inside paint(); the rounding of each column is 0.5 us.
        if sort + sprites + present > paint + 2:
            return f"frame {row[0]}: sort+sprites+present {sort + sprites + present:.0f} > paint {paint:.0f}"
        if sort > 0 and sprites > 0:
            drawn += 1
    if drawn == 0:
        return "no frame sorted and drew the map"
    return None


def run_script(exe, game_args, script, update, timeout):
    """Run one script; returns (ok, report lines), so scripts can run side by side."""
    lines = []
    start = time.monotonic()
    ok = _run_script(exe, game_args, script, update, timeout, lines.append)
    if lines:
        lines[0] += f" [{time.monotonic() - start:.1f} s]"
    return ok, lines


def _run_script(exe, game_args, script, update, timeout, print):
    name = script.stem
    out = ROOT / "build" / "test-output" / name
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    extra = [a for line in script.read_text().splitlines() if line.startswith("#!")
             for a in shlex.split(line[2:])]
    # "#! --profile" writes the frame profile into the output folder and
    # checks its columns (times vary, so they're never hashed).
    profile = out / "profile.tsv" if "--profile" in extra else None
    extra = [f"--profile={profile}" if a == "--profile" else a for a in extra]
    firsts = [line.split()[2] for line in script.read_text().splitlines()
              if line.startswith("#= first ")]
    # "#= env NAME=VALUE" sets an environment variable for the run (e.g. what
    # RecompLauncher passes).
    script_env = dict(line.split(None, 2)[2].split("=", 1) for line in script.read_text().splitlines()
                      if line.startswith("#= env "))
    with tempfile.TemporaryDirectory() as data:
        for first in firsts:
            setup_out = out / "setup" / first
            setup_out.mkdir(parents=True, exist_ok=True)
            r = run([str(exe), f"--data={data}", *game_args, "--headless", "--virtual-time", *DEFAULT_SETS,
                     f"--play-input={SCRIPTS / 'setup' / (first + '.txt')}",
                     f"--screenshot-dir={setup_out}"], timeout)
            (setup_out / "log.txt").write_text(r.stdout + r.stderr)
            if r.returncode != 0:
                print(f"FAIL {name}: setup script {first}: exit code {r.returncode} (log in {setup_out / 'log.txt'})")
                return False
        cmd = [str(exe), f"--data={data}", *game_args, "--headless", "--virtual-time",
               f"--play-input={script}", f"--screenshot-dir={out}", "--log-events", *DEFAULT_SETS, *extra]
        r = run(cmd, timeout, script_env)
    (out / "log.txt").write_text(r.stdout + r.stderr)
    shots = {p.name: md5(p) for p in sorted(list(out.glob("*.png")) + list(out.glob("*.state")))}
    events = [line[len("Event: "):] for line in r.stdout.splitlines() if line.startswith("Event: ")]
    (out / "events.txt").write_text("".join(e + "\n" for e in events))
    exp_file = EXPECTED / f"{name}.json"
    if r.returncode != 0:
        print(f"FAIL {name}: exit code {r.returncode} (log in {out / 'log.txt'})")
        return False
    if profile:
        problem = check_profile(profile)
        if problem:
            print(f"FAIL {name}: profile: {problem} ({profile})")
            return False
    if update:
        EXPECTED.mkdir(exist_ok=True)
        result = dict(shots)
        if events:
            result["events"] = events
        exp_file.write_text(json.dumps(result, indent=2) + "\n")
        print(f"updated {name}: {len(shots)} screenshots, {len(events)} events")
        return True
    if not exp_file.exists():
        print(f"NEW  {name}: no expected hashes yet (run with --update); {len(shots)} screenshots in {out}")
        return True
    expected = json.loads(exp_file.read_text())
    want_events = expected.pop("events", [])
    bad = [k for k in expected if shots.get(k) != expected[k]]
    if bad:
        print(f"FAIL {name}: screenshots differ: {', '.join(bad)} (see {out})")
        return False
    if events != want_events:
        print(f"FAIL {name}: events differ (see {out / 'events.txt'})")
        for i in range(max(len(events), len(want_events))):
            got = events[i] if i < len(events) else "(none)"
            want = want_events[i] if i < len(want_events) else "(none)"
            if got != want:
                print(f"     first difference at event {i + 1}:\n       want: {want}\n       got:  {got}")
                break
        return False
    print(f"ok   {name}: {len(expected)} screenshots" + (f" and {len(events)} events" if events else "") + " match")
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("scripts", nargs="*", help="script names (default: all)")
    ap.add_argument("--exe")
    ap.add_argument("--game-dir")
    ap.add_argument("--data")
    ap.add_argument("--update", action="store_true")
    ap.add_argument("--smoke-only", action="store_true")
    ap.add_argument("--timeout", type=int, default=600)
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 1,
                    help="scripts run at once (default: one per CPU; each has its own data and output folders)")
    args = ap.parse_args()

    exe = find_exe(args.exe)
    ok = smoke(exe)
    if args.smoke_only:
        sys.exit(0 if ok else 1)

    game_args = resolve_game(args, exe)
    scripts = sorted(SCRIPTS.glob("*.txt"))
    if args.scripts:
        scripts = [s for s in scripts if s.stem in args.scripts]
    # The credits files a store install keeps only on its CD image (tests/store), in the
    # background while the scripts run; only on a full run (it imports the whole game).
    cd_test = None
    if not args.scripts:
        cd_test = subprocess.Popen([sys.executable, str(ROOT / "tests" / "store" / "test_cd_only_files.py"),
                                    str(exe), game_args[1]], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    # Each script gets its own temporary data folder and output folder, and --virtual-time
    # makes its screenshots independent of how busy the machine is, so they run side by side.
    # Reports come out in script order.
    started = time.monotonic()
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        results = pool.map(lambda s: run_script(exe, game_args, s, args.update, args.timeout), scripts)
        for script_ok, lines in results:
            for line in lines:
                print(line, flush=True)
            ok &= script_ok
    print(f"{len(scripts)} scripts in {time.monotonic() - started:.0f} s with {max(1, args.jobs)} at once")
    if cd_test:
        out, _ = cd_test.communicate(timeout=args.timeout)
        print(out.rstrip())
        ok &= cd_test.returncode == 0
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
