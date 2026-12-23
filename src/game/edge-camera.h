/* Templar: No Misgivings
 *
 * MOTHBALLED (Illuminerdi, 2026-12-15: rooms built on the level's edge kept trapping
 * it): off by default and out of the debug menu; camera_keep_in_level in
 * templar.ini still turns it on, and tests/camera plus the camera-edge-*
 * scripts keep it working. "Keep camera in the level": the view camera stops scrolling where
 * going on would show more of what isn't part of the level the Silencer is
 * in: the scenery rooms and border props behind walls, and the empty space
 * past the level's edge.
 *
 * A Crusader level isn't a box on screen. Its edges run diagonally (they are
 * the world's x and y axes seen isometrically), and a map holds many separate
 * areas with scenery between them. So the level is kept as a grid of floor
 * cells in world space, filled where he can see from where he stands (the
 * engine fills it: the floor and walls up to the first wall each way, grown
 * or shrunk by camera_edge_margin), and the camera is judged by how much of
 * the rest its view would show.
 * Each frame the camera tries to move toward where it wants to be: the whole
 * way, else along the world x axis only, else along y only, and takes the
 * first move that doesn't show more emptiness. Moving along a straight edge
 * shows the same amount, so the camera slides along walls and stops at their
 * ends, the way a 2D camera stops at a map's border. When the edge no
 * longer holds it back, the camera eases back onto the Silencer over a few
 * hundred ms (camera_edge_return_ms) instead of snapping.
 *
 * The Silencer always stays on screen: if stopping would put him in the
 * outer 30% of the view, the camera moves just enough to keep him out of it.
 *
 * Pure arithmetic (no engine): tests/camera checks it.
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

#ifndef TEMPLAR_GAME_EDGE_CAMERA_H
#define TEMPLAR_GAME_EDGE_CAMERA_H

#include "game/smooth-camera.h"

#include <stdint.h>

namespace Templar {

/**
 * Where the camera may look: a grid of world floor cells, filled where the
 * level is (see the top of this file). Cells outside the grid are empty.
 */
class LevelGrid {
public:
	// No standard containers here: the engine includes this header after
	// ScummVM's forbidden-symbol guard (std headers break on Android).
	LevelGrid() {}
	~LevelGrid() { delete[] _cells; }
	LevelGrid(const LevelGrid &) = delete;
	LevelGrid &operator=(const LevelGrid &) = delete;

	/** A grid covering world x and y from 0 to worldSize, cells cellSize wide. */
	void reset(int32_t worldSize, int32_t cellSize = 64);
	/**
	 * A grid of w x h cells, cellSize wide, whose first cell is world cell
	 * (cx0, cy0) (world x cx0 * cellSize).
	 */
	void resetArea(int32_t cx0, int32_t cy0, int32_t w, int32_t h, int32_t cellSize);
	void clear() { delete[] _cells; _cells = nullptr; _w = _h = 0; }
	bool empty() const { return _w == 0; }

	/** Mark the cells under an item at (x, y) (its maximum corner), footprint xd by yd. */
	void addItem(int32_t x, int32_t y, int32_t xd, int32_t yd);
	/** Fill world cell (cx, cy). */
	void setCell(int32_t cx, int32_t cy);
	/**
	 * Grow the filled cells by this many cells each way (a square around
	 * each), or shrink them for a negative count.
	 */
	void grow(int32_t cells);
	/** How many cells are filled. */
	int32_t count() const;

	/** Whether world cell (cx, cy) is filled. */
	bool filled(int32_t cx, int32_t cy) const {
		cx -= _ox;
		cy -= _oy;
		return cx >= 0 && cy >= 0 && cx < _w && cy < _h && _cells[cy * _w + cx];
	}
	int32_t cellSize() const { return _cell; }

	/**
	 * How much of a view centred on camera (whole game pixels from the
	 * world origin, at the camera's height z), halfW by halfH pixels each
	 * side, shows empty cells: an area in square screen pixels.
	 */
	double emptyArea(int32_t sx, int32_t sy, int32_t z, int32_t halfW, int32_t halfH) const;

private:
	uint8_t *_cells = nullptr;
	int32_t _ox = 0, _oy = 0, _w = 0, _h = 0, _cell = 64;
};

class EdgeCamera {
public:
	/** Forget the camera: the next update starts on its target. */
	void reset() { _valid = false; }

	/**
	 * Move toward target (the camera wanted, at its height), stopping where
	 * the view would show more emptiness. player: the Silencer's screen
	 * position (game pixels from the world origin); he is kept inside the
	 * tracking box (see keepInView, setBoxPercent). snapPixels: a target jump bigger than
	 * this since the last update (teleport, new map) is taken at once.
	 * nowMs: the real clock. returnMs: once an edge stops holding it back,
	 * the camera eases back onto the target with this time constant
	 * instead of jumping (0 = at once). Returns the camera to use.
	 */
	CamPoint update(const LevelGrid &grid, const CamPoint &target, int32_t playerSx, int32_t playerSy,
	                int32_t halfW, int32_t halfH, uint32_t nowMs, double returnMs = 400.0,
	                double snapPixels = 160.0);

	/**
	 * Move a view centre (sx, sy) just enough that the point (px, py) is in
	 * the tracking box: the middle boxPercent of a halfW x halfH view's width
	 * and height. Leaving the box moves the camera whatever the edges say.
	 */
	static void keepInView(int32_t &sx, int32_t &sy, int32_t px, int32_t py, int32_t halfW, int32_t halfH,
	                       int boxPercent = 70);

	/** The tracking box update() keeps the Silencer in, in percent of the view (10-100). */
	void setBoxPercent(int pct) { _boxPercent = pct < 10 ? 10 : (pct > 100 ? 100 : pct); }
	int boxPercent() const { return _boxPercent; }

	int32_t screenX() const { return _sx; }
	int32_t screenY() const { return _sy; }

private:
	void moveToward(const LevelGrid &grid, int32_t tx, int32_t ty, int32_t z, int32_t halfW, int32_t halfH);

	bool _valid = false;
	int _boxPercent = 70;
	uint32_t _lastMs = 0;
	int32_t _sx = 0, _sy = 0, _z = 0;
	int32_t _tx = 0, _ty = 0; // the last target, to spot a jump
};

} // namespace Templar

#endif
