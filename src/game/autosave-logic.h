/* Templar: No Misgivings
 *
 * Rotating autosaves, the part with no engine in it (tests/autosave checks it):
 * when an autosave is due, and the slots shift along.
 *
 * The game keeps kAutosaveCount autosaves in their own slots, out of reach of
 * the Save menu. Every autosave_minutes of play (game time: menus, movies and
 * pauses don't count) a new one goes into the first slot; the one there moves
 * to the second, the second to the third, and the oldest is dropped.
 *
 * A due autosave waits for a safe moment: the game must allow saving (no
 * movie, cutscene or stasis, the Silencer alive), the kernel must be running
 * (no menu), the Silencer must not be falling and must not have been hurt in
 * the last few seconds. It is taken at the first frame that is safe.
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

#ifndef TEMPLAR_GAME_AUTOSAVE_LOGIC_H
#define TEMPLAR_GAME_AUTOSAVE_LOGIC_H

#include <stdint.h>

namespace Templar {

/** How many autosaves are kept, and the save slot of the newest. */
static const int kAutosaveCount = 3;
static const int kAutosaveFirstSlot = 100;
/** The autosave number (1 = newest) of a save slot, or 0 for a normal slot. */
inline int autosaveIndex(int slot) {
	return slot >= kAutosaveFirstSlot && slot < kAutosaveFirstSlot + kAutosaveCount ? slot - kAutosaveFirstSlot + 1 : 0;
}

/** Game ticks (60 a second) the Silencer must go unhurt before an autosave. */
static const uint32_t kAutosaveHurtQuietTicks = 5 * 60;

/** What the game looks like this frame. */
struct AutosaveFrame {
	uint32_t tick;     // the kernel's tick count (it goes back on a load)
	bool canSave;      // the engine allows saving (no movie, cutscene, stasis; alive)
	bool paused;       // the kernel is paused (a menu is open)
	bool falling;      // the Silencer is falling
	int hp;            // the Silencer's hit points
};

class AutosaveTimer {
public:
	/** Start counting again (a new game or a load). */
	void reset();
	/**
	 * Call once a frame. periodTicks is how much play an autosave needs
	 * (0 = autosaves off). Returns true when an autosave should be taken now;
	 * the timer then starts over.
	 */
	bool update(const AutosaveFrame &f, uint32_t periodTicks);
	/** Whether the frame given last was a safe moment to save. */
	bool safeNow() const { return _safe; }
	/** Ticks of play since the last autosave (or reset). */
	uint32_t played() const { return _played; }
	/** Mark an autosave taken by other means (e.g. the app going to the background). */
	void saved() { _played = 0; }

private:
	bool _started = false;
	uint32_t _lastTick = 0;
	uint32_t _played = 0;
	uint32_t _hurtTick = 0;
	bool _hurt = false;
	int _lastHp = 0;
	bool _safe = false;
};

/** The save files, as the rotation needs them (the game's save manager, or a fake in tests). */
class AutosaveSlots {
public:
	virtual ~AutosaveSlots() {}
	virtual bool exists(int slot) = 0;
	virtual bool remove(int slot) = 0;
	virtual bool rename(int fromSlot, int toSlot) = 0;
};

/**
 * Make room in the first autosave slot: drop the oldest autosave and move
 * each of the others one slot along. Returns the slot to save into.
 */
int rotateAutosaves(AutosaveSlots &slots);

} // End of namespace Templar

#endif
