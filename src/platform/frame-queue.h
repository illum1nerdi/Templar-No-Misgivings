/* Templar: No Misgivings
 *
 * How many frames may wait for the display at once.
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

#ifndef TEMPLAR_PLATFORM_FRAME_QUEUE_H
#define TEMPLAR_PLATFORM_FRAME_QUEUE_H

struct SDL_Renderer;
struct SDL_Window;

namespace Templar {

/**
 * With black frame insertion every display refresh needs a new present, and
 * one that misses its refresh shows as a flash. SDL's Direct3D 11 renderer
 * lets only one frame wait for the display (two buffers, frame latency 1), so
 * a hold-up of a few ms in Windows or the driver missed a refresh now and
 * then. With bfi on this lets one more frame wait (three buffers, latency 2):
 * such a hold-up is absorbed, for one refresh (8 ms at 120 Hz) more of input
 * lag. Off puts SDL's own setting back. Direct3D 11 on Windows only; returns
 * false where it does nothing.
 */
bool setBfiFrameQueue(SDL_Renderer *renderer, SDL_Window *window, bool bfi);

} // End of namespace Templar

#endif
