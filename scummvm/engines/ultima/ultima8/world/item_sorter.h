/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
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
 *
 */

#ifndef ULTIMA8_WORLD_ITEMSORTER_H
#define ULTIMA8_WORLD_ITEMSORTER_H

#include "common/rect.h"
#ifdef TEMPLAR
#include "ultima/ultima8/world/sort_item.h"
#endif

namespace Ultima {
namespace Ultima8 {

class MainShapeArchive;
class Item;
class RenderSurface;
struct SortItem;
struct Point3;

class ItemSorter {
	MainShapeArchive    *_shapes;
	Common::Rect32      _clipWindow;

	SortItem    *_items;
	SortItem    *_itemsTail;
	SortItem    *_itemsUnused;
	SortItem    *_painted;

	int32       _camSx, _camSy;
	int32       _sortLimit;
	bool        _sortLimitChanged;
#ifdef TEMPLAR
	uint16      _outlineItem = 0;
	uint32      _outlineCol = 0, _outlineEdge = 0;
	int32       _nextDx = 0, _nextDy = 0, _nextFadeFrame = -1;
	uint32      _nextFadeAlpha = 0;
	bool        _nextNoOverlay = false;
	SortItem::Ghost _nextGhosts[SortItem::kMaxGhosts] = {};
	int         _nextGhostCount = 0;
#endif

public:
	ItemSorter(int capacity);
	~ItemSorter();

	enum HitFace {
		X_FACE, Y_FACE, Z_FACE
	};

	// Begin creating the display list
	void BeginDisplayList(const Common::Rect32 &clipWindow, const Point3 &cam);

	void AddItem(const Point3 &pt, uint32 shape_num, uint32 frame_num, uint32 item_flags, uint32 ext_flags, uint16 item_num = 0);
	void AddItem(const Item *);                   // Add an Item. SetupLerp() MUST have been called

#ifdef TEMPLAR
	//! Templar: outline this item (0 for none) on top of everything when the
	//! display list is painted. Colours are TEX32 (gfx/texture.h).
	void SetOutlineItem(uint16 itemNum, uint32 col32, uint32 edge32) {
		_outlineItem = itemNum;
		_outlineCol = col32;
		_outlineEdge = edge32;
	}

	//! Templar: the next AddItem is painted dx, dy screen pixels from where
	//! it sorts, with fadeFrame (if >= 0) painted over it at fadeAlpha
	//! (0-255), and without the weapon overlay if noOverlay. Drawing only:
	//! sorting uses the item's own position (src/game/actor-smoothing.h).
	void SetNextDraw(int32 dx, int32 dy, int32 fadeFrame = -1, uint32 fadeAlpha = 0, bool noOverlay = false) {
		_nextDx = dx;
		_nextDy = dy;
		_nextFadeFrame = fadeFrame;
		_nextFadeAlpha = fadeAlpha;
		_nextNoOverlay = noOverlay;
	}

	//! Templar: the next AddItem also paints these earlier frames faded out
	//! behind it, each at its own offset (motion blur, drawing only).
	void SetNextGhost(int32 frame, int32 dx, int32 dy, uint32 alpha) {
		if (_nextGhostCount < SortItem::kMaxGhosts)
			_nextGhosts[_nextGhostCount++] = { frame, dx, dy, alpha };
	}
#endif

	// Finishes the display list and Paints
	void PaintDisplayList(RenderSurface *surf, bool item_highlight = false, bool showFootpads = false, int gridlines = 0);

	// Trace and find an object. Returns objid.
	// If face is non-NULL, also return the face of the 3d bbox (x,y) is on
	uint16 Trace(int32 x, int32 y, HitFace *face = 0, bool item_highlight = false);

	void IncSortLimit(int count);

private:
	bool PaintSortItem(RenderSurface *surf, SortItem *si, bool showFootpad, int gridlines);
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
