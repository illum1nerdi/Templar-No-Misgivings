# Accuracy tracker: every engine function against the original

Phase 2, item 6 of [ROADMAP.md](../ROADMAP.md). The aim is the whole ScummVM Ultima 8 engine
(`scummvm/engines/ultima/ultima8`) behaving as the original DOS game (v1.21) does, not only the
gaps ScummVM's own comments point at. [accuracy.md](accuracy.md) describes each behaviour that
was checked; this tracker says which functions are left.

## The file

[accuracy-functions.tsv](accuracy-functions.tsv) has one row per function defined in the
engine's `.cpp` files (`Class::method`), tab separated:

| Column | Meaning |
| --- | --- |
| area | source file under `engines/ultima/ultima8` |
| function | `Class::method` |
| status | see below |
| original | the original's routine, as Ghidra's NE address of `CRUSADER.EXE` (`seg:off`) |
| notes | what was found, the PR, anything left open |

Statuses:

- `todo`: not checked yet.
- `checked`: compared with the original and the same.
- `fixed`: compared and changed to match (with an input-script test).
- `deviation`: compared; Templar differs on purpose (a setting, or a choice by Illuminerdi).
- `u8`: Ultima 8 only; never runs for Crusader.
- `na`: nothing to compare (port glue, tools, our own file formats).

The first version was seeded automatically: functions named in `accuracy.md` start as
`checked` (many are really `fixed`; they are corrected as they come up), the ones fixed in
recent PRs carry their address, and usecode intrinsics carry the address noted in ScummVM's
Remorse demo intrinsic table (close to v1.21, marked "verify").

## The script

```
python3 scripts/accuracy_tracker.py update      # after adding, renaming or removing functions
python3 scripts/accuracy_tracker.py check       # CI (version job): fails when the file is stale
python3 scripts/accuracy_tracker.py summary     # the table below, current numbers
python3 scripts/accuracy_tracker.py next 20     # next unchecked functions, known addresses first
python3 scripts/accuracy_tracker.py set Item::explode fixed 1148:0891 "once per item (#182)"
```

`update` keeps every status, address and note written by hand.

## Batches (fast path)

```
eval "$(scripts/accuracy_setup.sh | grep ^export)"   # ~1 min fresh, seconds when set up
python3 scripts/accuracy_batch.py prepare 80          # next 80 todo, decompiled in one Ghidra run
python3 scripts/accuracy_batch.py prepare 40 --area 'world/actors/'   # or one area
python3 scripts/accuracy_batch.py record results.tsv  # FUNC<TAB>STATUS<TAB>ADDRESS<TAB>NOTE lines
```

`scripts/accuracy_setup.sh` is idempotent: it pulls dbxxtender, downloads its **prebuilt**
DOSBox-X (`get_dosbox.py --variant plus`, about 10 s instead of a 12-minute build), installs
Ghidra if missing (about 30 s), unpacks the analysed `CRUSADER.EXE` Ghidra project and symbol
exports from the private project files (never the repo), installs build packages and builds
Templar. It prints the environment variables the other scripts read.

`prepare` maps each tracker address to the start of the original routine (nearest symbol at or
below it), decompiles all of them plus their direct callees in **one** headless Ghidra run
(60 functions and 120 callees take about 20 s; one call per function took 8 s each), and
writes `/tmp/accuracy-batch/<Class__method>.txt` with ScummVM's definition above the
original's C, and `index.md`. A function without an address gets up to three "anchors":
functions with an address whose ScummVM code calls it; its original is usually among the
anchor's callees, which are in the same file. The Ghidra helpers are in `scripts/ghidra/`
(`DecompileTo`, `Disassemble ADDR N`, `References ADDR`). Batch output is derived from the
original program: keep it out of the repo.

`record` applies a whole batch's results at once (an empty address keeps the recorded one, `-` clears a wrong one; rows a batch noted but left `todo` go to the back of the next `prepare`) and refuses the file if any line names an
unknown function or status.

## How a function is checked

1. Find the original routine: the intrinsic table's address (the demo table's addresses are
   shifted from v1.21 by a few bytes per region, e.g. -8 or +13 in segment `10e8`: take the
   nearest function start in Ghidra and check it does what the intrinsic says), a caller already mapped in
   `accuracy.md` or project notes, a string or a constant (headless Ghidra, see `accuracy.md`).
2. Decompile it and compare branch by branch with ScummVM's code: constants, units (the
   original keeps x and y halved), timing (60 ticks a second), random ranges.
3. Where it depends on timing or game state, run both: the original in dbxxtender from a save
   state, Templar with an input script and `state` dumps.
4. Fix differences inside `#ifdef TEMPLAR` with an `UPSTREAM.md` row, add a test, add a line
   to `accuracy.md`, and `set` the row. A difference kept on purpose gets `deviation` and a
   note.

## Progress

Snapshot when the tracker was added (2026-12-15); run `summary` for current numbers. "done" is
the share of Crusader functions (todo, checked, fixed, deviation) no longer `todo`.

| Folder | todo | checked | fixed | deviation | u8 | na | done |
| --- | --- | --- | --- | --- | --- | --- | --- |
| (top) | 58 | 0 | 0 | 0 | 0 | 2 | 0% |
| audio | 120 | 0 | 3 | 0 | 20 | 0 | 2% |
| conf | 0 | 0 | 0 | 0 | 0 | 8 | - |
| convert | 0 | 0 | 0 | 0 | 0 | 11 | - |
| filesys | 37 | 0 | 0 | 0 | 8 | 0 | 0% |
| games | 65 | 0 | 0 | 0 | 11 | 0 | 0% |
| gfx | 219 | 0 | 1 | 0 | 1 | 0 | 0% |
| gumps | 540 | 1 | 0 | 0 | 14 | 0 | 0% |
| kernel | 88 | 0 | 0 | 0 | 0 | 0 | 0% |
| misc | 80 | 0 | 0 | 0 | 0 | 0 | 0% |
| usecode | 79 | 0 | 0 | 0 | 0 | 0 | 0% |
| world | 895 | 20 | 23 | 0 | 17 | 0 | 4% |
| **all** | 2181 | 21 | 27 | 0 | 71 | 21 | 2% |
