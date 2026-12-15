/* Templar: No Misgivings
 *
 * Checks the minimap's room finding (src/game/map-rooms-logic.h) on small
 * made-up floor plans: rooms split by walls, doors joining them, rooms with
 * no way in left out, and the walls drawn with them. Prints "FAIL ..."
 * lines and exits 1 on a failure.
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

#include "game/map-rooms-logic.h"

#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

using namespace Templar;

static int g_failures = 0;

static void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		g_failures++;
}

// A floor plan: '.' floor, '#' wall, 'D' door, ' ' nothing, '@' floor he
// stood on (a seed).
struct Plan {
	int w = 0, h = 0;
	std::vector<uint8_t> cells;
	std::vector<int> seeds;
	explicit Plan(const char *const *rows) {
		for (h = 0; rows[h]; h++)
			w = (int)strlen(rows[0]);
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const char c = rows[y][x];
				cells.push_back(c == '.' || c == '@' ? kRoomFloor : c == 'D' ? kRoomDoor : kRoomBlock);
				if (c == '@')
					seeds.push_back(y * w + x);
			}
	}
	int at(int x, int y) const { return y * w + x; }
};

static bool shown(const RoomMap &m, int x, int y) {
	const int r = m.room[y * m.w + x];
	return r >= 0 && m.visible[r];
}

static void testWallsSplitRooms() {
	static const char *const rows[] = {
		"#########",
		"#@..#...#",
		"#...#...#",
		"#########",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	check(m.count == 2, "a wall splits the floor into two rooms");
	markReachable(m, p.seeds, false);
	check(shown(m, 2, 2), "the room he stands in is shown");
	check(!shown(m, 6, 1), "a room with no way in is left out");
}

static void testDoorJoins() {
	static const char *const rows[] = {
		"###########",
		"#@..D...#.#",
		"#...#...#.#",
		"###########",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	check(m.count == 3, "three rooms");
	check(m.region[m.room[p.at(1, 1)]] == m.region[m.room[p.at(6, 1)]], "a door puts the rooms on both sides in one region");
	markReachable(m, p.seeds, false);
	check(shown(m, 6, 2), "the room behind a shut door counts as reachable");
	check(!shown(m, 9, 1), "the strip behind the far wall is not");
}

static void testDoorChains() {
	// A sliding wall panel into a hidden alcove, reached through another room.
	static const char *const rows[] = {
		"#############",
		"#@..D...D..##",
		"#...#...#..##",
		"#########..##",
		"#############",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	markReachable(m, p.seeds, false);
	check(shown(m, 10, 3), "rooms two doors away are reachable");
}

static void testSeedsOffFloor() {
	// He stands on a crate: the cell under him isn't floor, the rooms next to it count.
	static const char *const rows[] = {
		"#######",
		"#..#..#",
		"#..#..#",
		"#######",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	std::vector<int> seeds = { p.at(3, 1) }; // on the wall between them
	markReachable(m, seeds, false);
	check(shown(m, 1, 1) && shown(m, 5, 2), "a seed on a wall cell counts for the rooms beside it");
	markReachable(m, std::vector<int>(), false);
	check(!shown(m, 1, 1) && !shown(m, 5, 1), "with no seeds nothing is reachable");
}

static void testEdgeOpen() {
	static const char *const rows[] = {
		"#####...",
		"#@..#...",
		"#####...",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	markReachable(m, p.seeds, false);
	check(!shown(m, 6, 1), "closed area: a room past the edge with no seed is hidden");
	markReachable(m, p.seeds, true);
	check(shown(m, 6, 1), "open edge: a room running off the area counts as reachable");
}

static void testRoomNear() {
	static const char *const rows[] = {
		"#####",
		"#...#",
		"#####",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	check(roomNear(m, 2, 1, 0) == 0, "roomNear finds the room under a floor cell");
	check(roomNear(m, 2, 0, 1) == 0, "roomNear finds it from the wall beside it");
	check(roomNear(m, 2, 0, 0) == -1, "radius 0 on a wall finds nothing");
}

static void testShowMask() {
	static const char *const rows[] = {
		"##########",
		"#@.#    #.",
		"#..#    #.",
		"##########",
		nullptr };
	Plan p(rows);
	RoomMap m;
	labelRooms(p.cells.data(), p.w, p.h, m);
	markReachable(m, p.seeds, false);
	std::vector<uint8_t> show;
	roomShowMask(m, 2, show);
	check(show[p.at(3, 1)] && show[p.at(0, 0)], "walls round a shown room are drawn");
	check(!show[p.at(8, 1)] && !show[p.at(9, 1)], "a hidden room and the wall only it borders are not");
	check(show[p.at(4, 1)], "non-floor within the pad of a shown room is drawn");
	check(!show[p.at(5, 1)], "...and not further out");
	m.visible[m.room[p.at(1, 1)]] = 0;
	roomShowMask(m, 2, show);
	check(!show[p.at(1, 1)] && !show[p.at(3, 1)], "hiding a room by hand takes its walls with it");
}

// A row of cells for the walking checks: per cell, the height of its floor
// (-1: none) and, optionally, a solid span in it.
struct Row {
	WalkGrid g;
	explicit Row(const std::vector<int> &floors) {
		g.reset((int)floors.size(), 1);
		for (size_t i = 0; i < floors.size(); i++)
			if (floors[i] >= 0)
				g.addSurface((int)i, floors[i]);
	}
	bool reaches(int from, int fromZ, int to, int toZ) const {
		std::vector<uint8_t> reached;
		walkReach(g, { { from, fromZ } }, WalkRules(), reached);
		return reachedBetween(g, reached, to, toZ, toZ);
	}
};

static void testWalking() {
	{
		Row r({ 0, 0, 0, 0 });
		check(r.reaches(0, 0, 3, 0), "walk: along a floor");
		r.g.addBlock(2, 0, 96);
		r.g.addSurface(2, 96);
		check(!r.reaches(0, 0, 3, 0), "walk: a wall stops him");
		check(!r.reaches(0, 0, 2, 96), "walk: and he can't climb onto it");
	}
	{
		Row r({ 0, 16, 32, 48, 64, 64 });
		for (int i = 1; i <= 4; i++)
			r.g.addBlock(i, 0, 16 * i);
		check(r.reaches(0, 0, 5, 64), "walk: up a flight of steps");
	}
	{
		Row r({ 0, 48, 0 });
		r.g.addBlock(1, 0, 48);
		check(!r.reaches(0, 0, 2, 0), "walk: a railing stops him");
	}
	{
		Row r({ 64, 64, 0, 0 });
		check(r.reaches(0, 64, 3, 0), "walk: he drops off a catwalk to the floor");
		check(!r.reaches(3, 0, 0, 64), "walk: but can't get back up there");
	}
	{
		Row r({ 64, 64, -1, -1, 64, 64 });
		check(r.reaches(0, 64, 5, 64), "walk: he jumps a two-cell gap");
		Row wide({ 64, 64, -1, -1, -1, 64 });
		check(!wide.reaches(0, 64, 5, 64), "walk: but not a three-cell one");
	}
	{
		Row r({ 0, 0, 88 });
		r.g.addSurface(1, 88);
		check(r.reaches(0, 0, 2, 88), "walk: up a lift (a floor straight above, nothing in between)");
		r.g.addBlock(1, 80, 88);
		check(!r.reaches(0, 0, 2, 88), "walk: not through a solid floor");
	}
	{
		Row r({ 0, 0, 0 });
		r.g.addBlock(1, 40, 100);
		check(!r.reaches(0, 0, 2, 0), "walk: no room under a low beam");
		r.g.addBlock(1, 0, 2);
		check(!r.g.clear(1, 0, 0, 80), "walk: blocks that touch merge");
	}
}

// The cells a set of wall boxes and their joins cover (a cell counts when
// half of it is covered), as rows of '#' and '.', cells of 32 units from 0,0.
static std::vector<std::string> wallCells(const std::vector<WallBox> &walls, int w, int h, int32_t maxGap) {
	std::vector<WallBox> all = walls, joins;
	joinWallEnds(walls, maxGap, 32, joins);
	all.insert(all.end(), joins.begin(), joins.end());
	std::vector<std::string> rows(h, std::string(w, '.'));
	for (const WallBox &b : all)
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const int32_t ox = std::min(b.x1, x * 32 + 32) - std::max(b.x0, x * 32);
				const int32_t oy = std::min(b.y1, y * 32 + 32) - std::max(b.y0, y * 32);
				if (ox >= 16 && oy >= 16)
					rows[y][x] = '#';
			}
	return rows;
}

static void testWallJoins() {
	{
		// The corner of an alcove in mission 1: a wall along x stops 32 short
		// of a wall along y (a picture covers the gap in the game).
		const std::vector<WallBox> walls = { { 0, 0, 96, 32, 0, 96 }, { 128, 32, 160, 160, 0, 96 } };
		const std::vector<std::string> got = wallCells(walls, 6, 6, 96);
		check(got[0] == "#####.", "joins: the corner of an L is closed and drawn");
		check(got[1] == "....#." && got[4] == "....#.", "joins: nothing else is added");
	}
	{
		// Two sections of one wall with a 64-unit slot between them.
		const std::vector<WallBox> walls = { { 0, 0, 64, 32, 0, 96 }, { 128, 0, 192, 32, 0, 96 } };
		check(wallCells(walls, 6, 2, 96)[0] == "######", "joins: a slot narrower than him is closed");
		check(wallCells(walls, 6, 2, 64)[0] == "##..##", "joins: but not one as wide as the gap allowed");
	}
	{
		// A doorway as wide as he is stays open.
		const std::vector<WallBox> walls = { { 0, 0, 64, 32, 0, 96 }, { 160, 0, 224, 32, 0, 96 } };
		check(wallCells(walls, 7, 1, 96)[0] == "##...##", "joins: a doorway he fits through stays open");
	}
	{
		// A wall ending short of the side of another (a T): only its end is carried on.
		const std::vector<WallBox> walls = { { 0, 64, 96, 96, 0, 96 }, { 128, 0, 160, 192, 0, 96 } };
		const std::vector<std::string> got = wallCells(walls, 6, 6, 96);
		check(got[2] == "#####." && got[0] == "....#." && got[5] == "....#.", "joins: a T is closed");
	}
	{
		// Walls at different heights (a low wall under a high one) aren't joined.
		const std::vector<WallBox> walls = { { 0, 0, 96, 32, 0, 96 }, { 128, 0, 224, 32, 200, 296 } };
		check(wallCells(walls, 7, 1, 96)[0] == "###.###", "joins: not walls at other heights");
	}
}

static void testFloorBand() {
	// A way round over a platform higher up (as over the roof of a turret
	// alcove in mission 1) doesn't count when the walk keeps below the top
	// of his floor.
	WalkGrid g;
	g.reset(5, 1);
	g.addSurface(0, 0);
	g.addSurface(1, 0);
	g.addSurface(1, 104); // a platform with open air under it: a "lift" up
	g.addSurface(2, 104);
	g.addSurface(3, 104);
	g.addSurface(3, 0);
	g.addSurface(4, 0);
	g.addBlock(2, 0, 104); // the wall under the platform
	std::vector<uint8_t> reached;
	walkReach(g, { { 0, 0 } }, WalkRules(), reached);
	check(reachedBetween(g, reached, 4, 0, 0), "floor band: with no band he gets over the platform");
	WalkRules rules;
	rules.zMax = 80; // his floor at 0, steps up to 80
	walkReach(g, { { 0, 0 } }, rules, reached);
	check(!reachedBetween(g, reached, 4, 0, 0), "floor band: kept below the platform he doesn't");
	check(reachedBetween(g, reached, 1, 0, 0), "floor band: but still walks his own floor");
}

int main() {
	testWallJoins();
	testFloorBand();
	testWallsSplitRooms();
	testDoorJoins();
	testDoorChains();
	testSeedsOffFloor();
	testEdgeOpen();
	testRoomNear();
	testShowMask();
	testWalking();
	if (g_failures)
		printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
