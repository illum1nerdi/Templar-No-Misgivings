/* Templar: No Misgivings
 *
 * The parts of the update checker that need no network, window or engine:
 * version numbers, GitHub's release JSON, which release file fits this
 * system, SHA-256, unpacking a zip, and swapping a new build into the
 * program's folder (with a way back). tests/update checks them.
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

#ifndef TEMPLAR_PLATFORM_UPDATE_LOGIC_H
#define TEMPLAR_PLATFORM_UPDATE_LOGIC_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Templar {
namespace Update {

// ---------------------------------------------------------------------------
// Versions: "0.24", "v0.31", "1.2.3". Numbers only, compared part by part
// (0.9 < 0.10); missing parts count as 0. Anything after a '-' or '+' (a
// "-beta" tag) is ignored.
// ---------------------------------------------------------------------------

/** The numbers of a version, or empty if it doesn't start with one. */
std::vector<int> parseVersion(const std::string &s);
/** -1, 0 or 1 as a is older than, the same as, or newer than b. */
int compareVersions(const std::string &a, const std::string &b);
/** candidate is a version and newer than current. */
bool isNewer(const std::string &candidate, const std::string &current);

// ---------------------------------------------------------------------------
// GitHub's "latest release" (GET /repos/{owner}/{repo}/releases/latest). That
// call already leaves out drafts and pre-releases: only stable releases.
// ---------------------------------------------------------------------------

struct Asset {
	std::string name, url; // browser_download_url
	std::string sha256;    // from "digest": "sha256:...", lower case hex; empty if GitHub gave none
	int64_t size = 0;
};

struct Release {
	std::string tag, version, name, page; // page = html_url
	bool draft = false, prerelease = false;
	std::vector<Asset> assets;
};

/** Read a release from GitHub's JSON. False (and why) if it isn't one. */
bool parseRelease(const std::string &json, Release &out, std::string *error = nullptr);

/** How this copy of the game was installed, which says which release file updates it. */
enum Kind {
	kKindNone,        // can't update itself (a build folder, a system package...): open the page
	kKindWindowsZip,  // Templar-No-Misgivings-v<ver>-windows-x64.zip
	kKindLinuxTar,    // ...-linux-x64.tar.xz
	kKindAppImage,    // ...-linux-x86_64.AppImage
	kKindMacZip,      // ...-macos-universal.zip (Templar.app)
	kKindAndroidApk   // ...-android-arm64.apk
};

/** The end of the release file name for kind ("windows-x64.zip"), or "" for kKindNone. */
const char *assetSuffix(Kind kind);
const char *kindName(Kind kind);
/** The release's file for kind, or null. */
const Asset *findAsset(const Release &r, Kind kind);

// ---------------------------------------------------------------------------
// SHA-256 (FIPS 180-4), to check a download against GitHub's digest.
// ---------------------------------------------------------------------------

class Sha256 {
public:
	Sha256();
	void update(const void *data, size_t len);
	/** The hash as 64 lower case hex digits. Call once. */
	std::string hex();

private:
	void block(const uint8_t *p);
	uint32_t _h[8];
	uint8_t _buf[64];
	uint64_t _len = 0;
	size_t _used = 0;
};

/** SHA-256 of a file, or "" if it can't be read. */
std::string sha256File(const std::filesystem::path &file);

// ---------------------------------------------------------------------------
// Zip files (the Windows and Mac releases): stored and deflated entries, Unix
// permissions and symbolic links (a .app's) kept. Entries that would land
// outside dest (absolute, or with "..") are refused.
// ---------------------------------------------------------------------------

bool extractZip(const std::filesystem::path &zip, const std::filesystem::path &dest, std::string *error = nullptr);

// ---------------------------------------------------------------------------
// Putting a new build in place. The new build is unpacked into a folder of
// its own (staged) in the same file system as the program's folder (root).
// Each top-level entry of staged replaces the one of the same name in root:
// the old one is renamed NAME.old first (Windows allows renaming a running
// program and its DLLs, though not deleting them), then the new one moved
// in. A folder that can't be renamed as a whole (a file in it is open) is
// merged file by file the same way. Anything that fails puts everything
// back. The .old paths are listed in root/.templar-update-old.txt and
// deleted the next time the game starts.
// ---------------------------------------------------------------------------

struct SwapLog {
	// What was done, in order, so it can be undone.
	struct Step {
		std::filesystem::path target, old; // old empty: target was new (nothing was there)
	};
	std::vector<Step> steps;
};

/** Move staged's contents into root. On failure everything is put back and false returned. */
bool swapIn(const std::filesystem::path &staged, const std::filesystem::path &root, SwapLog &log,
            std::string *error = nullptr);
/** Undo a swap that went through (the new build won't start, say). */
void swapBack(SwapLog &log);
/** Delete the NAME.old files and folders a swap left in root (from its list). Returns how many are left. */
int removeOldFiles(const std::filesystem::path &root);

} // End of namespace Update
} // End of namespace Templar

#endif
