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
