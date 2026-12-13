/* Templar: No Misgivings
 *
 * Frame profiler (--profile=FILE): how long each frame's game logic (the
 * kernel's process ticks) and drawing take, and how many processes run. One
 * TSV line per frame, a summary on exit. Used to measure the stress scenes
 * behind the "no engine slowdowns" work (docs/performance.md).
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

#ifndef TEMPLAR_GAME_FRAME_PROFILE_H
#define TEMPLAR_GAME_FRAME_PROFILE_H

#include "common/str.h"

namespace Templar {

/** Start writing the profile to path (empty: profiling off). */
void profileOpen(const Common::String &path);
/** Write the summary and close the file. */
void profileClose();
bool profileEnabled();

enum ProfileStage { kProfileLogic, kProfilePaint, kProfileStageCount };
/** Around the kernel ticks of a frame and around paint(). */
void profileBegin(ProfileStage s);
void profileEnd(ProfileStage s);
/** One frame done: write its line (processes alive, items on the current map). */
void profileFrame();
/** Around one process's run(), to add up the time per process class. */
void profileProcessBegin();
void profileProcessEnd(const char *className);
/** A marker written into the profile (input script "mark", stress scenes). */
void profileNote(const char *what);

} // End of namespace Templar

#endif
