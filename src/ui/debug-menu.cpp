/* Templar: No Misgivings
 *
 * The debug menu (debug builds only: TEMPLAR_DEBUG_MENU). Opened over the
 * game with L3 + R3 together on a controller, or Ctrl+Alt+D on the keyboard. For
 * now it holds the movement tuning (game/movement.h) and the camera's "stop
 * at level edges" switch and margin (game/edge-camera.h): every number and switch takes
 * effect at once, so the feel can be tried while playing, and is saved to
 * templar.ini ([movement], and the camera_ settings in [settings]) when the
 * menu closes.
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

#include "game/movement.h"
#include "game/templar-search.h"
#include "ui/menu-gump.h"
#include "ui/templar-ui.h"

#include "common/config-manager.h"
#include "ultima/ultima8/gumps/desktop_gump.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/get_object.h"

namespace Templar {

#ifdef TEMPLAR_DEBUG_MENU
const bool kDebugMenuBuilt = true;
#else
const bool kDebugMenuBuilt = false;
#endif

namespace UI {

namespace {

using namespace Ultima::Ultima8;

const int kPageCount = 4;
const char *const kPages[kPageCount] = { "STOP/GO", "SPEEDS", "TURN/STEP", "CAMERA" };
const int kCameraPage = 3;
const int kEdgeReturnChoices[] = { 0, 200, 400, 700, 1000, 1500 };
const int kEdgeReturnCount = sizeof(kEdgeReturnChoices) / sizeof(kEdgeReturnChoices[0]);
const int kEdgeMarginChoices[] = { -256, -128, -64, 0, 64, 128, 256, 512, 1024 };
const int kEdgeMarginCount = sizeof(kEdgeMarginChoices) / sizeof(kEdgeMarginChoices[0]);

class DebugMenuScreen : public MenuScreen {
public:
	enum { kTabBase = 900, kMovement = 1, kReset = 2, kStopAtEdges = 3, kEdgeReturn = 4, kEdgeMargin = 5, kSettingBase = 100 };

	Backdrop backdrop() const override { return kBackdropWorld; }

	void layout(int w, int h) override {
		const int pw = MIN(w - 32, 600);
		const int x0 = (w - pw) / 2;
		const int top = 16 + Painter::fontHeight(kFontTitle) + 18;
		_titleX = x0;
		_panel = Common::Rect(x0, top, x0 + pw, top + 40 + 10 * 26 + 8);
		_helpPanel = Common::Rect(x0, _panel.bottom + 8, x0 + pw, _panel.bottom + 8 + 58);
		_rowY = top + 40;
		_rowX = x0 + 16;
		_rowW = pw - 32;

		const bool modern = moveTuning().modern;
		if (_page == 0) {
			Widget &m = row(kMovement, Widget::kChoice, "MOVEMENT",
				"CLASSIC: the original's movement, every step and stop played in full. MODERN: the tuning on these pages. "
				"Also in Options > Controls.");
			m.choices.push_back("CLASSIC");
			m.choices.push_back("MODERN");
			m.value = modern ? 1 : 0;
		}
		const MoveSetting *settings = moveSettings();
		for (int i = 0; settings[i].key; i++) {
			const MoveSetting &s = settings[i];
			if (s.page != _page)
				continue;
			Widget &w = row(kSettingBase + i, s.kind == kMoveToggle ? Widget::kToggle : Widget::kChoice, s.label, s.help);
			const int v = moveSettingValue(s);
			if (s.kind == kMoveToggle) {
				w.value = v != 0;
			} else {
				w.value = 0;
				int best = INT_MAX;
				for (int c = 0; c < s.choiceCount; c++) {
					w.choices.push_back(moveChoiceLabel(s, s.choices[c]));
					if (ABS(s.choices[c] - v) < best) {
						best = ABS(s.choices[c] - v);
						w.value = c;
					}
				}
			}
			w.enabled = modern;
		}
		if (_page == kCameraPage) {
			Widget &e = row(kStopAtEdges, Widget::kToggle, "STOP AT LEVEL EDGES",
				"ON: the camera stops scrolling where it would show more of what's behind the walls round the Silencer "
				"(scenery, border props, the space past the level's edge), and slides along walls. He is always kept "
				"on screen. OFF: the camera follows him anywhere.");
			e.value = ConfMan.getBool("camera_keep_in_level");
			Widget &r = row(kEdgeReturn, Widget::kChoice, "EDGE RETURN",
				"With STOP AT LEVEL EDGES: once the edge stops holding the camera back, it eases back onto the "
				"Silencer over about this long instead of snapping. INSTANT jumps straight back.");
			const int cur = ConfMan.getInt("camera_edge_return_ms");
			r.value = 0;
			int best = INT_MAX;
			for (int c = 0; c < kEdgeReturnCount; c++) {
				r.choices.push_back(kEdgeReturnChoices[c] ? Common::String::format("%d MS", kEdgeReturnChoices[c]) : Common::String("INSTANT"));
				if (ABS(kEdgeReturnChoices[c] - cur) < best) {
					best = ABS(kEdgeReturnChoices[c] - cur);
					r.value = c;
				}
			}
			r.enabled = e.value != 0;
			Widget &m = row(kEdgeMargin, Widget::kChoice, "EDGE MARGIN",
				"With STOP AT LEVEL EDGES: how far past what he can see (the floor and walls round him) the camera may "
				"still look, in world units. Below 0 stops it sooner.");
			const int curM = ConfMan.getInt("camera_edge_margin");
			m.value = 0;
			best = INT_MAX;
			for (int c = 0; c < kEdgeMarginCount; c++) {
				m.choices.push_back(Common::String::format("%d", kEdgeMarginChoices[c]));
				if (ABS(kEdgeMarginChoices[c] - curM) < best) {
					best = ABS(kEdgeMarginChoices[c] - curM);
					m.value = c;
				}
			}
			m.enabled = e.value != 0;
		}
		if (_page == 0)
			row(kReset, Widget::kButton, "RESET TO DEFAULTS", "Put every movement setting on every page back to its default.");

		const int tabW = (pw - 16) / kPageCount;
		for (int i = 0; i < kPageCount; i++)
			add(kTabBase + i, Widget::kButton, Common::Rect(x0 + 8 + i * tabW, top + 8, x0 + 8 + (i + 1) * tabW - 4, top + 28),
			    kPages[i], "Switch pages with the shoulder buttons, or Q and E.");
	}

	void paint(Painter &p) override {
		p.text(kFontTitle, "DEBUG", _titleX, 16, kAlignLeft);
		p.text(kFontSmall, "MOVEMENT AND CAMERA TUNING: CHANGES APPLY AT ONCE", _titleX + 2, 16 + Painter::fontHeight(kFontTitle) + 2, kAlignLeft, kColGrey);
		p.panel(_panel);
		for (uint i = 0; i < _widgets.size(); i++) {
			const Widget &w = _widgets[i];
			if (w.id >= kTabBase) {
				const bool cur = w.id - kTabBase == _page;
				const bool f = (int)i == _focus;
				if (cur)
					p.blend(w.rect, rgba(0x90, 0x10, 0x08, 170));
				p.frame(w.rect, cur ? kColRed : kColRedDark);
				if (f)
					p.brackets(Common::Rect(w.rect.left - 2, w.rect.top - 2, w.rect.right + 2, w.rect.bottom + 2), kColRedBright, 6);
				p.text(kFontItem, w.label, (w.rect.left + w.rect.right) / 2, w.rect.top + 5, kAlignCenter,
				       cur || f ? kColGreenBright : kColGreenDim);
			} else {
				paintWidget(p, w, (int)i == _focus);
			}
		}
		p.panel(_helpPanel);
		Widget *f = const_cast<DebugMenuScreen *>(this)->focused();
		if (f && !f->desc.empty())
			p.textWrapped(kFontTerminal, f->desc, _helpPanel.left + 12, _helpPanel.top + 10, _helpPanel.width() - 24);
	}

	bool input(MenuInput in) override {
		Widget *w = focused();
		if (in == kInTabPrev || in == kInTabNext) {
			switchPage((_page + (in == kInTabNext ? 1 : kPageCount - 1)) % kPageCount, false);
			return true;
		}
		if (w && w->id >= kTabBase && (in == kInLeft || in == kInRight)) {
			switchPage((_page + (in == kInRight ? 1 : kPageCount - 1)) % kPageCount, true);
			return true;
		}
		return MenuScreen::input(in);
	}

	void activate(Widget &w) override {
		if (w.id >= kTabBase) {
			switchPage(w.id - kTabBase, true);
		} else if (w.id == kReset) {
			moveResetSettings();
			ConfMan.set("movement", "modern");
			moveTuningChanged();
			logEvent("debug menu: movement settings reset");
			_menu->playSound(1);
			const int focusId = w.id;
			rebuild(focusId);
		}
	}

	void changed(Widget &w) override {
		if (w.id == kMovement) {
			ConfMan.set("movement", w.value ? "modern" : "classic");
			moveTuningChanged();
			logEvent("debug menu: movement %s", w.value ? "modern" : "classic");
			rebuild(w.id); // the other rows are only live in Modern
			return;
		}
		if (w.id == kStopAtEdges) {
			ConfMan.setBool("camera_keep_in_level", w.value != 0);
			logEvent("debug menu: camera_keep_in_level=%d", w.value != 0);
			rebuild(w.id); // EDGE RETURN and MARGIN are only live with it on
			return;
		}
		if (w.id == kEdgeReturn) {
			const int v = kEdgeReturnChoices[CLIP(w.value, 0, kEdgeReturnCount - 1)];
			ConfMan.setInt("camera_edge_return_ms", v);
			logEvent("debug menu: camera_edge_return_ms=%d", v);
			return;
		}
		if (w.id == kEdgeMargin) {
			const int v = kEdgeMarginChoices[CLIP(w.value, 0, kEdgeMarginCount - 1)];
			ConfMan.setInt("camera_edge_margin", v);
			logEvent("debug menu: camera_edge_margin=%d", v);
			return;
		}
		if (w.id < kSettingBase)
			return;
		const MoveSetting &s = moveSettings()[w.id - kSettingBase];
		const int v = s.kind == kMoveToggle ? (w.value != 0) : s.choices[CLIP(w.value, 0, s.choiceCount - 1)];
		moveSetSettingValue(s, v);
		logEvent("debug menu: %s=%d", s.key, v);
	}

	bool back() override {
		if (g_saveSettingsHook)
			g_saveSettingsHook();
		logEvent("debug menu closed");
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInTabPrev, ""});
		out.push_back({kInTabNext, "PAGE"});
		out.push_back({kInLeft, "CHANGE"});
		out.push_back({kInBack, "BACK"});
	}

private:
	Widget &row(int id, Widget::Kind kind, const char *label, const char *desc) {
		Widget &w = add(id, kind, Common::Rect(_rowX, _rowY, _rowX + _rowW, _rowY + 22), label, desc);
		_rowY += 26;
		return w;
	}

	void rebuild(int focusId) {
		_widgets.clear();
		_focus = -1;
		layout(_canvasW, _canvasH);
		_needsLayout = false;
		setFocusId(focusId);
	}

	void switchPage(int page, bool keepFocusOnTab) {
		_page = page;
		_menu->playSound(0);
		_widgets.clear();
		_focus = -1;
		layout(_canvasW, _canvasH);
		_needsLayout = false;
		if (keepFocusOnTab) {
			setFocusId(kTabBase + page);
		} else {
			for (uint i = 0; i < _widgets.size(); i++)
				if (_widgets[i].id < kTabBase && _widgets[i].focusable) {
					_focus = i;
					break;
				}
		}
		if (_focus < 0)
			setFocusId(kTabBase + page);
	}

	int _page = 0;
	Common::Rect _panel, _helpPanel;
	int _rowX = 0, _rowY = 0, _rowW = 0, _titleX = 0;
};

} // anonymous namespace

} // End of namespace UI

static UI::TemplarMenuGump *debugMenuGump() {
	using namespace Ultima::Ultima8;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	UI::TemplarMenuGump *menu = desktop ? dynamic_cast<UI::TemplarMenuGump *>(desktop->FindGump<UI::TemplarMenuGump>()) : nullptr;
	if (menu && menu->depth() == 1 && dynamic_cast<UI::DebugMenuScreen *>(menu->top()))
		return menu;
	return nullptr;
}

bool debugMenuShowing() {
	return debugMenuGump() != nullptr;
}

bool toggleDebugMenu() {
	if (!kDebugMenuBuilt)
		return false;
	if (UI::TemplarMenuGump *menu = debugMenuGump()) {
		// The same keys close it again.
		menu->top()->back();
		menu->pop();
		return true;
	}
	return openDebugMenu();
}

bool openDebugMenu() {
	if (!kDebugMenuBuilt)
		return false;
	using namespace Ultima::Ultima8;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	if (!desktop || !getControlledActor())
		return false;
	if (desktop->FindGump<ModalGump>())
		return false; // only over the game itself
	UI::TemplarMenuGump::open(new UI::DebugMenuScreen());
	logEvent("debug menu opened");
	return true;
}

} // End of namespace Templar
