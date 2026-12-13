/* Templar: No Misgivings
 *
 * Finding store installs of the game: see installs.h.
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

#include "installs.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// Windows 10 SDK value; older MinGW headers lack it.
#ifndef RRF_SUBKEY_WOW6432KEY
#define RRF_SUBKEY_WOW6432KEY 0x00020000
#endif
#endif

namespace fs = std::filesystem;

namespace Templar {

namespace {

struct StoreGame {
	const char *gameId;
	unsigned steamAppId;
	const char *steamInstallDir;  // Steam's default when the app manifest can't be read
	const char *gogFolder;        // GOG installer's default folder name
	const char *gogName;          // what GOG's registry entry calls it ("gameName"), compared letters and digits only
	const char *gogId;            // GOG product id (registry key name, goggame-<id>.info), or nullptr
};

// Steam store pages 3066890 and 3066900, released 2026-11-05 by EA.
const StoreGame kGames[] = {
	{ "remorse", 3066890, "Crusader No Remorse", "Crusader No Remorse", "Crusader: No Remorse", "1207658933" },
	{ "regret", 3066900, "Crusader No Regret", "Crusader No Regret", "Crusader: No Regret", nullptr },
};

const StoreGame *findGame(const std::string &gameId) {
	for (const auto &g : kGames)
		if (gameId == g.gameId || (gameId.empty() && !strcmp(g.gameId, "remorse")))
			return &g;
	return nullptr;
}

std::string readFile(const fs::path &p) {
	std::ifstream in(p, std::ios::binary);
	if (!in)
		return std::string();
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

// The quoted strings of a Valve KeyValues text file, in order ("\\" unescaped).
std::vector<std::string> vdfStrings(const std::string &text) {
	std::vector<std::string> out;
	size_t i = 0;
	while (i < text.size()) {
		if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/') {
			while (i < text.size() && text[i] != '\n')
				i++;
			continue;
		}
		if (text[i] != '"') {
			i++;
			continue;
		}
		std::string s;
		for (i++; i < text.size() && text[i] != '"'; i++) {
			if (text[i] == '\\' && i + 1 < text.size()) {
				i++;
				s += text[i] == 'n' ? '\n' : text[i] == 't' ? '\t' : text[i];
			} else {
				s += text[i];
			}
		}
		i++;
		out.push_back(s);
	}
	return out;
}

bool sameNoCase(const std::string &a, const char *b) {
	size_t n = strlen(b);
	if (a.size() != n)
		return false;
	for (size_t i = 0; i < n; i++)
		if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
			return false;
	return true;
}

#ifdef _WIN32
// Letters and digits only, lowercase: GOG writes "Crusader No Remorse" where the
// store page says "Crusader: No Remorse".
std::string squash(const std::string &s) {
	std::string out;
	for (char c : s)
		if (isalnum((unsigned char)c))
			out += (char)tolower((unsigned char)c);
	return out;
}
#endif

void addUnique(std::vector<fs::path> &list, const fs::path &p) {
	if (p.empty())
		return;
	std::error_code ec;
	if (!fs::is_directory(p, ec))
		return;
	fs::path canon = fs::weakly_canonical(p, ec);
	if (ec)
		canon = p;
	for (const auto &q : list)
		if (q == canon)
			return;
	list.push_back(canon);
}

std::string getEnv(const char *name) {
	const char *v = getenv(name);
	return v ? std::string(v) : std::string();
}

void splitPathList(const std::string &s, std::vector<fs::path> &out) {
#ifdef _WIN32
	const char sep = ';';
#else
	const char sep = ':';
#endif
	size_t start = 0;
	while (start <= s.size()) {
		size_t end = s.find(sep, start);
		if (end == std::string::npos)
			end = s.size();
		if (end > start)
			addUnique(out, fs::u8path(s.substr(start, end - start)));
		start = end + 1;
	}
}

#ifdef _WIN32
std::string toUtf8(const std::wstring &w) {
	if (w.empty())
		return std::string();
	int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
	return s;
}

std::wstring regString(HKEY root, const std::wstring &key, const wchar_t *value) {
	wchar_t buf[2048];
	DWORD size = sizeof(buf);
	if (RegGetValueW(root, key.c_str(), value, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY, nullptr, buf, &size) == ERROR_SUCCESS)
		return std::wstring(buf);
	size = sizeof(buf);
	if (RegGetValueW(root, key.c_str(), value, RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS)
		return std::wstring(buf);
	return std::wstring();
}
#endif

std::vector<fs::path> steamRoots() {
	std::vector<fs::path> roots;
	splitPathList(getEnv("TEMPLAR_STEAM_DIR"), roots);
	if (!getEnv("TEMPLAR_STEAM_DIR").empty())
		return roots;  // tests and unusual setups: only the folders given
#if defined(_WIN32)
	addUnique(roots, fs::path(regString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath")));
	addUnique(roots, fs::path(regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath")));
	std::string pf86 = getEnv("ProgramFiles(x86)");
	addUnique(roots, fs::u8path(pf86.empty() ? std::string("C:\\Program Files (x86)") : pf86) / "Steam");
#elif defined(__ANDROID__)
	// No Steam on Android.
#else
	std::string home = getEnv("HOME");
	if (!home.empty()) {
		fs::path h = fs::u8path(home);
#if defined(__APPLE__)
		addUnique(roots, h / "Library" / "Application Support" / "Steam");
#else
		std::string xdg = getEnv("XDG_DATA_HOME");
		if (!xdg.empty())
			addUnique(roots, fs::u8path(xdg) / "Steam");
		addUnique(roots, h / ".local" / "share" / "Steam");
		addUnique(roots, h / ".steam" / "steam");
		addUnique(roots, h / ".steam" / "root");
		addUnique(roots, h / ".var" / "app" / "com.valvesoftware.Steam" / ".local" / "share" / "Steam");
		addUnique(roots, h / "snap" / "steam" / "common" / ".local" / "share" / "Steam");
#endif
	}
#endif
	return roots;
}

void findSteam(const StoreGame &g, std::vector<InstalledCopy> &out) {
	std::vector<fs::path> libraries;
	for (const auto &root : steamRoots()) {
		addUnique(libraries, root);
		for (const auto &p : parseSteamLibraryFolders(readFile(root / "steamapps" / "libraryfolders.vdf")))
			addUnique(libraries, fs::u8path(p));
	}
	const std::string manifest = "appmanifest_" + std::to_string(g.steamAppId) + ".acf";
	for (const auto &lib : libraries) {
		fs::path apps = lib / "steamapps";
		std::string dir = parseSteamInstallDir(readFile(apps / manifest));
		if (dir.empty())
			dir = g.steamInstallDir;
		fs::path p = apps / "common" / fs::u8path(dir);
		std::error_code ec;
		if (fs::is_directory(p, ec))
			out.push_back({ "Steam", p });
	}
}

// Where to look for installs outside the store's records: every fixed drive on
// Windows, the home folder elsewhere. $TEMPLAR_SEARCH_ROOTS replaces the list (tests).
std::vector<fs::path> searchRoots() {
	std::vector<fs::path> roots;
	const std::string forced = getEnv("TEMPLAR_SEARCH_ROOTS");
	if (!forced.empty()) {
		splitPathList(forced, roots);
		return roots;
	}
#if defined(_WIN32)
	DWORD drives = GetLogicalDrives();
	for (int i = 0; i < 26; i++) {
		if (!(drives & (1u << i)))
			continue;
		wchar_t root[4] = { (wchar_t)(L'A' + i), L':', L'\\', 0 };
		if (GetDriveTypeW(root) == DRIVE_FIXED)
			addUnique(roots, fs::path(root));
	}
#elif !defined(__ANDROID__)
	addUnique(roots, fs::u8path(getEnv("HOME")));
#endif
	return roots;
}

// A GOG install folder: GOG's goggame-<id>.info, or the CD image GAME.GOG.
bool looksLikeGogInstall(const fs::path &dir, const StoreGame &g) {
	std::error_code ec;
	if (!fs::is_directory(dir, ec))
		return false;
	for (auto it = fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
	     !ec && it != fs::directory_iterator(); it.increment(ec)) {
		std::string name = it->path().filename().u8string();
		for (char &c : name)
			c = (char)tolower((unsigned char)c);
		if (name == "game.gog" || (name.compare(0, 8, "goggame-") == 0 && name.size() > 13 &&
		    name.compare(name.size() - 5, 5, ".info") == 0 && (!g.gogId || name == std::string("goggame-") + g.gogId + ".info")))
			return true;
	}
	return false;
}

void findGog(const StoreGame &g, std::vector<InstalledCopy> &out) {
	std::vector<fs::path> dirs;
#if defined(_WIN32)
	// Each GOG game has HKLM\SOFTWARE\GOG.com\Games\<id> with gameName and path.
	HKEY games;
	if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\GOG.com\\Games", 0, KEY_READ, &games) == ERROR_SUCCESS ||
	    RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games", 0, KEY_READ, &games) == ERROR_SUCCESS) {
		wchar_t name[256];
		for (DWORD i = 0;; i++) {
			DWORD len = 256;
			if (RegEnumKeyExW(games, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
				break;
			HKEY sub;
			if (RegOpenKeyExW(games, name, 0, KEY_READ, &sub) != ERROR_SUCCESS)
				continue;
			wchar_t buf[2048];
			DWORD size = sizeof(buf);
			std::string gameName;
			if (RegGetValueW(sub, nullptr, L"gameName", RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS)
				gameName = toUtf8(buf);
			size = sizeof(buf);
			const bool idMatch = g.gogId && toUtf8(name) == g.gogId;
			if ((idMatch || squash(gameName) == squash(g.gogName)) &&
			    RegGetValueW(sub, nullptr, L"path", RRF_RT_REG_SZ, nullptr, buf, &size) == ERROR_SUCCESS)
				addUnique(dirs, fs::path(std::wstring(buf)));
			RegCloseKey(sub);
		}
		RegCloseKey(games);
	}
	addUnique(dirs, fs::path("C:\\GOG Games") / g.gogFolder);
	std::string pf86 = getEnv("ProgramFiles(x86)");
	addUnique(dirs, fs::u8path(pf86.empty() ? std::string("C:\\Program Files (x86)") : pf86) / "GOG Galaxy" / "Games" / g.gogFolder);
#elif !defined(__ANDROID__)
	std::string home = getEnv("HOME");
	if (!home.empty())
		addUnique(dirs, fs::u8path(home) / "GOG Games" / g.gogFolder);
#endif
	// Installs in a folder of the player's choosing (D:\Games\Crusader No Remorse)
	// that the registry doesn't name: look one folder deep on each drive.
	for (const auto &root : searchRoots()) {
		std::error_code ec;
		std::vector<fs::path> parents = { root, root / "GOG Games", root / "GOG Galaxy" / "Games" };
		int seen = 0;
		for (auto it = fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
		     !ec && it != fs::directory_iterator() && seen < 500; it.increment(ec), seen++) {
			std::error_code ec2;
			if (it->is_directory(ec2))
				parents.push_back(it->path());
		}
		for (const auto &parent : parents) {
			fs::path p = parent / g.gogFolder;
			if (looksLikeGogInstall(p, g))
				addUnique(dirs, p);
		}
	}
	for (const auto &d : dirs)
		out.push_back({ "GOG", d });
}

} // namespace

unsigned steamAppId(const std::string &gameId) {
	const StoreGame *g = findGame(gameId);
	return g ? g->steamAppId : 0;
}

std::vector<std::string> parseSteamLibraryFolders(const std::string &vdf) {
	std::vector<std::string> out;
	std::vector<std::string> s = vdfStrings(vdf);
	// New format: "N" { "path" "<dir>" ... }; old format: "N" "<dir>".
	for (size_t i = 0; i + 1 < s.size(); i++) {
		if (sameNoCase(s[i], "path")) {
			out.push_back(s[i + 1]);
			i++;
		} else if (!s[i].empty() && s[i].find_first_not_of("0123456789") == std::string::npos &&
		           (s[i + 1].find('/') != std::string::npos || s[i + 1].find('\\') != std::string::npos)) {
			out.push_back(s[i + 1]);
			i++;
		}
	}
	return out;
}

std::string parseSteamInstallDir(const std::string &acf) {
	std::vector<std::string> s = vdfStrings(acf);
	for (size_t i = 0; i + 1 < s.size(); i++)
		if (sameNoCase(s[i], "installdir"))
			return s[i + 1];
	return std::string();
}

std::vector<InstalledCopy> findInstalledCopies(const std::string &gameId) {
	std::vector<InstalledCopy> out;
	if (getEnv("TEMPLAR_NO_STORE_SEARCH") == "1")
		return out;
	const StoreGame *g = findGame(gameId);
	if (!g)
		return out;
	findSteam(*g, out);
	findGog(*g, out);
	return out;
}

} // End of namespace Templar
