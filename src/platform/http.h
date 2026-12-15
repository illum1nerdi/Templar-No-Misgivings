/* Templar: No Misgivings
 *
 * HTTPS downloads for the update checker, with what each system already
 * has: WinHTTP on Windows, the system's libcurl (loaded when needed) on
 * Linux and macOS, with the curl program as a fallback, and Java's
 * HttpURLConnection on Android. Redirects are followed (GitHub's release
 * files are served from another host).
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

#ifndef TEMPLAR_PLATFORM_HTTP_H
#define TEMPLAR_PLATFORM_HTTP_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace Templar {

/**
 * Called as bytes arrive: done so far and the total (0 if unknown). Return
 * false to stop the download.
 */
using HttpProgress = std::function<bool(int64_t done, int64_t total)>;

struct HttpRequest {
	std::string url;
	std::string accept;    // Accept header, or empty
	std::string userAgent; // GitHub's API refuses requests without one
};

/**
 * GET url into file (replaced). Returns true on a 2xx answer; otherwise
 * false, the file removed and error says why. Blocks: run it off the game's
 * thread.
 */
bool httpDownload(const HttpRequest &req, const std::filesystem::path &file, const HttpProgress &progress,
                  std::string &error, int *status = nullptr);

/** GET url into a string (small answers, such as JSON). */
bool httpGetString(const HttpRequest &req, const std::filesystem::path &tempFile, std::string &body,
                   std::string &error, int *status = nullptr);

} // End of namespace Templar

#endif
