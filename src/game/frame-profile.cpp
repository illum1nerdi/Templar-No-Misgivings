/* Templar: No Misgivings
 *
 * Frame profiler; see frame-profile.h.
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

#include "game/frame-profile.h"

#include "common/array.h"
#include "common/textconsole.h"

#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/kernel/process.h"

#include <algorithm>
#include <chrono>
#include <stdio.h>
#include <vector>

namespace Templar {

namespace {

typedef std::chrono::steady_clock Clock;

FILE *g_file = nullptr;
Clock::time_point g_start[kProfileStageCount];
double g_us[kProfileStageCount]; // this frame
bool g_running[kProfileStageCount];
bool g_inPaint = false;
uint32 g_frame = 0;
std::vector<double> g_logic, g_paint, g_sort, g_sprites, g_present;
uint32 g_maxProcs = 0;
uint32 g_maxProcsFrame = 0;
Common::String g_note;
Clock::time_point g_procStart;
// Time per process class this frame (class names are static strings).
std::vector<std::pair<const char *, std::pair<double, int>>> g_classes;
// Frames whose game logic took longer than this get the slowest classes in their note.
const double kSlowLogicUs = 4000;

double percentile(std::vector<double> v, double p) {
	if (v.empty())
		return 0;
	std::sort(v.begin(), v.end());
	size_t i = (size_t)(p * (v.size() - 1) + 0.5);
	return v[i];
}

double average(const std::vector<double> &v) {
	double s = 0;
	for (double d : v)
		s += d;
	return v.empty() ? 0 : s / v.size();
}

} // namespace

void profileOpen(const Common::String &path) {
	if (path.empty())
		return;
	g_file = fopen(path.c_str(), "w");
	if (!g_file) {
		warning("Could not write the profile to %s", path.c_str());
		return;
	}
	fputs("frame\ttick\tprocesses\tlogic_us\tpaint_us\tsort_us\tsprites_us\tpresent_us\tnote\n", g_file);
}

bool profileEnabled() {
	return g_file != nullptr;
}

// The parts of drawing count only inside the main loop's timed paint(), so
// that paints from elsewhere (start-up, loading) don't land in a frame's
// line without their total.
bool partOfPaint(ProfileStage s) {
	return s == kProfileSort || s == kProfileSprites || s == kProfilePresent;
}

void profileBegin(ProfileStage s) {
	if (!g_file)
		return;
	if (s == kProfilePaint)
		g_inPaint = true;
	else if (partOfPaint(s) && !g_inPaint)
		return;
	g_running[s] = true;
	g_start[s] = Clock::now();
}

void profileEnd(ProfileStage s) {
	if (!g_file || !g_running[s])
		return;
	g_running[s] = false;
	if (s == kProfilePaint)
		g_inPaint = false;
	g_us[s] += std::chrono::duration<double, std::micro>(Clock::now() - g_start[s]).count();
}

void profileProcessBegin() {
	g_procStart = Clock::now();
}

void profileProcessEnd(const char *cls) {
	const double us = std::chrono::duration<double, std::micro>(Clock::now() - g_procStart).count();
	for (auto &c : g_classes) {
		if (c.first == cls) {
			c.second.first += us;
			c.second.second++;
			return;
		}
	}
	g_classes.push_back({cls, {us, 1}});
}

void profileNote(const char *what) {
	if (!g_file)
		return;
	if (!g_note.empty())
		g_note += ' ';
	g_note += what;
}

void profileFrame() {
	if (!g_file)
		return;
	Ultima::Ultima8::Kernel *k = Ultima::Ultima8::Kernel::get_instance();
	uint32 procs = 0, tick = 0;
	if (k) {
		for (Ultima::Ultima8::Process *p : k->getProcesses())
			if (!p->is_terminated())
				procs++;
		tick = k->getTickNum();
	}
	if (g_us[kProfileLogic] > kSlowLogicUs && !g_classes.empty()) {
		std::sort(g_classes.begin(), g_classes.end(), [](const auto &a, const auto &b) { return a.second.first > b.second.first; });
		for (size_t i = 0; i < g_classes.size() && i < 3; i++)
			profileNote(Common::String::format("%s:%.1fms/%d", g_classes[i].first, g_classes[i].second.first / 1000, g_classes[i].second.second).c_str());
	}
	g_classes.clear();
	// Frames that ran no game logic (paused, between ticks) still count
	// for drawing.
	fprintf(g_file, "%u\t%u\t%u\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%s\n", g_frame, tick, procs,
	        g_us[kProfileLogic], g_us[kProfilePaint], g_us[kProfileSort], g_us[kProfileSprites],
	        g_us[kProfilePresent], g_note.c_str());
	g_logic.push_back(g_us[kProfileLogic]);
	g_paint.push_back(g_us[kProfilePaint]);
	g_sort.push_back(g_us[kProfileSort]);
	g_sprites.push_back(g_us[kProfileSprites]);
	g_present.push_back(g_us[kProfilePresent]);
	if (procs > g_maxProcs) {
		g_maxProcs = procs;
		g_maxProcsFrame = g_frame;
	}
	for (double &us : g_us)
		us = 0;
	g_note.clear();
	g_frame++;
}

void profileClose() {
	if (!g_file)
		return;
	auto worst = [](const std::vector<double> &v, uint32 &at) {
		double m = 0;
		at = 0;
		for (size_t i = 0; i < v.size(); i++)
			if (v[i] > m) {
				m = v[i];
				at = (uint32)i;
			}
		return m;
	};
	uint32 lAt, pAt;
	const double lMax = worst(g_logic, lAt), pMax = worst(g_paint, pAt);
	const Common::String summary = Common::String::format(
		"Profile: %u frames; logic avg %.2f ms, p99 %.2f ms, max %.2f ms (frame %u); "
		"paint avg %.2f ms, p99 %.2f ms, max %.2f ms (frame %u) "
		"[sort avg %.2f p99 %.2f, sprites avg %.2f p99 %.2f, present avg %.2f p99 %.2f]; "
		"processes max %u (frame %u)",
		g_frame, average(g_logic) / 1000, percentile(g_logic, 0.99) / 1000, lMax / 1000, lAt,
		average(g_paint) / 1000, percentile(g_paint, 0.99) / 1000, pMax / 1000, pAt,
		average(g_sort) / 1000, percentile(g_sort, 0.99) / 1000,
		average(g_sprites) / 1000, percentile(g_sprites, 0.99) / 1000,
		average(g_present) / 1000, percentile(g_present, 0.99) / 1000, g_maxProcs, g_maxProcsFrame);
	fprintf(g_file, "# %s\n", summary.c_str());
	fclose(g_file);
	g_file = nullptr;
	printf("%s\n", summary.c_str());
}

} // End of namespace Templar
