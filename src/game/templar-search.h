/* Templar: No Misgivings
 *
 * Search (item selection) options: the auto-target, how long it sticks to an
 * item before moving to a nearer one, and how the selected item is shown
 * (the game's triangles sprite, or an outline traced from the item's sprite).
 * Also the "Event:" log that the replay tests compare.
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

#ifndef TEMPLAR_GAME_SEARCH_H
#define TEMPLAR_GAME_SEARCH_H

#include "common/scummsys.h"

namespace Templar {

enum SearchHighlight {
	kHighlightTriangles = 0, // the game's own selector sprite
	kHighlightOutline = 1    // an outline traced around the item's sprite
};

struct SearchSettings {
	bool autoTarget = true;      // search_auto_target: always mark the nearest searchable item
	SearchHighlight highlight = kHighlightTriangles; // search_highlight
	uint32 stickyMs = 500;       // search_sticky_ms: how long a nearer item must stay nearer
	int outlineColor = 0;        // search_outline_color: index into the presets below
};

/** Outline colour presets: each pulses between a darker and a brighter shade. */
struct OutlineColor {
	const char *key;    // templar.ini value
	const char *label;  // menu text
	uint8 dark[3], bright[3];
};
extern const OutlineColor kOutlineColors[];
extern const int kOutlineColorCount;
/** The outline colour for this frame (a TEX32 colour, see gfx/texture.h), pulsing once a second. */
uint32 searchOutlineColor(uint32 frameNum);

const SearchSettings &searchSettings();
/** Read the settings from the config manager again (the options menu calls this). */
void searchSettingsReload();

/** The config manager's names and values for search_highlight. */
const char *searchHighlightName(SearchHighlight h);

/** Lines starting "Event: " on stdout, for the replay tests (--log-events). */
extern bool g_logEvents;
/** TEMPLAR_CHECK_PROCESS_INDEX set: the kernel checks its process index against a list walk. */
extern bool g_checkProcessIndex;
void logEvent(const char *fmt, ...) GCC_PRINTF(1, 2);

} // End of namespace Templar

#endif
