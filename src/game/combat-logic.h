/* Templar: No Misgivings
 *
 * Shot spread rules, kept free of the engine so tests/combat can check them:
 *  - the "dodge window" the original opens when the controlled actor starts
 *    certain animations (CRUSADER.EXE 10e8:0252): for that many kernel ticks,
 *    enemy shots at him spread by distance / factor instead of distance / 8,
 *  - Templar's crouched aim bonus: the Silencer's own spread while kneeling
 *    is divided by (100 + bonus) / 100, so +50% leaves two thirds of it.
 *    The original has no such bonus (1138:09c9 never checks kneeling for the
 *    player's own shots); 0 gives the original.
 *  - Templar's slower spewer bombs: the floor-hatch spewer (BETTYUP, shape
 *    0x2C9) throws MINELET bombs (shape 0x29E) with the usecode hurl
 *    intrinsic. Templar plays their flight slower (bomb_speed percent,
 *    default 70) along the same arc, so they land where they would have.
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

#ifndef TEMPLAR_GAME_COMBAT_LOGIC_H
#define TEMPLAR_GAME_COMBAT_LOGIC_H

namespace Templar {

/**
 * The dodge window for a Crusader animation (action) number, as played
 * (after the engine's U8-to-Crusader translation). Returns false when the
 * animation opens none; otherwise sets its length in kernel ticks (60 a
 * second) and the factor enemy shot spread is divided by during it.
 */
bool dodgeWindowForAction(int action, int &timeoutTicks, int &dodgeFactor);

/** Crouched aim bonus: allowed values are 0..kCrouchAimBonusMax percent. */
const int kCrouchAimBonusDefault = 50;
const int kCrouchAimBonusMax = 200;

/** The Silencer's shot spread with the crouched aim bonus (percent) applied. */
int crouchedAimSpread(int spread, int bonusPct);

/** The bombs the floor-hatch spewer (BETTYUP 0x2C9) throws. */
const int kSpewerBombShape = 0x29E; // MINELET

/** Spewer bomb speed: allowed values are kBombSpeedMin..100 percent (100 = original). */
const int kBombSpeedDefault = 70;
const int kBombSpeedMin = 30;

/**
 * A hurl (speeds per kernel tick and gravity) played at speedPct percent of
 * its speed along the same arc: every speed times s and gravity times s^2,
 * so the flight takes 1/s as long and lands in about the same place.
 * Gravity stays at least 1 when it was non-zero.
 */
void slowedHurl(int speedPct, int &xs, int &ys, int &zs, int &grav);

} // namespace Templar

#endif
