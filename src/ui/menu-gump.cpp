/* Templar: No Misgivings
 *
 * The controller-friendly menu gump and screen base class (see menu-gump.h).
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

#include "ui/menu-gump.h"
#include "ui/templar-ui.h"
#include "game/templar-search.h"

#include "common/config-manager.h"
#include "common/system.h"
#include "common/keyboard.h"

#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/audio/music_process.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/ultima8.h"
#include "platform/zoom.h"

namespace Templar {
namespace UI {

using namespace Ultima::Ultima8;

// ---------------------------------------------------------------------------
// MenuScreen
// ---------------------------------------------------------------------------

Widget &MenuScreen::add(int id, Widget::Kind kind, const Common::Rect &r, const Common::String &label,
                        const Common::String &desc) {
	Widget w;
	w.id = id;
	w.kind = kind;
	w.rect = r;
	w.label = label;
	w.desc = desc;
	if (kind == Widget::kStatic)
		w.focusable = false;
	_widgets.push_back(w);
	return _widgets.back();
}

Widget *MenuScreen::focused() {
	if (_focus < 0 || _focus >= (int)_widgets.size())
		return nullptr;
	return &_widgets[_focus];
}

Widget *MenuScreen::findWidget(int id) {
	for (auto &w : _widgets)
		if (w.id == id)
			return &w;
	return nullptr;
}

void MenuScreen::setFocusId(int id) {
	for (uint i = 0; i < _widgets.size(); i++) {
		if (_widgets[i].id == id && _widgets[i].focusable) {
			_focus = i;
			return;
		}
	}
}

void MenuScreen::focusFirst() {
	_focus = -1;
	for (uint i = 0; i < _widgets.size(); i++) {
		if (_widgets[i].focusable && _widgets[i].enabled) {
			_focus = i;
			return;
		}
	}
}

int MenuScreen::widgetAt(const Common::Point &p) const {
	for (uint i = 0; i < _widgets.size(); i++)
		if (_widgets[i].focusable && !_widgets[i].hidden && _widgets[i].rect.contains(p))
			return i;
	return -1;
}

bool MenuScreen::moveFocus(MenuInput dir) {
	if (_widgets.empty())
		return false;
	if (_focus < 0) {
		focusFirst();
		return _focus >= 0;
	}
	const Common::Rect &cur = _widgets[_focus].rect;
	const int cx = (cur.left + cur.right) / 2, cy = (cur.top + cur.bottom) / 2;
	int best = -1, bestScore = 0x7FFFFFFF;
	// Nearest widget in that direction; sideways distance counts double.
	for (uint i = 0; i < _widgets.size(); i++) {
		const Widget &w = _widgets[i];
		if ((int)i == _focus || !w.focusable)
			continue;
		const int wx = (w.rect.left + w.rect.right) / 2, wy = (w.rect.top + w.rect.bottom) / 2;
		int along, across;
		switch (dir) {
		case kInUp:    along = cy - wy; across = ABS(wx - cx); break;
		case kInDown:  along = wy - cy; across = ABS(wx - cx); break;
		case kInLeft:  along = cx - wx; across = ABS(wy - cy); break;
		case kInRight: along = wx - cx; across = ABS(wy - cy); break;
		default: return false;
		}
		if (along <= 2)
			continue;
		int score = along + across * 2;
		if (score < bestScore) {
			bestScore = score;
			best = i;
		}
	}
	if (best < 0 && (dir == kInUp || dir == kInDown)) {
		// Wrap around: the farthest widget the other way in the same column.
		for (uint i = 0; i < _widgets.size(); i++) {
			const Widget &w = _widgets[i];
			if ((int)i == _focus || !w.focusable)
				continue;
			const int wx = (w.rect.left + w.rect.right) / 2, wy = (w.rect.top + w.rect.bottom) / 2;
			int score = (dir == kInDown ? wy : -wy) + ABS(wx - cx) * 4;
			if (best < 0 || score < bestScore) {
				bestScore = score;
				best = i;
			}
		}
	}
	if (best < 0)
		return false;
	_focus = best;
	return true;
}

bool MenuScreen::input(MenuInput in) {
	Widget *w = focused();
	switch (in) {
	case kInUp:
	case kInDown:
		if (moveFocus(in)) {
			_menu->playSound(0);
			return true;
		}
		return false;
	case kInLeft:
	case kInRight:
		if (w && w->adjustable() && w->enabled) {
			const int d = in == kInLeft ? -1 : 1;
			int old = w->value;
			if (w->kind == Widget::kToggle)
				w->value = w->value ? 0 : 1;
			else if (w->kind == Widget::kSlider)
				w->value = CLIP(w->value + d * w->step, w->min, w->max);
			else if (!w->choices.empty())
				w->value = (w->value + d + w->choices.size()) % w->choices.size();
			if (w->value != old) {
				_menu->playSound(0);
				changed(*w);
			}
			return true;
		}
		if (moveFocus(in)) {
			_menu->playSound(0);
			return true;
		}
		return false;
	case kInAccept:
	case kInStart:
		if (!w)
			return false;
		if (!w->enabled) {
			_menu->playSound(3);
			return true;
		}
		if (w->kind == Widget::kToggle) {
			w->value = w->value ? 0 : 1;
			_menu->playSound(1);
			changed(*w);
			return true;
		}
		if (w->kind == Widget::kChoice && !w->choices.empty()) {
			w->value = (w->value + 1) % w->choices.size();
			_menu->playSound(1);
			changed(*w);
			return true;
		}
		if (w->kind == Widget::kButton || w->kind == Widget::kSlot) {
			_menu->playSound(1);
			activate(*w);
			return true;
		}
		return false;
	case kInBack:
		if (back()) {
			_menu->playSound(2);
			_menu->pop();
		}
		return true;
	default:
		return false;
	}
}

void MenuScreen::prompts(Common::Array<Prompt> &out) const {
	out.push_back({kInAccept, "SELECT"});
	out.push_back({kInBack, "BACK"});
}

void MenuScreen::paint(Painter &p) {
	for (uint i = 0; i < _widgets.size(); i++)
		if (!_widgets[i].hidden)
			paintWidget(p, _widgets[i], (int)i == _focus);
}

int MenuScreen::valueFont() const {
	const int arrows = 2 * (Painter::textWidth(kFontItem, ">") + 8);
	for (const Widget &w : _widgets) {
		int vw = 0;
		switch (w.kind) {
		case Widget::kToggle:
			vw = Painter::textWidth(kFontItem, "OFF") + arrows;
			break;
		case Widget::kChoice:
			for (const Common::String &c : w.choices)
				vw = MAX(vw, Painter::textWidth(kFontItem, c) + arrows);
			break;
		case Widget::kStatic:
		case Widget::kButton:
			vw = w.detail.empty() ? 0 : Painter::textWidth(kFontItem, w.detail);
			break;
		default:
			break;
		}
		if (vw && 12 + Painter::textWidth(kFontItem, w.label) + 16 + vw + 10 > w.rect.width())
			return kFontSmall;
	}
	return kFontItem;
}

void MenuScreen::paintWidget(Painter &p, const Widget &w, bool focused) {
	const Common::Rect &r = w.rect;
	if (focused)
		p.focusBar(r);
	uint32 tint = !w.enabled ? kColGreenDim : (focused ? kColGreenBright : kColGreen);
	const int ty = r.top + (r.height() - Painter::fontHeight(kFontItem)) / 2 + 1;
	p.text(kFontItem, w.label, r.left + 12, ty, kAlignLeft, tint);

	// Every value on the right (on/off, choices, percentages, details) is
	// drawn the same way: the item font in red, brighter when focused, with
	// red arrows either side of a focused value that can be changed.
	const int vx = r.right - 10;
	const uint32 vcol = !w.enabled ? kColRedDark : (focused ? kColRedBright : kColRed);
	const int vf = valueFont();
	const int gap = vf == kFontItem ? 8 : 4;
	const int vy = vf == kFontItem ? ty : r.top + (r.height() - Painter::fontHeight(vf)) / 2 + 1;
	const int arrowW = Painter::textWidth(vf, ">");
	auto value = [&](const Common::String &v, bool arrows) {
		if (v.empty())
			return;
		const int right = arrows ? vx - arrowW - gap : vx;
		p.text(vf, v, right, vy, kAlignRight, vcol | 0xFF000000);
		if (arrows) {
			const int tw = Painter::textWidth(vf, v);
			p.text(vf, "<", right - tw - gap, vy, kAlignRight, kColRedBright | 0xFF000000);
			p.text(vf, ">", vx, vy, kAlignRight, kColRedBright | 0xFF000000);
		}
	};
	const bool arrows = focused && w.enabled;
	switch (w.kind) {
	case Widget::kToggle:
		value(w.value ? "ON" : "OFF", arrows);
		break;
	case Widget::kSlider: {
		const int pctW = MAX(Painter::textWidth(vf, "100%"),
			w.widestDetail.empty() ? 0 : Painter::textWidth(vf, w.widestDetail));
		const int bw = MIN(150, r.width() / 2 - 20);
		Common::Rect bar(vx - pctW - 12 - bw, r.top + 5, vx - pctW - 12, r.bottom - 5);
		p.slider(bar, w.value, w.min, w.max, focused);
		int pct = w.max > w.min ? (w.value - w.min) * 100 / (w.max - w.min) : 0;
		// A slider can name its value (e.g. "120 MS") instead of a percentage.
		value(w.detail.empty() ? Common::String::format("%d%%", pct) : w.detail, false);
		break;
	}
	case Widget::kChoice:
		value(w.choices.empty() ? Common::String() : w.choices[w.value], arrows);
		break;
	case Widget::kStatic:
	case Widget::kButton:
		value(w.detail, false);
		break;
	case Widget::kSlot:
		// Save slot numbers: a small label, not a setting.
		if (!w.detail.empty())
			p.text(kFontSmall, w.detail, vx, ty + 1, kAlignRight, focused ? kColWhite : kColGrey);
		break;
	}
}

// ---------------------------------------------------------------------------
// TemplarMenuGump
// ---------------------------------------------------------------------------

DEFINE_RUNTIME_CLASSTYPE_CODE(TemplarMenuGump)

static Common::Rect32 screenDims() {
	return Ultima8Engine::get_instance()->getRenderScreen()->getSurfaceDims();
}

TemplarMenuGump::TemplarMenuGump(MenuScreen *root)
	: ModalGump(0, 0, screenDims().width(), screenDims().height(), 0, FLAG_DONT_SAVE),
	  _canvasSurf(nullptr), _device(kDeviceKeyboard), _cursorHidden(false), _menuMusic(false),
	  _pressedWidget(-1), _held(kInNone), _nextRepeat(0), _stickX(0), _stickY(0) {
	_canvas = canvasFor(_dims.width(), _dims.height());
	push(root);
}

TemplarMenuGump::~TemplarMenuGump() {
	for (auto *s : _stack)
		delete s;
	for (auto *s : _graveyard)
		delete s;
	delete _canvasSurf;
}

// Open menus (one can open over another): the zoom stays at 1x or below
// while any is open, since menus are laid out for 480 lines.
static int g_openMenus = 0;

TemplarMenuGump *TemplarMenuGump::open(MenuScreen *root) {
	TemplarMenuGump *g = new TemplarMenuGump(root);
	g->InitGump(nullptr, true);
	return g;
}

void TemplarMenuGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);
	g_openMenus++;
	displaySetMenuOpen(true);
	Mouse::get_instance()->pushMouseCursor(Mouse::MOUSE_HAND);
	if (g_lastInputWasPad)
		setDevice(kDevicePad);
	if (_menuMusic) {
		MusicProcess *music = MusicProcess::get_instance();
		if (music) {
			music->saveTrackState();
			music->playMusic(GAME_IS_REMORSE ? 20 : 18);
		}
	}
}

void TemplarMenuGump::Close(bool no_del) {
	if (_flags & FLAG_CLOSING)
		return;
	Mouse *mouse = Mouse::get_instance();
	if (_cursorHidden)
		mouse->popMouseCursor();
	_cursorHidden = false;
	mouse->popMouseCursor();
	if (_menuMusic) {
		MusicProcess *music = MusicProcess::get_instance();
		if (music)
			music->restoreTrackState();
	}
	if (--g_openMenus <= 0) {
		g_openMenus = 0;
		displaySetMenuOpen(false);
	}
	ModalGump::Close(no_del);
}

void TemplarMenuGump::push(MenuScreen *screen) {
	screen->_menu = this;
	screen->_needsLayout = true;
	_stack.push_back(screen);
	_held = kInNone;
}

void TemplarMenuGump::pop() {
	if (_stack.empty())
		return;
	_graveyard.push_back(_stack.back());
	_stack.pop_back();
	_held = kInNone;
	if (_stack.empty())
		Close();
	else
		_stack.back()->relayout();
}

void TemplarMenuGump::popWithResult(int tag, bool yes) {
	pop();
	if (!_stack.empty())
		_stack.back()->dialogResult(tag, yes);
}

void TemplarMenuGump::RenderSurfaceChanged() {
	Common::Rect32 d = screenDims();
	_dims = Common::Rect32(0, 0, d.width(), d.height());
	ModalGump::RenderSurfaceChanged();
}

void TemplarMenuGump::ensureCanvas() {
	Common::Rect32 d = screenDims();
	if (d.width() != _dims.width() || d.height() != _dims.height())
		_dims = Common::Rect32(0, 0, d.width(), d.height());
	CanvasMetrics m = canvasFor(_dims.width(), _dims.height());
	RenderSurface *screen = Ultima8Engine::get_instance()->getRenderScreen();
	if (!_canvasSurf || m.width != _canvas.width || m.height != _canvas.height || m.scale != _canvas.scale) {
		delete _canvasSurf;
		_canvasSurf = new RenderSurface(m.width, m.height, screen->getRawSurface()->format);
		_canvas = m;
		for (auto *s : _stack)
			s->relayout();
	}
}

Common::Point TemplarMenuGump::toCanvas(int32 mx, int32 my) const {
	return Common::Point((mx - _canvas.offsetX) / _canvas.scale, (my - _canvas.offsetY) / _canvas.scale);
}

void TemplarMenuGump::paintBackdrop(Painter &p, Backdrop b, RenderSurface *screen) {
	const int w = p.width(), h = p.height();
	if (b == kBackdropWorld) {
		downSample(screen, _canvasSurf, _canvas.scale, _canvas.offsetX, _canvas.offsetY);
		p.blend(Common::Rect(0, 0, w, h), rgba(0, 0, 0, 150));
		p.scanlines(Common::Rect(0, 0, w, h), 60);
		return;
	}
	p.techBackdrop(Common::Rect(0, 0, w, h));
	if (b != kBackdropArt)
		return;

	// The original main menu picture, centred, in four quarters.
	GumpShapeArchive *gumps = GameData::get_instance()->getGumps();
	const Palette *pal = Ultima::Ultima8::PaletteManager::get_instance()->getPalette(Ultima::Ultima8::PaletteManager::Pal_Misc);
	Shape *q[4];
	for (int i = 0; i < 4; i++) {
		q[i] = gumps->getShape(54 + i);
		if (!q[i])
			return;
		q[i]->setPalette(pal);
	}
	Common::Point tl = Painter::shapeSize(q[0], 0), tr = Painter::shapeSize(q[1], 0);
	Common::Point bl = Painter::shapeSize(q[2], 0);
	const int aw = tl.x + tr.x, ah = tl.y + bl.y;
	const int ax = (w - aw) / 2, ay = (h - 20 - ah) / 2;
	// The picture has holes where the old buttons sat: fill them dark first.
	p.fill(Common::Rect(ax, ay, ax + aw, ay + ah), rgb(6, 2, 2));
	p.shape(q[0], 0, ax, ay);
	p.shape(q[1], 0, ax + tl.x, ay);
	p.shape(q[2], 0, ax, ay + tl.y);
	p.shape(q[3], 0, ax + bl.x, ay + tr.y);
	// Fade the picture's sides into the backdrop on wide screens.
	if (ax > 0) {
		for (int i = 0; i < 24; i++) {
			int a = 255 - i * 10;
			p.blend(Common::Rect(ax + i, ay, ax + i + 1, ay + ah), rgba(4, 3, 4, a));
			p.blend(Common::Rect(ax + aw - 1 - i, ay, ax + aw - i, ay + ah), rgba(4, 3, 4, a));
		}
	}
	p.scanlines(Common::Rect(ax, ay, ax + aw, ay + ah), 50);
}

void TemplarMenuGump::paintPrompts(Painter &p) {
	MenuScreen *s = top();
	if (!s)
		return;
	Common::Array<Prompt> prompts;
	s->prompts(prompts);
	const int h = 20;
	const int y0 = p.height() - h;
	p.blend(Common::Rect(0, y0, p.width(), p.height()), rgba(0, 0, 0, 200));
	p.hline(0, p.width(), y0, kColRedDark);

	// The screen's corner tag, also under a dialog drawn over it (Quit's confirmation).
	for (int i = (int)_stack.size() - 1; i >= 0; i--) {
		if (const char *tag = _stack[i]->cornerTag()) {
			p.text(kFontSmall, tag, 8, y0 + 6, kAlignLeft, kColGrey);
			break;
		}
		if (!_stack[i]->isOverlay())
			break;
	}

	const bool pad = _device == kDevicePad;
	int x = p.width() - 12;
	for (int i = prompts.size() - 1; i >= 0; i--) {
		const Prompt &pr = prompts[i];
		Glyph g = kGlyphKey;
		Common::String key;
		switch (pr.input) {
		case kInAccept:  if (pad) g = kGlyphA; else key = "ENTER"; break;
		case kInBack:    if (pad) g = kGlyphB; else key = "ESC"; break;
		case kInAction:  if (pad) g = kGlyphX; else key = "DEL"; break;
		case kInAction2: if (pad) g = kGlyphY; else key = "R"; break;
		case kInAction3: key = pad ? (padStyle() == kPadPlayStation ? "R3" : "RS") : "I"; break;
		case kInTabPrev: if (pad) g = kGlyphLB; else key = "Q"; break;
		case kInTabNext: if (pad) g = kGlyphRB; else key = "E"; break;
		case kInStart:   if (pad) g = kGlyphStart; else key = "ESC"; break;
		case kInLeft: case kInRight: case kInUp: case kInDown:
			if (pad) g = kGlyphDpad; else key = pr.input == kInUp || pr.input == kInDown ? "UP/DN" : "<  >";
			break;
		default: break;
		}
		int lw = Painter::textWidth(kFontSmall, pr.label);
		x -= lw;
		p.text(kFontSmall, pr.label, x, y0 + 6, kAlignLeft, kColGrey);
		int gw = Painter::glyphWidth(g, key);
		x -= gw + 5;
		p.glyph(g, x, y0 + 4, key);
		x -= 14;
	}
}

void TemplarMenuGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	if (_stack.empty())
		return;
	ensureCanvas();
	RenderSurface *screen = Ultima8Engine::get_instance()->getRenderScreen();

	// The lowest screen that isn't a dialog decides the backdrop.
	int base = _stack.size() - 1;
	while (base > 0 && _stack[base]->isOverlay())
		base--;

	_canvasSurf->BeginPainting();
	Painter p(_canvasSurf);
	p.setTime(g_system->getMillis());
	paintBackdrop(p, _stack[base]->backdrop(), screen);
	for (uint i = base; i < _stack.size(); i++) {
		MenuScreen *s = _stack[i];
		if (s->_needsLayout || s->_canvasW != _canvas.width || s->_canvasH != _canvas.height) {
			int focusId = s->_focusRequest >= 0 ? s->_focusRequest : (s->focused() ? s->focused()->id : -1);
			s->_focusRequest = -1;
			s->_widgets.clear();
			s->_focus = -1;
			s->_canvasW = _canvas.width;
			s->_canvasH = _canvas.height;
			s->layout(_canvas.width, _canvas.height);
			if (focusId >= 0)
				s->setFocusId(focusId);
			if (s->_focus < 0) {
				for (uint k = 0; k < s->_widgets.size(); k++) {
					if (s->_widgets[k].focusable && s->_widgets[k].enabled) {
						s->_focus = k;
						break;
					}
				}
			}
			s->_needsLayout = false;
		}
		if (i > (uint)base)
			p.blend(Common::Rect(0, 0, _canvas.width, _canvas.height), rgba(0, 0, 0, 140));
		s->paint(p);
	}
	paintPrompts(p);
	_canvasSurf->EndPainting();
	logFocus();

	// Black out the few pixels the integer scale leaves over.
	Common::Rect32 d = surf->getSurfaceDims();
	if (_canvas.offsetX || _canvas.offsetY)
		screen->fill32(TEX32_PACK_RGB(0, 0, 0), 0, 0, d.width(), d.height());
	scaleBlit(_canvasSurf, screen, _canvas.scale, _canvas.offsetX, _canvas.offsetY);
}

void TemplarMenuGump::logFocus() {
	// --set menu_log_focus=true: an "Event:" line each time the highlight
	// moves, so the replay tests can follow keyboard navigation.
	if (!ConfMan.hasKey("menu_log_focus") || !ConfMan.getBool("menu_log_focus"))
		return;
	MenuScreen *s = top();
	Widget *f = s ? s->focused() : nullptr;
	Common::String cur = f ? Common::String::format("%d %s", f->id, f->label.c_str()) : Common::String("none");
	if (cur == _loggedFocus)
		return;
	_loggedFocus = cur;
	logEvent("menu focus %s", cur.c_str());
}

void TemplarMenuGump::run() {
	ModalGump::run();
	for (auto *s : _graveyard)
		delete s;
	_graveyard.clear();
	if (_stack.empty() || (_flags & FLAG_CLOSING))
		return;

	uint32 now = g_system->getMillis();
	top()->tick(now);
	if (_held != kInNone && now >= _nextRepeat) {
		_nextRepeat = now + 90;
		top()->input(_held);
	}
}

void TemplarMenuGump::playSound(int which) {
	// Off for now: --set menu_sounds=true brings the beeps back.
	if (!ConfMan.hasKey("menu_sounds") || !ConfMan.getBool("menu_sounds"))
		return;
	AudioProcess *audio = AudioProcess::get_instance();
	if (!audio)
		return;
	// The keypad's beeps: they fit the game's terminals.
	static const int kSounds[] = { 0x3b, 0x32, 0x3a, 0x31 };
	audio->playSFX(kSounds[CLIP(which, 0, 3)], 0x10, 0, 0);
}

void TemplarMenuGump::setDevice(InputDevice d) {
	g_lastInputWasPad = d == kDevicePad;
	if (d == _device)
		return;
	_device = d;
	Mouse *mouse = Mouse::get_instance();
	if (d == kDevicePad && !_cursorHidden) {
		mouse->pushMouseCursor(Mouse::MOUSE_NONE);
		_cursorHidden = true;
	} else if (d == kDeviceMouse && _cursorHidden) {
		mouse->popMouseCursor();
		_cursorHidden = false;
	}
}

void TemplarMenuGump::dispatch(MenuInput in) {
	MenuScreen *s = top();
	if (!s || (_flags & FLAG_CLOSING))
		return;
	// Nothing may touch this gump after input() returns: a screen can start
	// a new game or load one, which closes every gump.
	s->input(in);
}

static MenuInput keyToInput(int key, int mod) {
	switch (key) {
	case Common::KEYCODE_UP: case Common::KEYCODE_KP8: case Common::KEYCODE_w: return kInUp;
	case Common::KEYCODE_DOWN: case Common::KEYCODE_KP2: case Common::KEYCODE_s: return kInDown;
	case Common::KEYCODE_LEFT: case Common::KEYCODE_KP4: case Common::KEYCODE_a: return kInLeft;
	case Common::KEYCODE_RIGHT: case Common::KEYCODE_KP6: case Common::KEYCODE_d: return kInRight;
	case Common::KEYCODE_RETURN: case Common::KEYCODE_KP_ENTER: case Common::KEYCODE_SPACE: return kInAccept;
	case Common::KEYCODE_ESCAPE: case Common::KEYCODE_BACKSPACE: return kInBack;
	case Common::KEYCODE_PAGEUP: case Common::KEYCODE_q: return kInTabPrev;
	case Common::KEYCODE_PAGEDOWN: case Common::KEYCODE_e: return kInTabNext;
	case Common::KEYCODE_TAB: return (mod & Common::KBD_SHIFT) ? kInTabPrev : kInTabNext;
	case Common::KEYCODE_DELETE: case Common::KEYCODE_x: return kInAction;
	case Common::KEYCODE_r: return kInAction2;
	case Common::KEYCODE_i: return kInAction3;
	default: return kInNone;
	}
}

bool TemplarMenuGump::OnKeyDown(int key, int mod) {
	if (top() && !(_flags & FLAG_CLOSING) && top()->keyRaw(key, mod)) {
		setDevice(kDeviceKeyboard);
		return true;
	}
	MenuInput in = keyToInput(key, mod);
	if (in == kInNone)
		return true;
	setDevice(kDeviceKeyboard);
	dispatch(in);
	return true;
}

bool TemplarMenuGump::OnKeyUp(int key) {
	return true;
}

Gump *TemplarMenuGump::onMouseMotion(int32 mx, int32 my) {
	static int32 lastX = -1, lastY = -1;
	if (mx == lastX && my == lastY)
		return this;
	lastX = mx;
	lastY = my;
	setDevice(kDeviceMouse);
	MenuScreen *s = top();
	if (s) {
		int i = s->widgetAt(toCanvas(mx, my));
		if (i >= 0 && i != s->_focus) {
			s->_focus = i;
			playSound(0);
		}
	}
	return this;
}

Gump *TemplarMenuGump::onMouseDown(int button, int32 mx, int32 my) {
	setDevice(kDeviceMouse);
	MenuScreen *s = top();
	_pressedWidget = s ? s->widgetAt(toCanvas(mx, my)) : -1;
	return this;
}

void TemplarMenuGump::onMouseUp(int button, int32 mx, int32 my) {
	MenuScreen *s = top();
	if (!s)
		return;
	if (button == Mouse::BUTTON_RIGHT) {
		dispatch(kInBack);
		return;
	}
	if (button != Mouse::BUTTON_LEFT)
		return;
	Common::Point c = toCanvas(mx, my);
	int i = s->widgetAt(c);
	if (i < 0 && _pressedWidget < 0 && s->click(c))
		return;
	if (i < 0 || i != _pressedWidget)
		return;
	s->_focus = i;
	Widget &w = s->_widgets[i];
	if (w.kind == Widget::kSlider && w.enabled) {
		// Clicking a slider's left/right half steps it down/up.
		s->input(c.x < (w.rect.left + w.rect.right) / 2 + 40 ? kInLeft : kInRight);
		return;
	}
	if (w.kind == Widget::kChoice && w.enabled) {
		s->input(kInRight);
		return;
	}
	dispatch(kInAccept);
}

void TemplarMenuGump::onMouseWheel(bool up) {
	setDevice(kDeviceMouse);
	dispatch(up ? kInUp : kInDown);
}

void TemplarMenuGump::stickToDirection(int axis, int16 pos) {
	// Deadzone with hysteresis: engage past 50%, release under 30%.
	int &state = axis == Common::JOYSTICK_AXIS_LEFT_STICK_X ? _stickX : _stickY;
	int next = state;
	const int on = Common::JOYAXIS_MAX / 2, off = Common::JOYAXIS_MAX * 3 / 10;
	if (pos > on) next = 1;
	else if (pos < -on) next = -1;
	else if (ABS<int>(pos) < off) next = 0;
	if (next == state)
		return;
	state = next;
	MenuInput dir = kInNone;
	if (axis == Common::JOYSTICK_AXIS_LEFT_STICK_X)
		dir = next > 0 ? kInRight : (next < 0 ? kInLeft : kInNone);
	else
		dir = next > 0 ? kInDown : (next < 0 ? kInUp : kInNone);
	if (dir == kInNone) {
		if (!_stickX && !_stickY)
			_held = kInNone;
		return;
	}
	setDevice(kDevicePad);
	_held = dir;
	_nextRepeat = g_system->getMillis() + 380;
	dispatch(dir);
}

void TemplarMenuGump::onPad(const Common::Event &ev) {
	if (top() && !(_flags & FLAG_CLOSING) && top()->padRaw(ev)) {
		setDevice(kDevicePad);
		return;
	}
	if (ev.type == Common::EVENT_JOYAXIS_MOTION) {
		if (ev.joystick.axis == Common::JOYSTICK_AXIS_LEFT_STICK_X || ev.joystick.axis == Common::JOYSTICK_AXIS_LEFT_STICK_Y)
			stickToDirection(ev.joystick.axis, ev.joystick.position);
		return;
	}
	const bool down = ev.type == Common::EVENT_JOYBUTTON_DOWN;
	MenuInput in = kInNone;
	switch (ev.joystick.button) {
	case Common::JOYSTICK_BUTTON_DPAD_UP: in = kInUp; break;
	case Common::JOYSTICK_BUTTON_DPAD_DOWN: in = kInDown; break;
	case Common::JOYSTICK_BUTTON_DPAD_LEFT: in = kInLeft; break;
	case Common::JOYSTICK_BUTTON_DPAD_RIGHT: in = kInRight; break;
	case Common::JOYSTICK_BUTTON_A: in = kInAccept; break;
	case Common::JOYSTICK_BUTTON_B: case Common::JOYSTICK_BUTTON_BACK: in = kInBack; break;
	case Common::JOYSTICK_BUTTON_X: in = kInAction; break;
	case Common::JOYSTICK_BUTTON_Y: in = kInAction2; break;
	case Common::JOYSTICK_BUTTON_RIGHT_STICK: in = kInAction3; break;
	case Common::JOYSTICK_BUTTON_LEFT_SHOULDER: in = kInTabPrev; break;
	case Common::JOYSTICK_BUTTON_RIGHT_SHOULDER: in = kInTabNext; break;
	case Common::JOYSTICK_BUTTON_START: in = kInStart; break;
	default: return;
	}
	const bool isDir = in == kInUp || in == kInDown || in == kInLeft || in == kInRight;
	if (!down) {
		if (isDir && _held == in)
			_held = kInNone;
		return;
	}
	setDevice(kDevicePad);
	if (isDir) {
		_held = in;
		_nextRepeat = g_system->getMillis() + 380;
	}
	dispatch(in);
}

} // End of namespace UI
} // End of namespace Templar
