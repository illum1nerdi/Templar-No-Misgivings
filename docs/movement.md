# Movement: Classic and Modern

**Options > Controls > Movement** picks how the Silencer moves (`movement` in `templar.ini`).

**Classic** is the original's movement. Every move is a whole canned animation, and the game
only reads the controls again when it ends. Measured from the game's own animation table
(`STATIC/ANIM.DAT`, the Silencer is shape 1; the engine runs animations at 60 ticks a second):

| Animation | Length | Notes |
| --- | --- | --- |
| Stop running with the weapon out (stop-and-draw) | 10 frames x 3 ticks = 0.5 s | marked unstoppable |
| Start running with the weapon out | 11 frames = 0.55 s | doesn't move for the first 6 frames (0.3 s) |
| Start running unarmed | 6 frames = 0.3 s | doesn't move at all |
| Draw / holster the pistol | 0.37 s (large weapons 0.5 s) | |
| A walking / running step (half a stride) | 0.27 s / 0.2 s | a new direction waits for the step to end |
| Sharp turn while running | a walking step the old way, then turning on the spot | |
| Turning on the spot | 0.1 s per eighth of a turn | |
| Roll / side step | 0.7 s / 0.4 s | |

**Modern** (the default) keeps the same animations but:

- plays only the end of the stop-and-draw, faster (or none of it, or stops with the weapon
  holstered), and lets moving again cut it short;
- cuts a walking or running step short when the stick is let go or points another way, carrying
  the stride on into the new direction;
- goes straight off the new way on a sharp turn while moving, and turns faster on the spot;
- skips the wind-up of starting to run;
- plays drawing, holstering, kneeling, rolls and steps faster;
- optionally (off by default) moves him freely: **free analog movement** moves him at the
  stick's exact angle and a steady speed set by how far it is pushed, while the walk or run
  animation shows the nearest of his eight facings (feet can slide a little). Keyboard movement
  stays on the animations.

Only the Silencer's animations change, and only while he is under the player's control (not in
scripted scenes). Classic plays exactly as before: every gameplay test matches with
`movement=classic`.

## Tuning: the debug menu

Every number and switch of Modern movement is a setting in `templar.ini`'s `[movement]`
section, and can be changed while playing in the **debug menu**: press **L3 and R3 together**
on a controller, or **Ctrl+Alt+D** on the keyboard (the same keys close it). Changes apply at once
and are saved when the menu closes. Pages:

- **STOP/GO**: Classic or Modern; stop-and-draw frames (0-10, from its end) and speed;
  stop holstered; moving cancels the stop; interruptible steps; keep stride on turns; run
  wind-up frames skipped and speed; reset to defaults.
- **SPEEDS**: walk and run animation speed (faster also moves faster); draw / holster, kneel /
  stand, roll, side step / advance speeds; turn-on-the-spot speed (or instant); quick turns
  while moving.
- **ANALOG**: free analog movement on or off; walking and running speeds (world units per
  tick; the animations average about 8 and 17); speed follows the stick (or two speeds).
- **CAMERA**: stop at level edges (`camera_stop_at_edges` in `[settings]`; see the README's Camera
  section).

The debug menu is in every build except releases (`TEMPLAR_DEBUG_MENU` in CMakeLists.txt;
release.yml sets `TEMPLAR_RELEASE_BUILD`). Drop weapon keeps the original's Ctrl+D everywhere.

## Code and tests

- `src/game/movement.{h,cpp}`: the settings and the tuning in effect; `movement-logic.{h,cpp}`
  the arithmetic (checked by `tests/movement/movement-test.cpp`, no game data needed).
- `ActorAnimProcess::run` plays a sped-up animation by running extra ticks of it;
  `AnimationTracker::init` skips start frames and carries the stride; `CruAvatarMoverProcess`
  cuts steps short (`modernInterrupt`), picks the stop and start animations and does free analog
  movement (`runAnalog`).
- `src/ui/debug-menu.cpp`: the debug menu.
- Input scripts: `move-modern-stop` / `move-classic-stop` (the same run: Modern is ready again
  while Classic is still in the stop-and-draw), `move-modern-turn` (a sharp turn goes straight
  off), `debug-menu` (opening it both ways, changing values, free analog at an angle between
  the eight directions). They use the `expect anim <n>`, `expect busy on|off` and
  `expect open debug` checks.
