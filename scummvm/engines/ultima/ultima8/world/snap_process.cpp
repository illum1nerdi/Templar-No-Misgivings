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

#include "common/config-manager.h"

#include "ultima/ultima8/world/snap_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/camera_process.h"
#include "ultima/ultima8/ultima8.h"

namespace Ultima {
namespace Ultima8 {


SnapProcess *SnapProcess::_instance = nullptr;

DEFINE_RUNTIME_CLASSTYPE_CODE(SnapProcess)

SnapProcess::SnapProcess() : Process(), _currentSnapEgg(0) {
	_instance = this;
	_type = 1; // persistent
}

SnapProcess::~SnapProcess() {
	if (_instance == this)
		_instance = nullptr;
}

void SnapProcess::run() {
	bool snap_to_player = ConfMan.getBool("camera_on_player");
	bool in_stasis = Ultima8Engine::get_instance()->isAvatarInStasis();

	// For cut scenes and remote cameras (when in stasis),
	// we should snap to the right egg - not to the player.
	// Snapping to player resumes once stasis is done.
	if (snap_to_player && !in_stasis) {
		const Actor *controlled = getControlledActor();
		if (controlled) {
			Point3 pt = controlled->getCentre();
			if (pt.x > 0 || pt.y > 0) {
				_currentSnapEgg = 0;
				CameraProcess *camera = CameraProcess::GetCameraProcess();
				if (camera->getItemNum() != controlled->getObjId())
					CameraProcess::SetCameraProcess(new CameraProcess(pt));
			}
		}
	} else {
		if (!_currentSnapEgg || !isNpcInRangeOfCurrentEgg()) {
			updateCurrentEgg();
		}
	}
}

void SnapProcess::addEgg(Item *item) {
	assert(item);
	ObjId id = item->getObjId();
	for (const auto &eggId : _snapEggs) {
		if (eggId == id)
			return;
	}
	_snapEggs.push_back(id);
}

void SnapProcess::updateCurrentEgg() {
	// Check that we have something to snap to..
	if (!_currentSnapEgg && !_snapEggs.size())
		return;

	const Actor *a = getControlledActor();

	if (!a)
		return;

#ifdef TEMPLAR
	// DOS 1058:04c6: forget the current egg, then the FIRST egg in range
	// wins (ScummVM let the last one win and kept a stale current egg).
	// Only with snapping as the camera (CAMERA WITH SILENCER off): in follow
	// mode the original range would snap the start of a mission (teleport-in
	// stasis) to the room's egg and then jump back to the Silencer.
	if (!ConfMan.getBool("camera_on_player")) {
		_currentSnapEgg = 0;
		_currentSnapEggRange = Common::Rect32();
		for (const auto &eggId : _snapEggs) {
			const Item *egg = getItem(eggId);
			if (!egg)
				continue;
			const Common::Rect32 r = cruSnapEggRange(egg);
			if (cruInSnapRange(r, egg->getZ(), a)) {
				_currentSnapEgg = eggId;
				_currentSnapEggRange = r;
				// 1058:04c6 moves the camera to the egg's screen point
				// (moveTo at z 0); ScummVM followed the egg 20 above it.
				CameraProcess::SetCameraProcess(new CameraProcess(CameraProcess::cruMoveToPoint(egg->getLocation())));
				return;
			}
	}
	return;
	}
#endif
	int32 axd, ayd, azd;
	Point3 pta = a->getLocation();
	a->getFootpadWorld(axd, ayd, azd);
	Common::Rect32 arect(pta.x, pta.y, pta.x + axd, pta.y + ayd);

	for (const auto &eggId : _snapEggs) {
		const Item *egg = getItem(eggId);
		if (!egg)
			continue;
		Common::Rect32 r;
		Point3 pte = egg->getLocation();
		getSnapEggRange(egg, r);
		if (r.intersects(arect) && (pta.z <= pte.z + 0x30 && pta.z >= pte.z - 0x30)) {
			_currentSnapEgg = eggId;
			_currentSnapEggRange = r;
			CameraProcess::SetCameraProcess(new CameraProcess(_currentSnapEgg));
		}
	}
}

void SnapProcess::removeEgg(Item *item) {
	assert(item);
	ObjId id = item->getObjId();
	for (auto iter = _snapEggs.begin(); iter != _snapEggs.end(); ++iter) {
		if (*iter == id) {
			iter = _snapEggs.erase(iter);
		}
	}
	if (id == _currentSnapEgg) {
		_currentSnapEgg = 0;
		_currentSnapEggRange = Common::Rect32();
	}
}

void SnapProcess::clearEggs() {
	_snapEggs.clear();
	_currentSnapEgg = 0;
	_currentSnapEggRange = Common::Rect32();
}


bool SnapProcess::isNpcInRangeOfCurrentEgg() const {
	if (!_currentSnapEgg)
		return false;

	const Actor *a = getControlledActor();
	const Item *currentegg = getItem(_currentSnapEgg);

	if (!a || !currentegg)
		return false;
#ifdef TEMPLAR
	if (!ConfMan.getBool("camera_on_player"))
		return cruInSnapRange(_currentSnapEggRange, currentegg->getZ(), a);
#endif

	int32 axd, ayd, azd;
	Point3 pta = a->getLocation();
	a->getFootpadWorld(axd, ayd, azd);
	Point3 pte = currentegg->getLocation();

	Common::Rect32 arect(pta.x, pta.y, pta.x + axd, pta.y + ayd);

	if (!_currentSnapEggRange.intersects(arect))
		return false;
	if (pta.z > pte.z + 0x30 || pta.z < pte.z - 0x30)
		return false;

	return true;
}

void SnapProcess::getSnapEggRange(const Item *item, Common::Rect32 &rect) const {
	assert(item);
	uint16 qhi = ((item->getQuality() >> 8) & 0xff);
	// Interpreting the values as *signed* char here is deliberate.
	int32 xoff = static_cast<int8>(item->getMapNum()) * 0x0020;
	int32 yoff = static_cast<int8>(item->getNpcNum()) * 0x0020;
	int32 xrange = (qhi >> 4) * 0x20;
	int32 yrange = (qhi & 0xf) * 0x20;

	Point3 pt = item->getLocation();

	rect.left = pt.x - xrange + xoff;
	rect.top = pt.y - yrange + yoff;
	rect.setWidth(xrange * 2);
	rect.setHeight(yrange * 2);
}

#ifdef TEMPLAR
Common::Rect32 SnapProcess::cruSnapEggRange(const Item *egg) {
	// 1058:0137 in halved units: x +- (qhi >> 4) * 0x20 + (int8)mapNum * 0x20,
	// y the same with (qhi & 0xf) and (int8)npcNum. Doubled here.
	const uint16 qhi = (egg->getQuality() >> 8) & 0xff;
	const int32 xoff = static_cast<int8>(egg->getMapNum()) * 0x40;
	const int32 yoff = static_cast<int8>(egg->getNpcNum()) * 0x40;
	const int32 xrange = (qhi >> 4) * 0x40;
	const int32 yrange = (qhi & 0xf) * 0x40;
	const Point3 pt = egg->getLocation();
	Common::Rect32 r;
	r.left = pt.x - xrange + xoff;
	r.top = pt.y - yrange + yoff;
	r.right = pt.x + xrange + xoff;
	r.bottom = pt.y + yrange + yoff;
	return r;
}

bool SnapProcess::cruInSnapRange(const Common::Rect32 &r, int32 eggZ, const Item *actor) {
	// 1058:037e: x >= left && x - xd + 1 <= right (halved units), same
	// for y; out of range if the actor's z is more than 0x30 from the egg's.
	int32 axd, ayd, azd;
	const Point3 pta = actor->getLocation();
	actor->getFootpadWorld(axd, ayd, azd);
	if (pta.x < r.left || pta.x - axd >= r.right)
		return false;
	if (pta.y < r.top || pta.y - ayd >= r.bottom)
		return false;
	return pta.z <= eggZ + 0x30 && pta.z >= eggZ - 0x30;
}
#endif

void SnapProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);

	ws->writeUint16LE(_currentSnapEgg);
	ws->writeUint16LE(_snapEggs.size());
	for (const auto &eggId : _snapEggs) {
		ws->writeUint16LE(eggId);
	}
}

bool SnapProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;

	_currentSnapEgg = rs->readUint16LE();
	uint16 numeggs = rs->readUint16LE();
	for (int i = 0; i < numeggs; i++) {
		_snapEggs.push_back(rs->readUint16LE());
	}

	_type = 1; // should be persistent but older savegames may not know that.

	return true;
}

SnapProcess *SnapProcess::get_instance() {
	return _instance;
}


} // End of namespace Ultima8
} // End of namespace Ultima
