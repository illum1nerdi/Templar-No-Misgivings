/* Templar: No Misgivings
 *
 * The menu screens: main menu, difficulty, save/load, options, confirmation
 * dialogs and notices, plus the entry points the engine calls.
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

#include "game/key-bindings.h"
#include "game/movement.h"
#include "game/pad-controls.h"
#include "game/quick-items.h"
#include "game/pad-rumble.h"
#include "game/templar-stats.h"
#include "game/autosave-logic.h"
#include "game/weapon-tweaks.h"
#include "ui/credits.h"
#include "ui/menu-gump.h"
#include "ui/pad-art.h"
#include "game/templar-search.h"
#include "ui/minimap-hud.h"
#include "ui/templar-ui.h"
#include "platform/zoom.h"
#include "platform/aspect.h"
#include "ui/hud-zoom.h"
#include "platform/screen-filter.h"
#include "platform/bfi.h"
#include "audio/templar-audio.h"

#include "common/config-manager.h"
#include "common/system.h"
#include "engines/metaengine.h"
#include "engines/savestate.h"
#include "graphics/surface.h"

#include "ultima/ultima8/audio/music_process.h"
#include "ultima/ultima8/games/cru_game.h"
#include "ultima/ultima8/games/game.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gumps/desktop_gump.h"
#include "ultima/ultima8/gumps/computer_gump.h"
#include "ultima/ultima8/gumps/keypad_gump.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/world.h"

namespace Templar {

void (*g_saveSettingsHook)() = nullptr;
bool g_lastInputWasPad = false;
bool g_touchControlsOn = false;
PadStyle g_detectedPadStyle = kPadXbox;

PadStyle padStyle() {
	Common::String s = ConfMan.hasKey("button_prompts") ? ConfMan.get("button_prompts") : Common::String("auto");
	s.toLowercase();
	if (s == "xbox")
		return kPadXbox;
	if (s == "playstation" || s == "ps")
		return kPadPlayStation;
	if (s == "nintendo" || s == "switch")
		return kPadNintendo;
	// "auto" under RecompLauncher: its RECOMPLAUNCHER_PAD (the player's
	// choice there) names the prompts, before the connected pad's own look.
	static const char *const launcherPad = getenv("RECOMPLAUNCHER_PAD");
	if (launcherPad) {
		Common::String l(launcherPad);
		l.toLowercase();
		if (l == "xbox")
			return kPadXbox;
		if (l == "playstation")
			return kPadPlayStation;
		if (l == "nintendo")
			return kPadNintendo;
	}
	return g_detectedPadStyle;
}

namespace UI {

using namespace Ultima::Ultima8;

static const char *const kDifficultyNames[] = { "MAMA'S BOY", "WEEKEND WARRIOR", "LOOSE CANNON", "NO REMORSE" };

static const char *difficultyName(int d) {
	return d >= 1 && d <= 4 ? kDifficultyNames[d - 1] : "-";
}

static Common::String saveDescription() {
	return Common::String::format("Map %u, %s", World::get_instance()->getCurrentMap()->getNum(),
	                              difficultyName(World::get_instance()->getGameDifficulty()));
}

static bool avatarAlive() {
	MainActor *av = getMainActor();
	return av && !av->hasActorFlags(Actor::ACT_DEAD);
}

static bool confBool(const char *key, bool def) {
	return ConfMan.hasKey(key) ? ConfMan.getBool(key) : def;
}

static int confInt(const char *key, int def) {
	return ConfMan.hasKey(key) ? ConfMan.getInt(key) : def;
}

static Common::String upper(Common::String s) {
	s.toUppercase();
	return s;
}

/** Draws a big title in the credits font, with a smaller line under it. */
static void paintTitle(Painter &p, int x, int y, const Common::String &title, const Common::String &sub, Align align = kAlignLeft) {
	p.text(kFontTitle, title, x, y, align);
	if (!sub.empty())
		p.text(kFontSmall, sub, x + (align == kAlignLeft ? 2 : 0), y + Painter::fontHeight(kFontTitle) + 2, align, kColGrey);
}

// ---------------------------------------------------------------------------
// Dialogs: confirm and notice
// ---------------------------------------------------------------------------

enum DialogTag {
	kTagQuit = 1,
	kTagOverwrite,
	kTagDelete,
	kTagLoad,
	kTagNewGame,
	kTagMainMenu
};

class ConfirmScreen : public MenuScreen {
public:
	ConfirmScreen(int tag, const Common::String &title, const Common::String &message, bool defaultYes, bool standalone = false)
		: _tag(tag), _title(title), _message(message), _defaultYes(defaultYes), _standalone(standalone) {}

	bool isOverlay() const override { return !_standalone; }
	Backdrop backdrop() const override { return kBackdropWorld; }

	void layout(int w, int h) override {
		const int pw = MIN(340, w - 40);
		const int textH = 46;
		const int ph = 30 + textH + 40;
		_panel = Common::Rect((w - pw) / 2, (h - 20 - ph) / 2, (w + pw) / 2, (h - 20 + ph) / 2);
		const int bw = 100, by = _panel.bottom - 34;
		Widget &yes = add(1, Widget::kButton, Common::Rect(_panel.left + pw / 2 - bw - 10, by, _panel.left + pw / 2 - 10, by + 22), "YES");
		Widget &no = add(0, Widget::kButton, Common::Rect(_panel.left + pw / 2 + 10, by, _panel.left + pw / 2 + bw + 10, by + 22), "NO");
		(void)yes;
		(void)no;
		setFocusId(_defaultYes ? 1 : 0);
	}

	void paint(Painter &p) override {
		p.panel(_panel, true);
		p.panelHeader(Common::Rect(_panel.left + 4, _panel.top + 4, _panel.right - 4, _panel.top + 22), _title);
		p.textWrapped(kFontTerminal, _message, _panel.left + 14, _panel.top + 32, _panel.width() - 28);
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
		if (in == kInUp || in == kInDown)
			return true;
		if (in == kInAccept || in == kInStart) {
			Widget *w = focused();
			answer(w && w->id == 1);
			return true;
		}
		if (in == kInBack) {
			answer(false);
			return true;
		}
		return MenuScreen::input(in);
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInAccept, "CONFIRM"});
		out.push_back({kInBack, "CANCEL"});
	}

private:
	void answer(bool yes) {
		_menu->playSound(yes ? 1 : 2);
		if (_tag == kTagQuit && yes) {
			Ultima8Engine::get_instance()->quitGame();
			return;
		}
		// Must be the last thing done: the answer may load a game.
		_menu->popWithResult(_tag, yes);
	}

	int _tag;
	Common::String _title, _message;
	bool _defaultYes, _standalone;
	Common::Rect _panel;
};

class NoticeScreen : public MenuScreen {
public:
	NoticeScreen(const Common::String &title, const Common::String &message, uint32 duration = 1200)
		: _title(title), _message(message), _duration(duration), _start(0) {}

	bool isOverlay() const override { return true; }

	void layout(int w, int h) override {
		const int pw = MIN(300, w - 40), ph = 78;
		_panel = Common::Rect((w - pw) / 2, (h - 20 - ph) / 2, (w + pw) / 2, (h - 20 + ph) / 2);
	}

	void paint(Painter &p) override {
		p.panel(_panel, true);
		p.panelHeader(Common::Rect(_panel.left + 4, _panel.top + 4, _panel.right - 4, _panel.top + 22), _title);
		p.textWrapped(kFontTerminal, _message, _panel.left + 14, _panel.top + 34, _panel.width() - 28);
	}

	void tick(uint32 now) override {
		if (!_start)
			_start = now;
		else if (now - _start >= _duration)
			_menu->pop();
	}

	bool input(MenuInput in) override {
		if (in == kInAccept || in == kInBack || in == kInStart)
			_menu->pop();
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInAccept, "OK"});
	}

private:
	Common::String _title, _message;
	uint32 _duration, _start;
	Common::Rect _panel;
};

// ---------------------------------------------------------------------------
// Difficulty
// ---------------------------------------------------------------------------

// How the start process (StartCrusaderProcess) goes on: see startMenuDone().
static bool s_difficultyChosen = false; // a difficulty was picked: start the mission
static bool s_skipTitle = false;        // a new game from the game menu: no main menu first
static bool s_titleShowing = false;     // the boot main menu is open (nothing to resume)
static bool s_focusCredits = false;     // the menu opens again after the credits: on CREDITS

class DifficultyScreen : public MenuScreen {
public:
	explicit DifficultyScreen(bool fromTitle = false) : _fromTitle(fromTitle) {}
	Backdrop backdrop() const override { return kBackdropTech; }
	// A difficulty has to be chosen, unless this came from the main menu.
	bool back() override { return _fromTitle; }

	void layout(int w, int h) override {
		GumpShapeArchive *gumps = GameData::get_instance()->getGumps();
		const Palette *pal = Ultima::Ultima8::PaletteManager::get_instance()->getPalette(Ultima::Ultima8::PaletteManager::Pal_Diff);
		for (int i = 0; i < 5; i++) {
			_shapes[i] = gumps->getShape(73 + i);
			if (_shapes[i])
				_shapes[i]->setPalette(pal);
		}
		Common::Point titleSz = Painter::shapeSize(_shapes[0], 0);
		Common::Point l = Painter::shapeSize(_shapes[1], 0), r = Painter::shapeSize(_shapes[1], 1);
		const int bw = l.x + r.x, bh = MAX(l.y, r.y);
		const int gap = 12;
		const bool wide = w >= 800;
		const int descH = 58;
		const int totalH = titleSz.y + 20 + 4 * bh + 3 * gap + (wide ? 0 : 16 + descH);
		const int top = MAX(12, (h - 20 - totalH) / 2);
		// Wide screens put the description beside the list.
		const int listX = wide ? w / 2 - bw - 20 : (w - bw) / 2;
		_titlePos = Common::Point(wide ? listX + (bw - titleSz.x) / 2 : (w - titleSz.x) / 2, top);
		int y = top + titleSz.y + 20;
		for (int i = 0; i < 4; i++) {
			Widget &wd = add(i + 1, Widget::kButton, Common::Rect(listX, y, listX + bw, y + bh), kDifficultyNames[i], kDescriptions[i]);
			(void)wd;
			y += bh + gap;
		}
		if (wide)
			_descPanel = Common::Rect(w / 2 + 20, top + titleSz.y + 20, w / 2 + 20 + 280, y - gap);
		else
			_descPanel = Common::Rect((w - bw) / 2 - 10, y + 4, (w + bw) / 2 + 10, y + 4 + descH);
		setFocusId(_default);
	}

	void paint(Painter &p) override {
		p.shape(_shapes[0], 0, _titlePos.x, _titlePos.y);
		for (uint i = 0; i < _widgets.size(); i++) {
			const Widget &w = _widgets[i];
			const bool f = (int)i == _focus;
			Shape *s = _shapes[w.id];
			Common::Point l = Painter::shapeSize(s, 0);
			if (f)
				p.focusBar(Common::Rect(w.rect.left - 3, w.rect.top - 3, w.rect.right + 3, w.rect.bottom + 3));
			p.shape(s, 0, w.rect.left, w.rect.top);
			p.shape(s, 1, w.rect.left + l.x, w.rect.top);
			if (!f)
				p.blend(w.rect, rgba(0, 0, 0, 120));
			else
				p.brackets(Common::Rect(w.rect.left - 3, w.rect.top - 3, w.rect.right + 3, w.rect.bottom + 3), kColRedBright, 10);
		}
		p.panel(_descPanel);
		if (focused()) {
			p.text(kFontLabel, focused()->label, _descPanel.left + 12, _descPanel.top + 10);
			p.textWrapped(kFontTerminal, focused()->desc, _descPanel.left + 12, _descPanel.top + 26, _descPanel.width() - 24);
		}
	}

	void activate(Widget &w) override {
		World::get_instance()->setGameDifficulty(w.id);
		s_difficultyChosen = true;
		s_titleShowing = false;
		_menu->Close(); // the main menu below it too
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInUp, "CHOOSE"});
		out.push_back({kInAccept, "START MISSION"});
		if (_fromTitle)
			out.push_back({kInBack, "BACK"});
	}

private:
	static const char *const kDescriptions[4];
	bool _fromTitle;
	Shape *_shapes[5] = {};
	Common::Point _titlePos;
	Common::Rect _descPanel;
	int _default = 3;
};

const char *const DifficultyScreen::kDescriptions[4] = {
	"Easy going. WEC troops go down quickly and do little damage. Good for learning the ropes.",
	"A fair fight. The guards are tougher and mistakes start to cost you.",
	"The game as it was meant to be played. Expect to reload.",
	"Merciless. Every guard is a threat and every mistake can be your last."
};

// ---------------------------------------------------------------------------
// Save / load
// ---------------------------------------------------------------------------

static const int kNewSaveId = 1000;

class SaveLoadScreen : public MenuScreen {
public:
	explicit SaveLoadScreen(bool save) : _save(save), _scroll(0), _index(0), _metaSlot(-2) { refresh(); }

	Backdrop backdrop() const override { return kBackdropTech; }

	void refresh() {
		_saves.clear();
		_ids.clear();
		const ::MetaEngine *me = g_engine->getMetaEngine();
		if (me)
			_saves = me->listSaves(ConfMan.getActiveDomainName().c_str());
		if (_save)
			_ids.push_back(kNewSaveId);
		// The load screen lists the autosaves first, newest at the top; the
		// save screen leaves them out so they can't be overwritten by hand.
		if (!_save)
			for (const auto &s : _saves)
				if (autosaveIndex(s.getSaveSlot()))
					_ids.push_back(s.getSaveSlot());
		for (const auto &s : _saves)
			if (!autosaveIndex(s.getSaveSlot()))
				_ids.push_back(s.getSaveSlot());
		if (_index >= (int)_ids.size())
			_index = MAX(0, (int)_ids.size() - 1);
		_metaSlot = -2;
		if (g_logEvents) {
			// The list as the tests see it (the screen shows dates and times, which change).
			Common::String list;
			for (int id : _ids)
				list += id == kNewSaveId ? Common::String(" new") : autosaveIndex(id) ? Common::String::format(" auto%d", autosaveIndex(id))
				                                                                     : Common::String::format(" %d", id);
			logEvent("%s list:%s", _save ? "save" : "load", list.c_str());
		}
		if (_ids.empty())
			relayout();
		else
			requestFocus(_ids[_index]);
	}

	void layout(int w, int h) override {
		const int cw = MIN(w - 32, 760);
		const int detailsW = 184;
		const int x0 = (w - cw) / 2;
		const int top = 16 + Painter::fontHeight(kFontTitle) + 18;
		const int bottom = h - 20 - 12;
		_listPanel = Common::Rect(x0, top, x0 + cw - detailsW - 12, bottom);
		_detailPanel = Common::Rect(_listPanel.right + 12, top, x0 + cw, bottom);
		_titleX = x0;

		const int rowH = 22;
		const int listTop = _listPanel.top + 30;
		_visible = MAX(1, (_listPanel.bottom - 8 - listTop) / (rowH + 2));
		if (_index < _scroll)
			_scroll = _index;
		if (_index >= _scroll + _visible)
			_scroll = _index - _visible + 1;
		_scroll = CLIP(_scroll, 0, MAX(0, (int)_ids.size() - _visible));

		// A scroll bar on the right when the slots don't all fit.
		const int sw = Painter::kScrollBarWidth;
		_scrollBar = Common::Rect(_listPanel.right - 8 - sw, listTop, _listPanel.right - 8, listTop + _visible * (rowH + 2) - 2);
		const int rowRight = (int)_ids.size() > _visible ? _scrollBar.left - 9 : _listPanel.right - 14;
		for (int i = 0; i < _visible && _scroll + i < (int)_ids.size(); i++) {
			const int id = _ids[_scroll + i];
			Common::Rect r(_listPanel.left + 14, listTop + i * (rowH + 2), rowRight, listTop + i * (rowH + 2) + rowH);
			if (id == kNewSaveId) {
				add(id, Widget::kSlot, r, "NEW SAVE", "Save into a free slot.");
				continue;
			}
			const SaveStateDescriptor *d = find(id);
			Common::String label = d ? d->getDescription() : Common::String("?");
			if (label.empty())
				label = Common::String::format("Save %d", id);
			const int autoIndex = autosaveIndex(id);
			if (autoIndex) {
				// "Autosave 1 - Map 3" (1 = the newest); the difficulty is left out to fit.
				const char *comma = strchr(label.c_str(), ',');
				label = Common::String::format("Autosave %d - %s", autoIndex,
				                               comma ? Common::String(label.c_str(), comma).c_str() : label.c_str());
			}
			Widget &wd = add(id, Widget::kSlot, r, label);
			if (!autoIndex)
				wd.detail = Common::String::format("%02d", id);
		}
		if (_ids.empty())
			add(-1, Widget::kStatic, Common::Rect(_listPanel.left + 14, listTop, _listPanel.right - 14, listTop + rowH), "NO SAVED GAMES");
		if (!_ids.empty())
			setFocusId(_ids[_index]);
	}

	void paint(Painter &p) override {
		paintTitle(p, _titleX, 16, _save ? "SAVE GAME" : "LOAD GAME", Common::String());
		p.panel(_listPanel);
		p.panelHeader(Common::Rect(_listPanel.left + 4, _listPanel.top + 4, _listPanel.right - 4, _listPanel.top + 22),
		              _save ? "CHOOSE A SLOT" : "SAVED GAMES");
		MenuScreen::paint(p);
		if ((int)_ids.size() > _visible)
			p.scrollBar(_scrollBar, _scroll, _visible, _ids.size());

		p.panel(_detailPanel);
		p.panelHeader(Common::Rect(_detailPanel.left + 4, _detailPanel.top + 4, _detailPanel.right - 4, _detailPanel.top + 22), "DETAILS");
		paintDetails(p);
	}

	bool click(const Common::Point &pt) override {
		// The scroll arrows step through the slots.
		if ((int)_ids.size() <= _visible)
			return false;
		if (Painter::scrollBarUp(_scrollBar).contains(pt))
			return input(kInUp);
		if (Painter::scrollBarDown(_scrollBar).contains(pt))
			return input(kInDown);
		return false;
	}

	void paintDetails(Painter &p) {
		syncIndex();
		const int x = _detailPanel.left + 12;
		int y = _detailPanel.top + 32;
		if (_ids.empty())
			return;
		const int id = _ids[_index];
		if (id == kNewSaveId) {
			p.textWrapped(kFontTerminal, "Writes your progress to a new slot. Saves are kept in your Templar data folder.", x, y, _detailPanel.width() - 24);
			return;
		}
		loadMeta(id);
		// Thumbnail, scaled to fit the panel's width.
		const Graphics::Surface *thumb = _meta.getThumbnail();
		const int tw = _detailPanel.width() - 24;
		if (thumb && thumb->w > 0) {
			const int th = thumb->h * tw / thumb->w;
			Common::Rect tr(x, y, x + tw, y + th);
			paintThumb(p, *thumb, tr);
			p.frame(Common::Rect(tr.left - 1, tr.top - 1, tr.right + 1, tr.bottom + 1), kColRedDark);
			y += th + 8;
		} else {
			Common::Rect tr(x, y, x + tw, y + tw * 3 / 4);
			p.fill(tr, rgb(8, 6, 6));
			p.frame(tr, kColRedDark);
			p.text(kFontSmall, "NO PICTURE", (tr.left + tr.right) / 2, (tr.top + tr.bottom) / 2 - 4, kAlignCenter, kColGrey);
			y += tr.height() + 8;
		}
		struct { const char *label; Common::String value; } rows[] = {
			{ "SLOT", autosaveIndex(id) ? Common::String::format("AUTO %d", autosaveIndex(id)) : Common::String::format("%d", id) },
			{ "DATE", _meta.getSaveDate() },
			{ "TIME", _meta.getSaveTime() },
			{ "PLAYED", _meta.getPlayTime() },
		};
		for (const auto &r : rows) {
			if (r.value.empty())
				continue;
			p.text(kFontLabel, r.label, x, y);
			p.text(kFontSmall, r.value, _detailPanel.right - 12, y, kAlignRight, kColWhite);
			y += 14;
		}
	}

	bool input(MenuInput in) override {
		syncIndex();
		if ((in == kInUp || in == kInDown) && !_ids.empty()) {
			const int n = _ids.size();
			_index = (_index + (in == kInDown ? 1 : -1) + n) % n;
			_menu->playSound(0);
			requestFocus(_ids[_index]);
			return true;
		}
		if (in == kInTabPrev || in == kInTabNext) {
			// Page through long lists.
			if (_ids.empty())
				return true;
			_index = CLIP(_index + (in == kInTabNext ? _visible : -_visible), 0, (int)_ids.size() - 1);
			_menu->playSound(0);
			requestFocus(_ids[_index]);
			return true;
		}
		if (in == kInAction) {
			Widget *w = focused();
			if (w && w->id != kNewSaveId && w->id >= 0) {
				_pendingSlot = w->id;
				_menu->push(new ConfirmScreen(kTagDelete, "DELETE SAVE",
					Common::String::format("Delete \"%s\"? This can't be undone.", w->label.c_str()), false));
			} else {
				_menu->playSound(3);
			}
			return true;
		}
		return MenuScreen::input(in);
	}

	void activate(Widget &w) override {
		if (w.id < 0)
			return;
		_pendingSlot = w.id;
		if (_save) {
			if (w.id == kNewSaveId)
				doSave(freeSlot());
			else
				_menu->push(new ConfirmScreen(kTagOverwrite, "OVERWRITE",
					Common::String::format("Replace \"%s\" with your current game?", w.label.c_str()), false));
		} else {
			if (!s_titleShowing && avatarAlive() && getMainActor())
				_menu->push(new ConfirmScreen(kTagLoad, "LOAD GAME", "Load this game? Anything since your last save will be lost.", true));
			else
				doLoad(w.id);
		}
	}

	void dialogResult(int tag, bool yes) override {
		if (!yes)
			return;
		if (tag == kTagOverwrite)
			doSave(_pendingSlot);
		else if (tag == kTagLoad)
			doLoad(_pendingSlot); // last: the menu is gone after this
		else if (tag == kTagDelete) {
			const ::MetaEngine *me = g_engine->getMetaEngine();
			if (me)
				me->removeSaveState(ConfMan.getActiveDomainName().c_str(), _pendingSlot);
			refresh();
			_menu->push(new NoticeScreen("DELETED", "The save was deleted."));
		}
	}

	void prompts(Common::Array<Prompt> &out) const override {
		if (!_ids.empty() && !(_ids.size() == 1 && _save))
			out.push_back({kInAction, "DELETE"});
		out.push_back({kInAccept, _save ? "SAVE" : "LOAD"});
		out.push_back({kInBack, "BACK"});
	}

private:
	/** The mouse moves the highlight by itself: keep the list position on it. */
	void syncIndex() {
		Widget *f = focused();
		if (!f)
			return;
		for (uint i = 0; i < _ids.size(); i++)
			if (_ids[i] == f->id)
				_index = i;
	}

	const SaveStateDescriptor *find(int slot) const {
		for (const auto &s : _saves)
			if (s.getSaveSlot() == slot)
				return &s;
		return nullptr;
	}

	int freeSlot() const {
		// Slot 1 is the quick save; 0 is never used by the engine's menus.
		for (int s = 2; s < 99; s++)
			if (!find(s))
				return s;
		return 99;
	}

	void loadMeta(int slot) {
		if (_metaSlot == slot)
			return;
		_metaSlot = slot;
		const ::MetaEngine *me = g_engine->getMetaEngine();
		_meta = me ? me->querySaveMetaInfos(ConfMan.getActiveDomainName().c_str(), slot) : SaveStateDescriptor();
	}

	static void paintThumb(Painter &p, const Graphics::Surface &src, const Common::Rect &r) {
		Graphics::ManagedSurface *dst = p.surface()->getRawSurface();
		const Graphics::PixelFormat &df = dst->format;
		for (int y = r.top; y < r.bottom; y++) {
			if (y < 0 || y >= dst->h)
				continue;
			const int sy = (y - r.top) * src.h / r.height();
			for (int x = r.left; x < r.right; x++) {
				if (x < 0 || x >= dst->w)
					continue;
				const int sx = (x - r.left) * src.w / r.width();
				uint32 c = src.getPixel(sx, sy);
				uint8 cr, cg, cb;
				src.format.colorToRGB(c, cr, cg, cb);
				uint32 out = df.RGBToColor(cr, cg, cb);
				if (df.bytesPerPixel == 4)
					*(uint32 *)dst->getBasePtr(x, y) = out;
				else
					*(uint16 *)dst->getBasePtr(x, y) = (uint16)out;
			}
		}
	}

	void doSave(int slot) {
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		if (!engine->canSaveGameStateCurrently()) {
			_menu->push(new NoticeScreen("CAN'T SAVE", "The game can't be saved right now.", 2500));
			return;
		}
		Common::Error err = engine->saveGameState(slot, saveDescription());
		if (err.getCode() != Common::kNoError) {
			_menu->push(new NoticeScreen("SAVE FAILED", err.getDesc(), 3000));
			return;
		}
		_index = 0;
		refresh();
		for (uint i = 0; i < _ids.size(); i++)
			if (_ids[i] == slot)
				requestFocus(_ids[_index = i]); // highlight the new save
		_menu->push(new NoticeScreen("GAME SAVED", Common::String::format("Saved to slot %d.", slot)));
	}

	void doLoad(int slot) {
		s_titleShowing = false;
		_menu->Close();
		Common::Error err = Ultima8Engine::get_instance()->loadGameState(slot);
		if (err.getCode() != Common::kNoError)
			warning("Loading save %d failed: %s", slot, err.getDesc().c_str());
	}

	bool _save;
	SaveStateList _saves;
	Common::Array<int> _ids;
	int _scroll, _index, _visible = 1;
	Common::Rect _scrollBar;
	int _pendingSlot = -1;
	int _metaSlot;
	SaveStateDescriptor _meta;
	Common::Rect _listPanel, _detailPanel;
	int _titleX = 0;
};

// ---------------------------------------------------------------------------
// Controller buttons (Options > Controls)
// ---------------------------------------------------------------------------

/** Remapping: the controller's buttons, or the keys when the keyboard was used last. */
static MenuScreen *newRemapScreen();
static MenuScreen *newKeyboardKeysScreen();

class PadButtonsScreen : public MenuScreen {
public:
	enum { kActionBase = 1, kReset = 100, kKeys = 102 };

	Backdrop backdrop() const override { return kBackdropTech; }

	void layout(int w, int h) override {
		const int pw = MIN(w - 32, 600);
		const int x0 = (w - pw) / 2;
		const int top = 16 + Painter::fontHeight(kFontTitle) + Painter::fontHeight(kFontSmall) + 22;
		_titleX = x0;
		const int rows = (kPadActionCount + 1) / 2;
		// Rows close up when they would push the help panel under the prompts.
		const int helpH = 46;
		const int step = CLIP((h - 30 - helpH - 8 - top - 16 - 30) / (rows + 1), 18, 26);
		const int panelH = 16 + rows * step + 30;
		_panel = Common::Rect(x0, top, x0 + pw, top + panelH);
		_helpPanel = Common::Rect(x0, _panel.bottom + 8, x0 + pw, _panel.bottom + 8 + helpH);
		const int colW = (pw - 40) / 2;
		for (int a = 0; a < kPadActionCount; a++) {
			const int col = a / rows, r = a % rows;
			const int x = x0 + 16 + col * (colW + 8), y = top + 10 + r * step;
			Widget &wd = add(kActionBase + a, Widget::kButton, Common::Rect(x, y, x + colW, y + step - 4), padActionLabel(a), padActionHelp(a));
			wd.detail = a == _capturing ? Common::String("PRESS A BUTTON") : padInputName(padBinding(a));
		}
		const int ry = top + 10 + rows * step;
		add(kKeys, Widget::kButton, Common::Rect(x0 + pw / 2 - 230, ry, x0 + pw / 2 - 10, ry + 22), "KEYBOARD KEYS",
		    "Change the keys instead: fire, movement, rolls, items, the map and more.");
		add(kReset, Widget::kButton, Common::Rect(x0 + pw / 2 + 10, ry, x0 + pw / 2 + 230, ry + 22), "RESET TO DEFAULTS",
		    "Put every action back on its standard button.");
		if (_focusId >= 0)
			setFocusId(_focusId);
	}

	void paint(Painter &p) override {
		paintTitle(p, _titleX, 16, "CONTROLLER", "LEFT STICK MOVES, RIGHT STICK AIMS. PICK AN ACTION, THEN PRESS ITS NEW BUTTON.");
		p.panel(_panel);
		MenuScreen::paint(p);
		p.panel(_helpPanel);
		Widget *f = const_cast<PadButtonsScreen *>(this)->focused();
		Common::String help = f ? f->desc : Common::String();
		if (_capturing >= 0)
			help = Common::String::format("Press the button or trigger for %s. Escape cancels.", padActionLabel(_capturing));
		if (!help.empty())
			p.textWrapped(kFontTerminal, help, _helpPanel.left + 12, _helpPanel.top + 10, _helpPanel.width() - 24);
	}

	void activate(Widget &w) override {
		if (w.id == kKeys) {
			_menu->playSound(1);
			_menu->push(newKeyboardKeysScreen());
			return;
		}
		if (w.id == kReset) {
			padResetBindings();
			_menu->playSound(1);
			remember();
			relayout();
			return;
		}
		_capturing = w.id - kActionBase;
		_captureStart = g_system->getMillis();
		remember();
		relayout();
	}

	bool input(MenuInput in) override {
		if (_capturing >= 0) {
			// Keyboard or mouse while waiting for a button: Escape cancels.
			if (in == kInBack || in == kInStart)
				stopCapture(2);
			return true;
		}
		return MenuScreen::input(in);
	}

	bool padRaw(const Common::Event &ev) override {
		if (_capturing < 0)
			return false;
		int input = kPadInputNone;
		if (ev.type == Common::EVENT_JOYBUTTON_DOWN) {
			input = ev.joystick.button;
			if (input == Common::JOYSTICK_BUTTON_GUIDE || input == Common::JOYSTICK_BUTTON_DPAD_CENTER)
				return true;
		} else if (ev.type == Common::EVENT_JOYAXIS_MOTION && ev.joystick.position > Common::JOYAXIS_MAX / 2) {
			if (ev.joystick.axis == Common::JOYSTICK_AXIS_LEFT_TRIGGER)
				input = kPadInputLeftTrigger;
			else if (ev.joystick.axis == Common::JOYSTICK_AXIS_RIGHT_TRIGGER)
				input = kPadInputRightTrigger;
		}
		if (input == kPadInputNone)
			return true; // releases and stick movement: keep waiting
		// The game menu must stay on a controller button.
		const int other = padActionForInput(input);
		if (other == kPadMenu && _capturing != kPadMenu && padBinding(_capturing) == kPadInputNone) {
			stopCapture(3);
			return true;
		}
		padSetBinding(_capturing, input);
		stopCapture(1);
		return true;
	}

	void tick(uint32 now) override {
		if (_capturing >= 0 && now - _captureStart > 6000)
			stopCapture(2);
	}

	bool back() override {
		if (g_saveSettingsHook)
			g_saveSettingsHook();
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		if (_capturing >= 0)
			return;
		out.push_back({kInAccept, "CHANGE"});
		out.push_back({kInBack, "BACK"});
	}

private:
	void remember() {
		Widget *f = focused();
		_focusId = f ? f->id : -1;
	}

	void stopCapture(int sound) {
		_capturing = -1;
		_menu->playSound(sound);
		remember();
		relayout();
	}

	int _capturing = -1;
	uint32 _captureStart = 0;
	int _focusId = -1;
	Common::Rect _panel, _helpPanel;
	int _titleX = 0;
};

// ---------------------------------------------------------------------------
// Controls: a drawing of the controller with what each button does now
// ---------------------------------------------------------------------------

class ControlsScreen : public MenuScreen {
public:
	enum { kChange = 1 };

	Backdrop backdrop() const override { return kBackdropTech; }

	void layout(int w, int h) override {
		const int pw = MIN(w - 32, 1000);
		const int x0 = (w - pw) / 2;
		_titleX = x0;
		const int top = 16 + Painter::fontHeight(kFontTitle) + Painter::fontHeight(kFontSmall) + 14;
		_panel = Common::Rect(x0, top, x0 + pw, h - 30);
		// The button fits its label: the text starts 12 in, so 12 either side.
		static const char *const kRemap = "REMAP CONTROLS";
		const int bw = Painter::textWidth(kFontItem, kRemap) + 24;
		const int bh = Painter::fontHeight(kFontItem) + 8;
		add(kChange, Widget::kButton, Common::Rect(x0 + (pw - bw) / 2, _panel.bottom - 8 - bh, x0 + (pw - bw) / 2 + bw, _panel.bottom - 8),
		    kRemap, "Pick an action, then press its new button.");
		// The drawing gets what the callout columns leave, within limits.
		const int colW = 150;
		const int areaTop = _panel.top + 10, areaBottom = _panel.bottom - 16 - bh;
		_artW = CLIP(pw - 2 * colW - 36, 280, 560);
		while (_artW > 280 && padArtHeight(padStyle(), _artW) > (areaBottom - areaTop) * 4 / 5)
			_artW -= 4;
		const int artH = padArtHeight(padStyle(), _artW);
		_artX = x0 + (pw - _artW) / 2;
		_artY = areaTop + MAX(0, (areaBottom - areaTop - artH) / 2);
		// The callouts spread over the drawing's height, or more if they need it.
		const int rowsH = MIN(areaBottom - areaTop, MAX(artH + 24, 10 * 24));
		_rowsTop = _artY + artH / 2 - rowsH / 2;
		_rowsBottom = _rowsTop + rowsH;
	}

	void paint(Painter &p) override {
		paintTitle(p, _titleX, 16, "CONTROLS", padDpadMoves()
			? "D-PAD MOVES, RIGHT STICK AIMS. THE LEFT STICK DOES THE D-PAD'S JOBS."
			: "LEFT STICK MOVES, RIGHT STICK AIMS. HOLD FIRE TO STOP AND SHOOT.");
		p.panel(_panel);
		paintController(p);
		MenuScreen::paint(p);
	}

	void activate(Widget &w) override {
		if (w.id == kChange)
			_menu->push(newRemapScreen());
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInAccept, "REMAP"});
		out.push_back({kInBack, "BACK"});
	}

private:
	/** One callout: what it points at, its button badge and what it does. */
	struct Callout {
		int spot;        // PadArtSpot
		int input;       // the button, for the badge (kPadInputNone: label only)
		Common::String badge; // key cap text when the button has no glyph of its own
		Common::String action, hold;
		int y;           // where the target is, for sorting
	};

	/** What a button does on a press, and on a hold if anything. */
	static Common::String actionText(int input, Common::String *hold = nullptr) {
		const int a = padActionForInput(input);
		if (a < 0 && quickSlotForInput(input) >= 0 && !padDpadMoves())
			return "QUICK ITEM"; // set from the item wheel
		if (a < 0)
			return "-";
		const char *h = nullptr;
		const char *press = nullptr;
		if (a == kPadJump) { press = "HOP"; h = "LONG JUMP"; }
		else if (a == kPadUse) {
			const bool tap = padTapSearches();
			press = tap ? "SEARCH" : "NEXT TARGET";
			h = tap ? "NEXT TARGET" : "SEARCH";
		}
		else if (a == kPadTacticalRoll) { press = "TACTICAL ROLL"; h = "WEAPONS"; }
		else if (a == kPadUseItem) { press = "USE ITEM"; h = "ITEMS"; }
		else if (a == kPadHolster) { press = "HOLSTER"; h = "DETONATE"; }
		if (!press)
			return padActionLabel(a);
		if (hold)
			*hold = Common::String("HOLD: ") + h;
		else
			return Common::String::format("%s, HOLD: %s", press, h);
		return press;
	}

	void callouts(Common::Array<Callout> &left, Common::Array<Callout> &right) const {
		const PadStyle style = padStyle();
		const bool ps = style == kPadPlayStation;
		const bool dpadMoves = padDpadMoves();
		auto add = [&](Common::Array<Callout> &to, int spot, int input, const Common::String &badge, const Common::String &action) {
			Callout c;
			c.spot = spot;
			c.input = input;
			c.badge = badge;
			c.action = action;
			// Buttons with a hold action show it on a second line.
			if (input != kPadInputNone && action.contains(", HOLD: ")) {
				c.action = actionText(input, &c.hold);
			}
			c.y = padArtSpot(style, spot, 0, 0, 400).y;
			to.push_back(c);
		};
		Common::String lt = actionText(kPadInputLeftTrigger);
		add(left, kArtLT, kPadInputLeftTrigger, padInputName(kPadInputLeftTrigger), lt);
		add(left, kArtLB, Common::JOYSTICK_BUTTON_LEFT_SHOULDER, "", actionText(Common::JOYSTICK_BUTTON_LEFT_SHOULDER));
		add(left, kArtLStick, kPadInputNone, ps ? "L STICK" : "LS",
		    dpadMoves ? "D-PAD JOBS" : padTankMode() ? "MOVE (TANK)" : "MOVE");
		add(left, kArtLStick, Common::JOYSTICK_BUTTON_LEFT_STICK, ps ? "L3" : "LS CLICK", actionText(Common::JOYSTICK_BUTTON_LEFT_STICK));
		static const struct { int spot, stickSpot, input; const char *dir; } kDirs[] = {
			{ kArtDUp, kArtLSUp, Common::JOYSTICK_BUTTON_DPAD_UP, "UP" },
			{ kArtDLeft, kArtLSLeft, Common::JOYSTICK_BUTTON_DPAD_LEFT, "LEFT" },
			{ kArtDRight, kArtLSRight, Common::JOYSTICK_BUTTON_DPAD_RIGHT, "RIGHT" },
			{ kArtDDown, kArtLSDown, Common::JOYSTICK_BUTTON_DPAD_DOWN, "DOWN" }
		};
		for (const auto &d : kDirs) {
			if (dpadMoves)
				add(left, d.stickSpot, kPadInputNone, Common::String::format("LS %s", d.dir), actionText(d.input));
			else
				add(left, d.spot, Common::JOYSTICK_BUTTON_DPAD_UP, d.dir, actionText(d.input));
		}
		if (dpadMoves)
			add(left, kArtDpad, kPadInputNone, "D-PAD",
			    Common::String(padTankMode() ? "MOVE (TANK)" : "MOVE") + (padWalkMode() ? ", WALK MODE" : ""));
		add(left, kArtBack, Common::JOYSTICK_BUTTON_BACK, padInputName(Common::JOYSTICK_BUTTON_BACK), actionText(Common::JOYSTICK_BUTTON_BACK));

		add(right, kArtRT, kPadInputRightTrigger, padInputName(kPadInputRightTrigger), actionText(kPadInputRightTrigger));
		add(right, kArtRB, Common::JOYSTICK_BUTTON_RIGHT_SHOULDER, "", actionText(Common::JOYSTICK_BUTTON_RIGHT_SHOULDER));
		add(right, kArtStart, Common::JOYSTICK_BUTTON_START, padInputName(Common::JOYSTICK_BUTTON_START), actionText(Common::JOYSTICK_BUTTON_START));
		add(right, kArtY, Common::JOYSTICK_BUTTON_Y, "", actionText(Common::JOYSTICK_BUTTON_Y));
		add(right, kArtX, Common::JOYSTICK_BUTTON_X, "", actionText(Common::JOYSTICK_BUTTON_X));
		add(right, kArtB, Common::JOYSTICK_BUTTON_B, "", actionText(Common::JOYSTICK_BUTTON_B));
		add(right, kArtA, Common::JOYSTICK_BUTTON_A, "", actionText(Common::JOYSTICK_BUTTON_A));
		add(right, kArtRStick, kPadInputNone, ps ? "R STICK" : "RS", "AIM");
		add(right, kArtRStick, Common::JOYSTICK_BUTTON_RIGHT_STICK, ps ? "R3" : "RS CLICK", actionText(Common::JOYSTICK_BUTTON_RIGHT_STICK));
		// Top to bottom by where they point, so the leader lines don't cross.
		for (Common::Array<Callout> *side : { &left, &right }) {
			Common::Array<Callout> &a = *side;
			for (uint i = 1; i < a.size(); i++)
				for (uint j = i; j > 0 && a[j].y < a[j - 1].y; j--)
					SWAP(a[j], a[j - 1]);
		}
	}

	/** The button badge: the prompt glyph, or a key cap. */
	static Glyph badgeGlyph(const Callout &c) {
		switch (c.input) {
		case Common::JOYSTICK_BUTTON_A: return kGlyphA;
		case Common::JOYSTICK_BUTTON_B: return kGlyphB;
		case Common::JOYSTICK_BUTTON_X: return kGlyphX;
		case Common::JOYSTICK_BUTTON_Y: return kGlyphY;
		case Common::JOYSTICK_BUTTON_LEFT_SHOULDER: return kGlyphLB;
		case Common::JOYSTICK_BUTTON_RIGHT_SHOULDER: return kGlyphRB;
		case Common::JOYSTICK_BUTTON_DPAD_UP: return kGlyphDpad;
		default: return kGlyphKey;
		}
	}

	static int badgeWidth(const Callout &c) {
		const Glyph g = badgeGlyph(c);
		if (g == kGlyphDpad)
			return Painter::glyphWidth(kGlyphDpad) + 2 + Painter::glyphWidth(kGlyphKey, c.badge);
		return Painter::glyphWidth(g, c.badge);
	}

	static void paintBadge(Painter &p, const Callout &c, int x, int y) {
		const Glyph g = badgeGlyph(c);
		if (g == kGlyphDpad) {
			x += p.glyph(kGlyphDpad, x, y) + 2;
			p.glyph(kGlyphKey, x, y, c.badge);
			return;
		}
		p.glyph(g, x, y, c.badge);
	}

	void paintController(Painter &p) {
		const PadStyle style = padStyle();
		const uint32 lineCol = kColGreenDim;
		Common::Array<Callout> sides[2];
		callouts(sides[0], sides[1]);

		const int gap = 18; // the drawing's edge to the callout column
		const int lineL = _artX - gap, lineR = _artX + _artW + gap;
		const int glyphH = 13;
		const int textH = Painter::fontHeight(kFontSmall);

		// Leader lines first; the drawing then covers their ends inside it
		// and the dots go on top.
		struct Row { Common::Point anchor, target; };
		Common::Array<Row> rows[2];
		for (int side = 0; side < 2; side++) {
			const Common::Array<Callout> &cs = sides[side];
			const int n = cs.size();
			const int span = _rowsBottom - _rowsTop;
			const int rowH = MIN(40, span / MAX(1, n));
			const int top = _rowsTop + (span - rowH * n) / 2;
			for (int i = 0; i < n; i++) {
				Row r;
				r.anchor = Common::Point(side ? lineR : lineL, top + i * rowH + rowH / 2);
				r.target = padArtSpot(style, cs[i].spot, _artX, _artY, _artW);
				rows[side].push_back(r);
			}
		}

		paintPadArt(p, style, _artX, _artY, _artW);

		for (int side = 0; side < 2; side++) {
			const bool right = side == 1;
			for (uint i = 0; i < sides[side].size(); i++) {
				const Callout &c = sides[side][i];
				const Row &r = rows[side][i];
				// Horizontal out of the column, then straight to the part.
				const int elbow = right ? r.anchor.x - 8 : r.anchor.x + 8;
				p.line(r.anchor.x, r.anchor.y, elbow, r.anchor.y, lineCol);
				p.line(elbow, r.anchor.y, r.target.x, r.target.y, lineCol);
				if (badgeGlyph(c) > kGlyphY) // face buttons get their glyph on top instead
					p.fill(Common::Rect(r.target.x - 1, r.target.y - 1, r.target.x + 2, r.target.y + 2), kColGreenBright);

				const bool unused = c.action == "-";
				const int bw = badgeWidth(c);
				const int gy = r.anchor.y - glyphH / 2;
				const int ty = r.anchor.y - textH / 2 - (c.hold.empty() ? 0 : (textH + 1) / 2);
				const int tx = right ? r.anchor.x + 3 + bw + 5 : r.anchor.x - 3 - bw - 5;
				const Align al = right ? kAlignLeft : kAlignRight;
				paintBadge(p, c, right ? r.anchor.x + 3 : r.anchor.x - 3 - bw, gy);
				p.text(kFontSmall, unused ? Common::String("NOT USED") : c.action, tx, ty, al, unused ? kColGrey : kColGreen);
				if (!c.hold.empty())
					p.text(kFontSmall, c.hold, tx, ty + textH + 1, al, kColGrey);
			}
		}
		paintPadArtFaces(p, style, _artX, _artY, _artW);
	}

	Common::Rect _panel;
	int _titleX = 0;
	int _artX = 0, _artY = 0, _artW = 300;
	int _rowsTop = 0, _rowsBottom = 0;
};


// ---------------------------------------------------------------------------
// Keyboard keys (Options > Controls)
// ---------------------------------------------------------------------------

/** Mouse buttons: an in-game action for the middle button, side buttons and wheel. */
class MouseButtonsScreen : public MenuScreen {
public:
	enum { kInputBase = 1 };

	Backdrop backdrop() const override { return kBackdropTech; }

	void layout(int w, int h) override {
		const int pw = MIN(w - 32, 600);
		const int x0 = (w - pw) / 2;
		const int top = 16 + Painter::fontHeight(kFontTitle) + Painter::fontHeight(kFontSmall) + 22;
		_titleX = x0;
		const int n = mouseInputCount();
		const int step = 26;
		_panel = Common::Rect(x0, top, x0 + pw, top + 16 + n * step);
		_helpPanel = Common::Rect(x0, _panel.bottom + 6, x0 + pw, _panel.bottom + 6 + 40);
		for (int j = 0; j < n; j++) {
			const int y = top + 8 + j * step;
			Widget &wd = add(kInputBase + j, Widget::kChoice, Common::Rect(x0 + 16, y, x0 + pw - 16, y + step - 4), mouseInputLabel(j),
			                 "Left and right pick the action. The left and right buttons keep their usual jobs.");
			wd.choices.push_back("NONE");
			for (int i = 0; i < keyActionCount(); i++)
				wd.choices.push_back(keyActionLabel(i));
			wd.value = mouseInputAction(j) + 1;
		}
		if (_focusId >= 0)
			setFocusId(_focusId);
	}

	void paint(Painter &p) override {
		paintTitle(p, _titleX, 16, "MOUSE", "AN ACTION FOR EACH EXTRA BUTTON AND THE WHEEL.");
		p.panel(_panel);
		MenuScreen::paint(p);
		p.panel(_helpPanel);
		Widget *f = const_cast<MouseButtonsScreen *>(this)->focused();
		if (f && !f->desc.empty())
			p.textWrapped(kFontTerminal, f->desc, _helpPanel.left + 12, _helpPanel.top + 8, _helpPanel.width() - 24);
	}

	void changed(Widget &w) override {
		mouseSetAction(w.id - kInputBase, w.value - 1);
		Widget *f = focused();
		_focusId = f ? f->id : -1;
	}

	bool back() override {
		keySaveBindings();
		if (g_saveSettingsHook)
			g_saveSettingsHook();
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInLeft, "CHANGE"});
		out.push_back({kInBack, "BACK"});
	}

private:
	int _focusId = -1;
	Common::Rect _panel, _helpPanel;
	int _titleX = 0;
};

class KeyboardKeysScreen : public MenuScreen {
public:
	enum { kActionBase = 1, kReset = 100, kMouse = 101 };

	Backdrop backdrop() const override { return kBackdropTech; }

	void layout(int w, int h) override {
		const int pw = MIN(w - 32, 600);
		const int x0 = (w - pw) / 2;
		const int top = 16 + Painter::fontHeight(kFontTitle) + Painter::fontHeight(kFontSmall) + 22;
		_titleX = x0;
		const int n = keyActionCount();
		const int rows = (n + 1) / 2;
		const int step = 19;
		const int panelH = 12 + rows * step + 28;
		_panel = Common::Rect(x0, top, x0 + pw, top + panelH);
		_helpPanel = Common::Rect(x0, _panel.bottom + 6, x0 + pw, _panel.bottom + 6 + 40);
		const int colW = (pw - 40) / 2;
		for (int a = 0; a < n; a++) {
			const int col = a / rows, r = a % rows;
			const int x = x0 + 16 + col * (colW + 8), y = top + 8 + r * step;
			Widget &wd = add(kActionBase + a, Widget::kButton, Common::Rect(x, y, x + colW, y + step - 2), keyActionLabel(a),
			                 "Pick an action, then press its new key. If another action had that key, the two swap.");
			wd.detail = a == _capturing ? Common::String("PRESS A KEY") : keyBindingName(a);
		}
		const int ry = top + 8 + rows * step + 2;
		add(kMouse, Widget::kButton, Common::Rect(x0 + pw / 2 - 230, ry, x0 + pw / 2 - 10, ry + step), "MOUSE BUTTONS",
		    "Give the middle button, the side buttons and the wheel an action.");
		add(kReset, Widget::kButton, Common::Rect(x0 + pw / 2 + 10, ry, x0 + pw / 2 + 230, ry + step), "RESET TO DEFAULTS",
		    "Put every action back on its standard key.");
		if (_focusId >= 0)
			setFocusId(_focusId);
	}

	void paint(Painter &p) override {
		paintTitle(p, _titleX, 16, "KEYBOARD", "PICK AN ACTION, THEN PRESS ITS NEW KEY. ESCAPE ALWAYS OPENS THE GAME MENU.");
		p.panel(_panel);
		MenuScreen::paint(p);
		p.panel(_helpPanel);
		Widget *f = const_cast<KeyboardKeysScreen *>(this)->focused();
		Common::String help = f ? f->desc : Common::String();
		if (_capturing >= 0)
			help = Common::String::format("Press the key for %s. Escape cancels.", keyActionLabel(_capturing));
		else if (!_note.empty())
			help = _note;
		if (!help.empty())
			p.textWrapped(kFontTerminal, help, _helpPanel.left + 12, _helpPanel.top + 8, _helpPanel.width() - 24);
	}

	void activate(Widget &w) override {
		_note.clear();
		if (w.id == kMouse) {
			_menu->playSound(1);
			remember();
			_menu->push(new MouseButtonsScreen());
			return;
		}
		if (w.id == kReset) {
			keyResetBindings();
			_menu->playSound(1);
			remember();
			relayout();
			return;
		}
		_capturing = w.id - kActionBase;
		_captureStart = g_system->getMillis();
		remember();
		relayout();
	}

	bool keyRaw(int key, int mod) override {
		if (_capturing < 0)
			return false;
		if (key == Common::KEYCODE_ESCAPE) {
			stopCapture(2);
			return true;
		}
		// Modifier keys work on their own (shift runs by default) or held
		// with another key (shift+M opens the full map).
		const bool modKey = key == Common::KEYCODE_LSHIFT || key == Common::KEYCODE_RSHIFT ||
		                    key == Common::KEYCODE_LCTRL || key == Common::KEYCODE_RCTRL ||
		                    key == Common::KEYCODE_LALT || key == Common::KEYCODE_RALT;
		const int captured = _capturing;
		const int other = keySetBinding(captured, key, modKey ? 0 : (mod & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_SHIFT)));
		if (other == -2) {
			_note = "That key can't be used. Pick another one.";
			stopCapture(3);
			return true;
		}
		if (other >= 0)
			_note = Common::String::format("%s moved to %s.", keyActionLabel(other), keyBindingName(other).c_str());
		stopCapture(1);
		return true;
	}

	bool input(MenuInput in) override {
		if (_capturing >= 0) {
			if (in == kInBack || in == kInStart)
				stopCapture(2);
			return true;
		}
		return MenuScreen::input(in);
	}

	bool padRaw(const Common::Event &ev) override {
		// A controller button cancels a capture (keys only here).
		if (_capturing >= 0 && ev.type == Common::EVENT_JOYBUTTON_DOWN) {
			stopCapture(2);
			return true;
		}
		return _capturing >= 0;
	}

	void tick(uint32 now) override {
		if (_capturing >= 0 && now - _captureStart > 6000)
			stopCapture(2);
	}

	bool back() override {
		keySaveBindings();
		if (g_saveSettingsHook)
			g_saveSettingsHook();
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		if (_capturing >= 0)
			return;
		out.push_back({kInAccept, "CHANGE"});
		out.push_back({kInBack, "BACK"});
	}

private:
	void remember() {
		Widget *f = focused();
		_focusId = f ? f->id : -1;
	}

	void stopCapture(int sound) {
		_capturing = -1;
		_menu->playSound(sound);
		remember();
		relayout();
	}

	int _capturing = -1;
	uint32 _captureStart = 0;
	int _focusId = -1;
	Common::String _note;
	Common::Rect _panel, _helpPanel;
	int _titleX = 0;
};

static MenuScreen *newKeyboardKeysScreen() {
	return new KeyboardKeysScreen();
}

static MenuScreen *newRemapScreen() {
	if (g_lastInputWasPad)
		return new PadButtonsScreen();
	return new KeyboardKeysScreen();
}

// ---------------------------------------------------------------------------
// Options
// ---------------------------------------------------------------------------


static Common::String audioQualityHelp() {
	switch (Templar::audioSettings().quality) {
	case Templar::kAudioOriginal:
		return "Original: the game's 8-bit sounds played as the DOS game did, steps and hiss included.";
	case Templar::kAudioEnhanced:
		return "Enhanced: high-quality 48 kHz resampling and smoother music, without the harsh whine of the original playback.";
	default:
		return Templar::remasterReady()
			? "Remastered: Enhanced, plus every sound cleaned of 8-bit hiss (made once from your own game files)."
			: "Remastered: Enhanced, plus every sound cleaned of 8-bit hiss. The cleaned sounds are being made from your game files; this takes a few seconds.";
	}
}

// Camera smoothing slider (src/game/smooth-camera.h): 0-300 ms in 20 ms steps.
static const int kCameraSmoothingMax = 300;

static Common::String cameraSmoothingLabel(int ms) {
	if (ms <= 0)
		return "LOCKED";
	return Common::String::format("%d MS", ms);
}

static const struct { const char *label; int minutes; } kAutosaveChoices[] = {
	{ "OFF", 0 }, { "5 MIN", 5 }, { "10 MIN", 10 }, { "15 MIN", 15 }, { "30 MIN", 30 }
};
static const int kAutosaveChoiceCount = ARRAYSIZE(kAutosaveChoices);

class OptionsScreen : public MenuScreen {
public:
	enum {
		kTabBase = 900,
		kFullscreen = 1, kResolution, kFiltering, kFrameSkip, kZoom, kWideActivation, kBfi, kBfiBoost, kRefreshRate, kAspect = 60,
		kMusic = 10, kSfx, kSpeech, kMute, kAudioQuality, kMusicStereo, kMusicReverb,
		kCamera = 20, kFrameLimit, kCheats, kAutoSearch, kSearchHighlight, kOutlineColor = 40, kInstantFalling = 45, kWeaponTweaks = 46, kBulletTracers = 48, kAimMode = 49, kAutoAim = 61,
		kMinimap = 50, kMinimapSize, kMinimapOpacity, kMeterNumbers = 55, kStanceIcon = 56, kTacticalRelative = 57, kSearchIcon = 58, kSearchPress = 59, kModernReticle = 65, kReticleShape = 66, kMedikitCount = 47, kHudZoom = 80, kMinimapZoom,
		kPrompts = 25, kPadButtons, kRumble, kDpadMove, kTank, kCameraSmoothing = 70, kAutosave = 75, kUpdateCheck = 76,
		kMovement = 85, kTouchSize = 90, kTouchOpacity
	};

	OptionsScreen() : _tab(0) {}

	Backdrop backdrop() const override { return kBackdropTech; }

	void layout(int w, int h) override {
		const int pw = MIN(w - 32, 600);
		const int x0 = (w - pw) / 2;
		const int top = 16 + Painter::fontHeight(kFontTitle) + 18;
		_titleX = x0;
		// Room for the tabs and ten rows; the help panel sits under it.
		const int panelH = 40 + 10 * 26 + 8;
		const int helpH = 58;
		_panel = Common::Rect(x0, top, x0 + pw, top + panelH);
		_helpPanel = Common::Rect(x0, _panel.bottom + 8, x0 + pw, _panel.bottom + 8 + helpH);

		_rowY = top + 40;
		_rowX = x0 + 16;
		_rowW = pw - 32;
		// 22 pixel rows with a 4 pixel gap, so the focus bar never touches the next row.
		_rowStep = 26;
		switch (_tab) {
		case 0: {
			row(kFullscreen, Widget::kToggle, "FULL SCREEN",
				"Play in a window or full screen. Full screen is borderless; picking a REFRESH RATE other than DESKTOP makes it exclusive. Alt+Enter also switches.").value =
				g_system->getFeatureState(OSystem::kFeatureFullscreenMode);
			int ow, oh;
			displayOutputSize(ow, oh);
			const bool full = g_system->getFeatureState(OSystem::kFeatureFullscreenMode);
			Widget &res = row(kResolution, Widget::kChoice, "WINDOW SIZE",
				full ? "The window's size when not full screen. Full screen always uses the whole display."
				     : "The window's size. Zoom sets how big the game is drawn in it; the rest shows more of the map.");
			const int cw = full ? confInt("width", 640) : ow, ch = full ? confInt("height", 480) : oh;
			fillWindowSizes(res, cw, ch);
			{
				Widget &a = row(kAspect, Widget::kChoice, "ASPECT RATIO", "");
				fillAspectRatios(a);
				a.enabled = full;
				a.desc = aspectHelp(full);
			}
			Widget &z = row(kZoom, Widget::kChoice, "ZOOM", "");
			for (int q = kZoomMinQuarters; q <= kZoomMaxQuarters; q++)
				z.choices.push_back(zoomLabel(q));
			z.value = displayZoomSetting() - kZoomMinQuarters;
			z.desc = zoomHelp(ow, oh);
			Widget &hz = row(kHudZoom, Widget::kChoice, "HUD ZOOM", "");
			for (int i = kHudZoomMinQuarters; i <= kHudZoomMaxQuarters; i++) {
				char buf[16];
				formatHudZoom(i, buf, sizeof(buf));
				hz.choices.push_back(Common::String(buf) + "X");
			}
			hz.value = hudZoomSetting() - kHudZoomMinQuarters;
			hz.desc = hudZoomHelp();
			Widget &mz = row(kMinimapZoom, Widget::kChoice, "MINIMAP ZOOM", "");
			mz.choices = hz.choices;
			mz.value = minimapZoomSetting() - kHudZoomMinQuarters;
			mz.desc = minimapZoomHelp();
			{
				// Scanlines and CRT only on screens 720 pixels tall or more.
				Widget &f = row(kFiltering, Widget::kChoice, "SCREEN FILTER", "");
				const bool lines = displayScreenLinesAllowed();
				const int count = lines ? (int)kFilterCount : (int)kFilterScanlines;
				for (int i = 0; i < count; i++)
					f.choices.push_back(screenFilterLabel(i));
				f.value = MIN(displayScreenFilter(), count - 1);
				if (!lines && displayScreenFilter() >= kFilterScanlines)
					f.value = kFilterClean;
				f.desc = filterHelp(f.value);
			}
			row(kFrameSkip, Widget::kToggle, "FRAME SKIPPING", "Skip animation frames when the computer can't keep up.").value = confBool("frameSkip", false);
			{
				// Full screen refresh rate: DESKTOP or a rate the display offers (platform/bfi.h).
				Widget &r = row(kRefreshRate, Widget::kChoice, "REFRESH RATE", "");
				fillRefreshRates(r);
				r.enabled = displayRefreshRateSelectable();
				r.desc = refreshHelp(r.enabled);
			}
			{
				// Black frame insertion (platform/bfi.h), with its photosensitivity warning.
				Widget &b = row(kBfi, Widget::kToggle, "BLACK FRAME INSERTION", "");
				b.value = confBool("bfi", false);
				b.desc = bfiHelp();
				Widget &bb = row(kBfiBoost, Widget::kToggle, "BFI BRIGHTNESS BOOST",
					"Brighten the picture to make up for the black frames, which halve how bright it looks. The brightest parts are rolled off, not clipped.");
				bb.value = confBool("bfi_boost", true);
				bb.enabled = b.value != 0;
			}
			break;
		}
		case 1: {
			const bool muted = confBool("mute", false);
			Widget &m = row(kMusic, Widget::kSlider, "MUSIC VOLUME", "How loud the music plays.");
			m.max = 256; m.step = 16; m.value = confInt("music_volume", 192);
			Widget &s = row(kSfx, Widget::kSlider, "SOUND EFFECTS", "Gunfire, explosions and everything else.");
			s.max = 256; s.step = 16; s.value = confInt("sfx_volume", 192);
			Widget &sp = row(kSpeech, Widget::kSlider, "SPEECH", "Voices in the briefings and the barks of the WEC.");
			sp.max = 256; sp.step = 16; sp.value = confInt("speech_volume", 192);
			row(kMute, Widget::kToggle, "MUTE ALL", "Turn every sound off.").value = muted;
			{
				Widget &q = row(kAudioQuality, Widget::kChoice, "AUDIO QUALITY", "");
				q.desc = audioQualityHelp();
				q.choices.push_back("ORIGINAL");
				q.choices.push_back("ENHANCED");
				q.choices.push_back("REMASTERED");
				q.value = (int)Templar::audioSettings().quality;
			}
			Widget &ms = row(kMusicStereo, Widget::kSlider, "MUSIC STEREO",
				"Spread the music's channels left and right. All the way down is the original, with every channel in the middle.");
			ms.max = 100; ms.step = 10; ms.value = Templar::audioSettings().musicStereo;
			row(kMusicReverb, Widget::kToggle, "MUSIC ROOM", "A small, quiet room reverb on the music.").value =
				Templar::audioSettings().musicReverb;
			break;
		}
		case 2:
			row(kCamera, Widget::kToggle, "CAMERA FOLLOWS SILENCER",
				"On: the camera stays on the Silencer. Off: the original's camera, which holds still, snaps to set views in some areas, "
				"and jumps ahead when he nears the edge of the screen.").value =
				confBool("camera_on_player", true);
			{
				Widget &cs = row(kCameraSmoothing, Widget::kSlider, "CAMERA SMOOTHING",
					"How softly the camera moves. Higher scrolls more gently but trails further behind. LOCKED keeps it on him, "
					"or makes the original camera jump at once.");
				cs.max = kCameraSmoothingMax; cs.step = 20;
				cs.value = CLIP(ConfMan.hasKey("camera_smoothing_ms") ? ConfMan.getInt("camera_smoothing_ms") : 200, 0, kCameraSmoothingMax);
				cs.detail = cameraSmoothingLabel(cs.value);
				cs.widestDetail = Painter::textWidth(kFontItem, "LOCKED") > Painter::textWidth(kFontItem, "300 MS") ? "LOCKED" : "300 MS";
			}
			row(kWideActivation, Widget::kToggle, "WAKE THE WHOLE VIEW",
				"Off: enemies and traps wake up when they come within a 1280x720 area around the centre of the view, even if you see further "
				"(the original woke only its 640x480 view). "
				"On: everything you can see wakes up.").value = confBool("wide_activation", false);
			row(kInstantFalling, Widget::kToggle, "INSTANT FALLING",
				"On: the Silencer falls as soon as the floor under him gives way. "
				"Off: as in the original, he hangs on for over a second first.").value = confBool("instant_falling", true);
			row(kAutoSearch, Widget::kToggle, "AUTO SEARCH TARGET",
				"Always mark the nearest item you can search or use. The search button steps through the rest in reach.").value =
				confBool("search_auto_target", true);
			{
				Widget &hl = row(kSearchHighlight, Widget::kChoice, "SEARCH HIGHLIGHT",
					"How the searched item is marked: the game's triangles, or an outline traced around the item.");
				hl.choices.push_back("TRIANGLES");
				hl.choices.push_back("OUTLINE");
				Common::String cur = ConfMan.hasKey("search_highlight") ? ConfMan.get("search_highlight") : Common::String("outline");
				cur.toLowercase();
				hl.value = cur == "triangles" ? 0 : 1;
			}
			{
				Widget &oc = row(kOutlineColor, Widget::kChoice, "OUTLINE COLOUR",
					"The colour of the outline highlight. Pick one that is easy for you to see.");
				for (int i = 0; i < kOutlineColorCount; i++)
					oc.choices.push_back(kOutlineColors[i].label);
				oc.value = searchSettings().outlineColor;
			}
			row(kFrameLimit, Widget::kToggle, "FRAME LIMITER", "Keep the game at its original speed. Turn off only for testing.").value = confBool("frameLimit", true);
			row(kCheats, Widget::kToggle, "CHEATS", "Allow the cheat keys and debug console commands.").value = confBool("cheat", false);
			row(kMeterNumbers, Widget::kToggle, "METER NUMBERS",
				"Show health and energy as numbers on the meters at the bottom, which are drawn wider to fit them. Off brings back the original meters.").value = confBool("hud_meter_numbers", true);
			row(kMedikitCount, Widget::kToggle, "MEDIKIT COUNT",
				"Show how many medikits you carry on the heart beside the health meter.").value = confBool("hud_medikit_count", true);
			{
				const MinimapSettings mm = minimapSettings();
				Widget &m = row(kMinimap, Widget::kChoice, "MINIMAP",
					"The map of the rooms around you, drawn on the helmet display. Choose its corner, or turn it off. N or a controller button shows and hides it.");
				static const char *const kCorners[] = { "OFF", "TOP LEFT", "TOP RIGHT", "BOTTOM LEFT", "BOTTOM RIGHT" };
				for (int i = 0; i < 5; i++)
					m.choices.push_back(kCorners[i]);
				m.value = mm.on ? mm.corner + 1 : 0;
				Widget &ms = row(kMinimapSize, Widget::kChoice, "MINIMAP SIZE", "How big the minimap is. Bigger shows more of the map around you.");
				ms.choices.push_back("SMALL");
				ms.choices.push_back("MEDIUM");
				ms.choices.push_back("LARGE");
				ms.value = mm.size;
				Widget &mo = row(kMinimapOpacity, Widget::kSlider, "MINIMAP OPACITY", "How solid the minimap is. Lower lets more of the game show through.");
				mo.max = 100; mo.step = 10; mo.value = mm.opacity;
			}
			{
				Widget &as = row(kAutosave, Widget::kChoice, "AUTOSAVE",
					"Save the game by itself every few minutes of play. The last three autosaves are kept, apart from your own saves; "
					"load them from LOAD GAME.");
				for (int i = 0; i < kAutosaveChoiceCount; i++)
					as.choices.push_back(kAutosaveChoices[i].label);
				const int cur = confInt("autosave_minutes", 5);
				as.value = 1; // 5 minutes
				for (int i = 0; i < kAutosaveChoiceCount; i++)
					if (kAutosaveChoices[i].minutes == cur)
						as.value = i;
			}
			row(kStanceIcon, Widget::kToggle, "STANCE ICON",
				"An outline of the Silencer above the bottom left box showing how he moves: walking, running, "
				"weapon drawn (tactical) or crouched.").value = confBool("stance_icon", true);
			row(kModernReticle, Widget::kToggle, "ACCURACY RETICLE",
				"On: the targeting reticle grows when your next shot is unlikely to hit and shrinks when it is likely to "
				"(range, weapon, crouching, target size), shown at once with no lock-on. Off: the original lock-on.").value = confBool("reticle_accuracy", true);
			row(kReticleShape, Widget::kToggle, "MODERN RETICLE SHAPE",
				"On: the reticle is drawn in the Silencer's red, smooth at any size. Off: the original reticle's "
				"picture (with ACCURACY RETICLE on, the nearest of its sizes, pieced together for the rest).").value = confBool("reticle_modern_shape", true);
			row(kTacticalRelative, Widget::kToggle, "RELATIVE MOVEMENT",
				"Tactical mode (LT held): on, up on the stick steps forward and left steps to his left, whichever way "
				"he faces. Off, he steps the way the stick points on screen.").value = confBool("tactical_relative", false);
			row(kSearchIcon, Widget::kToggle, "SEARCH ICON",
				"While you play with a controller: the search button, see-through, on the marked item. Tap it to mark the next "
				"item in reach; hold it until its ring fills to search.").value = confBool("search_icon", true);
			{
				Widget &sp = row(kSearchPress, Widget::kChoice, "SEARCH BUTTON",
					"The controller's Search / Use button (X). HOLD TO SEARCH: a tap marks the next item in reach, holding it "
					"until the ring fills searches. TAP TO SEARCH: the other way round, a tap searches and holding marks the next item.");
				sp.choices.push_back("HOLD TO SEARCH");
				sp.choices.push_back("TAP TO SEARCH");
				sp.value = padTapSearches() ? 1 : 0;
			}
			row(kWeaponTweaks, Widget::kToggle, "WEAPON TWEAKS AND FIXES",
				"On: the SG-A1 shotgun fires crouched at the same pace as standing, as if he still pumped it. "
				"Off: as in the original, which skips the pump crouched and fires about twice as fast.").value =
				confBool("weapon_tweaks", true);
			row(kBulletTracers, Widget::kToggle, "BULLET TRACERS",
				"A glowing streak follows each bullet the Silencer fires, so you can see where your shots go. "
				"Off: as in the original, which shows only where they land.").value = confBool("bullet_tracers", true);
			{
				Widget &am = row(kAimMode, Widget::kChoice, "AIM",
					"PRECISE: the Silencer's shots leave his gun's barrel and land very close to the aim crosshair; shotgun "
					"blasts spread in a narrow cone around it. ORIGINAL: as the original game, shots from near his feet and "
					"spread wide.");
				am.choices.push_back("PRECISE");
				am.choices.push_back("ORIGINAL");
				am.value = Templar::preciseAim() ? 0 : 1;
			}
			row(kAutoAim, Widget::kToggle, "AUTO AIM",
				"On: as the original, shots go to the best target ahead, marked with the targeting reticle. "
				"Off: no lock-on and no reticle; shots go where the aim crosshair points, at the height of the first target in line.").value = confBool("auto_aim", true);
			row(kUpdateCheck, Widget::kToggle, "CHECK FOR UPDATES",
				"When the game starts, look for a newer version on the project's GitHub page and offer it here. "
				"Updating downloads it and restarts the game by itself, back where you were.").value = confBool("update_check", true);
			break;
		case 3: {
			Widget &pr = row(kPrompts, Widget::kChoice, "BUTTON PROMPTS",
				"Which controller's buttons the prompts show. Auto matches the controller you use.");
			static const char *const kPromptNames[] = { "AUTO", "XBOX", "PLAYSTATION", "NINTENDO" };
			static const char *const kPromptKeys[] = { "auto", "xbox", "playstation", "nintendo" };
			Common::String cur = ConfMan.hasKey("button_prompts") ? ConfMan.get("button_prompts") : Common::String("auto");
			cur.toLowercase();
			pr.value = 0;
			for (int i = 0; i < 4; i++) {
				pr.choices.push_back(kPromptNames[i]);
				if (cur == kPromptKeys[i])
					pr.value = i;
			}
			Widget &pb = row(kPadButtons, Widget::kButton, "REMAP CONTROLS",
				"Change the in-game buttons, or the keys when you are playing on the keyboard. "
				"Menus always select with A / Enter and go back with B / Escape.");
			pb.detail = g_lastInputWasPad ? Common::String::format("FIRE %s", padInputName(padBinding(kPadFire)).c_str())
			                              : Common::String::format("FIRE %s", keyBindingName(0).c_str());
			Widget &ru = row(kRumble, Widget::kSlider, "RUMBLE",
				"How hard the controller shakes when you are hit or something explodes nearby. 0 turns it off.");
			ru.max = 100; ru.step = 10;
			ru.value = ConfMan.hasKey("pad_rumble") ? CLIP(ConfMan.getInt("pad_rumble"), 0, 100) : 100;
			row(kDpadMove, Widget::kToggle, "D-PAD MOVEMENT",
				"Move with the D-pad instead of the left stick. The left stick then does the D-pad's jobs: push it up, down, left or right. Its click still switches walk and run.").value =
				padDpadMoves();
			row(kTank, Widget::kToggle, "TANK MOVEMENT",
				"Left and right on the stick turn the Silencer, forward walks the way he faces and back steps back, like the PC arrow keys.").value =
				padTankMode();
			if (g_touchControlsOn) {
				Widget &ts = row(kTouchSize, Widget::kSlider, "TOUCH CONTROL SIZE",
					"How big the on-screen sticks and buttons are. 100 is the standard size.");
				ts.min = 60; ts.max = 160; ts.step = 10;
				ts.value = ConfMan.hasKey("touch_size") ? CLIP(ConfMan.getInt("touch_size"), 60, 160) : 100;
				Widget &to = row(kTouchOpacity, Widget::kSlider, "TOUCH CONTROL OPACITY",
					"How solid the on-screen sticks and buttons are. Lower lets more of the game show through.");
				to.min = 20; to.max = 100; to.step = 10;
				to.value = ConfMan.hasKey("touch_opacity") ? CLIP(ConfMan.getInt("touch_opacity"), 20, 100) : 100;
			}
			{
				Widget &mv = row(kMovement, Widget::kChoice, "MOVEMENT",
					"MODERN: quicker stops, starts and turns (walking and running steps can be cut short, no long stop-and-draw). "
					"CLASSIC: the original's movement, every step and stop played in full.");
				mv.choices.push_back("CLASSIC");
				mv.choices.push_back("MODERN");
				mv.value = moveTuning().modern ? 1 : 0;
			}
			break;
		}
		}

		// More rows than the panel holds: make it taller, as far as the screen
		// allows (help panel moved down with it). The rows keep their spacing;
		// if they still don't fit, the list scrolls, with a scroll bar on the right.
		{
			const int firstRow = top + 40;
			_listRows.clear();
			for (uint k = 0; k < _widgets.size(); k++)
				if (_widgets[k].id < kTabBase)
					_listRows.push_back(k);
			const int n = _listRows.size();
			const int needH = 40 + n * _rowStep + 8;
			const int maxH = MAX(panelH, h - 20 - 6 - helpH - 8 - top); // above the prompt bar
			const int newH = needH > panelH ? MIN(maxH, needH) : panelH;
			_listTop = firstRow;
			_visibleRows = MAX(1, (newH - 48 + (_rowStep - 22)) / _rowStep);
			_scrolls = n > _visibleRows;
			_panel.bottom = _panel.top + newH;
			_helpPanel = Common::Rect(x0, _panel.bottom + 8, x0 + pw, _panel.bottom + 8 + helpH);
			if (_scrolls) {
				// Trim the panel to the rows it shows.
				_panel.bottom = _panel.top + 40 + (_visibleRows - 1) * _rowStep + 22 + 10;
				_helpPanel = Common::Rect(x0, _panel.bottom + 8, x0 + pw, _panel.bottom + 8 + helpH);
				const int sw = Painter::kScrollBarWidth;
				_scrollBar = Common::Rect(x0 + pw - 8 - sw, firstRow, x0 + pw - 8, firstRow + (_visibleRows - 1) * _rowStep + 22);
				for (int k : _listRows)
					_widgets[k].rect.right = _scrollBar.left - 9;
			} else {
				_scrollRow = 0;
			}
			applyScroll();
		}

		static const char *const kTabs[] = { "VIDEO", "AUDIO", "GAMEPLAY", "CONTROLS" };
		const int tabW = (pw - 16) / 4;
		for (int i = 0; i < 4; i++) {
			Widget &t = add(kTabBase + i, Widget::kButton, Common::Rect(x0 + 8 + i * tabW, top + 8, x0 + 8 + (i + 1) * tabW - 4, top + 28), kTabs[i],
			                "Switch pages with the shoulder buttons, or Q and E.");
			(void)t;
		}
	}

	void paint(Painter &p) override {
		applyScroll(); // the focus may have moved since (after a relayout)
		paintTitle(p, _titleX, 16, "OPTIONS", Common::String());
		p.panel(_panel);
		// Tabs: the current page is lit, the rest are dim.
		for (uint i = 0; i < _widgets.size(); i++) {
			const Widget &w = _widgets[i];
			if (w.id >= kTabBase) {
				const bool cur = w.id - kTabBase == _tab;
				const bool f = (int)i == _focus;
				if (cur)
					p.blend(w.rect, rgba(0x90, 0x10, 0x08, 170));
				p.frame(w.rect, cur ? kColRed : kColRedDark);
				if (f)
					p.brackets(Common::Rect(w.rect.left - 2, w.rect.top - 2, w.rect.right + 2, w.rect.bottom + 2), kColRedBright, 6);
				p.text(kFontItem, w.label, (w.rect.left + w.rect.right) / 2, w.rect.top + 5, kAlignCenter,
				       cur || f ? kColGreenBright : kColGreenDim);
			} else if (!w.hidden) {
				paintWidget(p, w, (int)i == _focus);
			}
		}
		if (_scrolls)
			p.scrollBar(_scrollBar, _scrollRow, _visibleRows, _listRows.size());
		p.panel(_helpPanel);
		Widget *f = const_cast<OptionsScreen *>(this)->focused();
		if (f && !f->desc.empty())
			p.textWrapped(kFontTerminal, f->desc, _helpPanel.left + 12, _helpPanel.top + 10, _helpPanel.width() - 24);
		else if (_tab == 3)
			p.textWrapped(kFontTerminal, "Plug in a controller at any time. In the game the left stick moves, the right stick aims, the right trigger fires and holding the left trigger is tactical mode (step, side step and roll with the weapon drawn).",
			              _helpPanel.left + 12, _helpPanel.top + 10, _helpPanel.width() - 24);
	}

	bool input(MenuInput in) override {
		Widget *w = focused();
		if (in == kInTabPrev || in == kInTabNext) {
			switchTab((_tab + (in == kInTabNext ? 1 : 3)) % 4, false);
			return true;
		}
		if (w && w->id >= kTabBase && (in == kInLeft || in == kInRight)) {
			switchTab((_tab + (in == kInRight ? 1 : 3)) % 4, true);
			return true;
		}
		if (_scrolls && w && w->id >= kTabBase && in == kInDown && !_listRows.empty()) {
			// From the tabs down to the top row in view.
			_focus = _listRows[CLIP(_scrollRow, 0, (int)_listRows.size() - 1)];
			_menu->playSound(0);
			return true;
		}
		const bool used = MenuScreen::input(in);
		applyScroll();
		return used;
	}

	bool click(const Common::Point &pt) override {
		// The scroll arrows move the focus a row, and the list with it.
		if (!_scrolls)
			return false;
		MenuInput in = kInNone;
		if (Painter::scrollBarUp(_scrollBar).contains(pt))
			in = kInUp;
		else if (Painter::scrollBarDown(_scrollBar).contains(pt))
			in = kInDown;
		if (in == kInNone)
			return false;
		const Widget *w = focused();
		const int cur = w && w->id < kTabBase ? listIndex(_focus) : -1;
		int next = cur < 0 ? (in == kInDown ? _scrollRow : _scrollRow + _visibleRows - 1) : cur + (in == kInDown ? 1 : -1);
		next = CLIP(next, 0, (int)_listRows.size() - 1);
		if (next != cur) {
			_focus = _listRows[next];
			_menu->playSound(0);
		}
		applyScroll();
		return true;
	}

	void activate(Widget &w) override {
		if (w.id >= kTabBase)
			switchTab(w.id - kTabBase, true);
		else if (w.id == kPadButtons) {
			_menu->playSound(1);
			_menu->push(newRemapScreen());
		}
	}

	void changed(Widget &w) override {
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		switch (w.id) {
		case kFullscreen:
			ConfMan.removeKey("fullscreen", Common::ConfigManager::kTransientDomain); // --fullscreen / --windowed
			ConfMan.setBool("fullscreen", w.value != 0);
			g_system->setFeatureState(OSystem::kFeatureFullscreenMode, w.value != 0);
			if (Widget *r = findWidget(kRefreshRate)) {
				r->enabled = displayRefreshRateSelectable();
				r->desc = refreshHelp(r->enabled);
			}
			if (Widget *b = findWidget(kBfi))
				b->desc = bfiHelp();
			if (Widget *a = findWidget(kAspect)) {
				fillAspectRatios(*a);
				a->enabled = w.value != 0;
				a->desc = aspectHelp(a->enabled);
			}
			break;
		case kAspect:
			if (w.value >= 0 && w.value < (int)_aspectChoices.size()) {
				const int index = _aspectChoices[w.value];
				ConfMan.set("fullscreen_aspect", aspectRatio(index).ini);
				displaySetAspectRatio(index); // the engine resizes on EVENT_SCREEN_CHANGED
				w.desc = aspectHelp(true);
				logEvent("aspect ratio %s", aspectRatio(index).ini);
			}
			break;
		case kRefreshRate:
			ConfMan.setInt("refresh_rate", w.value <= 0 || w.value > (int)_refreshRates.size() ? 0 : _refreshRates[w.value - 1]);
			displayRefreshRateChanged();
			w.desc = refreshHelp(true);
			if (Widget *b = findWidget(kBfi))
				b->desc = bfiHelp();
			logEvent("refresh rate %d (display now %d Hz)", ConfMan.getInt("refresh_rate"), displayCurrentRefreshHz());
			break;
		case kResolution:
			if (w.value >= 0 && w.value < (int)_windowSizes.size()) {
				const int rw = _windowSizes[w.value].x, rh = _windowSizes[w.value].y;
				ConfMan.removeKey("width", Common::ConfigManager::kTransientDomain);
				ConfMan.removeKey("height", Common::ConfigManager::kTransientDomain);
				ConfMan.setInt("width", rw);
				ConfMan.setInt("height", rh);
				displaySetWindowSize(rw, rh); // the engine resizes on EVENT_SCREEN_CHANGED
				logEvent("window size %dx%d", rw, rh);
			}
			break;
		case kZoom: {
			const int quarters = CLIP<int>(w.value + kZoomMinQuarters, kZoomMinQuarters, kZoomMaxQuarters);
			ConfMan.set("view_zoom", formatZoom(quarters));
			displaySetZoomSetting(quarters); // the engine resizes on EVENT_SCREEN_CHANGED
			int ow, oh;
			displayOutputSize(ow, oh);
			w.desc = zoomHelp(ow, oh);
			updateHudZoomHelp();
			break;
		}
		case kHudZoom:
			setHudZoomSetting(w.value + kHudZoomMinQuarters);
			w.desc = hudZoomHelp();
			break;
		case kMinimapZoom:
			setMinimapZoomSetting(w.value + kHudZoomMinQuarters);
			w.desc = minimapZoomHelp();
			break;
		case kFiltering:
			displaySetScreenFilter(w.value);
			ConfMan.set("screen_filter", screenFilterKey(w.value));
			w.desc = filterHelp(w.value);
			break;
		case kWideActivation:
			ConfMan.setBool("wide_activation", w.value != 0);
			break;
		case kBfi:
			ConfMan.setBool("bfi", w.value != 0);
			displayBfiSettingsChanged();
			{
				const BfiPlan plan = displayBfiPlan();
				logEvent("bfi %s: %.2f Hz, %d lit + %d black refreshes per 60 Hz strobe, %s", w.value ? "on" : "off",
				         plan.refreshHz, plan.litRefreshes, plan.refreshesPerStrobe - plan.litRefreshes,
				         bfiRunning() ? "running" : "not running");
			}
			w.desc = bfiHelp();
			if (Widget *bb = findWidget(kBfiBoost))
				bb->enabled = w.value != 0;
			break;
		case kBfiBoost:
			ConfMan.setBool("bfi_boost", w.value != 0);
			displayBfiSettingsChanged();
			logEvent("bfi boost %s", w.value ? "on" : "off");
			break;
		case kFrameSkip:
			ConfMan.setBool("frameSkip", w.value != 0);
			engine->applyGameSettings();
			break;
		case kMusic: ConfMan.setInt("music_volume", w.value); g_engine->syncSoundSettings(); break;
		case kSfx: ConfMan.setInt("sfx_volume", w.value); g_engine->syncSoundSettings(); break;
		case kSpeech: ConfMan.setInt("speech_volume", w.value); g_engine->syncSoundSettings(); break;
		case kMute: ConfMan.setBool("mute", w.value != 0); g_engine->syncSoundSettings(); break;
		case kAudioQuality:
			ConfMan.set("audio_quality", Templar::audioQualityKey((Templar::AudioQuality)CLIP(w.value, 0, 2)));
			Templar::reloadAudioSettings();
			if (w.value == Templar::kAudioRemastered)
				Templar::ensureRemasterBuilding();
			w.desc = audioQualityHelp();
			break;
		case kMusicStereo: ConfMan.setInt("music_stereo", w.value); Templar::reloadAudioSettings(); break;
		case kMusicReverb: ConfMan.setBool("music_reverb", w.value != 0); Templar::reloadAudioSettings(); break;
		case kCamera:
			ConfMan.setBool("camera_on_player", w.value != 0);
			engine->applyGameSettings();
			break;
		case kCameraSmoothing:
			// Read by the map every frame: takes effect at once.
			ConfMan.setInt("camera_smoothing_ms", w.value);
			w.detail = cameraSmoothingLabel(w.value);
			break;
		case kFrameLimit: ConfMan.setBool("frameLimit", w.value != 0); engine->applyGameSettings(); break;
		case kDpadMove: ConfMan.setBool("pad_dpad_move", w.value != 0); break;
		case kTank: ConfMan.setBool("pad_tank", w.value != 0); break;
		case kMovement:
			ConfMan.set("movement", w.value ? "modern" : "classic");
			moveTuningChanged();
			break;
		case kCheats: ConfMan.setBool("cheat", w.value != 0); engine->applyGameSettings(); break;
		case kInstantFalling: ConfMan.setBool("instant_falling", w.value != 0); break;
		case kAutoSearch: ConfMan.setBool("search_auto_target", w.value != 0); engine->applyGameSettings(); break;
		case kOutlineColor:
			ConfMan.set("search_outline_color", kOutlineColors[CLIP(w.value, 0, kOutlineColorCount - 1)].key);
			engine->applyGameSettings();
			break;
		case kSearchHighlight:
			ConfMan.set("search_highlight", w.value == 1 ? "outline" : "triangles");
			engine->applyGameSettings();
			break;
		case kMeterNumbers: ConfMan.setBool("hud_meter_numbers", w.value != 0); break;
		case kMedikitCount: ConfMan.setBool("hud_medikit_count", w.value != 0); break;
		case kStanceIcon: ConfMan.setBool("stance_icon", w.value != 0); break;
		case kModernReticle: ConfMan.setBool("reticle_accuracy", w.value != 0); break;
		case kReticleShape: ConfMan.setBool("reticle_modern_shape", w.value != 0); break;
		case kTacticalRelative: ConfMan.setBool("tactical_relative", w.value != 0); break;
		case kSearchIcon: ConfMan.setBool("search_icon", w.value != 0); break;
		case kSearchPress: ConfMan.set("search_press", w.value ? "tap" : "hold"); break;
		case kWeaponTweaks:
			ConfMan.setBool("weapon_tweaks", w.value != 0);
			logEvent("weapon tweaks %s", w.value ? "on" : "off");
			break;
		case kBulletTracers: ConfMan.setBool("bullet_tracers", w.value != 0); break;
		case kAimMode:
			ConfMan.set("aim_mode", w.value ? "original" : "precise");
			logEvent("aim %s", w.value ? "original" : "precise");
			break;
		case kAutoAim:
			ConfMan.setBool("auto_aim", w.value != 0);
			logEvent("auto aim %s", w.value ? "on" : "off");
			break;
		case kUpdateCheck: ConfMan.setBool("update_check", w.value != 0); break;
		case kMinimap:
			ConfMan.setBool("minimap", w.value != 0);
			if (w.value > 0)
				ConfMan.set("minimap_corner", minimapCornerKey(w.value - 1));
			break;
		case kAutosave:
			ConfMan.setInt("autosave_minutes", kAutosaveChoices[CLIP(w.value, 0, kAutosaveChoiceCount - 1)].minutes);
			break;
		case kMinimapSize: ConfMan.set("minimap_size", minimapSizeKey(w.value)); break;
		case kMinimapOpacity:
			w.value = MAX(w.value, 20); // never fully see-through
			ConfMan.setInt("minimap_opacity", w.value);
			break;
		case kTouchSize: ConfMan.setInt("touch_size", w.value); break;
		case kTouchOpacity: ConfMan.setInt("touch_opacity", w.value); break;
		case kRumble:
			ConfMan.setInt("pad_rumble", w.value);
			padRumbleTest(); // feel the new strength
			break;
		case kPrompts: {
			static const char *const kPromptKeys[] = { "auto", "xbox", "playstation", "nintendo" };
			ConfMan.set("button_prompts", kPromptKeys[CLIP(w.value, 0, 3)]);
			relayout(); // the button names in the list follow the choice
			break;
		}
		default: break;
		}
	}

	bool back() override {
		if (g_saveSettingsHook)
			g_saveSettingsHook();
		return true;
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInTabPrev, ""});
		out.push_back({kInTabNext, "PAGE"});
		out.push_back({kInLeft, "CHANGE"});
		out.push_back({kInBack, "BACK"});
	}

private:
	static Common::String filterHelp(int filter) {
		Common::String s = screenFilterHelp(filter);
		if (!displayScreenLinesAllowed())
			s += " Scanlines and CRT need a screen at least 720 pixels tall.";
		return s;
	}

	static Common::String hudZoomHelp() {
		return zoomSettingHelp("How big the status bar and pickups are drawn. 1X is the original's size on this screen "
		                       "(as at 1X zoom), whatever the zoom.", hudZoomSetting());
	}
	static Common::String minimapZoomHelp() {
		return zoomSettingHelp("How big the minimap is drawn, on its own. 1X is the original's size on this screen, "
		                       "whatever the zoom; MINIMAP SIZE sets how much of the map it shows.", minimapZoomSetting());
	}
	static Common::String zoomSettingHelp(const char *what, int setting) {
		Common::String s = what;
		const HudScale hs = hudScaleFor(displayOriginalScale16(), displayZoomScale16(), setting,
		                                gameViewW(), gameViewH());
		s += Common::String::format(" Now %s screen pixels per pixel", hudScaleLabel(hs).c_str());
		const HudScale want = hudScaleFor(displayOriginalScale16(), displayZoomScale16(), setting, 1 << 16, 1 << 16);
		s += (long)want.num * hs.den > (long)hs.num * want.den ? " (lowered to fit the screen)." : ".";
		if (!hs.isWhole())
			s += " Pixels that aren't a whole number of screen pixels are blended at their edges to stay even.";
		return s;
	}
	static int gameViewW() { int w, h; displayGameViewSize(w, h); return w; }
	static int gameViewH() { int w, h; displayGameViewSize(w, h); return h; }
	void updateHudZoomHelp() {
		if (Widget *wd = findWidget(kHudZoom))
			wd->desc = hudZoomHelp();
		if (Widget *wd = findWidget(kMinimapZoom))
			wd->desc = minimapZoomHelp();
	}
	void fillRefreshRates(Widget &r) {
		int rates[32];
		const int n = displayRefreshRateChoices(rates, 32);
		_refreshRates.clear();
		r.choices.push_back("DESKTOP");
		const int want = confInt("refresh_rate", 0);
		r.value = 0;
		for (int i = 0; i < n; i++) {
			_refreshRates.push_back(rates[i]);
			r.choices.push_back(Common::String::format("%d HZ", rates[i]));
			if (rates[i] == want)
				r.value = i + 1;
		}
		if (want > 0 && r.value == 0) {
			// Kept from another display: show it, the desktop's rate is used.
			_refreshRates.push_back(want);
			r.choices.push_back(Common::String::format("%d HZ", want));
			r.value = r.choices.size() - 1;
		}
	}

	// Window sizes offered: the common ones that fit on this display, plus
	// the display's own size; the size in use (cw x ch) too if it fits.
	// A size bigger than the display (an ini from another screen) isn't
	// offered: the display's own size stands for it.
	void fillWindowSizes(Widget &res, int cw, int ch) {
		int dw, dh;
		displaySize(dw, dh);
		int ws[24], hs[24];
		const int n = windowSizeChoices(dw, dh, ws, hs, 24);
		_windowSizes.clear();
		for (int i = 0; i < n; i++)
			_windowSizes.push_back(Common::Point(ws[i], hs[i]));
		const bool fits = dw <= 0 || dh <= 0 || (cw <= dw && ch <= dh);
		int value = -1;
		for (uint i = 0; i < _windowSizes.size(); i++)
			if (_windowSizes[i].x == cw && _windowSizes[i].y == ch)
				value = i;
		if (value < 0 && fits && cw > 0 && ch > 0) {
			// The size in use, in order by area.
			uint at = 0;
			while (at < _windowSizes.size() && _windowSizes[at].x * _windowSizes[at].y <= cw * ch)
				at++;
			_windowSizes.insert_at(at, Common::Point(cw, ch));
			value = at;
		}
		if (value < 0)
			value = _windowSizes.size() - 1; // too big: the display's own size stands for it
		res.choices.clear();
		for (uint i = 0; i < _windowSizes.size(); i++)
			res.choices.push_back(Common::String::format("%d x %d", _windowSizes[i].x, _windowSizes[i].y));
		res.value = value;
	}

	// Aspect ratios offered: DISPLAY and those no wider than the display (a
	// wider one would only add bars above and below), plus the one in use.
	void fillAspectRatios(Widget &a) {
		int ow, oh;
		displayOutputSize(ow, oh);
		const int current = displayAspectRatio();
		a.choices.clear();
		_aspectChoices.clear();
		a.value = 0;
		for (int i = 0; i < aspectRatioCount(); i++) {
			if (i != kAspectDisplay && i != current && !aspectFitsWidth(i, ow, oh))
				continue;
			if (i == current)
				a.value = a.choices.size();
			a.choices.push_back(aspectRatio(i).label);
			_aspectChoices.push_back(i);
		}
	}

	static Common::String aspectHelp(bool full) {
		Common::String s = "The shape of the picture in full screen. DISPLAY fills the screen; a narrower ratio puts black bars at the sides. "
		                   "Never stretched: the zoom works inside it, with square pixels.";
		if (!full)
			s += " Full screen only: a window is the shape you give it.";
		return s;
	}

	static Common::String refreshHelp(bool full) {
		Common::String s = "The refresh rate in full screen. DESKTOP keeps your display's own. "
		                   "Black frame insertion wants 120 or 240 Hz.";
		const int hz = displayCurrentRefreshHz();
		if (!full)
			s += " Full screen only: a window runs at the desktop's rate.";
		if (hz > 0)
			s += Common::String::format(" Now %d Hz.", hz);
		return s;
	}

	static Common::String bfiHelp() {
		Common::String s = "WARNING: STROBES 60 TIMES A SECOND. Leave off if you are sensitive to flashing light (photosensitive epilepsy). "
		                   "Clearer motion, like a CRT: the picture is shown, then black for as long, 60 times a second.";
		const BfiPlan plan = displayBfiPlan();
		const int hz = (int)(plan.refreshHz + 0.5f);
		switch (plan.problem) {
		case kBfiOk:
			s += Common::String::format(" Your %d Hz display: %d lit, %d black refresh%s per strobe.", hz,
			                            plan.litRefreshes, plan.refreshesPerStrobe - plan.litRefreshes,
			                            plan.litRefreshes > 1 ? "es" : "");
			break;
		case kBfiUnknownRate:
			s += " Needs vsync on a 120 or 240 Hz display; this display's rate is unknown, so it stays off.";
			break;
		case kBfiTooSlow:
			s += Common::String::format(" Needs 120 or 240 Hz: at %d Hz it stays off, as black refreshes would flicker 30 times a second (see Refresh rate, full screen).", hz);
			break;
		default:
			s += Common::String::format(" Needs 120 or 240 Hz: at %d Hz it stays off (see Refresh rate, full screen).", hz);
			break;
		}
		return s;
	}

	static Common::String zoomHelp(int ow, int oh) {
		// What the setting draws in play (menus hold it at 1x or below).
		const int setting = displayZoomSetting();
		const int s16 = zoomScale16(setting, ow, oh);
		const int gw = ow * kScaleOne / s16, gh = oh * kScaleOne / s16;
		Common::String s = "1X is the size characters were in the original at 480p. Smaller values make pixels smaller "
		                   "and show more of the playing field; larger values make pixels bigger.";
		s += Common::String::format(" Now %s screen pixels per game pixel: %d x %d of the game", scaleLabel(s16).c_str(), gw, gh);
		if (setting > displayMaxZoomSetting())
			s += " (the most this screen allows).";
		else if (setting < displayMinZoomSetting())
			s += " (pixels never get smaller than a screen pixel).";
		else
			s += ".";
		return s;
	}

	Widget &row(int id, Widget::Kind kind, const char *label, const char *desc) {
		Widget &w = add(id, kind, Common::Rect(_rowX, _rowY, _rowX + _rowW, _rowY + 22), label, desc);
		_rowY += _rowStep;
		return w;
	}

	int listIndex(int widget) const {
		for (uint k = 0; k < _listRows.size(); k++)
			if (_listRows[k] == widget)
				return k;
		return -1;
	}

	/**
	 * Scroll the list so the focused row is in view, and place the rows: the
	 * ones out of view are hidden (still reached with up/down).
	 */
	void applyScroll() {
		if (!_scrolls) {
			for (int k : _listRows)
				_widgets[k].hidden = false;
			return;
		}
		const int n = _listRows.size();
		const int fi = listIndex(_focus);
		if (fi >= 0) {
			if (fi < _scrollRow)
				_scrollRow = fi;
			if (fi >= _scrollRow + _visibleRows)
				_scrollRow = fi - _visibleRows + 1;
		}
		_scrollRow = CLIP(_scrollRow, 0, MAX(0, n - _visibleRows));
		for (int k = 0; k < n; k++) {
			Widget &w = _widgets[_listRows[k]];
			w.rect.moveTo(w.rect.left, _listTop + (k - _scrollRow) * _rowStep);
			w.hidden = k < _scrollRow || k >= _scrollRow + _visibleRows;
		}
	}

	void switchTab(int tab, bool keepFocusOnTab) {
		_tab = tab;
		_scrollRow = 0;
		_menu->playSound(0);
		relayout();
		// After the relayout, focus the tab itself or the first option.
		_focusAfter = keepFocusOnTab ? kTabBase + tab : -1;
		_widgets.clear();
		_focus = -1;
		layout(_canvasW, _canvasH);
		_needsLayout = false;
		if (_focusAfter >= 0)
			setFocusId(_focusAfter);
		else
			for (uint i = 0; i < _widgets.size(); i++)
				if (_widgets[i].id < kTabBase && _widgets[i].focusable) {
					_focus = i;
					break;
				}
		if (_focus < 0)
			setFocusId(kTabBase + tab);
	}

	int _tab;
	int _focusAfter = -1;
	Common::Array<int> _refreshRates; // the REFRESH RATE choices after DESKTOP, in Hz
	Common::Array<int> _aspectChoices; // the ASPECT RATIO choices, as platform/aspect.h indexes
	Common::Array<Common::Point> _windowSizes; // the WINDOW SIZE choices
	Common::Rect _panel, _helpPanel;
	int _rowX = 0, _rowY = 0, _rowW = 0, _titleX = 0, _rowStep = 26;
	// The option rows (indexes into _widgets) and their scrolling.
	Common::Array<int> _listRows;
	int _listTop = 0, _visibleRows = 1, _scrollRow = 0;
	bool _scrolls = false;
	Common::Rect _scrollBar;
};

// ---------------------------------------------------------------------------
// Main menu
// ---------------------------------------------------------------------------

MenuScreen *createLoadoutScreen(); // loadout-screen.cpp
MenuScreen *nextUpdateScreen();    // update-screen.cpp
MenuScreen *createMapScreen();     // map-screen.cpp

class MainScreen : public MenuScreen {
public:
	enum { kResume = 1, kNewGame, kLoad, kSave, kOptions, kCredits, kQuit, kInventory, kMap, kControls };

	/** title: the menu at boot, before any game is running. */
	explicit MainScreen(bool title = false) : _title(title) {}

	void layout(int w, int h) override {
		const int aw = 640, ah = 480;
		const int ax = (w - aw) / 2, ay = (h - 20 - ah) / 2;
		const bool wide = ax > 0;
		const int pw = 264;
		const int px = wide ? MAX(24, ax - 96) : 22;
		const bool alive = playing();
		const bool canSave = !_title && Ultima8Engine::get_instance()->canSaveGameStateCurrently();

		struct Entry { int id; const char *label; const char *desc; bool enabled; };
		const Entry entries[] = {
			{ kResume, "RESUME", "Back to the mission.", alive },
			{ kInventory, "INVENTORY", "Your weapons and items. Switch weapons or pick an item to use. On the rebel base, the storage locker too.", alive },
			{ kMap, "MAP", "The full-size map of the mission.", alive },
			{ kNewGame, "NEW GAME", _title ? "Start from the first mission. Choose how hard the WEC hits back."
			                               : "Start again from the first mission. Choose how hard the WEC hits back.", true },
			{ kLoad, "LOAD GAME", "Continue from one of your saved games.", true },
			{ kSave, "SAVE GAME", canSave ? "Save your progress." : "You can't save right now.", canSave },
			{ kOptions, "OPTIONS", "Video, sound, gameplay and controls.", true },
			{ kControls, "CONTROLS", "The controller and what each button does. You can change them here too.", true },
			{ kCredits, "CREDITS", "The people who made Crusader: No Remorse.", true },
			{ kQuit, "QUIT", _title ? "Leave the game." : "Leave the mission and go back to the main menu.", true },
		};
		const int rowH = 24, gap = 4;
		int n = 0;
		for (const auto &e : entries)
			if (shown(e.id, alive))
				n++;
		const int titleH = Painter::fontHeight(kFontTitle) * 2 + 18;
		const int ph = 16 + titleH + n * (rowH + gap) + 12;
		const int py = MAX(8, (h - 20 - ph) / 2);
		_panel = Common::Rect(px, py, px + pw, py + ph);
		_titleY = py + 12;
		int y = py + 16 + titleH;
		for (const auto &e : entries) {
			if (!shown(e.id, alive))
				continue;
			Widget &wd = add(e.id, Widget::kButton, Common::Rect(px + 18, y, px + pw - 14, y + rowH), e.label, e.desc);
			wd.enabled = e.enabled;
			y += rowH + gap;
		}
		if (s_focusCredits) {
			s_focusCredits = false;
			setFocusId(kCredits);
		}

		// Info panel on the right, over the old button holes in the picture.
		const int iw = 236;
		const int ix = wide ? MIN(w - 24 - iw, ax + aw + 96 - iw) : w - 22 - iw;
		_info = Common::Rect(ix, py, ix + iw, py + (_title ? 110 : 156 + (World::get_instance() ? 86 : 0)));
	}

	// Name and version (0.X: CMakeLists.txt, scripts/bump_version.py) in the bottom left corner,
	// drawn on the button hint bar. Every merged fix or update bumps the version, so repeatable
	// runs (--virtual-time: the screenshot tests) show "V0.X" and their hashes don't change with it.
	const char *cornerTag() const override {
		if (ConfMan.hasKey("fixed_version_tag") && ConfMan.getBool("fixed_version_tag"))
			return "TEMPLAR: NO MISGIVINGS V0.X";
		return "TEMPLAR: NO MISGIVINGS V" TEMPLAR_VERSION;
	}

	void paint(Painter &p) override {
		p.panel(_panel);
		p.text(kFontTitle, "CRUSADER", _panel.left + 18, _titleY);
		p.text(kFontTitle, "NO REMORSE", _panel.left + 18, _titleY + Painter::fontHeight(kFontTitle) + 2);
		p.hline(_panel.left + 18, _panel.right - 14, _titleY + Painter::fontHeight(kFontTitle) * 2 + 8, kColRedDark);
		MenuScreen::paint(p);

		p.panel(_info);
		p.panelHeader(Common::Rect(_info.left + 4, _info.top + 4, _info.right - 4, _info.top + 22), "STATUS");
		int y = _info.top + 32;
		const int x = _info.left + 12;
		Widget *f = focused();
		if (f) {
			p.text(kFontLabel, f->label, x, y);
			y += 14;
			y += p.textWrapped(kFontTerminal, f->desc, x, y, _info.width() - 24) + 6;
		}
		if (_title)
			return;
		p.hline(x, _info.right - 12, y, kColRedDark);
		y += 8;
		const int diff = World::get_instance() ? World::get_instance()->getGameDifficulty() : 0;
		p.text(kFontLabel, "DIFFICULTY", x, y);
		p.text(kFontSmall, difficultyName(diff), _info.right - 12, y, kAlignRight, kColWhite);
		y += 14;
		uint32 secs = Ultima8Engine::get_instance()->getGameTimeInSeconds();
		p.text(kFontLabel, "PLAY TIME", x, y);
		p.text(kFontSmall, Common::String::format("%u:%02u:%02u", secs / 3600, (secs / 60) % 60, secs % 60), _info.right - 12, y, kAlignRight, kColWhite);
		y += 14;
		if (!playing()) {
			p.text(kFontLabel, "SILENCER DOWN", x, y);
			y += 14;
		}
		if (World::get_instance()) {
			// Kept per save game by the engine (game/templar-stats.cpp).
			const GameStats &st = gameStats();
			y += 2;
			p.hline(x, _info.right - 12, y, kColRedDark);
			y += 8;
			const struct { const char *label; uint32 value; } rows[] = {
				{ "TOTAL KILLS", st.totalKills() },
				{ "HUMANS KILLED", st.humansKilled },
				{ "ROBOTS DESTROYED", st.robotsDestroyed },
				{ "EXPLOSIONS", st.explosions },
				{ "ROUNDS FIRED", st.roundsFired },
			};
			for (const auto &row : rows) {
				p.text(kFontLabel, row.label, x, y);
				p.text(kFontSmall, Common::String::format("%u", row.value), _info.right - 12, y, kAlignRight, kColWhite);
				y += 14;
			}
		}
	}

	bool input(MenuInput in) override {
		if (in == kInStart && playing()) {
			_menu->playSound(2);
			_menu->pop();
			return true;
		}
		return MenuScreen::input(in);
	}

	void tick(uint32 now) override {
		// A newer release (src/platform/updater.h), or the notice after updating.
		if (MenuScreen *s = nextUpdateScreen())
			_menu->push(s);
	}

	bool back() override {
		// No escaping the menu at boot or when the Silencer is dead.
		return playing();
	}

	void activate(Widget &w) override {
		switch (w.id) {
		case kResume:
			_menu->pop();
			break;
		case kInventory:
			_menu->push(createLoadoutScreen());
			break;
		case kMap:
			_menu->push(createMapScreen());
			break;
		case kNewGame:
			if (_title)
				_menu->push(new DifficultyScreen(true));
			else if (avatarAlive())
				_menu->push(new ConfirmScreen(kTagNewGame, "NEW GAME", "Start a new game? Anything since your last save will be lost.", false));
			else
				startNewGame();
			break;
		case kLoad:
			_menu->push(new SaveLoadScreen(false));
			break;
		case kSave:
			_menu->push(new SaveLoadScreen(true));
			break;
		case kControls:
			_menu->push(new ControlsScreen());
			break;
		case kOptions:
			_menu->push(new OptionsScreen());
			break;
		case kCredits: {
			Common::String problem;
			if (!findCreditsFiles(problem)) {
				_menu->push(new NoticeScreen("CREDITS", problem, 8000));
				break;
			}
			_menu->Close();
			s_focusCredits = true;
			// The start process opens the menu again after them.
			if (!playCredits())
				warning("Credits: the game's credits files could not be read");
			break;
		}
		case kQuit:
			// In a mission (Illuminerdi): back to the main menu, not the desktop.
			if (_title)
				_menu->push(new ConfirmScreen(kTagQuit, "QUIT", "Quit Crusader and go back to the desktop?", true));
			else if (avatarAlive())
				_menu->push(new ConfirmScreen(kTagMainMenu, "QUIT", "Go back to the main menu? Anything since your last save will be lost.", false));
			else
				toMainMenu();
			break;
		default:
			break;
		}
	}

	void dialogResult(int tag, bool yes) override {
		if (tag == kTagNewGame && yes)
			startNewGame(); // last: the menu is gone after this
		else if (tag == kTagMainMenu && yes)
			toMainMenu(); // last, as above
	}

	void prompts(Common::Array<Prompt> &out) const override {
		out.push_back({kInAccept, "SELECT"});
		if (playing())
			out.push_back({kInBack, "RESUME"});
	}

private:
	/** A mission is under way (something to resume). */
	bool playing() const { return !_title && avatarAlive(); }

	bool shown(int id, bool alive) const {
		if (_title && id == kSave)
			return false;
		// Credits only on the main menu (Illuminerdi).
		if (!_title && id == kCredits)
			return false;
		// Paused in a mission (Illuminerdi): no New Game. It stays at boot and when
		// the Silencer is down.
		if (!_title && alive && id == kNewGame)
			return false;
		return alive || (id != kResume && id != kInventory && id != kMap);
	}

	/** Leave the mission: the game starts again at the main menu, without the intro movie. */
	void toMainMenu() {
		_menu->Close();
		s_skipTitle = false;
		Ultima8Engine::get_instance()->newGame(-1);
		CruGame *game = dynamic_cast<CruGame *>(Game::get_instance());
		if (game)
			game->setSkipIntroMovie();
	}

	void startNewGame() {
		_menu->Close();
		s_skipTitle = true; // straight to the difficulty
		Ultima8Engine::get_instance()->newGame(-1);
		// When starting a new game from the menu, skip the intro movies.
		CruGame *game = dynamic_cast<CruGame *>(Game::get_instance());
		if (game)
			game->setSkipIntroMovie();
	}

	bool _title;
	Common::Rect _panel, _info;
	int _titleY = 0;
};

} // End of namespace UI

Common::String currentSaveDescription() {
	return UI::saveDescription();
}

// ---------------------------------------------------------------------------
// Entry points
// ---------------------------------------------------------------------------

using namespace UI;

void openMainMenu() {
	TemplarMenuGump *g = new TemplarMenuGump(new MainScreen());
	g->setMenuMusic(true);
	g->InitGump(nullptr, true);
}

void openDifficultyMenu() {
	TemplarMenuGump::open(new DifficultyScreen());
}

bool startMenuDone() {
	if (s_difficultyChosen) {
		s_difficultyChosen = false;
		return true;
	}
	// Nothing is open (the start process only runs then): open the menu, or
	// open it again after the credits or a load that failed.
	if (s_skipTitle) {
		s_skipTitle = false;
		openDifficultyMenu();
		return false;
	}
	s_titleShowing = true;
	if (s_focusCredits) {
		// Back from the credits: their music ends here, not held under the menu's.
		MusicProcess *music = MusicProcess::get_instance();
		if (music)
			music->playMusic(0);
	}
	TemplarMenuGump *g = new TemplarMenuGump(new MainScreen(true));
	g->setMenuMusic(true);
	g->InitGump(nullptr, true);
	return false;
}

void openSaveLoadMenu(bool save) {
	TemplarMenuGump::open(new SaveLoadScreen(save));
}

void verifyQuit() {
	TemplarMenuGump::open(new ConfirmScreen(kTagQuit, "QUIT", "Quit Crusader and go back to the desktop?", true, true));
}

static int synthKey(const Common::Event &ev, int &stickState) {
	// Controller → keys for the engine's own modal gumps (keypads, terminals,
	// message boxes), so they work from the pad too.
	if (ev.type == Common::EVENT_JOYAXIS_MOTION) {
		if (ev.joystick.axis != Common::JOYSTICK_AXIS_LEFT_STICK_X && ev.joystick.axis != Common::JOYSTICK_AXIS_LEFT_STICK_Y)
			return 0;
		const int on = Common::JOYAXIS_MAX / 2;
		int next = ev.joystick.position > on ? 1 : (ev.joystick.position < -on ? -1 : 0);
		const int bit = ev.joystick.axis == Common::JOYSTICK_AXIS_LEFT_STICK_X ? 0 : 2;
		int old = (stickState >> bit) & 3;
		int enc = next < 0 ? 2 : next;
		if (enc == old)
			return 0;
		stickState = (stickState & ~(3 << bit)) | (enc << bit);
		if (!next)
			return 0;
		if (bit == 0)
			return next > 0 ? Common::KEYCODE_RIGHT : Common::KEYCODE_LEFT;
		return next > 0 ? Common::KEYCODE_DOWN : Common::KEYCODE_UP;
	}
	if (ev.type != Common::EVENT_JOYBUTTON_DOWN)
		return 0;
	switch (ev.joystick.button) {
	case Common::JOYSTICK_BUTTON_DPAD_UP: return Common::KEYCODE_UP;
	case Common::JOYSTICK_BUTTON_DPAD_DOWN: return Common::KEYCODE_DOWN;
	case Common::JOYSTICK_BUTTON_DPAD_LEFT: return Common::KEYCODE_LEFT;
	case Common::JOYSTICK_BUTTON_DPAD_RIGHT: return Common::KEYCODE_RIGHT;
	case Common::JOYSTICK_BUTTON_A: return Common::KEYCODE_RETURN;
	case Common::JOYSTICK_BUTTON_B: case Common::JOYSTICK_BUTTON_BACK: return Common::KEYCODE_ESCAPE;
	default: return 0;
	}
}

bool handleEngineEvent(const Common::Event &ev, Ultima::Ultima8::Gump *modal) {
	TemplarMenuGump *menu = dynamic_cast<TemplarMenuGump *>(modal);
	switch (ev.type) {
	case Common::EVENT_JOYBUTTON_DOWN:
	case Common::EVENT_JOYBUTTON_UP:
	case Common::EVENT_JOYAXIS_MOTION: {
		// The in-game controls always see the controller's state, and act on
		// it only while no menu or dialog is open.
		if (padHandleEvent(ev, modal == nullptr))
			return true;
		if (menu) {
			menu->onPad(ev);
			return true;
		}
		static int stickState = 0;
		if (Ultima::Ultima8::KeypadGump *keypad = dynamic_cast<Ultima::Ultima8::KeypadGump *>(modal)) {
			// A cursor over the keypad's buttons: move, A presses the button,
			// X deletes, Start enters the code, B / Back cancels.
			if (ev.type == Common::EVENT_JOYBUTTON_DOWN) {
				switch (ev.joystick.button) {
				case Common::JOYSTICK_BUTTON_X: keypad->padDelete(); return true;
				case Common::JOYSTICK_BUTTON_START: case Common::JOYSTICK_BUTTON_Y: keypad->padEnter(); return true;
				default: break;
				}
			}
			switch (synthKey(ev, stickState)) {
			case Common::KEYCODE_UP: keypad->padMove(0, -1); break;
			case Common::KEYCODE_DOWN: keypad->padMove(0, 1); break;
			case Common::KEYCODE_LEFT: keypad->padMove(-1, 0); break;
			case Common::KEYCODE_RIGHT: keypad->padMove(1, 0); break;
			case Common::KEYCODE_RETURN: keypad->padPress(); break;
			case Common::KEYCODE_ESCAPE: keypad->OnKeyDown(Common::KEYCODE_ESCAPE, 0); break;
			default: break;
			}
			return true;
		}
		if (Ultima::Ultima8::ComputerGump *computer = dynamic_cast<Ultima::Ultima8::ComputerGump *>(modal)) {
			// A skips the typing, turns the page or closes at the end; B / Back
			// closes (the keyboard has the original's keys, which differ).
			switch (synthKey(ev, stickState)) {
			case Common::KEYCODE_RETURN: computer->padAdvance(); break;
			case Common::KEYCODE_ESCAPE: computer->Close(); break;
			default: break;
			}
			return true;
		}
		int key = synthKey(ev, stickState);
		if (modal && key) {
			modal->OnKeyDown(key, 0);
			modal->OnKeyUp(key);
		}
		return modal != nullptr;
	}
	case Common::EVENT_MAINMENU:
		// Start / Ctrl+F5 when the keymapper reports it as ScummVM's main menu.
		if (menu) {
			Common::Event start;
			start.type = Common::EVENT_JOYBUTTON_DOWN;
			start.joystick.button = Common::JOYSTICK_BUTTON_START;
			menu->onPad(start);
		} else if (!modal) {
			openMainMenu();
		}
		return true;
	case Common::EVENT_WHEELUP:
	case Common::EVENT_WHEELDOWN:
		if (menu) {
			menu->onMouseWheel(ev.type == Common::EVENT_WHEELUP);
			return true;
		}
		return false;
	default:
		return false;
	}
}

} // End of namespace Templar
