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

#include "ui/minimap-hud.h"
#include "game/quick-items.h"
#include "ui/map-data.h"
#include "ui/map-rooms.h"
#include "game/loadout.h"
#include "ui/templar-ui.h"
#include "platform/zoom.h"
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
		// Its footpad: [x - xd, x) x [y - yd, y)
		// (a cell counts when at least half of it is covered).
		const int gx0 = MAX(0, (int)((l.x - xd - gridX + kCell / 2) / kCell));
		const int gy0 = MAX(0, (int)((l.y - yd - gridY + kCell / 2) / kCell));
		const int gx1 = MIN(gridW - 1, (int)((l.x - gridX + kCell / 2) / kCell) - 1);
		const int gy1 = MIN(gridH - 1, (int)((l.y - gridY + kCell / 2) / kCell) - 1);
		// Doors, sliding walls and wall panels are walls with a shape
		// family (plain building walls are generic).
		const bool door = doors && kind == kWall && si->_family != ShapeInfo::SF_GENERIC;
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

	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;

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
	void line(int x0, int y0, int x1, int y1, Rgba c);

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

	// While painting
	Graphics::ManagedSurface *_raw = nullptr;
	int _ox = 0, _oy = 0;
	Common::Rect32 _clip;
	int _opacity = 255;
};

DEFINE_RUNTIME_CLASSTYPE_CODE(TemplarMinimapGump)

void TemplarMinimapGump::rebuild(const MainActor *avatar) {
	const CurrentMap *map = World::get_instance()->getCurrentMap();
	const Point3 p = avatar->getLocation();
	int32 axd, ayd, azd;
	avatar->getFootpadWorld(axd, ayd, azd);
	const int32 height = MAX<int32>(azd, 24);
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

void TemplarMinimapGump::blend(int x, int y, Rgba c) {
	if (!_clip.contains(x, y))
		return;
	const int px = x + _ox, py = y + _oy;
	if (px < 0 || py < 0 || px >= _raw->w || py >= _raw->h)
		return;
	const int a = c.a * _opacity / 255;
	if (a <= 0)
		return;
	const Graphics::PixelFormat &fmt = _raw->format;
	uint8 r = c.r, g = c.g, b = c.b;
	if (a < 255) {
		const uint32 old = fmt.bytesPerPixel == 4 ? *(const uint32 *)_raw->getBasePtr(px, py) : *(const uint16 *)_raw->getBasePtr(px, py);
		uint8 or_, og, ob;
		fmt.colorToRGB(old, or_, og, ob);
		r = (r * a + or_ * (255 - a)) / 255;
		g = (g * a + og * (255 - a)) / 255;
		b = (b * a + ob * (255 - a)) / 255;
	}
	const uint32 col = fmt.RGBToColor(r, g, b);
	if (fmt.bytesPerPixel == 4)
		*(uint32 *)_raw->getBasePtr(px, py) = col;
	else
		*(uint16 *)_raw->getBasePtr(px, py) = (uint16)col;
}

void TemplarMinimapGump::line(int x0, int y0, int x1, int y1, Rgba c) {
	const int dx = ABS(x1 - x0), dy = -ABS(y1 - y0);
	const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	for (;;) {
		blend(x0, y0, c);
		if (x0 == x1 && y0 == y1)
			break;
		const int e2 = 2 * err;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

void TemplarMinimapGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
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
	}

	_raw = surf->getRawSurface();
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	_ox = ox;
	_oy = oy;
	_clip = surf->getClippingRect();
	_opacity = s.opacity * 255 / 100;

	const int w = _dims.width(), h = _dims.height();
	const int cxp = w / 2, cyp = h / 2;
	const int ch = 5; // corner chamfer

	// The map, classified per pixel: screen (u, v) from the centre is world
	// dx - dy = scale * u, dx + dy = 2 * scale * v (the game's own angle).
	Common::Array<uint8> kinds(w * h, kNone);
	for (int y = 0; y < h; y++) {
		const int v2 = 2 * (y - cyp);
		for (int x = 0; x < w; x++) {
			const int u = x - cxp;
			const int32 dx = _scale * (u + v2) / 2;
			const int32 dy = _scale * (v2 - u) / 2;
			kinds[y * w + x] = cellAt(_centerX + dx, _centerY + dy);
		}
	}
	// Each cell also marks the pixel it falls in, so walls thinner than a
	// pixel still draw as unbroken lines when the map is zoomed out.
	for (int gy = 0; gy < _gridN; gy++) {
		const int32 dy = _gridY + gy * kCell + kCell / 2 - _centerY;
		const uint8 *row = &_grid[gy * _gridN];
		for (int gx = 0; gx < _gridN; gx++) {
			const uint8 k = row[gx];
			if (k <= kFloor)
				continue;
			const int32 dx = _gridX + gx * kCell + kCell / 2 - _centerX;
			const int x = cxp + (int)floor((double)(dx - dy) / _scale + 0.5);
			const int y = cyp + (int)floor((double)(dx + dy) / (2 * _scale) + 0.5);
			if (x >= 0 && y >= 0 && x < w && y < h && kinds[y * w + x] < k)
				kinds[y * w + x] = k;
		}
	}

	auto inside = [&](int x, int y) {
		// The chamfered box.
		if (x < 0 || y < 0 || x >= w || y >= h)
			return false;
		const int ix = MIN(x, w - 1 - x), iy = MIN(y, h - 1 - y);
		return ix + iy >= ch;
	};

	// Floors faint, things in the way brighter, walls solid with bright edges.
	static const Rgba kFill[] = { { 0, 0, 0, 0 }, withAlpha(kPhosphor, 34), { 0, 0, 0, 0 }, withAlpha(kPhosphor, 125) };
	static const Rgba kEdge[] = { { 0, 0, 0, 0 }, withAlpha(kPhosphor, 110), { 0, 0, 0, 0 }, kPhosphorBright };

	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			if (!inside(x, y))
				continue;
			// Dark glass with faint scanlines.
			blend(x, y, Rgba{ 0, (uint8)((y & 1) ? 3 : 10), 0, 255 });
			const uint8 k = kinds[y * w + x];
			if (k == kNone)
				continue;
			// An outline where a neighbour is something lower.
			bool edge = false;
			if (x > 0 && kinds[y * w + x - 1] < k) edge = true;
			else if (x < w - 1 && kinds[y * w + x + 1] < k) edge = true;
			else if (y > 0 && kinds[(y - 1) * w + x] < k) edge = true;
			else if (y < h - 1 && kinds[(y + 1) * w + x] < k) edge = true;
			blend(x, y, edge ? kEdge[k] : kFill[k]);
		}
	}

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
				const int x = cxp + (int)floor((double)(dx - dy) / _scale + 0.5);
				const int y = cyp + (int)floor((double)(dx + dy) / (2 * _scale) + 0.5);
				if (inside(x, y))
					blend(x, y, hidden ? Rgba{ 238, 56, 48, 200 } : Rgba{ 240, 255, 240, 200 });
			}
		}
	}

	// Blips: red for enemies, grey for everyone else.
	const uint32 ms = g_system->getMillis();
	for (const MapBlip &b : _blips) {
		const int32 dx = b.x - _centerX, dy = b.y - _centerY;
		const int bx = cxp + (dx - dy) / _scale;
		const int by = cyp + (dx + dy) / (2 * _scale);
		if (!inside(bx, by))
			continue;
		const Rgba c = b.enemy ? kBlipEnemy : kBlipNpc;
		const int pulse = b.enemy ? 150 + (int)(105 * (0.5 + 0.5 * sin(ms / 120.0))) : 200;
		blend(bx, by, withAlpha(c, 255));
		blend(bx - 1, by, withAlpha(c, pulse));
		blend(bx + 1, by, withAlpha(c, pulse));
		blend(bx, by - 1, withAlpha(c, pulse));
		blend(bx, by + 1, withAlpha(c, pulse));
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
		const int tipX = cxp + (int)lround(fx * 5), tipY = cyp + (int)lround(fy * 5);
		const int bl = cxp + (int)lround(-fx * 3 + lx * 3.5), blY = cyp + (int)lround(-fy * 3 + ly * 3.5);
		const int br = cxp + (int)lround(-fx * 3 - lx * 3.5), brY = cyp + (int)lround(-fy * 3 - ly * 3.5);
		line(tipX, tipY, bl, blY, kMarker);
		line(tipX, tipY, br, brY, kMarker);
		line(bl, blY, cxp, cyp, kMarker);
		line(br, brY, cxp, cyp, kMarker);
	}

	// The frame: a chamfered outline with bright corner ticks.
	const Rgba frame = withAlpha(kPhosphor, 210);
	line(ch, 0, w - 1 - ch, 0, frame);
	line(ch, h - 1, w - 1 - ch, h - 1, frame);
	line(0, ch, 0, h - 1 - ch, frame);
	line(w - 1, ch, w - 1, h - 1 - ch, frame);
	line(0, ch, ch, 0, frame);
	line(w - 1 - ch, 0, w - 1, ch, frame);
	line(0, h - 1 - ch, ch, h - 1, frame);
	line(w - 1 - ch, h - 1, w - 1, h - 1 - ch, frame);
	const int tick2 = 10;
	line(ch, 1, ch + tick2, 1, kPhosphorBright);
	line(w - 1 - ch - tick2, 1, w - 1 - ch, 1, kPhosphorBright);
	line(ch, h - 2, ch + tick2, h - 2, kPhosphorBright);
	line(w - 1 - ch - tick2, h - 2, w - 1 - ch, h - 2, kPhosphorBright);

	_raw = nullptr;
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
