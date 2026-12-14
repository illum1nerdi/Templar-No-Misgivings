/* Templar: No Misgivings
 *
 * Search (item selection) options and the test event log.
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

#include "game/templar-search.h"

#include "common/config-manager.h"
#include "common/str.h"

#include <stdarg.h>
#include <stdio.h>

namespace Templar {

static SearchSettings g_search;

// Crusader red is the Silencer's armour (two reds from the game palette). The
// others are for players who find red hard to see: yellow, cyan and white
// stand out for most kinds of colour blindness.
const OutlineColor kOutlineColors[] = {
	{ "red", "CRUSADER RED", { 186, 4, 4 }, { 238, 56, 48 } },
	{ "yellow", "YELLOW", { 220, 180, 0 }, { 255, 240, 96 } },
	{ "cyan", "CYAN", { 0, 170, 220 }, { 128, 240, 255 } },
	{ "white", "WHITE", { 190, 190, 190 }, { 255, 255, 255 } },
	{ "green", "GREEN", { 40, 180, 40 }, { 150, 255, 120 } },
	{ "magenta", "MAGENTA", { 190, 0, 190 }, { 255, 110, 255 } },
};
const int kOutlineColorCount = ARRAYSIZE(kOutlineColors);

uint32 searchOutlineColor(uint32 frameNum) {
	const OutlineColor &c = kOutlineColors[CLIP(g_search.outlineColor, 0, kOutlineColorCount - 1)];
	const uint32 phase = frameNum % 30; // one pulse a second at 30 frames a second
	const uint32 t = phase < 15 ? phase : 30 - phase; // 0..15..0
	uint32 rgb[3];
	for (int i = 0; i < 3; i++)
		rgb[i] = c.dark[i] + (c.bright[i] - c.dark[i]) * (int)t / 15;
	return (255u << 24) | (rgb[2] << 16) | (rgb[1] << 8) | rgb[0]; // the engine's TEX32 order: A B G R
}
bool g_logEvents = false;
bool g_checkProcessIndex = false;

const SearchSettings &searchSettings() {
	return g_search;
}

const char *searchHighlightName(SearchHighlight h) {
	return h == kHighlightOutline ? "outline" : "triangles";
}

void searchSettingsReload() {
	SearchSettings s;
	if (ConfMan.hasKey("search_auto_target"))
		s.autoTarget = ConfMan.getBool("search_auto_target");
	if (ConfMan.hasKey("search_highlight")) {
		Common::String h = ConfMan.get("search_highlight");
		h.trim();
		h.toLowercase();
		s.highlight = h == "triangles" ? kHighlightTriangles : kHighlightOutline;
	}
	if (ConfMan.hasKey("search_sticky_ms")) {
		int ms = ConfMan.getInt("search_sticky_ms");
		s.stickyMs = (uint32)CLIP(ms, 0, 5000);
	}
	if (ConfMan.hasKey("search_outline_color")) {
		Common::String c = ConfMan.get("search_outline_color");
		c.trim();
		c.toLowercase();
		for (int i = 0; i < kOutlineColorCount; i++)
			if (c == kOutlineColors[i].key)
				s.outlineColor = i;
	}
	g_search = s;
}

void logEvent(const char *fmt, ...) {
	if (!g_logEvents)
		return;
	va_list va;
	va_start(va, fmt);
	Common::String s = Common::String::vformat(fmt, va);
	va_end(va);
	printf("Event: %s\n", s.c_str());
	fflush(stdout);
}

} // End of namespace Templar
