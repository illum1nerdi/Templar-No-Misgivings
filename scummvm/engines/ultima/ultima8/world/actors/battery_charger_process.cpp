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

#include "ultima/ultima8/world/actors/battery_charger_process.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/audio/audio_process.h"


namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(BatteryChargerProcess)

// These SFX IDs are the same in both No Regret and No Remorse.
static const uint16 CHARGE_START_SFX = 0xa4;
static const uint16 CHARGE_GOING_SFX = 0x10b;

BatteryChargerProcess::BatteryChargerProcess() : Process() {
#ifdef TEMPLAR
	// CRUSADER.EXE ctor 1128:1f1a: always charges the Silencer (object 1,
	// even while a robot is controlled) and puts him in stasis (1478:7e24)
	// until the process ends (dtor 1128:1fbe clears it).
	MainActor *avatar = getMainActor();
#else
	MainActor *avatar = dynamic_cast<MainActor *>(getActor(World::get_instance()->getControlledNPCNum()));
#endif
	if (!avatar) {
		_itemNum = 0;
		_targetMaxEnergy = 0;
	} else {
		_itemNum = avatar->getObjId();
		_targetMaxEnergy = avatar->getMaxEnergy();
		AudioProcess *audio = AudioProcess::get_instance();
		if (audio) {
			audio->playSFX(CHARGE_START_SFX, 0x80, _itemNum, 1, false);
		}
	}
#ifdef TEMPLAR
	if (GAME_IS_CRUSADER)
		Ultima8Engine::get_instance()->setAvatarInStasis(true);
#endif
	_type = 0x254; // CONSTANT!
}

#ifdef TEMPLAR
void BatteryChargerProcess::terminate() {
	// dtor 1128:1fbe: stop the start sound and leave stasis, however the
	// process ends.
	if (!is_terminated() && GAME_IS_CRUSADER) {
		Ultima8Engine::get_instance()->setAvatarInStasis(false);
		AudioProcess *audio = AudioProcess::get_instance();
		if (audio)
			audio->stopSFX(CHARGE_START_SFX, _itemNum);
	}
	Process::terminate();
}
#endif

void BatteryChargerProcess::run() {
#ifdef TEMPLAR
	MainActor *avatar = getMainActor();
#else
	MainActor *avatar = dynamic_cast<MainActor *>(getActor(World::get_instance()->getControlledNPCNum()));
#endif
	AudioProcess *audio = AudioProcess::get_instance();

	if (!avatar || avatar->isDead() || avatar->getMana() >= _targetMaxEnergy) {
		// dead or finished healing or switched to robot
		terminate();
		if (audio)
			audio->stopSFX(CHARGE_START_SFX, _itemNum);
		return;
	}

	if (!audio->isSFXPlayingForObject(CHARGE_GOING_SFX, _itemNum))
		audio->playSFX(CHARGE_GOING_SFX, 0x80, _itemNum, 1);

	uint16 newEnergy = avatar->getMana() + 25;
	if (newEnergy > _targetMaxEnergy)
		newEnergy = _targetMaxEnergy;

	avatar->setMana(newEnergy);
}

uint32 BatteryChargerProcess::I_create(const uint8 *args, unsigned int /*argsize*/) {
	return Kernel::get_instance()->addProcess(new BatteryChargerProcess());
}

void BatteryChargerProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);
	ws->writeUint16LE(_targetMaxEnergy);
}

bool BatteryChargerProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;
	_targetMaxEnergy = rs->readUint16LE();

	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
