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
bool g_logEvents = false;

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
		s.highlight = h == "outline" ? kHighlightOutline : kHighlightTriangles;
	}
	if (ConfMan.hasKey("search_sticky_ms")) {
		int ms = ConfMan.getInt("search_sticky_ms");
		s.stickyMs = (uint32)CLIP(ms, 0, 5000);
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
