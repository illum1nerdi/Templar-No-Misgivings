/* Templar: No Misgivings
 *
 * State dumps in "dbxx-state 1" format (see state-dump.h and
 * docs/state-dumps.md).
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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "game/state-dump.h"

#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/misc/point3.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item.h"

#include <stdio.h>

using namespace Ultima::Ultima8;

namespace Templar {

namespace {

struct Writer {
	FILE *f = nullptr;
	int count = 0;

	void meta(const char *key, const char *value) {
		fprintf(f, "@%s %s\n", key, value);
	}
	void value(const Common::String &name, int v) {
		fprintf(f, "%s %d\n", name.c_str(), v);
		count++;
	}
	void pos(const Common::String &name, const Point3 &p) {
		// Halved x and y, as the original keeps them (z as is).
		fprintf(f, "%s %d %d %d\n", name.c_str(), p.x / 2, p.y / 2, p.z);
		count++;
	}
};

void actorValues(Writer &w, const Common::String &prefix, const Actor *a) {
	w.value(prefix + ".shape", (int)a->getShape());
	w.value(prefix + ".frame", (int)a->getFrame());
	w.pos(prefix + ".pos", a->getLocation());
	w.value(prefix + ".dir", (int)a->getDir());
	w.value(prefix + ".hp", (int)a->getHP());
	w.value(prefix + ".dead", a->isDead() ? 1 : 0);
}

} // namespace

int writeStateDump(const Common::String &path, const Common::String &moment) {
	MainActor *av = getMainActor();
	Kernel *kernel = Kernel::get_instance();
	if (!av || !kernel)
		return -1;
	Writer w;
	w.f = fopen(path.c_str(), "wb"); // binary: "\n" on every platform (the tests hash the file)
	if (!w.f)
		return -1;
	fputs("dbxx-state 1\n", w.f);
	w.meta("program", "templar");
	w.meta("moment", moment.c_str());
	fputs("; names and units: docs/state-dumps.md\n", w.f);

	w.value("kernel.tick", (int)kernel->getTickNum());

	actorValues(w, "avatar", av);
	w.value("avatar.energy", (int)av->getMana());
	const Item *weapon = getItem(av->getActiveWeapon());
	w.value("avatar.weapon", weapon ? (int)weapon->getShape() : 0);

	// The other actors in the fast area (awake), by object number.
	int n = 0;
	for (ObjId id = 2; id < 256; id++) {
		const Actor *a = getActor(id);
		if (!a || a == av || !a->hasFlags(Item::FLG_FASTAREA))
			continue;
		const Common::String prefix = Common::String::format("npc[%d]", n++);
		w.value(prefix + ".id", (int)id);
		actorValues(w, prefix, a);
	}
	w.value("npc.count", n);

	fclose(w.f);
	return w.count;
}

} // namespace Templar
