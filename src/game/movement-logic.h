/* Templar: No Misgivings
 *
 * The arithmetic behind "Modern" movement (game/movement.h), kept free of the
 * engine so tests/movement can check it on its own:
 *  - animation speed: how many animation ticks to run in one game tick,
 *  - start-frame skipping, which always leaves at least one frame to play,
 *  - free analog movement: speed from how far the stick is pushed, the world
 *    vector for a stick angle, and the nearest of the eight facings.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef TEMPLAR_GAME_MOVEMENT_LOGIC_H
#define TEMPLAR_GAME_MOVEMENT_LOGIC_H

namespace Templar {

/**
 * Animation speed: pct percent of normal (100 = one animation tick per game
 * tick). acc carries the remainder in hundredths of a tick between calls.
 * Returns how many animation ticks to run now (0 when slowed down, 2 or more
 * when sped up), at most 8.
 */
int animTicksThisTick(int &acc, int pct);

/**
 * The first frame to play of an animation that plays frames [start, end)
 * when skip frames should be left out at its start. At least one frame is
 * always played, so the result is at most end - 1.
 */
unsigned skipStartFrames(unsigned start, unsigned end, int skip);

/**
 * Free analog movement speed in world units per game tick for a stick pushed
 * mag of the way (0..1). Below runAt it walks; from runAt on it runs. With
 * proportional, the speed grows with the push from half the walking speed at
 * the deadzone to the walking speed at runAt, and to the running speed at
 * full push. walkOnly (walk mode) caps it at the walking speed.
 */
double analogSpeed(double mag, double deadzone, double runAt, double walk, double run,
                   bool proportional, bool walkOnly);

/**
 * World movement for a direction in centidegrees (0 = north = -y, clockwise,
 * so 9000 = east = +x) at speed world units per tick.
 */
void analogVector(int angleCentidegrees, double speed, double &dx, double &dy);

/** The nearest of the eight facings (Direction 0, 2, ... 14) to an angle in centidegrees. */
int analogFacing8(int angleCentidegrees);

/**
 * Advance a stride phase (in animation frames, fractional) by the distance
 * just moved: frameLength world units per animation frame. Frames run
 * first..size-1 and wrap back to first (a looping walk or run). Returns the
 * whole frame to show.
 */
int advanceStride(double &phase, double moved, double frameLength, int first, int size);

} // namespace Templar

#endif
