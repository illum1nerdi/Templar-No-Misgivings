/* Templar: No Misgivings
 *
 * On-screen touch controls: virtual twin sticks and buttons that drive a
 * virtual SDL gamepad, so the game, its menus and the controller rebinding
 * see touch exactly as they see a real controller. Touches that miss the
 * controls become mouse clicks (menus, dialogs, inventory).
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

#ifndef TEMPLAR_PLATFORM_TOUCH_CONTROLS_H
#define TEMPLAR_PLATFORM_TOUCH_CONTROLS_H

#include <SDL3/SDL.h>

namespace Templar {

/** True while the Silencer is under the player's control (no menu or dialog open). */
extern bool (*g_touchGameplayProbe)();

/** The player's look for the controls (Options > Controls): size and opacity in
 *  percent (size 60-160, opacity 20-100; 100 = the default layout). */
extern void (*g_touchLookProbe)(int &sizePercent, int &opacityPercent);

/** Whether touch controls are used on this platform (Android, or TEMPLAR_TOUCH=1). */
bool touchControlsWanted();

class TouchControls {
public:
	TouchControls();
	~TouchControls();

	/** Attach the virtual gamepad. Call after SDL_Init(SDL_INIT_GAMEPAD). */
	bool init(SDL_Window *window);
	void shutdown();

	/**
	 * Look at an SDL event. Finger events are taken (returns true): touches on a
	 * control move the virtual gamepad, other touches are pushed back as mouse
	 * events. Keyboard and real controller input hides the controls.
	 */
	bool handleEvent(const SDL_Event &ev);
	/** Draw the controls over the frame (output pixels). */
	void draw(SDL_Renderer *renderer);

	SDL_JoystickID virtualPadID() const { return _padId; }

private:
	enum Kind { kStick, kButton, kTrigger };
	struct Control {
		const char *label;
		Kind kind;
		int target;       // SDL_GamepadButton, or SDL_GamepadAxis for kTrigger
		float x, y, r;    // centre and radius in output pixels (laid out each frame)
	};
	struct Finger {
		SDL_FingerID id = 0;
		int control = -1; // index into _buttons, kLeftStick, kRightStick or kMouse
		float baseX = 0, baseY = 0;
		float x = 0, y = 0;
	};
	enum { kLeftStick = -2, kRightStick = -3, kMouse = -4, kNone = -1 };
	enum { kMaxFingers = 10 };

	void layout();
	bool gameplay() const;
	/** A controller other than the touch controls' own is connected. */
	bool realPadConnected() const;
	Finger *finger(SDL_FingerID id);
	void press(int control, bool down);
	void updateStick(const Finger &f);
	void releaseStick(int which);
	void pushMouse(Uint32 type, float px, float py);

	SDL_Window *_window;
	SDL_JoystickID _padId;
	SDL_Joystick *_pad;
	bool _visible;
	bool _gameplay;
	int _outW, _outH;
	float _unit;
	float _opacity;   // 0.2-1, from g_touchLookProbe
	SDL_Rect _safe;
	Control _buttons[16];
	int _buttonCount;
	int _buttonDown[16];
	int _sentTarget[16]; // the button a press sent, so its release matches
	Finger _fingers[kMaxFingers];
	float _stickR;
	float _leftIdleX, _leftIdleY, _rightIdleX, _rightIdleY;
};

} // End of namespace Templar

#endif
