/* Templar: No Misgivings
 *
 * Android's side of the update checker (TemplarActivity, UpdateReceiver),
 * kept apart from android.h so that updater.cpp and http.cpp need no
 * ScummVM headers. Stubs on other systems.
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

#ifndef TEMPLAR_PLATFORM_ANDROID_UPDATE_H
#define TEMPLAR_PLATFORM_ANDROID_UPDATE_H

#include <cstdint>
#include <functional>
#include <string>

namespace Templar {

/**
 * Update checker (src/platform/http.cpp, updater.cpp): download url into
 * path with Java's HttpURLConnection, calling progress as it goes (false
 * from it cancels). False elsewhere.
 */
bool androidHttpDownload(const std::string &url, const std::string &accept, const std::string &userAgent,
                         const std::string &path, const std::function<bool(int64_t, int64_t)> &progress,
                         std::string &error, int *status);
/**
 * Hand the APK to Android's package installer (it asks the player to
 * confirm). Returns "" once it is under way, or what went wrong.
 */
std::string androidInstallApk(const std::string &path);
/** The player chose to update: ask now for what the end of it needs (notifications). */
void androidPrepareUpdate();
/** Why the install didn't happen (the player cancelled it...), or "". */
std::string androidInstallError();

} // End of namespace Templar

#endif
