# Performance: measuring the slowdowns

Phase 3's "no engine slowdowns" starts with measurements. This page has the tools and what
they have shown so far.

## Tools

- `--profile=FILE` writes one TSV line per presented frame: frame, game tick, live processes,
  game-logic time (µs, the kernel's process ticks), drawing time (µs, `paint()`) and three parts
  of it: `sort_us` (gathering the map's items and sorting them for drawing, `ItemSorter::AddItem`),
  `sprites_us` (painting the sorted items) and `present_us` (handing the frame to the screen:
  convert, upload, present; next to nothing in `--headless`). The rest of `paint_us` is gumps,
  the HUD and clearing the screen. Frames
  whose logic takes over 4 ms get the three slowest process classes in the note column
  (`class:ms/runs`). A summary (averages, 99th percentile, worst frames) is printed on exit
  and written as the file's last line.
- Input script `do barrels <n> <dx> <dy>` builds an n x n field (64 units apart) of the game's
  own explosive item (the first shape whose damage info explodes with damage when destroyed;
  0x343 in No Remorse) at that offset from the Silencer, then blows up the corner one with
  damage, so the rest go off as a chain. The chain itself counts as that frame's logic.
- Input script `do teleport <x> <y> <z>` moves the Silencer on the current map, camera
  with him (world coordinates, twice the ones stored in `FIXED.DAT`), and
  `do spawn <shape> <frame> <quality> <dx> <dy> <dz>` places any item next to him
  (`do spawnin <shape> <frame> <quality>` puts one inside it, `do item last` logs where it is,
  `do actors <range>` lists NPCs and bodies with their support);
  `do give <shape> <count>` picks that many straight into his inventory, `do keycard <frame> <bit>` a keycard of that colour and door bit, and `do hp <n>` sets his hit points.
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

After the chain, about 800 explosion and smoke sprites play for ~4 seconds. Drawing took 43 ms
per frame on average and up to 99 ms (640x480). Callgrind put most of it in
`ItemSorter::AddItem`: every pair of overlapping items adds one to the other's list of items
drawn first, and that list is kept in sort order by walking it from the start for each insert.
With hundreds of sprites behind each other that is a cubic amount of work. The list is always
in order, so when nothing at its end sorts after the new entry, the entry now goes straight to
the end, which is where the walk would put it (#43).

| Scene | Drawing before (avg / worst) | After |
| --- | ---: | ---: |
| 400 barrels, ~270 frames after the chain | 43 / 99 ms | 17 / 32 ms |

The 30 screenshots taken through the explosion are byte-identical before and after. A screen
grid that only compares items whose rects meet (tried first) gave no gain, since the sprites
really do all overlap. What's left is mostly `RenderSurface::Paint` itself, the pixels of
hundreds of overlapping sprites.

### Painting the sprites

With the sorter fixed, callgrind (frames after the chain, 1280x720) put 63% of the drawing in
`RenderSurface::Paint` and 32% in the sorter's overlap tests. Paint tested every pixel of a
sprite against its transparent colour. Each shape frame now keeps its rows as runs of opaque
pixels, built once when the shape loads, and Paint copies only those runs.

| Scene (1280x720, 800 frames after the chain, 2 runs each) | Paint before (avg / median / p95) | After |
| --- | ---: | ---: |
| 400 barrels | 10.0 / 3.4 / 22.8 ms | 8.0 / 2.3 / 19.0 ms |

Ordinary frames gain too (the median is mostly normal map drawing). The 30 explosion
screenshots and every test screenshot are byte-identical.

### Where the drawing time goes

The profile's drawing parts (#66), 400 barrels, game frames only (screenshot frames left out), cloud runner:

| Frames (640x480) | paint | sort | sprites | present | rest (gumps, HUD) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 826 ordinary | 1.97 ms | 0.33 | 0.72 | 0.40 | 0.52 |
| 263 during the explosions | 16.5 ms | 11.0 | 5.2 | 0.1 | 0.2 |

At 1280x720 the split is the same (explosions: 14.2 ms, sort 8.1, sprites 5.7). Since the
painting fix, sorting is two thirds of the drawing during explosions: every new item is tested
against every item already in the list (`SortItem::overlap`, then `below`), which is quadratic
in the ~800 sprites. That makes the sorter the next target.

Next for explosions: the sorter's overlap tests (`ItemSorter::AddItem`, `SortItem::below`), the killProcesses walk, and check against the DOS original with dbxxtender whether the original spreads
this work over several ticks. Falling floor panels and gravity are measured the same way.
