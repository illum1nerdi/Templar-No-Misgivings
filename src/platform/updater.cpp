/* Templar: No Misgivings
 *
 * The update checker (see updater.h).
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

#include "platform/updater.h"
#include "platform/http.h"
#include "platform/update-logic.h"
#include "platform/android-update.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

namespace Templar {

using namespace Update;

static const char *const kDefaultApiUrl =
	"https://api.github.com/repos/illum1nerdi/Templar-No-Misgivings/releases/latest";
static const char *const kReleasesPage = "https://github.com/illum1nerdi/Templar-No-Misgivings/releases/latest";
static const char *const kWorkDirName = ".templar-update";
static const char *const kResumeFile = "update-resume.txt";

// ---------------------------------------------------------------------------
// This copy of the game: what kind of install, where its files are
// ---------------------------------------------------------------------------

namespace {

struct Install {
	Kind kind = kKindNone;
	fs::path exe;      // the running program
	fs::path root;     // the folder whose files a release replaces
	fs::path appImage; // AppImage: the .AppImage file
	fs::path bundle;   // macOS: Templar.app
	fs::path workDir;  // where downloads are unpacked (same file system as root)
};

fs::path exePath() {
#if defined(_WIN32)
	std::wstring buf(32768, L'\0');
	const DWORD n = GetModuleFileNameW(nullptr, &buf[0], (DWORD)buf.size());
	buf.resize(n);
	return fs::path(buf);
#elif defined(__APPLE__)
	uint32_t size = 0;
	_NSGetExecutablePath(nullptr, &size);
	std::string buf(size, '\0');
	if (_NSGetExecutablePath(&buf[0], &size) != 0)
		return fs::path();
	std::error_code ec;
	fs::path p = fs::canonical(fs::path(buf.c_str()), ec);
	return ec ? fs::path(buf.c_str()) : p;
#elif defined(__ANDROID__)
	return fs::path();
#else
	std::error_code ec;
	return fs::read_symlink("/proc/self/exe", ec);
#endif
}

#ifdef __APPLE__
bool hasExtension(const fs::path &p, const char *ext) {
	std::string e = p.extension().u8string();
	for (char &c : e)
		c = (char)tolower((unsigned char)c);
	return e == ext;
}
#endif

Install detectInstall(const std::string &dataDir) {
	Install in;
#if defined(__ANDROID__)
	in.kind = kKindAndroidApk;
	in.root = fs::u8path(dataDir) / "cache";
	in.workDir = in.root / "update";
	return in;
#else
	(void)dataDir;
	in.exe = exePath();
	if (in.exe.empty())
		return in;
	std::error_code ec;
#if defined(__APPLE__)
	// .../Templar.app/Contents/MacOS/templar
	const fs::path bundle = in.exe.parent_path().parent_path().parent_path();
	if (hasExtension(bundle, ".app")) {
		in.kind = kKindMacZip;
		in.bundle = bundle;
		in.root = bundle.parent_path();
	}
#else
	const char *appImage = getenv("APPIMAGE");
#if !defined(_WIN32)
	if (appImage && *appImage && fs::is_regular_file(fs::u8path(appImage), ec)) {
		in.kind = kKindAppImage;
		in.appImage = fs::u8path(appImage);
		in.root = in.appImage.parent_path();
	} else
#endif
	{
		(void)appImage;
		in.root = in.exe.parent_path();
		// A release's folder has the RecompLauncher manifest beside the program
		// (scripts/package_release.py); a build folder doesn't, and isn't replaced.
		if (fs::is_regular_file(in.root / "recomplauncher.json", ec)) {
#if defined(_WIN32)
			in.kind = kKindWindowsZip;
#else
			in.kind = kKindLinuxTar;
#endif
		}
	}
#endif
	// Tests: pretend to be another kind of install in another folder.
	if (const char *k = getenv("TEMPLAR_UPDATE_TEST_KIND")) {
		for (int i = kKindNone; i <= kKindAndroidApk; i++)
			if (!strcmp(k, kindName((Kind)i)))
				in.kind = (Kind)i;
	}
	if (!in.root.empty())
		in.workDir = in.root / kWorkDirName;
	return in;
#endif
}

bool writableDir(const fs::path &dir) {
	std::error_code ec;
	fs::create_directories(dir, ec);
	if (ec || !fs::is_directory(dir, ec))
		return false;
	const fs::path probe = dir / "write-test.tmp";
	{
		std::ofstream o(probe, std::ios::binary | std::ios::trunc);
		if (!o)
			return false;
		o << "ok";
	}
	fs::remove(probe, ec);
	return true;
}

std::string apiUrl() {
	const char *u = getenv("TEMPLAR_UPDATE_URL");
	return u && *u ? std::string(u) : std::string(kDefaultApiUrl);
}

std::string userAgent(const std::string &version) {
	return "Templar-No-Misgivings/" + version;
}

bool fetchLatest(const std::string &version, const fs::path &tempFile, Release &rel, std::string &error) {
	HttpRequest req;
	req.url = apiUrl();
	req.accept = "application/vnd.github+json";
	req.userAgent = userAgent(version);
	std::string body;
	int status = 0;
	std::error_code ec;
	fs::create_directories(tempFile.parent_path(), ec);
	const bool ok = httpGetString(req, tempFile, body, error, &status);
	if (!ok) {
		if (status == 404)
			error = "No release has been published yet.";
		else if (status == 403 || status == 429)
			error = "GitHub's limit on update checks was reached; it will try again later.";
		return false;
	}
	if (!parseRelease(body, rel, &error))
		return false;
	if (rel.draft || rel.prerelease) {
		// /releases/latest never returns these; an override URL might.
		error = "The latest release isn't a stable one.";
		return false;
	}
	return true;
}

/** Run a program and wait for it. Returns its exit code, or -1. */
int runAndWait(const std::vector<std::string> &args) {
#if defined(_WIN32) || defined(__ANDROID__)
	(void)args;
	return -1;
#else
	std::vector<std::string> copy = args;
	std::vector<char *> argv;
	for (auto &a : copy)
		argv.push_back(&a[0]);
	argv.push_back(nullptr);
	pid_t pid;
	if (posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ) != 0)
		return -1;
	int st = 0;
	if (waitpid(pid, &st, 0) != pid)
		return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
#endif
}

/** The program a staged release must hold, relative to its top. */
fs::path expectedProgram(Kind kind, const Install &in) {
	switch (kind) {
	case kKindWindowsZip: return in.exe.filename();
	case kKindLinuxTar: return in.exe.filename();
	case kKindMacZip: return fs::path(in.bundle.filename()) / "Contents" / "MacOS";
	case kKindAppImage: return in.appImage.filename();
	default: return fs::path();
	}
}

// ---------------------------------------------------------------------------
// Downloading and unpacking a release
// ---------------------------------------------------------------------------

struct Staged {
	fs::path file; // the download
	fs::path dir;  // unpacked: its top-level entries replace root's
};

bool stageRelease(const Install &in, const Release &rel, const std::string &version, const HttpProgress &progress,
                  const std::function<void()> &onUnpack, Staged &out, std::string &error) {
	const Asset *asset = findAsset(rel, in.kind);
	if (!asset) {
		error = std::string("The release has no ") + (assetSuffix(in.kind) + 1) + " file.";
		return false;
	}
	std::error_code ec;
	fs::remove_all(in.workDir, ec);
	fs::create_directories(in.workDir, ec);
	if (ec) {
		error = "Can't create " + in.workDir.u8string() + ".";
		return false;
	}
	const fs::path part = in.workDir / (asset->name + ".part");
	HttpRequest req;
	req.url = asset->url;
	req.accept = "application/octet-stream";
	req.userAgent = userAgent(version);
	if (!httpDownload(req, part, progress, error))
		return false;
	const uintmax_t size = fs::file_size(part, ec);
	if (asset->size > 0 && (ec || (int64_t)size != asset->size)) {
		error = "The download is the wrong size (" + std::to_string((unsigned long long)size) + " bytes, " +
		        std::to_string((long long)asset->size) + " expected).";
		return false;
	}
	if (!asset->sha256.empty() && sha256File(part) != asset->sha256) {
		error = "The download is damaged (its SHA-256 doesn't match GitHub's).";
		return false;
	}
	out.file = in.workDir / asset->name;
	fs::rename(part, out.file, ec);
	if (ec) {
		error = "Can't rename the download: " + ec.message();
		return false;
	}
	out.dir = in.workDir / "new";
	fs::create_directories(out.dir, ec);
	if (onUnpack)
		onUnpack();

	switch (in.kind) {
	case kKindWindowsZip:
	case kKindMacZip:
		if (!extractZip(out.file, out.dir, &error))
			return false;
		break;
	case kKindLinuxTar:
		if (runAndWait({ "tar", "-xJf", out.file.u8string(), "-C", out.dir.u8string() }) != 0) {
			error = "Unpacking the update with tar failed (is xz installed?).";
			return false;
		}
		break;
	case kKindAppImage: {
		const fs::path dst = out.dir / in.appImage.filename();
		fs::rename(out.file, dst, ec);
		if (ec) {
			error = "Can't move the new AppImage: " + ec.message();
			return false;
		}
		out.file = dst;
		fs::permissions(dst, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
		                fs::perms::others_read | fs::perms::others_exec, ec);
		break;
	}
	case kKindAndroidApk:
		return true; // Android's installer takes the file itself
	default:
		error = "This copy can't update itself.";
		return false;
	}
	// The recomplauncher.json beside the program goes too (it is in every release).
	const fs::path program = out.dir / expectedProgram(in.kind, in);
	if (!fs::exists(program, ec)) {
		error = "The update doesn't hold " + expectedProgram(in.kind, in).u8string() + ".";
		return false;
	}
	return true;
}

bool applyStaged(const Install &in, const Staged &st, SwapLog &log, std::string &error) {
	if (!swapIn(st.dir, in.root, log, &error))
		return false;
	std::error_code ec;
	fs::remove_all(in.workDir, ec);
	return true;
}

/** Start the new version with this run's command line. */
bool relaunch(const Install &in, int argc, char **argv, std::string &error) {
#if defined(_WIN32)
	(void)argc;
	(void)argv;
	std::wstring cmd = GetCommandLineW();
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	memset(&pi, 0, sizeof(pi));
	const std::wstring exe = in.exe.wstring();
	// Same folder as this run, so relative paths on the command line still work.
	if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
		error = "Can't start the new version (Windows error " + std::to_string((unsigned long)GetLastError()) + ").";
		return false;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
#elif defined(__ANDROID__)
	(void)in; (void)argc; (void)argv;
	error = "not used on Android";
	return false;
#else
	std::vector<std::string> args;
	fs::path program;
	if (in.kind == kKindMacZip) {
		// Through Launch Services, so the Dock and the menu bar treat it as the app.
		program = "/usr/bin/open";
		args = { "open", "-n", in.bundle.u8string() };
		if (argc > 1) {
			args.push_back("--args");
			for (int i = 1; i < argc; i++)
				args.push_back(argv[i]);
		}
	} else {
		program = in.kind == kKindAppImage ? in.appImage : in.exe;
		args.push_back(program.u8string());
		for (int i = 1; i < argc; i++)
			args.push_back(argv[i]);
	}
	std::vector<char *> cargv;
	for (auto &a : args)
		cargv.push_back(&a[0]);
	cargv.push_back(nullptr);
	pid_t pid;
	const int r = posix_spawn(&pid, program.c_str(), nullptr, nullptr, cargv.data(), environ);
	if (r != 0) {
		error = "Can't start the new version: " + std::string(strerror(r));
		return false;
	}
	return true;
#endif
}

// ---------------------------------------------------------------------------
// State shared with the game's thread
// ---------------------------------------------------------------------------

struct State {
	std::mutex mutex;
	UpdateStatus status;
	UpdaterConfig cfg;
	Install install;
	Release release;
	Staged staged;
	bool prompted = false;
	std::atomic<bool> stop { false };
	std::atomic<bool> cancel { false };
	// updaterFinish(): main() swaps and restarts.
	bool restartPending = false;
	std::vector<std::string> args;
};

std::shared_ptr<State> g_state;
std::thread g_thread;

void setStage(State &s, UpdateStage stage, const std::string &error = std::string()) {
	std::lock_guard<std::mutex> lock(s.mutex);
	s.status.stage = stage;
	if (!error.empty())
		s.status.error = error;
}

HttpProgress progressFor(State *s) {
	return [s](int64_t done, int64_t total) {
		std::lock_guard<std::mutex> lock(s->mutex);
		const int64_t t = total > 0 ? total : s->status.total;
		s->status.progress = t > 0 ? std::min(1.0, (double)done / (double)t) : 0.0;
		return !s->cancel.load() && !s->stop;
	};
}

/** The check, at start. */
void checkWorker(std::shared_ptr<State> sp) {
	State &s = *sp;
	const fs::path temp = fs::u8path(s.cfg.dataDir) / "cache" / "update-check.json";
	Release rel;
	std::string error;
	if (!fetchLatest(s.cfg.currentVersion, temp, rel, error)) {
		SDL_Log("Templar: update check: %s", error.c_str());
		setStage(s, kUpdateCheckFailed, error);
		return;
	}
	if (!isNewer(rel.version, s.cfg.currentVersion)) {
		SDL_Log("Templar: update check: %s is the latest release; this is %s", rel.version.c_str(), s.cfg.currentVersion.c_str());
		setStage(s, kUpdateUpToDate);
		return;
	}
	std::lock_guard<std::mutex> lock(s.mutex);
	s.release = rel;
	s.status.version = rel.version;
	if (!rel.page.empty())
		s.status.page = rel.page;
	const Asset *a = findAsset(rel, s.install.kind);
	s.status.canInstall = s.status.canInstall && a != nullptr;
	s.status.total = a ? a->size : 0;
	s.status.stage = kUpdateAvailable;
	SDL_Log("Templar: update check: version %s is out (this is %s)", rel.version.c_str(), s.cfg.currentVersion.c_str());
}

/** Download and unpack, after the player said yes. */
void downloadWorker(std::shared_ptr<State> sp) {
	State &s = *sp;
	Release rel;
	{
		std::lock_guard<std::mutex> lock(s.mutex);
		rel = s.release;
	}
	Staged staged;
	std::string error;
	const bool ok = stageRelease(s.install, rel, s.cfg.currentVersion, progressFor(&s),
		[&s] { setStage(s, kUpdateUnpacking); }, staged, error);
	std::lock_guard<std::mutex> lock(s.mutex);
	if (!ok) {
		std::error_code ec;
		fs::remove_all(s.install.workDir, ec);
		if (s.cancel.load()) {
			s.status.stage = kUpdateAvailable; // the player can try again
			s.status.error.clear();
		} else {
			SDL_Log("Templar: update failed: %s", error.c_str());
			s.status.stage = kUpdateFailed;
			s.status.error = error;
		}
		s.cancel = false;
		return;
	}
	s.staged = staged;
	s.status.progress = 1.0;
	s.status.stage = kUpdateReady;
}

void writeResume(const std::string &dataDir, int slot, const std::string &from) {
	std::error_code ec;
	const fs::path dir = fs::u8path(dataDir) / "cache";
	fs::create_directories(dir, ec);
	std::ofstream o(dir / kResumeFile, std::ios::trunc);
	o << "slot=" << slot << "\nfrom=" << from << "\ntime=" << (long long)time(nullptr) << "\n";
}

} // namespace

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------

std::string updaterBlockedReason(bool underLauncher, bool testRun) {
	if (underLauncher)
		return "RecompLauncher keeps the game up to date";
	if (testRun)
		return "test run";
	if (getenv("TEMPLAR_NO_UPDATE_CHECK"))
		return "TEMPLAR_NO_UPDATE_CHECK is set";
	if (getenv("FLATPAK_ID"))
		return "Flatpak updates the game";
	if (getenv("SNAP"))
		return "Snap updates the game";
	if (getenv("SteamAppId") || getenv("SteamGameId"))
		return "Steam updates the game";
	return std::string();
}

void updaterStart(const UpdaterConfig &cfg) {
	if (g_state)
		return;
	auto s = std::make_shared<State>();
	s->cfg = cfg;
	for (int i = 0; i < cfg.argc; i++)
		s->args.push_back(cfg.argv[i]);
	s->status.current = cfg.currentVersion;
	s->status.page = kReleasesPage;
	s->install = detectInstall(cfg.dataDir);
	g_state = s;
	// Whatever the last update left behind.
	if (!s->install.root.empty() && s->install.kind != kKindAndroidApk)
		removeOldFiles(s->install.root);
	if (!s->install.workDir.empty()) {
		std::error_code ec;
		fs::remove_all(s->install.workDir, ec);
	}
	if (!cfg.enabled) {
		s->status.stage = kUpdateOff;
		return;
	}
	s->status.canInstall = s->install.kind != kKindNone &&
		(s->install.kind == kKindAndroidApk || writableDir(s->install.workDir));
	if (!s->install.workDir.empty() && s->install.kind != kKindAndroidApk) {
		std::error_code ec;
		fs::remove_all(s->install.workDir, ec);
	}
	SDL_Log("Templar: checking for updates (install: %s%s)", kindName(s->install.kind),
	        s->status.canInstall ? "" : ", can't update itself");
	s->status.stage = kUpdateChecking;
	g_thread = std::thread(checkWorker, s);
}

void updaterShutdown() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return;
	s->stop = true;
	s->cancel = true;
	// A check can wait on the network for a while: don't hold up quitting for it.
	// The thread keeps its own reference to the state.
	if (g_thread.joinable())
		g_thread.detach();
}

UpdateStatus updaterStatus() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return UpdateStatus();
	std::lock_guard<std::mutex> lock(s->mutex);
#ifdef __ANDROID__
	if (s->status.stage == kUpdateInstalling) {
		const std::string err = androidInstallError();
		if (!err.empty()) {
			s->status.stage = kUpdateFailed;
			s->status.error = err;
		}
	}
#endif
	return s->status;
}

bool updaterShouldPrompt() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return false;
	std::lock_guard<std::mutex> lock(s->mutex);
	return s->status.stage == kUpdateAvailable && !s->prompted &&
	       (s->cfg.skipVersion.empty() || compareVersions(s->status.version, s->cfg.skipVersion) != 0);
}

void updaterMarkPrompted() {
	if (std::shared_ptr<State> s = g_state) {
		std::lock_guard<std::mutex> lock(s->mutex);
		s->prompted = true;
	}
}

std::string updaterSkippedVersion() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return std::string();
	std::lock_guard<std::mutex> lock(s->mutex);
	s->cfg.skipVersion = s->status.version;
	s->prompted = true;
	return s->status.version;
}

void updaterInstall() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return;
	{
		std::lock_guard<std::mutex> lock(s->mutex);
		if ((s->status.stage != kUpdateAvailable && s->status.stage != kUpdateFailed) || !s->status.canInstall)
			return;
		s->status.error.clear();
		s->cancel = false;
		s->status.stage = kUpdateDownloading;
		s->status.progress = 0.0;
	}
#ifdef __ANDROID__
	androidPrepareUpdate();
#endif
	// Holds its own reference to the state, so quitting never waits for it.
	std::thread(downloadWorker, s).detach();
}

void updaterCancel() {
	if (std::shared_ptr<State> s = g_state)
		s->cancel = true;
}

void updaterOpenPage() {
	std::string page = kReleasesPage;
	if (std::shared_ptr<State> s = g_state) {
		std::lock_guard<std::mutex> lock(s->mutex);
		if (!s->status.page.empty())
			page = s->status.page;
	}
	SDL_OpenURL(page.c_str());
}

bool updaterFinish(int resumeSlot) {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return false;
	std::lock_guard<std::mutex> lock(s->mutex);
	if (s->status.stage != kUpdateReady)
		return false;
	writeResume(s->cfg.dataDir, resumeSlot, s->cfg.currentVersion);
#ifdef __ANDROID__
	const std::string err = androidInstallApk(s->staged.file.u8string());
	if (!err.empty()) {
		s->status.stage = kUpdateFailed;
		s->status.error = err;
		std::error_code ec;
		fs::remove(fs::u8path(s->cfg.dataDir) / "cache" / kResumeFile, ec);
		return false;
	}
	s->status.stage = kUpdateInstalling;
	return true;
#else
	s->status.stage = kUpdateInstalling;
	s->restartPending = true;
	return true;
#endif
}

bool updaterRestartPending() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return false;
	std::lock_guard<std::mutex> lock(s->mutex);
	return s->restartPending;
}

bool updaterApplyAndRelaunch() {
	std::shared_ptr<State> s = g_state;
	if (!s)
		return false;
	std::lock_guard<std::mutex> lock(s->mutex);
	if (!s->restartPending)
		return false;
	s->restartPending = false;
	SwapLog log;
	std::string error;
	if (!applyStaged(s->install, s->staged, log, error)) {
		SDL_Log("Templar: the update couldn't be put in place: %s", error.c_str());
		std::error_code ec;
		fs::remove(fs::u8path(s->cfg.dataDir) / "cache" / kResumeFile, ec);
		return false;
	}
	std::vector<char *> argv;
	for (auto &a : s->args)
		argv.push_back(&a[0]);
	argv.push_back(nullptr);
	if (!relaunch(s->install, (int)s->args.size(), argv.data(), error)) {
		// The new version won't start: put the old one back.
		SDL_Log("Templar: %s; going back to version %s", error.c_str(), s->cfg.currentVersion.c_str());
		swapBack(log);
		return false;
	}
	SDL_Log("Templar: updated to %s, restarting", s->status.version.c_str());
	return true;
}

int updaterTakeResume(const std::string &dataDir, std::string *fromVersion) {
	const fs::path file = fs::u8path(dataDir) / "cache" / kResumeFile;
	std::ifstream in(file);
	if (!in)
		return -1;
	int slot = -1;
	long long when = 0;
	std::string line, from;
	while (std::getline(in, line)) {
		if (line.compare(0, 5, "slot=") == 0)
			slot = atoi(line.c_str() + 5);
		else if (line.compare(0, 5, "from=") == 0)
			from = line.substr(5);
		else if (line.compare(0, 5, "time=") == 0)
			when = atoll(line.c_str() + 5);
	}
	in.close();
	std::error_code ec;
	fs::remove(file, ec);
	// Only a restart that just happened (not a note left by one that failed long ago).
	const long long age = (long long)time(nullptr) - when;
	if (age < 0 || age > 30 * 60)
		return -1;
	if (fromVersion)
		*fromVersion = from;
	return slot;
}

int updaterCommandLineCheck(const std::string &currentVersion) {
	const fs::path temp = fs::temp_directory_path() / "templar-update-check.json";
	Release rel;
	std::string error;
	if (!fetchLatest(currentVersion, temp, rel, error)) {
		printf("update check failed: %s\n", error.c_str());
		return 1;
	}
	if (!isNewer(rel.version, currentVersion)) {
		printf("up to date: %s is the latest release (this is %s)\n", rel.version.c_str(), currentVersion.c_str());
		return 0;
	}
	const Install in = detectInstall(std::string());
	const Asset *a = findAsset(rel, in.kind);
	printf("update available: %s (this is %s)\n", rel.version.c_str(), currentVersion.c_str());
	printf("page: %s\n", rel.page.c_str());
	printf("install: %s%s%s\n", kindName(in.kind), a ? ", file " : "", a ? a->url.c_str() : "");
	return 0;
}

int updaterCommandLineUpdate(const std::string &currentVersion) {
	const fs::path temp = fs::temp_directory_path() / "templar-update-check.json";
	Release rel;
	std::string error;
	if (!fetchLatest(currentVersion, temp, rel, error)) {
		printf("update check failed: %s\n", error.c_str());
		return 1;
	}
	if (!isNewer(rel.version, currentVersion)) {
		printf("up to date: %s is the latest release (this is %s)\n", rel.version.c_str(), currentVersion.c_str());
		return 0;
	}
	Install in = detectInstall(std::string());
	if (in.kind == kKindNone || in.kind == kKindAndroidApk || !writableDir(in.workDir)) {
		printf("version %s is out, but this copy can't update itself: get it from %s\n", rel.version.c_str(),
		       rel.page.empty() ? kReleasesPage : rel.page.c_str());
		return 1;
	}
	removeOldFiles(in.root);
	printf("downloading %s (%s)\n", rel.version.c_str(), kindName(in.kind));
	fflush(stdout);
	Staged staged;
	if (!stageRelease(in, rel, currentVersion, HttpProgress(), [] { printf("unpacking\n"); fflush(stdout); }, staged, error)) {
		std::error_code ec;
		fs::remove_all(in.workDir, ec);
		printf("update failed: %s\n", error.c_str());
		return 1;
	}
	SwapLog log;
	if (!applyStaged(in, staged, log, error)) {
		printf("update failed: %s\n", error.c_str());
		return 1;
	}
	printf("updated to %s in %s\n", rel.version.c_str(), in.root.u8string().c_str());
	return 0;
}

} // End of namespace Templar
