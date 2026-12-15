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
- setting off from a standstill in a new direction, turns to face it first as the original
  does, but faster (300%);
- skips the wind-up of starting to run;
- plays drawing, kneeling, rolls and steps faster; holstering (the holster action, or Draw
  weapon / Combat from the combat stance) plays the holster animation in full at its own speed
  (the port used to snap straight to standing);
- ends a run the way it began: begun with the weapon drawn, the stop-and-draw; begun holstered,
  he stops holstered (the stance he stood in while the controls were idle, or last drew or
  holstered into, `_modernRunDrawn`; pressing Holster mid-run makes it end holstered);
- carries him further with a side step (150%); the back step with the weapon out can go further
  too (100% by default);
- a run that ends against something (he is left standing) still stops with the weapon out when
  the stick is let go, and so does a run that slows to a walking step for a moment as the stick
  passes the walk zone on its way back to the centre (a walk of up to a third of a second after
  running); Classic (like the original port) puts it away in both cases.

Free analog movement (any stick angle, speed from how far it is pushed) was tried and
mothballed (Illuminerdi, 2026-12-14: it doesn't look good): `runAnalog` and its maths are still in the
code but always off and not in the menu.

Only the Silencer's animations change, and only while he is under the player's control (not in
scripted scenes). Classic plays exactly as before: every gameplay test matches with
`movement=classic`.

## Tuning: the debug menu

Every number and switch of Modern movement is a setting in `templar.ini`'s `[movement]`
section, and can be changed while playing in the **debug menu**: press **L3 and R3 together**
on a controller, or **Ctrl+Alt+D** on the keyboard (the same keys close it). Changes apply at once
and are saved when the menu closes. Pages:

- **STOP/GO**: Classic or Modern; stop-and-draw frames (0-10, from its end; 5) and speed (125%);
  stop holstered; moving cancels the stop; interruptible steps; keep stride on turns; run
  wind-up frames skipped and speed; reset to defaults.
- **SPEEDS**: walk and run animation speed (faster also moves faster); draw / holster, kneel /
  stand, roll, side / back step and forward step speeds.
- **TURNS**: turn before setting off (on) and its speed (300%); turn-on-the-spot speed
  (200%, or instant); keyboard turn speed (150%: the arrow keys' tank turns on the spot with the
  weapon holstered, slower than the controller's stick turns); Shift slows weapon-out turns (on:
  with the weapon out the turn keys turn at the original's fast Shift rate, 3.75 degrees a tick,
  and Shift slows them to the fine 1.5; the original is the other way round); quick turns while moving; side step distance (150%), forward step and back step
  distance (100%), in `AnimationTracker::step`.
- **AIM**: crouched aim, how much steadier the Silencer's aim is while kneeling (0-200% in 25%
  steps, default +50%; 0% is the original). `crouch_aim_bonus` in `[settings]`; see `docs/accuracy.md`.
  SPEWER BOMBS: how fast the floor-hatch spewer's bombs fly (30-100% in 10% steps, default 100%, the original speed), along
  the same arc so they land in the same place. `bomb_speed` in `[settings]`.
  ACCURACY RETICLE (on; also Options > Gameplay): the reticle's size follows the chance the next shot hits, with no lock-on
  animation; SURE HIT SIZE (50-100%, default 100%), POOR SHOT SIZE (100-300%, default 200%) and
  LARGEST AT, the hit chance at or under which it is largest (0-90%, default 50%), and RETICLE
  OPACITY (30-100%), MODERN RETICLE SHAPE (also Options > Gameplay: the drawn reticle, or off the
  original sprite). 100% size is the original reticle once locked on; lines keep their width. `reticle_accuracy`, `reticle_min_size`, `reticle_max_size`,
  `reticle_max_at`, `reticle_opacity`, `reticle_modern_shape` in `[settings]`; see `docs/accuracy.md`.
The debug menu is in every build except releases (`TEMPLAR_DEBUG_MENU` in CMakeLists.txt;
release.yml sets `TEMPLAR_RELEASE_BUILD`). Drop weapon keeps the original's Ctrl+D everywhere.

## Code and tests

- `src/game/movement.{h,cpp}`: the settings and the tuning in effect; `movement-logic.{h,cpp}`
  the arithmetic (checked by `tests/movement/movement-test.cpp`, no game data needed).
- `ActorAnimProcess::run` plays a sped-up animation by running extra ticks of it;
  `AnimationTracker::init` skips start frames and carries the stride; `CruAvatarMoverProcess`
  cuts steps short (`modernInterrupt`) and picks the stop and start animations;
  `AvatarMoverProcess::checkTurn` does the turn before setting off.
- `src/ui/debug-menu.cpp`: the debug menu.
- Input scripts: `move-modern-stop` / `move-classic-stop` (the same run: Modern is ready again
  while Classic is still in the stop-and-draw), `move-modern-turn` (a sharp turn goes straight
  off), `move-start-turn` / `move-start-turn-off`, `move-key-turn` (the keyboard's turn on the
  spot at its own 150%), `move-key-aim-turn` (Shift slows weapon-out turns), `move-blocked-stop`, `move-sidestep` (state
  dumps of where the steps leave him), `debug-menu` (opening it both ways, changing values). They use the `expect anim <n>`, `expect dir <n>`, `expect busy on|off` and
  `expect open debug` checks.
