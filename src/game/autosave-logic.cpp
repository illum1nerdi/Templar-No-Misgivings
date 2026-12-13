/* Templar: No Misgivings
 *
 * Rotating autosaves: timing and slot rotation (see autosave-logic.h).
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

#include "game/autosave-logic.h"

namespace Templar {

void AutosaveTimer::reset() {
	_started = false;
	_played = 0;
	_hurt = false;
	_safe = false;
}

bool AutosaveTimer::update(const AutosaveFrame &f, uint32_t periodTicks) {
	if (!_started) {
		_started = true;
		_lastTick = f.tick;
		_lastHp = f.hp;
	}
	// Ticks only move while the game runs; a load can take them back.
	if (f.tick > _lastTick && !f.paused) {
		const uint32_t d = f.tick - _lastTick;
		if (d < 60 * 60) // more than a minute in one frame is a jump, not play
			_played += d;
	}
	_lastTick = f.tick;

	if (f.hp < _lastHp) {
		_hurt = true;
		_hurtTick = f.tick;
	}
	_lastHp = f.hp;
	if (_hurt && (f.tick < _hurtTick || f.tick - _hurtTick >= kAutosaveHurtQuietTicks))
		_hurt = false;

	_safe = f.canSave && !f.paused && !f.falling && !_hurt && f.hp > 0;
	if (periodTicks == 0 || _played < periodTicks || !_safe)
		return false;
	_played = 0;
	return true;
}

int rotateAutosaves(AutosaveSlots &slots) {
	const int last = kAutosaveFirstSlot + kAutosaveCount - 1;
	if (slots.exists(last))
		slots.remove(last);
	for (int s = last - 1; s >= kAutosaveFirstSlot; s--)
		if (slots.exists(s))
			slots.rename(s, s + 1);
	return kAutosaveFirstSlot;
}

} // End of namespace Templar
