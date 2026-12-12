# Controls

## Controller (in the game)

The sticks are fixed. Every other action can be moved to another button or trigger in
**Options > Controls > Controller buttons** (or in `templar.ini`, section `[controller]`).
Button names below are Xbox; the menus show the names of the controller you use.

| Input | Action |
| --- | --- |
| Left stick | Walk the way it points; push it most of the way to run |
| Right stick | Aim. Alone, the Silencer stands and turns to aim. With the left stick he keeps facing the aim and steps relative to it (advance, retreat, side step) |
| RT (hold) | Fire. Walking and running stop while it is held, but either stick still turns him to aim |
| LT (hold) | Aim mode: stand still and turn to aim with either stick |
| A | Use the selected item |
| Y | Search (select the next item in reach) |
| B | Roll: left or right when the left stick points that way of where he faces, back step when it points behind, forward dive otherwise |
| X | Crouch / stand up |
| RB | Next weapon |
| LB | Next inventory item |
| D-pad up | Use the selected inventory item |
| D-pad down | Medikit |
| D-pad left | Energy cube |
| D-pad right | Detonate bomb |
| Right stick click | Draw / holster weapon |
| Left stick click | Map (ScummVM's minimap, top-left corner) |
| Start | Loadout (weapons and items grid; the storage locker on the rebel base) |
| Back | Game menu |
| (unbound) | Center camera, Highlight items, Drop weapon, Grab |

Menus, dialogs, keypads and terminals use the D-pad or left stick, A to select and B or Back to go back. Start closes a menu and returns to the game.

The rules are checked by `tests/scripts/pad-move-aim-fire.txt` and `tests/scripts/pad-remap.txt`,
which use the input scripts' `mark` and `expect` commands.
