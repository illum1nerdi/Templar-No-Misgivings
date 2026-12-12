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
#include "ui/templar-ui.h"

#include "audio/mixer_intern.h"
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
	  _screenDirty(true), _fullscreen(false), _filtering(false),
	  _cursorFormat(Graphics::PixelFormat::createFormatCLUT8()), _cursorHasMask(false), _cursorKeyColor(0),
	  _cursorHotX(0), _cursorHotY(0), _cursorPaletteEnabled(false), _cursorVisible(false), _cursorDirty(true),
	  _mouseX(0), _mouseY(0), _mixer(nullptr), _audioStream(nullptr), _startTicks(0), _virtualMillis(0),
	  _timerID(0), _logFile(nullptr), _frameCount(0), _script(nullptr) {
	memset(_palette, 0, sizeof(_palette));
	memset(_cursorPalette, 0, sizeof(_cursorPalette));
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

	// Audio: ScummVM's software mixer, fed into an SDL audio stream.
	const int sampleRate = 44100;
	const int frames = 1024;
	_mixer = new Audio::MixerImpl(sampleRate, true, frames);
	if (!_options.mute) {
		SDL_AudioSpec spec;
		spec.format = SDL_AUDIO_S16;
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
	_filtering = ConfMan.getBool("filtering");

	_window = SDL_CreateWindow("Templar: No Misgivings", 640, 480, flags);
	if (!_window)
		error("Could not create window: %s", SDL_GetError());
	_renderer = SDL_CreateRenderer(_window, nullptr);
	if (!_renderer)
		error("Could not create renderer: %s", SDL_GetError());
	SDL_SetRenderVSync(_renderer, _options.virtualTime ? 0 : 1);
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
		_fullscreen = enable;
		if (_window)
			SDL_SetWindowFullscreen(_window, enable);
		break;
	case kFeatureFilteringMode:
		_filtering = enable;
		if (_screenTexture)
			SDL_SetTextureScaleMode(_screenTexture, enable ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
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
		return _filtering;
	case kFeatureCursorPalette:
		return _cursorPaletteEnabled;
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
	SDL_SetTextureScaleMode(_screenTexture, _filtering ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
	SDL_SetTextureBlendMode(_overlayTexture, SDL_BLENDMODE_BLEND);
	SDL_SetRenderLogicalPresentation(_renderer, _screen.w, _screen.h, SDL_LOGICAL_PRESENTATION_LETTERBOX);

	int scale = _options.scale > 0 ? _options.scale : (_screen.w <= 320 ? 3 : 2);
	SDL_DisplayID display = SDL_GetDisplayForWindow(_window);
	const SDL_DisplayMode *mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
	while (scale > 1 && mode && (_screen.w * scale > mode->w * 9 / 10 || _screen.h * scale > mode->h * 9 / 10))
		scale--;
	SDL_SetWindowSize(_window, _screen.w * scale, _screen.h * scale);
	SDL_SetWindowPosition(_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
	SDL_SetWindowFullscreen(_window, _fullscreen);
	if (!_options.headless)
		SDL_ShowWindow(_window);
	SDL_HideCursor();
}

void OSystem_SDL3::copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) {
	_screen.copyRectToSurface(buf, pitch, x, y, w, h);
	_screenDirty = true;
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

void OSystem_SDL3::present() {
	if (_screenDirty) {
		convertScreen();
		SDL_UpdateTexture(_screenTexture, nullptr, _converted.getPixels(), _converted.pitch);
		_screenDirty = false;
	}

	SDL_SetRenderDrawColor(_renderer, 0, 0, 0, 255);
	SDL_RenderClear(_renderer);

	SDL_FRect dst = { (float)_shakeX, (float)_shakeY, (float)_screen.w, (float)_screen.h };
	SDL_RenderTexture(_renderer, _screenTexture, nullptr, &dst);

	if (_overlayVisible) {
		if (_overlayDirty) {
			SDL_UpdateTexture(_overlayTexture, nullptr, _overlay.getPixels(), _overlay.pitch);
			_overlayDirty = false;
		}
		SDL_RenderTexture(_renderer, _overlayTexture, nullptr, nullptr);
	}

	if (_cursorVisible && _cursorSrc.getPixels()) {
		if (_cursorDirty)
			rebuildCursorTexture();
		if (_cursorTexture) {
			SDL_FRect c = { (float)(_mouseX - _cursorHotX), (float)(_mouseY - _cursorHotY),
			                (float)_cursorSrc.w, (float)_cursorSrc.h };
			SDL_RenderTexture(_renderer, _cursorTexture, nullptr, &c);
		}
	}

	SDL_RenderPresent(_renderer);
}

bool OSystem_SDL3::writeScreenshot(const Common::Path &path) {
	if (!_screen.getPixels())
		return false;
	convertScreen();
	Common::DumpFile out;
	if (!out.open(path, true))
		return false;
	Common::String name = path.baseName();
	name.toLowercase();
#ifdef USE_PNG
	if (name.hasSuffix(".png"))
		return Image::writePNG(out, _converted);
#endif
	return Image::writeBMP(out, _converted);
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
	wx = (float)gx;
	wy = (float)gy;
	SDL_RenderCoordinatesToWindow(_renderer, (float)gx, (float)gy, &wx, &wy);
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

	case SDL_EVENT_KEY_DOWN:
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
		event.type = Common::EVENT_KEYUP;
		fillKeyEvent(ev, event);
		return true;

	case SDL_EVENT_MOUSE_MOTION:
		SDL_ConvertEventToRenderCoordinates(_renderer, &ev);
		_mouseX = CLIP<int>((int)ev.motion.x, 0, MAX<int>(_screen.w - 1, 0));
		_mouseY = CLIP<int>((int)ev.motion.y, 0, MAX<int>(_screen.h - 1, 0));
		event.type = Common::EVENT_MOUSEMOVE;
		event.mouse = Common::Point(_mouseX, _mouseY);
		event.relMouse = Common::Point((int16)ev.motion.xrel, (int16)ev.motion.yrel);
		return true;

	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP: {
		SDL_ConvertEventToRenderCoordinates(_renderer, &ev);
		const bool down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
		_mouseX = CLIP<int>((int)ev.button.x, 0, MAX<int>(_screen.w - 1, 0));
		_mouseY = CLIP<int>((int)ev.button.y, 0, MAX<int>(_screen.h - 1, 0));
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
		event.type = Common::EVENT_FOCUS_LOST;
		return true;

	case SDL_EVENT_WINDOW_FOCUS_GAINED:
		event.type = Common::EVENT_FOCUS_GAINED;
		return true;

	case SDL_EVENT_WINDOW_EXPOSED:
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		_screenDirty = true;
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

bool OSystem_SDL3::pollEvent(Common::Event &event) {
	((DefaultTimerManager *)_timerManager)->checkTimers();

	if (_script)
		_script->pump(_frameCount, getMillis(), _pendingEvents);

	if (!_pendingEvents.empty()) {
		event = _pendingEvents.pop();
		noteInputDevice(event);
		if (event.type == Common::EVENT_MOUSEMOVE || (event.type >= Common::EVENT_LBUTTONDOWN && event.type <= Common::EVENT_MBUTTONUP)) {
			_mouseX = event.mouse.x;
			_mouseY = event.mouse.y;
		}
		return true;
	}

	SDL_Event ev;
	while (SDL_PollEvent(&ev)) {
		if (translateEvent(ev, event)) {
			// While replaying a script, real input is ignored (except quitting).
			if (_script && _script->isPlaying() && event.type != Common::EVENT_QUIT)
				continue;
			if (_script)
				_script->record(_frameCount, event);
			noteInputDevice(event);
			return true;
		}
	}
	return false;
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
	if (sys->_timerManager)
		((DefaultTimerManager *)sys->_timerManager)->handler();
	return interval;
}

void OSystem_SDL3::audioCallback(void *userdata, SDL_AudioStream *stream, int additional, int total) {
	OSystem_SDL3 *sys = (OSystem_SDL3 *)userdata;
	if (additional <= 0)
		return;
	additional &= ~3; // whole stereo frames
	if (sys->_audioBuffer.size() < (uint)additional)
		sys->_audioBuffer.resize(additional);
	sys->_mixer->mixCallback(sys->_audioBuffer.data(), additional);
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

} // End of namespace Templar
