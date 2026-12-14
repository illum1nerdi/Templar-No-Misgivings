/* Templar: No Misgivings
 *
 * On-screen touch controls (see touch-controls.h).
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

#include "platform/touch-controls.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>

namespace Templar {

bool (*g_touchGameplayProbe)() = nullptr;
void (*g_touchLookProbe)(int &sizePercent, int &opacityPercent) = nullptr;

bool touchControlsWanted() {
#ifdef __ANDROID__
	return true;
#else
	const char *env = getenv("TEMPLAR_TOUCH");
	return env && !strcmp(env, "1");
#endif
}

// Trigger values the virtual pad reports for released and fully pressed.
static const Sint16 kTriggerUp = -32768;
static const Sint16 kTriggerDown = 32767;

TouchControls::TouchControls()
	: _window(nullptr), _padId(0), _pad(nullptr), _visible(false), _gameplay(false),
	  _outW(0), _outH(0), _unit(1), _opacity(1), _buttonCount(0), _stickR(1),
	  _leftIdleX(0), _leftIdleY(0), _rightIdleX(0), _rightIdleY(0) {
	memset(&_safe, 0, sizeof(_safe));
	memset(_buttonDown, 0, sizeof(_buttonDown));
	memset(_sentTarget, 0, sizeof(_sentTarget));

	// Default actions of the buttons (docs/controls.md). The labels name the
	// default action; rebinding in Options > Controls moves the action, not the label.
	static const Control kControls[] = {
		{ "FIRE",     kTrigger, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0, 0, 0 },
		{ "STAND",    kTrigger, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,  0, 0, 0 },
		{ "USE",      kButton,  SDL_GAMEPAD_BUTTON_SOUTH,       0, 0, 0 },
		{ "ROLL",     kButton,  SDL_GAMEPAD_BUTTON_EAST,        0, 0, 0 },
		{ "CROUCH",   kButton,  SDL_GAMEPAD_BUTTON_WEST,        0, 0, 0 },
		{ "SEARCH",   kButton,  SDL_GAMEPAD_BUTTON_NORTH,       0, 0, 0 },
		{ "WEAPON",   kButton,  SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 0, 0, 0 },
		{ "INV",      kButton,  SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,  0, 0, 0 },
		{ "USE INV",  kButton,  SDL_GAMEPAD_BUTTON_DPAD_UP,     0, 0, 0 },
		{ "MEDIKIT",  kButton,  SDL_GAMEPAD_BUTTON_DPAD_DOWN,   0, 0, 0 },
		{ "MENU",     kButton,  SDL_GAMEPAD_BUTTON_START,       0, 0, 0 },
		{ "LOADOUT",  kButton,  SDL_GAMEPAD_BUTTON_BACK,        0, 0, 0 },
	};
	_buttonCount = (int)(sizeof(kControls) / sizeof(kControls[0]));
	memcpy(_buttons, kControls, sizeof(kControls));
}

TouchControls::~TouchControls() {
	shutdown();
}

bool TouchControls::init(SDL_Window *window) {
	_window = window;
	// Touches become mouse clicks only where no control takes them, so SDL
	// mustn't turn every touch into a mouse click by itself.
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

	SDL_VirtualJoystickDesc desc;
	SDL_INIT_INTERFACE(&desc);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
	desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	desc.name = "Touch controls";
	_padId = SDL_AttachVirtualJoystick(&desc);
	if (!_padId)
		return false;
	_pad = SDL_OpenJoystick(_padId);
	if (!_pad) {
		SDL_DetachVirtualJoystick(_padId);
		_padId = 0;
		return false;
	}
	SDL_SetJoystickVirtualAxis(_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, kTriggerUp);
	SDL_SetJoystickVirtualAxis(_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, kTriggerUp);
	return true;
}

void TouchControls::shutdown() {
	if (_pad) {
		SDL_CloseJoystick(_pad);
		_pad = nullptr;
	}
	if (_padId) {
		SDL_DetachVirtualJoystick(_padId);
		_padId = 0;
	}
}

bool TouchControls::gameplay() const {
	return g_touchGameplayProbe && g_touchGameplayProbe();
}

bool TouchControls::realPadConnected() const {
	int count = 0;
	SDL_JoystickID *pads = SDL_GetGamepads(&count);
	bool found = false;
	for (int i = 0; pads && i < count; i++)
		found = found || pads[i] != _padId;
	SDL_free(pads);
	return found;
}

void TouchControls::layout() {
	int w = 0, h = 0;
	SDL_GetWindowSizeInPixels(_window, &w, &h);
	if (w <= 0 || h <= 0)
		return;
	_outW = w;
	_outH = h;

	// The safe area (display cutouts, rounded corners) is in window points.
	SDL_Rect safe = { 0, 0, w, h };
	if (SDL_GetWindowSafeArea(_window, &safe)) {
		float d = SDL_GetWindowPixelDensity(_window);
		if (d <= 0)
			d = 1;
		safe.x = (int)(safe.x * d);
		safe.y = (int)(safe.y * d);
		safe.w = (int)(safe.w * d);
		safe.h = (int)(safe.h * d);
	}
	if (safe.w <= 0 || safe.h <= 0)
		safe = SDL_Rect{ 0, 0, w, h };
	_safe = safe;

	int sizePct = 100, opacityPct = 100;
	if (g_touchLookProbe)
		g_touchLookProbe(sizePct, opacityPct);
	sizePct = SDL_clamp(sizePct, 60, 160);
	_opacity = SDL_clamp(opacityPct, 20, 100) / 100.0f;
	// Bigger controls stay inside the safe area: everything is laid out from
	// its edges, and at 160% the clusters still don't meet on a 16:9 screen.
	const float u = SDL_min(safe.w, safe.h) / 10.0f * sizePct / 100.0f;
	_unit = u;
	_stickR = 1.3f * u;
	const float right = (float)(safe.x + safe.w), bottom = (float)(safe.y + safe.h);
	const float left = (float)safe.x, top = (float)safe.y;

	_leftIdleX = left + 2.2f * u;
	_leftIdleY = bottom - 2.2f * u;
	_rightIdleX = SDL_max(right - 8.2f * u, safe.x + safe.w * 0.55f + 1.5f * u);
	_rightIdleY = bottom - 3.6f * u;

	// Face buttons in a diamond in the bottom right corner, FIRE beside them.
	const float dx = right - 2.2f * u, dy = bottom - 2.3f * u, o = 1.05f * u, br = 0.6f * u;
	for (int i = 0; i < _buttonCount; i++) {
		Control &c = _buttons[i];
		switch (c.target + (c.kind == kTrigger ? 1000 : 0)) {
		case 1000 + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: c.x = right - 5.0f * u; c.y = bottom - 1.4f * u; c.r = 1.1f * u; break;
		case 1000 + SDL_GAMEPAD_AXIS_LEFT_TRIGGER:  c.x = right - 7.0f * u; c.y = bottom - 0.9f * u; c.r = 0.6f * u; break;
		case SDL_GAMEPAD_BUTTON_SOUTH: c.x = dx;     c.y = dy + o; c.r = br; break;
		case SDL_GAMEPAD_BUTTON_EAST:  c.x = dx + o; c.y = dy;     c.r = br; break;
		case SDL_GAMEPAD_BUTTON_WEST:  c.x = dx - o; c.y = dy;     c.r = br; break;
		case SDL_GAMEPAD_BUTTON_NORTH: c.x = dx;     c.y = dy - o; c.r = br; break;
		case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: c.x = right - 1.1f * u; c.y = bottom - 4.9f * u; c.r = 0.55f * u; break;
		case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  c.x = right - 2.4f * u; c.y = bottom - 4.9f * u; c.r = 0.55f * u; break;
		case SDL_GAMEPAD_BUTTON_DPAD_UP:   c.x = left + 0.9f * u;  c.y = top + 0.9f * u; c.r = 0.62f * u; break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN: c.x = left + 2.4f * u;  c.y = top + 0.9f * u; c.r = 0.62f * u; break;
		// MENU (Start) in the corner, LOADOUT (Back / Select) beside it.
		case SDL_GAMEPAD_BUTTON_START:     c.x = right - 0.8f * u; c.y = top + 0.8f * u; c.r = 0.55f * u; break;
		case SDL_GAMEPAD_BUTTON_BACK:      c.x = right - 2.2f * u; c.y = top + 0.8f * u; c.r = 0.62f * u; break;
		default: break;
		}
	}
}

TouchControls::Finger *TouchControls::finger(SDL_FingerID id) {
	for (Finger &f : _fingers)
		if (f.control != kNone && f.id == id)
			return &f;
	return nullptr;
}

void TouchControls::press(int control, bool down) {
	if (control < 0 || control >= _buttonCount || !_pad)
		return;
	int &count = _buttonDown[control];
	const bool wasDown = count > 0;
	count = SDL_max(0, count + (down ? 1 : -1));
	const bool isDown = count > 0;
	if (wasDown == isDown)
		return;
	const Control &c = _buttons[control];
	if (c.kind == kTrigger) {
		SDL_SetJoystickVirtualAxis(_pad, c.target, isDown ? kTriggerDown : kTriggerUp);
		return;
	}
	if (isDown) {
		// MENU is Start (game menu) while playing; in the menus it goes back
		// a screen, like the controller's Back / B.
		_sentTarget[control] = c.target == SDL_GAMEPAD_BUTTON_START && !_gameplay ? SDL_GAMEPAD_BUTTON_BACK : c.target;
	}
	SDL_SetJoystickVirtualButton(_pad, _sentTarget[control], isDown);
}

void TouchControls::updateStick(const Finger &f) {
	if (!_pad)
		return;
	float vx = (f.x - f.baseX) / _stickR, vy = (f.y - f.baseY) / _stickR;
	const float len = sqrtf(vx * vx + vy * vy);
	if (len > 1.0f) {
		vx /= len;
		vy /= len;
	}
	const int ax = f.control == kLeftStick ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_RIGHTX;
	SDL_SetJoystickVirtualAxis(_pad, ax, (Sint16)(vx * 32767));
	SDL_SetJoystickVirtualAxis(_pad, ax + 1, (Sint16)(vy * 32767));
}

void TouchControls::releaseStick(int which) {
	if (!_pad)
		return;
	const int ax = which == kLeftStick ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_RIGHTX;
	SDL_SetJoystickVirtualAxis(_pad, ax, 0);
	SDL_SetJoystickVirtualAxis(_pad, ax + 1, 0);
}

void TouchControls::pushMouse(Uint32 type, float px, float py) {
	// Output pixels to window coordinates, which is what mouse events carry.
	float d = SDL_GetWindowPixelDensity(_window);
	if (d <= 0)
		d = 1;
	SDL_Event e;
	SDL_zero(e);
	e.type = type;
	if (type == SDL_EVENT_MOUSE_MOTION) {
		e.motion.windowID = SDL_GetWindowID(_window);
		e.motion.which = SDL_TOUCH_MOUSEID;
		e.motion.x = px / d;
		e.motion.y = py / d;
	} else {
		e.button.windowID = SDL_GetWindowID(_window);
		e.button.which = SDL_TOUCH_MOUSEID;
		e.button.button = SDL_BUTTON_LEFT;
		e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
		e.button.clicks = 1;
		e.button.x = px / d;
		e.button.y = py / d;
	}
	SDL_PushEvent(&e);
}

bool TouchControls::handleEvent(const SDL_Event &ev) {
	switch (ev.type) {
	case SDL_EVENT_GAMEPAD_ADDED:
		if (ev.gdevice.which != _padId)
			_visible = false;
		return false;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		// A real keyboard or controller: hide the controls until the next touch.
		if ((ev.type == SDL_EVENT_KEY_DOWN && ev.key.key != SDLK_AC_BACK) ||
		    (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && ev.gbutton.which != _padId))
			_visible = false;
		return false;
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		break;
	default:
		return false;
	}

	layout();
	const float px = ev.tfinger.x * _outW, py = ev.tfinger.y * _outH;

	if (ev.type == SDL_EVENT_FINGER_DOWN) {
		// With a controller connected the on-screen controls stay hidden and
		// every touch is a mouse click.
		const bool controller = realPadConnected();
		_visible = !controller;
		_gameplay = !controller && gameplay();
		Finger *f = nullptr;
		for (Finger &slot : _fingers)
			if (slot.control == kNone) {
				f = &slot;
				break;
			}
		if (!f)
			return true;
		f->id = ev.tfinger.fingerID;
		f->baseX = f->x = px;
		f->baseY = f->y = py;
		f->control = kMouse;

		// Buttons first (MENU is always there; the rest only while playing).
		for (int i = 0; _visible && i < _buttonCount; i++) {
			const Control &c = _buttons[i];
			if (!_gameplay && c.target != SDL_GAMEPAD_BUTTON_START)
				continue;
			const float hit = c.r * 1.15f;
			if ((px - c.x) * (px - c.x) + (py - c.y) * (py - c.y) <= hit * hit) {
				f->control = i;
				press(i, true);
				return true;
			}
		}
		if (_gameplay) {
			const float sx = (float)_safe.x, sw = (float)_safe.w, sy = (float)_safe.y, sh = (float)_safe.h;
			if (px < sx + sw * 0.4f && py > sy + sh * 0.3f)
				f->control = kLeftStick;
			else if (px > sx + sw * 0.55f && py > sy + sh * 0.25f)
				f->control = kRightStick;
		}
		if (f->control == kMouse) {
			pushMouse(SDL_EVENT_MOUSE_MOTION, px, py);
			pushMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, px, py);
		} else {
			updateStick(*f);
		}
		return true;
	}

	Finger *f = finger(ev.tfinger.fingerID);
	if (!f)
		return true;
	f->x = px;
	f->y = py;
	const bool up = ev.type != SDL_EVENT_FINGER_MOTION;
	if (f->control == kMouse) {
		pushMouse(SDL_EVENT_MOUSE_MOTION, px, py);
		if (up)
			pushMouse(SDL_EVENT_MOUSE_BUTTON_UP, px, py);
	} else if (f->control == kLeftStick || f->control == kRightStick) {
		if (up)
			releaseStick(f->control);
		else
			updateStick(*f);
	} else if (up) {
		press(f->control, false);
	}
	if (up)
		f->control = kNone;
	return true;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

static void fillCircle(SDL_Renderer *r, float cx, float cy, float rad, SDL_FColor col) {
	const int n = 32;
	SDL_Vertex v[n + 1];
	int idx[n * 3];
	v[0].position = SDL_FPoint{ cx, cy };
	v[0].color = col;
	v[0].tex_coord = SDL_FPoint{ 0, 0 };
	for (int i = 0; i < n; i++) {
		const float a = (float)i * 2.0f * SDL_PI_F / n;
		v[i + 1].position = SDL_FPoint{ cx + cosf(a) * rad, cy + sinf(a) * rad };
		v[i + 1].color = col;
		v[i + 1].tex_coord = SDL_FPoint{ 0, 0 };
		idx[i * 3] = 0;
		idx[i * 3 + 1] = i + 1;
		idx[i * 3 + 2] = (i + 1) % n + 1;
	}
	SDL_RenderGeometry(r, nullptr, v, n + 1, idx, n * 3);
}

static void ring(SDL_Renderer *r, float cx, float cy, float rad, float width, SDL_FColor col) {
	const int n = 48;
	SDL_Vertex v[n * 2];
	int idx[n * 6];
	for (int i = 0; i < n; i++) {
		const float a = (float)i * 2.0f * SDL_PI_F / n;
		v[i * 2].position = SDL_FPoint{ cx + cosf(a) * rad, cy + sinf(a) * rad };
		v[i * 2 + 1].position = SDL_FPoint{ cx + cosf(a) * (rad - width), cy + sinf(a) * (rad - width) };
		for (int k = 0; k < 2; k++) {
			v[i * 2 + k].color = col;
			v[i * 2 + k].tex_coord = SDL_FPoint{ 0, 0 };
		}
		const int j = (i + 1) % n;
		int *t = idx + i * 6;
		t[0] = i * 2; t[1] = i * 2 + 1; t[2] = j * 2;
		t[3] = j * 2; t[4] = i * 2 + 1; t[5] = j * 2 + 1;
	}
	SDL_RenderGeometry(r, nullptr, v, n * 2, idx, n * 6);
}

static void label(SDL_Renderer *r, float cx, float cy, float maxW, int maxScale, const char *text, Uint8 alpha) {
	// SDL's built-in 8x8 font, scaled by whole numbers so its pixels stay square.
	const int len = (int)strlen(text);
	int scale = (int)(maxW / (len * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE));
	scale = SDL_clamp(scale, 1, maxScale);
	float sx, sy;
	SDL_GetRenderScale(r, &sx, &sy);
	SDL_SetRenderScale(r, (float)scale, (float)scale);
	const float w = (float)(len * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * scale);
	const float h = (float)(SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * scale);
	const float x = floorf((cx - w / 2) / scale), y = floorf((cy - h / 2) / scale);
	SDL_SetRenderDrawColor(r, 0, 0, 0, alpha);
	SDL_RenderDebugText(r, x + 1, y + 1, text);
	SDL_SetRenderDrawColor(r, 120, 255, 120, alpha); // phosphor green, as the menus
	SDL_RenderDebugText(r, x, y, text);
	SDL_SetRenderScale(r, sx, sy);
}

void TouchControls::draw(SDL_Renderer *renderer) {
	if (!_visible || !_pad)
		return;
	if (realPadConnected()) {
		_visible = false;
		return;
	}
	layout();
	// Only between touches: a menu opening mid-touch keeps the controls until the finger lifts.
	bool anyDown = false;
	for (const Finger &f : _fingers)
		anyDown = anyDown || f.control != kNone;
	if (!anyDown)
		_gameplay = gameplay();

	SDL_BlendMode prev;
	SDL_GetRenderDrawBlendMode(renderer, &prev);
	SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

	const float o = _opacity;
	const SDL_FColor fill = { 0.05f, 0.05f, 0.05f, 0.35f * o };
	const SDL_FColor fillDown = { 0.45f, 0.08f, 0.08f, 0.55f * o };
	const SDL_FColor edge = { 0.47f, 1.0f, 0.47f, 0.45f * o };
	const float line = SDL_max(2.0f, _unit * 0.04f);
	const int labelScale = SDL_max(1, (int)(_unit / 54.0f + 0.5f));

	for (int i = 0; i < _buttonCount; i++) {
		const Control &c = _buttons[i];
		if (!_gameplay && c.target != SDL_GAMEPAD_BUTTON_START)
			continue;
		fillCircle(renderer, c.x, c.y, c.r, _buttonDown[i] ? fillDown : fill);
		ring(renderer, c.x, c.y, c.r, line, edge);
		label(renderer, c.x, c.y, c.r * 1.8f, labelScale, c.label, (Uint8)(200 * o));
	}

	if (_gameplay) {
		// Sticks: drawn where the finger put them, or faint at their resting places.
		for (int which = kLeftStick; which >= kRightStick; which--) {
			const Finger *held = nullptr;
			for (const Finger &f : _fingers)
				if (f.control == which)
					held = &f;
			float bx = which == kLeftStick ? _leftIdleX : _rightIdleX;
			float by = which == kLeftStick ? _leftIdleY : _rightIdleY;
			float kx = bx, ky = by;
			if (held) {
				bx = held->baseX;
				by = held->baseY;
				float vx = held->x - bx, vy = held->y - by;
				const float len = sqrtf(vx * vx + vy * vy);
				if (len > _stickR) {
					vx *= _stickR / len;
					vy *= _stickR / len;
				}
				kx = bx + vx;
				ky = by + vy;
			}
			const SDL_FColor base = { 0.05f, 0.05f, 0.05f, (held ? 0.35f : 0.18f) * o };
			const SDL_FColor baseEdge = { 0.47f, 1.0f, 0.47f, (held ? 0.45f : 0.22f) * o };
			fillCircle(renderer, bx, by, _stickR, base);
			ring(renderer, bx, by, _stickR, line, baseEdge);
			fillCircle(renderer, kx, ky, _stickR * 0.42f, held ? fillDown : fill);
			ring(renderer, kx, ky, _stickR * 0.42f, line, baseEdge);
			if (!held)
				label(renderer, bx, by, _stickR * 1.2f, labelScale, which == kLeftStick ? "MOVE" : "AIM", (Uint8)(110 * o));
		}
	}

	SDL_SetRenderDrawBlendMode(renderer, prev);
}

} // End of namespace Templar
