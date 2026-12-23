/* Templar: No Misgivings
 *
 * SDL3 platform layer: implements ScummVM's OSystem interface on SDL3.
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

#include "platform/sdl3-system.h"
#include "platform/input-script.h"
#include "platform/sdl3-keys.h"
#include "platform/zoom.h"
#include "platform/aspect.h"
#include "platform/screen-filter.h"
#include "platform/held-input.h"
#include "platform/bfi.h"
#include "platform/frame-queue.h"
#include "platform/android.h"
#include "platform/touch-controls.h"
#include "ui/templar-ui.h"
#include "game/app-pause.h"
#include "game/autosave.h"
#include "game/templar-search.h"

#include "audio/mixer_intern.h"
#include "audio/templar-audio.h"
#include "backends/events/default/default-events.h"
#include "backends/keymapper/hardware-input.h"
#include "backends/saves/default/default-saves.h"
#include "backends/timer/default/default-timer.h"
#include "backends/audiocd/default/default-audiocd.h"
#include "backends/fs/fs-factory.h"
#include "common/config-manager.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/mutex.h"
#include "common/textconsole.h"
#include "common/algorithm.h"
#include "common/array.h"
#include "graphics/blit.h"
#include "image/png.h"
#include "image/bmp.h"

#ifdef WIN32
#include "backends/fs/windows/windows-fs-factory.h"
#else
#include "backends/fs/posix/posix-fs-factory.h"
#endif

#include <SDL3/SDL.h>
#include <time.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace Templar {

// The format the screen texture uses; also the first format offered to engines.
static const Graphics::PixelFormat kTextureFormat(4, 8, 8, 8, 8, 16, 8, 0, 24); // == SDL_PIXELFORMAT_ARGB8888

class SdlMutex final : public Common::MutexInternal {
public:
	SdlMutex() : _mutex(SDL_CreateMutex()) {}
	~SdlMutex() override { SDL_DestroyMutex(_mutex); }
	bool lock() override { SDL_LockMutex(_mutex); return true; }
	bool unlock() override { SDL_UnlockMutex(_mutex); return true; }
private:
	SDL_Mutex *_mutex;
};

OSystem_SDL3::OSystem_SDL3(const LaunchOptions &options)
	: _options(options), _window(nullptr), _renderer(nullptr), _screenTexture(nullptr),
	  _cursorTexture(nullptr), _overlayTexture(nullptr), _screenFormat(Graphics::PixelFormat::createFormatCLUT8()),
	  _overlayVisible(false), _overlayDirty(false), _screenChangeID(0), _shakeX(0), _shakeY(0),
	  _screenDirty(true), _fullscreen(false), _screenFilter(kFilterClean),
	  _vsync(false), _bfiWanted(false), _bfiBoostWanted(true), _bfiActive(false), _bfiGameplay(false), _boostInTexture(false),
	  _bfiCheckFrame(0), _bfiRetryAt(0),
	  _scanTexture(nullptr), _scanKey(-1), _lineTexture(nullptr), _lineKey(-1), _maskTexture(nullptr), _maskKey(-1), _bloomW(0), _bloomH(0),
	  _prescaleTexture(nullptr), _prescaleW(0), _prescaleH(0), _zoomSetting(kZoomDefaultQuarters), _aspect(0), _zoomScale16(kScaleOne), _menuOpen(false),
	  _outW(640), _outH(480), _safe{0, 0, 640, 480}, _wantW(640), _wantH(480), _resizePending(false),
	  _cursorFormat(Graphics::PixelFormat::createFormatCLUT8()), _cursorHasMask(false), _cursorKeyColor(0),
	  _cursorHotX(0), _cursorHotY(0), _cursorPaletteEnabled(false), _cursorVisible(false), _cursorDirty(true),
	  _mouseActive(false), _mouseActiveAt(0), _lastEventFromTouch(false),
	  _mouseX(0), _mouseY(0), _lastInputAt(0), _screenSleepAllowed(false), _mixer(nullptr), _audioStream(nullptr), _startTicks(0), _virtualMillis(0),
	  _timerID(0), _logFile(nullptr), _frameCount(0), _script(nullptr), _touch(nullptr) {
	memset(_palette, 0, sizeof(_palette));
	memset(_bloomTextures, 0, sizeof(_bloomTextures));
	memset(_cursorPalette, 0, sizeof(_cursorPalette));
	bfiBoostTable(_bfiBoostTable);
	_prefDir = Common::Path(options.dataDir, Common::Path::kNativeSeparator);

	// The filesystem is needed before initBackend() (config file, game detection).
#ifdef WIN32
	_fsFactory = new WindowsFilesystemFactory();
#else
	_fsFactory = new POSIXFilesystemFactory();
#endif
}

OSystem_SDL3::~OSystem_SDL3() {
	if (_timerID)
		SDL_RemoveTimer(_timerID);
	if (_audioStream)
		SDL_DestroyAudioStream(_audioStream);

	// Managers that use the mixer and timer must go before them.
	delete _audiocdManager;
	_audiocdManager = nullptr;
	delete _eventManager;
	_eventManager = nullptr;
	delete _savefileManager;
	_savefileManager = nullptr;
	delete _timerManager;
	_timerManager = nullptr;
	delete _mixer;
	_mixer = nullptr;

	delete _script;
	delete _touch;
	_touch = nullptr;

	_screen.free();
	_converted.free();
	_overlay.free();
	_cursorSrc.free();

	if (_screenTexture)
		SDL_DestroyTexture(_screenTexture);
	if (_cursorTexture)
		SDL_DestroyTexture(_cursorTexture);
	if (_overlayTexture)
		SDL_DestroyTexture(_overlayTexture);
	for (HudImage &h : _hudImages) {
		if (h.texture)
			SDL_DestroyTexture(h.texture);
		h.texture = nullptr;
		h.image.free();
	}
	if (_prescaleTexture)
		SDL_DestroyTexture(_prescaleTexture);
	destroyFilterTextures();
	if (_renderer)
		SDL_DestroyRenderer(_renderer);
	if (_window)
		SDL_DestroyWindow(_window);
	SDL_Quit();
	if (_logFile)
		fclose(_logFile);
}

void OSystem_SDL3::initBackend() {
	if (_options.headless) {
		SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
		SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
	}
	if (_options.mute)
		SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");

	SDL_SetAppMetadata("Templar: No Misgivings", TEMPLAR_VERSION, "io.github.illum1nerdi.templar");
	// Real controllers are left out of headless runs, so scripted tests only
	// see the controller input their script sends.
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | (_options.mute ? 0 : SDL_INIT_AUDIO) |
	              (_options.headless ? 0 : SDL_INIT_GAMEPAD)))
		error("Could not initialize SDL: %s", SDL_GetError());

	_startTicks = SDL_GetTicks();
	openLogFile();

	// Saves live under the data folder (RecompLauncher contract).
	Common::Path saveDir = _prefDir.join("saves");
	if (!Common::FSNode(saveDir).exists())
		Common::FSNode(saveDir).createDirectory();
	_savefileManager = new DefaultSaveFileManager(saveDir);

	_timerManager = new DefaultTimerManager();
	_timerID = SDL_AddTimer(10, (SDL_TimerCallback)timerCallback, this);

	// Audio: ScummVM's software mixer at 48 kHz, mixing into 32-bit integers with no
	// clipping per channel; the callback turns the sum into float (src/audio/templar-audio.h).
	const int sampleRate = Templar::kMixRate;
	const int frames = 1024;
	_mixer = new Audio::MixerImpl(sampleRate, true, frames, sizeof(int32), false);
	if (!_options.mute) {
		SDL_AudioSpec spec;
		spec.format = SDL_AUDIO_F32;
		spec.channels = 2;
		spec.freq = sampleRate;
		_audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audioCallback, this);
		if (!_audioStream) {
			warning("Could not open audio device: %s", SDL_GetError());
		} else {
			_mixer->setReady(true);
			SDL_ResumeAudioStreamDevice(_audioStream);
		}
	}
	if (!_audioStream)
		_mixer->setReady(false);

	_audiocdManager = new DefaultAudioCDManager();
	_eventManager = new DefaultEventManager(this);

	createWindow();

	if (!_options.headless && touchControlsWanted()) {
		_touch = new TouchControls();
		if (!_touch->init(_window)) {
			warning("Touch controls unavailable: %s", SDL_GetError());
			delete _touch;
			_touch = nullptr;
		}
	}

	if (!_options.scriptPath.empty() || !_options.recordPath.empty()) {
		_script = new InputScript(*this);
		if (!_options.scriptPath.empty() && !_script->load(Common::Path(_options.scriptPath, Common::Path::kNativeSeparator)))
			error("Could not read input script '%s'", _options.scriptPath.c_str());
		if (!_options.recordPath.empty() && !_script->startRecording(Common::Path(_options.recordPath, Common::Path::kNativeSeparator)))
			error("Could not write input recording '%s'", _options.recordPath.c_str());
	}

	BaseBackend::initBackend();
}

void OSystem_SDL3::createWindow() {
	SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
	_fullscreen = !_options.windowed && (_options.fullscreen || ConfMan.getBool("fullscreen"));
#ifdef __ANDROID__
	// Always full screen on Android: SDL then hides the status and navigation bars
	// (immersive mode), so the game gets the whole panel, not the space between them.
	_fullscreen = true;
#endif
	// screen_filter; older settings files only have filtering (smooth or not).
	_screenFilter = parseScreenFilter(ConfMan.get("screen_filter"));
	if (_screenFilter < 0)
		_screenFilter = ConfMan.getBool("filtering") ? kFilterSmooth : kFilterClean;
	_zoomSetting = parseZoom(ConfMan.get("view_zoom"));
	if (_zoomSetting < 0)
		_zoomSetting = kZoomDefaultQuarters;
	_aspect = confAspectRatio();

#ifdef __ANDROID__
	if (!_options.headless)
		androidPinToFastCores(); // this is the game's thread
#endif
	_window = SDL_CreateWindow("Templar: No Misgivings", 640, 480, flags);
	if (!_window)
		error("Could not create window: %s", SDL_GetError());
	_renderer = SDL_CreateRenderer(_window, nullptr);
	if (!_renderer)
		error("Could not create renderer: %s", SDL_GetError());
	// Black frame insertion needs to know that presents wait for the display.
	_vsync = !_options.virtualTime && SDL_SetRenderVSync(_renderer, 1);
	if (_options.virtualTime)
		SDL_SetRenderVSync(_renderer, 0);

	// The window is sized here, once: the game's resolution follows the
	// window (divided by the zoom), not the other way round.
	int w, h;
	initialWindowSize(w, h);
	setWindowResolution(w, h);
	applyFullscreen();
	if (!_options.headless)
		SDL_ShowWindow(_window);
	SDL_HideCursor();
	updateLayout();
	refreshBfi();
}

void OSystem_SDL3::initialWindowSize(int &w, int &h) const {
	w = ConfMan.hasKey("width") ? ConfMan.getInt("width") : 0;
	h = ConfMan.hasKey("height") ? ConfMan.getInt("height") : 0;
	if (w < 320 || h < 200) {
		// 640x480 at the size it had on a CRT, from the display's DPI
		// (headless runs: 1 screen pixel per game pixel).
		int halves = 2;
		if (_options.scale > 0)
			halves = _options.scale * 2;
		else if (!_options.headless)
			halves = autoZoomHalves(getDisplayScale());
		w = 640 * halves / 2;
		h = 480 * halves / 2;
	}
	if (_options.headless)
		return;
	// Keep a window inside the desktop.
	SDL_DisplayID display = SDL_GetDisplayForWindow(_window);
	const SDL_DisplayMode *mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
	if (mode) {
		const float density = mode->pixel_density > 0.0f ? mode->pixel_density : 1.0f;
		const int dw = (int)(mode->w * density) * 9 / 10, dh = (int)(mode->h * density) * 9 / 10;
		if (w > dw || h > dh) {
			const float f = MIN((float)dw / w, (float)dh / h);
			w = (int)(w * f);
			h = (int)(h * f);
		}
	}
}

float OSystem_SDL3::getDisplayScale() const {
	if (_options.displayScale > 0.0f)
		return _options.displayScale;
	SDL_DisplayID display = _window ? SDL_GetDisplayForWindow(_window) : SDL_GetPrimaryDisplay();
	float s = display ? SDL_GetDisplayContentScale(display) : 0.0f;
	return s > 0.0f ? s : 1.0f;
}

void OSystem_SDL3::getDisplaySize(int &w, int &h) const {
	w = h = 0;
	if (_options.displayWidth > 0 && _options.displayHeight > 0) {
		w = _options.displayWidth;
		h = _options.displayHeight;
		return;
	}
	if (_options.headless) {
		// Full screen: --resolution stands in for the display. A window has none.
		if (_fullscreen)
			getOutputSize(w, h);
		return;
	}
	SDL_DisplayID display = _window ? SDL_GetDisplayForWindow(_window) : SDL_GetPrimaryDisplay();
	const SDL_DisplayMode *mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
	if (!mode || mode->w <= 0 || mode->h <= 0)
		return;
	const float density = mode->pixel_density > 0.0f ? mode->pixel_density : 1.0f;
	w = (int)(mode->w * density + 0.5f);
	h = (int)(mode->h * density + 0.5f);
#ifdef __ANDROID__
	// The game runs in landscape; a mode read while the phone was upright
	// still names the same panel.
	if (h > w) {
		const int t = w;
		w = h;
		h = t;
	}
#endif
}

void OSystem_SDL3::setWindowResolution(int w, int h) {
	// Headless runs have no display: their window size (--resolution) stands
	// in for it, full screen too, so tests can see full screen layouts.
	if (!_window || (_fullscreen && !_options.headless))
		return;
	float density = SDL_GetWindowPixelDensity(_window);
	if (density <= 0.0f)
		density = 1.0f;
	SDL_SetWindowSize(_window, (int)(w / density + 0.5f), (int)(h / density + 0.5f));
	SDL_SetWindowPosition(_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
	SDL_SyncWindow(_window);
	updateLayout();
}

void OSystem_SDL3::setZoomSetting(int quarters) {
	_zoomSetting = quarters;
	updateLayout();
}

int OSystem_SDL3::confAspectRatio() const {
	const int index = parseAspectRatio(ConfMan.get("fullscreen_aspect").c_str());
	return index < 0 ? (int)kAspectDisplay : index;
}

void OSystem_SDL3::setAspectRatio(int index) {
	_aspect = index >= 0 && index < aspectRatioCount() ? index : (int)kAspectDisplay;
	updateLayout();
}

void OSystem_SDL3::setMenuOpen(bool open) {
	if (open == _menuOpen)
		return;
	_menuOpen = open;
	if (_zoomSetting > kZoomDefaultQuarters)
		updateLayout();
}

void OSystem_SDL3::setScreenFilter(int filter) {
	_screenFilter = CLIP<int>(filter, 0, kFilterCount - 1);
	if (_screenTexture)
		SDL_SetTextureScaleMode(_screenTexture, _screenFilter == kFilterSmooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
	_screenDirty = true;
}

void OSystem_SDL3::updateLayout() {
	int w = 0, h = 0;
	if (_window)
		SDL_GetWindowSizeInPixels(_window, &w, &h);
	if (w < 320 || h < 200) {
		w = MAX(w, 640);
		h = MAX(h, 480);
	}
	_outW = w;
	_outH = h;
	// Phones with a notch or punch hole: the game (and its HUD) stays in the
	// safe area and the cutouts get black bands, like any border.
	_safe = safeArea(w, h);
	// Full screen in a chosen aspect ratio: the game gets a centred box of
	// that shape and the rest stays black (pillarboxes, or letterboxes if the
	// ratio is wider than the display). Never stretched: the zoom works in
	// the box as on a display of that size, with square pixels.
	if (_fullscreen && _aspect != kAspectDisplay) {
		int bx, by, bw, bh;
		aspectBox(_aspect, _safe.x, _safe.y, _safe.w, _safe.h, bx, by, bw, bh);
		if (bw >= 320 && bh >= 200)
			_safe = PixelRect{ bx, by, bw, bh };
	}
	w = _safe.w;
	h = _safe.h;
	// Menus want 480 lines: past 1x the zoom waits until they close.
	_zoomScale16 = zoomScale16(_menuOpen ? MIN<int>(_zoomSetting, kZoomDefaultQuarters) : _zoomSetting, w, h);
	_wantW = w * kScaleOne / _zoomScale16;
	_wantH = h * kScaleOne / _zoomScale16;
	// Tell the engine to change its resolution (it calls initSize()).
	if (_screen.getPixels() && (_wantW != _screen.w || _wantH != _screen.h) && !_resizePending) {
		Common::Event ev;
		ev.type = Common::EVENT_SCREEN_CHANGED;
		_pendingEvents.push(ev);
		_resizePending = true;
	}
	_screenDirty = true;
}

OSystem_SDL3::PixelRect OSystem_SDL3::safeArea(int w, int h) const {
	const PixelRect whole = { 0, 0, w, h };
	PixelRect safe = whole;
	const int *in = _options.safeInsets;
	SDL_Rect sdl;
	if (in[0] >= 0) {
		safe = PixelRect{ in[0], in[1], w - in[0] - in[2], h - in[1] - in[3] };
	} else if (_window && SDL_GetWindowSafeArea(_window, &sdl)) {
		// SDL gives it in window points.
		float d = SDL_GetWindowPixelDensity(_window);
		if (d <= 0)
			d = 1;
		safe = PixelRect{ (int)(sdl.x * d), (int)(sdl.y * d), (int)(sdl.w * d), (int)(sdl.h * d) };
	}
	// Never smaller than the smallest game screen, never outside the window.
	if (safe.w < 320 || safe.h < 200 || safe.x < 0 || safe.y < 0 || safe.x + safe.w > w || safe.y + safe.h > h)
		safe = whole;
	return safe;
}

SDL_FRect OSystem_SDL3::gameRect() const {
	// Whole pixels so the screenshot scaler and the GPU agree; centred in
	// the safe area (the whole window unless the display has cutouts).
	const int w = _screen.w * _zoomScale16 / kScaleOne, h = _screen.h * _zoomScale16 / kScaleOne;
	SDL_FRect r = { (float)(_safe.x + (_safe.w - w) / 2), (float)(_safe.y + (_safe.h - h) / 2), (float)w, (float)h };
	return r;
}

// ---------------------------------------------------------------------------
// Features
// ---------------------------------------------------------------------------

bool OSystem_SDL3::hasFeature(Feature f) {
	switch (f) {
	case kFeatureFullscreenMode:
	case kFeatureFilteringMode:
	case kFeatureCursorPalette:
	case kFeatureCursorAlpha:
	case kFeatureCursorMask:
	case kFeatureClipboardSupport:
	case kFeatureOpenUrl:
		return true;
	default:
		return false;
	}
}

void OSystem_SDL3::setFeatureState(Feature f, bool enable) {
	switch (f) {
	case kFeatureFullscreenMode:
#ifdef __ANDROID__
		enable = true; // there is no window to go back to
#endif
		_fullscreen = enable;
		_aspect = confAspectRatio(); // set from the command line after the window opened
		applyFullscreen();
		updateLayout(); // the aspect ratio box applies in full screen only
		break;
	case kFeatureFilteringMode:
		if (enable)
			setScreenFilter(kFilterSmooth);
		else if (_screenFilter == kFilterSmooth)
			setScreenFilter(kFilterClean);
		break;
	case kFeatureCursorPalette:
		_cursorPaletteEnabled = enable;
		_cursorDirty = true;
		break;
	default:
		break;
	}
}

bool OSystem_SDL3::getFeatureState(Feature f) {
	switch (f) {
	case kFeatureFullscreenMode:
		return _fullscreen;
	case kFeatureFilteringMode:
		return _screenFilter == kFilterSmooth;
	case kFeatureCursorPalette:
		return _cursorPaletteEnabled;
	case kFeatureVSync:
		return _vsync; // presents wait for the display
	default:
		return false;
	}
}

// ---------------------------------------------------------------------------
// Graphics
// ---------------------------------------------------------------------------

Common::List<Graphics::PixelFormat> OSystem_SDL3::getSupportedFormats() const {
	Common::List<Graphics::PixelFormat> list;
	list.push_back(kTextureFormat);
	list.push_back(Graphics::PixelFormat(4, 8, 8, 8, 8, 0, 8, 16, 24)); // ABGR8888
	list.push_back(Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0));  // RGB565
	list.push_back(Graphics::PixelFormat(2, 5, 5, 5, 0, 10, 5, 0, 0));  // RGB555
	list.push_back(Graphics::PixelFormat::createFormatCLUT8());
	return list;
}

void OSystem_SDL3::initSize(uint width, uint height, const Graphics::PixelFormat *format) {
	Graphics::PixelFormat fmt = format ? *format : Graphics::PixelFormat::createFormatCLUT8();
	if (_screen.w == (int16)width && _screen.h == (int16)height && _screenFormat == fmt)
		return;

	_screenFormat = fmt;
	_screen.free();
	_screen.create(width, height, fmt);
	_converted.free();
	_converted.create(width, height, kTextureFormat);
	_overlay.free();
	_overlay.create(width, height, kTextureFormat);
	_screenChangeID++;
	_screenDirty = true;
	_resizePending = false;
	recreateScreenTexture();
}

OSystem::TransactionError OSystem_SDL3::endGFXTransaction() {
	return kTransactionSuccess;
}

void OSystem_SDL3::recreateScreenTexture() {
	if (_screenTexture)
		SDL_DestroyTexture(_screenTexture);
	if (_overlayTexture)
		SDL_DestroyTexture(_overlayTexture);

	_screenTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, _screen.w, _screen.h);
	_overlayTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, _overlay.w, _overlay.h);
	if (!_screenTexture || !_overlayTexture)
		error("Could not create screen texture: %s", SDL_GetError());
	SDL_SetTextureScaleMode(_screenTexture, _screenFilter == kFilterSmooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
	SDL_SetTextureScaleMode(_overlayTexture, SDL_SCALEMODE_NEAREST);
	SDL_SetTextureBlendMode(_overlayTexture, SDL_BLENDMODE_BLEND);
	// The prescale and filter textures follow the screen size; present() makes them.
	if (_prescaleTexture)
		SDL_DestroyTexture(_prescaleTexture);
	_prescaleTexture = nullptr;
	destroyFilterTextures();
	updateLayout();
}

void OSystem_SDL3::copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) {
	_screen.copyRectToSurface(buf, pitch, x, y, w, h);
	_screenDirty = true;
	_screenCopiedFrame = _frameCount;
}

void OSystem_SDL3::setShakePos(int shakeXOffset, int shakeYOffset) {
	_shakeX = shakeXOffset;
	_shakeY = shakeYOffset;
}

float OSystem_SDL3::getHiDPIScreenFactor() const {
	return _window ? SDL_GetWindowDisplayScale(_window) : 1.0f;
}

void OSystem_SDL3::setPalette(const byte *colors, uint start, uint num) {
	assert(start + num <= 256);
	memcpy(_palette + start * 3, colors, num * 3);
	_screenDirty = true;
	if (!_cursorPaletteEnabled)
		_cursorDirty = true;
}

void OSystem_SDL3::grabPalette(byte *colors, uint start, uint num) const {
	assert(start + num <= 256);
	memcpy(colors, _palette + start * 3, num * 3);
}

void OSystem_SDL3::convertScreen() {
	convertScreenColours();
	// BFI brightness boost: every channel through the boost table (platform/bfi.h).
	_boostInTexture = bfiRunning() && _bfiBoostWanted;
	if (_boostInTexture) {
		const byte *t = _bfiBoostTable;
		for (int y = 0; y < _converted.h; y++) {
			uint32 *dst = (uint32 *)_converted.getBasePtr(0, y);
			for (int x = 0; x < _converted.w; x++) {
				const uint32 c = dst[x];
				dst[x] = (c & 0xFF000000) | ((uint32)t[(c >> 16) & 0xFF] << 16) | ((uint32)t[(c >> 8) & 0xFF] << 8) | t[c & 0xFF];
			}
		}
	}
}

void OSystem_SDL3::convertScreenColours() {
	if (_screenFormat.isCLUT8()) {
		for (int y = 0; y < _screen.h; y++) {
			const byte *src = (const byte *)_screen.getBasePtr(0, y);
			uint32 *dst = (uint32 *)_converted.getBasePtr(0, y);
			for (int x = 0; x < _screen.w; x++) {
				const byte *c = _palette + src[x] * 3;
				dst[x] = 0xFF000000 | (c[0] << 16) | (c[1] << 8) | c[2];
			}
		}
	} else {
		Graphics::crossBlit((byte *)_converted.getPixels(), (const byte *)_screen.getPixels(),
		                    _converted.pitch, _screen.pitch, _screen.w, _screen.h, kTextureFormat, _screenFormat);
		// Engines that draw without alpha leave it at zero; the texture is opaque.
		if (_screenFormat.aBits() == 0 || _screenFormat != kTextureFormat) {
			for (int y = 0; y < _converted.h; y++) {
				uint32 *dst = (uint32 *)_converted.getBasePtr(0, y);
				for (int x = 0; x < _converted.w; x++)
					dst[x] |= 0xFF000000;
			}
		}
	}
}

void OSystem_SDL3::updateScreen() {
	if (!_screen.getPixels())
		return;

	_frameCount++;
	if (_script)
		_script->onFrame(_frameCount, getMillis());

	present();
	updateScreenSleep();
	if (!_options.headless && (_frameCount - _bfiCheckFrame >= 120 || _frameCount < _bfiCheckFrame))
		refreshBfi(); // the window may have moved to another display

	if (_options.exitAfterFrames && _frameCount >= _options.exitAfterFrames) {
		Common::Event ev;
		ev.type = Common::EVENT_QUIT;
		_pendingEvents.push(ev);
	}
	if (_options.exitAfterMs && getMillis() >= _options.exitAfterMs) {
		Common::Event ev;
		ev.type = Common::EVENT_QUIT;
		_pendingEvents.push(ev);
	}
}

void OSystem_SDL3::drawScene(float scale, float ox, float oy) {
	SDL_FRect dst = { ox + _shakeX * scale, oy + _shakeY * scale, _screen.w * scale, _screen.h * scale };
	SDL_RenderTexture(_renderer, _screenTexture, nullptr, &dst);

	if (_overlayVisible) {
		if (_overlayDirty) {
			SDL_UpdateTexture(_overlayTexture, nullptr, _overlay.getPixels(), _overlay.pitch);
			_overlayDirty = false;
		}
		SDL_FRect o = { ox, oy, _overlay.w * scale, _overlay.h * scale };
		SDL_RenderTexture(_renderer, _overlayTexture, nullptr, &o);
	}

	if (cursorShown() && _cursorSrc.getPixels()) {
		if (_cursorDirty)
			rebuildCursorTexture();
		if (_cursorTexture) {
			SDL_FRect c = { ox + (_mouseX - _cursorHotX) * scale, oy + (_mouseY - _cursorHotY) * scale,
			                _cursorSrc.w * scale, _cursorSrc.h * scale };
			SDL_RenderTexture(_renderer, _cursorTexture, nullptr, &c);
		}
	}
}

void OSystem_SDL3::present() {
	// Nothing is shown in a headless run; screenshots are scaled on the CPU.
	if (_options.headless)
		return;

	// Black frame insertion: the second half of every game frame's refreshes is black.
	if (bfiRunning() && !_bfiPacer.lit()) {
		SDL_SetRenderDrawColor(_renderer, 0, 0, 0, 255);
		SDL_RenderClear(_renderer);
		if (_touch)
			_touch->draw(_renderer);
		SDL_RenderPresent(_renderer);
		bfiPresented();
		return;
	}

	if (_screenDirty || _boostInTexture != (bfiRunning() && _bfiBoostWanted)) {
		convertScreen();
		SDL_UpdateTexture(_screenTexture, nullptr, _converted.getPixels(), _converted.pitch);
		_screenDirty = false;
	}

	SDL_SetRenderDrawColor(_renderer, 0, 0, 0, 255);
	SDL_RenderClear(_renderer);

	// Zoom with square pixels. Whole steps (and smooth scaling) draw straight
	// to the window. Other sizes use sharp bilinear: scale up by the next whole
	// number with hard pixels, then shrink that smoothly to the zoom, so every
	// game pixel is the same size and only its edges are blended.
	const SDL_FRect dst = gameRect();
	const int n = (_zoomScale16 + kScaleOne - 1) / kScaleOne;
	if (activeScreenFilter() >= kFilterScanlines) {
		presentFiltered(dst);
	} else if (_screenFilter == kFilterSmooth || _zoomScale16 % kScaleOne == 0) {
		drawScene(zoomFactor(), dst.x, dst.y);
	} else {
		const int pw = _screen.w * n, ph = _screen.h * n;
		if (!_prescaleTexture || _prescaleW != pw || _prescaleH != ph) {
			if (_prescaleTexture)
				SDL_DestroyTexture(_prescaleTexture);
			_prescaleTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, pw, ph);
			_prescaleW = pw;
			_prescaleH = ph;
			if (_prescaleTexture)
				SDL_SetTextureScaleMode(_prescaleTexture, SDL_SCALEMODE_LINEAR);
		}
		if (_prescaleTexture && SDL_SetRenderTarget(_renderer, _prescaleTexture)) {
			SDL_RenderClear(_renderer);
			drawScene((float)n, 0.0f, 0.0f);
			SDL_SetRenderTarget(_renderer, nullptr);
			SDL_RenderTexture(_renderer, _prescaleTexture, nullptr, &dst);
		} else {
			drawScene(zoomFactor(), dst.x, dst.y);
		}
	}

	drawHudImages(dst);

	if (_touch)
		_touch->draw(_renderer);

	SDL_RenderPresent(_renderer);
	if (bfiRunning())
		bfiPresented();
}

void OSystem_SDL3::setHudImage(int slot, const uint32 *pixels, int w, int h, int pitch, int gameX, int gameY) {
	if (slot < 0 || slot >= ARRAYSIZE(_hudImages) || w <= 0 || h <= 0 || !pixels)
		return;
	HudImage &hi = _hudImages[slot];
	if (hi.image.w != w || hi.image.h != h) {
		hi.image.free();
		hi.image.create(w, h, kTextureFormat);
		if (hi.texture) {
			SDL_DestroyTexture(hi.texture);
			hi.texture = nullptr;
		}
	}
	for (int y = 0; y < h; y++)
		memcpy(hi.image.getBasePtr(0, y), pixels + y * pitch, w * 4);
	hi.x = gameX;
	hi.y = gameY;
	hi.frame = _frameCount;
	hi.dirty = true;
}

// At output resolution: whole output pixels from the game rect's corner.
void OSystem_SDL3::drawHudImages(const SDL_FRect &game) {
	if (!_renderer)
		return;
	const float zoom = zoomFactor();
	for (HudImage &hi : _hudImages) {
		if (!hudImageShown(hi))
			continue;
		if (!hi.texture) {
			hi.texture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
			                               hi.image.w, hi.image.h);
			if (!hi.texture)
				continue;
			SDL_SetTextureScaleMode(hi.texture, SDL_SCALEMODE_NEAREST);
			SDL_SetTextureBlendMode(hi.texture, SDL_BLENDMODE_BLEND);
			hi.dirty = true;
		}
		if (hi.dirty) {
			SDL_UpdateTexture(hi.texture, nullptr, hi.image.getPixels(), hi.image.pitch);
			hi.dirty = false;
		}
		const SDL_FRect r = { floorf(game.x + hi.x * zoom + 0.5f), floorf(game.y + hi.y * zoom + 0.5f),
		                      (float)hi.image.w, (float)hi.image.h };
		SDL_RenderTexture(_renderer, hi.texture, nullptr, &r);
	}
}

void OSystem_SDL3::compositeHudImages(Graphics::Surface &shot, int rx, int ry) const {
	const float zoom = zoomFactor();
	for (const HudImage &hi : _hudImages) {
		if (!hudImageShown(hi))
			continue;
		const int x0 = (int)floorf(rx + hi.x * zoom + 0.5f), y0 = (int)floorf(ry + hi.y * zoom + 0.5f);
		for (int y = 0; y < hi.image.h; y++) {
			if (y0 + y < 0 || y0 + y >= shot.h)
				continue;
			const uint32 *in = (const uint32 *)hi.image.getBasePtr(0, y);
			uint32 *out = (uint32 *)shot.getBasePtr(0, y0 + y);
			for (int x = 0; x < hi.image.w; x++) {
				if (x0 + x < 0 || x0 + x >= shot.w)
					continue;
				const uint32 a = in[x] >> 24;
				if (!a)
					continue;
				const uint32 o = out[x0 + x], p = in[x];
				uint32 c = 0xFF000000;
				for (int sh = 0; sh <= 16; sh += 8) {
					const uint32 oc = (o >> sh) & 0xFF, pc = (p >> sh) & 0xFF;
					c |= ((oc * (255 - a) + pc * a + 127) / 255) << sh;
				}
				out[x0 + x] = c;
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Black frame insertion (platform/bfi.h)
// ---------------------------------------------------------------------------

static int confRefreshRate() {
	return MAX(ConfMan.getInt("refresh_rate"), 0);
}

void OSystem_SDL3::getFullscreenRates(Common::Array<float> &rates) const {
	rates.clear();
	if (!_options.refreshRates.empty()) {
		Common::String list = _options.refreshRates;
		const char *p = list.c_str();
		while (*p) {
			const float hz = (float)atof(p);
			if (hz > 0.0f)
				rates.push_back(hz);
			const char *comma = strchr(p, ',');
			if (!comma)
				break;
			p = comma + 1;
		}
		return;
	}
#ifdef __ANDROID__
	// SDL knows only the mode the window has now; Android offers more.
	Common::Array<float> android;
	androidRefreshRates(android);
	for (uint i = 0; i < android.size(); i++)
		rates.push_back(android[i]);
	return;
#endif
	if (!_window)
		return;
	SDL_DisplayID display = SDL_GetDisplayForWindow(_window);
	const SDL_DisplayMode *desk = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
	int count = 0;
	SDL_DisplayMode **modes = display ? SDL_GetFullscreenDisplayModes(display, &count) : nullptr;
	if (!modes)
		return;
	// Only the desktop's own resolution: other sizes would be scaled by the monitor.
	for (int i = 0; i < count; i++)
		if (desk && modes[i]->w == desk->w && modes[i]->h == desk->h && modes[i]->pixel_density == desk->pixel_density)
			rates.push_back(modes[i]->refresh_rate);
	SDL_free(modes);
}

void OSystem_SDL3::applyFullscreen() {
	if (!_window)
		return;
	// A chosen rate needs exclusive full screen in a mode of the desktop's
	// size (same pixels, never scaled); otherwise borderless desktop full screen.
	const SDL_DisplayMode *use = nullptr;
	SDL_DisplayMode **modes = nullptr;
	const int want = confRefreshRate();
#ifdef __ANDROID__
	// Android picks the window's rate itself: ask for the chosen one, or,
	// with BFI on and DESKTOP, for one BFI can use (a 120 Hz panel otherwise
	// often runs the game at 60 Hz).
	if (!_options.headless && _options.refreshRates.empty()) {
		Common::Array<float> rates;
		getFullscreenRates(rates);
		int pick = rates.empty() ? -1 : pickRefreshRate(&rates[0], rates.size(), want);
		if (pick < 0 && want <= 0 && ConfMan.getBool("bfi") && !rates.empty())
			pick = pickBfiRefreshRate(&rates[0], rates.size());
		androidRequestRefreshRate(pick >= 0 ? rates[pick] : 0.0f);
	}
#else
	if (_fullscreen && want > 0 && _options.refreshRates.empty()) {
		SDL_DisplayID display = SDL_GetDisplayForWindow(_window);
		const SDL_DisplayMode *desk = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
		int count = 0;
		modes = display ? SDL_GetFullscreenDisplayModes(display, &count) : nullptr;
		Common::Array<float> rates;
		Common::Array<int> index;
		for (int i = 0; modes && desk && i < count; i++)
			if (modes[i]->w == desk->w && modes[i]->h == desk->h && modes[i]->pixel_density == desk->pixel_density) {
				rates.push_back(modes[i]->refresh_rate);
				index.push_back(i);
			}
		const int pick = rates.empty() ? -1 : pickRefreshRate(&rates[0], rates.size(), want);
		if (pick >= 0)
			use = modes[index[pick]];
		else
			warning("Refresh rate %d Hz isn't offered at the desktop resolution; using the desktop's", want);
	}
#endif
	// Headless: the dummy display isn't the --resolution the test asked for.
	if (!_options.headless) {
		SDL_SetWindowFullscreenMode(_window, use);
		SDL_SetWindowFullscreen(_window, _fullscreen);
	}
	if (modes)
		SDL_free(modes);
	refreshBfi();
}

float OSystem_SDL3::displayRefreshHz() const {
	// --refresh-rates (tests): the chosen stand-in rate applies windowed too.
	if (!_options.refreshRates.empty() && confRefreshRate() > 0) {
		Common::Array<float> rates;
		getFullscreenRates(rates);
		const int pick = rates.empty() ? -1 : pickRefreshRate(&rates[0], rates.size(), confRefreshRate());
		if (pick >= 0)
			return rates[pick];
	}
	if (_options.bfiRefreshHz > 0.0f)
		return _options.bfiRefreshHz;
	if (!_window || _options.headless)
		return 0.0f;
#ifdef __ANDROID__
	// SDL reads the rate only when the surface changes; a mode switch the
	// game asked for may come later.
	const float now = androidRefreshHz();
	if (now > 0.0f)
		return now;
#endif
	SDL_DisplayID display = SDL_GetDisplayForWindow(_window);
	const SDL_DisplayMode *mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
	if (!mode)
		return 0.0f;
	if (mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0)
		return (float)mode->refresh_rate_numerator / (float)mode->refresh_rate_denominator;
	return mode->refresh_rate;
}

void OSystem_SDL3::refreshBfi() {
	_bfiCheckFrame = _frameCount;
	_bfiWanted = ConfMan.getBool("bfi");
	_bfiBoostWanted = ConfMan.getBool("bfi_boost");
	const BfiPlan plan = bfiPlan(displayRefreshHz());
	const bool canRun = _bfiWanted && plan.ok() && _vsync && !_options.headless && _window &&
	                    !(SDL_GetWindowFlags(_window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) &&
	                    SDL_GetTicks() >= _bfiRetryAt;
	if (canRun != _bfiActive || plan.refreshesPerStrobe != _bfiPlan.refreshesPerStrobe) {
		_bfiPacer.reset(plan);
		if (canRun != _bfiActive) {
			debug(1, "Black frame insertion %s (%.2f Hz, %d refreshes per 60 Hz strobe)", canRun ? "on" : "off",
			      plan.refreshHz, plan.refreshesPerStrobe);
			// With BFI one more frame may wait for the display (frame-queue.h).
			if (_renderer && _window && setBfiFrameQueue(_renderer, _window, canRun))
				debug(1, "Frames queued for the display: %d", canRun ? 2 : 1);
		}
	}
	_bfiPlan = plan;
	_bfiActive = canRun;
}

void OSystem_SDL3::bfiPresented() {
	_bfiPacer.presented(SDL_GetTicksNS() / 1000);
	if (_bfiPacer.startsStrobe() && _bfiPacer.strobes() % 600 == 0)
		debug(2, "Black frame insertion: %u strobes, %u missed refreshes, %u ms", _bfiPacer.strobes(),
		      _bfiPacer.missedRefreshes(), getMillis());
	// Presents that don't wait for the display put the black refreshes in the
	// wrong places: give up on BFI for a while (a hidden window, or vsync ignored).
	if (_bfiPacer.vsyncBroken()) {
		warning("Black frame insertion: the display isn't waiting for vsync; off for now");
		_bfiRetryAt = SDL_GetTicks() + 5000;
		_bfiActive = false;
		_bfiPacer.reset(_bfiPlan);
	}
}

void OSystem_SDL3::setBfiGameplay(bool gameplay) {
	if (gameplay == _bfiGameplay)
		return;
	_bfiGameplay = gameplay;
	// Black frames start again with a lit refresh; the boost follows.
	_bfiPacer.reset(_bfiPlan);
}

void OSystem_SDL3::presentHeld() {
	present();
}

void OSystem_SDL3::destroyFilterTextures() {
	if (_scanTexture)
		SDL_DestroyTexture(_scanTexture);
	if (_lineTexture)
		SDL_DestroyTexture(_lineTexture);
	if (_maskTexture)
		SDL_DestroyTexture(_maskTexture);
	for (int i = 0; i < 4; i++) {
		if (_bloomTextures[i])
			SDL_DestroyTexture(_bloomTextures[i]);
		_bloomTextures[i] = nullptr;
	}
	_scanTexture = _lineTexture = _maskTexture = nullptr;
	_scanKey = _lineKey = _maskKey = -1;
	_bloomW = _bloomH = 0;
}

// Scanlines and CRT on the GPU: the same steps as applyScreenFilter() (the
// screenshot path), see FilterLook in platform/screen-filter.h.
void OSystem_SDL3::presentFiltered(const SDL_FRect &dst) {
	FilterLook look = screenFilterLook(activeScreenFilter(), _zoomScale16);
	const int n = look.prescale;
	const int pw = _screen.w * n, ph = _screen.h * n;
	if (!_prescaleTexture || _prescaleW != pw || _prescaleH != ph) {
		if (_prescaleTexture)
			SDL_DestroyTexture(_prescaleTexture);
		_prescaleTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, pw, ph);
		_prescaleW = pw;
		_prescaleH = ph;
	}
	if (!_prescaleTexture || !SDL_SetRenderTarget(_renderer, _prescaleTexture)) {
		drawScene(zoomFactor(), dst.x, dst.y);
		return;
	}
	SDL_SetTextureScaleMode(_prescaleTexture, SDL_SCALEMODE_LINEAR);

	// The game at n x, hard pixels, then the scanline rows multiplied in.
	SDL_RenderClear(_renderer);
	drawScene((float)n, 0.0f, 0.0f);
	if (look.scanlines) {
		const int key = n * 1000 + look.rows[n - 1];
		if (!_scanTexture || _scanKey != key) {
			if (_scanTexture)
				SDL_DestroyTexture(_scanTexture);
			_scanTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 1, n);
			if (_scanTexture) {
				uint32 rows[8];
				for (int k = 0; k < n; k++) {
					const uint32 v = (uint32)MIN(255, look.rows[k] * 255 / 256);
					rows[k] = 0xFF000000 | (v << 16) | (v << 8) | v;
				}
				SDL_UpdateTexture(_scanTexture, nullptr, rows, 4);
				SDL_SetTextureBlendMode(_scanTexture, SDL_BLENDMODE_MOD);
				SDL_SetTextureScaleMode(_scanTexture, SDL_SCALEMODE_NEAREST);
			}
			_scanKey = key;
		}
		if (_scanTexture)
			SDL_RenderTextureTiled(_renderer, _scanTexture, nullptr, 1.0f, nullptr);
	}

	// Bloom: the game at 1x (no scanlines), halved three times.
	if (look.bloom > 0) {
		if (!_bloomTextures[0] || _bloomW != _screen.w || _bloomH != _screen.h) {
			for (int i = 0; i < 4; i++) {
				if (_bloomTextures[i])
					SDL_DestroyTexture(_bloomTextures[i]);
				const int bw = MAX(_screen.w >> i, 1), bh = MAX(_screen.h >> i, 1);
				_bloomTextures[i] = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, bw, bh);
				if (_bloomTextures[i]) {
					SDL_SetTextureScaleMode(_bloomTextures[i], SDL_SCALEMODE_LINEAR);
					SDL_SetTextureBlendMode(_bloomTextures[i], SDL_BLENDMODE_NONE);
				}
			}
			_bloomW = _screen.w;
			_bloomH = _screen.h;
		}
		bool ok = _bloomTextures[3] && SDL_SetRenderTarget(_renderer, _bloomTextures[0]);
		if (ok) {
			SDL_RenderClear(_renderer);
			drawScene(1.0f, 0.0f, 0.0f);
			for (int i = 1; i < 4 && ok; i++) {
				SDL_SetTextureBlendMode(_bloomTextures[i - 1], SDL_BLENDMODE_NONE);
				SDL_SetTextureAlphaModFloat(_bloomTextures[i - 1], 1.0f);
				ok = SDL_SetRenderTarget(_renderer, _bloomTextures[i]) &&
				     SDL_RenderTexture(_renderer, _bloomTextures[i - 1], nullptr, nullptr);
			}
		}
		if (!ok)
			look.bloom = 0; // nothing to add
	}
	SDL_SetRenderTarget(_renderer, nullptr);

	// On screen: the picture, again at gain, times the grille, plus bloom.
	SDL_SetTextureBlendMode(_prescaleTexture, SDL_BLENDMODE_NONE);
	SDL_SetTextureAlphaModFloat(_prescaleTexture, 1.0f);
	SDL_RenderTexture(_renderer, _prescaleTexture, nullptr, &dst);
	if (look.gain > 0) {
		SDL_SetTextureBlendMode(_prescaleTexture, SDL_BLENDMODE_ADD);
		SDL_SetTextureAlphaModFloat(_prescaleTexture, look.gain / 256.0f);
		SDL_RenderTexture(_renderer, _prescaleTexture, nullptr, &dst);
		SDL_SetTextureBlendMode(_prescaleTexture, SDL_BLENDMODE_NONE);
		SDL_SetTextureAlphaModFloat(_prescaleTexture, 1.0f);
	}
	if (look.screenRows) {
		// Between whole zooms the scanlines are a wave worked out for each
		// screen row, stretched across the game area (one texel per row).
		const int rh = (int)dst.h;
		const int key = (look.scale16 * 8192 + rh) * 256 + look.lineDepth;
		if (!_lineTexture || _lineKey != key) {
			if (_lineTexture)
				SDL_DestroyTexture(_lineTexture);
			_lineTexture = rh > 0 ? SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 1, rh) : nullptr;
			if (_lineTexture) {
				Common::Array<uint32> rows(rh);
				for (int y = 0; y < rh; y++) {
					const uint32 v = (uint32)MIN(255, screenFilterRowLight(look, y) * 255 / 256);
					rows[y] = 0xFF000000 | (v << 16) | (v << 8) | v;
				}
				SDL_UpdateTexture(_lineTexture, nullptr, rows.data(), 4);
				SDL_SetTextureBlendMode(_lineTexture, SDL_BLENDMODE_MOD);
				SDL_SetTextureScaleMode(_lineTexture, SDL_SCALEMODE_NEAREST);
			}
			_lineKey = key;
		}
		if (_lineTexture)
			SDL_RenderTexture(_renderer, _lineTexture, nullptr, &dst);
	}
	if (look.grille) {
		const int key = (int)(look.mask[0] & 0xFF);
		if (!_maskTexture || _maskKey != key) {
			if (_maskTexture)
				SDL_DestroyTexture(_maskTexture);
			_maskTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 3, 1);
			if (_maskTexture) {
				SDL_UpdateTexture(_maskTexture, nullptr, look.mask, 3 * 4);
				SDL_SetTextureBlendMode(_maskTexture, SDL_BLENDMODE_MOD);
				SDL_SetTextureScaleMode(_maskTexture, SDL_SCALEMODE_NEAREST);
			}
			_maskKey = key;
		}
		if (_maskTexture)
			SDL_RenderTextureTiled(_renderer, _maskTexture, nullptr, 1.0f, &dst);
	}
	if (look.bloom > 0) {
		for (int i = 2; i < 4; i++) {
			SDL_SetTextureBlendMode(_bloomTextures[i], SDL_BLENDMODE_ADD);
			SDL_SetTextureAlphaModFloat(_bloomTextures[i], look.bloom / 2 / 256.0f);
			SDL_RenderTexture(_renderer, _bloomTextures[i], nullptr, &dst);
		}
	}
}

bool OSystem_SDL3::writeScreenshot(const Common::Path &path) {
	if (!_screen.getPixels())
		return false;
	convertScreen();
	// The picture as it is on screen: zoomed, with any border.
	Graphics::Surface zoomed;
	zoomed.create(_outW, _outH, kTextureFormat);
	if (_outW != _screen.w || _outH != _screen.h) {
		scaleToOutput(_converted, zoomed);
	} else {
		for (int y = 0; y < _outH; y++)
			memcpy(zoomed.getBasePtr(0, y), _converted.getBasePtr(0, y), _outW * 4);
	}
	{
		const SDL_FRect r = gameRect();
		compositeHudImages(zoomed, (int)r.x, (int)r.y);
	}
	const Graphics::Surface *shot = &zoomed;
	Common::DumpFile out;
	bool ok = out.open(path, true);
	if (ok) {
		Common::String name = path.baseName();
		name.toLowercase();
#ifdef USE_PNG
		if (name.hasSuffix(".png"))
			ok = Image::writePNG(out, *shot);
		else
#endif
			ok = Image::writeBMP(out, *shot);
	}
	zoomed.free();
	return ok;
}

// One axis of the zoom: for each output pixel, the two source pixels it
// blends and the weight (0-256) of the second. This is the same sampling
// present() does on the GPU: nearest at whole steps, sharp bilinear at half
// steps (linear sampling of the source scaled up n times), plain bilinear
// when smooth scaling is on (n = 1).
struct AxisTap {
	int a, b, w;
};

static void zoomAxis(int srcLen, int dstLen, float zoom, int n, Common::Array<AxisTap> &taps) {
	taps.resize(dstLen);
	for (int u = 0; u < dstLen; u++) {
		const double p = (u + 0.5) * n / zoom - 0.5;
		const int k0 = (int)floor(p);
		const int w = (int)((p - k0) * 256.0 + 0.5);
		// Prescaled texel k is source pixel floor(k / n).
		auto src = [&](int k) { return CLIP<int>(k >= 0 ? k / n : -((-k + n - 1) / n), 0, srcLen - 1); };
		taps[u].a = src(k0);
		taps[u].b = src(k0 + 1);
		taps[u].w = w;
	}
}

static inline uint32 lerpPixel(uint32 x, uint32 y, int w) {
	if (w <= 0 || x == y)
		return x;
	if (w >= 256)
		return y;
	const uint32 rb = ((x & 0xFF00FF) * (256 - w) + (y & 0xFF00FF) * w) >> 8;
	const uint32 ag = (((x >> 8) & 0xFF00FF) * (256 - w) + ((y >> 8) & 0xFF00FF) * w) >> 8;
	return (rb & 0xFF00FF) | ((ag & 0xFF00FF) << 8);
}

void OSystem_SDL3::scaleToOutput(const Graphics::Surface &src, Graphics::Surface &dst) const {
	memset(dst.getPixels(), 0, dst.pitch * dst.h);
	for (int y = 0; y < dst.h; y++) {
		uint32 *row = (uint32 *)dst.getBasePtr(0, y);
		for (int x = 0; x < dst.w; x++)
			row[x] = 0xFF000000;
	}
	const SDL_FRect r = gameRect();
	const int rx = (int)r.x, ry = (int)r.y, rw = (int)r.w, rh = (int)r.h;
	if (activeScreenFilter() >= kFilterScanlines) {
		applyScreenFilter(screenFilterLook(activeScreenFilter(), _zoomScale16), src, dst, rx, ry, rw, rh);
		return;
	}
	const float zoom = zoomFactor();
	const int n = _screenFilter == kFilterSmooth ? 1 : (_zoomScale16 + kScaleOne - 1) / kScaleOne;
	Common::Array<AxisTap> tx, ty;
	zoomAxis(src.w, rw, zoom, n, tx);
	zoomAxis(src.h, rh, zoom, n, ty);
	for (int y = 0; y < rh; y++) {
		if (ry + y < 0 || ry + y >= dst.h)
			continue;
		const uint32 *s0 = (const uint32 *)src.getBasePtr(0, ty[y].a);
		const uint32 *s1 = (const uint32 *)src.getBasePtr(0, ty[y].b);
		uint32 *out = (uint32 *)dst.getBasePtr(0, ry + y);
		for (int x = 0; x < rw; x++) {
			if (rx + x < 0 || rx + x >= dst.w)
				continue;
			const AxisTap &t = tx[x];
			const uint32 top = lerpPixel(s0[t.a], s0[t.b], t.w);
			const uint32 bot = lerpPixel(s1[t.a], s1[t.b], t.w);
			out[rx + x] = lerpPixel(top, bot, ty[y].w) | 0xFF000000;
		}
	}
}

void OSystem_SDL3::saveScreenshot() {
	Common::Path dir = _options.screenshotDir.empty() ? _prefDir.join("screenshots")
	                                                   : Common::Path(_options.screenshotDir, Common::Path::kNativeSeparator);
	if (!Common::FSNode(dir).exists())
		Common::FSNode(dir).createDirectory();
	Common::Path file = dir.join(Common::String::format("templar-%05u.png", _frameCount));
	if (writeScreenshot(file))
		debug("Saved screenshot %s", file.toString(Common::Path::kNativeSeparator).c_str());
}

// ---------------------------------------------------------------------------
// Overlay
// ---------------------------------------------------------------------------

Graphics::PixelFormat OSystem_SDL3::getOverlayFormat() const {
	return kTextureFormat;
}

void OSystem_SDL3::clearOverlay() {
	if (_overlay.getPixels())
		memset(_overlay.getPixels(), 0, _overlay.pitch * _overlay.h);
	_overlayDirty = true;
}

void OSystem_SDL3::grabOverlay(Graphics::Surface &surface) {
	surface.copyFrom(_overlay);
}

void OSystem_SDL3::copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) {
	_overlay.copyRectToSurface(buf, pitch, x, y, w, h);
	_overlayDirty = true;
}

// ---------------------------------------------------------------------------
// Mouse cursor
// ---------------------------------------------------------------------------

void OSystem_SDL3::noteMouseActivity(const Common::Event &event, bool fromTouch) {
	switch (event.type) {
	case Common::EVENT_MOUSEMOVE:
	case Common::EVENT_LBUTTONDOWN:
	case Common::EVENT_RBUTTONDOWN:
	case Common::EVENT_MBUTTONDOWN:
	case Common::EVENT_WHEELUP:
	case Common::EVENT_WHEELDOWN:
		if (fromTouch) {
			_mouseActive = false;
		} else {
			_mouseActive = true;
			_mouseActiveAt = getMillis();
		}
		break;
	case Common::EVENT_JOYBUTTON_DOWN:
		_mouseActive = false;
		break;
	case Common::EVENT_JOYAXIS_MOTION:
		if (ABS<int>(event.joystick.position) > Common::JOYAXIS_MAX / 2)
			_mouseActive = false;
		break;
	default:
		break;
	}
}

bool OSystem_SDL3::cursorShown() {
	if (!_cursorVisible || !_mouseActive)
		return false;
	if (getMillis() - _mouseActiveAt >= kMouseIdleHideMs) {
		_mouseActive = false;
		return false;
	}
	return true;
}

bool OSystem_SDL3::showMouse(bool visible) {
	bool last = _cursorVisible;
	_cursorVisible = visible;
	return last;
}

void OSystem_SDL3::setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor,
                                  const Graphics::PixelFormat *format, const byte *mask, frac_t scaleX, frac_t scaleY) {
	_cursorFormat = format ? *format : Graphics::PixelFormat::createFormatCLUT8();
	_cursorSrc.free();
	if (w == 0 || h == 0 || !buf)
		return;
	_cursorSrc.create(w, h, _cursorFormat);
	_cursorSrc.copyRectToSurface(buf, w * _cursorFormat.bytesPerPixel, 0, 0, w, h);
	_cursorHasMask = mask != nullptr;
	if (mask)
		_cursorMask = Common::Array<byte>(mask, w * h);
	_cursorKeyColor = keycolor;
	_cursorHotX = hotspotX;
	_cursorHotY = hotspotY;
	_cursorDirty = true;
}

void OSystem_SDL3::setCursorPalette(const byte *colors, uint start, uint num) {
	memcpy(_cursorPalette + start * 3, colors, num * 3);
	_cursorPaletteEnabled = true;
	_cursorDirty = true;
}

void OSystem_SDL3::rebuildCursorTexture() {
	_cursorDirty = false;
	if (_cursorTexture) {
		SDL_DestroyTexture(_cursorTexture);
		_cursorTexture = nullptr;
	}
	const int w = _cursorSrc.w, h = _cursorSrc.h;
	Graphics::Surface argb;
	argb.create(w, h, kTextureFormat);

	const byte *pal = _cursorPaletteEnabled ? _cursorPalette : _palette;
	for (int y = 0; y < h; y++) {
		uint32 *dst = (uint32 *)argb.getBasePtr(0, y);
		for (int x = 0; x < w; x++) {
			uint32 out;
			uint32 raw;
			if (_cursorFormat.isCLUT8()) {
				raw = *(const byte *)_cursorSrc.getBasePtr(x, y);
				const byte *c = pal + raw * 3;
				out = 0xFF000000 | (c[0] << 16) | (c[1] << 8) | c[2];
			} else {
				const byte *p = (const byte *)_cursorSrc.getBasePtr(x, y);
				switch (_cursorFormat.bytesPerPixel) {
				case 2: raw = *(const uint16 *)p; break;
				case 4: raw = *(const uint32 *)p; break;
				default: raw = 0; break;
				}
				uint8 a, r, g, b;
				_cursorFormat.colorToARGB(raw, a, r, g, b);
				if (_cursorFormat.aBits() == 0)
					a = 0xFF;
				out = (a << 24) | (r << 16) | (g << 8) | b;
			}

			bool transparent;
			if (_cursorHasMask)
				transparent = _cursorMask[y * w + x] == kCursorMaskTransparent;
			else
				transparent = raw == _cursorKeyColor;
			dst[x] = transparent ? 0 : out;
		}
	}

	_cursorTexture = SDL_CreateTexture(_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
	if (_cursorTexture) {
		SDL_UpdateTexture(_cursorTexture, nullptr, argb.getPixels(), argb.pitch);
		SDL_SetTextureBlendMode(_cursorTexture, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(_cursorTexture, SDL_SCALEMODE_NEAREST);
	}
	argb.free();
}

bool OSystem_SDL3::lockMouse(bool lock) {
	return _window && SDL_SetWindowRelativeMouseMode(_window, lock);
}

void OSystem_SDL3::toWindowCoords(int gx, int gy, float &wx, float &wy) const {
	const SDL_FRect r = gameRect();
	const float zoom = zoomFactor();
	float density = _window ? SDL_GetWindowPixelDensity(_window) : 1.0f;
	if (density <= 0.0f)
		density = 1.0f;
	wx = (r.x + (gx + 0.5f) * zoom) / density;
	wy = (r.y + (gy + 0.5f) * zoom) / density;
}

void OSystem_SDL3::fromWindowCoords(float wx, float wy, int &gx, int &gy) const {
	const SDL_FRect r = gameRect();
	const float zoom = zoomFactor();
	float density = _window ? SDL_GetWindowPixelDensity(_window) : 1.0f;
	if (density <= 0.0f)
		density = 1.0f;
	gx = CLIP<int>((int)floorf((wx * density - r.x) / zoom), 0, MAX<int>(_screen.w - 1, 0));
	gy = CLIP<int>((int)floorf((wy * density - r.y) / zoom), 0, MAX<int>(_screen.h - 1, 0));
}

void OSystem_SDL3::warpMouse(int x, int y) {
	_mouseX = x;
	_mouseY = y;
	if (_window && !_options.headless && SDL_GetMouseFocus() == _window) {
		float wx, wy;
		toWindowCoords(x, y, wx, wy);
		SDL_WarpMouseInWindow(_window, wx, wy);
	}
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

Common::HardwareInputSet *OSystem_SDL3::getHardwareInputSet() {
	// The keymapper takes ownership of the returned set.
	Common::CompositeHardwareInputSet *set = new Common::CompositeHardwareInputSet();
	set->addHardwareInputSet(new Common::MouseHardwareInputSet(Common::defaultMouseButtons));
	set->addHardwareInputSet(new Common::KeyboardHardwareInputSet(Common::defaultKeys, Common::defaultModifiers));
	set->addHardwareInputSet(new Common::JoystickHardwareInputSet(Common::defaultJoystickButtons, Common::defaultJoystickAxes));
	return set;
}

// Remember which kind of controller is in use so the menus can show its
// button art.
static void notePadStyle(SDL_JoystickID id) {
	switch (SDL_GetGamepadTypeForID(id)) {
	case SDL_GAMEPAD_TYPE_PS3:
	case SDL_GAMEPAD_TYPE_PS4:
	case SDL_GAMEPAD_TYPE_PS5:
		g_detectedPadStyle = kPadPlayStation;
		break;
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
		g_detectedPadStyle = kPadNintendo;
		break;
	default:
		g_detectedPadStyle = kPadXbox;
		break;
	}
}

static int sdlPadButtonToCommon(int b) {
	switch (b) {
	case SDL_GAMEPAD_BUTTON_SOUTH: return Common::JOYSTICK_BUTTON_A;
	case SDL_GAMEPAD_BUTTON_EAST: return Common::JOYSTICK_BUTTON_B;
	case SDL_GAMEPAD_BUTTON_WEST: return Common::JOYSTICK_BUTTON_X;
	case SDL_GAMEPAD_BUTTON_NORTH: return Common::JOYSTICK_BUTTON_Y;
	case SDL_GAMEPAD_BUTTON_BACK: return Common::JOYSTICK_BUTTON_BACK;
	case SDL_GAMEPAD_BUTTON_GUIDE: return Common::JOYSTICK_BUTTON_GUIDE;
	case SDL_GAMEPAD_BUTTON_START: return Common::JOYSTICK_BUTTON_START;
	case SDL_GAMEPAD_BUTTON_LEFT_STICK: return Common::JOYSTICK_BUTTON_LEFT_STICK;
	case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return Common::JOYSTICK_BUTTON_RIGHT_STICK;
	case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return Common::JOYSTICK_BUTTON_LEFT_SHOULDER;
	case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return Common::JOYSTICK_BUTTON_RIGHT_SHOULDER;
	case SDL_GAMEPAD_BUTTON_DPAD_UP: return Common::JOYSTICK_BUTTON_DPAD_UP;
	case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return Common::JOYSTICK_BUTTON_DPAD_DOWN;
	case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Common::JOYSTICK_BUTTON_DPAD_LEFT;
	case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Common::JOYSTICK_BUTTON_DPAD_RIGHT;
	default: return Common::JOYSTICK_BUTTON_INVALID;
	}
}

static int sdlPadAxisToCommon(int a) {
	switch (a) {
	case SDL_GAMEPAD_AXIS_LEFTX: return Common::JOYSTICK_AXIS_LEFT_STICK_X;
	case SDL_GAMEPAD_AXIS_LEFTY: return Common::JOYSTICK_AXIS_LEFT_STICK_Y;
	case SDL_GAMEPAD_AXIS_RIGHTX: return Common::JOYSTICK_AXIS_RIGHT_STICK_X;
	case SDL_GAMEPAD_AXIS_RIGHTY: return Common::JOYSTICK_AXIS_RIGHT_STICK_Y;
	case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return Common::JOYSTICK_AXIS_LEFT_TRIGGER;
	case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return Common::JOYSTICK_AXIS_RIGHT_TRIGGER;
	default: return -1;
	}
}

void OSystem_SDL3::fillKeyEvent(const SDL_Event &ev, Common::Event &event) {
	event.kbd.keycode = sdlKeyToCommon(ev.key.key);
	event.kbd.flags = sdlModToCommon(ev.key.mod);
	event.kbd.ascii = keyToAscii(event.kbd.keycode, event.kbd.flags);
	event.kbdRepeat = ev.key.repeat;
}

bool OSystem_SDL3::translateEvent(const SDL_Event &evIn, Common::Event &event) {
	SDL_Event ev = evIn;
	switch (ev.type) {
	case SDL_EVENT_QUIT:
		event.type = Common::EVENT_QUIT;
		return true;

	case SDL_EVENT_WILL_ENTER_BACKGROUND:
		// Android may stop the app once it's in the background: keep the
		// player's progress in the rotating autosaves (src/game/autosave.h),
		// and open the game menu so the player comes back to a paused game
		// (src/game/app-pause.h).
		appEnteringBackground();
		setInBackground(true);
		return false;

	case SDL_EVENT_DID_ENTER_FOREGROUND:
		setInBackground(false);
		return false;

	case SDL_EVENT_KEY_DOWN:
		// Android's back button (and gesture) acts as Escape.
		if (ev.key.key == SDLK_AC_BACK)
			ev.key.key = SDLK_ESCAPE;
		// Alt+Enter toggles fullscreen, handled here rather than by the engine.
		if (ev.key.key == SDLK_RETURN && (ev.key.mod & SDL_KMOD_ALT)) {
			if (!ev.key.repeat)
				setFeatureState(kFeatureFullscreenMode, !_fullscreen);
			return false;
		}
		event.type = Common::EVENT_KEYDOWN;
		fillKeyEvent(ev, event);
		return true;

	case SDL_EVENT_KEY_UP:
		if (ev.key.key == SDLK_AC_BACK)
			ev.key.key = SDLK_ESCAPE;
		event.type = Common::EVENT_KEYUP;
		fillKeyEvent(ev, event);
		return true;

	case SDL_EVENT_MOUSE_MOTION: {
		fromWindowCoords(ev.motion.x, ev.motion.y, _mouseX, _mouseY);
		event.type = Common::EVENT_MOUSEMOVE;
		event.mouse = Common::Point(_mouseX, _mouseY);
		float density = SDL_GetWindowPixelDensity(_window);
		const float k = (density > 0.0f ? density : 1.0f) / zoomFactor();
		event.relMouse = Common::Point((int16)(ev.motion.xrel * k), (int16)(ev.motion.yrel * k));
		return true;
	}

	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP: {
		const bool down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
		fromWindowCoords(ev.button.x, ev.button.y, _mouseX, _mouseY);
		event.mouse = Common::Point(_mouseX, _mouseY);
		switch (ev.button.button) {
		case SDL_BUTTON_LEFT:   event.type = down ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP; break;
		case SDL_BUTTON_RIGHT:  event.type = down ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP; break;
		case SDL_BUTTON_MIDDLE: event.type = down ? Common::EVENT_MBUTTONDOWN : Common::EVENT_MBUTTONUP; break;
		case SDL_BUTTON_X1:     event.type = down ? Common::EVENT_X1BUTTONDOWN : Common::EVENT_X1BUTTONUP; break;
		case SDL_BUTTON_X2:     event.type = down ? Common::EVENT_X2BUTTONDOWN : Common::EVENT_X2BUTTONUP; break;
		default: return false;
		}
		return true;
	}

	case SDL_EVENT_MOUSE_WHEEL:
		if (ev.wheel.y == 0)
			return false;
		event.type = ev.wheel.y > 0 ? Common::EVENT_WHEELUP : Common::EVENT_WHEELDOWN;
		event.mouse = Common::Point(_mouseX, _mouseY);
		return true;

	case SDL_EVENT_GAMEPAD_ADDED:
		if (SDL_Gamepad *pad = SDL_OpenGamepad(ev.gdevice.which)) {
			debug("Controller connected: %s", SDL_GetGamepadName(pad));
			notePadStyle(ev.gdevice.which);
		}
		return false;

	case SDL_EVENT_GAMEPAD_REMOVED:
		if (SDL_Gamepad *pad = SDL_GetGamepadFromID(ev.gdevice.which)) {
			debug("Controller disconnected: %s", SDL_GetGamepadName(pad));
			SDL_CloseGamepad(pad);
		}
		return false;

	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_UP: {
		if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
			notePadStyle(ev.gbutton.which);
		int b = sdlPadButtonToCommon(ev.gbutton.button);
		if (b == Common::JOYSTICK_BUTTON_INVALID)
			return false;
		event.type = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? Common::EVENT_JOYBUTTON_DOWN : Common::EVENT_JOYBUTTON_UP;
		event.joystick.button = (byte)b;
		return true;
	}

	case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
		int a = sdlPadAxisToCommon(ev.gaxis.axis);
		if (a < 0)
			return false;
		event.type = Common::EVENT_JOYAXIS_MOTION;
		event.joystick.axis = (byte)a;
		event.joystick.position = CLIP<int>(ev.gaxis.value, -Common::JOYAXIS_MAX, Common::JOYAXIS_MAX);
		return true;
	}

	case SDL_EVENT_WINDOW_FOCUS_LOST:
		appFocusLost();
		event.type = Common::EVENT_FOCUS_LOST;
		return true;

	case SDL_EVENT_WINDOW_FOCUS_GAINED:
		event.type = Common::EVENT_FOCUS_GAINED;
		return true;

	case SDL_EVENT_WINDOW_EXPOSED:
		_screenDirty = true;
		return false;

	case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
		refreshBfi(); // a new refresh rate
		return false;

	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
	case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
	case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
		// A new window size or display: new game size (and auto zoom).
		updateLayout();
		refreshBfi();
		return false;

	default:
		return false;
	}
}

static void noteInputDevice(const Common::Event &event) {
	switch (event.type) {
	case Common::EVENT_JOYBUTTON_DOWN:
		g_lastInputWasPad = true;
		break;
	case Common::EVENT_JOYAXIS_MOTION:
		if (ABS<int>(event.joystick.position) > Common::JOYAXIS_MAX / 2)
			g_lastInputWasPad = true;
		break;
	case Common::EVENT_KEYDOWN:
	case Common::EVENT_LBUTTONDOWN:
	case Common::EVENT_RBUTTONDOWN:
		g_lastInputWasPad = false;
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// Held keys and pad buttons (the usecode key check, CRUSADER.EXE 1478:31a2)
// ---------------------------------------------------------------------------

static Common::Array<uint32> g_held;

void noteHeldInput(const Common::Event &event) {
	uint32 id;
	bool down;
	switch (event.type) {
	case Common::EVENT_KEYDOWN:
	case Common::EVENT_KEYUP:
		id = 0x10000 | (event.kbd.keycode & 0xffff);
		down = event.type == Common::EVENT_KEYDOWN;
		break;
	case Common::EVENT_JOYBUTTON_DOWN:
	case Common::EVENT_JOYBUTTON_UP:
		id = 0x20000 | event.joystick.button;
		down = event.type == Common::EVENT_JOYBUTTON_DOWN;
		break;
	case Common::EVENT_FOCUS_LOST:
		g_held.clear(); // the key ups go elsewhere now
		return;
	default:
		return;
	}
	for (uint i = 0; i < g_held.size(); i++) {
		if (g_held[i] == id) {
			if (!down)
				g_held.remove_at(i);
			return;
		}
	}
	if (down)
		g_held.push_back(id);
}

unsigned heldInputCount() {
	return g_held.size();
}

static bool g_capsLock = false;

void noteCapsLock(const Common::Event &event, bool fromScript) {
	if (event.type != Common::EVENT_KEYDOWN && event.type != Common::EVENT_KEYUP)
		return;
	if (fromScript) {
		if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_CAPSLOCK)
			g_capsLock = !g_capsLock;
	} else {
		g_capsLock = (event.kbd.flags & Common::KBD_CAPS) != 0;
	}
}

bool capsLockOn() {
	return g_capsLock;
}

bool OSystem_SDL3::pollEvent(Common::Event &event) {
	((DefaultTimerManager *)_timerManager)->checkTimers();

	if (_script)
		_script->pump(_frameCount, getMillis(), _pendingEvents);

	if (!_pendingEvents.empty()) {
		event = _pendingEvents.pop();
		Templar::noteHeldInput(event);
		Templar::noteCapsLock(event, true);
		noteInputDevice(event);
		noteMouseActivity(event, false);
		noteUserInput(event);
		if (event.type == Common::EVENT_MOUSEMOVE || (event.type >= Common::EVENT_LBUTTONDOWN && event.type <= Common::EVENT_MBUTTONUP)) {
			_mouseX = event.mouse.x;
			_mouseY = event.mouse.y;
		}
		return true;
	}

	SDL_Event ev;
	while (SDL_PollEvent(&ev)) {
		if (_touch && _touch->handleEvent(ev))
			continue;
		_lastEventFromTouch = (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which == SDL_TOUCH_MOUSEID) ||
		                      ((ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
		                       ev.button.which == SDL_TOUCH_MOUSEID) ||
		                      (ev.type == SDL_EVENT_MOUSE_WHEEL && ev.wheel.which == SDL_TOUCH_MOUSEID);
		if (translateEvent(ev, event)) {
			// While replaying a script, real input is ignored (except quitting).
			if (_script && _script->isPlaying() && event.type != Common::EVENT_QUIT)
				continue;
			if (_script)
				_script->record(_frameCount, event);
			Templar::noteHeldInput(event);
			Templar::noteCapsLock(event, false);
			noteInputDevice(event);
			noteMouseActivity(event, _lastEventFromTouch);
			noteUserInput(event);
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// Screen sleep and the background (battery)
// ---------------------------------------------------------------------------

// Set while the app is in the background; read by the timer thread.
static SDL_AtomicInt g_inBackground;

void OSystem_SDL3::noteUserInput(const Common::Event &event) {
	switch (event.type) {
	case Common::EVENT_JOYAXIS_MOTION:
		// Stick drift and resting triggers aren't the player.
		if (ABS<int>(event.joystick.position) <= Common::JOYAXIS_MAX / 2)
			return;
		break;
	case Common::EVENT_KEYDOWN:
	case Common::EVENT_KEYUP:
	case Common::EVENT_MOUSEMOVE:
	case Common::EVENT_LBUTTONDOWN:
	case Common::EVENT_RBUTTONDOWN:
	case Common::EVENT_MBUTTONDOWN:
	case Common::EVENT_WHEELUP:
	case Common::EVENT_WHEELDOWN:
	case Common::EVENT_X1BUTTONDOWN:
	case Common::EVENT_X2BUTTONDOWN:
	case Common::EVENT_JOYBUTTON_DOWN:
	case Common::EVENT_JOYBUTTON_UP:
		break;
	default:
		return;
	}
	_lastInputAt = getMillis();
	if (_screenSleepAllowed) {
		_screenSleepAllowed = false;
		SDL_DisableScreenSaver();
		logEvent("screen kept awake");
	}
}

void OSystem_SDL3::updateScreenSleep() {
	if (_screenSleepAllowed)
		return;
	const int minutes = ConfMan.getInt("idle_screen_sleep");
	if (minutes <= 0)
		return;
	if (getMillis() - _lastInputAt < (uint32)minutes * 60000u)
		return;
	_screenSleepAllowed = true;
	SDL_EnableScreenSaver();
	logEvent("screen may sleep (no input for %d min)", minutes);
}

void OSystem_SDL3::setInBackground(bool background) {
	if ((SDL_GetAtomicInt(&g_inBackground) != 0) == background)
		return;
	SDL_SetAtomicInt(&g_inBackground, background ? 1 : 0);
	// SDL pauses the audio device itself when Android pauses the app; pausing
	// it here too keeps the mixer quiet whatever the platform does.
	if (_audioStream) {
		if (background)
			SDL_PauseAudioStreamDevice(_audioStream);
		else
			SDL_ResumeAudioStreamDevice(_audioStream);
	}
	if (!background) {
		// Back in front: the player is here, keep the screen on again.
		_lastInputAt = getMillis();
		if (_screenSleepAllowed) {
			_screenSleepAllowed = false;
			SDL_DisableScreenSaver();
		}
	}
}

// ---------------------------------------------------------------------------
// Time, threads, audio
// ---------------------------------------------------------------------------

uint32 OSystem_SDL3::getMillis(bool skipRecord) {
	if (_options.virtualTime)
		return (uint32)_virtualMillis;
	return (uint32)(SDL_GetTicks() - _startTicks);
}

void OSystem_SDL3::delayMillis(uint msecs) {
	if (_options.virtualTime) {
		_virtualMillis += msecs;
		return;
	}
	SDL_Delay(msecs);
}

void OSystem_SDL3::getTimeAndDate(TimeDate &td, bool skipRecord) const {
	time_t now = time(nullptr);
	struct tm t;
#ifdef WIN32
	localtime_s(&t, &now);
#else
	localtime_r(&now, &t);
#endif
	td.tm_sec = t.tm_sec;
	td.tm_min = t.tm_min;
	td.tm_hour = t.tm_hour;
	td.tm_mday = t.tm_mday;
	td.tm_mon = t.tm_mon;
	td.tm_year = t.tm_year;
	td.tm_wday = t.tm_wday;
}

unsigned int OSystem_SDL3::timerCallback(void *userdata, unsigned int timerID, unsigned int interval) {
	OSystem_SDL3 *sys = (OSystem_SDL3 *)userdata;
	// Nothing runs while the app is in the background (Android), so the
	// device can sleep.
	if (SDL_GetAtomicInt(&g_inBackground))
		return interval;
	if (sys->_timerManager)
		((DefaultTimerManager *)sys->_timerManager)->handler();
	return interval;
}

void OSystem_SDL3::audioCallback(void *userdata, SDL_AudioStream *stream, int additional, int total) {
	OSystem_SDL3 *sys = (OSystem_SDL3 *)userdata;
	if (additional <= 0)
		return;
	additional &= ~7; // whole stereo float frames
	const int samples = additional / sizeof(float);
	if (sys->_audioBuffer.size() < (uint)additional)
		sys->_audioBuffer.resize(additional);
	if (sys->_mixBuffer.size() < (uint)samples)
		sys->_mixBuffer.resize(samples);
	int32 *mix = sys->_mixBuffer.data();
	// The mixer returns 0 without touching the buffer when nothing played.
	if (sys->_mixer->mixCallback((byte *)mix, samples * sizeof(int32)) == 0)
		memset(mix, 0, samples * sizeof(int32));
	Templar::mixToFloat(mix, (float *)sys->_audioBuffer.data(), samples);
	SDL_PutAudioStreamData(stream, sys->_audioBuffer.data(), additional);
}

Common::MutexInternal *OSystem_SDL3::createMutex() {
	return new SdlMutex();
}

Audio::Mixer *OSystem_SDL3::getMixer() {
	return _mixer;
}

void OSystem_SDL3::quit() {
	delete this;
	exit(0);
}

void OSystem_SDL3::setWindowCaption(const Common::U32String &caption) {
	_caption = caption.encode();
	if (_window)
		SDL_SetWindowTitle(_window, _caption.c_str());
}

void OSystem_SDL3::displayMessageOnOSD(const Common::U32String &msg) {
	// No on-screen display yet; keep the message in the log.
	debug(1, "OSD: %s", msg.encode().c_str());
}

// ---------------------------------------------------------------------------
// Files, logging, clipboard
// ---------------------------------------------------------------------------

Common::Path OSystem_SDL3::getDefaultConfigFileName() {
	// Templar's own settings live in templar.ini (see settings.cpp); ScummVM's
	// config manager keeps its state in the cache folder.
	return _prefDir.join("cache").join("engine.ini");
}

Common::Path OSystem_SDL3::getDefaultLogFileName() {
	return _prefDir.join("logs").join("templar.log");
}

void OSystem_SDL3::logMessage(LogMessageType::Type type, const char *message) {
#ifdef __ANDROID__
	__android_log_write(type == LogMessageType::kError ? ANDROID_LOG_ERROR :
	                    type == LogMessageType::kWarning ? ANDROID_LOG_WARN : ANDROID_LOG_INFO,
	                    "Templar", message);
#endif
	FILE *out = (type == LogMessageType::kInfo || type == LogMessageType::kDebug) ? stdout : stderr;
	fputs(message, out);
	fflush(out);
	if (_logFile) {
		fputs(message, _logFile);
		fflush(_logFile);
	}
}

void OSystem_SDL3::openLogFile() {
	// logs/templar-YYYYMMDD-HHMMSS-<pid-ish>.log, keeping the newest few runs.
	Common::FSNode logDir(_prefDir.join("logs"));
	if (!logDir.exists())
		logDir.createDirectory();

	Common::FSList files;
	if (logDir.getChildren(files, Common::FSNode::kListFilesOnly)) {
		Common::Array<Common::String> logs;
		for (const auto &f : files) {
			Common::String n = f.getName();
			if (n.hasPrefix("templar-") && n.hasSuffix(".log"))
				logs.push_back(n);
		}
		Common::sort(logs.begin(), logs.end());
		const uint keep = 4; // plus the one about to be created
		for (uint i = 0; i + keep < logs.size(); i++) {
			Common::String p = logDir.getChild(logs[i]).getPath().toString(Common::Path::kNativeSeparator);
			remove(p.c_str());
		}
	}

	TimeDate td;
	getTimeAndDate(td);
	Common::String name = Common::String::format("templar-%04d%02d%02d-%02d%02d%02d-%04x.log",
		td.tm_year + 1900, td.tm_mon + 1, td.tm_mday, td.tm_hour, td.tm_min, td.tm_sec,
		(uint)(SDL_GetTicksNS() & 0xFFFF));
	Common::String path = logDir.getChild(name).getPath().toString(Common::Path::kNativeSeparator);
	_logFile = fopen(path.c_str(), "w");
}

void OSystem_SDL3::messageBox(LogMessageType::Type type, const char *message) {
	if (_options.headless || _options.underLauncher)
		return;
	SDL_ShowSimpleMessageBox(type == LogMessageType::kError ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_WARNING,
	                         "Templar: No Misgivings", message, _window);
}

void OSystem_SDL3::addSysArchivesToSearchSet(Common::SearchSet &s, int priority) {
	// ultima8.dat and other support files sit next to the executable.
	const char *base = SDL_GetBasePath();
	if (base) {
		Common::FSNode dir(Common::Path(base, Common::Path::kNativeSeparator));
		if (dir.exists())
			s.addDirectory("templar-base", dir, priority);
	}
	// Support files copied out of an Android APK (platform/android.h).
	Common::FSNode support(_prefDir.join("support"));
	if (support.isDirectory())
		s.addDirectory("templar-support", support, priority);
	Common::FSNode cwd(".");
	if (cwd.exists())
		s.addDirectory("templar-cwd", cwd, priority - 1);
}

bool OSystem_SDL3::hasTextInClipboard() {
	return SDL_HasClipboardText();
}

Common::U32String OSystem_SDL3::getTextFromClipboard() {
	char *text = SDL_GetClipboardText();
	Common::U32String result = text ? Common::U32String(text, Common::kUtf8) : Common::U32String();
	SDL_free(text);
	return result;
}

bool OSystem_SDL3::setTextInClipboard(const Common::U32String &text) {
	return SDL_SetClipboardText(text.encode(Common::kUtf8).c_str());
}

bool OSystem_SDL3::openUrl(const Common::String &url) {
	return SDL_OpenURL(url.c_str());
}

// ---------------------------------------------------------------------------
// Display state for the engine and the menus (platform/zoom.h)
// ---------------------------------------------------------------------------

static OSystem_SDL3 *sdlSystem() {
	return static_cast<OSystem_SDL3 *>(g_system);
}

void displayGameViewSize(int &w, int &h) { sdlSystem()->getGameViewSize(w, h); }
void displayOutputSize(int &w, int &h) { sdlSystem()->getOutputSize(w, h); }
int displayZoomSetting() { return sdlSystem()->getZoomSetting(); }
int displayZoomScale16() { return sdlSystem()->getZoomScale16(); }
int displayOriginalScale16() { return sdlSystem()->getOriginalScale16(); }
int displayMaxZoomSetting() { return sdlSystem()->getMaxZoomSetting(); }
int displayMinZoomSetting() { return sdlSystem()->getMinZoomSetting(); }
void displaySetMenuOpen(bool open) { sdlSystem()->setMenuOpen(open); }
int displayScreenFilter() { return sdlSystem()->getScreenFilter(); }
void displaySetScreenFilter(int filter) { sdlSystem()->setScreenFilter(filter); }
bool displayScreenLinesAllowed() { int w, h; displayOutputSize(w, h); return screenLinesAllowed(h); }
void displaySetZoomSetting(int halves) { sdlSystem()->setZoomSetting(halves); }
void displaySetWindowSize(int w, int h) { sdlSystem()->setWindowResolution(w, h); }
void displaySize(int &w, int &h) { sdlSystem()->getDisplaySize(w, h); }
int displayAspectRatio() { return sdlSystem()->getAspectRatio(); }
void displaySetAspectRatio(int index) { sdlSystem()->setAspectRatio(index); }
bool displayFullscreen() { return sdlSystem()->getFeatureState(OSystem::kFeatureFullscreenMode); }
void displaySetHudImage(const uint32 *pixels, int w, int h, int pitch, int gameX, int gameY, int slot) {
	sdlSystem()->setHudImage(slot, pixels, w, h, pitch, gameX, gameY);
}
float displayZoom() { return sdlSystem()->zoomFactor(); }

bool bfiRunning() { return sdlSystem()->bfiRunning(); }
void bfiSetGameplay(bool gameplay) { sdlSystem()->setBfiGameplay(gameplay); }
bool bfiStartsStrobe() { return sdlSystem()->bfiStartsStrobe(); }
void bfiPresentHeld() { sdlSystem()->presentHeld(); }
BfiPlan displayBfiPlan() { return sdlSystem()->bfiPlanNow(); }
void displayBfiSettingsChanged() {
#ifdef __ANDROID__
	sdlSystem()->applyFullscreen(); // asks for a rate BFI can use, then refreshBfi
#else
	sdlSystem()->refreshBfi();
#endif
}
int displayRefreshRateChoices(int *out, int maxOut) {
	Common::Array<float> rates;
	sdlSystem()->getFullscreenRates(rates);
	return rates.empty() ? 0 : refreshRateChoices(&rates[0], rates.size(), out, maxOut);
}
void displayRefreshRateChanged() { sdlSystem()->applyFullscreen(); }
bool displayRefreshRateSelectable() {
	return sdlSystem()->getFeatureState(OSystem::kFeatureFullscreenMode) || !sdlSystem()->getOptions().refreshRates.empty();
}
int displayCurrentRefreshHz() { return (int)(sdlSystem()->bfiPlanNow().refreshHz + 0.5f); }

void sdl3RumbleAllPads(uint16 low, uint16 high, uint32 ms) {
	int count = 0;
	SDL_JoystickID *ids = SDL_GetGamepads(&count);
	if (!ids)
		return;
	for (int i = 0; i < count; i++) {
		if (SDL_Gamepad *pad = SDL_GetGamepadFromID(ids[i]))
			SDL_RumbleGamepad(pad, low, high, ms);
	}
	SDL_free(ids);
}

} // End of namespace Templar
