/* Templar: No Misgivings
 *
 * The full map screen: the helmet minimap's wireframe map of the level,
 * filling the screen, showing everything the Silencer has seen so far (fog
 * of war). The d-pad / left stick / arrow keys move around it, the shoulder
 * buttons (Q / E) zoom, A (Enter) centres it on him again.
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

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "game/templar-stats.h"
#include "ui/menu-gump.h"
#include "ui/map-data.h"
#include "ui/map-rooms.h"
#include "ui/minimap-hud.h"
#include "ui/templar-ui.h"

#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/misc/direction.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/world.h"

#include <math.h>

namespace Templar {
namespace UI {

using namespace Ultima::Ultima8;

namespace {

// World units per map pixel (canvas pixels) for each zoom step.
const int kZooms[] = { 8, 16, 32, 64 };
const int kZoomCount = 4;
// How far one press moves the view, in map pixels.
const int kPanStep = 24;

uint32 phosphor(int a) { return rgba(60, 200, 60, a); }
uint32 phosphorBright(int a) { return rgba(170, 245, 150, a); }

class MapScreen : public MenuScreen {
public:
	MapScreen() {
		MainActor *av = getMainActor();
		const CurrentMap *map = World::get_instance()->getCurrentMap();
		_mapNum = map->getNum();
		const Point3 p = av->getLocation();
		int32 xd, yd, zd;
		av->getFootpadWorld(xd, yd, zd);
		_playerX = p.x - xd / 2;
		_playerY = p.y - yd / 2;
		_dir = (int)av->getDir();
		const int32 height = mapAvatarHeight(av);

		// Only the area he has seen is ever drawn, so only build that.
		int32 x0, y0, x1, y1;
		if (!fogBounds(_mapNum, x0, y0, x1, y1)) {
			x0 = _playerX - 2048; y0 = _playerY - 2048;
			x1 = _playerX + 2048; y1 = _playerY + 2048;
		}
		_gridX = MAX<int32>(0, (x0 / kCell - 2) * kCell);
		_gridY = MAX<int32>(0, (y0 / kCell - 2) * kCell);
		_gridW = (x1 - _gridX) / kCell + 4;
		_gridH = (y1 - _gridY) / kCell + 4;
		Common::Array<MapBlip> blips;
		rasterizeMap(map, av, mapFloorZ(av), height, _gridX, _gridY, _gridW, _gridH, _grid, minimapSettings().blips ? &blips : nullptr);
		const bool fog = minimapSettings().fog;
		// People he can see right now (before the fog hides any walls).
		for (const MapBlip &b : blips)
			if (lineOfSight(_grid, _gridW, _gridH, _gridX, _gridY, _playerX, _playerY, b.x, b.y))
				_blips.push_back(b);
		// Rooms he can never get into, and rooms flipped by hand, stay off.
		roomsHide(map, av, mapFloorZ(av), height, _gridX, _gridY, _gridW, _gridH, _grid, false);
		for (int gy = 0; gy < _gridH; gy++)
			for (int gx = 0; gx < _gridW; gx++)
				if (fog && !fogSeen(_mapNum, _gridX + gx * kCell + kCell / 2, _gridY + gy * kCell + kCell / 2))
					_grid[gy * _gridW + gx] = kNone;
	}

	Backdrop backdrop() const override { return kBackdropTech; }
	void tick(uint32 now) override { _now = now; }

	void layout(int w, int h) override {
		_titleH = Painter::fontHeight(kFontTitle);
		const int top = 12 + _titleH + 8;
		_panel = Common::Rect(12, top, w - 12, h - 26);
	}

	bool input(MenuInput in) override {
		const int k = kZooms[_zoom];
		switch (in) {
		case kInLeft: case kInRight: {
			// Screen x is world dx - dy.
			const int du = (in == kInRight ? 1 : -1) * kPanStep * k;
			_panX += du / 2;
			_panY -= du / 2;
			_menu->playSound(0);
			return true;
		}
		case kInUp: case kInDown: {
			// Screen y is (dx + dy) / 2.
			const int dv = (in == kInDown ? 1 : -1) * kPanStep * k;
			_panX += dv;
			_panY += dv;
			_menu->playSound(0);
			return true;
		}
		case kInTabPrev:
		case kInTabNext: {
			const int z = CLIP(_zoom + (in == kInTabNext ? -1 : 1), 0, kZoomCount - 1);
			if (z != _zoom) {
				_zoom = z;
				_menu->playSound(0);
			}
			return true;
		}
		case kInAccept:
			_panX = _panY = 0;
			_menu->playSound(1);
			return true;
		case kInStart:
		case kInAction3:
			_menu->playSound(2);
			_menu->pop();
			return true;
		default:
			return MenuScreen::input(in);
		}
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInUp, "MOVE"});
		out.push_back({kInTabPrev, ""});
		out.push_back({kInTabNext, "ZOOM"});
		out.push_back({kInAccept, "CENTRE"});
		out.push_back({kInBack, "BACK"});
	}

	void paint(Painter &p) override {
		// The game has no level names, only numbered missions (from the
		// briefing that started it; saves from before that know none yet).
		// The title font has letters only, so the number is spelled out.
		static const char *const kNumbers[] = { "", "ONE", "TWO", "THREE", "FOUR", "FIVE", "SIX", "SEVEN", "EIGHT",
		                                        "NINE", "TEN", "ELEVEN", "TWELVE", "THIRTEEN", "FOURTEEN", "FIFTEEN" };
		const uint32 mission = gameStats().mission;
		p.text(kFontTitle, mission >= 1 && mission < ARRAYSIZE(kNumbers) ? Common::String::format("MISSION %s", kNumbers[mission])
		                                                                  : Common::String("MAP"), _panel.left, 12);
		const int k = kZooms[_zoom];
		static const char *const kZoomNames[] = { "CLOSE", "NORMAL", "WIDE", "WIDEST" };
		p.text(kFontSmall, Common::String::format("AREA %u   ZOOM %s", _mapNum, kZoomNames[_zoom]),
		       _panel.right, 12 + _titleH - 10, kAlignRight, kColGrey);

		const Common::Rect &r = _panel;
		const int w = r.width(), h = r.height();
		const int32 cx = _playerX + _panX, cy = _playerY + _panY;
		const int ch = 7;

		// Classify every pixel of the panel (like the minimap).
		_kinds.resize(w * h);
		const int sub = MAX(1, k / kCell); // cells per pixel step when zoomed out
		for (int y = 0; y < h; y++) {
			const int v2 = 2 * (y - h / 2);
			for (int x = 0; x < w; x++) {
				const int u = x - w / 2;
				const int32 wx = cx + k * (u + v2) / 2, wy = cy + k * (v2 - u) / 2;
				uint8 kind = cellAt(wx, wy);
				if (sub > 1) {
					// Zoomed out: a pixel covers several cells; keep the strongest.
					for (int j = 0; j < sub && kind < kWall; j++)
						for (int i = 0; i < sub && kind < kWall; i++)
							kind = MAX(kind, cellAt(wx + i * kCell - k / 4, wy + j * kCell - k / 4));
				}
				_kinds[y * w + x] = kind;
			}
		}

		auto inside = [&](int x, int y) {
			const int ix = MIN(x, w - 1 - x), iy = MIN(y, h - 1 - y);
			return x >= 0 && y >= 0 && x < w && y < h && ix + iy >= ch;
		};
		static const uint32 kFill[] = { 0, phosphor(34), 0, phosphor(125) };
		static const uint32 kEdge[] = { 0, phosphor(110), 0, phosphorBright(255) };
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				if (!inside(x, y))
					continue;
				p.blendPixel(r.left + x, r.top + y, rgba(0, (y & 1) ? 3 : 10, 0, 255));
				const uint8 kd = _kinds[y * w + x];
				if (kd == kNone)
					continue;
				bool edge = (x > 0 && _kinds[y * w + x - 1] < kd) || (x < w - 1 && _kinds[y * w + x + 1] < kd) ||
				            (y > 0 && _kinds[(y - 1) * w + x] < kd) || (y < h - 1 && _kinds[(y + 1) * w + x] < kd);
				p.blendPixel(r.left + x, r.top + y, edge ? kEdge[kd] : kFill[kd]);
			}
		}

		// People.
		const double pulse = 0.5 + 0.5 * sin(_now / 120.0);
		for (const MapBlip &b : _blips) {
			const int32 dx = b.x - cx, dy = b.y - cy;
			const int bx = w / 2 + (dx - dy) / k, by = h / 2 + (dx + dy) / (2 * k);
			if (!inside(bx, by))
				continue;
			const uint32 c = b.enemy ? rgba(238, 56, 48, 150 + (int)(105 * pulse)) : rgba(190, 196, 190, 200);
			p.blendPixel(r.left + bx, r.top + by, c | 0xFF000000);
			p.blendPixel(r.left + bx - 1, r.top + by, c);
			p.blendPixel(r.left + bx + 1, r.top + by, c);
			p.blendPixel(r.left + bx, r.top + by - 1, c);
			p.blendPixel(r.left + bx, r.top + by + 1, c);
		}

		// The Silencer: a bigger arrowhead than on the minimap.
		{
			const int32 dx = _playerX - cx, dy = _playerY - cy;
			const int px = w / 2 + (dx - dy) / k, py = h / 2 + (dx + dy) / (2 * k);
			const double ang = _dir * (M_PI / 8.0);
			const double wx = sin(ang), wy = -cos(ang);
			double fx = wx - wy, fy = (wx + wy) / 2.0;
			const double len = sqrt(fx * fx + fy * fy);
			fx /= len;
			fy /= len;
			const double lx = -fy, ly = fx;
			const Common::Point tip(px + (int)lround(fx * 7), py + (int)lround(fy * 7));
			const Common::Point bl(px + (int)lround(-fx * 4 + lx * 5), py + (int)lround(-fy * 4 + ly * 5));
			const Common::Point br(px + (int)lround(-fx * 4 - lx * 5), py + (int)lround(-fy * 4 - ly * 5));
			const uint32 mk = rgba(225, 255, 215, 255);
			auto seg = [&](Common::Point a, Common::Point b) {
				const int dxl = ABS(b.x - a.x), dyl = -ABS(b.y - a.y);
				const int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
				int err = dxl + dyl;
				for (;;) {
					if (inside(a.x, a.y))
						p.blendPixel(r.left + a.x, r.top + a.y, mk);
					if (a.x == b.x && a.y == b.y)
						break;
					const int e2 = 2 * err;
					if (e2 >= dyl) { err += dyl; a.x += sx; }
					if (e2 <= dxl) { err += dxl; a.y += sy; }
				}
			};
			const Common::Point c(px, py);
			seg(tip, bl);
			seg(tip, br);
			seg(bl, c);
			seg(br, c);
		}

		// Frame: chamfered outline, bright corner ticks.
		const uint32 fr = phosphor(210), br = phosphorBright(255);
		p.hline(r.left + ch, r.right - 1 - ch, r.top, fr);
		p.hline(r.left + ch, r.right - 1 - ch, r.bottom - 1, fr);
		p.vline(r.left, r.top + ch, r.bottom - 1 - ch, fr);
		p.vline(r.right - 1, r.top + ch, r.bottom - 1 - ch, fr);
		for (int i = 0; i <= ch; i++) {
			p.blendPixel(r.left + i, r.top + ch - i, fr);
			p.blendPixel(r.right - 1 - i, r.top + ch - i, fr);
			p.blendPixel(r.left + i, r.bottom - 1 - ch + i, fr);
			p.blendPixel(r.right - 1 - i, r.bottom - 1 - ch + i, fr);
		}
		p.hline(r.left + ch, r.left + ch + 16, r.top + 1, br);
		p.hline(r.right - 1 - ch - 16, r.right - 1 - ch, r.top + 1, br);
		p.hline(r.left + ch, r.left + ch + 16, r.bottom - 2, br);
		p.hline(r.right - 1 - ch - 16, r.right - 1 - ch, r.bottom - 2, br);
	}

private:
	uint8 cellAt(int32 wx, int32 wy) const {
		if (wx < _gridX || wy < _gridY)
			return kNone;
		const int gx = (wx - _gridX) / kCell, gy = (wy - _gridY) / kCell;
		if (gx >= _gridW || gy >= _gridH)
			return kNone;
		return _grid[gy * _gridW + gx];
	}

	uint32 _mapNum = 0;
	int32 _playerX = 0, _playerY = 0;
	int _dir = 0;
	Common::Array<uint8> _grid;
	int32 _gridX = 0, _gridY = 0;
	int _gridW = 0, _gridH = 0;
	Common::Array<MapBlip> _blips;
	Common::Array<uint8> _kinds;
	int _zoom = 1;
	int32 _panX = 0, _panY = 0;
	uint32 _now = 0;
	int _titleH = 0;
	Common::Rect _panel;
};

} // anonymous namespace

MenuScreen *createMapScreen() {
	return new MapScreen();
}

} // End of namespace UI

void openMapScreen() {
	using namespace Ultima::Ultima8;
	MainActor *av = getMainActor();
	if (!av || av->hasActorFlags(Actor::ACT_DEAD))
		return;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	if (!desktop || desktop->FindGump<ModalGump>())
		return;
	UI::TemplarMenuGump::open(new UI::MapScreen());
}

} // End of namespace Templar
