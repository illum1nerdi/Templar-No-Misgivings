/* Templar: No Misgivings
 *
 * The controller-friendly menu system: one full-screen modal gump that owns
 * a stack of screens. Every screen lays its widgets out on a logical canvas
 * (640x480 on a 640x480 display, 960x540 at 1920x1080, ...) that is drawn
 * at 1x and scaled up by a whole number, so the game's pixel art stays sharp
 * at any resolution. Focus moves between widgets with the d-pad, left stick
 * or arrow keys; the mouse still works by pointing and clicking.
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

#ifndef TEMPLAR_UI_MENU_GUMP_H
#define TEMPLAR_UI_MENU_GUMP_H

#include "common/array.h"
#include "common/events.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/str-array.h"

#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/misc/classtype.h"

#include "ui/ui-draw.h"

namespace Templar {
namespace UI {

/** What a key, button or stick movement means to a menu. */
enum MenuInput {
	kInNone,
	kInUp, kInDown, kInLeft, kInRight,
	kInAccept,   // A / Enter / Space
	kInBack,     // B / Escape / Backspace
	kInTabPrev,  // LB / Q / Page Up
	kInTabNext,  // RB / E / Page Down
	kInAction,   // X / Delete: screen-specific (delete a save)
	kInAction2,  // Y / R: screen-specific (use an item)
	kInAction3,  // right stick click / I: screen-specific (show or hide details)
	kInStart     // Start: close the menu and return to the game
};

enum InputDevice { kDeviceKeyboard, kDeviceMouse, kDevicePad };

struct Widget {
	enum Kind { kButton, kToggle, kSlider, kChoice, kSlot, kStatic };

	int id = 0;
	Kind kind = kButton;
	Common::Rect rect;
	Common::String label;
	Common::String desc;   // shown in the screen's help/info area when focused
	Common::String detail; // right-hand text (slot date, static value)
	bool enabled = true;
	bool focusable = true;
	// Scrolled out of its list's view: not drawn and not under the mouse, but
	// still reached by up/down (the list scrolls to it).
	bool hidden = false;
	int value = 0, min = 0, max = 1, step = 1;
	Common::StringArray choices;
	// Sliders that name their value in detail: the widest value, so the bar stays put.
	Common::String widestDetail;

	bool adjustable() const { return kind == kToggle || kind == kSlider || kind == kChoice; }
};

/** A prompt in the button bar along the bottom. */
struct Prompt {
	MenuInput input;
	Common::String label;
};

class TemplarMenuGump;

enum Backdrop {
	kBackdropArt,   // the original menu art (the Silencer), centred
	kBackdropTech,  // dark grid
	kBackdropWorld  // the paused game, dimmed (for dialogs over play)
};

class MenuScreen {
public:
	virtual ~MenuScreen() {}

	/** Fill _widgets for a canvas of w x h. Called again when it changes. */
	virtual void layout(int w, int h) = 0;
	/** Draw the screen. The default draws every widget. */
	virtual void paint(Painter &p);
	virtual void paintWidget(Painter &p, const Widget &w, bool focused);
	/**
	 * The font for the values on the right: the item font, or on screens
	 * where some value would not fit beside its label (the two-column
	 * binding lists), the small font for every value on the screen.
	 */
	int valueFont() const;
	/** The default moves focus, changes values and calls activate/changed/back. */
	virtual bool input(MenuInput in);
	virtual void activate(Widget &w) {}
	virtual void changed(Widget &w) {}
	/** B / Escape. Return true to leave the screen. */
	virtual bool back() { return true; }
	/** A left click at canvas point p on no widget (scroll arrows). True if used. */
	virtual bool click(const Common::Point &p) { return false; }
	/** Called every frame (timers, toasts). */
	virtual void tick(uint32 now) {}
	/** Called when a dialog pushed above this screen closes with a result. */
	virtual void dialogResult(int tag, bool yes) {}
	/** A dialog drawn over the screen below it, which stays visible. */
	virtual bool isOverlay() const { return false; }
	virtual Backdrop backdrop() const { return kBackdropArt; }
	virtual void prompts(Common::Array<Prompt> &out) const;
	/** Text for the left end of the button hint bar (the main menu's name and version), or null. */
	virtual const char *cornerTag() const { return nullptr; }
	/** Every controller event, before the menu reads it. Return true to use it up. */
	virtual bool padRaw(const Common::Event &ev) { return false; }
	/** A key press before it becomes a menu input; true swallows it. */
	virtual bool keyRaw(int key, int mod) { return false; }

	Widget *focused();
	Widget *findWidget(int id);
	void setFocusId(int id);
	void relayout() { _needsLayout = true; }
	/**
	 * Lay the screen out again with the focus on widget id. A plain relayout
	 * keeps the focus where it was, which is wrong for a screen whose input
	 * moves the focus by rebuilding its list (scrolling save slots).
	 */
	void requestFocus(int id) { _focusRequest = id; _needsLayout = true; }
	/** Move focus spatially. Returns false if nothing lies that way. */
	bool moveFocus(MenuInput dir);
	/** Index of the widget at canvas point p, or -1. */
	int widgetAt(const Common::Point &p) const;

	TemplarMenuGump *_menu = nullptr;
	Common::Array<Widget> _widgets;
	int _focus = -1;
	bool _needsLayout = true;
	int _focusRequest = -1;
	int _canvasW = 0, _canvasH = 0;

protected:
	Widget &add(int id, Widget::Kind kind, const Common::Rect &r, const Common::String &label,
	            const Common::String &desc = Common::String());
	void focusFirst();
};

using Ultima::Ultima8::RunTimeClassType;

class TemplarMenuGump : public Ultima::Ultima8::ModalGump {
public:
	ENABLE_RUNTIME_CLASSTYPE()

	explicit TemplarMenuGump(MenuScreen *root);
	~TemplarMenuGump() override;

	void InitGump(Ultima::Ultima8::Gump *newparent, bool take_focus = true) override;
	void Close(bool no_del = false) override;
	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;
	void run() override;
	void RenderSurfaceChanged() override;

	bool OnKeyDown(int key, int mod) override;
	bool OnKeyUp(int key) override;
	bool OnTextInput(int unicode) override { return true; }
	Ultima::Ultima8::Gump *onMouseDown(int button, int32 mx, int32 my) override;
	void onMouseUp(int button, int32 mx, int32 my) override;
	Ultima::Ultima8::Gump *onMouseMotion(int32 mx, int32 my) override;
	void onMouseWheel(bool up);

	/** A controller event (button, stick, trigger). */
	void onPad(const Common::Event &ev);

	void push(MenuScreen *screen);
	/** Leave the top screen; closes the menu when it was the last. */
	void pop();
	/** Leave a dialog and report its answer to the screen below. */
	void popWithResult(int tag, bool yes);
	MenuScreen *top() const { return _stack.empty() ? nullptr : _stack.back(); }
	int depth() const { return _stack.size(); }

	InputDevice device() const { return _device; }
	void playSound(int which); // 0 move, 1 accept, 2 back, 3 error
	/** Keep the menu music running (the main menu plays its own track). */
	void setMenuMusic(bool on) { _menuMusic = on; }

	/** Canvas metrics for the current screen size. */
	const CanvasMetrics &canvas() const { return _canvas; }

	static TemplarMenuGump *open(MenuScreen *root);

private:
	void dispatch(MenuInput in);
	void setDevice(InputDevice d);
	void ensureCanvas();
	Common::Point toCanvas(int32 mx, int32 my) const;
	void paintBackdrop(Painter &p, Backdrop b, RenderSurface *screen);
	void paintPrompts(Painter &p);
	void stickToDirection(int axis, int16 pos);
	void logFocus();

	Common::Array<MenuScreen *> _stack;
	Common::Array<MenuScreen *> _graveyard; // popped screens, deleted next frame
	RenderSurface *_canvasSurf;
	CanvasMetrics _canvas;
	InputDevice _device;
	bool _cursorHidden;
	bool _menuMusic;
	int _pressedWidget;
	// Held direction for controller auto-repeat.
	MenuInput _held;
	uint32 _nextRepeat;
	int _stickX, _stickY; // -1, 0, 1 after deadzone
	Common::String _loggedFocus; // menu_log_focus: the last highlight logged
};

} // End of namespace UI
} // End of namespace Templar

#endif
