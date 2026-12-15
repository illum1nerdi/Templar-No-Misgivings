#!/usr/bin/env bash
# Templar: No Misgivings - one-shot setup for accuracy checks (Phase 2 of ROADMAP.md).
# Copyright (C) 2026 Templar: No Misgivings contributors. GPL-3.0-or-later, see LICENSE.
#
# Idempotent: each step is skipped when its result is already there, so a second run takes
# seconds. Steps:
#   1. dbxxtender clone/pull, plus a PREBUILT DOSBox-X (scripts/get_dosbox.py, ~10 s instead
#      of a ~12 minute build).
#   2. Ghidra (dbxxtender scripts/get_ghidra.py) and the analysed CRUSADER.EXE project + symbol
#      exports unpacked from private project files (never from the repo).
#   3. Build packages and the Templar build (cmake + ninja).
# Environment: TEMPLAR_PRIVATE (default /mnt/project-files/game-data), DBXX_DIR, GH_DIR,
# SKIP_BUILD=1, SKIP_DOSBOX=1.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRIVATE="${TEMPLAR_PRIVATE:-/mnt/project-files/game-data}"
DBXX="${DBXX_DIR:-/home/user/dbxxtender}"
GH="${GH_DIR:-/tmp/gh}"
DOSBOX_DIR="${DOSBOX_DIR:-/tmp/dbx-plus}"
t0=$SECONDS
step() { printf '[accuracy_setup %3ds] %s\n' $((SECONDS - t0)) "$*"; }

# 1. dbxxtender + prebuilt DOSBox-X
if [ -d "$DBXX/.git" ]; then
  step "dbxxtender: pull"
  git -C "$DBXX" pull --ff-only -q || step "dbxxtender pull failed, using the local copy"
else
  step "dbxxtender: clone"
  git clone -q https://github.com/illum1nerdi/dbxxtender "$DBXX"
fi
if [ -z "${SKIP_DOSBOX:-}" ]; then
  if [ -x "$DOSBOX_DIR/src/dosbox-x" ]; then
    step "DOSBox-X: already at $DOSBOX_DIR"
  else
    step "DOSBox-X: downloading the prebuilt plus build"
    python3 "$DBXX/scripts/get_dosbox.py" "$DOSBOX_DIR" --variant plus
  fi
  for lib in libsdl2-net-2.0-0 libpcap0.8 libslirp0; do
    dpkg -s "$lib" >/dev/null 2>&1 || NEED_DOSBOX_LIBS=1
  done
fi

# 2. Ghidra + analysed project
GHIDRA="$DBXX/.ghidra/ghidra_12.1.3_PUBLIC"
if [ -x "$GHIDRA/support/analyzeHeadless" ]; then
  step "Ghidra: already installed"
else
  step "Ghidra: installing (download + loader build)"
  (cd "$DBXX" && python3 scripts/get_ghidra.py .ghidra)
  GHIDRA="$(ls -d "$DBXX"/.ghidra/ghidra_*_PUBLIC | head -1)"
fi
if [ -d "$GH/proj/crusader.rep" ]; then
  step "Ghidra project: already at $GH/proj"
elif [ -f "$PRIVATE/ghidra/crusader-ghidra-project.tgz" ]; then
  step "Ghidra project: unpacking"
  mkdir -p "$GH"
  tar -xzf "$PRIVATE/ghidra/crusader-ghidra-project.tgz" -C "$GH"   # holds proj/crusader.*
else
  step "Ghidra project: $PRIVATE/ghidra/crusader-ghidra-project.tgz missing (static checks unavailable)"
fi
for s in CRUSADER.EXE.syms ASYLUM.DLL.syms; do
  [ -f "$GH/$s" ] || { [ -f "$PRIVATE/ghidra/$s" ] && cp "$PRIVATE/ghidra/$s" "$GH/"; } || true
done

# 3. Packages + Templar build
PKGS="ninja-build cmake zlib1g-dev libpng-dev libfreetype-dev libx11-dev libxext-dev libxrandr-dev
  libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev
  wayland-protocols libegl1-mesa-dev libgl1-mesa-dev libasound2-dev libpulse-dev libdbus-1-dev libudev-dev"
[ -n "${NEED_DOSBOX_LIBS:-}" ] && PKGS="$PKGS libsdl2-net-2.0-0 libpcap0.8 libslirp0"
missing=""
for p in $PKGS; do dpkg -s "$p" >/dev/null 2>&1 || missing="$missing $p"; done
if [ -n "$missing" ]; then
  step "apt:$missing"
  SUDO=""; [ "$(id -u)" -ne 0 ] && SUDO="sudo"
  $SUDO apt-get update -qq && $SUDO apt-get install -y -qq $missing >/dev/null
fi
if [ -z "${SKIP_BUILD:-}" ]; then
  if [ ! -f "$ROOT/build/build.ninja" ]; then
    step "cmake configure"
    cmake -S "$ROOT" -B "$ROOT/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DTEMPLAR_BUNDLED_SDL3=ON >/dev/null
  fi
  step "build"
  cmake --build "$ROOT/build" | tail -1
fi

step "done"
echo "export GHIDRA_DIR=$GHIDRA GHIDRA_PROJECT=$GH/proj:crusader GHIDRA_SYMS=$GH/CRUSADER.EXE.syms"
echo "export DOSBOX_X=$DOSBOX_DIR/src/dosbox-x TEMPLAR_GAME_DIR=$PRIVATE/gog-v1.21"
