/* Templar: No Misgivings
 *
 * The helmet HUD minimap: a small wireframe map of the rooms around the
 * Silencer, drawn in phosphor green in a corner of the screen, as if it
 * were part of the display inside his helmet.
 *
 * Nothing is drawn from art: each frame the map is rebuilt from the items
 * around him (walls, low obstacles and floors at his height), seen from the
 * same isometric angle as the game, and traced as outlines.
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

// First: it uses the standard library, which ScummVM's headers fence off.
#include "game/map-rooms-logic.h"

#include "ui/minimap-hud.h"
#include "game/quick-items.h"
#include "ui/map-data.h"
#include "ui/map-rooms.h"
#include "game/loadout.h"
#include "ui/templar-ui.h"
#include "platform/zoom.h"
#include "game/pad-controls.h"
#include "common/system.h"

#include "common/config-manager.h"
#include "common/hashmap.h"
#include "common/stream.h"
#include "graphics/managed_surface.h"

#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/gumps/cru_status_gump.h"
#include "ultima/ultima8/gumps/cru_pickup_area_gump.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/misc/direction.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/actors/animation.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/glob_egg.h"
#include "ultima/ultima8/world/map_glob.h"
#include "ultima/ultima8/world/position_info.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item.h"
#include "ultima/ultima8/world/world.h"

#include <limits.h>
#include <math.h>

namespace Templar {

using namespace Ultima::Ultima8;

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

static const char *const kCornerKeys[] = { "top_left", "top_right", "bottom_left", "bottom_right" };
static const char *const kSizeKeys[] = { "small", "medium", "large" };

MinimapSettings minimapSettings() {
	MinimapSettings s;
	s.on = !ConfMan.hasKey("minimap") || ConfMan.getBool("minimap");
	s.corner = kMinimapTopLeft;
	if (ConfMan.hasKey("minimap_corner")) {
		Common::String c = ConfMan.get("minimap_corner");
		c.trim();
		c.toLowercase();
		for (int i = 0; i < 4; i++)
			if (c == kCornerKeys[i])
				s.corner = i;
	}
	s.size = 1;
	if (ConfMan.hasKey("minimap_size")) {
		Common::String c = ConfMan.get("minimap_size");
		c.trim();
		c.toLowercase();
		for (int i = 0; i < 3; i++)
			if (c == kSizeKeys[i])
				s.size = i;
	}
	s.opacity = ConfMan.hasKey("minimap_opacity") ? CLIP(ConfMan.getInt("minimap_opacity"), 20, 100) : 90;
	s.blips = !ConfMan.hasKey("minimap_blips") || ConfMan.getBool("minimap_blips");
	s.fog = !ConfMan.hasKey("minimap_fog") || ConfMan.getBool("minimap_fog");
	return s;
}

const char *minimapCornerKey(int corner) {
	return kCornerKeys[CLIP(corner, 0, 3)];
}

const char *minimapSizeKey(int size) {
	return kSizeKeys[CLIP(size, 0, 2)];
}

void toggleMinimap() {
	ConfMan.setBool("minimap", !minimapSettings().on);
	if (g_saveSettingsHook)
		g_saveSettingsHook();
}

// ---------------------------------------------------------------------------
// Fog of war: the parts of each map the Silencer has seen
// ---------------------------------------------------------------------------
//
// One bit per 32x32 world-unit cell, in blocks of 32x32 cells (1024 world
// units square) that are only allocated once something in them is seen.

const char *const kFogSaveMember = "TPLFOG";
static const uint32 kFogVersion = 1;
static const int kFogCell = 32;
static const int kFogBlockCells = 32;
static const int kFogBlock = kFogCell * kFogBlockCells;

struct FogBlock {
	uint32 rows[kFogBlockCells];
};

static Common::HashMap<uint32, FogBlock> g_fog;

static uint32 fogKey(uint32 map, int bx, int by) {
	return (map << 16) | ((uint32)(by & 0xFF) << 8) | (uint32)(bx & 0xFF);
}

bool fogSeen(uint32 map, int32 wx, int32 wy) {
	if (wx < 0 || wy < 0)
		return false;
	const int bx = wx / kFogBlock, by = wy / kFogBlock;
	if (bx > 0xFF || by > 0xFF)
		return false;
	Common::HashMap<uint32, FogBlock>::const_iterator it = g_fog.find(fogKey(map, bx, by));
	if (it == g_fog.end())
		return false;
	const int cx = (wx % kFogBlock) / kFogCell, cy = (wy % kFogBlock) / kFogCell;
	return (it->_value.rows[cy] >> cx) & 1;
}

void fogMark(uint32 map, int32 wx, int32 wy) {
	if (wx < 0 || wy < 0)
		return;
	const int bx = wx / kFogBlock, by = wy / kFogBlock;
	if (bx > 0xFF || by > 0xFF)
		return;
	const uint32 key = fogKey(map, bx, by);
	Common::HashMap<uint32, FogBlock>::iterator it = g_fog.find(key);
	if (it == g_fog.end()) {
		FogBlock b;
		memset(&b, 0, sizeof(b));
		g_fog[key] = b;
		it = g_fog.find(key);
	}
	const int cx = (wx % kFogBlock) / kFogCell, cy = (wy % kFogBlock) / kFogCell;
	it->_value.rows[cy] |= 1u << cx;
}

void fogReset() {
	g_fog.clear();
}

void fogSave(Common::WriteStream *ws) {
	ws->writeUint32LE(kFogVersion);
	ws->writeUint32LE(g_fog.size());
	for (const auto &b : g_fog) {
		ws->writeUint32LE(b._key);
		for (int i = 0; i < kFogBlockCells; i++)
			ws->writeUint32LE(b._value.rows[i]);
	}
}

void fogLoad(Common::ReadStream *rs) {
	fogReset();
	if (!rs)
		return; // an older save: nothing seen yet
	const uint32 version = rs->readUint32LE();
	if (rs->eos() || version < 1)
		return;
	const uint32 count = rs->readUint32LE();
	for (uint32 n = 0; n < count && !rs->eos() && !rs->err(); n++) {
		const uint32 key = rs->readUint32LE();
		FogBlock b;
		for (int i = 0; i < kFogBlockCells; i++)
			b.rows[i] = rs->readUint32LE();
		if (rs->eos() || rs->err())
			break;
		g_fog[key] = b;
	}
}

// ---------------------------------------------------------------------------
// The gump
// ---------------------------------------------------------------------------

namespace {

// Box sizes in game pixels (small, medium, large), 4:3 like the screen.
const int kBoxW[] = { 128, 168, 224 };
const int kBoxH[] = { 96, 126, 168 };
// World units per minimap pixel along the screen's x axis (the game draws
// 4 per pixel). It follows the size of the game view, so the medium map
// always shows about twice as much as the screen: 32 at 640x480, more when
// the window or zoom shows more of the world.
int mapScale(int viewW) {
	const int k = (viewW * 4 * 2 / kBoxW[1] + 4) / 8 * 8;
	return CLIP(k, 32, 64);
}
// Gap from the screen edges, in the HUD's pixels: 6, the same as the weapon
// box's from the left, so the map's left edge lines up with the box's
// (Illuminerdi, 2026-12-14).
const int kMarginHud = 6;

int marginInMapPixels() {
	const int64 num = (int64)kMarginHud * Gump::_templarHudNum * Gump::_templarMapDen;
	const int64 den = (int64)Gump::_templarHudDen * Gump::_templarMapNum;
	return den > 0 ? (int)((num + den / 2) / den) : kMarginHud;
}
const int kSightRays = 720;
// Rebuild the map every few game ticks.
const uint32 kRebuildTicks = 3;

struct Rgba {
	uint8 r, g, b, a;
};

const Rgba kPhosphor = { 60, 200, 60, 255 };
const Rgba kPhosphorBright = { 170, 245, 150, 255 };
const Rgba kMarker = { 225, 255, 215, 255 };
const Rgba kBlipNpc = { 190, 196, 190, 255 };
const Rgba kBlipEnemy = { 238, 56, 48, 255 };

Rgba withAlpha(Rgba c, int a) {
	c.a = (uint8)CLIP(a, 0, 255);
	return c;
}

} // anonymous namespace

// The robot shapes (the list in Item::isRobotCru, which is protected).
static bool isRobotShape(uint32 shape) {
	return shape == 0x4c8 || shape == 0x338 || shape == 0x45d || shape == 0x2cb ||
	       shape == 0x4e6 || shape == 899 || shape == 0x385;
}

static bool isJumpAnim(Animation::Sequence a) {
	return a == Animation::jump || a == Animation::jumpUp || a == Animation::runningJump ||
	       a == Animation::jumpForward || a == Animation::quickJumpCru || a == Animation::jumpLanding;
}

static int32 g_minimapDrawnZ = 0;

int32 minimapDrawnZ() {
	return g_minimapDrawnZ;
}

int32 mapAvatarHeight(const Item *avatar) {
	int32 xd, yd, zd;
	avatar->getFootpadWorld(xd, yd, zd);
	// The shape's own size, not his kneeling one (MainActor lowers it).
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	const ShapeInfo *si = shapes ? shapes->getShapeInfo(avatar->getShape()) : nullptr;
	if (si) {
		int32 sxd, syd, szd;
		si->getFootpadWorld(sxd, syd, szd, 0);
		zd = MAX(zd, szd);
	}
	return MAX<int32>(zd, 24);
}

int32 mapFloorZ(const Item *avatar) {
	static bool have = false;
	static uint32 groundMap = 0;
	static ObjId groundId = 0;
	static int32 groundZ = 0;

	const Point3 p = avatar->getLocation();
	const uint32 mapNum = World::get_instance()->getCurrentMap()->getNum();
	bool airborne = avatar->getGravityPID() != 0;
	const Actor *actor = dynamic_cast<const Actor *>(avatar);
	if (!airborne && actor && actor->isBusy() && isJumpAnim(actor->getLastAnim()))
		airborne = true;
	if (!airborne && p.z > 0) {
		const Box box = avatar->getWorldBox();
		const PositionInfo info = World::get_instance()->getCurrentMap()->getPositionInfo(
			box, box, avatar->getShapeInfo()->_flags, avatar->getObjId());
		airborne = !info.supported;
	}
	if (airborne && have && groundMap == mapNum && groundId == avatar->getObjId())
		return groundZ;
	have = true;
	groundMap = mapNum;
	groundId = avatar->getObjId();
	groundZ = p.z;
	return groundZ;
}

void unexpandedGlobPieces(const CurrentMap *map, int cx0, int cy0, int cx1, int cy1, Common::Array<GlobPiece> &out) {
	out.clear();
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	if (!shapes)
		return;
	// Where GlobEgg::enterFastArea puts the pieces: up to a glob's size
	// (1024 world units in Crusader) on from the egg's position rounded down.
	const bool cru = GAME_IS_CRUSADER;
	const uint32 mask = cru ? ~0x3FFU : ~0x1FFU;
	const int shift = cru ? 2 : 1, offset = cru ? 2 : 1;
	const int chunk = map->getChunkSize();
	const int reach = (int)((~mask + 1) + chunk - 1) / chunk;
	for (int cy = MAX(0, cy0 - reach); cy <= MIN(MAP_NUM_CHUNKS - 1, cy1 + reach); cy++) {
		for (int cx = MAX(0, cx0 - reach); cx <= MIN(MAP_NUM_CHUNKS - 1, cx1 + reach); cx++) {
			const Common::List<Item *> *items = map->getItemList(cx, cy);
			if (!items)
				continue;
			for (const Item *item : *items) {
				const GlobEgg *egg = dynamic_cast<const GlobEgg *>(item);
				if (!egg || egg->hasFlags(Item::FLG_INVISIBLE))
					continue;
				const MapGlob *glob = gd->getGlob(egg->getQuality());
				if (!glob)
					continue;
				// An expanded egg's pieces exist, except those that fell in a
				// chunk outside the fast area.
				const bool expanded = egg->hasFlags(Item::FLG_FASTAREA);
				const Point3 e = egg->getLocation();
				for (const GlobItem &gi : glob->contents()) {
					const int32 x = (int32)(e.x & mask) + (gi.x << shift) + offset;
					const int32 y = (int32)(e.y & mask) + (gi.y << shift) + offset;
					const int pcx = x / chunk, pcy = y / chunk;
					if (pcx < cx0 || pcx > cx1 || pcy < cy0 || pcy > cy1)
						continue;
					if (expanded && map->isChunkFast(pcx, pcy))
						continue;
					const ShapeInfo *si = shapes->getShapeInfo(gi.shape);
					// Only fixed scenery: nothing that can be picked up or pushed.
					if (!si || si->is_editor() || (!si->is_fixed() && si->_weight != 0))
						continue;
					GlobPiece p;
					p.si = si;
					p.x = x;
					p.y = y;
					p.z = e.z + gi.z;
					si->getFootpadWorld(p.xd, p.yd, p.zd, 0);
					out.push_back(p);
				}
			}
		}
	}
}

// Mark the cells of a grid (gridW x gridH cells of kCell world units, cell
// 0,0 at gridX,gridY) with what is there at his height.
void rasterizeMap(const CurrentMap *map, const Item *avatar, int32 pz, int32 height,
                  int32 gridX, int32 gridY, int gridW, int gridH,
                  Common::Array<uint8> &grid, Common::Array<MapBlip> *blips, Common::Array<uint8> *doors) {
	grid.resize(gridW * gridH);
	memset(grid.data(), kNone, grid.size());
	if (doors) {
		doors->resize(gridW * gridH);
		memset(doors->data(), 0, doors->size());
	}
	if (blips)
		blips->clear();
	const int chunk = map->getChunkSize();
	const int cx0 = MAX(0, (int)(gridX / chunk) - 1);
	const int cy0 = MAX(0, (int)(gridY / chunk) - 1);
	const int cx1 = MIN(MAP_NUM_CHUNKS - 1, (int)((gridX + gridW * kCell) / chunk) + 1);
	const int cy1 = MIN(MAP_NUM_CHUNKS - 1, (int)((gridY + gridH * kCell) / chunk) + 1);

	// Mark the cells of [x0, x1) x [y0, y1) (a cell counts when at least half
	// of it is covered) as kind, and as a door.
	auto mark = [&](int32 x0, int32 y0, int32 x1, int32 y1, uint8 kind, bool door) {
		const int gx0 = MAX(0, (int)((x0 - gridX + kCell / 2) / kCell));
		const int gy0 = MAX(0, (int)((y0 - gridY + kCell / 2) / kCell));
		const int gx1 = MIN(gridW - 1, (int)((x1 - gridX + kCell / 2) / kCell) - 1);
		const int gy1 = MIN(gridH - 1, (int)((y1 - gridY + kCell / 2) / kCell) - 1);
		for (int gy = gy0; gy <= gy1; gy++) {
			uint8 *row = &grid[gy * gridW];
			for (int gx = gx0; gx <= gx1; gx++) {
				if (row[gx] < kind)
					row[gx] = kind;
				if (door)
					(*doors)[gy * gridW + gx] = 1;
			}
		}
	};
	std::vector<WallBox> walls; // the plain walls (not doors), to join their ends

	// A floor or wall piece: its footpad [x - xd, x) x [y - yd, y), z0 up to z0 + zd.
	auto addScenery = [&](const ShapeInfo *si, const Point3 &l, int32 xd, int32 yd, int32 zd) {
		if (!si->is_solid() && !si->is_land())
			return;
		if (xd <= 0 || yd <= 0)
			return;
		const int32 z0 = l.z, z1 = l.z + zd;
		uint8 kind;
		// Only room walls and walkable floor: crates, railings,
		// machines and other furniture are left out to keep it clean.
		const int32 thin = MIN(xd, yd), longest = MAX(xd, yd);
		if (z1 >= pz - height && z1 <= pz + height / 3 && (si->is_land() || xd * yd >= 64 * 64)) {
			kind = kFloor; // something he can stand on at his level
		} else if (si->is_solid() && si->is_fixed() && z0 < pz + height * 3 / 4 && z1 >= pz + height &&
		           (thin <= 64 || longest >= 4 * thin)) {
			kind = kWall; // full height and thin or long: a wall or a door
		} else {
			return;
		}
		// Doors, sliding walls and wall panels are walls with a shape
		// family (plain building walls are generic).
		const bool door = kind == kWall && si->_family != ShapeInfo::SF_GENERIC;
		if (kind == kWall && !door)
			walls.push_back({ l.x - xd, l.y - yd, l.x, l.y, z0, z1 });
		mark(l.x - xd, l.y - yd, l.x, l.y, kind, door && doors);
	};

	for (int cy = cy0; cy <= cy1; cy++) {
		for (int cx = cx0; cx <= cx1; cx++) {
			const Common::List<Item *> *items = map->getItemList(cx, cy);
			if (!items)
				continue;
			for (const Item *item : *items) {
				if (item == avatar)
					continue;
				const ShapeInfo *si = item->getShapeInfo();
				if (!si || si->is_editor())
					continue;
				const Point3 l = item->getLocation();
				if (item->hasFlags(Item::FLG_IN_NPC_LIST) || si->_flags & ShapeInfo::SI_CRU_NPC) {
					const Actor *a = dynamic_cast<const Actor *>(item);
					if (blips && a && !a->isDead() && !item->hasFlags(Item::FLG_INVISIBLE) &&
					    ABS(l.z - pz) < 2 * height) {
						// An enemy: fighting, or on a side that is hostile to him.
						const Actor *av = dynamic_cast<const Actor *>(avatar);
						// Crusader doesn't set alignments for most people, so an armed
						// person or a robot counts too, except among the rebels at base.
						const bool enemy = a->isInCombat() || (av && (a->getEnemyAlignment() & av->getAlignment())) ||
						                   (!atRebelBase() && (a->getActiveWeapon() != 0 || isRobotShape(a->getShape())));
						int32 bxd, byd, bzd;
						a->getFootpadWorld(bxd, byd, bzd);
						blips->push_back({ l.x - bxd / 2, l.y - byd / 2, enemy });
					}
					continue;
				}
				if (item->hasFlags(Item::FLG_INVISIBLE) || item->canDrag())
					continue;
				int32 xd, yd, zd;
				item->getFootpadWorld(xd, yd, zd);
				addScenery(si, l, xd, yd, zd);
			}
		}
	}
	// The floors and walls of globs that aren't expanded right now: the game
	// makes their items only near the camera, and the map mustn't lose them.
	Common::Array<GlobPiece> pieces;
	unexpandedGlobPieces(map, cx0, cy0, cx1, cy1, pieces);
	for (const GlobPiece &gp : pieces)
		addScenery(gp.si, Point3(gp.x, gp.y, gp.z), gp.xd, gp.yd, gp.zd);
	// Close the corners and joins the walls leave open (too narrow for him):
	// the map draws them as walls, and the fog of war doesn't see through.
	std::vector<WallBox> joins;
	joinWallEnds(walls, kWallJoinGap, 32, joins);
	for (const WallBox &b : joins)
		mark(b.x0, b.y0, b.x1, b.y1, kWall, false);
}

bool fogBounds(uint32 map, int32 &x0, int32 &y0, int32 &x1, int32 &y1) {
	bool any = false;
	for (const auto &b : g_fog) {
		if ((b._key >> 16) != map)
			continue;
		const int32 bx = (b._key & 0xFF) * kFogBlock, by = ((b._key >> 8) & 0xFF) * kFogBlock;
		if (!any) {
			x0 = bx; y0 = by; x1 = bx + kFogBlock; y1 = by + kFogBlock;
			any = true;
		} else {
			x0 = MIN(x0, bx); y0 = MIN(y0, by);
			x1 = MAX(x1, bx + kFogBlock); y1 = MAX(y1, by + kFogBlock);
		}
	}
	return any;
}

class TemplarMinimapGump : public Gump {
public:
	ENABLE_RUNTIME_CLASSTYPE()

	TemplarMinimapGump()
		: Gump(0, 0, kBoxW[1], kBoxH[1], 0, FLAG_DONT_SAVE, LAYER_ABOVE_NORMAL) {}

	bool PointOnGump(int mx, int my) override { return false; } // clicks go through to the game
	bool isTemplarHud() const override { return true; } // drawn at the HUD's scale...
	bool isTemplarMap() const override { return true; } // ...with its own zoom (minimap_zoom)
	uint16 TraceObjId(int32 mx, int32 my) override { return 0; }

	/** Size and place the box for the current settings and screen size. */
	void place(const MinimapSettings &s) {
		int w = kBoxW[s.size], h = kBoxH[s.size];
		// Screens under 720 pixels tall (640x480 and the like): 20% smaller,
		// so the map doesn't crowd the view (Illuminerdi, 2026-12-13).
		int ow = 0, oh = 0;
		displayOutputSize(ow, oh);
		if (oh > 0 && oh < 720) {
			w = (w * 4 / 5 + 2) / 4 * 4; // keeps 4:3 in whole pixels
			h = w * 3 / 4;
		}
		_dims.setWidth(w);
		_dims.setHeight(h);
		// The margin in the map's own pixels (it has its own zoom).
		const int kMargin = marginInMapPixels();
		int bottomGap = kMargin;
		CruStatusGump *status = CruStatusGump::get_instance();
		if (status && (s.corner == kMinimapBottomLeft || s.corner == kMinimapBottomRight))
			// Above the status bar, whose height is in the HUD's pixels, not the map's.
			bottomGap += (int)((int64)(status->getDims().height() + 2) * _templarHudNum * _templarMapDen /
			                   ((int64)_templarHudDen * _templarMapNum)) + 4;
		switch (s.corner) {
		case kMinimapTopLeft: setRelativePosition(TOP_LEFT, kMargin, kMargin); break;
		case kMinimapTopRight: setRelativePosition(TOP_RIGHT, -kMargin, kMargin); break;
		case kMinimapBottomLeft: setRelativePosition(BOTTOM_LEFT, kMargin, -bottomGap); break;
		default: setRelativePosition(BOTTOM_RIGHT, -kMargin, -bottomGap); break;
		}
	}

	void Paint(RenderSurface *surf, int32 lerp_factor, bool scaled) override;

private:
	void rebuild(const MainActor *avatar);
	int _scale = 32;
	uint8 cellAt(int32 wx, int32 wy) const {
		const int gx = (int)floor((double)(wx - _gridX) / kCell);
		const int gy = (int)floor((double)(wy - _gridY) / kCell);
		if (gx < 0 || gy < 0 || gx >= _gridN || gy >= _gridN)
			return kNone;
		return _grid[gy * _gridN + gx];
	}

	void blend(int x, int y, Rgba c);
	void blendCov(int x, int y, Rgba c, int cov);
	void aaRect(double x0, double y0, double x1, double y1, Rgba c);
	void aaLine(double ax, double ay, double bx, double by, Rgba c);
	void buildLayer(int W, int H, int opacity);

	Common::Array<uint8> _grid;
	Common::Array<uint8> _seen; // per grid cell: seen at some point (fog of war)
	int _gridN = 0;
	int32 _gridX = 0, _gridY = 0; // world position of cell 0,0
	int32 _centerX = 0, _centerY = 0;
	Common::Array<MapBlip> _blips;
	uint32 _builtAt = 0;
	bool _built = false;
	uint32 _builtMap = 0;
	int _builtSize = -1;

	// While painting: the map as an ARGB image, _k image pixels per map pixel.
	Common::Array<uint32> _img;
	int _imgW = 0, _imgH = 0;
	int _opacity = 255;
	double _k = 1.0;

	// The glass, floors and walls of the image, kept until the map changes.
	Common::Array<uint8> _lattice, _latticeTmp; // cell kinds at each sample
	Common::Array<uint32> _layer; // ARGB per image pixel
	bool _layerValid = false;
	int _layerW = 0, _layerH = 0, _layerOpacity = -1;
	double _layerK = 0;
	int32 _layerCenterX = 0, _layerCenterY = 0, _layerGridX = 0, _layerGridY = 0;
	Common::Array<uint8> _layerGrid;
};

DEFINE_RUNTIME_CLASSTYPE_CODE(TemplarMinimapGump)

void TemplarMinimapGump::rebuild(const MainActor *avatar) {
	const CurrentMap *map = World::get_instance()->getCurrentMap();
	const Point3 p = avatar->getLocation();
	int32 axd, ayd, azd;
	avatar->getFootpadWorld(axd, ayd, azd);
	const int32 height = mapAvatarHeight(avatar);
	const int32 pz = mapFloorZ(avatar);
	g_minimapDrawnZ = pz;
	// The middle of his footpad.
	_centerX = p.x - axd / 2;
	_centerY = p.y - ayd / 2;

	// The world area under the box: |dx|,|dy| <= scale * (w/2 + h) / 2.
	const int w = _dims.width(), h = _dims.height();
	_scale = mapScale(_parent ? _parent->getDims().width() : 640);
	const int32 reach = _scale * (w / 2 + h) / 2 + 2 * kCell;
	_gridN = (2 * reach) / kCell + 1;
	_gridX = ((_centerX - reach) / kCell) * kCell;
	_gridY = ((_centerY - reach) / kCell) * kCell;
	_grid.resize(_gridN * _gridN);
	memset(_grid.data(), kNone, _grid.size());
	_blips.clear();

	const MinimapSettings s = minimapSettings();
	rasterizeMap(map, avatar, pz, height, _gridX, _gridY, _gridN, _gridN, _grid, s.blips ? &_blips : nullptr);

	// Fog of war: rays out from him reveal the map until they hit a wall
	// (the wall itself is seen). Low things like railings don't stop them,
	// and closed doors do, so rooms he hasn't looked into stay dark.
	const uint32 mapNum = map->getNum();
	const int32 range = MIN<int32>(kSightRange, reach - 2 * kCell);
	const int32 step = kCell / 3;
	for (int r = 0; r < kSightRays; r++) {
		const double a = r * (2.0 * M_PI / kSightRays);
		const double sx = cos(a), sy = sin(a);
		int pgx = INT_MIN, pgy = INT_MIN;
		for (int32 d = 0; d <= range; d += step) {
			const int32 wx = _centerX + (int32)(sx * d), wy = _centerY + (int32)(sy * d);
			const int gx = (wx - _gridX) / kCell, gy = (wy - _gridY) / kCell;
			// Don't slip diagonally between two wall cells that touch at a corner.
			if (pgx != INT_MIN && gx != pgx && gy != pgy &&
			    cellAt(_gridX + pgx * kCell, _gridY + gy * kCell) == kWall &&
			    cellAt(_gridX + gx * kCell, _gridY + pgy * kCell) == kWall)
				break;
			pgx = gx;
			pgy = gy;
			fogMark(mapNum, wx, wy);
			if (cellAt(wx, wy) == kWall)
				break;
		}
	}
	// People only show while he can see them (no wall in between).
	for (uint i = 0; i < _blips.size();) {
		if (lineOfSight(_grid, _gridN, _gridN, _gridX, _gridY, _centerX, _centerY, _blips[i].x, _blips[i].y))
			i++;
		else
			_blips.remove_at(i);
	}
	// Rooms he can never get into (scenery beyond the walls) and rooms
	// flipped by hand stay off the map. After the rays, so walls taken away
	// with a hidden room don't let them through.
	roomsHide(map, avatar, pz, height, _gridX, _gridY, _gridN, _gridN, _grid, true);
	_seen.resize(_grid.size());
	for (int gy = 0; gy < _gridN; gy++)
		for (int gx = 0; gx < _gridN; gx++)
			_seen[gy * _gridN + gx] = fogSeen(mapNum, _gridX + gx * kCell + kCell / 2, _gridY + gy * kCell + kCell / 2);
	if (s.fog) {
		for (uint i = 0; i < _grid.size(); i++)
			if (!_seen[i])
				_grid[i] = kNone;
	}
}

bool lineOfSight(const Common::Array<uint8> &grid, int gridW, int gridH, int32 gridX, int32 gridY,
                 int32 x0, int32 y0, int32 x1, int32 y1) {
	const int32 dx = x1 - x0, dy = y1 - y0;
	const int32 dist = (int32)sqrt((double)dx * dx + (double)dy * dy);
	if (dist > kSightRange)
		return false;
	const int steps = MAX(1, dist / (kCell / 3));
	for (int i = 1; i < steps; i++) {
		const int32 wx = x0 + (int32)((int64)dx * i / steps), wy = y0 + (int32)((int64)dy * i / steps);
		if (wx < gridX || wy < gridY)
			continue;
		const int gx = (wx - gridX) / kCell, gy = (wy - gridY) / kCell;
		if (gx < gridW && gy < gridH && grid[gy * gridW + gx] == kWall)
			return false;
	}
	return true;
}

// The map is drawn into an image at the screen's own resolution: its walls
// run along the game's diagonals, and every pixel's colour is the average of
// a few samples inside it, so the lines come out smooth (antialiased)
// instead of as stair steps (Illuminerdi, 2026-12-14). In play the image goes
// to the platform layer, which draws it over the zoomed game picture; while a
// menu or dialog is open (it could cover the map) it is blended into the game
// picture at the game's resolution instead. Everything is laid out in map
// pixels (the box's own pixels, kBoxW x kBoxH); _k image pixels make one.

// Blend a colour over one image pixel, at the map's opacity.
void TemplarMinimapGump::blend(int x, int y, Rgba c) {
	if (x < 0 || y < 0 || x >= _imgW || y >= _imgH)
		return;
	const uint32 a = (uint32)c.a * _opacity / 255;
	if (!a)
		return;
	uint32 &p = _img[y * _imgW + x];
	const uint32 pa = p >> 24;
	if (a == 255 || !pa) {
		p = (a << 24) | ((uint32)c.r << 16) | ((uint32)c.g << 8) | c.b;
		return;
	}
	// "Over", straight alpha: what was there shows through by 1 - a.
	const uint32 below = pa * (255 - a); // in 255ths of 255ths
	const uint32 outA = a * 255 + below;
	const uint32 r = ((uint32)c.r * a * 255 + ((p >> 16) & 0xFF) * below + outA / 2) / outA;
	const uint32 g = ((uint32)c.g * a * 255 + ((p >> 8) & 0xFF) * below + outA / 2) / outA;
	const uint32 b = ((uint32)c.b * a * 255 + (p & 0xFF) * below + outA / 2) / outA;
	p = (((outA + 127) / 255) << 24) | (r << 16) | (g << 8) | b;
}

void TemplarMinimapGump::blendCov(int x, int y, Rgba c, int cov) {
	if (cov <= 0)
		return;
	if (cov < 255)
		c.a = (uint8)(c.a * cov / 255);
	blend(x, y, c);
}

// A filled rectangle in map pixels; image pixels it only partly covers get
// that part of its colour.
void TemplarMinimapGump::aaRect(double x0, double y0, double x1, double y1, Rgba c) {
	const double sx0 = x0 * _k, sy0 = y0 * _k, sx1 = x1 * _k, sy1 = y1 * _k;
	for (int y = (int)floor(sy0); y < (int)ceil(sy1); y++) {
		const double cy = MIN<double>(y + 1, sy1) - MAX<double>(y, sy0);
		for (int x = (int)floor(sx0); x < (int)ceil(sx1); x++) {
			const double cx = MIN<double>(x + 1, sx1) - MAX<double>(x, sx0);
			blendCov(x, y, c, (int)(cx * cy * 255 + 0.5));
		}
	}
}

// A line one map pixel wide between two points in map pixels, with square
// ends, so a line between pixel centres covers the same pixels as a 1 pixel
// line did.
void TemplarMinimapGump::aaLine(double ax, double ay, double bx, double by, Rgba c) {
	ax *= _k; ay *= _k; bx *= _k; by *= _k;
	const double hw = _k / 2;
	double dx = bx - ax, dy = by - ay;
	const double len = sqrt(dx * dx + dy * dy);
	if (len < 1e-6) {
		dx = 1;
		dy = 0;
	} else {
		dx /= len;
		dy /= len;
	}
	const double mx = (ax + bx) / 2, my = (ay + by) / 2, hl = len / 2 + hw;
	const int x0 = (int)floor(MIN(ax, bx) - hw - 1), x1 = (int)ceil(MAX(ax, bx) + hw + 1);
	const int y0 = (int)floor(MIN(ay, by) - hw - 1), y1 = (int)ceil(MAX(ay, by) + hw + 1);
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			const double px = x + 0.5 - mx, py = y + 0.5 - my;
			const double along = fabs(px * dx + py * dy), across = fabs(py * dx - px * dy);
			const double ca = CLIP(hl + 0.5 - along, 0.0, 1.0), cc = CLIP(hw + 0.5 - across, 0.0, 1.0);
			blendCov(x, y, c, (int)(ca * cc * 255 + 0.5));
		}
	}
}

// One image pixel's colour and alpha (ARGB) from how many of its S x S
// samples are floor or wall, inside or on an outline (count[4]: floor fill,
// floor edge, wall fill, wall edge), over the glass (its green level), all at
// the map's opacity op.
static uint32 mixColor(const int count[4], int glassG, double op, int S) {
	// Floors faint, things in the way brighter, walls solid with bright edges.
	static const Rgba kLook[4] = { withAlpha(kPhosphor, 34), withAlpha(kPhosphor, 110), withAlpha(kPhosphor, 125), kPhosphorBright };
	int sa = 0, sr = 0, sg = 0, sb = 0;
	for (int i = 0; i < 4; i++) {
		const Rgba &c = kLook[i];
		sa += count[i] * c.a;
		sr += count[i] * c.r * c.a;
		sg += count[i] * c.g * c.a;
		sb += count[i] * c.b * c.a;
	}
	// The map's share of the pixel. Partly covered pixels count a bit more
	// than their share, so thin lines don't fade (a gamma of sorts).
	const double fa = sa ? pow(sa / (255.0 * S * S), 0.8) : 0.0;
	// The glass, then the map over it, folded into one colour and alpha.
	double r = 0, g = glassG * op * (1 - fa * op), b = 0;
	if (sa > 0) {
		r += (double)sr / sa * fa * op;
		g += (double)sg / sa * fa * op;
		b += (double)sb / sa * fa * op;
	}
	const double A = 1 - (1 - op) * (1 - fa * op);
	if (A <= 0)
		return 0;
	const uint32 a8 = (uint32)CLIP((int)lround(A * 255), 1, 255);
	const uint32 r8 = (uint32)CLIP((int)lround(r / A), 0, 255);
	const uint32 g8 = (uint32)CLIP((int)lround(g / A), 0, 255);
	const uint32 b8 = (uint32)CLIP((int)lround(b / A), 0, 255);
	return (a8 << 24) | (r8 << 16) | (g8 << 8) | b8;
}

// The map itself (glass, floors and walls) as one colour and alpha per image
// pixel. Kept until the map is rebuilt.
void TemplarMinimapGump::buildLayer(int W, int H, int opacity) {
	const int w = _dims.width(), h = _dims.height();
	const int cxp = w / 2, cyp = h / 2;
	const int ch = 5; // corner chamfer
	// Samples per image pixel along each axis: about four per map pixel at
	// least, fewer per pixel when pixels are small.
	const int S = _k < 1.5 ? 4 : _k < 3.0 ? 3 : 2;
	const double step = 1.0 / (_k * S); // map pixels between samples
	// One map pixel in samples: the reach of the outline test.
	const int n = MAX(1, (int)lround(_k * S));
	// Walls one cell thick are thinner than a map pixel when zoomed out;
	// widen them (up and down the screen, which thickens both diagonals) so
	// they read as unbroken lines. On small maps (a screen pixel or so per
	// map pixel) a smoothed line one pixel wide looks faint: a bit more there.
	const double thick = kCell * 0.894427 / _scale; // across a wall one cell thick, in map pixels
	const double minThick = _k < 1.5 ? 1.35 : 1.0;
	const int dv = (int)lround(MAX(0.0, (minThick - thick) * 1.118034 / 2) / step);
	const int M = n + dv;
	const int LW = W * S + 2 * M, LH = H * S + 2 * M;

	// The cell kind under each sample, stepped in fixed point (1/65536 world
	// units). Sample (i, j) is at map pixel ((i - M + 0.5) * step, ...): world
	// dx = scale * (u + 2v) / 2, dy = scale * (2v - u) / 2 from his centre,
	// with u, v the map pixel offsets from the box's centre pixel.
	_lattice.resize(LW * LH);
	const double fix = 65536.0;
	const int64 diX = (int64)lround(_scale * step / 2 * fix); // per sample right: dx up, dy down
	static_assert(kCell == 32, "cells are 2^5 world units");
	const int kCellShift = 16 + 5;
	const int64 spanFix = ((int64)kCell << 16) * _gridN;
	for (int j = 0; j < LH; j++) {
		const double u0 = (-M + 0.5) * step - 0.5 - cxp;
		const double v2 = 2 * ((j - M + 0.5) * step - 0.5 - cyp);
		int64 fx = (int64)lround((_centerX - _gridX + _scale * (u0 + v2) / 2) * fix);
		int64 fy = (int64)lround((_centerY - _gridY + _scale * (v2 - u0) / 2) * fix);
		uint8 *row = &_lattice[j * LW];
		for (int i = 0; i < LW; i++, fx += diX, fy -= diX) {
			if (fx < 0 || fy < 0 || fx >= spanFix || fy >= spanFix) {
				row[i] = kNone;
				continue;
			}
			row[i] = _grid[(int)(fy >> kCellShift) * _gridN + (int)(fx >> kCellShift)];
		}
	}
	if (dv > 0) {
		// Walls stretched dv samples up and down.
		_latticeTmp = _lattice;
		for (int j = 0; j < LH; j++) {
			const uint8 *in = &_lattice[j * LW];
			const int j0 = MAX(0, j - dv), j1 = MIN(LH - 1, j + dv);
			for (const uint8 *p = in; (p = (const uint8 *)memchr(p, kWall, LW - (p - in))) != nullptr; p++) {
				const int i = p - in;
				for (int jj = j0; jj <= j1; jj++)
					_latticeTmp[jj * LW + i] = kWall;
			}
		}
		_lattice.swap(_latticeTmp);
	}

	_layer.resize(W * H);
	const double op = opacity / 255.0;
	uint32 lastKey = 0xFFFFFFFF, lastColor = 0;
	for (int Y = 0; Y < H; Y++) {
		const double myc = (Y + 0.5) / _k;
		// Dark glass with faint scanlines (one map pixel per line).
		const int glassG = ((int)floor(myc) & 1) ? 3 : 10;
		const double iy = MIN(myc, h - myc) - 0.5;
		for (int X = 0; X < W; X++) {
			const double mxc = (X + 0.5) / _k;
			const double ix = MIN(mxc, w - mxc) - 0.5;
			if (mxc >= w || myc >= h || ix + iy < ch) {
				_layer[Y * W + X] = 0; // outside the chamfered box
				continue;
			}
			// The map: how many samples in this pixel are floor or wall, inside
			// or on an outline. Neighbouring pixels mostly come out the same,
			// so the colour of the last mix is kept.
			int count[4] = { 0, 0, 0, 0 }; // floor fill, floor edge, wall fill, wall edge
			for (int sj = 0; sj < S; sj++) {
				const int j = M + Y * S + sj;
				const uint8 *row = &_lattice[j * LW];
				const uint8 *up = row - n * LW, *down = row + n * LW;
				for (int si = 0; si < S; si++) {
					const int i = M + X * S + si;
					const uint8 k = row[i];
					if (k != kFloor && k != kWall)
						continue;
					// An outline where a neighbour a map pixel away is something lower.
					const bool edge = row[i - n] < k || row[i + n] < k || up[i] < k || down[i] < k;
					count[(k == kWall ? 2 : 0) + (edge ? 1 : 0)]++;
				}
			}
			const uint32 key = (uint32)(glassG == 3) | count[0] << 1 | count[1] << 6 | count[2] << 11 | count[3] << 16;
			if (key != lastKey) {
				lastKey = key;
				lastColor = mixColor(count, glassG, op, S);
			}
			_layer[Y * W + X] = lastColor;
		}
	}
}

void TemplarMinimapGump::Paint(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	if (IsHidden())
		return;
	const MinimapSettings s = minimapSettings();
	MainActor *avatar = getMainActor();
	CruStatusGump *status = CruStatusGump::get_instance();
	if (!s.on || !avatar || avatar->isDead() || !status || status->IsHidden())
		return;

	const uint32 tick = Kernel::get_instance()->getFrameNum();
	const uint32 mapNum = World::get_instance()->getCurrentMap()->getNum();
	if (!_built || tick - _builtAt >= kRebuildTicks || mapNum != _builtMap || s.size != _builtSize ||
	    mapScale(_parent ? _parent->getDims().width() : 640) != _scale) {
		rebuild(avatar);
		_built = true;
		_builtAt = tick;
		_builtMap = mapNum;
		_builtSize = s.size;
		_layerValid = false;
	}

	// Game pixels per map pixel (the minimap's zoom), and output pixels per
	// map pixel when drawn at the screen's resolution.
	int num = 1, den = 1;
	if (templarHudScaled()) {
		num = templarNum();
		den = templarDen();
	}
	const double outScale = displayZoom() * num / den;
	const bool onTop = outScale > 1.01 && padGameplayActive();
	_k = onTop ? outScale : (double)num / den;
	const int w = _dims.width(), h = _dims.height();
	const int W = (int)ceil(w * _k - 1e-6), H = (int)ceil(h * _k - 1e-6);
	if (W <= 0 || H <= 0)
		return;
	_opacity = s.opacity * 255 / 100;

	// Rebuilt only when the map under it changed (a rebuild with him
	// standing still gives the same grid and centre) or its size did.
	const bool sameLook = W == _layerW && H == _layerH && _opacity == _layerOpacity && _k == _layerK;
	if (!sameLook || (!_layerValid && !(_centerX == _layerCenterX && _centerY == _layerCenterY &&
	                                    _gridX == _layerGridX && _gridY == _layerGridY && _grid == _layerGrid))) {
		buildLayer(W, H, _opacity);
		_layerW = W;
		_layerH = H;
		_layerK = _k;
		_layerOpacity = _opacity;
		_layerCenterX = _centerX;
		_layerCenterY = _centerY;
		_layerGridX = _gridX;
		_layerGridY = _gridY;
		_layerGrid = _grid;
	}
	_layerValid = true;
	_img = _layer;
	_imgW = W;
	_imgH = H;

	const int cxp = w / 2, cyp = h / 2;
	const int ch = 5; // corner chamfer
	auto inside = [&](int x, int y) {
		// The chamfered box, in map pixels.
		if (x < 0 || y < 0 || x >= w || y >= h)
			return false;
		const int ix = MIN(x, w - 1 - x), iy = MIN(y, h - 1 - y);
		return ix + iy >= ch;
	};

	// A room flipped with Ctrl+A a moment ago blinks: white when it comes
	// back, red when it goes (debug builds).
	{
		bool hidden = false;
		const bool on = (Kernel::get_instance()->getFrameNum() / 4) & 1;
		for (int gy = 0; gy < _gridN && on; gy++) {
			const int32 wy = _gridY + gy * kCell + kCell / 2;
			for (int gx = 0; gx < _gridN; gx++) {
				const int32 wx = _gridX + gx * kCell + kCell / 2;
				if (!roomsFlash(mapNum, wx, wy, hidden))
					continue;
				const int32 dx = wx - _centerX, dy = wy - _centerY;
				const double fx = cxp + (double)(dx - dy) / _scale, fy = cyp + (double)(dx + dy) / (2 * _scale);
				if (inside((int)floor(fx + 0.5), (int)floor(fy + 0.5)))
					aaRect(fx, fy, fx + 1, fy + 1, hidden ? Rgba{ 238, 56, 48, 200 } : Rgba{ 240, 255, 240, 200 });
			}
		}
	}

	// Blips: red for enemies, grey for everyone else. They move in image
	// pixels, not map pixels, but start on one so they stay sharp.
	const uint32 ms = g_system->getMillis();
	for (const MapBlip &b : _blips) {
		const int32 dx = b.x - _centerX, dy = b.y - _centerY;
		double fx = cxp + (double)(dx - dy) / _scale, fy = cyp + (double)(dx + dy) / (2 * _scale);
		if (!inside((int)floor(fx), (int)floor(fy)))
			continue;
		fx = floor(fx * _k) / _k;
		fy = floor(fy * _k) / _k;
		const Rgba c = b.enemy ? kBlipEnemy : kBlipNpc;
		const int pulse = b.enemy ? 150 + (int)(105 * (0.5 + 0.5 * sin(ms / 120.0))) : 200;
		aaRect(fx, fy, fx + 1, fy + 1, withAlpha(c, 255));
		aaRect(fx - 1, fy, fx, fy + 1, withAlpha(c, pulse));
		aaRect(fx + 1, fy, fx + 2, fy + 1, withAlpha(c, pulse));
		aaRect(fx, fy - 1, fx + 1, fy, withAlpha(c, pulse));
		aaRect(fx, fy + 1, fx + 1, fy + 2, withAlpha(c, pulse));
	}

	// The Silencer: an arrowhead pointing where he faces. Directions are
	// 16ths of a turn clockwise from north (world -y), drawn at the game's angle.
	{
		const double ang = (int)avatar->getDir() * (M_PI / 8.0);
		const double wx = sin(ang), wy = -cos(ang);
		double fx = wx - wy, fy = (wx + wy) / 2.0; // screen direction
		const double len = sqrt(fx * fx + fy * fy);
		fx /= len;
		fy /= len;
		const double lx = -fy, ly = fx; // perpendicular
		const double c0x = cxp + 0.5, c0y = cyp + 0.5;
		const double tipX = c0x + fx * 5, tipY = c0y + fy * 5;
		const double bl = c0x - fx * 3 + lx * 3.5, blY = c0y - fy * 3 + ly * 3.5;
		const double br = c0x - fx * 3 - lx * 3.5, brY = c0y - fy * 3 - ly * 3.5;
		aaLine(tipX, tipY, bl, blY, kMarker);
		aaLine(tipX, tipY, br, brY, kMarker);
		aaLine(bl, blY, c0x, c0y, kMarker);
		aaLine(br, brY, c0x, c0y, kMarker);
	}

	// The frame: a chamfered outline with bright corner ticks. Lines run
	// between pixel centres.
	auto frameLine = [&](int x0, int y0, int x1, int y1, Rgba c) {
		aaLine(x0 + 0.5, y0 + 0.5, x1 + 0.5, y1 + 0.5, c);
	};
	const Rgba frame = withAlpha(kPhosphor, 210);
	frameLine(ch, 0, w - 1 - ch, 0, frame);
	frameLine(ch, h - 1, w - 1 - ch, h - 1, frame);
	frameLine(0, ch, 0, h - 1 - ch, frame);
	frameLine(w - 1, ch, w - 1, h - 1 - ch, frame);
	frameLine(0, ch, ch, 0, frame);
	frameLine(w - 1 - ch, 0, w - 1, ch, frame);
	frameLine(0, h - 1 - ch, ch, h - 1, frame);
	frameLine(w - 1 - ch, h - 1, w - 1, h - 1 - ch, frame);
	const int tick2 = 10;
	frameLine(ch, 1, ch + tick2, 1, kPhosphorBright);
	frameLine(w - 1 - ch - tick2, 1, w - 1 - ch, 1, kPhosphorBright);
	frameLine(ch, h - 2, ch + tick2, h - 2, kPhosphorBright);
	frameLine(w - 1 - ch - tick2, h - 2, w - 1 - ch, h - 2, kPhosphorBright);

	if (onTop) {
		// Drawn by the platform layer over the zoomed picture, its corner on
		// the box's game pixel.
		int32 gx = 0, gy = 0;
		GumpToScreenSpace(gx, gy);
		displaySetHudImage(_img.data(), W, H, W, gx, gy, kHudImageMinimap);
		return;
	}

	// Into the game picture: the box's corner in surface pixels.
	Graphics::ManagedSurface *raw = surf->getRawSurface();
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	int32 nx = 0, ny = 0;
	GumpToParent(nx, ny);
	const int32 x0 = ox + nx, y0 = oy + ny;
	Common::Rect32 clip = surf->getClippingRect();
	clip.translate(ox, oy);
	clip.clip(Common::Rect32(x0, y0, x0 + W, y0 + H));
	clip.clip(Common::Rect32(0, 0, raw->w, raw->h));
	const Graphics::PixelFormat &fmt = raw->format;
	for (int py = clip.top; py < clip.bottom; py++) {
		const uint32 *row = &_img[(py - y0) * W];
		for (int px = clip.left; px < clip.right; px++) {
			const uint32 c = row[px - x0];
			const uint32 a = c >> 24;
			if (!a)
				continue;
			uint8 r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
			byte *dst = (byte *)raw->getBasePtr(px, py);
			if (a < 255) {
				const uint32 old = fmt.bytesPerPixel == 4 ? *(const uint32 *)dst : *(const uint16 *)dst;
				uint8 or_, og, ob;
				fmt.colorToRGB(old, or_, og, ob);
				r = (r * a + or_ * (255 - a) + 127) / 255;
				g = (g * a + og * (255 - a) + 127) / 255;
				b = (b * a + ob * (255 - a) + 127) / 255;
			}
			const uint32 col = fmt.RGBToColor(r, g, b);
			if (fmt.bytesPerPixel == 4)
				*(uint32 *)dst = col;
			else
				*(uint16 *)dst = (uint16)col;
		}
	}
}

// ---------------------------------------------------------------------------
// Engine hook
// ---------------------------------------------------------------------------

int minimapBottomHud() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	TemplarMinimapGump *g = desktop ? dynamic_cast<TemplarMinimapGump *>(desktop->FindGump<TemplarMinimapGump>()) : nullptr;
	const MinimapSettings s = minimapSettings();
	if (!g || !s.on || s.corner != kMinimapTopLeft)
		return -1;
	return (int)((int64)(marginInMapPixels() + g->getDims().height()) * Gump::_templarMapNum * Gump::_templarHudDen /
	             ((int64)Gump::_templarMapDen * Gump::_templarHudNum));
}

void minimapFrame() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || GAME_IS_U8)
		return;
	if (CruStatusGump::get_instance())
		roomsNoteAvatar(); // where he has stood: which rooms he can get into
	Gump *desktop = engine->getDesktopGump();
	if (!desktop)
		return;
	TemplarMinimapGump *g = dynamic_cast<TemplarMinimapGump *>(desktop->FindGump<TemplarMinimapGump>());
	if (!CruStatusGump::get_instance()) {
		// No game running (the title menus): no map.
		if (g)
			g->Close();
		return;
	}
	if (!g) {
		g = new TemplarMinimapGump();
		g->InitGump(nullptr, false);
	}
	const MinimapSettings s = minimapSettings();
	g->place(s);
	// Pickup notices stack down from the top left; with the map there, they
	// start under it (the map's pixels converted to the HUD's).
	if (CruPickupAreaGump *pickups = CruPickupAreaGump::get_instance()) {
		int32 y = 5;
		if (s.on && s.corner == kMinimapTopLeft)
			y = (int32)((int64)(marginInMapPixels() + g->getDims().height()) * Gump::_templarMapNum * Gump::_templarHudDen /
			            ((int64)Gump::_templarMapDen * Gump::_templarHudNum)) + 6 + quickItemsUnderMapHeight();
		int32 px, py;
		pickups->getLocation(px, py);
		if (py != y)
			pickups->Move(px, y);
	}
}

} // End of namespace Templar
