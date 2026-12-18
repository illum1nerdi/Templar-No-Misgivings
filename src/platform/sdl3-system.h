/* Templar: No Misgivings
 *
 * SDL3 platform layer: implements ScummVM's OSystem interface on SDL3.
 * Written for Templar; it replaces ScummVM's SDL2 backend.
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

#ifndef TEMPLAR_PLATFORM_SDL3_SYSTEM_H
#define TEMPLAR_PLATFORM_SDL3_SYSTEM_H

#include "backends/base-backend.h"
#include "common/events.h"
#include "common/queue.h"
#include "graphics/paletteman.h"
#include "graphics/surface.h"

#include "platform/launch-options.h"
#include "platform/screen-filter.h"
#include "platform/bfi.h"
#include "platform/zoom-math.h"
#include "platform/zoom.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
struct SDL_AudioStream;
struct SDL_FRect;
union SDL_Event;

namespace Audio {
class MixerImpl;
}

namespace Templar {

class InputScript;

class OSystem_SDL3 final : public BaseBackend, public Common::EventSource, public PaletteManager {
public:
	// Whether the mouse pointer is drawn now (the game wants one and the mouse
	// was used in the last 5 seconds).
	bool cursorShown();
	explicit OSystem_SDL3(const LaunchOptions &options);
	~OSystem_SDL3() override;

	void initBackend() override;

	// Features
	bool hasFeature(Feature f) override;
	void setFeatureState(Feature f, bool enable) override;
	bool getFeatureState(Feature f) override;

	// Graphics
	Graphics::PixelFormat getScreenFormat() const override { return _screenFormat; }
	Common::List<Graphics::PixelFormat> getSupportedFormats() const override;
	void initSize(uint width, uint height, const Graphics::PixelFormat *format = nullptr) override;
	int getScreenChangeID() const override { return _screenChangeID; }
	void beginGFXTransaction() override {}
	TransactionError endGFXTransaction() override;
	int16 getHeight() override { return (int16)_screen.h; }
	int16 getWidth() override { return (int16)_screen.w; }
	PaletteManager *getPaletteManager() override { return this; }
	void copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) override;
	Graphics::Surface *lockScreen() override { return &_screen; }
	void unlockScreen() override {}
	void updateScreen() override;
	void setShakePos(int shakeXOffset, int shakeYOffset) override;
	void saveScreenshot() override;
	float getHiDPIScreenFactor() const override;

	// PaletteManager
	void setPalette(const byte *colors, uint start, uint num) override;
	void grabPalette(byte *colors, uint start, uint num) const override;

	// Overlay (kept minimal: Templar has no ScummVM GUI)
	void showOverlay(bool inGUI = true) override { _overlayVisible = true; }
	void hideOverlay() override { _overlayVisible = false; }
	bool isOverlayVisible() const override { return _overlayVisible; }
	Graphics::PixelFormat getOverlayFormat() const override;
	void clearOverlay() override;
	void grabOverlay(Graphics::Surface &surface) override;
	void copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) override;
	int16 getOverlayHeight() const override { return (int16)_overlay.h; }
	int16 getOverlayWidth() const override { return (int16)_overlay.w; }

	// Mouse
	bool showMouse(bool visible) override;
	void setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor,
	                    const Graphics::PixelFormat *format, const byte *mask, frac_t scaleX, frac_t scaleY) override;
	void setCursorPalette(const byte *colors, uint start, uint num) override;
	bool lockMouse(bool lock) override;
	void warpMouse(int x, int y) override;
	uint32 getDoubleClickTime() const override { return 400; }

	// Events
	bool pollEvent(Common::Event &event) override;
	Common::HardwareInputSet *getHardwareInputSet() override;

	// Time
	uint32 getMillis(bool skipRecord = false) override;
	void delayMillis(uint msecs) override;
	void getTimeAndDate(TimeDate &td, bool skipRecord = false) const override;

	Common::MutexInternal *createMutex() override;
	Audio::Mixer *getMixer() override;

	void quit() override;
	void setWindowCaption(const Common::U32String &caption) override;
	void displayMessageOnOSD(const Common::U32String &msg) override;

	Common::Path getDefaultConfigFileName() override;
	Common::Path getDefaultLogFileName() override;
	void logMessage(LogMessageType::Type type, const char *message) override;
	void messageBox(LogMessageType::Type type, const char *message) override;
	void addSysArchivesToSearchSet(Common::SearchSet &s, int priority) override;

	bool hasTextInClipboard() override;
	Common::U32String getTextFromClipboard() override;
	bool setTextInClipboard(const Common::U32String &text) override;
	bool openUrl(const Common::String &url) override;

	/** Frames presented so far (used by the input script player). */
	uint32 getFrameCount() const { return _frameCount; }
	void setHudImage(int slot, const uint32 *pixels, int w, int h, int pitch, int gameX, int gameY);
	/** Write the current game screen to a PNG/BMP file. */
	bool writeScreenshot(const Common::Path &path);
	const LaunchOptions &getOptions() const { return _options; }

	// Zoom (see platform/zoom.h): the engine draws at the output size divided
	// by the zoom, and present() scales it back up with square pixels.
	void setZoomSetting(int quarters);
	/** Full screen aspect ratio (platform/aspect.h index); bars over the rest of the display. */
	void setAspectRatio(int index);
	int getAspectRatio() const { return _aspect; }
	int confAspectRatio() const;
	void setMenuOpen(bool open);
	int getZoomSetting() const { return _zoomSetting; }
	void setScreenFilter(int filter);
	int getScreenFilter() const { return _screenFilter; }
	/** The filter drawn: Scanlines and CRT fall back to Clean on 480p-class outputs. */
	int activeScreenFilter() const {
		return _screenFilter >= kFilterScanlines && !screenLinesAllowed(_outH) ? (int)kFilterClean : _screenFilter;
	}
	int getZoomScale16() const { return _zoomScale16; }
	/** Screen pixels per game pixel. */
	float zoomFactor() const { return (float)_zoomScale16 / kScaleOne; }
	/** The original's size on this output (sixteenths): 1x zoom, the HUD's 1x. */
	int getOriginalScale16() const { return originalScale16(_safe.h); }
	int getMaxZoomSetting() const { return maxZoomQuarters(_safe.w, _safe.h); }
	int getMinZoomSetting() const { return minZoomQuarters(_safe.w, _safe.h); }
	void getGameViewSize(int &w, int &h) const { w = _wantW; h = _wantH; }
	void getOutputSize(int &w, int &h) const { w = _outW; h = _outH; }
	void setWindowResolution(int w, int h);
	/** The display's own size in pixels (the largest window it shows); 0, 0 if not known. */
	void getDisplaySize(int &w, int &h) const;
	/** The display's scale (1.0 = 96 dpi), or --display-scale. */
	float getDisplayScale() const;

	// Black frame insertion (platform/bfi.h)
	/** Read the bfi settings and the display's refresh rate again. */
	void refreshBfi();
	bool bfiActive() const { return _bfiActive; }
	/** BFI is drawing black frames now: active, and the game is being played (not a menu). */
	bool bfiRunning() const { return _bfiActive && _bfiGameplay; }
	/** The engine says whether the game is being played (no menu, map, wheel or movie up). */
	void setBfiGameplay(bool gameplay);
	bool bfiStartsStrobe() const { return _bfiPacer.startsStrobe(); }
	/** Present the next refresh without a new picture: the held frame or black. */
	void presentHeld();
	const BfiPlan &bfiPlanNow() const { return _bfiPlan; }
	/** Full screen refresh rates offered at the desktop resolution (stand-ins from --refresh-rates). */
	void getFullscreenRates(Common::Array<float> &rates) const;
	/** Go full screen (or not) in the mode refresh_rate asks for. */
	void applyFullscreen();

private:
	void createWindow();
	void openLogFile();
	void recreateScreenTexture();
	void convertScreen();
	void convertScreenColours();
	void rebuildCursorTexture();
	void present();
	bool translateEvent(const SDL_Event &ev, Common::Event &event);
	void fillKeyEvent(const SDL_Event &ev, Common::Event &event);
	void toWindowCoords(int gx, int gy, float &wx, float &wy) const;
	void fromWindowCoords(float wx, float wy, int &gx, int &gy) const;
	void initialWindowSize(int &w, int &h) const;
	void updateLayout();
	SDL_FRect gameRect() const;
	/** The part of a w x h output clear of display cutouts (--safe-insets in tests). */
	struct PixelRect { int x, y, w, h; };
	PixelRect safeArea(int w, int h) const;
	void drawScene(float scale, float ox, float oy);
	void scaleToOutput(const Graphics::Surface &src, Graphics::Surface &dst) const;
	void presentFiltered(const SDL_FRect &dst);
	void destroyFilterTextures();
	float displayRefreshHz() const;
	void bfiPresented();

	static unsigned int timerCallback(void *userdata, unsigned int timerID, unsigned int interval);
	static void audioCallback(void *userdata, SDL_AudioStream *stream, int additional, int total);

	LaunchOptions _options;
	Common::Path _prefDir;

	SDL_Window *_window;
	SDL_Renderer *_renderer;
	SDL_Texture *_screenTexture;
	SDL_Texture *_cursorTexture;
	// HUD images at output resolution (setHudImage), one per slot
	// (kHudImageSlots in platform/zoom.h): each shown on the frame it was set for.
	struct HudImage {
		Graphics::Surface image;
		int x = 0, y = 0;
		uint32 frame = 0xFFFFFFFF;
		bool dirty = false;
		SDL_Texture *texture = nullptr;
	};
	HudImage _hudImages[Templar::kHudImageSlots];
	uint32 _screenCopiedFrame = 0;
	// Shown while the game picture it was drawn with is still the one on screen.
	bool hudImageShown(const HudImage &h) const { return h.image.getPixels() && h.frame != 0xFFFFFFFF && h.frame >= _screenCopiedFrame; }
	void drawHudImages(const SDL_FRect &game);
	void compositeHudImages(Graphics::Surface &shot, int rx, int ry) const;
	SDL_Texture *_overlayTexture;

	Graphics::Surface _screen;          // in _screenFormat
	Graphics::Surface _converted;       // ARGB8888 copy used for upload
	Graphics::PixelFormat _screenFormat;
	Graphics::Surface _overlay;
	bool _overlayVisible;
	bool _overlayDirty;
	byte _palette[256 * 3];
	int _screenChangeID;
	int _shakeX, _shakeY;
	bool _screenDirty;
	bool _fullscreen;
	int _screenFilter;              // ScreenFilter (platform/screen-filter.h)

	// Black frame insertion (platform/bfi.h)
	bool _vsync;                    // the renderer waits for vertical blank
	bool _bfiWanted;                // bfi setting
	bool _bfiBoostWanted;           // bfi_boost setting
	bool _bfiActive;                // on and working
	bool _bfiGameplay;              // the game is being played: black frames only then
	bool _boostInTexture;           // the screen texture holds boosted colours
	BfiPlan _bfiPlan;
	BfiPacer _bfiPacer;
	uint32 _bfiCheckFrame;          // _frameCount of the last refresh rate check
	uint64 _bfiRetryAt;             // SDL ticks (ms) before which a broken vsync isn't retried
	byte _bfiBoostTable[256];

	// Screen filter (Scanlines, CRT): small tiles multiplied over the picture
	// and the game halved three times for the bloom.
	SDL_Texture *_scanTexture;
	int _scanKey;
	SDL_Texture *_lineTexture; // between whole zooms: one texel per screen row of the game area
	int _lineKey;
	SDL_Texture *_maskTexture;
	int _maskKey;
	SDL_Texture *_bloomTextures[4];
	int _bloomW, _bloomH;

	// Zoom
	SDL_Texture *_prescaleTexture;  // the game at a whole-number scale, for sharp bilinear
	int _prescaleW, _prescaleH;
	int _zoomSetting;               // quarters (4 = 1x, the original's size)
	int _aspect;                    // full screen aspect ratio (platform/aspect.h), 0 = the display's
	int _zoomScale16;               // screen pixels per game pixel in use, sixteenths
	bool _menuOpen;                 // a menu is open: zoom held at 1x or below
	int _outW, _outH;               // window or full screen size in pixels
	PixelRect _safe;                // the part of it the game gets: clear of display cutouts and,
	                                // in full screen, inside the aspect ratio box (pixels)
	int _wantW, _wantH;             // the game size that fits _out at _zoomScale16
	bool _resizePending;

	// Cursor
	Graphics::Surface _cursorSrc;
	Graphics::PixelFormat _cursorFormat;
	Common::Array<byte> _cursorMask;
	bool _cursorHasMask;
	uint32 _cursorKeyColor;
	int _cursorHotX, _cursorHotY;
	byte _cursorPalette[256 * 3];
	bool _cursorPaletteEnabled;
	bool _cursorVisible;
	bool _cursorDirty;
	// The pointer shows only while the mouse is in use: it appears on mouse
	// movement or a click and hides kMouseIdleHideMs after the last one, or at
	// once on controller input. Touch never shows it.
	static const uint32 kMouseIdleHideMs = 5000;
	bool _mouseActive;
	uint32 _mouseActiveAt;
	bool _lastEventFromTouch;
	void noteMouseActivity(const Common::Event &event, bool fromTouch);
	int _mouseX, _mouseY;

	// Screen sleep and the background (battery). The game keeps the screen
	// on while it's being played, as a controller doesn't count as activity
	// for the system's screen timeout. After idle_screen_sleep minutes with no
	// input at all the system may turn the screen off again; on a phone that
	// sends the app to the background, where SDL stops the game loop. While
	// in the background the 10 ms timer thread does nothing and the audio
	// device is paused, so nothing runs while the device sleeps.
	uint32 _lastInputAt;
	bool _screenSleepAllowed;
	void noteUserInput(const Common::Event &event);
	void updateScreenSleep();
	void setInBackground(bool background);

	// Audio
	Audio::MixerImpl *_mixer;
	SDL_AudioStream *_audioStream;
	Common::Array<byte> _audioBuffer;
	Common::Array<int32> _mixBuffer;

	// Time
	uint64 _startTicks;
	uint64 _virtualMillis;
	unsigned int _timerID;
	FILE *_logFile;

	uint32 _frameCount;
	Common::Queue<Common::Event> _pendingEvents;
	InputScript *_script;
	class TouchControls *_touch;
	Common::String _caption;
};

/** Rumble every connected controller (the game's g_padRumbleHook). */
void sdl3RumbleAllPads(uint16 low, uint16 high, uint32 ms);

} // End of namespace Templar

#endif
