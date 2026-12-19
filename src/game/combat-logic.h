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
 *  - the Silencer's rate of fire, as the original times it (measured in
 *    DOSBox-X): after a shot the mover sleeps the weapon's shot delay
 *    (CRUSADER.EXE weapon table 1478:20c6, = remorseweapons.ini shot_delay)
 *    and wakes once start + delay < now (11e0:0379), firing on its next run:
 *    delay + 2 kernel ticks between shots. Reloads sleep 15 and an empty
 *    weapon 20 the same way. Burst weapons (BA-41, RP-22: 2 rounds; RP-32:
 *    3; table +8) fire the extra rounds on their own, 4 ticks apart
 *    (1130:01a5), and the delay then counts from the last round.
 *  - Templar's "Weapon Tweaks and Fixes" (weapon_tweaks, default on): the
 *    SG-A1 shotgun pumps after every shot standing (as in the original),
 *    which sets its pace; crouched the original skips the pump and fires
 *    about twice as fast. With the tweak a crouched shot waits as long as the
 *    pump would have taken. Off: as the original.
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

/** Kernel ticks from the original's sleep (delay ticks) to the next shot: delay + 2. */
const int kFireWakeTicks = 2;
inline int fireWaitTicks(int delayTicks) { return delayTicks + kFireWakeTicks; }
/** Kernel ticks between the rounds of a burst (BA-41, RP-22, RP-32). */
const int kBurstGapTicks = 4;
/** SG-A1 shotgun shape: pumps after every standing shot. */
const int kShotgunShape = 0x332;
/**
 * With weapon tweaks on: the wait after a crouched shotgun shot, as long as
 * standing: the shot's wait, the pump animation, and the tick after it ends
 * on which the next shot goes.
 */
inline int crouchedShotgunWaitTicks(int delayTicks, int pumpTicks) { return fireWaitTicks(delayTicks) + pumpTicks + 1; }

/**
 * The x/y spread (half width, world units) of a shot the Silencer fires at a
 * point dist away (max of |dx|, |dy|, |dz|), as CRUSADER.EXE 1138:09c9 sets it
 * for the controlled actor: divided by a fire type divisor, Templar's crouched
 * bonus while kneeling, capped at 0x50. Accurate fire types get none.
 * The z spread is a third of this, capped at 0x18 (shotSpreadZ).
 */
int playerShotSpread(int dist, int fireType, bool accurate, bool kneeling, int crouchBonusPct);
/** The spread before the 0x50 cap (what 1138:09c9 divides by 3 for z). */
int playerShotSpreadUncapped(int dist, int fireType, bool accurate, bool kneeling, int crouchBonusPct);

/**
 * Templar's PRECISE AIM (aim_mode=precise, the default; Illuminerdi asked
 * for shots very close to the aim crosshair, not perfect, and shotgun blasts
 * as a narrow cone centred on it): the Silencer's spread above, before the
 * 0x50 cap, cut to kPreciseBulletPct percent for bullets and
 * kPrecisePelletPct for shotgun pellets (fire types 2 and 13).
 */
const int kPreciseBulletPct = 20;
const int kPrecisePelletPct = 50;
int preciseAimSpread(int spread, int fireType);

/**
 * Where to start a shot so that it leaves the gun's barrel: the gun's tip is
 * gx, gy screen pixels from the shot's start point (x right, y down; the
 * game's projection, x/4 - y/4 and x/8 + y/8 - z), and the shot flies along
 * hx, hy (world, any length). Finds a world move along the shot's
 * horizontal direction (forward) and up (rise) that puts the start under
 * the gun's tip on screen, within the limits a gun held by a man can be:
 * forward -32..96, rise -48..48. Sideways the projection can't tell depth,
 * so when the shot runs nearly straight up or down the screen, forward is 0.
 * Returns false when there is no direction.
 */
bool muzzleWorldMove(double gx, double gy, double hx, double hy, double &forward, double &rise);
int shotSpreadZ(int uncappedSpread);

/**
 * AUTO AIM off: where a level line on the floor plan, from (ox, oy) along
 * the unit direction (ux, uy), first enters the box x0..x1, y0..y1 (world
 * units). Returns false when it misses the box or enters it only past
 * maxDist; otherwise sets t, the distance along the line (0 when it starts
 * inside). The Silencer's shots then take the height of the target the line
 * crosses, so a short robot or a turret is hit the same as a tall guard.
 */
bool lineEntersBox2D(double ox, double oy, double ux, double uy, double x0, double y0, double x1, double y1,
                     double maxDist, double &t);

/**
 * Chance (0..1) that one shot fired from start at aim, its end point moved by
 * an even random offset in [-rxy, rxy] on x and y and [-rz, rz] on z (as the
 * game does), flies through the box lo..hi. The shot keeps going past its end
 * point, so only which way it leaves the gun counts. Walls in between are not
 * taken into account. Each pellet of a shotgun is one shot.
 */
double shotHitChance(const int start[3], const int aim[3], int rxy, int rz, const int lo[3], const int hi[3]);

/** Accuracy reticle settings: sizes in percent of the original reticle. */
const int kReticleMinPctDefault = 100;  // a sure hit (100 = the original once locked on)
const int kReticleMaxPctDefault = 200;  // a poor shot
const int kReticleMinPctLow = 50;
const int kReticleMaxPctHigh = 300;

/** The hit chance (percent) at or under which the reticle is at its largest. */
const int kReticleMaxAtDefault = 50;
const int kReticleMaxAtHigh = 90;

/**
 * The reticle size (percent) for a hit chance (0..1): minPct for a sure hit,
 * maxPct at a chance of maxAtPct percent or less, in a straight line between.
 */
int reticleSizePct(double chance, int minPct, int maxPct, int maxAtPct);

/**
 * How to draw the reticle at sizePct percent of its final lock-on frame. The
 * original's lock-on frames are the same reticle drawn smaller each frame
 * (shape 0x59A frames 0-5: 72, 62, 54, 44, 34 and 24 pixels wide), so the
 * frame nearest the size is used, and its four quarters are moved out (or
 * in) by shift pixels each to make up the rest. widths[] holds the frames'
 * widths, the last one being 100%.
 */
void reticleFrameFor(int sizePct, const int *widths, int count, int &frame, int &shift);

} // namespace Templar

#endif
