# Controls

## Controller (in the game)

The sticks are fixed. Every other action can be moved to another button or trigger in
**Options > Controls > Remap controls** or the pause menu's Controls screen (or in `templar.ini`, section `[controller]`).
Button names below are Xbox; the menus show the names of the controller you use.

| Input | Action |
| --- | --- |
| Left stick | Walk the way it points; push it most of the way to run |
| Right stick | Aim. Alone, the Silencer stands and turns to aim. While the left stick moves him it is ignored (he just walks or runs), except in tactical mode (LT) or while firing |
| RT (hold) | Fire. Walking and running stop while it is held, but either stick still turns him to aim |
| LT (hold) | Tactical mode (draws the weapon). Left stick: he steps whichever of his four ways (forward, back, side step left or right) is nearest to where the stick points on screen; facing right, up is a side step to his left (crouched: side steps roll, forward or back stands him up). With **Relative movement** on (Options > Gameplay), the stick is relative to where he faces instead: up steps forward, down backs off, left and right side step. Right stick turns him. RB with the left stick left or right rolls that way, standing too (he ends up crouched). Left stick click crouches / stands up |
| A | Tap: short hop. Hold (a quarter of a second): long jump. While running, any press is a long jump at once, played in full. All go the way the left stick points, else the way he faces |
| X | Tap: mark the next item in reach (the search target). Hold until the ring round the X on the marked item fills (half a second; `search_hold_ms`, debug menu AIM > SEARCH HOLD): search / use it (doors, switches, terminals, pickups). A tap with nothing else in reach beeps. The see-through X on the marked item can be hidden with Options > Gameplay > SEARCH ICON; Options > Gameplay > SEARCH BUTTON = TAP TO SEARCH swaps the tap and the hold |
| B | Tap: use the selected inventory item (the HUD's item box shows this button). Hold half a second: item wheel (point the left stick at an item, let go of B to select it) |
| Y | Medikit |
| RB | Tactical roll: with LT held, RB plus left or right on the stick rolls that way. Without LT, hold half a second: weapon wheel (point the left stick at a weapon, let go of RB to take it); a ring fills round the RB on the weapon box while it is held |
| LB | Tap: holster the weapon. Hold half a second: detonate (sets off the DetPacs you placed). While DetPacs are placed, the HUD shows a DetPac icon at the stance icon's bottom right (pulsing red glow, how many on top, the Detonate button at its corner) |
| D-pad | Quick items: each direction selects the item put on it (B then uses it). To put an item on a direction, hold B for the item wheel, point at the item and press that direction. The quick items show in a cross at the bottom right of the screen (kept with the save game) |
| Right stick click | Full-size map screen |
| Left stick click | Switch walk / run mode (walk mode: the left stick always walks) |
| Start | Game menu |
| Back / Select | Tap: inventory (the loadout: weapons and items grid; the storage locker on the rebel base). In the grid, X drops the weapon under the cursor at his feet (the pistol only on the two harder difficulties, as in the original). Hold 0.5 s: full map |
| (unbound) | Corner minimap on/off (keyboard N), Detonate (holding LB does it), Energy cube, Search (select the next item in reach, as tapping X does), Roll (LT + RB + stick rolls anyway), Next weapon, Next inventory item, Crouch, Draw / holster weapon (Fire and LT draw it anyway), Center camera, Highlight items, Drop weapon (or X in the loadout), Grab |

The controller rumbles when the Silencer is hit (harder for bigger hits) and when something
explodes near him (fading with distance, nothing past about two screens' width of map). Set the
strength, or turn it off, with **Options > Controls > Rumble** (`pad_rumble` in `templar.ini`,
0-100). Checked by `tests/scripts/pad-rumble*.txt`.


**Tank movement** (Options > Controls, off by default): left and right on the stick turn the Silencer, forward walks (or runs) the way he faces and back steps back, like the PC arrow keys. Holding LT switches to tactical mode as usual.

**Movement** (Options > Controls): Modern (the default: quicker stops, starts and turns) or
Classic (the original's, every step and stop played in full). See [movement.md](movement.md);
in debug builds, L3 + R3 together (or Ctrl+Alt+D) opens the debug menu to tune it while playing.

**D-pad movement** (Options > Controls, off by default): the D-pad moves the Silencer in eight directions (running, or walking in walk mode), and the left stick takes over the D-pad's jobs: push it in a direction for that quick item. Left stick click still switches walk / run. By default the D-pad never moves the Silencer.

Menus and dialogs use the D-pad or left stick, A to select and B or Back to go back. Start closes a menu and returns to the game. The level music picks up where it was when the game menu closes. The full map's title is the mission under way (MISSION ONE ...; the game data has no level names), known from the mission's briefing, so a save from before Templar kept it says MAP until the next briefing. The pause menu (no NEW GAME while a mission is under way; it is there at boot and after the Silencer dies) also has INVENTORY, MAP and CONTROLS (a drawing of the controller with what every button does right now, following your remaps, the D-pad movement option and the Xbox / PlayStation / Nintendo button names).

Keypads (door codes) show a cursor over the buttons: the D-pad or left stick moves it (it wraps
around), A presses the button under it, X deletes the last digit, Start (or Y) enters the code
and B or Back cancels. Terminals: A skips the typing, then shows the next page or closes the last one; B
closes. Both show these buttons under the screen while you use a controller.

The rules are checked by `tests/scripts/pad-move-aim-fire.txt`, `tests/scripts/pad-tactical.txt`, `tests/scripts/pad-tactical-camera.txt`, `tests/scripts/pad-tactical-relative.txt`, `tests/scripts/pad-jump.txt`, `tests/scripts/pad-run-jump.txt`, `tests/scripts/pad-remap.txt` and
`tests/scripts/pad-keypad.txt`,
which use the input scripts' `mark` and `expect` commands.

## Keyboard

**Options > Controls > Remap controls**, picked with the keyboard, opens the keyboard keys (from the controller screen, **Keyboard keys** at the bottom). It lists 30 in-game actions with their keys. Pick one and
press its new key (modifiers count: Shift+M is a different key from M); Escape cancels. If
another action had that key, the two swap, so nothing is left without a key by accident.
RESET TO DEFAULTS puts every action back. Escape always opens the game menu and can't be
bound. Changed keys are saved to `templar.ini`'s `[keyboard]` section, one line per action,
for example `ATTACK=v` (several keys: separate them with spaces). Checked by
`tests/scripts/key-remap.txt`.

**MOUSE BUTTONS** at the bottom of that screen gives the middle button, the two side buttons
and the wheel (up and down) one action each, picked with left and right (NONE = no job). The
left and right buttons keep their usual jobs. They are saved in the same `[keyboard]` lines
as `MOUSE_MIDDLE`, `MOUSE_X1`, `MOUSE_X2`, `MOUSE_WHEEL_UP` and `MOUSE_WHEEL_DOWN`, for example
`ATTACK=KP0 SPACE MOUSE_MIDDLE`. Rebinding a key leaves an action's mouse inputs alone.
Checked by `tests/scripts/mouse-remap.txt`.

## Minimap rooms (debug builds)

The minimap and the full map leave out rooms the Silencer can never get into (scenery beyond
the walls, such as the tanks and pipes along the south edge of mission 1's first hall). A room
counts as reachable when he could get onto its floor by walking, steps, lifts, drops, short
jumps or through doors and sliding wall panels, shut or not; what shows of it is still up to
the fog of war, so a room behind a shut door or panel appears once it opens
(`src/ui/map-rooms.h`).

Where that guess is wrong, **Ctrl+A** with the mouse over a floor tile flips the room it is in
between shown and hidden (it blinks white or red on the minimap). Each mark is saved at once, one
line per room, to `minimap-rooms.txt` in the data folder (`map x y z hide|show`: the map number
and a world point on the room's floor, nothing from the game data). Marks are collected into
`src/ui/map-rooms-data.h` so every build gets them. Ctrl also jumps (left Ctrl), so the right
Ctrl key is handier. Checked by `tests/scripts/minimap-rooms.txt` and `tests/rooms`.
