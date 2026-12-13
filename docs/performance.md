# Performance: measuring the slowdowns

Phase 3's "no engine slowdowns" starts with measurements. This page has the tools and what
they have shown so far.

## Tools

- `--profile=FILE` writes one TSV line per presented frame: frame, game tick, live processes,
  game-logic time (µs, the kernel's process ticks) and drawing time (µs, `paint()`). Frames
  whose logic takes over 4 ms get the three slowest process classes in the note column
  (`class:ms/runs`). A summary (averages, 99th percentile, worst frames) is printed on exit
  and written as the file's last line.
- Input script `do barrels <n> <dx> <dy>` builds an n x n field (64 units apart) of the game's
  own explosive item (the first shape whose damage info explodes with damage when destroyed;
  0x343 in No Remorse) at that offset from the Silencer, then blows up the corner one with
  damage, so the rest go off as a chain. The chain itself counts as that frame's logic.
- Input script `do teleport <x> <y> <z>` moves the Silencer on the current map, camera
  with him (world coordinates, twice the ones stored in `FIXED.DAT`), and
  `do spawn <shape> <frame> <quality> <dx> <dy> <dz>` places any item next to him.
- `tests/stress/barrels.txt`: 20 x 20 barrels at the start of mission 1, for profiling.
  `tests/scripts/stress-barrels.txt` is a small 6 x 6 version in the normal test run.

```
templar --game-dir=... --headless --virtual-time --play-input=tests/stress/barrels.txt \
        --profile=profile.tsv
```

Screenshot frames show 70 ms or more of drawing: that's the PNG being written, not the game.

## Chained explosions (2026-12-13, cloud runner, Xeon 2.3 GHz, one core, 640x480)

| Barrels | Chain (explode calls) | Next tick | Slowest in that tick | Peak processes |
| ---: | ---: | ---: | --- | ---: |
| 36 | 1.2 ms | 0.9 ms | | 320 |
| 144 | | 17 ms | UCProcess 15.5 ms over 1434 runs | 1570 |
| 400 | 20 ms | 294 ms | UCProcess 272 ms over 5155 runs, DestroyItemProcess 20 ms over 401 | 5042 |

- The chain reaction itself is cheap: `Item::explode` with damage hits the neighbours straight
  away, so the whole field goes off in one tick, and that costs 20 ms for 400 items.
- The stall is the tick after: about 13 usecode processes per destroyed item, and each run gets
  slower as the field gets bigger (11 µs each at 144 items, 53 µs at 400). That growth means
  the usecode they run searches the area around it, which holds every other item of the
  field and its debris, so the cost grows with the square of the number of items.
- Named (callgrind, #41): 77% of that usecode time was the "process exclude" opcode that starts
  most usecode processes. It asks the kernel how many live processes share its (item, type),
  and the kernel walked its whole list (5000 processes) for each of the 5000 new ones. The
  kernel now keeps its processes indexed by item number, so the count looks at one item's
  processes; the answers are the same (the tests check every count against the list walk).

| Barrels | Next tick before | After the process index |
| ---: | ---: | ---: |
| 400 | 354 ms (UCProcess 328 ms) | 76 ms (UCProcess 48 ms, DestroyItemProcess 26 ms) |

- Next in the profile was `Kernel::getProcess`, which also walked the whole list to find a
  process by pid (every wake-up and wait does that). The kernel now keeps a pid table next to
  the item index; pids shared by several processes (as while loading) still take the walk.
  The next tick is now 41 ms (UCProcess 12 ms, DestroyItemProcess 26 ms), and the chain
  itself 25 ms (was 35).
- Left in DestroyItemProcess: `Kernel::killProcesses` for each destroyed item walks the list
  too. Its order matters (each terminated process wakes its waiters, and a woken process is
  moved next in the run list), so it stays a walk for now.

### Drawing during the explosions

After the chain, about 800 explosion and smoke sprites play for ~4 seconds, and drawing takes
50-130 ms per frame (640x480). Callgrind puts half of it in `ItemSorter::AddItem` and a third in
`RenderSurface::Paint`. A screen grid that only compares items whose rects meet gave identical
pictures but no speed-up: the sprites all overlap each other, so the sorter's pairwise depth
tests are real work. Making this faster needs a different way to order sprites among
themselves (they always draw after the world), checked against the same screenshots.

- A normal level's few barrels at a time cost well under a millisecond, so on modern hardware
  the stalls of the original don't come back in ordinary play. A big chain still stalls.

## Falling floor panels (2026-12-13)

In mission 1 the grating catwalk over the chemical pool (shapes 0x96 and 0x132) has explosive
barrels on it. An explosion's damage turns the gratings around it into falling panels (shape
0x5F); once the Silencer steps next to them they drop one after another, about every nine
game ticks, each falling for about ten ticks (gravity 2 per tick). `tests/stress/catwalk.txt`
plays it; `tests/scripts/fall-catwalk.txt` is the same scene in the normal test run.

Measured on the same runner: the worst game-logic frame while the panels fall is 3 ms, and
drawing stays at 2-4 ms. So in this port the falling panels cost almost nothing, unlike what
the original is remembered for (the frame rate holds while the Silencer and the panels slow
down). That points at CPU load in DOS, or at the original running fewer game ticks per second
while panels fall. The next step is to time the same scene in the DOS original with
dbxxtender, counting game ticks per second of emulated time.

Next for explosions: sprite ordering in the sorter (above), the killProcesses walk, and check against the DOS original with dbxxtender whether the original spreads
this work over several ticks. Falling floor panels and gravity are measured the same way.
