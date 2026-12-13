# Accuracy against the DOS original

Phase 2 of [ROADMAP.md](../ROADMAP.md): every behaviour checked against the original DOS game
(v1.21) gets a line here, saying what the original does, how it was measured and where the
rebuild stands. The original runs in a headless DOSBox-X driven by
[dbxxtender](https://github.com/illum1nerdi/dbxxtender) (its NE support maps the program's 16-bit
segments to the addresses Ghidra shows); Templar's side comes from input-script state dumps
(`state NAME`, see [state-dumps.md](state-dumps.md)). Addresses below are Ghidra's NE addresses
for `CRUSADER.EXE` v1.21 (segment N at selector `0x1000 + 8*(N-1)`). No game data or memory dumps
are kept in this repository.

## How the original keeps its data

- Item data is a set of parallel arrays indexed by object number (object 1 is the Silencer),
  each in its own segment, reached through far pointers in the data segment (`1478:xxxx`):
  `7DED` x/2 (u16), `7DF1` y/2 (u16), `7DF5` z (u8), `7DF9` shape (u16), `7DFD` frame (u8),
  then more arrays. The save game stores the same arrays in the same order.
- NPC data: a far pointer at `1478:7E1E` to 256 records of 0x79 bytes, indexed by object
  number; hit points (u16) at +0, energy (u16) at +0x57.

## Checked

| Behaviour | Original | How it was measured | Templar |
| --- | --- | --- | --- |
| Silencer's position and shape at the start of mission 1 | x/2 30328, y/2 29656, z 16, shape 1 | item arrays read after the briefing | same (`state-dump` test) |
| Silencer's hit points at the start of mission 1 | 150 | NPC record | 150 |
| Maximum energy per battery type | none 0, chemical 2500, fission 5000, fusion 10000 (battery type in `1478:7E33`) | decompiled `10e8:3483` | same (`MainActor::getMaxEnergy`; ScummVM's comment "docs say 2500, code says otherwise" is wrong: the code says 2500 too) |
| Energy is drained by shield hits before hit points | energy 2000 → 1440 → 960 → 320 → 0, then hit points 150 → 68 → 0 while guards fire | NPC record sampled every 3 s | same order (`MainActor::receiveShieldHit`) |

## Deliberate differences

- Energy at the start of a new game: mission 1's start egg (`MISS1EGG`) sets the Silencer's
  energy to 2400, below the starting battery's 2500. Templar starts a new game with the battery
  full (setting `full_battery_start`, on by default; off keeps 2400). The original read 2000 in a
  state saved after the briefing, likely after a shield hit; not confirmed at the moment of
  control.
