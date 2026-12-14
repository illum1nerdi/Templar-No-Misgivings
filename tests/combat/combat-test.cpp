/* Templar: No Misgivings
 *
 * Checks the shot spread rules (src/game/combat-logic.h): the original's
 * dodge windows by Crusader action number (CRUSADER.EXE 10e8:0252) and the
 * crouched aim bonus. Prints "FAIL ..." lines and exits 1 on a failure.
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

#include "game/combat-logic.h"

#include <stdio.h>

using namespace Templar;

static int g_fails = 0;

static void expectWindow(int action, bool has, int ticks, int factor) {
	int t = -1, f = -1;
	const bool got = dodgeWindowForAction(action, t, f);
	if (got != has || (has && (t != ticks || f != factor))) {
		printf("FAIL dodge window for action 0x%02x: got %d %d/%d, want %d %d/%d\n",
		       action, got, t, f, has, ticks, factor);
		g_fails++;
	}
}

static void expectSpread(int spread, int pct, int want) {
	const int got = crouchedAimSpread(spread, pct);
	if (got != want) {
		printf("FAIL crouched spread %d at +%d%%: got %d, want %d\n", spread, pct, got, want);
		g_fails++;
	}
}

int main() {
	// The full table from 10e8:0252; every other action opens no window.
	const int f3long[] = { 0x01, 0x02 };
	const int f2long[] = { 0x03, 0x17, 0x18, 0x19, 0x22, 0x23, 0x26, 0x27, 0x38, 0x3a, 0x3d, 0x3e };
	const int slides[] = { 0x1c, 0x1d };
	const int kneels[] = { 0x28, 0x29 };
	bool listed[256] = {};
	for (int a : f3long) { expectWindow(a, true, 120, 3); listed[a] = true; }
	for (int a : f2long) { expectWindow(a, true, 120, 2); listed[a] = true; }
	for (int a : slides) { expectWindow(a, true, 60, 3); listed[a] = true; }
	for (int a : kneels) { expectWindow(a, true, 75, 3); listed[a] = true; }
	for (int a = 0; a < 256; a++)
		if (!listed[a])
			expectWindow(a, false, 0, 0);

	// Crouched aim: spread / (1 + pct/100), 0 = the original, clamped to 0..200.
	expectSpread(30, 0, 30);
	expectSpread(30, 25, 24);
	expectSpread(30, 50, 20);
	expectSpread(30, 100, 15);
	expectSpread(30, 200, 10);
	expectSpread(30, 400, 10);
	expectSpread(30, -50, 30);
	expectSpread(0, 50, 0);
	expectSpread(80, 50, 53);

	printf("combat: %s\n", g_fails ? "failed" : "ok");
	return g_fails ? 1 : 0;
}
