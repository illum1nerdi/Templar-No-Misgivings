/* Templar: No Misgivings
 *
 * Bullet tracers (see bullet-tracers.h).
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

#include "game/bullet-tracers.h"

#include <math.h>

namespace Templar {

bool isTracerFireType(int fireType) {
	// The fire types that fly as BULLET_SPLASH_SHAPE frame 0 at 12 cells a
	// round (Item::fireWeapon, fire_type_table.cpp): BA-40/41, RP-22/32,
	// SG-A1 pellets and the like. Rockets, plasma and the rest draw their
	// own sprites.
	return fireType == 1 || fireType == 2 || fireType == 0xb || fireType == 0xd;
}

static double dist(const TracerPoint &a, const TracerPoint &b) {
	const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
	return sqrt(dx * dx + dy * dy + dz * dz);
}

// Distance of p along the shot's line from its muzzle.
static double along(const TracerPoint &from, const TracerPoint &dir, const TracerPoint &p) {
	return (p.x - from.x) * dir.x + (p.y - from.y) * dir.y + (p.z - from.z) * dir.z;
}

static TracerPoint at(const TracerPoint &from, const TracerPoint &dir, double d) {
	TracerPoint p;
	p.x = from.x + dir.x * d;
	p.y = from.y + dir.y * d;
	p.z = from.z + dir.z * d;
	return p;
}

BulletTracers::Shot *BulletTracers::find(uint32_t id) {
	// The shot still flying with this id: an ended one may still be draining
	// when its process id is given to a new shot.
	for (int i = 0; i < _count; i++)
		if (_shots[i].id == id && !_shots[i].ended)
			return &_shots[i];
	return nullptr;
}

void BulletTracers::start(uint32_t id, const TracerPoint &from, const TracerPoint &step, double tick, bool pellet,
                          const ScreenOffset &muzzle) {
	const TracerPoint zero;
	const double len = dist(zero, step);
	if (len < 1.0)
		return;
	if (pellet) {
		int blast = 0;
		for (int i = 0; i < _count; i++)
			if (_shots[i].pellet && _shots[i].t0 == tick && _shots[i].id != id)
				blast++;
		if (blast >= kMaxPelletsPerBlast)
			return;
	}
	Shot *s = find(id);
	if (s) {
		s->ended = true; // a restart under the same id: the old one is done
		s->endDist = s->clear;
	}
	{
		if (_count == kMax) {
			// Full: drop the oldest.
			for (int i = 1; i < _count; i++)
				_shots[i - 1] = _shots[i];
			_count--;
		}
		s = &_shots[_count++];
	}
	s->id = id;
	s->from = from;
	s->dir.x = step.x / len;
	s->dir.y = step.y / len;
	s->dir.z = step.z / len;
	s->speed = len / kRoundTicks;
	s->t0 = tick;
	s->clear = 0;
	s->endDist = 0;
	s->ended = false;
	s->pellet = pellet;
	s->muzzle = muzzle;
}

void BulletTracers::clearTo(uint32_t id, const TracerPoint &to) {
	Shot *s = find(id);
	if (!s)
		return;
	const double d = along(s->from, s->dir, to);
	if (d > s->clear)
		s->clear = d;
}

void BulletTracers::end(uint32_t id, const TracerPoint &where) {
	Shot *s = find(id);
	if (!s)
		return;
	const double d = along(s->from, s->dir, where);
	s->endDist = d > 0 ? d : 0;
	s->ended = true;
}

void BulletTracers::endAtClear(uint32_t id) {
	Shot *s = find(id);
	if (!s)
		return;
	s->endDist = s->clear;
	s->ended = true;
}

int BulletTracers::segments(double tick, Segment *out, int max, int lengthPct) {
	const double lengthScale = lengthPct / 100.0;
	int n = 0, keep = 0;
	for (int i = 0; i < _count; i++) {
		const Shot &s = _shots[i];
		const double age = tick - s.t0;
		// Gone: never ended in time, or from another timeline (a load).
		if (age > kLifeTicks || age < -kLifeTicks)
			continue;
		const double tailLen = fmin(s.speed * kTailTicks, kMaxTail) * lengthScale;
		const double limit = s.ended ? s.endDist : s.clear;
		const double rawHead = s.speed * (age > 0 ? age : 0);
		const double head = fmin(rawHead, limit);
		double tail = rawHead - tailLen;
		if (tail < 0)
			tail = 0;
		if (tail > limit)
			tail = limit;
		if (s.ended && tail >= s.endDist)
			continue; // drained into the hit: done
		_shots[keep++] = s;
		if (head - tail < 0.5 || n >= max || tailLen <= 0)
			continue;
		Segment &g = out[n++];
		g.tail = at(s.from, s.dir, tail);
		g.head = at(s.from, s.dir, head);
		g.from = s.from;
		g.pellet = s.pellet;
		g.muzzle = s.muzzle;
		// The drawn start blends into the real line by kBlend, or by the hit.
		const double blend = s.ended ? fmin(kBlend, s.endDist) : kBlend;
		const auto weight = [blend](double d) {
			return blend > 0 && d < blend ? 1.0 - d / blend : 0.0;
		};
		g.wTail = weight(tail);
		g.wHead = weight(head);
		g.hasMid = tail < blend && head > blend;
		if (g.hasMid) {
			g.mid = at(s.from, s.dir, blend);
			g.fadeMid = (blend - tail) / (head - tail);
		} else {
			g.fadeMid = 0;
		}
		double a = (head - tail) / tailLen;
		g.alpha = (float)(a > 1 ? 1 : a);
		g.tailGlow = tail < kTailGlowDist ? (float)(kTailGlow * (1.0 - tail / kTailGlowDist)) : 0.0f;
	}
	_count = keep;
	return n;
}

BulletTracers &bulletTracers() {
	static BulletTracers tracers;
	return tracers;
}

} // End of namespace Templar
