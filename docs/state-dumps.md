# State dumps

Phase 2 compares this port with the DOS original at the same moment. Both sides write the same
named values in [dbxxtender](https://github.com/illum1nerdi/dbxxtender)'s `dbxx-state 1` text
format, and `python3 -m dbxxtender compare A B` lists the values that differ.

## Writing one from Templar

Input script command `state NAME` writes `NAME` beside the screenshots (`--screenshot-dir`) at
that frame. `tests/scripts/state-dump.txt` takes two, and the test runner checks `.state` files
by hash like screenshots.

```
dbxx-state 1
@program templar
@moment frame 2004
kernel.tick 58
avatar.pos 30328 29656 16
...
```

## Names and units

Units are the ones the original keeps, so the DOS side can read them straight from memory.

| Name | Value |
| --- | --- |
| `kernel.tick` | The kernel's tick counter (`Kernel::getTickNum`). |
| `avatar.shape`, `avatar.frame` | The Silencer's shape and animation frame. |
| `avatar.pos` | x/2, y/2, z: the original keeps x and y halved (world = file coordinates x 2). |
| `avatar.dir` | Direction, 0-15 (16 directions, 0 = north, clockwise). |
| `avatar.hp`, `avatar.dead` | Health, and 1 if dead. |
| `avatar.energy` | Energy (the engine's "mana"). |
| `avatar.weapon` | Shape of the active weapon item, 0 for none. |
| `npc[i].id` ... `npc[i].dead` | The other actors in the fast area (awake), by object number: `id`, then the same fields as the avatar. |
| `npc.count` | How many `npc[i]` there are. |

## The DOS side

`dbxxtender dump` reads the same names from the original's memory through a spec file of static
addresses (see dbxxtender's `docs/state-format.md`). That spec isn't written yet: the Silencer's
record was found at a physical address in one emulator state (x/2, y/2 as u16 and z as u8; at the
start of mission 1: 30328, 29656, 16, the same values `avatar.pos` shows above), and its static
address in `CRUSADER.EXE` is the next step.
