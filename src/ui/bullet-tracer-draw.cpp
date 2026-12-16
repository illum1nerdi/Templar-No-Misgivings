/* Templar: No Misgivings
 *
 * Drawing the Silencer's bullet tracers (see game/bullet-tracers.h): each
 * streak is a thin white-hot core inside a soft orange glow, added to the
 * picture like light, strongest at the head and fading to nothing at the
 * tail. Antialiased in game pixels, so it sits with the game's own art at
 * any zoom (pixels stay square: the game surface is scaled as a whole).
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

#include "ui/templar-ui.h"
#include "game/bullet-tracers.h"

#include "ultima/ultima8/gfx/render_surface.h"
#include "common/config-manager.h"

#include <math.h>

namespace Templar {

bool bulletTracersOn() {
	return !ConfMan.hasKey("bullet_tracers") || ConfMan.getBool("bullet_tracers");
}

namespace {

struct Px {
	double x, y;
};

// Colours, added to the picture (0-255 per channel at full strength).
const double kCore[3] = { 255, 248, 215 }; // white-hot
const double kGlow[3] = { 255, 150, 45 };  // orange

inline double clamp01(double v) {
	return v < 0 ? 0 : (v > 1 ? 1 : v);
}

void addPixel(Graphics::ManagedSurface *ms, int x, int y, double r, double g, double b) {
	const Graphics::PixelFormat &fmt = ms->format;
	uint32 old = fmt.bytesPerPixel == 4 ? *(const uint32 *)ms->getBasePtr(x, y) : *(const uint16 *)ms->getBasePtr(x, y);
	uint8 or_, og, ob;
	fmt.colorToRGB(old, or_, og, ob);
	const int nr = MIN(255, or_ + (int)(r + 0.5));
	const int ng = MIN(255, og + (int)(g + 0.5));
	const int nb = MIN(255, ob + (int)(b + 0.5));
	const uint32 c = fmt.RGBToColor(nr, ng, nb);
	if (fmt.bytesPerPixel == 4)
		*(uint32 *)ms->getBasePtr(x, y) = c;
	else
		*(uint16 *)ms->getBasePtr(x, y) = (uint16)c;
}

// One piece of a streak from a to b (absolute surface pixels), inside clip;
// fa and fb: how far along the whole streak a and b are (0 tail, 1 head).
// Debug menu COMBAT page TRACER FADE-IN (tracer_fade_px), read once per paint.
static double g_fadePx = BulletTracers::kFadeInPixels;

void paintStreak(Graphics::ManagedSurface *ms, const Common::Rect &clip, Px a, Px b, double fa, double fb,
                 double strength, double tailGlow, Px gun, bool pellet, bool capA = true, bool capB = true) {
	const double coreR = pellet ? 0.35 : 0.55;  // half-width of the core
	const double glowR = pellet ? 1.4 : 2.2;    // where the glow ends
	const double dx = b.x - a.x, dy = b.y - a.y;
	const double len2 = dx * dx + dy * dy;
	const int x0 = MAX((int)clip.left, (int)floor(MIN(a.x, b.x) - glowR - 1));
	const int x1 = MIN((int)clip.right - 1, (int)ceil(MAX(a.x, b.x) + glowR + 1));
	const int y0 = MAX((int)clip.top, (int)floor(MIN(a.y, b.y) - glowR - 1));
	const int y1 = MIN((int)clip.bottom - 1, (int)ceil(MAX(a.y, b.y) + glowR + 1));
	if (x0 > x1 || y0 > y1)
		return;
	for (int y = y0; y <= y1; y++) {
		const double py = y + 0.5;
		for (int x = x0; x <= x1; x++) {
			const double px = x + 0.5;
			// Nearest point on the segment, t = 0 at the tail, 1 at the head.
			double t = len2 > 0 ? ((px - a.x) * dx + (py - a.y) * dy) / len2 : 1;
			// Where two pieces meet, the round end is drawn by one of them only.
			if ((!capA && t < 0) || (!capB && t > 1))
				continue;
			t = clamp01(t);
			const double qx = a.x + dx * t - px, qy = a.y + dy * t - py;
			const double d = sqrt(qx * qx + qy * qy);
			if (d >= glowR + 0.5)
				continue;
			// Strongest at the head, gone at the tail.
			const double f = fa + (fb - fa) * t;
			// Faded in over the first g_fadePx from the gun's tip (0 = no fade).
			const double gx = px - gun.x, gy = py - gun.y;
			const double in = g_fadePx > 0 ? clamp01(sqrt(gx * gx + gy * gy) / g_fadePx) : 1.0;
			const double fade = strength * (tailGlow + (1.0 - tailGlow) * f * f) * in * in * (3 - 2 * in);
			if (fade <= 0.004)
				continue;
			const double core = clamp01(coreR + 0.5 - d) * fade;
			const double g = clamp01(1.0 - d / glowR);
			const double glow = g * g * 0.8 * fade;
			addPixel(ms, x, y, kCore[0] * core + kGlow[0] * glow, kCore[1] * core + kGlow[1] * glow,
			         kCore[2] * core + kGlow[2] * glow);
		}
	}
}

} // namespace

void paintBulletTracers(Ultima::Ultima8::RenderSurface *surf, int32 cx, int32 cy, int32 cz, double tick) {
	g_fadePx = ConfMan.hasKey("tracer_fade_px") ? CLIP(ConfMan.getInt("tracer_fade_px"), 0, BulletTracers::kFadeInPixelsMax)
	                                            : BulletTracers::kFadeInPixels;
	static BulletTracers::Segment segs[BulletTracers::kMax];
	BulletTracers &tracers = bulletTracers();
	if (!tracers.count())
		return;
	const int n = tracers.segments(tick, segs, BulletTracers::kMax,
	                                 CLIP(ConfMan.getInt("tracer_length"), BulletTracers::kLengthPctMin, BulletTracers::kLengthPctMax));
	if (!n || !bulletTracersOn())
		return;
	Graphics::ManagedSurface *ms = surf->getRawSurface();
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	const Common::Rect32 c = surf->getClippingRect();
	Common::Rect clip(c.left + ox, c.top + oy, c.right + ox, c.bottom + oy);
	clip.clip(Common::Rect(0, 0, ms->w, ms->h));
	if (clip.isEmpty())
		return;
	for (int i = 0; i < n; i++) {
		const BulletTracers::Segment &s = segs[i];
		const auto toScreen = [&](const TracerPoint &p, double w) {
			const double wx = p.x - cx, wy = p.y - cy, wz = p.z - cz;
			Px q;
			q.x = (wx - wy) / 4.0 + ox + s.muzzle.x * w;
			q.y = (wx + wy) / 8.0 - wz + oy + s.muzzle.y * w;
			return q;
		};
		const Px tail = toScreen(s.tail, s.wTail), head = toScreen(s.head, s.wHead);
		const Px gun = toScreen(s.from, 1.0);
		if (s.hasMid) {
			// From the gun's line onto the shot's real line.
			const Px mid = toScreen(s.mid, 0);
			paintStreak(ms, clip, tail, mid, 0, s.fadeMid, s.alpha, s.tailGlow, gun, s.pellet, true, false);
			paintStreak(ms, clip, mid, head, s.fadeMid, 1, s.alpha, s.tailGlow, gun, s.pellet);
		} else {
			paintStreak(ms, clip, tail, head, 0, 1, s.alpha, s.tailGlow, gun, s.pellet);
		}
	}
}

} // End of namespace Templar
