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

#ifndef WORLD_ACTORS_GUARDPROCESS_H
#define WORLD_ACTORS_GUARDPROCESS_H

#include "ultima/ultima8/kernel/process.h"

namespace Ultima {
namespace Ultima8 {

class Actor;

/**
 * A process for Crusader where the NPC mostly just stands around until
 * they see the avatar.
 */
class GuardProcess : public Process {
public:
	GuardProcess();
	GuardProcess(Actor *actor);
#ifdef TEMPLAR
	// Crusader "Stand" activity process (type 0x258, CRUSADER.EXE 1100:02ed):
	// the standing NPC switches to its default activity 1 once it sees the
	// Silencer. Same class as the guard, told apart by the process type.
	static const uint16 CRU_STAND_PROC_TYPE = 0x258;
	static GuardProcess *makeCruStand(Actor *actor);
	static bool _cruStandLog;
#endif

	ENABLE_RUNTIME_CLASSTYPE()

	void run() override;
#ifdef TEMPLAR
	void sleepFor(int ticks);
#endif

	bool loadData(Common::ReadStream *rs, uint32 version);
	void saveData(Common::WriteStream *ws) override;
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
