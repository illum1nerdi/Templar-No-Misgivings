/* Templar: No Misgivings
 *
 * Android: support files and the game import screen (see android.h). The
 * Java side is android/app/src/main/java/.../TemplarActivity.java.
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

#include "platform/android.h"

#ifndef __ANDROID__

namespace Templar {
void androidInstallSupportFiles(const Common::String &) {}
bool androidImportGame(const Common::String &, const Common::String &) { return false; }
void androidRefreshRates(Common::Array<float> &rates) { rates.clear(); }
float androidRefreshHz() { return 0.0f; }
void androidRequestRefreshRate(float) {}
void androidPinToFastCores() {}
bool androidHttpDownload(const std::string &, const std::string &, const std::string &, const std::string &,
                         const std::function<bool(int64_t, int64_t)> &, std::string &error, int *) {
	error = "Android only";
	return false;
}
std::string androidInstallApk(const std::string &) { return "Android only"; }
std::string androidInstallError() { return std::string(); }
void androidPrepareUpdate() {}
} // End of namespace Templar

#else

#include "prepare.h"

#include <SDL3/SDL.h>
#include <sched.h>
#include <stdio.h>
#include <jni.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace Templar {

// ---------------------------------------------------------------------------
// Support files
// ---------------------------------------------------------------------------

void androidInstallSupportFiles(const Common::String &dataDir) {
	static const char *const kFiles[] = { "ultima8.dat", nullptr };
	const fs::path dir = fs::u8path(dataDir.c_str()) / "support";
	std::error_code ec;
	fs::create_directories(dir, ec);
	for (int i = 0; kFiles[i]; i++) {
		// Relative paths open files from the APK's assets.
		SDL_IOStream *in = SDL_IOFromFile(kFiles[i], "rb");
		if (!in) {
			SDL_Log("Templar: %s is missing from the APK: %s", kFiles[i], SDL_GetError());
			continue;
		}
		const Sint64 size = SDL_GetIOSize(in);
		const fs::path dst = dir / kFiles[i];
		if (fs::exists(dst, ec) && (Sint64)fs::file_size(dst, ec) == size) {
			// Same size: assume the same file (it only changes with a new APK,
			// and a new APK's file is a different size in practice).
			SDL_CloseIO(in);
			continue;
		}
		const std::string tmp = dst.string() + ".new";
		SDL_IOStream *out = SDL_IOFromFile(tmp.c_str(), "wb");
		bool ok = out != nullptr;
		char buf[65536];
		size_t n;
		while (ok && (n = SDL_ReadIO(in, buf, sizeof(buf))) > 0)
			ok = SDL_WriteIO(out, buf, n) == n;
		if (out)
			ok = SDL_CloseIO(out) && ok;
		SDL_CloseIO(in);
		if (ok) {
			fs::rename(tmp, dst, ec);
		} else {
			SDL_Log("Templar: could not copy %s: %s", kFiles[i], SDL_GetError());
			fs::remove(tmp, ec);
		}
	}
}

// ---------------------------------------------------------------------------
// Calls into TemplarActivity (static methods)
// ---------------------------------------------------------------------------

namespace {

struct Jni {
	JNIEnv *env;
	jobject activity;
	jclass cls;

	Jni() {
		env = (JNIEnv *)SDL_GetAndroidJNIEnv();
		activity = env ? (jobject)SDL_GetAndroidActivity() : nullptr;
		// GetObjectClass works on any thread, unlike FindClass on threads
		// that native code started.
		cls = activity ? env->GetObjectClass(activity) : nullptr;
	}
	~Jni() {
		if (cls)
			env->DeleteLocalRef(cls);
		if (activity)
			env->DeleteLocalRef(activity);
	}
	bool ok() const { return cls != nullptr; }

	jmethodID method(const char *name, const char *sig) {
		jmethodID m = env->GetStaticMethodID(cls, name, sig);
		if (!m && env->ExceptionCheck()) {
			env->ExceptionDescribe();
			env->ExceptionClear();
		}
		return m;
	}
	void clearException() {
		if (env->ExceptionCheck()) {
			env->ExceptionDescribe();
			env->ExceptionClear();
		}
	}
	std::string string(jstring s) {
		if (!s)
			return std::string();
		const char *c = env->GetStringUTFChars(s, nullptr);
		std::string r = c ? c : "";
		if (c)
			env->ReleaseStringUTFChars(s, c);
		env->DeleteLocalRef(s);
		return r;
	}
};

bool startPick(bool folder) {
	Jni j;
	jmethodID m = j.ok() ? j.method("startPick", "(Z)V") : nullptr;
	if (!m)
		return false;
	j.env->CallStaticVoidMethod(j.cls, m, (jboolean)folder);
	j.clearException();
	return true;
}

/** Null while the picker is open; "" when the player backed out. */
bool pollPick(std::string &out) {
	Jni j;
	jmethodID m = j.ok() ? j.method("pollPick", "()Ljava/lang/String;") : nullptr;
	if (!m) {
		out.clear();
		return true;
	}
	jstring s = (jstring)j.env->CallStaticObjectMethod(j.cls, m);
	j.clearException();
	if (!s)
		return false;
	out = j.string(s);
	return true;
}

std::string copyTree(const std::string &uri, const std::string &dest) {
	Jni j;
	jmethodID m = j.ok() ? j.method("copyTree", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;") : nullptr;
	if (!m)
		return "The folder can't be read.";
	jstring ju = j.env->NewStringUTF(uri.c_str());
	jstring jd = j.env->NewStringUTF(dest.c_str());
	jstring r = (jstring)j.env->CallStaticObjectMethod(j.cls, m, ju, jd);
	j.clearException();
	j.env->DeleteLocalRef(ju);
	j.env->DeleteLocalRef(jd);
	return r ? j.string(r) : std::string("The folder can't be read.");
}

double copyProgress() {
	Jni j;
	jmethodID m = j.ok() ? j.method("copyProgress", "()D") : nullptr;
	if (!m)
		return 0;
	double d = j.env->CallStaticDoubleMethod(j.cls, m);
	j.clearException();
	return d;
}

int openDocument(const std::string &uri, std::string &error) {
	Jni j;
	jmethodID m = j.ok() ? j.method("openDocument", "(Ljava/lang/String;)I") : nullptr;
	jmethodID e = j.ok() ? j.method("lastError", "()Ljava/lang/String;") : nullptr;
	if (!m)
		return -1;
	jstring ju = j.env->NewStringUTF(uri.c_str());
	int fd = j.env->CallStaticIntMethod(j.cls, m, ju);
	j.clearException();
	j.env->DeleteLocalRef(ju);
	if (fd < 0 && e) {
		error = j.string((jstring)j.env->CallStaticObjectMethod(j.cls, e));
		j.clearException();
	}
	return fd;
}

void closeDocument() {
	Jni j;
	jmethodID m = j.ok() ? j.method("closeDocument", "()V") : nullptr;
	if (m) {
		j.env->CallStaticVoidMethod(j.cls, m);
		j.clearException();
	}
}

// ---------------------------------------------------------------------------
// The import, on a thread of its own while the screen shows its progress
// ---------------------------------------------------------------------------

struct ImportJob {
	std::string dataDir, gameId, uri;
	bool folder = false;
	bool bundled = false;   // local debug build: the game's files are in the APK's assets

	std::mutex lock;
	std::string stage;      // what the progress screen says
	std::string message;    // the player-facing reason when it fails
	std::atomic<double> fraction{0.0};
	std::atomic<bool> copying{false};
	std::atomic<bool> done{false};
	int result = 1;
};

ImportJob *g_job = nullptr;

void setStage(const char *text) {
	std::lock_guard<std::mutex> l(g_job->lock);
	g_job->stage = text;
}

void onPrepareProgress(double f, const char *text) {
	if (!g_job)
		return;
	// The folder copy takes the first half of the bar when there is one.
	g_job->fraction = (g_job->folder || g_job->bundled) ? 0.5 + f * 0.5 : f;
	setStage(text);
}

void onPrepareMessage(const char *text) {
	if (!g_job)
		return;
	std::string s = text;
	static const char kPrefix[] = "wrong-input game ";
	if (s.compare(0, sizeof(kPrefix) - 1, kPrefix) == 0)
		s = s.substr(sizeof(kPrefix) - 1);
	std::lock_guard<std::mutex> l(g_job->lock);
	g_job->message = s;
}

// Local debug builds made with -PgameData (scripts/build_android_local.ps1) carry the
// developer's own game files in the APK's assets under bundled-game/, listed in
// bundled-game/files.txt as "<size>\t<path>" lines. Release and CI builds never have them.
const char kBundleList[] = "bundled-game/files.txt";

bool haveBundledGame() {
	SDL_IOStream *in = SDL_IOFromFile(kBundleList, "rb");
	if (!in)
		return false;
	SDL_CloseIO(in);
	return true;
}

/** Copies the bundled game files into dest. Returns an error message, empty on success. */
std::string copyBundledGame(const fs::path &dest, std::atomic<double> &fraction) {
	size_t listSize = 0;
	char *list = (char *)SDL_LoadFile(kBundleList, &listSize);
	if (!list)
		return std::string("The bundled game files can't be read: ") + SDL_GetError();
	std::vector<std::pair<Uint64, std::string>> files;
	Uint64 total = 0;
	const char *p = list, *end = list + listSize;
	while (p < end) {
		const char *nl = (const char *)memchr(p, '\n', end - p);
		std::string line(p, nl ? nl : end);
		p = nl ? nl + 1 : end;
		const size_t tab = line.find('\t');
		if (tab == std::string::npos)
			continue;
		const Uint64 size = SDL_strtoull(line.c_str(), nullptr, 10);
		std::string rel = line.substr(tab + 1);
		if (!rel.empty() && rel.back() == '\r')
			rel.pop_back();
		if (rel.empty() || rel.find("..") != std::string::npos)
			continue;
		files.emplace_back(size, rel);
		total += size;
	}
	SDL_free(list);

	std::vector<char> buf(1 << 20);
	Uint64 done = 0;
	for (const auto &f : files) {
		const std::string asset = "bundled-game/" + f.second;
		SDL_IOStream *in = SDL_IOFromFile(asset.c_str(), "rb");
		if (!in)
			return "The bundled file " + f.second + " is missing: " + SDL_GetError();
		const fs::path dst = dest / fs::u8path(f.second);
		std::error_code ec;
		fs::create_directories(dst.parent_path(), ec);
		SDL_IOStream *out = SDL_IOFromFile(dst.string().c_str(), "wb");
		bool ok = out != nullptr;
		size_t n;
		while (ok && (n = SDL_ReadIO(in, buf.data(), buf.size())) > 0) {
			ok = SDL_WriteIO(out, buf.data(), n) == n;
			done += n;
			fraction = total ? 0.5 * (double)done / (double)total : 0.0;
		}
		if (out)
			ok = SDL_CloseIO(out) && ok;
		SDL_CloseIO(in);
		if (!ok)
			return "The bundled file " + f.second + " can't be copied: " + SDL_GetError();
	}
	return std::string();
}

int SDLCALL importThread(void *) {
	ImportJob &job = *g_job;
	std::error_code ec;
	if (job.bundled) {
		const fs::path staging = fs::u8path(job.dataDir) / "import";
		fs::remove_all(staging, ec);
		setStage("Unpacking the game files bundled in this build");
		std::string err = copyBundledGame(staging, job.fraction);
		if (!err.empty()) {
			std::lock_guard<std::mutex> l(job.lock);
			job.message = err;
			job.result = 1;
		} else {
			job.result = runPrepare(job.dataDir.c_str(), staging.string().c_str(), job.gameId.c_str());
		}
		fs::remove_all(staging, ec);
	} else if (job.folder) {
		const fs::path staging = fs::u8path(job.dataDir) / "import";
		fs::remove_all(staging, ec);
		setStage("Copying the game's files from the folder");
		job.copying = true;
		std::string err = copyTree(job.uri, staging.string());
		job.copying = false;
		if (!err.empty()) {
			std::lock_guard<std::mutex> l(job.lock);
			job.message = err;
			job.result = 1;
		} else {
			job.result = runPrepare(job.dataDir.c_str(), staging.string().c_str(), job.gameId.c_str());
		}
		fs::remove_all(staging, ec);
	} else {
		setStage("Opening the file");
		std::string err;
		int fd = openDocument(job.uri, err);
		if (fd < 0) {
			std::lock_guard<std::mutex> l(job.lock);
			job.message = err.empty() ? "The file can't be opened." : err;
			job.result = 1;
		} else {
			std::string handle = "fd:" + std::to_string(fd);
			job.result = runPrepare(job.dataDir.c_str(), handle.c_str(), job.gameId.c_str());
			close(fd);
		}
		closeDocument();
	}
	job.done = true;
	return 0;
}

void drawText(SDL_Renderer *r, int scale, float x, float y, const std::string &text, Uint8 cr, Uint8 cg, Uint8 cb) {
	SDL_SetRenderScale(r, (float)scale, (float)scale);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
	SDL_RenderDebugText(r, x / scale + 1, y / scale + 1, text.c_str());
	SDL_SetRenderDrawColor(r, cr, cg, cb, 255);
	SDL_RenderDebugText(r, x / scale, y / scale, text.c_str());
	SDL_SetRenderScale(r, 1, 1);
}

/** Runs the job, showing its progress. Returns false if the app is quitting. */
bool runWithProgress(ImportJob &job) {
	SDL_Window *win = SDL_CreateWindow("Templar: No Misgivings", 0, 0, SDL_WINDOW_FULLSCREEN);
	SDL_Renderer *ren = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
	if (ren)
		SDL_SetRenderVSync(ren, 1);

	g_job = &job;
	g_prepareProgressHook = onPrepareProgress;
	g_prepareMessageHook = onPrepareMessage;
	SDL_Thread *t = SDL_CreateThread(importThread, "import", nullptr);
	if (!t) {
		job.message = SDL_GetError();
		job.done = true;
	}

	bool quitting = false;
	while (!job.done) {
		SDL_Event ev;
		while (SDL_PollEvent(&ev))
			if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_TERMINATING)
				quitting = true; // let the copy finish or fail; it cleans up after itself
		if (job.copying)
			job.fraction = copyProgress() * 0.5;
		if (ren) {
			int w = 640, h = 480;
			SDL_GetCurrentRenderOutputSize(ren, &w, &h);
			const int scale = SDL_max(1, SDL_min(w, h) / 240);
			SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
			SDL_RenderClear(ren);
			std::string stage;
			{
				std::lock_guard<std::mutex> l(job.lock);
				stage = job.stage;
			}
			const float cx = w / 2.0f, cy = h / 2.0f;
			const std::string title = "IMPORTING THE GAME";
			drawText(ren, scale * 2, cx - title.size() * 8 * scale, cy - 60.0f * scale, title, 220, 40, 30);
			drawText(ren, scale, cx - stage.size() * 4 * scale, cy - 16.0f * scale, stage, 120, 255, 120);
			const float bw = w * 0.6f, bh = 10.0f * scale;
			SDL_FRect frame = { cx - bw / 2, cy + 6.0f * scale, bw, bh };
			SDL_SetRenderDrawColor(ren, 60, 60, 60, 255);
			SDL_RenderFillRect(ren, &frame);
			SDL_FRect bar = frame;
			bar.w = (float)(bw * SDL_clamp(job.fraction.load(), 0.0, 1.0));
			SDL_SetRenderDrawColor(ren, 120, 255, 120, 255);
			SDL_RenderFillRect(ren, &bar);
			SDL_RenderPresent(ren);
		} else {
			SDL_Delay(50);
		}
	}
	if (t)
		SDL_WaitThread(t, nullptr);
	g_prepareProgressHook = nullptr;
	g_prepareMessageHook = nullptr;
	g_job = nullptr;

	if (ren)
		SDL_DestroyRenderer(ren);
	if (win)
		SDL_DestroyWindow(win);
	return !quitting;
}

int askSource(bool afterError, const std::string &error) {
	std::string text;
	if (afterError)
		text = "That didn't work: " + error + "\n\n";
	text += "Templar plays your own copy of Crusader: No Remorse for DOS. Choose one of these:\n\n"
	        "- The GOG release's folder, copied onto this device.\n"
	        "- A disc image: GAME.GOG from the GOG release, or a CD image (.iso, or the .bin of a .bin/.cue).\n\n"
	        "The game's files are copied into the app. Nothing is uploaded.";
	const SDL_MessageBoxButtonData buttons[] = {
		{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit" },
		{ 0, 1, "Folder" },
		{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 2, "Disc image" },
	};
	SDL_MessageBoxData box;
	SDL_zero(box);
	box.flags = afterError ? SDL_MESSAGEBOX_WARNING : SDL_MESSAGEBOX_INFORMATION;
	box.title = "Import Crusader: No Remorse";
	box.message = text.c_str();
	box.numbuttons = 3;
	box.buttons = buttons;
	int choice = 0;
	if (!SDL_ShowMessageBox(&box, &choice)) {
		SDL_Log("Templar: message box failed: %s", SDL_GetError());
		return 0;
	}
	return choice;
}

} // End of anonymous namespace

bool androidImportGame(const Common::String &dataDir, const Common::String &gameId) {
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
		SDL_Log("Templar: no video for the import screen: %s", SDL_GetError());
		return false;
	}
	bool imported = false;
	bool afterError = false;
	std::string error;
	// A local debug build with the game bundled imports it without asking (once: if that
	// fails or the result isn't playable, the player is asked as usual).
	static bool triedBundled = false;
	if (!triedBundled && haveBundledGame()) {
		triedBundled = true;
		SDL_Log("Templar: game data missing, importing the copy bundled in this debug build");
		ImportJob job;
		job.dataDir = dataDir.c_str();
		job.gameId = gameId.c_str();
		job.bundled = true;
		if (!runWithProgress(job)) {
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
			return false;
		}
		if (job.result == 0) {
			SDL_Log("Templar: bundled import done");
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
			return true;
		}
		error = job.message.empty() ? "The bundled game files could not be imported." : job.message;
		SDL_Log("Templar: bundled import failed (%d): %s", job.result, error.c_str());
		afterError = true;
	}
	for (;;) {
		SDL_Log("Templar: game data missing, asking for the player's copy");
		const int choice = askSource(afterError, error);
		if (choice == 0)
			break;
		const bool folder = choice == 1;
		if (!startPick(folder)) {
			error = "Android's file picker could not be opened.";
			afterError = true;
			continue;
		}
		std::string uri;
		bool quitting = false;
		while (!pollPick(uri)) {
			SDL_Event ev;
			while (SDL_PollEvent(&ev))
				if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_TERMINATING)
					quitting = true;
			SDL_Delay(50);
		}
		if (quitting)
			break;
		if (uri.empty()) {
			afterError = false;
			continue; // backed out of the picker: ask again
		}
		SDL_Log("Templar: importing from %s", uri.c_str());

		ImportJob job;
		job.dataDir = dataDir.c_str();
		job.gameId = gameId.c_str();
		job.uri = uri;
		job.folder = folder;
		if (!runWithProgress(job))
			break;
		if (job.result == 0) {
			SDL_Log("Templar: import done");
			imported = true;
			break;
		}
		error = job.message.empty() ? "The import failed." : job.message;
		SDL_Log("Templar: import failed (%d): %s", job.result, error.c_str());
		afterError = true;
	}
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	return imported;
}

void androidRefreshRates(Common::Array<float> &rates) {
	rates.clear();
	Jni j;
	jmethodID m = j.ok() ? j.method("refreshRates", "()Ljava/lang/String;") : nullptr;
	if (!m)
		return;
	const std::string list = j.string((jstring)j.env->CallStaticObjectMethod(j.cls, m));
	j.clearException();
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
}

float androidRefreshHz() {
	Jni j;
	jmethodID m = j.ok() ? j.method("currentRefreshRate", "()F") : nullptr;
	if (!m)
		return 0.0f;
	const float hz = j.env->CallStaticFloatMethod(j.cls, m);
	j.clearException();
	return hz;
}

void androidRequestRefreshRate(float hz) {
	Jni j;
	jmethodID m = j.ok() ? j.method("requestRefreshRate", "(F)V") : nullptr;
	if (!m)
		return;
	j.env->CallStaticVoidMethod(j.cls, m, (jfloat)hz);
	j.clearException();
}

// ---------------------------------------------------------------------------
// Frame pacing: the game thread on the fastest cores
// ---------------------------------------------------------------------------
//
// The engine draws in software on one thread. Left to the scheduler, that
// thread ran on the mid cores held at about 60% clock, and now and then on
// an efficiency core, so a frame's drawing took anything from 8 to 40 ms and
// about one frame in twelve missed the display (scrolling stuttered, the
// smooth camera looked jerky). Phones and handhelds have one or a few cores
// that are much faster: run the game thread there.

void androidPinToFastCores() {
	long best = 0;
	cpu_set_t fast;
	CPU_ZERO(&fast);
	int count = 0;
	for (int cpu = 0; cpu < CPU_SETSIZE && cpu < 64; cpu++) {
		char path[96];
		snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu);
		FILE *f = fopen(path, "r");
		if (!f)
			break;
		long khz = 0;
		if (fscanf(f, "%ld", &khz) != 1)
			khz = 0;
		fclose(f);
		if (khz > best) {
			best = khz;
			CPU_ZERO(&fast);
			count = 0;
		}
		if (khz == best && khz > 0) {
			CPU_SET(cpu, &fast);
			count++;
		}
	}
	if (count == 0)
		return;
	const bool ok = sched_setaffinity(0, sizeof(fast), &fast) == 0;
	SDL_Log("Templar: game thread %s %d fastest core(s) (%ld MHz)", ok ? "pinned to" : "could not be pinned to", count, best / 1000);
}

// ---------------------------------------------------------------------------
// Updates (TemplarActivity: httpStart/httpPoll..., installApk)
// ---------------------------------------------------------------------------

bool androidHttpDownload(const std::string &url, const std::string &accept, const std::string &userAgent,
                         const std::string &path, const std::function<bool(int64_t, int64_t)> &progress,
                         std::string &error, int *status) {
	if (status)
		*status = 0;
	{
		Jni j;
		jmethodID m = j.ok() ? j.method("httpStart", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V") : nullptr;
		if (!m) {
			error = "The app isn't ready.";
			return false;
		}
		jstring a = j.env->NewStringUTF(url.c_str());
		jstring b = j.env->NewStringUTF(accept.c_str());
		jstring c = j.env->NewStringUTF(userAgent.c_str());
		jstring d = j.env->NewStringUTF(path.c_str());
		j.env->CallStaticVoidMethod(j.cls, m, a, b, c, d);
		j.clearException();
		j.env->DeleteLocalRef(a);
		j.env->DeleteLocalRef(b);
		j.env->DeleteLocalRef(c);
		j.env->DeleteLocalRef(d);
	}
	// The download runs on a Java thread: follow it.
	for (;;) {
		SDL_Delay(50);
		Jni j;
		if (!j.ok()) {
			error = "The app went away.";
			return false;
		}
		jmethodID mState = j.method("httpState", "()I");
		jmethodID mDone = j.method("httpDone", "()J");
		jmethodID mTotal = j.method("httpTotal", "()J");
		if (!mState || !mDone || !mTotal) {
			error = "The app isn't ready.";
			return false;
		}
		const int state = j.env->CallStaticIntMethod(j.cls, mState);
		const int64_t done = j.env->CallStaticLongMethod(j.cls, mDone);
		const int64_t total = j.env->CallStaticLongMethod(j.cls, mTotal);
		j.clearException();
		if (state == 0) {
			if (progress && !progress(done, total)) {
				jmethodID mCancel = j.method("httpCancel", "()V");
				if (mCancel)
					j.env->CallStaticVoidMethod(j.cls, mCancel);
				j.clearException();
			}
			continue;
		}
		jmethodID mStatus = j.method("httpStatus", "()I");
		if (status && mStatus)
			*status = j.env->CallStaticIntMethod(j.cls, mStatus);
		if (state == 1)
			return true;
		jmethodID mErr = j.method("httpError", "()Ljava/lang/String;");
		error = mErr ? j.string((jstring)j.env->CallStaticObjectMethod(j.cls, mErr)) : std::string("Download failed.");
		j.clearException();
		return false;
	}
}

std::string androidInstallApk(const std::string &path) {
	Jni j;
	jmethodID m = j.ok() ? j.method("installApk", "(Ljava/lang/String;)Ljava/lang/String;") : nullptr;
	if (!m)
		return "The app isn't ready.";
	jstring p = j.env->NewStringUTF(path.c_str());
	std::string r = j.string((jstring)j.env->CallStaticObjectMethod(j.cls, m, p));
	j.clearException();
	j.env->DeleteLocalRef(p);
	return r;
}

void androidPrepareUpdate() {
	Jni j;
	jmethodID m = j.ok() ? j.method("prepareUpdate", "()V") : nullptr;
	if (m)
		j.env->CallStaticVoidMethod(j.cls, m);
	j.clearException();
}

std::string androidInstallError() {
	Jni j;
	jmethodID m = j.ok() ? j.method("installError", "()Ljava/lang/String;") : nullptr;
	if (!m)
		return std::string();
	std::string r = j.string((jstring)j.env->CallStaticObjectMethod(j.cls, m));
	j.clearException();
	return r;
}

} // End of namespace Templar

#endif
