/* Templar: No Misgivings
 *
 * Checks the rotating autosaves' timing and slot rotation
 * (src/game/autosave-logic.h) with made-up frames and an in-memory set of
 * save files. Prints "FAIL ..." lines and exits 1 on a failure.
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

#include <map>
#include <stdio.h>
#include <string>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

class FakeSlots : public AutosaveSlots {
public:
	std::map<int, std::string> files;
	bool exists(int slot) override { return files.count(slot) != 0; }
	bool remove(int slot) override { return files.erase(slot) != 0; }
	bool rename(int from, int to) override {
		if (!files.count(from))
			return false;
		files[to] = files[from];
		files.erase(from);
		return true;
	}
	std::string at(int slot) const {
		auto it = files.find(slot);
		return it == files.end() ? std::string("-") : it->second;
	}
};

// Play a game of n ticks at 2 ticks a frame; returns the ticks autosaves fired at.
struct Game {
	AutosaveTimer timer;
	AutosaveFrame f{0, true, false, false, 100};
	int saves = 0;
	uint32_t lastSaveTick = 0;
	Game() { timer.update(f, 0); } // the first frame, at tick 0
	void run(uint32_t ticks, uint32_t period) {
		for (uint32_t t = 0; t < ticks; t += 2) {
			if (!f.paused)
				f.tick += 2;
			if (timer.update(f, period)) {
				saves++;
				lastSaveTick = f.tick;
			}
		}
	}
};

int main() {
	const uint32_t kMin = 60 * 60; // ticks in a minute
	const uint32_t period = 5 * kMin;

	// Cadence: one autosave every 5 minutes of play.
	{
		Game g;
		g.run(period - 2, period);
		check(g.saves == 0, "no autosave before 5 minutes of play");
		g.run(2, period);
		check(g.saves == 1 && g.lastSaveTick == period, "autosave at 5 minutes");
		g.run(15 * kMin, period);
		check(g.saves == 4, "three more in the next 15 minutes");
	}
	// Off.
	{
		Game g;
		g.run(60 * kMin, 0);
		check(g.saves == 0, "period 0 turns autosaves off");
	}
	// Menus (a paused kernel) don't count as play.
	{
		Game g;
		g.run(3 * kMin, period);
		g.f.paused = true;
		g.run(10 * kMin, period);
		check(g.saves == 0, "time in a menu doesn't count");
		g.f.paused = false;
		g.run(2 * kMin, period);
		check(g.saves == 1, "autosave once play adds up to 5 minutes");
	}
	// A due autosave waits for a safe moment.
	{
		Game g;
		g.f.canSave = false; // a movie
		g.run(6 * kMin, period);
		check(g.saves == 0, "no autosave while the game can't save");
		g.f.canSave = true;
		g.f.falling = true;
		g.run(10, period);
		check(g.saves == 0, "no autosave while falling");
		g.f.falling = false;
		g.run(2, period);
		check(g.saves == 1, "autosave at the first safe frame");
		check(g.timer.played() == 0, "the timer starts over after it");
	}
	// Hurt: wait until he has been unhurt for a few seconds.
	{
		Game g;
		g.run(period - 100, period);
		g.f.hp = 80;
		g.run(200, period);
		check(g.saves == 0, "no autosave right after a hit");
		g.run(kAutosaveHurtQuietTicks, period);
		check(g.saves == 1, "autosave once he's been unhurt for 5 seconds");
		g.f.hp = 0;
		g.run(10 * kMin, period);
		check(g.saves == 1, "no autosave with no hit points");
	}
	// A load takes the tick count back: no autosave from the jump.
	{
		Game g;
		g.run(4 * kMin, period);
		g.timer.reset();
		g.f.tick = 1000;
		g.run(4 * kMin, period);
		check(g.saves == 0, "a load starts the count again");
		g.f.tick += 30 * kMin; // a jump forward isn't play either
		g.run(2, period);
		check(g.saves == 0, "a big jump in ticks isn't play");
	}
	// Rotation: newest in the first slot, the oldest dropped.
	{
		FakeSlots s;
		for (int i = 1; i <= 5; i++) {
			const int slot = rotateAutosaves(s);
			s.files[slot] = "save" + std::to_string(i);
			if (i == 1)
				check(slot == kAutosaveFirstSlot && s.files.size() == 1, "first autosave goes into the first slot");
			if (i == 2)
				check(s.at(100) == "save2" && s.at(101) == "save1" && s.at(102) == "-", "second pushes the first down");
		}
		check(s.at(100) == "save5" && s.at(101) == "save4" && s.at(102) == "save3" && s.files.size() == 3,
		      "three slots: newest first, oldest dropped");
		s.files[5] = "manual";
		rotateAutosaves(s);
		check(s.at(5) == "manual", "the player's own saves are never touched");
		check(autosaveIndex(100) == 1 && autosaveIndex(102) == 3 && autosaveIndex(99) == 0 && autosaveIndex(103) == 0 &&
		      autosaveIndex(1) == 0, "autosave numbers of slots");
	}
	if (g_failures)
		printf("%d check(s) failed\n", g_failures);
	return g_failures ? 1 : 0;
}
