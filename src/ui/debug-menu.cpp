/* Templar: No Misgivings
 *
 * The debug menu (debug builds only: TEMPLAR_DEBUG_MENU). Opened over the
 * game with L3 + R3 together on a controller, or Ctrl+Alt+D on the keyboard. For
 * now it holds the movement tuning (game/movement.h), the camera's "stop
 * at level edges" switch and margin (game/edge-camera.h) and the smooth motion and turn
 * drawing (game/actor-smoothing.h), the crouched aim bonus and the
 * spewer bomb speed and the accuracy reticle (game/combat-logic.h): every number and switch takes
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

#include "game/combat-logic.h"
#include "game/movement.h"
#include "game/pad-controls.h"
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

const int kPageCount = 6;
// AIM sits before DRAWING and CAMERA so those stay one and two pages back
// from the first (the test scripts reach them that way).
const char *const kPages[kPageCount] = { "STOP/GO", "SPEEDS", "TURNS", "AIM", "DRAWING", "CAMERA" };
const int kCombatPage = 3;
const int kDrawingPage = 4;
const int kCameraPage = 5;
const int kWindowChoices[] = { 0, 67, 100, 133, 167, 200, 267 };
const int kWindowCount = sizeof(kWindowChoices) / sizeof(kWindowChoices[0]);
const int kTurnMsChoices[] = { 60, 90, 120, 160, 200, 250, 330 };
const int kTurnMsCount = sizeof(kTurnMsChoices) / sizeof(kTurnMsChoices[0]);

// The choice nearest to the current value.
int nearestChoice(const int *choices, int count, int cur) {
	int best = INT_MAX, at = 0;
	for (int c = 0; c < count; c++) {
		if (ABS(choices[c] - cur) < best) {
			best = ABS(choices[c] - cur);
			at = c;
		}
	}
	return at;
}
const int kSearchHoldChoices[] = { 150, 250, 350, 500, 650, 800, 1000, 1500 };
const int kSearchHoldCount = sizeof(kSearchHoldChoices) / sizeof(kSearchHoldChoices[0]);
const int kEdgeReturnChoices[] = { 0, 200, 400, 700, 1000, 1500 };
const int kEdgeReturnCount = sizeof(kEdgeReturnChoices) / sizeof(kEdgeReturnChoices[0]);
const int kEdgeMarginChoices[] = { -256, -128, -64, 0, 64, 128, 256, 512, 1024 };
const int kEdgeMarginCount = sizeof(kEdgeMarginChoices) / sizeof(kEdgeMarginChoices[0]);
const int kEdgeBoxChoices[] = { 20, 30, 40, 50, 60, 70, 80, 90 };
const int kEdgeBoxCount = sizeof(kEdgeBoxChoices) / sizeof(kEdgeBoxChoices[0]);

class DebugMenuScreen : public MenuScreen {
public:
	enum { kTabBase = 900, kMovement = 1, kReset = 2, kStopAtEdges = 3, kEdgeReturn = 4,
	       kSmoothMotion = 5, kMotionWindow = 6, kMotionAll = 7, kTurnBlend = 8, kTurnMs = 9, kCrouchAim = 10, kEdgeMargin = 11, kQuickStyle = 12, kSearchHold = 13, kBombSpeed = 14,
	       kEdgeBox = 15, kEdgeBoxShow = 16, kReticleAcc = 17, kReticleMin = 18, kReticleMax = 19, kReticleMaxAt = 20, kSettingBase = 100 };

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
			Widget &b = row(kEdgeBox, Widget::kChoice, "TRACKING BOX",
				"With STOP AT LEVEL EDGES: the box in the middle of the screen the Silencer is kept in, as a share of "
				"the screen's width and height. If he leaves it the camera follows him, edges or not.");
			const int curB = ConfMan.getInt("camera_edge_box");
			b.value = 0;
			best = INT_MAX;
			for (int c = 0; c < kEdgeBoxCount; c++) {
				b.choices.push_back(Common::String::format("%d%%", kEdgeBoxChoices[c]));
				if (ABS(kEdgeBoxChoices[c] - curB) < best) {
					best = ABS(kEdgeBoxChoices[c] - curB);
					b.value = c;
				}
			}
			b.enabled = e.value != 0;
			Widget &bs = row(kEdgeBoxShow, Widget::kToggle, "SHOW TRACKING BOX",
				"Draw the tracking box on screen while playing.");
			bs.value = ConfMan.getBool("camera_edge_box_show");
			bs.enabled = e.value != 0;
		}
		if (_page == kDrawingPage) {
			const bool motion = ConfMan.getBool("actor_motion_smoothing");
			Widget &m = row(kSmoothMotion, Widget::kToggle, "SMOOTH MOTION",
				"ON: the Silencer is drawn moving at an even speed instead of in the game's uneven 30 Hz steps. "
				"Drawing only: where he really is, and everything the game does, is unchanged.");
			m.value = motion;
			Widget &w = row(kMotionWindow, Widget::kChoice, "AVERAGING",
				"How long a stretch of his path is averaged to even out his stride. Longer is steadier, but he is "
				"drawn further behind where he really is. 0 MS only glides each 30 Hz step.");
			for (int c = 0; c < kWindowCount; c++)
				w.choices.push_back(Common::String::format("%d MS", kWindowChoices[c]));
			w.value = nearestChoice(kWindowChoices, kWindowCount, ConfMan.getInt("actor_motion_window_ms"));
			w.enabled = motion;
			Widget &t = row(kTurnBlend, Widget::kChoice, "TURNS WHILE MOVING",
				"SNAP: the new facing at once (the original). FACINGS: he swings through the facings in between. "
				"CROSSFADE: the old facing fades out over the new one.");
			t.choices.push_back("SNAP");
			t.choices.push_back("FACINGS");
			t.choices.push_back("CROSSFADE");
			t.value = CLIP(ConfMan.getInt("turn_blend"), 0, 2);
			Widget &tm = row(kTurnMs, Widget::kChoice, "TURN TIME",
				"How long a half turn (180 degrees) takes to draw with FACINGS or CROSSFADE. Smaller turns take their share.");
			for (int c = 0; c < kTurnMsCount; c++)
				tm.choices.push_back(Common::String::format("%d MS", kTurnMsChoices[c]));
			tm.value = nearestChoice(kTurnMsChoices, kTurnMsCount, ConfMan.getInt("turn_blend_ms"));
			tm.enabled = t.value != 0;
			Widget &al = row(kMotionAll, Widget::kToggle, "ALL ACTORS",
				"ON: smooth motion and turns for every actor on screen, not only the Silencer.");
			al.value = ConfMan.getBool("actor_motion_all");
			al.enabled = motion || t.value != 0;
			Widget &q = row(kQuickStyle, Widget::kChoice, "D-PAD ITEMS",
				"How the D-pad quick items under the minimap stand off the scene: BORDER (1 px of black round each "
				"icon, the default) or SHADOW (a soft drop shadow).");
			q.choices.push_back("BORDER");
			q.choices.push_back("SHADOW");
			q.value = ConfMan.hasKey("quick_items_style") && ConfMan.get("quick_items_style") == "shadow" ? 1 : 0;
		}
		if (_page == kCombatPage) {
			Widget &c = row(kCrouchAim, Widget::kChoice, "CROUCHED AIM",
				"How much steadier the Silencer's aim is while crouched: his shot spread is divided by 1 + this. "
				"+50% leaves two thirds of the spread, +100% half. 0% is the original, where crouching doesn't help his aim.");
			const int cur = ConfMan.getInt("crouch_aim_bonus");
			c.value = 0;
			for (int pct = 0, i = 0; pct <= kCrouchAimBonusMax; pct += 25, i++) {
				c.choices.push_back(pct ? Common::String::format("+%d%%", pct) : Common::String("0% (ORIGINAL)"));
				if (pct <= cur)
					c.value = i;
			}
			Widget &sh = row(kSearchHold, Widget::kChoice, "SEARCH HOLD",
				"How long the controller's Search / Use button (X) is held to search the marked item, while the ring "
				"round its icon fills. A shorter press marks the next item in reach instead.");
			for (int i = 0; i < kSearchHoldCount; i++)
				sh.choices.push_back(Common::String::format("%d MS", kSearchHoldChoices[i]));
			sh.value = nearestChoice(kSearchHoldChoices, kSearchHoldCount, (int)padSearchHoldMs());
			Widget &b = row(kBombSpeed, Widget::kChoice, "SPEWER BOMBS",
				"How fast the bombs thrown by the floor-hatch spewer fly, along the same arc (they land in the same place). "
				"100% is the plain speed, which looks two to three times faster than the DOS game.");
			const int bcur = ConfMan.getInt("bomb_speed");
			b.value = 0;
			for (int pct = kBombSpeedMin, i = 0; pct <= 100; pct += 10, i++) {
				b.choices.push_back(Common::String::format("%d%%", pct));
				if (pct <= bcur)
					b.value = i;
			}
			Widget &ra = row(kReticleAcc, Widget::kToggle, "ACCURACY RETICLE",
				"ON: the targeting reticle grows when your next shot is unlikely to hit and shrinks when it is likely to "
				"(range, weapon spread, crouching, target size), with no lock-on animation. OFF: the original reticle.");
			ra.value = ConfMan.getBool("reticle_accuracy");
			Widget &rn = row(kReticleMin, Widget::kChoice, "SURE HIT SIZE",
				"With the accuracy reticle: its size when a shot is sure to hit, in percent of the original reticle (its size once locked on).");
			const int ncur = ConfMan.getInt("reticle_min_size");
			rn.value = 0;
			for (int pct = kReticleMinPctLow, i = 0; pct <= 100; pct += 10, i++) {
				rn.choices.push_back(Common::String::format("%d%%", pct));
				if (pct <= ncur)
					rn.value = i;
			}
			rn.enabled = ra.value != 0;
			Widget &rx = row(kReticleMax, Widget::kChoice, "POOR SHOT SIZE",
				"With the accuracy reticle: its largest size, for a shot with a hit chance at or under LARGEST AT, "
				"in percent of the original reticle (300% is the size its lock-on starts at).");
			const int xcur = ConfMan.getInt("reticle_max_size");
			rx.value = 0;
			for (int pct = 100, i = 0; pct <= kReticleMaxPctHigh; pct += 25, i++) {
				rx.choices.push_back(Common::String::format("%d%%", pct));
				if (pct <= xcur)
					rx.value = i;
			}
			rx.enabled = ra.value != 0;
			Widget &rt = row(kReticleMaxAt, Widget::kChoice, "LARGEST AT",
				"With the accuracy reticle: the hit chance at or under which it is at its largest. Between this and a "
				"sure hit its size follows the chance. Lower spreads the sizes over more of the range.");
			const int tcur = ConfMan.getInt("reticle_max_at");
			rt.value = 0;
			for (int pct = 0, i = 0; pct <= kReticleMaxAtHigh; pct += 10, i++) {
				rt.choices.push_back(Common::String::format("%d%% HIT", pct));
				if (pct <= tcur)
					rt.value = i;
			}
			rt.enabled = ra.value != 0;
		}
		if (_page == 0)
			row(kReset, Widget::kButton, "RESET TO DEFAULTS", "Put every movement setting on every page back to its default.");

		// Tabs as wide as their names, the spare width shared out evenly.
		int widths[kPageCount], used = 0;
		for (int i = 0; i < kPageCount; i++) {
			widths[i] = Painter::textWidth(kFontItem, kPages[i]) + 4;
			used += widths[i];
		}
		const int spare = MAX(0, pw - 16 - used - 3 * (kPageCount - 1));
		int tx = x0 + 8;
		for (int i = 0; i < kPageCount; i++) {
			const int tw = widths[i] + spare / kPageCount;
			add(kTabBase + i, Widget::kButton, Common::Rect(tx, top + 8, tx + tw, top + 28),
			    kPages[i], "Switch pages with the shoulder buttons, or Q and E.");
			tx += tw + 3;
		}
	}

	void paint(Painter &p) override {
		p.text(kFontTitle, "DEBUG", _titleX, 16, kAlignLeft);
		p.text(kFontSmall, "MOVEMENT, CAMERA AND AIM TUNING: CHANGES APPLY AT ONCE", _titleX + 2, 16 + Painter::fontHeight(kFontTitle) + 2, kAlignLeft, kColGrey);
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
			rebuild(w.id); // the other edge rows are only live with it on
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
		if (w.id == kEdgeBox) {
			const int v = kEdgeBoxChoices[CLIP(w.value, 0, kEdgeBoxCount - 1)];
			ConfMan.setInt("camera_edge_box", v);
			logEvent("debug menu: camera_edge_box=%d", v);
			return;
		}
		if (w.id == kEdgeBoxShow) {
			ConfMan.setBool("camera_edge_box_show", w.value != 0);
			logEvent("debug menu: camera_edge_box_show=%d", w.value != 0);
			return;
		}
		if (w.id == kSmoothMotion || w.id == kMotionAll) {
			const char *key = w.id == kSmoothMotion ? "actor_motion_smoothing" : "actor_motion_all";
			ConfMan.setBool(key, w.value != 0);
			logEvent("debug menu: %s=%d", key, w.value != 0);
			rebuild(w.id);
			return;
		}
		if (w.id == kMotionWindow || w.id == kTurnMs) {
			const bool win = w.id == kMotionWindow;
			const int v = win ? kWindowChoices[CLIP(w.value, 0, kWindowCount - 1)] : kTurnMsChoices[CLIP(w.value, 0, kTurnMsCount - 1)];
			const char *key = win ? "actor_motion_window_ms" : "turn_blend_ms";
			ConfMan.setInt(key, v);
			logEvent("debug menu: %s=%d", key, v);
			return;
		}
		if (w.id == kCrouchAim) {
			const int v = CLIP(w.value * 25, 0, kCrouchAimBonusMax);
			ConfMan.setInt("crouch_aim_bonus", v);
			logEvent("debug menu: crouch_aim_bonus=%d", v);
			return;
		}
		if (w.id == kSearchHold) {
			const int v = kSearchHoldChoices[CLIP(w.value, 0, kSearchHoldCount - 1)];
			ConfMan.setInt("search_hold_ms", v);
			logEvent("debug menu: search_hold_ms=%d", v);
			return;
		}
		if (w.id == kBombSpeed) {
			const int v = CLIP(kBombSpeedMin + w.value * 10, kBombSpeedMin, 100);
			ConfMan.setInt("bomb_speed", v);
			logEvent("debug menu: bomb_speed=%d", v);
			return;
		}
		if (w.id == kReticleAcc) {
			ConfMan.setBool("reticle_accuracy", w.value != 0);
			logEvent("debug menu: reticle_accuracy=%d", w.value != 0);
			rebuild(w.id);
			return;
		}
		if (w.id == kReticleMin) {
			const int v = CLIP(kReticleMinPctLow + w.value * 10, kReticleMinPctLow, 100);
			ConfMan.setInt("reticle_min_size", v);
			logEvent("debug menu: reticle_min_size=%d", v);
			return;
		}
		if (w.id == kReticleMaxAt) {
			const int v = CLIP(w.value * 10, 0, kReticleMaxAtHigh);
			ConfMan.setInt("reticle_max_at", v);
			logEvent("debug menu: reticle_max_at=%d", v);
			return;
		}
		if (w.id == kReticleMax) {
			const int v = CLIP(100 + w.value * 25, 100, kReticleMaxPctHigh);
			ConfMan.setInt("reticle_max_size", v);
			logEvent("debug menu: reticle_max_size=%d", v);
			return;
		}
		if (w.id == kQuickStyle) {
			ConfMan.set("quick_items_style", w.value ? "shadow" : "border");
			logEvent("debug menu: quick_items_style=%s", w.value ? "shadow" : "border");
			return;
		}
		if (w.id == kTurnBlend) {
			ConfMan.setInt("turn_blend", CLIP(w.value, 0, 2));
			logEvent("debug menu: turn_blend=%d", CLIP(w.value, 0, 2));
			rebuild(w.id);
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
