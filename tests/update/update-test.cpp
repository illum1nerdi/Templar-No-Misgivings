/* Templar: No Misgivings
 *
 * Update checker checks (src/platform/update-logic.h, http.h), driven by
 * tests/update/test_update.py:
 *
 *   templar-update-test logic                 versions, release JSON, assets, SHA-256
 *   templar-update-test unzip ZIP DEST        unpack a zip (exit 1 if refused)
 *   templar-update-test sha256 FILE
 *   templar-update-test swap STAGED ROOT      put a staged build in place
 *   templar-update-test swap-back STAGED ROOT swap, then undo it
 *   templar-update-test cleanup ROOT          delete what a swap left (NAME.old)
 *   templar-update-test download URL FILE     GET, following redirects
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

#include "platform/http.h"
#include "platform/update-logic.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace Templar;
using namespace Templar::Update;
namespace fs = std::filesystem;

static int g_failures = 0;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failures++; } } while (0)

static const char *const kReleaseJson = R"({
  "url": "https://api.github.com/repos/illum1nerdi/Templar-No-Misgivings/releases/1",
  "html_url": "https://github.com/illum1nerdi/Templar-No-Misgivings/releases/tag/v0.31",
  "tag_name": "v0.31",
  "name": "Templar: No Misgivings v0.31 — \"test\"",
  "draft": false,
  "prerelease": false,
  "body": "Line one\nLine two 😀",
  "assets": [
    { "name": "Templar-No-Misgivings-v0.31-windows-x64.zip", "size": 12345678,
      "digest": "sha256:ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef0123456789",
      "browser_download_url": "https://github.com/x/releases/download/v0.31/Templar-No-Misgivings-v0.31-windows-x64.zip" },
    { "name": "Templar-No-Misgivings-v0.31-linux-x64.tar.xz", "size": 2000, "digest": null,
      "browser_download_url": "https://example.invalid/linux.tar.xz" },
    { "name": "Templar-No-Misgivings-v0.31-linux-x86_64.AppImage", "size": 3000,
      "browser_download_url": "https://example.invalid/linux.AppImage" },
    { "name": "Templar-No-Misgivings-v0.31-android-arm64.apk", "size": 4000,
      "browser_download_url": "https://example.invalid/android.apk" },
    { "name": "Templar-No-Misgivings-v0.31-symbols-windows-x64.zip", "size": 5,
      "browser_download_url": "https://example.invalid/symbols.zip" }
  ],
  "author": { "login": "someone", "id": 1, "site_admin": false, "score": -1.5e3 }
})";

static void logicChecks() {
	// Versions
	CHECK(parseVersion("0.24") == std::vector<int>({ 0, 24 }));
	CHECK(parseVersion("v0.31") == std::vector<int>({ 0, 31 }));
	CHECK(parseVersion("V1.2.3") == std::vector<int>({ 1, 2, 3 }));
	CHECK(parseVersion("1.0-beta") == std::vector<int>({ 1, 0 }));
	CHECK(parseVersion("").empty());
	CHECK(parseVersion("latest").empty());
	CHECK(parseVersion("1.x").empty());
	CHECK(compareVersions("0.9", "0.10") < 0);
	CHECK(compareVersions("0.10", "0.9") > 0);
	CHECK(compareVersions("1.0", "1") == 0);
	CHECK(compareVersions("1.0.1", "1.0") > 0);
	CHECK(isNewer("0.25", "0.24"));
	CHECK(isNewer("v1.0", "0.99"));
	CHECK(!isNewer("0.24", "0.24"));
	CHECK(!isNewer("0.23", "0.24"));
	CHECK(!isNewer("nightly", "0.24"));

	// Release JSON
	Release r;
	std::string err;
	CHECK(parseRelease(kReleaseJson, r, &err));
	CHECK(r.tag == "v0.31");
	CHECK(r.version == "0.31");
	CHECK(r.page == "https://github.com/illum1nerdi/Templar-No-Misgivings/releases/tag/v0.31");
	CHECK(r.name == "Templar: No Misgivings v0.31 \xE2\x80\x94 \"test\"");
	CHECK(!r.draft && !r.prerelease);
	CHECK(r.assets.size() == 5);
	const Asset *win = findAsset(r, kKindWindowsZip);
	CHECK(win && win->size == 12345678);
	CHECK(win && win->sha256 == "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789");
	const Asset *tar = findAsset(r, kKindLinuxTar);
	CHECK(tar && tar->url == "https://example.invalid/linux.tar.xz" && tar->sha256.empty());
	CHECK(findAsset(r, kKindAppImage) && findAsset(r, kKindAppImage)->size == 3000);
	CHECK(findAsset(r, kKindAndroidApk) != nullptr);
	CHECK(findAsset(r, kKindMacZip) == nullptr);
	CHECK(findAsset(r, kKindNone) == nullptr);

	CHECK(!parseRelease("{\"message\":\"Not Found\",\"documentation_url\":\"x\"}", r, &err));
	CHECK(err == "GitHub: Not Found");
	CHECK(!parseRelease("not json", r, &err));
	CHECK(!parseRelease("{\"tag_name\":\"nightly\"}", r, &err));
	CHECK(!parseRelease("{\"tag_name\":\"v1\",", r, &err));
	CHECK(parseRelease("{\"tag_name\":\"v2.0\",\"prerelease\":true}", r, &err) && r.prerelease);

	// SHA-256 (FIPS 180-4 examples)
	{
		Sha256 a;
		CHECK(a.hex() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
		Sha256 b;
		b.update("abc", 3);
		CHECK(b.hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
		Sha256 c;
		const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
		c.update(m, strlen(m));
		CHECK(c.hex() == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
		Sha256 d; // a million 'a's, fed unevenly
		std::string chunk(997, 'a');
		size_t left = 1000000;
		while (left) {
			const size_t n = left < chunk.size() ? left : chunk.size();
			d.update(chunk.data(), n);
			left -= n;
		}
		CHECK(d.hex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
	}
	printf("logic: %s\n", g_failures ? "FAILED" : "ok");
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: templar-update-test logic|unzip|sha256|swap|swap-back|cleanup|download ...\n");
		return 2;
	}
	const std::string cmd = argv[1];
	if (cmd == "logic") {
		logicChecks();
		return g_failures ? 1 : 0;
	}
	if (cmd == "unzip" && argc == 4) {
		std::string err;
		if (!extractZip(fs::u8path(argv[2]), fs::u8path(argv[3]), &err)) {
			printf("refused: %s\n", err.c_str());
			return 1;
		}
		printf("unpacked\n");
		return 0;
	}
	if (cmd == "sha256" && argc == 3) {
		printf("%s\n", sha256File(fs::u8path(argv[2])).c_str());
		return 0;
	}
	if ((cmd == "swap" || cmd == "swap-back") && argc == 4) {
		SwapLog log;
		std::string err;
		if (!swapIn(fs::u8path(argv[2]), fs::u8path(argv[3]), log, &err)) {
			printf("swap failed: %s\n", err.c_str());
			return 1;
		}
		printf("swapped %d entries\n", (int)log.steps.size());
		if (cmd == "swap-back") {
			swapBack(log);
			printf("swapped back\n");
		}
		return 0;
	}
	if (cmd == "cleanup" && argc == 3) {
		const int left = removeOldFiles(fs::u8path(argv[2]));
		printf("left %d\n", left);
		return 0;
	}
	if (cmd == "download" && argc >= 4) {
		HttpRequest req;
		req.url = argv[2];
		req.accept = argc >= 5 ? argv[4] : "";
		req.userAgent = "Templar-No-Misgivings/test";
		std::string err;
		int status = 0;
		int64_t last = 0;
		const bool ok = httpDownload(req, fs::u8path(argv[3]), [&](int64_t done, int64_t) {
			last = done;
			return true;
		}, err, &status);
		if (!ok) {
			printf("failed: status %d: %s\n", status, err.c_str());
			return 1;
		}
		printf("ok: status %d, %lld bytes\n", status, (long long)fs::file_size(fs::u8path(argv[3])));
		return 0;
	}
	fprintf(stderr, "bad arguments\n");
	return 2;
}
