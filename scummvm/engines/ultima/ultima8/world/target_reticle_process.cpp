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


#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/gumps/message_box_gump.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/target_reticle_process.h"
#include "ultima/ultima8/world/sprite_process.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/gfx/shape_info.h"
#ifdef TEMPLAR
#include "game/templar-search.h"
#include "game/combat-logic.h"
#include "game/weapon-tweaks.h"
#include "common/config-manager.h"
#include "ultima/ultima8/world/fire_type.h"
#include "ultima/ultima8/world/weapon_info.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/actors/anim_action.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#endif

namespace Ultima {
namespace Ultima8 {

TargetReticleProcess *TargetReticleProcess::_instance = nullptr;
#ifdef TEMPLAR
double TargetReticleProcess::_templarChance = 1.0;
int TargetReticleProcess::_templarTargetPct = 100;
double TargetReticleProcess::_templarDrawPct = 100.0;
uint32 TargetReticleProcess::_templarLastTick = 0;
#endif

DEFINE_RUNTIME_CLASSTYPE_CODE(TargetReticleProcess)

TargetReticleProcess::TargetReticleProcess() : Process(), _reticleEnabled(true),
		_lastUpdate(0), _reticleSpriteProcess(0), _lastTargetDir(dir_current), _lastTargetItem(0),
		_reticleStyle(0) {
	_instance = this;
	_type = 1; // persistent
	if (GAME_IS_REGRET)
		_reticleStyle = 3;
}

TargetReticleProcess::~TargetReticleProcess() {
	if (_instance == this)
		_instance = nullptr;
}

void TargetReticleProcess::run() {
	Kernel *kernel = Kernel::get_instance();
	assert(kernel);
	uint32 frameno = kernel->getFrameNum();
	Actor *mainactor = getControlledActor();
	Process *spriteProc = nullptr;
	if (_reticleSpriteProcess != 0) {
		spriteProc = kernel->getProcess(_reticleSpriteProcess);
	}

#ifdef TEMPLAR
	// AUTO AIM off: no lock-on, so no reticle either (Illuminerdi).
	if (!Templar::autoAim())
		_lastTargetItem = 0;
	if (!_reticleEnabled || (mainactor && !mainactor->isInCombat()) || !mainactor || !Templar::autoAim()) {
#else
	if (!_reticleEnabled || (mainactor && !mainactor->isInCombat()) || !mainactor) {
#endif
		// Reticle not enabled, actor not in combat, or actor is gone.
		if (spriteProc) {
			spriteProc->terminate();
		}
		_reticleSpriteProcess = 0;
		return;
	}

	if (_reticleSpriteProcess && (!spriteProc || spriteProc->is_terminated())) {
		// The sprite proc has finished but the target is still valid - replace
		// with one that just holds the last frame.
		Item *target = getItem(_lastTargetItem);
		if (target)
			putTargetReticleOnItem(target, true);
	}

#ifdef TEMPLAR
	updateAccuracySize();
#endif

	if (frameno - _lastUpdate < 2 * Kernel::FRAMES_PER_SECOND) {
		return;
	}

	bool changed = findTargetItem();
	if (spriteProc && changed) {
		// Terminate the old process.
		spriteProc->terminate();
	}
	_lastUpdate = frameno;
}

bool TargetReticleProcess::findTargetItem() {
	Actor *mainactor = getControlledActor();
	CurrentMap *currentmap = World::get_instance()->getCurrentMap();
	bool changed = false;

	if (!mainactor || !currentmap)
		return false;

	Direction dir = mainactor->getDir();

	Point3 pt = mainactor->getLocation();

	Item *item = currentmap->findBestTargetItem(pt.x, pt.y, pt.z, dir, dirmode_16dirs);
#ifdef TEMPLAR
	// Templar: as the DOS original, no reticle on a target the Silencer
	// couldn't shoot from where he stands (CRUSADER.EXE 1130:0459 calls the
	// fire-distance check, 1128:1755, before it places the reticle), nor on
	// one further than 0x400 away in the original's units (x and y halved;
	// 1120:0158, the target picker). Without this the reticle found turrets
	// still hidden behind wall panels and other targets out of sight.
	if (item) {
		const Point3 ipt = item->getLocation();
		const int dist = MAX(MAX(abs(pt.x / 2 - ipt.x / 2), abs(pt.y / 2 - ipt.y / 2)), abs(pt.z - ipt.z));
		if (dist > 0x400 || !mainactor->fireDistance(item, dir, 0, 0, 0))
			item = nullptr;
	}
#endif

	if (item && item->getObjId() != _lastTargetItem) {
		Item *lastItem = getItem(_lastTargetItem);
		if (lastItem)
			lastItem->clearExtFlag(Item::EXT_TARGET);
		putTargetReticleOnItem(item, false);
		_lastTargetDir = dir;
		changed = true;
	} else if (!item) {
		if (_lastTargetItem) {
			debug("New reticle target: NONE");
			Item *lastItem = getItem(_lastTargetItem);
			if (lastItem)
				lastItem->clearExtFlag(Item::EXT_TARGET);
		}
		clearSprite();
		changed = true;
	}
	// else, already targeting the right thing. do nothing.
	return changed;
}

void TargetReticleProcess::avatarMoved() {
	_lastUpdate = 0;
}

#ifdef TEMPLAR
// Where the DOS original puts the reticle on an item (CRUSADER.EXE 1130:0459
// when it picks a target, the same sums in 10a0:1531 when the target moves):
// the item's corner, moved back half a footpad along its longer side only,
// and raised to about two thirds of an actor's height (less for other items).
Point3 TargetReticleProcess::getReticlePoint(const Item *item) {
	Point3 pt = item->getLocation();
	const ShapeInfo *si = item->getShapeInfo();
	if (!si)
		return pt;

	int zfp = si->_z;
	if (zfp >= 4)
		zfp = zfp / 2 + 1;
	else if (zfp > 1)
		zfp = zfp / 2;
	const uint16 id = item->getObjId();
	if (id == 0 || id > 0xff) {
		// not an NPC
		if (zfp >= 2)
			zfp -= 2;
		else
			zfp = 0;
	}
	pt.z = (pt.z + zfp * 8) & 0xff;

	if (si->_y < si->_x)
		pt.x -= (si->_x >> 1) * 16;
	else if (si->_x < si->_y)
		pt.y -= (si->_y >> 1) * 16;
	return pt;
}
#endif

#ifdef TEMPLAR
// Where the Silencer's gun is when he fires as he stands now: the first
// attack frame of his fire animation for his facing (as Item::fireDistance).
static Point3 gunPoint(const Actor *a) {
	Point3 pt = a->getLocation();
	const bool kneeling = a->isKneeling();
	bool smallwpn = true;
	const Item *wpn = getItem(a->getActiveWeapon());
	if (wpn && wpn->getShapeInfo() && wpn->getShapeInfo()->_weaponInfo)
		smallwpn = wpn->getShapeInfo()->_weaponInfo->_small;
	const bool ma = dynamic_cast<const MainActor *>(a) != nullptr;
	Animation::Sequence anim;
	if (kneeling)
		anim = smallwpn ? Animation::kneelAndFireSmallWeapon : Animation::kneelAndFireLargeWeapon;
	else
		anim = (smallwpn || !ma) ? Animation::fireSmallWeapon : Animation::fireLargeWeapon;
	const AnimAction *action = GameData::get_instance()->getMainShapes()->getAnim(a->getShape(), static_cast<int32>(anim));
	const unsigned int nframes = action ? action->getSize() : 0;
	for (unsigned int i = 0; i < nframes; i++) {
		const AnimFrame &frame = action->getFrame(a->getDir(), i);
		if (frame.is_cruattack()) {
			pt.x += frame.cru_attackx();
			pt.y += frame.cru_attacky();
			pt.z += frame.cru_attackz();
			return pt;
		}
	}
	// No attack frame: about chest height.
	pt.z += kneeling ? 24 : 40;
	return pt;
}

double TargetReticleProcess::hitChance(const Actor *shooter, const Item *target) {
	if (!shooter || !target)
		return 1.0;
	const Item *wpn = getItem(shooter->getActiveWeapon());
	const ShapeInfo *wsi = wpn ? wpn->getShapeInfo() : nullptr;
	if (!wsi || !wsi->_weaponInfo)
		return 1.0;
	const int firetype = wsi->_weaponInfo->_damageType;
	const FireType *ft = GameData::get_instance()->getFireType(firetype);
	if (!ft)
		return 1.0;

	// As Item::fireWeapon and SuperSpriteProcess: aim at the target point,
	// spread by the distance from the gun to it.
	const Point3 g = gunPoint(shooter);
	const Point3 t = target->getTargetPointForAttackerZ(shooter->getZ());
	const int dist = g.maxDistXYZ(t);
	int uncapped = Templar::playerShotSpreadUncapped(dist, firetype, ft->getAccurate(), shooter->isKneeling(),
	                                                 ConfMan.getInt("crouch_aim_bonus"));
	if (Templar::preciseAim())
		uncapped = Templar::preciseAimSpread(uncapped, firetype);
	const int rxy = uncapped > 0x50 ? 0x50 : uncapped;
	const int rz = Templar::shotSpreadZ(uncapped);

	int32 fx, fy, fz;
	target->getFootpadWorld(fx, fy, fz);
	const Point3 loc = target->getLocation();
	const int lo[3] = { loc.x - fx, loc.y - fy, loc.z };
	const int hi[3] = { loc.x, loc.y, loc.z + fz };
	const int start[3] = { g.x, g.y, g.z };
	const int aim[3] = { t.x, t.y, t.z };
	return Templar::shotHitChance(start, aim, rxy, rz, lo, hi);
}

bool TargetReticleProcess::modernShape() {
	return GAME_IS_REMORSE && ConfMan.getBool("reticle_modern_shape");
}

int TargetReticleProcess::getDrawSizePct() {
	if (!GAME_IS_REMORSE || !ConfMan.getBool("reticle_accuracy"))
		return -1;
	return (int)(_templarDrawPct + 0.5);
}

void TargetReticleProcess::updateAccuracySize() {
	const uint32 tick = Kernel::get_instance()->getTickNum();
	const uint32 dt = _templarLastTick && tick > _templarLastTick ? tick - _templarLastTick : 0;
	_templarLastTick = tick;

	const Item *target = getItem(_lastTargetItem);
	const Actor *mainactor = getControlledActor();
	if (!target || !_reticleSpriteProcess) {
		// Nothing shown: the next reticle starts at its own size.
		_templarChance = 1.0;
		_templarTargetPct = -1;
		return;
	}
	const int minPct = CLIP(ConfMan.getInt("reticle_min_size"), Templar::kReticleMinPctLow, 100);
	const int maxPct = CLIP(ConfMan.getInt("reticle_max_size"), 100, Templar::kReticleMaxPctHigh);
	_templarChance = hitChance(mainactor, target);
	const int want = Templar::reticleSizePct(_templarChance, minPct, maxPct, ConfMan.getInt("reticle_max_at"));
	if (_templarTargetPct < 0 || dt == 0 || dt > 30) {
		// A new reticle: start at the right size (the lock-on plays there).
		_templarDrawPct = want;
	} else {
		// Ease toward it, about two thirds of the way in 0.1 s (6 ticks),
		// so it breathes with distance instead of twitching.
		const double k = 1.0 - pow(1.0 / 3.0, dt / 6.0);
		_templarDrawPct += (want - _templarDrawPct) * k;
		if (fabs(want - _templarDrawPct) < 0.5)
			_templarDrawPct = want;
	}
	_templarTargetPct = want;
}
#endif

void TargetReticleProcess::putTargetReticleOnItem(Item *item, bool only_last_frame) {
#ifdef TEMPLAR
	const Point3 pt = getReticlePoint(item);
#else
	// TODO: the game does a bunch of other maths here to pick the right location.
	// This is an over-simplification and is usually too high so it's
	// hacked a little lower.
	Point3 pt = item->getCentre();
	pt.z -= 8;
#endif

#ifdef TEMPLAR
	// Templar's accuracy reticle shows its size from the start, with no
	// lock-on (Illuminerdi: the size alone tells how good the shot is). The original
	// lock-on plays frames 0-5 once, 10 ticks each (1130:0459), then holds 5.
	if (GAME_IS_REMORSE && ConfMan.getBool("reticle_accuracy"))
		only_last_frame = true;
#endif
	Process *p;
	const int first_frame = _reticleStyle * 6;
	const int last_frame = first_frame + 5;
	if (!only_last_frame)
		p = new SpriteProcess(0x59a, first_frame, last_frame, 1, 10, pt.x, pt.y, pt.z, false);
	else
		p = new SpriteProcess(0x59a, last_frame, last_frame, 1, 1000, pt.x, pt.y, pt.z, false);

	_reticleSpriteProcess = Kernel::get_instance()->addProcess(p);
	_lastTargetItem = item->getObjId();
	item->setExtFlag(Item::EXT_TARGET);
	debug("New reticle target: %d (%d, %d, %d)", _lastTargetItem, pt.x, pt.y, pt.z);
#ifdef TEMPLAR
	Templar::logEvent("reticle on %u shape 0x%X at %d %d %d", _lastTargetItem, item->getShape(), pt.x, pt.y, pt.z);
#endif
}

void TargetReticleProcess::itemMoved(Item *item) {
	assert(item);
	if (!_reticleSpriteProcess || item->getObjId() != _lastTargetItem) {
		clearSprite();
		return;
	}

#ifdef TEMPLAR
	const Point3 pt = getReticlePoint(item);
#else
	Point3 pt = item->getCentre();
#endif

	Actor *mainactor = getControlledActor();
	int actordir = -1;
	int dirtoitem = -2;
	if (mainactor) {
		actordir = mainactor->getDir();
		dirtoitem = mainactor->getDirToItemCentre(*item);
	}

	SpriteProcess *spriteproc = dynamic_cast<SpriteProcess *>(Kernel::get_instance()->getProcess(_reticleSpriteProcess));

	if (spriteproc) {
		if (actordir != _lastTargetDir || dirtoitem != _lastTargetDir) {
			spriteproc->terminate();
			_reticleSpriteProcess = 0;
			clearSprite();
		} else {
			spriteproc->move(pt.x, pt.y, pt.z);
		}
	}
}

void TargetReticleProcess::clearSprite() {
	_reticleSpriteProcess = 0;
	if (_lastTargetItem) {
		Item *item = getItem(_lastTargetItem);
		if (item) {
			item->clearExtFlag(Item::EXT_TARGET);
		}
	}
	_lastTargetItem = 0;
	_lastTargetDir = dir_current;
}

void TargetReticleProcess::toggle() {
	bool newstate = !getEnabled();
	Common::String msg = newstate ? _TL_("TARGETING RETICLE ACTIVE") : _TL_("TARGETING RETICLE INACTIVE");
	MessageBoxGump::Show("", msg, TEX32_PACK_RGB(0x70, 0x70, 0x70));
	setEnabled(newstate);
}

void TargetReticleProcess::toggleReticleStyle() {
	if (GAME_IS_REMORSE) {
		_reticleStyle = 0;
		return;
	}

	_reticleStyle++;
	if (_reticleStyle >= 4)
		_reticleStyle = 0;
}

void TargetReticleProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);

	ws->writeByte(_reticleEnabled ? 1 : 0);
	ws->writeUint32LE(_lastUpdate);
	ws->writeUint16LE(_reticleSpriteProcess);
	ws->writeByte(_lastTargetDir);
	ws->writeUint16LE(_lastTargetItem);
	if (GAME_IS_REGRET)
		ws->writeUint16LE(_reticleStyle);
}

bool TargetReticleProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;

	_reticleEnabled = (rs->readByte() != 0);
	_lastUpdate = rs->readUint32LE();
	_reticleSpriteProcess = rs->readUint16LE();
	_lastTargetDir = static_cast<Direction>(rs->readByte());
	_lastTargetItem = rs->readUint16LE();
	if (GAME_IS_REGRET)
		_reticleStyle = rs->readUint16LE();

	_type = 1; // should be persistent but older savegames may not know that.

	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
