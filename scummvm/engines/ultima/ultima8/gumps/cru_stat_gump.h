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

#ifndef ULTIMA8_GUMPS_CRUSTATGUMP_H
#define ULTIMA8_GUMPS_CRUSTATGUMP_H

#include "ultima/ultima8/gumps/translucent_gump.h"
#include "ultima/ultima8/misc/classtype.h"
#include "ultima/ultima8/gfx/render_surface.h"

namespace Ultima {
namespace Ultima8 {

/**
 * Superclass for the 5 status boxes along the bottom of the screen
 */
class CruStatGump : public TranslucentGump {
public:
	ENABLE_RUNTIME_CLASSTYPE()

	CruStatGump();
	CruStatGump(Shape *shape, int x);
	~CruStatGump() override;

	// Init the gump, call after construction
	void InitGump(Gump *newparent, bool take_focus = true) override;

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

#ifdef TEMPLAR
	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;

	//! Widen the box by repeating columns from inside the bar, pixel for
	//! pixel (never scaled), to make room for the meter numbers.
	void setExtraWidth(int extra);

	//! The health/energy bar fills x 34 up to this (67 px in the original).
	int barRight() const { return 101 + _extraWidth; }

protected:
	//! Draw "cur/max" centred on the bar (hud_meter_numbers).
	void paintMeterNumbers(RenderSurface *surf, int cur, int max);

	int _extraWidth = 0;
#endif
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
