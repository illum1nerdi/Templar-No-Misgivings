/* Templar: No Misgivings
 *
 * Controller rumble (see pad-rumble.h).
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

#include "game/pad-rumble.h"
#include "game/templar-search.h"

#include "common/config-manager.h"
#include "common/system.h"
#include "common/util.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/get_object.h"

#include <math.h>

namespace Templar {

using namespace Ultima::Ultima8;

void (*g_padRumbleHook)(uint16 low, uint16 high, uint32 ms) = nullptr;

namespace {

// The rumble playing now, so a weak one doesn't cut a strong one short.
uint32 g_activeUntil = 0;
uint32 g_activeStrength = 0;

int strengthPercent() {
	if (!ConfMan.hasKey("pad_rumble"))
		return 100;
	return CLIP(ConfMan.getInt("pad_rumble"), 0, 100);
}

/** strength 0-1 before the setting; low/high mix 0-1 of each motor. */
void rumble(const char *what, double strength, double lowMix, double highMix, uint32 ms) {
	const int pct = strengthPercent();
	strength = CLIP(strength, 0.0, 1.0) * pct / 100.0;
	const uint16 low = (uint16)(65535.0 * CLIP(strength * lowMix, 0.0, 1.0));
	const uint16 high = (uint16)(65535.0 * CLIP(strength * highMix, 0.0, 1.0));
	if (!low && !high)
		return;
	const uint32 now = g_system->getMillis();
	const uint32 total = (uint32)low + high;
	if (now < g_activeUntil && total < g_activeStrength)
		return;
	g_activeUntil = now + ms;
	g_activeStrength = total;
	logEvent("rumble %s low %u high %u ms %u", what, low, high, ms);
	if (g_padRumbleHook)
		g_padRumbleHook(low, high, ms);
}

} // namespace

void padRumbleHit(int damage) {
	// A sharp jolt on the small motor, more of the big one as damage grows.
	const double s = 0.35 + MIN(damage, 40) / 40.0 * 0.65;
	rumble("hit", s, 0.4 + 0.6 * MIN(damage, 40) / 40.0, 1.0, 120 + MIN(damage, 40) * 4);
}

void padRumbleExplosion(int32 x, int32 y, int32 z) {
	const Actor *a = getControlledActor();
	if (!a)
		return;
	const Point3 p = a->getLocation();
	const double dx = x - p.x, dy = y - p.y, dz = z - p.z;
	const double dist = sqrt(dx * dx + dy * dy + dz * dz);
	if (dist >= kRumbleExplosionRange)
		return;
	// A deep rumble on the big motor, fading with distance (squared, so a
	// blast across the room is a murmur and one next to him a shake).
	const double near = 1.0 - dist / kRumbleExplosionRange;
	rumble("explosion", near * near, 1.0, 0.5, 250 + (uint32)(near * 350));
}

void padRumbleTest() {
	rumble("test", 0.6, 1.0, 1.0, 200);
}

} // End of namespace Templar
