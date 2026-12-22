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

#include "ultima/ultima.h"
#include "ultima/ultima8/gumps/game_map_gump.h"
#ifdef TEMPLAR
#include "game/keycard-art.h"
#endif
#include "ultima/ultima8/gumps/gump_notify_process.h"
#include "ultima/ultima8/gumps/slider_gump.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/misc/direction_util.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/world/item_sorter.h"
#include "ultima/ultima8/world/camera_process.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/actors/avatar_mover_process.h"
#include "ultima/ultima8/world/actors/pathfinder_process.h"
#include "ultima/ultima8/world/missile_tracker.h"
#include "ultima/ultima8/world/split_item_process.h"
#ifdef TEMPLAR
#include "ultima/ultima8/world/item_selection_process.h"
#include "ultima/ultima8/gfx/texture.h"
#include "game/templar-search.h"
#include "game/smooth-camera.h"
#include "game/edge-camera.h"
#include "ui/map-rooms.h"
#include "ui/templar-ui.h"
#include "game/actor-smoothing.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/world/actors/anim_action.h"
#include "common/hashmap.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "game/frame-profile.h"
#include "common/config-manager.h"
#include "common/system.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/world/glob_egg.h"
#include "ultima/ultima8/world/map_glob.h"
#endif

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(GameMapGump)

bool GameMapGump::_highlightItems = false;
bool GameMapGump::_showFootpads = false;
int GameMapGump::_gridlines = 0;

GameMapGump::GameMapGump() :
	Gump(), _displayDragging(false), _displayList(0), _draggingShape(0),
		_draggingFrame(0), _draggingFlags(0) {
	_displayList = new ItemSorter(2048);
}

GameMapGump::GameMapGump(int x, int y, int width, int height) :
		Gump(x, y, width, height, 0, FLAG_DONT_SAVE | FLAG_CORE_GUMP, LAYER_GAMEMAP),
		_displayList(0), _displayDragging(false), _draggingShape(0), _draggingFrame(0),
		_draggingFlags(0) {
	// Offset the gump. We want 0,0 to be the centre
	_dims.moveTo(-_dims.width() / 2, -_dims.height() / 2);

	_displayList = new ItemSorter(2048);
}

GameMapGump::~GameMapGump() {
	delete _displayList;
}

#ifdef TEMPLAR
bool GameMapGump::_templarPainting = false;

static Templar::SmoothCamera g_smoothCamera;

// Templar: where the camera may look, for "Keep camera in the level"
// (src/game/edge-camera.h): the floor and walls the Silencer can see from
// where he stands, up to the first wall each way (src/ui/map-rooms.h), so
// not the scenery behind walls or the space past the level's edge; grown or
// shrunk by camera_edge_margin world units. Found again three times a
// second, and at once on a new map or when he leaves the middle of the area.
static Templar::LevelGrid g_levelGrid;
static Templar::EdgeCamera g_edgeCamera;

static const Templar::LevelGrid &levelGrid(CurrentMap *map, int32 halfW, int32 halfH) {
	static int gridMap = -1, gridMargin = 0;
	static uint32 gridTick = 0;
	static int32 gridX = 0, gridY = 0;
	static bool gridDone = false;
	const int32 kCellSize = 32; // the map grid's cells
	const int32 kAlign = 1024;  // the area moves in these steps
	const uint32 kRefreshTicks = 20;
	// World units each side of him: the view reaches 2 * halfW + 4 * halfH
	// along a world axis; and a chunk more for the camera's moves.
	const int32 area = MAX<int32>(4096, 2 * halfW + 4 * halfH + 1024);
	const Actor *av = getControlledActor();
	if (!av)
		av = getMainActor();
	if (!av) {
		g_levelGrid.clear();
		gridDone = false;
		return g_levelGrid;
	}
	const Point3 p = av->getLocation();
	const int32 x = MAX<int32>(0, (p.x - area) / kAlign * kAlign);
	const int32 y = MAX<int32>(0, (p.y - area) / kAlign * kAlign);
	const int margin = CLIP(ConfMan.getInt("camera_edge_margin"), -1024, 4096);
	const uint32 tick = Kernel::get_instance()->getFrameNum();
	const bool newMap = (int)map->getNum() != gridMap;
	if (!newMap && gridDone && x == gridX && y == gridY && margin == gridMargin && tick - gridTick < kRefreshTicks)
		return g_levelGrid;
	const int w = (int)((MIN<int32>(p.x + area, MAP_NUM_CHUNKS * map->getChunkSize()) - x) / kCellSize) + 1;
	const int h = (int)((MIN<int32>(p.y + area, MAP_NUM_CHUNKS * map->getChunkSize()) - y) / kCellSize) + 1;
	Common::Array<uint8> cells;
	const int n = Templar::roomsVisibleCells(map, av, x, y, w, h, cells);
	gridMap = map->getNum();
	gridTick = tick;
	gridX = x;
	gridY = y;
	gridMargin = margin;
	gridDone = true;
	if (!n) {
		// Nowhere found (a map still loading, or he's somewhere odd): don't
		// hold the camera back at all.
		g_levelGrid.clear();
	} else {
		g_levelGrid.resetArea(x / kCellSize, y / kCellSize, w, h, kCellSize);
		for (int cy = 0; cy < h; cy++)
			for (int cx = 0; cx < w; cx++)
				if (cells[cy * w + cx])
					g_levelGrid.setCell(x / kCellSize + cx, y / kCellSize + cy);
		g_levelGrid.grow(margin >= 0 ? (margin + kCellSize / 2) / kCellSize : -((-margin + kCellSize / 2) / kCellSize));
	}
	if (newMap)
		g_edgeCamera.reset();
	return g_levelGrid;
}

// Templar: smooth on-screen motion and turns for actors (drawing only, see
// src/game/actor-smoothing.h). One state per actor drawn recently.
namespace {

struct ActorDraw {
	Templar::MotionSmoother motion;
	Templar::TurnBlender turn;
	uint32 seenTick = 0;
};

struct ActorDrawSettings {
	bool motion = false, all = false;
	int windowMs = 0;
	Templar::TurnBlendMode turn = Templar::kTurnSnap;
	int turnMs = 0;
	double logicMs = 0, nowMs = 0;
	uint32 tick = 0;
};

Common::HashMap<uint16, ActorDraw> g_actorDraw;
ActorDrawSettings g_ads;
uint32 g_adLastTick = 0xFFFFFFFF, g_adTickRealMs = 0, g_adPurgeTick = 0;

// Where a shape frame puts the head and shoulders, in screen pixels from the
// item's foot point: the middle of the frame's pixels in its top third.
// Smooth motion averages this point rather than the feet while an actor
// moves (src/game/actor-smoothing.h). Cached per shape and frame.
struct Anchor {
	int16 x, y;
};
Common::HashMap<uint32, Anchor> g_anchors;

bool frameAnchor(const Item *item, uint32 frameNum, double &ax, double &ay) {
	const uint32 key = (item->getShape() << 12) ^ frameNum;
	auto it = g_anchors.find(key);
	if (it == g_anchors.end()) {
		int16 cx = 0x7fff, cy = 0;
		const Shape *shape = item->getShapeObject();
		const ShapeFrame *frame = shape ? shape->getFrame(frameNum) : nullptr;
		if (frame) {
			const Graphics::Surface &src = frame->getSurface();
			const uint8 key8 = frame->_keycolor;
			int top = -1, bottom = -1;
			for (int y = 0; y < src.h && top < 0; y++) {
				const uint8 *row = static_cast<const uint8 *>(src.getBasePtr(0, y));
				for (int x = 0; x < src.w; x++)
					if (row[x] != key8) { top = y; break; }
			}
			for (int y = src.h - 1; y >= 0 && bottom < 0; y--) {
				const uint8 *row = static_cast<const uint8 *>(src.getBasePtr(0, y));
				for (int x = 0; x < src.w; x++)
					if (row[x] != key8) { bottom = y; break; }
			}
			if (top >= 0) {
				const int end = top + MAX(1, (bottom - top + 1) / 3);
				long sx = 0, sy = 0, n = 0;
				for (int y = top; y < end; y++) {
					const uint8 *row = static_cast<const uint8 *>(src.getBasePtr(0, y));
					for (int x = 0; x < src.w; x++)
						if (row[x] != key8) { sx += x; sy += y; n++; }
				}
				if (n) {
					cx = (int16)(sx / n - frame->_xoff);
					cy = (int16)(sy / n - frame->_yoff);
				}
			}
		}
		g_anchors.setVal(key, Anchor{cx, cy});
		it = g_anchors.find(key);
	}
	if (it->_value.x == 0x7fff)
		return false;
	ax = item->hasFlags(Item::FLG_FLIPPED) ? -it->_value.x : it->_value.x;
	ay = it->_value.y;
	return true;
}

// Read the settings and the clocks once per paint.
void beginActorDraw() {
	ActorDrawSettings &a = g_ads;
	// Smooth motion and turn blending are mothballed (Illuminerdi, 2026-12-15):
	// always off, the code kept dormant. Re-enable by reading the ini keys again.
	a.motion = false; // was ConfMan.getBool("actor_motion_smoothing")
	a.all = ConfMan.getBool("actor_motion_all");
	a.windowMs = CLIP(ConfMan.getInt("actor_motion_window_ms"), 0, 400);
	a.turn = Templar::kTurnSnap; // was ConfMan.getInt("turn_blend")
	a.turnMs = CLIP(ConfMan.getInt("turn_blend_ms"), 0, 1000);

	// The logic clock (kernel ticks), and the time being shown on it: the
	// real time since the tick changed, up to one logic frame (so a pause,
	// a menu or a slow frame stops it rather than running ahead).
	Kernel *kernel = Kernel::get_instance();
	const uint32 tick = kernel->getTickNum();
	const uint32 now = g_system->getMillis();
	if (tick != g_adLastTick) {
		g_adLastTick = tick;
		g_adTickRealMs = now;
	}
	a.tick = tick;
	a.logicMs = tick * (1000.0 / Kernel::TICKS_PER_SECOND);
	double since = (double)(uint32)(now - g_adTickRealMs);
	if (since > Templar::MotionSmoother::kFrameMs || kernel->isPaused())
		since = kernel->isPaused() ? 0.0 : Templar::MotionSmoother::kFrameMs;
	a.nowMs = a.logicMs + since;

	if (!a.motion && a.turn == Templar::kTurnSnap) {
		g_actorDraw.clear();
	} else if (tick - g_adPurgeTick > 120 || tick < g_adPurgeTick) {
		g_adPurgeTick = tick;
		Common::Array<uint16> gone;
		for (auto &e : g_actorDraw)
			if (tick - e._value.seenTick > 120 || tick < e._value.seenTick)
				gone.push_back(e._key);
		for (uint16 id : gone)
			g_actorDraw.erase(id);
	}
}

// Set up the display list's next AddItem for this actor: the smoothed
// offset, and the facing to draw (and fade) while it turns. Returns the
// frame to draw.
uint32 prepareActorDraw(ItemSorter *list, const Actor *actor) {
	const ActorDrawSettings &a = g_ads;
	uint32 frame = actor->getFrame();
	if (!a.motion && a.turn == Templar::kTurnSnap)
		return frame;
	if (!a.all && actor->getObjId() != kMainActorId)
		return frame;
	if (actor->hasFlags(Item::FLG_CONTAINED))
		return frame;

	ActorDraw &d = g_actorDraw[actor->getObjId()];
	if (d.seenTick && (a.tick - d.seenTick > 30 || a.tick < d.seenTick)) {
		// Not drawn for a while (off screen, a load): start afresh.
		d.motion.reset();
		d.turn.reset();
	}
	d.seenTick = a.tick;

	const Point3 p = actor->getLocation();
	int32 dx = 0, dy = 0;
	if (a.motion) {
		double ax = 0, ay = 0;
		frameAnchor(actor, actor->getFrame(), ax, ay);
		d.motion.update(p.x, p.y, p.z, a.logicMs, a.nowMs, a.windowMs, ax, ay);
		dx = d.motion.offsetX();
		dy = d.motion.offsetY();
	} else if (a.turn != Templar::kTurnSnap) {
		// Turns judge moving from the logic position, even
		// with motion smoothing off (no averaging: offset stays 0).
		d.motion.update(p.x, p.y, p.z, a.logicMs, a.nowMs, 0);
	} else {
		d.motion.reset();
	}

	int32 fadeFrame = -1;
	uint32 fadeAlpha = 0;
	bool otherFacing = false;
	if (a.turn != Templar::kTurnSnap) {
		// Only while it moves (its position changed in the last few ticks),
		// and only when its frame is the playing animation's frame for its
		// facing, so the in-between facings come from the same animation.
		const ActorAnimProcess *proc = dynamic_cast<ActorAnimProcess *>(
			Kernel::get_instance()->findProcess(actor->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE));
		const AnimAction *action = proc ? proc->getAnimAction() : nullptr;
		const int animFrame = proc ? proc->getCurrentAnimFrame() : -1;
		const int logicDir = (int)actor->getDir();
		bool usable = action && animFrame >= 0 && logicDir >= 0 && logicDir < 16 &&
			(action->getDirCount() == 8 || action->getDirCount() == 16) &&
			animFrame < (int)action->getSize();
		if (usable)
			usable = (uint32)action->getFrame((Direction)logicDir, animFrame)._frame == frame;
		const bool moving = usable && d.motion.movedWithin(a.logicMs, 150.0);
		const int step = usable && action->getDirCount() == 8 ? 2 : 1;
		const int shown = d.turn.update(logicDir, step, a.nowMs, a.turn, a.turnMs, moving);
		if (usable && shown != logicDir) {
			frame = action->getFrame((Direction)shown, animFrame)._frame;
			otherFacing = true;
		}
		if (usable && d.turn.fadeAlpha() > 0 && d.turn.fadeDir() != logicDir) {
			fadeFrame = action->getFrame((Direction)d.turn.fadeDir(), animFrame)._frame;
			fadeAlpha = d.turn.fadeAlpha();
			otherFacing = true;
		}
	} else {
		d.turn.reset();
	}

	list->SetNextDraw(dx, dy, fadeFrame, fadeAlpha, otherFacing);
	return frame;
}

} // namespace

// Templar: the camera the map is drawn from. It trails the logic camera
// through a spring so the screen scrolls evenly (src/game/smooth-camera.h):
// following the Silencer, and with the classic camera's jumps too. With
// "Keep camera in the level" on (camera_keep_in_level), the camera also
// stops where the view would show more of what he can't get to.
Point3 GameMapGump::smoothViewCamera(const Point3 &logic) {
	int ms = 0;
	if (ConfMan.hasKey("camera_smoothing_ms"))
		ms = CLIP(ConfMan.getInt("camera_smoothing_ms"), 0, 1000);
	// Following him, any jump of more than 160 px is a cut (a teleport). The
	// classic camera jumps by most of the view when he nears an edge (the
	// original's follow, Item::cruCameraFollow) or moves to a snap egg: glide
	// those too, and cut only what is further than the view is wide.
	const bool classic = !ConfMan.getBool("camera_on_player");
	g_smoothCamera.setSnapPixels(classic ? MAX(_dims.width(), _dims.height()) : 160);
	const bool stopAtEdges = ConfMan.getBool("camera_keep_in_level");
	if (ms <= 0 && !stopAtEdges) {
		g_smoothCamera.reset();
		_viewSmoothed = false;
		return logic;
	}
	_viewSmoothed = true;
	g_smoothCamera.setSmoothMs(ms);

	// Smooth the steady camera and add any earthquake shake back on top,
	// so quakes still shake.
	const Point3 quake = CameraProcess::GetEarthquakeOffset();
	Templar::CamPoint target = { logic.x - quake.x, logic.y - quake.y, logic.z };

	if (stopAtEdges) {
		CurrentMap *map = World::get_instance()->getCurrentMap();
		if (map) {
			// The camera's own target is the point kept on screen (the
			// Silencer, when the camera follows him): a scripted camera
			// looking elsewhere isn't pulled back to him.
			const int32 tsx = (int32)floor(Templar::camScreenX(target) + 0.5);
			const int32 tsy = (int32)floor(Templar::camScreenY(target) + 0.5);
			const int returnMs = CLIP(ConfMan.getInt("camera_edge_return_ms"), 0, 5000);
			g_edgeCamera.setBoxPercent(ConfMan.getInt("camera_edge_box"));
			target = g_edgeCamera.update(levelGrid(map, _dims.width() / 2, _dims.height() / 2), target, tsx, tsy, _dims.width() / 2, _dims.height() / 2,
			                             g_system->getMillis(), returnMs);
		}
	} else {
		g_edgeCamera.reset();
	}

	Templar::CamPoint v = g_smoothCamera.update(target, g_system->getMillis());
	if (stopAtEdges) {
		// The spring runs behind its target: don't let that lag push the
		// Silencer out of the middle of the view either.
		const Templar::CamPoint steady = { logic.x - quake.x, logic.y - quake.y, logic.z };
		int32 sx = g_smoothCamera.screenX(), sy = g_smoothCamera.screenY();
		Templar::EdgeCamera::keepInView(sx, sy, (int32)floor(Templar::camScreenX(steady) + 0.5),
		                                (int32)floor(Templar::camScreenY(steady) + 0.5), _dims.width() / 2, _dims.height() / 2,
		                                g_edgeCamera.boxPercent());
		if (sx != g_smoothCamera.screenX() || sy != g_smoothCamera.screenY())
			v = Templar::camFromScreen(sx, sy, v.z);
	}
	return Point3(v.x + quake.x, v.y + quake.y, v.z);
}
#endif

Point3 GameMapGump::GetCameraLocation(int lerp_factor) {
	CameraProcess *camera = CameraProcess::GetCameraProcess();
	if (camera) {
		return camera->GetLerped(lerp_factor);
	}
	return CameraProcess::GetCameraLocation();
}

void GameMapGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	World *world = World::get_instance();
	if (!world) return; // Is it possible the world doesn't exist?

	CurrentMap *map = world->getCurrentMap();
	if (!map) return;   // Is it possible the map doesn't exist?


	// Get the camera location
	Point3 loc = GetCameraLocation(lerp_factor);
#ifdef TEMPLAR
	{
		const Point3 logic = loc;
		loc = smoothViewCamera(logic);
		_viewCamera = loc;
		_viewOffset = loc - logic;
	}
#endif

	CameraProcess *camera = CameraProcess::GetCameraProcess();

	int zlimit = 1 << 16; // should be high enough

	const Item *roof = nullptr;
	if (camera) {
		uint16 roofid = camera->findRoof(lerp_factor);
		roof = getItem(roofid);
	} else
#ifdef TEMPLAR
	// Templar: no roof cut in Crusader (CameraProcess::findRoof).
	if (!GAME_IS_CRUSADER)
#endif
	{
		const Actor *av = getMainActor();
		Box b = av->getWorldBox();
		PositionInfo info = map->getPositionInfo(b, b, 0, 1);
		roof = info.roof;
	}

	if (roof) {
		zlimit = roof->getZ();
	}

	Common::Rect32 clipWindow = surf->getClippingRect();
#ifdef TEMPLAR
	Templar::profileBegin(Templar::kProfileSort);
#endif
	_displayList->BeginDisplayList(clipWindow, loc);
#ifdef TEMPLAR
	beginActorDraw();
#endif

	uint32 gametick = Kernel::get_instance()->getFrameNum();

	bool showEditorItems = Ultima8Engine::get_instance()->isShowEditorItems();

	// Get all the required items
	for (int cy = 0; cy < MAP_NUM_CHUNKS; cy++) {
		for (int cx = 0; cx < MAP_NUM_CHUNKS; cx++) {
			// Not fast, ignore
			if (!map->isChunkFast(cx, cy)) continue;

			const Common::List<Item *> *items = map->getItemList(cx, cy);

			if (!items) continue;

			for (auto item : *items) {
				if (!item) continue;

				item->setupLerp(gametick);
				item->doLerp(lerp_factor);

				if (item->getZ() >= zlimit && !item->getShapeInfo()->is_draw())
					continue;
				if (!showEditorItems && item->getShapeInfo()->is_editor())
					continue;
				if (item->hasFlags(Item::FLG_INVISIBLE)) {
					// special case: invisible avatar _is_ drawn
					// HACK: unless EXT_TRANSPARENT is also set.
					// (Used for hiding the avatar when drawing a full area map)

					if (item->getObjId() == kMainActorId) {
						if (item->hasExtFlags(Item::EXT_TRANSPARENT))
							continue;

#ifdef TEMPLAR
						const uint32 drawFrame = prepareActorDraw(_displayList, dynamic_cast<const Actor *>(item));
						_displayList->AddItem(item->getLerped(), item->getShape(), drawFrame,
							item->getFlags() & ~Item::FLG_INVISIBLE, item->getExtFlags() | Item::EXT_TRANSPARENT, 1);
						continue;
#endif
						_displayList->AddItem(item->getLerped(), item->getShape(), item->getFrame(),
							item->getFlags() & ~Item::FLG_INVISIBLE, item->getExtFlags() | Item::EXT_TRANSPARENT, 1);
					}

					continue;
				}
#ifdef TEMPLAR
				if (const Actor *actor = dynamic_cast<const Actor *>(item)) {
					const uint32 drawFrame = prepareActorDraw(_displayList, actor);
					_displayList->AddItem(item->getLerped(), item->getShape(), drawFrame,
						item->getFlags(), item->getExtFlags(), item->getObjId());
					continue;
				}
				// Card readers show their door ID's letter (game/keycard-art.h).
				const uint32 drawFrame = Templar::keycardDrawFrame(item);
				if (drawFrame != item->getFrame()) {
					_displayList->AddItem(item->getLerped(), item->getShape(), drawFrame,
						item->getFlags(), item->getExtFlags(), item->getObjId());
					continue;
				}
#endif
				_displayList->AddItem(item);
			}
		}
	}

	// Dragging:

	if (_displayDragging) {
		_displayList->AddItem(_draggingPos, _draggingShape, _draggingFrame,
		                      _draggingFlags, Item::EXT_TRANSPARENT);
	}

	int gridlines = _gridlines;
	if (gridlines < 0) {
		gridlines = map->getChunkSize();
	}

#ifdef TEMPLAR
	// Templar: the outline style of the search highlight, in the colour
	// chosen in Options > Gameplay (Crusader red by default), gently
	// pulsing, with a dark edge so it reads on any floor.
	{
		uint16 outlined = 0;
		const ItemSelectionProcess *sel = ItemSelectionProcess::get_instance();
		if (sel && Templar::searchSettings().highlight == Templar::kHighlightOutline)
			outlined = sel->getSelectedItem();
		_displayList->SetOutlineItem(outlined, Templar::searchOutlineColor(gametick), TEX32_PACK_RGBA(0, 0, 0, 160));
	}
#endif
#ifdef TEMPLAR
	Templar::profileEnd(Templar::kProfileSort);
	Templar::profileBegin(Templar::kProfileSprites);
#endif
	_displayList->PaintDisplayList(surf, _highlightItems, _showFootpads, gridlines);
#ifdef TEMPLAR
	// Templar: the Silencer's bullet tracers (src/game/bullet-tracers.h), over
	// the world at the logic time being shown (so they glide between frames).
	Templar::paintBulletTracers(surf, loc.x, loc.y, loc.z, g_ads.nowMs * Kernel::TICKS_PER_SECOND / 1000.0);
	// Templar: camera_edge_box_show (mothballed with the edge camera): the box the Silencer
	// is kept in with "Keep camera in the level" on (0,0 is the view centre).
	if (ConfMan.getBool("camera_keep_in_level") && ConfMan.getBool("camera_edge_box_show")) {
		const int pct = g_edgeCamera.boxPercent();
		const int32 bw = _dims.width() / 2 * pct / 100, bh = _dims.height() / 2 * pct / 100;
		const uint32 col = TEX32_PACK_RGB(0xFF, 0xD0, 0x20);
		surf->drawLine32(col, -bw, -bh, bw, -bh);
		surf->drawLine32(col, -bw, bh, bw, bh);
		surf->drawLine32(col, -bw, -bh, -bw, bh);
		surf->drawLine32(col, bw, -bh, bw, bh);
	}
#endif
#ifdef TEMPLAR
	Templar::profileEnd(Templar::kProfileSprites);
	// Templar: the search prompt (the Search / Use button, see-through, with
	// its hold ring) on the centre of the marked item, over everything.
	if (const ItemSelectionProcess *sel = ItemSelectionProcess::get_instance()) {
		if (const Item *it = getItem(sel->getSelectedItem())) {
			const Point3 ic = it->getCentre();
			const int32 sx = (ic.x - ic.y) / 4 - (loc.x - loc.y) / 4;
			const int32 sy = (ic.x + ic.y) / 8 - ic.z - ((loc.x + loc.y) / 8 - loc.z);
			Templar::paintSearchIcon(surf, sx, sy);
		}
	}
#endif
}

// Trace a click, and return ObjId
uint16 GameMapGump::TraceObjId(int32 mx, int32 my) {
	uint16 objId_ = Gump::TraceObjId(mx, my);
	if (objId_ && objId_ != 65535) return objId_;

	ParentToGump(mx, my);
	return _displayList->Trace(mx, my, 0, _highlightItems);
}

uint16 GameMapGump::TraceCoordinates(int mx, int my, Point3 &coords,
									 int offsetx, int offsety, Item *item) {
	int32 dxd = 0, dyd = 0, dzd = 0;
	if (item)
		item->getFootpadWorld(dxd, dyd, dzd);

	Point3 c = GetCameraLocation();
#ifdef TEMPLAR
	// The display list was drawn from the view camera: trace with it too.
	if (_viewSmoothed)
		c = _viewCamera;
#endif

	ItemSorter::HitFace face;
	ObjId trace = _displayList->Trace(mx, my, &face);

	Item *hit = getItem(trace);
	if (!hit) // strange...
		return 0;

	int32 hxd, hyd, hzd;
	Point3 h = hit->getLocation();
	hit->getFootpadWorld(hxd, hyd, hzd);

	// adjust mx (if dragged item wasn't 'picked up' at its origin)
	mx -= offsetx;
	my -= offsety;

	// mx = (coords.x - c.x - coords.y + c.y) / 4
	// my = (coords.x - c.x + coords.y - c.y) / 8 - coords.z + c.z

	// the below expressions solve these two equations to two of the coords,
	// while fixing the other coord

	switch (face) {
	case ItemSorter::Z_FACE:
		coords.x = 2 * mx + 4 * (my + h.z + hzd) + c.x - 4 * c.z;
		coords.y = -2 * mx + 4 * (my + h.z + hzd) + c.y - 4 * c.z;
		coords.z = h.z + hzd;
		break;
	case ItemSorter::X_FACE:
		coords.x = h.x + dxd;
		coords.y = -4 * mx + h.x + dxd - c.x + c.y;
		coords.z = -my + (h.x + dxd) / 4 - mx / 2 - c.x / 4 + c.z;
		break;
	case ItemSorter::Y_FACE:
		coords.x = 4 * mx + h.y + dyd + c.x - c.y;
		coords.y = h.y + dyd;
		coords.z = -my + mx / 2 + (h.y + dyd) / 4 - c.y / 4 + c.z;
		break;
	}

	return trace;
}

bool GameMapGump::GetLocationOfItem(uint16 itemid, int32 &gx, int32 &gy,
									int32 lerp_factor) {
	Item *item = getItem(itemid);
	if (!item)
		return false;

	Container *root = item->getRootContainer();
	if (root)
		item = root;

	if (item->hasFlags(Item::FLG_ETHEREAL))
		return false;

	// Hacks be us. Force the item into the fast area
	item->setupLerp(Kernel::get_instance()->getFrameNum());
	item->doLerp(lerp_factor);
	Point3 i = item->getLerped();

	// Get the camera's location
	Point3 c;
	CameraProcess *cam = CameraProcess::GetCameraProcess();
	if (cam)
		c = cam->GetLerped(lerp_factor, true);
	else
		c = CameraProcess::GetCameraLocation();
#ifdef TEMPLAR
	// Drawing (barks, the target reticle, ...) follows the smoothed view;
	// game logic asking whether an item is on screen keeps the logic camera.
	if (_templarPainting && _viewSmoothed)
		c += _viewOffset;
#endif

	// Screenspace bounding box bottom x coord (RNB x coord)
	gx = (i.x - i.y) / 4;
	// Screenspace bounding box bottom extent  (RNB y coord)
	gy = (i.x + i.y) / 8 - i.z;

	// Screenspace bounding box bottom x coord (RNB x coord)
	gx -= (c.x - c.y) / 4;
	// Screenspace bounding box bottom extent  (RNB y coord)
	gy -= (c.x + c.y) / 8 - c.z;

	return true;
}

Gump *GameMapGump::onMouseDown(int button, int32 mx, int32 my) {
	int32 sx = mx, sy = my;
	ParentToGump(sx, sy);
	GumpToScreenSpace(sx, sy);

	AvatarMoverProcess *amp = Ultima8Engine::get_instance()->getAvatarMoverProcess();
	if (button == Mouse::BUTTON_RIGHT || button == Mouse::BUTTON_LEFT) {
		amp->onMouseDown(button, sx, sy);
	}

	if (button == Mouse::BUTTON_LEFT || button == Mouse::BUTTON_RIGHT ||
	        button == Mouse::BUTTON_MIDDLE) {
		// we take all clicks
		return this;
	}

	return nullptr;
}

void GameMapGump::onMouseUp(int button, int32 mx, int32 my) {
	AvatarMoverProcess *amp = Ultima8Engine::get_instance()->getAvatarMoverProcess();
	if (button == Mouse::BUTTON_RIGHT || button == Mouse::BUTTON_LEFT) {
		amp->onMouseUp(button);
	}
}

void GameMapGump::onMouseClick(int button, int32 mx, int32 my) {
	MainActor *avatar = getMainActor();
	switch (button) {
	case Mouse::BUTTON_LEFT: {
		if (avatar->isInCombat()) break;

		if (Mouse::get_instance()->isMouseDownEvent(Mouse::BUTTON_RIGHT)) break;

		uint16 objID = TraceObjId(mx, my);
		Item *item = getItem(objID);
		if (item) {
			debugC(kDebugObject, "%s", item->dumpInfo().c_str());

			if (Ultima8Engine::get_instance()->isAvatarInStasis()) {
				debugC(kDebugObject, "Can't look: avatarInStasis");
			} else {
				item->callUsecodeEvent_look();
			}
		}
		break;
	}
	case Mouse::BUTTON_MIDDLE: {
		ParentToGump(mx, my);

		Point3 coords;
		uint16 objID = TraceCoordinates(mx, my, coords);
		Item *item = getItem(objID);
		if (item) {
			debugC(kDebugObject, "%s", item->dumpInfo().c_str());

			if (Ultima8Engine::get_instance()->isAvatarInStasis()) {
				debugC(kDebugObject, "Can't move: avatarInStasis");
			} else {
				Actor *avatarControlled = getControlledActor();
				PathfinderProcess *pfp = new PathfinderProcess(avatarControlled, coords);
				Kernel::get_instance()->killProcesses(avatarControlled->getObjId(), PathfinderProcess::PATHFINDER_PROC_TYPE, true);
				Kernel::get_instance()->addProcess(pfp);
			}
		}
	}
	default:
		break;
	}
}

void GameMapGump::onMouseDouble(int button, int32 mx, int32 my) {
	MainActor *avatar = getMainActor();
	switch (button) {
	case Mouse::BUTTON_LEFT: {
		if (avatar->isInCombat()) break;

		if (Mouse::get_instance()->isMouseDownEvent(Mouse::BUTTON_RIGHT)) break;

		uint16 objID = TraceObjId(mx, my);
		Item *item = getItem(objID);
		if (item) {
			debugC(kDebugObject, "%s", item->dumpInfo().c_str());

			int range = 128; // CONSTANT!
			if (GAME_IS_CRUSADER) {
				range = 512;
			}

			if (Ultima8Engine::get_instance()->isAvatarInStasis()) {
				debugC(kDebugObject, "Can't use: avatarInStasis");
				break;
			}

			if (dynamic_cast<Actor *>(item) ||
			        avatar->canReach(item, range)) {
				// call the 'use' event
				item->use();
			} else {
				Mouse::get_instance()->flashCrossCursor();
			}
		}
		break;
	}
	default:
		break;
	}
}

void GameMapGump::IncSortOrder(int count) {
	_displayList->IncSortLimit(count);
}

bool GameMapGump::StartDraggingItem(Item *item, int mx, int my) {
//	ParentToGump(mx, my);

	bool hackMover = Ultima8Engine::get_instance()->isHackMoverEnabled();
	if (!hackMover) {
		if (!item->canDrag())
			return false;

		MainActor *avatar = getMainActor();
		if (!avatar->canReach(item, 128))
			return false;  // CONSTANT!
	}

	// get item offset
	int32 itemx = 0;
	int32 itemy = 0;
	GetLocationOfItem(item->getObjId(), itemx, itemy);
	Mouse::get_instance()->setDraggingOffset(mx - itemx, my - itemy);

	return true;
}

bool GameMapGump::DraggingItem(Item *item, int mx, int my) {
	// determine target location and set dragging_x/y/z
	int32 dox, doy;
	Mouse::get_instance()->getDraggingOffset(dox, doy);

	_draggingShape = item->getShape();
	_draggingFrame = item->getFrame();
	_draggingFlags = item->getFlags();
	_displayDragging = true;

	// determine if item can be dropped here

	ObjId trace = TraceCoordinates(mx, my, _draggingPos, dox, doy, item);
	if (!trace)
		return false;

	MainActor *avatar = getMainActor();
	if (trace == kMainActorId) { // dropping on self
		ObjId bp = avatar->getEquip(ShapeInfo::SE_BACKPACK);
		Container *backpack = getContainer(bp);
		return  backpack->CanAddItem(item, true);
	}

	bool hackMover = Ultima8Engine::get_instance()->isHackMoverEnabled();
	if (hackMover) {
		Mouse::get_instance()->setMouseCursor(Mouse::MOUSE_TARGET);
		return true;
	}

	bool throwing = false;
	if (!avatar->canReach(item, 128, // CONSTANT!
	                      _draggingPos.x, _draggingPos.y, _draggingPos.z)) {
		// can't reach, so see if we can throw
		int throwrange = item->getThrowRange();
		if (throwrange && avatar->canReach(item, throwrange, _draggingPos.x,
										   _draggingPos.y, _draggingPos.z)) {
			int speed = 64 - item->getTotalWeight() + avatar->getStr();
			if (speed < 1) speed = 1;
			Point3 pt = avatar->getLocation();
			MissileTracker t(item, 1, pt.x, pt.y, pt.z,
							 _draggingPos.x, _draggingPos.y, _draggingPos.z,
							 speed, 4);
			if (t.isPathClear())
				throwing = true;
			else
				return false;
		} else {
			return false;
		}
	}

	if (!item->canExistAt(_draggingPos))
		return false;

	if (throwing)
		Mouse::get_instance()->setMouseCursor(Mouse::MOUSE_TARGET);

	return true;
}

void GameMapGump::DraggingItemLeftGump(Item *item) {
	_displayDragging = false;
}


void GameMapGump::StopDraggingItem(Item *item, bool moved) {
	_displayDragging = false;

	if (!moved) return; // nothing to do

	// make items on top of item fall and call release on supporting items
	item->grab();
}

void GameMapGump::DropItem(Item *item, int mx, int my) {
	int32 dox, doy;
	Mouse::get_instance()->getDraggingOffset(dox, doy);

	_displayDragging = false;
	Actor *avatar = getMainActor();

	ObjId trace = TraceCoordinates(mx, my, _draggingPos, dox, doy, item);
	Item *targetitem = getItem(trace);
	bool canReach = avatar->canReach(item, 128, // CONSTANT!
									_draggingPos.x, _draggingPos.y, _draggingPos.z);

	bool hackMover = Ultima8Engine::get_instance()->isHackMoverEnabled();
	if (hackMover)
		canReach = true;

	if (item->getShapeInfo()->hasQuantity()) {
		if (item->getQuality() > 1) {
			// more than one, so see if we should ask if we should split it up
			Item *splittarget = nullptr;

			// also try to combine
			if (canReach && targetitem && item->canMergeWith(targetitem)) {
				splittarget = targetitem;
			}

			if (!splittarget) {
				// create new item
				splittarget = ItemFactory::createItem(
					item->getShape(), item->getFrame(), 0,
					item->getFlags() & (Item::FLG_DISPOSABLE | Item::FLG_OWNED | Item::FLG_INVISIBLE | Item::FLG_FLIPPED | Item::FLG_FAST_ONLY | Item::FLG_LOW_FRICTION), item->getNpcNum(), item->getMapNum(),
					item->getExtFlags() & (Item::EXT_SPRITE | Item::EXT_HIGHLIGHT | Item::EXT_TRANSPARENT), true);
				if (!splittarget) {
					warning("ContainerGump failed to create item (%u,%u) while splitting",
							item->getShape(), item->getFrame());
					return;
				}
			}

			SliderGump *slidergump = new SliderGump(100, 100,
													0, item->getQuality(),
													item->getQuality());
			slidergump->InitGump(0);
			slidergump->CreateNotifier(); // manually create notifier
			Process *notifier = slidergump->GetNotifyProcess();
			SplitItemProcess *splitproc = new SplitItemProcess(item, splittarget);
			Kernel::get_instance()->addProcess(splitproc);
			splitproc->waitFor(notifier);
			item = splittarget;
		} else {
			// try to combine items
			if (canReach && targetitem && item->canMergeWith(targetitem)) {
				uint16 newquant = targetitem->getQuality() + item->getQuality();
				if (newquant > Item::MAX_QUANTITY) {
					item->setQuality(newquant - Item::MAX_QUANTITY);
					targetitem->setQuality(Item::MAX_QUANTITY);
					// maybe this isn't needed? original doesn't do it here..
					targetitem->callUsecodeEvent_combine();
				} else {
					targetitem->setQuality(newquant);
					targetitem->callUsecodeEvent_combine();
					// combined, so delete other
					item->destroy();
				}
				return;
			}
		}
	}

	if (trace == kMainActorId) { // dropping on self
		ObjId bp = avatar->getEquip(ShapeInfo::SE_BACKPACK);
		Container *backpack = getContainer(bp);
		if (backpack && item->moveToContainer(backpack)) {
			debugC(kDebugObject, "Dropped item in backpack");
			item->randomGumpLocation();
			return;
		}
	}

	if (!canReach) {
		// can't reach, so throw
		debugC(kDebugObject, "Throwing item to (%d, %d, %d)",
			   _draggingPos.x, _draggingPos.y, _draggingPos.z);
		int speed = 64 - item->getTotalWeight() + avatar->getStr();
		if (speed < 1)
			speed = 1;
		Point3 pt = avatar->getLocation();
		// CHECKME: correct position to throw from?
		// CHECKME: correct events triggered when doing this move?
		item->move(pt.x, pt.y, pt.z + 24);
		int32 tx, ty;
		tx = _draggingPos.x;
		ty = _draggingPos.y;
		int inaccuracy = 4 * (30 - avatar->getDex());
		if (inaccuracy < 20)
			inaccuracy = 20; // just in case dex > 25

		Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
		tx += rs.getRandomNumberRngSigned(-inaccuracy, inaccuracy);
		ty += rs.getRandomNumberRngSigned(-inaccuracy, inaccuracy);
		MissileTracker t(item, 1, tx, ty, _draggingPos.z,
		                 speed, 4);
		t.launchItem();

		Direction dir = Direction_GetWorldDir(_draggingPos.y - pt.y,
											  _draggingPos.x - pt.x,
											   dirmode_8dirs);
		avatar->doAnim(Animation::stand, dir);
	} else {
		debugC(kDebugObject, "Dropping item at (%d, %d, %d)",
			   _draggingPos.x, _draggingPos.y, _draggingPos.z);

		// CHECKME: collideMove and grab (in StopDraggingItem)
		// both call release on supporting items.

		item->collideMove(_draggingPos.x, _draggingPos.y, _draggingPos.z,
		                  true, true); // teleport item
		item->fall();
	}
}

void GameMapGump::RenderSurfaceChanged() {
	// Resize the desktop gump to match the parent
	Common::Rect32 new_dims = _parent->getDims();
	_dims.setWidth(new_dims.width());
	_dims.setHeight(new_dims.height());

	// Offset the gump. We want 0,0 to be the centre
	_dims.moveTo(-_dims.width() / 2, -_dims.height() / 2);

	Gump::RenderSurfaceChanged();
}

void GameMapGump::saveData(Common::WriteStream *ws) {
	warning("Trying to save GameMapGump");
}

bool GameMapGump::loadData(Common::ReadStream *rs, uint32 version) {
	warning("Trying to load GameMapGump");

	return false;
}

} // End of namespace Ultima8
} // End of namespace Ultima
