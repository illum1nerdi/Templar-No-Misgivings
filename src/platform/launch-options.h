/* Templar: No Misgivings
 *
 * Command line / environment options shared by the launcher and the platform layer.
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

#ifndef TEMPLAR_PLATFORM_LAUNCH_OPTIONS_H
#define TEMPLAR_PLATFORM_LAUNCH_OPTIONS_H

#include "common/array.h"
#include "common/str.h"

namespace Templar {

struct LaunchOptions {
	Common::String dataDir;      // --data: settings, saves, logs, cache and (by default) game/
	Common::String gameDir;      // --game-dir: play straight from a folder of game files
	Common::String gameId;       // --game-id: remorse (default) or regret
	int debugLevel = 0;          // -d / --debug-level
	Common::String debugFlags;   // --debug-flags: comma separated engine debug channels

	bool mute = false;           // --mute: no audio device is opened
	bool headless = false;       // --headless: no window (SDL dummy video driver)
	bool windowed = false;       // --windowed: ignore the fullscreen setting
	bool fullscreen = false;     // --fullscreen
	int scale = 0;               // --scale: initial window size as a multiple of the game size

	bool virtualTime = false;    // --virtual-time: the game clock only advances when the game waits
	bool storageAnywhere = false;// --storage-anywhere: the locker opens on any map (tests)
	uint32 exitAfterFrames = 0;  // --exit-after-frames
	uint32 exitAfterMs = 0;      // --exit-after-ms (game time)
	Common::String scriptPath;   // --play-input: replay a recorded input script
	Common::String recordPath;   // --record-input: write the session's input to a script
	Common::String screenshotDir;// --screenshot-dir: where scripted screenshots go
	int saveSlot = -1;           // --load-slot: load this save at start
	int width = 0, height = 0;   // --resolution=WxH: window size for this run
	Common::String zoom;         // --zoom: 0.5 ... 2 (quarters) for this run
	float displayScale = 0.0f;   // --display-scale: stand-in display scale for the first window size (tests)
	int displayWidth = 0, displayHeight = 0; // --display-size=WxH: stand-in display size (tests)
	int safeInsets[4] = {-1, -1, -1, -1}; // --safe-insets=L,T,R,B: stand-in display cutouts in pixels (tests)
	float bfiRefreshHz = 0.0f;   // --refresh-rate: stand-in display refresh rate (black frame insertion)
	Common::String refreshRates; // --refresh-rates=60,120,...: stand-in full screen rates (tests)
	Common::String dumpGumpsDir; // --dump-gumps: write gump shapes and fonts as PNGs
	Common::String profilePath;  // --profile: per-frame logic/draw times (game/frame-profile.h)
	bool logEvents = false;      // --log-events: "Event:" lines on stdout for the replay tests
	Common::Array<Common::String> setValues; // --set KEY=VALUE: settings for this run only

	bool underLauncher = false;  // RECOMPLAUNCHER=1
	bool bigPicture = false;     // RECOMPLAUNCHER_MODE=bigpicture
};

} // End of namespace Templar

#endif
