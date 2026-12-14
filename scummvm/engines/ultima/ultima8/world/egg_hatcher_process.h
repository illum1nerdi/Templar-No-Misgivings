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

#ifndef ULTIMA8_WORLD_EGGHATCHERPROCESS_H
#define ULTIMA8_WORLD_EGGHATCHERPROCESS_H

#include "common/array.h"
#include "ultima/ultima8/kernel/process.h"

#include "ultima/ultima8/misc/point3.h"

namespace Ultima {
namespace Ultima8 {

class Egg;

class EggHatcherProcess : public Process {
public:
	EggHatcherProcess();
	~EggHatcherProcess() override;

	ENABLE_RUNTIME_CLASSTYPE()

	void run() override;

	void addEgg(Egg *egg);
	void addEgg(uint16 egg);

#ifdef TEMPLAR
	//! Whether an avatar standing at pta (footpad axs x ays) is inside the
	//! egg's hatch area (CRUSADER.EXE 1090:0718 for No Remorse).
	static bool inHatchRange(const Egg *egg, const Point3 &pta, int32 axs, int32 ays);
#endif

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;

private:
	Common::Array<uint16> _eggs;
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
