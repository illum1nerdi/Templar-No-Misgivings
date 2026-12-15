/* Templar: No Misgivings
 *
 * The update prompt (src/platform/updater.h): shown over the main menu, at
 * boot or when the game is paused, once a newer stable release is known.
 * UPDATE downloads it while the dialog shows the progress, then the game
 * restarts into the new version by itself (an autosave first if a mission
 * is under way, which the new version loads). LATER asks again next start,
 * SKIP never asks about that version again. Also the "updated" notice the
 * new version shows once.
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

#include "game/autosave.h"
#include "game/autosave-logic.h"
#include "platform/updater.h"
#include "ui/menu-gump.h"
#include "ui/templar-ui.h"

#include "common/config-manager.h"
#include "common/system.h"

#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

namespace Templar {
namespace UI {

using Ultima::Ultima8::Ultima8Engine;

namespace {

bool missionUnderWay() {
	Ultima::Ultima8::MainActor *av = Ultima::Ultima8::getMainActor();
	return av && !av->isDead();
}

Common::String str(const std::string &s) {
	return Common::String(s.c_str());
}

class UpdateScreen : public MenuScreen {
public:
	enum { kUpdate = 1, kLater, kSkip, kPage, kCancel, kOk };

	UpdateScreen() {
		updaterMarkPrompted();
		_stage = updaterStatus().stage;
	}

	bool isOverlay() const override { return true; }
	Backdrop backdrop() const override { return kBackdropWorld; }

	void layout(int w, int h) override {
		const UpdateStatus st = updaterStatus();
		_stage = st.stage;
		const int pw = MIN(380, w - 40);
		const int ph = 150;
		_panel = Common::Rect((w - pw) / 2, (h - 20 - ph) / 2, (w + pw) / 2, (h - 20 + ph) / 2);
		_bar = Common::Rect(_panel.left + 14, _panel.bottom - 66, _panel.right - 14, _panel.bottom - 54);

		struct Button { int id; const char *label; };
		Common::Array<Button> buttons;
		switch (st.stage) {
		case kUpdateAvailable:
			buttons.push_back(st.canInstall ? Button{ kUpdate, "UPDATE" } : Button{ kPage, "DOWNLOAD PAGE" });
			buttons.push_back({ kLater, "LATER" });
			buttons.push_back({ kSkip, "SKIP" });
			break;
		case kUpdateDownloading:
			buttons.push_back({ kCancel, "CANCEL" });
			break;
		case kUpdateFailed:
			buttons.push_back({ kPage, "DOWNLOAD PAGE" });
			if (st.canInstall)
				buttons.push_back({ kUpdate, "TRY AGAIN" });
			buttons.push_back({ kOk, "OK" });
			break;
		case kUpdateUnpacking:
		case kUpdateReady:
		case kUpdateInstalling:
			break;
		default:
			buttons.push_back({ kOk, "OK" });
			break;
		}
		const int n = buttons.size();
		const int gap = 10;
		const int bw = n > 0 ? MIN(120, (pw - 28 - gap * (n - 1)) / n) : 0;
		int x = _panel.left + (pw - (n * bw + (n - 1) * gap)) / 2;
		const int by = _panel.bottom - 34;
		for (const Button &b : buttons) {
			add(b.id, Widget::kButton, Common::Rect(x, by, x + bw, by + 22), b.label);
			x += bw + gap;
		}
		if (n > 0)
			setFocusId(buttons[0].id);
	}

	void paint(Painter &p) override {
		const UpdateStatus st = updaterStatus();
		Common::String title, message;
		switch (st.stage) {
		case kUpdateAvailable:
			title = "UPDATE AVAILABLE";
			if (st.canInstall)
				message = Common::String::format(
					"Templar: No Misgivings %s is out (you have %s). UPDATE downloads it and restarts the game by itself%s.",
					st.version.c_str(), st.current.c_str(),
					missionUnderWay() ? ", back where you are now" : "");
			else
				message = Common::String::format(
					"Templar: No Misgivings %s is out (you have %s). This copy can't update itself: get it from the download page.",
					st.version.c_str(), st.current.c_str());
			break;
		case kUpdateDownloading:
			title = "UPDATING";
			message = Common::String::format("Downloading version %s...", st.version.c_str());
			break;
		case kUpdateUnpacking:
			title = "UPDATING";
			message = "Unpacking...";
			break;
		case kUpdateReady:
		case kUpdateInstalling:
			title = "UPDATING";
#ifdef __ANDROID__
			message = "Android installs the update and closes the game; it opens again by itself, or from the notice that the update is done.";
#else
			message = Common::String::format("Restarting into version %s...", st.version.c_str());
#endif
			break;
		case kUpdateFailed:
			title = "UPDATE FAILED";
			message = str(st.error);
			break;
		default:
			title = "UPDATE";
			message = str(st.error);
			break;
		}
		p.panel(_panel, true);
		p.panelHeader(Common::Rect(_panel.left + 4, _panel.top + 4, _panel.right - 4, _panel.top + 22), title);
		p.textWrapped(kFontTerminal, message, _panel.left + 14, _panel.top + 32, _panel.width() - 28);
		if (st.stage == kUpdateDownloading || st.stage == kUpdateUnpacking || st.stage == kUpdateReady ||
		    st.stage == kUpdateInstalling) {
			p.frame(_bar, kColRedDark);
			const double f = st.stage == kUpdateDownloading ? st.progress : 1.0;
			Common::Rect fillR(_bar.left + 2, _bar.top + 2, _bar.left + 2 + (int)((_bar.width() - 4) * f), _bar.bottom - 2);
			if (fillR.width() > 0)
				p.fill(fillR, kColGreen);
			if (st.stage == kUpdateDownloading) {
				Common::String pct = Common::String::format("%d%%", (int)(f * 100.0 + 0.5));
				if (st.total > 0)
					pct += Common::String::format("  OF %.1f MB", st.total / (1024.0 * 1024.0));
				p.text(kFontSmall, pct, (_bar.left + _bar.right) / 2, _bar.bottom + 4, kAlignCenter, kColWhite);
			}
		}
		MenuScreen::paint(p);
	}

	void paintWidget(Painter &p, const Widget &w, bool focused) override {
		if (focused)
			p.focusBar(w.rect);
		else
			p.frame(w.rect, kColRedDark);
		p.text(kFontItem, w.label, (w.rect.left + w.rect.right) / 2, w.rect.top + 6, kAlignCenter,
		       focused ? kColGreenBright : kColGreen);
	}

	void tick(uint32 now) override {
		const UpdateStatus st = updaterStatus();
		if (st.stage != _stage) {
			_stage = st.stage;
			relayout();
			if (_stage == kUpdateReady)
				_readyAt = now;
		}
		// Show "restarting" for a moment, then save and go.
		if (_stage == kUpdateReady && !_finishing && now - _readyAt >= 400) {
			_finishing = true;
			int slot = -1;
			if (missionUnderWay() && autosaveNow("update"))
				slot = kAutosaveFirstSlot;
			if (!updaterFinish(slot)) {
				_finishing = false;
				relayout();
				return;
			}
#ifndef __ANDROID__
			// main() puts the new files in place and starts the new version once the engine is down.
			Ultima8Engine::get_instance()->quitGame();
#endif
		}
	}

	bool input(MenuInput in) override {
		if (in == kInUp || in == kInDown)
			return true;
		if (in == kInBack) {
			if (_stage == kUpdateDownloading)
				updaterCancel();
			else if (_stage == kUpdateAvailable || _stage == kUpdateFailed || _stage == kUpdateUpToDate ||
			         _stage == kUpdateCheckFailed || _stage == kUpdateOff)
				_menu->pop();
			return true;
		}
		if (in == kInStart)
			return true;
		return MenuScreen::input(in);
	}

	void activate(Widget &w) override {
		switch (w.id) {
		case kUpdate:
			_menu->playSound(1);
			updaterInstall();
			relayout();
			break;
		case kCancel:
			updaterCancel();
			break;
		case kPage:
			updaterOpenPage();
			_menu->pop();
			break;
		case kSkip: {
			const std::string v = updaterSkippedVersion();
			ConfMan.set("update_skip_version", v.c_str());
			if (g_saveSettingsHook)
				g_saveSettingsHook();
			_menu->pop();
			break;
		}
		case kLater:
		case kOk:
		default:
			_menu->playSound(2);
			_menu->pop();
			break;
		}
	}

	void prompts(Common::Array<Prompt> &out) const override {
		if (!_widgets.empty())
			out.push_back({kInAccept, "SELECT"});
		if (_stage == kUpdateDownloading)
			out.push_back({kInBack, "CANCEL"});
		else if (_stage == kUpdateAvailable || _stage == kUpdateFailed)
			out.push_back({kInBack, "LATER"});
	}

private:
	Common::Rect _panel, _bar;
	UpdateStage _stage = kUpdateOff;
	uint32 _readyAt = 0;
	bool _finishing = false;
};

/** Once, in the new version: what it updated from. */
class UpdatedScreen : public MenuScreen {
public:
	explicit UpdatedScreen(const Common::String &from) : _from(from) {}

	bool isOverlay() const override { return true; }

	void layout(int w, int h) override {
		const int pw = MIN(320, w - 40), ph = 100;
		_panel = Common::Rect((w - pw) / 2, (h - 20 - ph) / 2, (w + pw) / 2, (h - 20 + ph) / 2);
		add(1, Widget::kButton, Common::Rect(_panel.left + pw / 2 - 50, _panel.bottom - 34, _panel.left + pw / 2 + 50, _panel.bottom - 12), "OK");
		setFocusId(1);
	}

	void paint(Painter &p) override {
		p.panel(_panel, true);
		p.panelHeader(Common::Rect(_panel.left + 4, _panel.top + 4, _panel.right - 4, _panel.top + 22), "UPDATED");
		p.textWrapped(kFontTerminal, Common::String::format("Templar: No Misgivings is now version %s (it was %s).",
		              TEMPLAR_VERSION, _from.c_str()), _panel.left + 14, _panel.top + 32, _panel.width() - 28);
		MenuScreen::paint(p);
	}

	void paintWidget(Painter &p, const Widget &w, bool focused) override {
		if (focused)
			p.focusBar(w.rect);
		else
			p.frame(w.rect, kColRedDark);
		p.text(kFontItem, w.label, (w.rect.left + w.rect.right) / 2, w.rect.top + 6, kAlignCenter,
		       focused ? kColGreenBright : kColGreen);
	}

	bool input(MenuInput in) override {
		if (in == kInAccept || in == kInBack || in == kInStart) {
			_menu->pop();
			return true;
		}
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInAccept, "OK"});
	}

private:
	Common::String _from;
	Common::Rect _panel;
};

} // namespace

/** The update dialog or notice the main menu should show now, or null. */
MenuScreen *nextUpdateScreen() {
	if (ConfMan.hasKey("templar_updated_from")) {
		const Common::String from = ConfMan.get("templar_updated_from");
		ConfMan.removeKey("templar_updated_from", Common::ConfigManager::kTransientDomain);
		if (!from.empty())
			return new UpdatedScreen(from);
	}
	if (updaterShouldPrompt())
		return new UpdateScreen();
	return nullptr;
}

} // End of namespace UI
} // End of namespace Templar
