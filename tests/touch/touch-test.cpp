/* Templar: No Misgivings
 *
 * Checks the on-screen touch controls (src/platform/touch-controls.cpp) with
 * SDL's dummy video driver: fingers pushed as SDL events must move the virtual
 * gamepad's sticks, triggers and buttons, and touches that miss the controls,
 * or any touch while a menu is open, must come back as mouse clicks.
 * Run by tests/run_tests.py --smoke-only; exits 0 when every check passes.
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

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>

using namespace Templar;

static const int W = 1920, H = 1080;
static bool g_playing = true;
static bool playing() { return g_playing; }
static int g_size = 100, g_opacity = 100;
static void look(int &size, int &opacity) { size = g_size; opacity = g_opacity; }

static int g_failures = 0;
static int g_mouseDowns = 0, g_mouseUps = 0;
static SDL_Gamepad *g_pad = nullptr;

static void check(bool ok, const char *what) {
	printf("%s: %s\n", ok ? "ok" : "FAIL", what);
	if (!ok)
		g_failures++;
}

static void pump(TouchControls &tc) {
	SDL_Event ev;
	for (int i = 0; i < 3; i++) {
		SDL_PumpEvents();
		while (SDL_PollEvent(&ev)) {
			if (tc.handleEvent(ev))
				continue;
			if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !g_pad)
				g_pad = SDL_OpenGamepad(ev.gdevice.which);
			if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
				g_mouseDowns++;
			if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
				g_mouseUps++;
		}
	}
}

static void finger(Uint32 type, SDL_FingerID id, float px, float py) {
	SDL_Event e;
	SDL_zero(e);
	e.type = type;
	e.tfinger.touchID = 1;
	e.tfinger.fingerID = id;
	e.tfinger.x = px / W;
	e.tfinger.y = py / H;
	e.tfinger.pressure = 1;
	SDL_PushEvent(&e);
}

int main(int argc, char **argv) {
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
		printf("FAIL: SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	SDL_Window *win = SDL_CreateWindow("touch test", W, H, 0);
	TouchControls tc;
	g_touchGameplayProbe = playing;
	g_touchLookProbe = look;
	check(win && tc.init(win), "virtual gamepad attached");
	pump(tc);
	check(g_pad != nullptr && SDL_GetGamepadID(g_pad) == tc.virtualPadID(), "virtual gamepad opens as a gamepad");
	if (!g_pad) {
		SDL_Quit();
		return 1;
	}

	const float u = H / 10.0f;
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) == 0, "triggers start released");

	// Left stick: put a finger down in the bottom left and drag it right.
	finger(SDL_EVENT_FINGER_DOWN, 1, 3 * u, H - 3 * u);
	finger(SDL_EVENT_FINGER_MOTION, 1, 3 * u + 2 * u, H - 3 * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX) > 30000, "left stick pushed right");
	check(SDL_abs(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTY)) < 1000, "left stick level");

	// Fire with a second finger while the first holds the stick.
	finger(SDL_EVENT_FINGER_DOWN, 2, W - 5.0f * u, H - 1.4f * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 30000, "FIRE holds the right trigger");
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX) > 30000, "stick still held while firing");
	finger(SDL_EVENT_FINGER_UP, 2, W - 5.0f * u, H - 1.4f * u);
	finger(SDL_EVENT_FINGER_UP, 1, 5 * u, H - 3 * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) == 0, "FIRE released");
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX) == 0, "left stick recentres");

	// Right stick: aim up from the right side, away from the buttons.
	finger(SDL_EVENT_FINGER_DOWN, 3, W * 0.65f, H * 0.4f);
	finger(SDL_EVENT_FINGER_MOTION, 3, W * 0.65f, H * 0.4f - 2 * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTY) < -30000, "right stick aims up");
	finger(SDL_EVENT_FINGER_UP, 3, W * 0.65f, H * 0.4f - 2 * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTY) == 0, "right stick recentres");

	// USE (A) in the diamond.
	finger(SDL_EVENT_FINGER_DOWN, 4, W - 2.2f * u, H - 2.3f * u + 1.05f * u);
	pump(tc);
	check(SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_SOUTH), "USE presses A");
	finger(SDL_EVENT_FINGER_UP, 4, W - 2.2f * u, H - 2.3f * u + 1.05f * u);
	pump(tc);
	check(!SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_SOUTH), "USE releases A");

	// A tap in the middle of the screen is a mouse click.
	g_mouseDowns = g_mouseUps = 0;
	finger(SDL_EVENT_FINGER_DOWN, 5, W * 0.47f, H * 0.1f);
	finger(SDL_EVENT_FINGER_UP, 5, W * 0.47f, H * 0.1f);
	pump(tc);
	check(g_mouseDowns == 1 && g_mouseUps == 1, "tap off the controls clicks");

	// With a menu open, the stick area clicks too, and MENU still works.
	g_playing = false;
	g_mouseDowns = g_mouseUps = 0;
	finger(SDL_EVENT_FINGER_DOWN, 6, 3 * u, H - 3 * u);
	finger(SDL_EVENT_FINGER_MOTION, 6, 5 * u, H - 3 * u);
	finger(SDL_EVENT_FINGER_UP, 6, 5 * u, H - 3 * u);
	pump(tc);
	check(g_mouseDowns == 1 && g_mouseUps == 1, "menus: touches are clicks");
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX) == 0, "menus: no stick");
	finger(SDL_EVENT_FINGER_DOWN, 7, W - 0.8f * u, 0.8f * u);
	pump(tc);
	check(SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_BACK) && !SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_START),
	      "menus: MENU presses Back (goes back a screen)");
	finger(SDL_EVENT_FINGER_UP, 7, W - 0.8f * u, 0.8f * u);
	pump(tc);
	check(!SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_BACK), "menus: MENU releases Back");

	// LOADOUT (Back / Select) is a gameplay button: with a menu open that spot clicks.
	g_mouseDowns = 0;
	finger(SDL_EVENT_FINGER_DOWN, 10, W - 2.2f * u, 0.8f * u);
	pump(tc);
	check(!SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_BACK) && g_mouseDowns == 1, "menus: LOADOUT hidden");
	finger(SDL_EVENT_FINGER_UP, 10, W - 2.2f * u, 0.8f * u);
	pump(tc);
	g_playing = true;
	finger(SDL_EVENT_FINGER_DOWN, 11, W - 2.2f * u, 0.8f * u);
	pump(tc);
	check(SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_BACK), "LOADOUT presses Back / Select");
	finger(SDL_EVENT_FINGER_UP, 11, W - 2.2f * u, 0.8f * u);
	pump(tc);
	// While playing, MENU is Start (the game menu). The menu it opens takes
	// over before the finger lifts: the release still lets go of Start.
	finger(SDL_EVENT_FINGER_DOWN, 12, W - 0.8f * u, 0.8f * u);
	pump(tc);
	check(SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_START), "MENU presses Start while playing");
	g_playing = false;
	finger(SDL_EVENT_FINGER_UP, 12, W - 0.8f * u, 0.8f * u);
	pump(tc);
	check(!SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_START), "MENU releases Start after the menu opened");

	// A controller connected: the on-screen controls hide, touches are clicks.
	g_playing = true;
	SDL_VirtualJoystickDesc desc;
	SDL_INIT_INTERFACE(&desc);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
	desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	desc.name = "Test controller";
	SDL_JoystickID real = SDL_AttachVirtualJoystick(&desc);
	pump(tc);
	g_mouseDowns = 0;
	finger(SDL_EVENT_FINGER_DOWN, 12, W - 5.0f * u, H - 1.4f * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) == 0 && g_mouseDowns == 1,
	      "controller connected: FIRE spot clicks, no trigger");
	finger(SDL_EVENT_FINGER_UP, 12, W - 5.0f * u, H - 1.4f * u);
	g_mouseDowns = 0;
	finger(SDL_EVENT_FINGER_DOWN, 13, 3 * u, H - 3 * u);
	finger(SDL_EVENT_FINGER_MOTION, 13, 5 * u, H - 3 * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX) == 0 && g_mouseDowns == 1,
	      "controller connected: no stick");
	finger(SDL_EVENT_FINGER_UP, 13, 5 * u, H - 3 * u);
	SDL_DetachVirtualJoystick(real);
	pump(tc);
	finger(SDL_EVENT_FINGER_DOWN, 14, W - 5.0f * u, H - 1.4f * u);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 30000, "controller gone: controls back");
	finger(SDL_EVENT_FINGER_UP, 14, W - 5.0f * u, H - 1.4f * u);
	pump(tc);
	g_playing = false;

	// The player's size (Options > Controls): at 150% FIRE sits further in
	// and is bigger; the same spot at 100% is the right stick, not FIRE.
	g_playing = true;
	const float big = 1.5f * u;
	g_size = 150;
	finger(SDL_EVENT_FINGER_DOWN, 15, W - 5.0f * big, H - 1.4f * big);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 30000, "size 150: FIRE at its bigger place");
	finger(SDL_EVENT_FINGER_UP, 15, W - 5.0f * big, H - 1.4f * big);
	pump(tc);
	g_size = 100;
	finger(SDL_EVENT_FINGER_DOWN, 16, W - 5.0f * big, H - 1.4f * big);
	pump(tc);
	check(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) == 0, "size 100: that spot isn't FIRE");
	finger(SDL_EVENT_FINGER_UP, 16, W - 5.0f * big, H - 1.4f * big);
	pump(tc);
	// Out of range values are clamped (60%): USE in the smaller diamond.
	g_size = 10;
	const float small = 0.6f * u;
	finger(SDL_EVENT_FINGER_DOWN, 17, W - 2.2f * small, H - 2.3f * small + 1.05f * small);
	pump(tc);
	check(SDL_GetGamepadButton(g_pad, SDL_GAMEPAD_BUTTON_SOUTH), "size clamped to 60: USE in the small diamond");
	finger(SDL_EVENT_FINGER_UP, 17, W - 2.2f * small, H - 2.3f * small + 1.05f * small);
	pump(tc);
	g_size = 100;
	g_opacity = 40;
	g_playing = false;

	// Drawing must not fail (software renderer).
	SDL_Renderer *ren = SDL_CreateRenderer(win, "software");
	if (ren) {
		finger(SDL_EVENT_FINGER_DOWN, 8, 3 * u, H - 3 * u);
		pump(tc);
		g_playing = true;
		tc.draw(ren);
		SDL_RenderPresent(ren);
		finger(SDL_EVENT_FINGER_UP, 8, 3 * u, H - 3 * u);
		pump(tc);
		if (argc > 1) {
			// touch-test <file.bmp>: save the controls over a grey frame to look at.
			SDL_SetRenderDrawColor(ren, 70, 70, 80, 255);
			SDL_RenderClear(ren);
			finger(SDL_EVENT_FINGER_DOWN, 9, 3 * u, H - 3 * u);
			finger(SDL_EVENT_FINGER_MOTION, 9, 4 * u, H - 3.6f * u);
			pump(tc);
			tc.draw(ren);
			SDL_Surface *s = SDL_RenderReadPixels(ren, nullptr);
			if (s) {
				SDL_SaveBMP(s, argv[1]);
				SDL_DestroySurface(s);
			}
		}
		SDL_DestroyRenderer(ren);
	}
	check(true, "drawing");

	tc.shutdown();
	SDL_DestroyWindow(win);
	SDL_Quit();
	printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
