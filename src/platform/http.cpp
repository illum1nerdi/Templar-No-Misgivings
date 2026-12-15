/* Templar: No Misgivings
 *
 * HTTPS downloads (see http.h).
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

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#elif defined(__ANDROID__)
#include "platform/android-update.h"
#else
#include <dlfcn.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mutex>
#include <thread>
#include <vector>
extern char **environ;
#endif

namespace fs = std::filesystem;

namespace Templar {

#if defined(_WIN32)

// ---------------------------------------------------------------------------
// Windows: WinHTTP
// ---------------------------------------------------------------------------

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif

static std::wstring widen(const std::string &s) {
	if (s.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
	return w;
}

static std::string lastError(const char *what) {
	return std::string(what) + " failed (Windows error " + std::to_string((unsigned long)GetLastError()) + ")";
}

namespace {
struct Handle {
	HINTERNET h = nullptr;
	~Handle() {
		if (h)
			WinHttpCloseHandle(h);
	}
};
} // namespace

bool httpDownload(const HttpRequest &req, const fs::path &file, const HttpProgress &progress,
                  std::string &error, int *status) {
	if (status)
		*status = 0;
	const std::wstring url = widen(req.url);
	URL_COMPONENTS uc;
	memset(&uc, 0, sizeof(uc));
	uc.dwStructSize = sizeof(uc);
	wchar_t host[256], path[4096], extra[4096];
	uc.lpszHostName = host;
	uc.dwHostNameLength = 256;
	uc.lpszUrlPath = path;
	uc.dwUrlPathLength = 4096;
	uc.lpszExtraInfo = extra;
	uc.dwExtraInfoLength = 4096;
	if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
		error = "Bad address: " + req.url;
		return false;
	}
	const std::wstring object = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);

	const std::wstring ua = widen(req.userAgent.empty() ? std::string("Templar") : req.userAgent);
	Handle session, connect, request;
	session.h = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session.h) // before Windows 8.1
		session.h = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session.h) {
		error = lastError("WinHttpOpen");
		return false;
	}
	DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
	if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
		protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
		WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
	}
	WinHttpSetTimeouts(session.h, 15000, 15000, 30000, 30000);
	connect.h = WinHttpConnect(session.h, std::wstring(host, uc.dwHostNameLength).c_str(), uc.nPort, 0);
	if (!connect.h) {
		error = lastError("WinHttpConnect");
		return false;
	}
	request.h = WinHttpOpenRequest(connect.h, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
	                               WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
	if (!request.h) {
		error = lastError("WinHttpOpenRequest");
		return false;
	}
	std::wstring headers;
	if (!req.accept.empty())
		headers = L"Accept: " + widen(req.accept) + L"\r\n";
	if (!WinHttpSendRequest(request.h, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
	                        headers.empty() ? 0 : (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(request.h, nullptr)) {
		error = "Can't reach " + std::string(req.url.c_str()) + " (Windows error " + std::to_string((unsigned long)GetLastError()) + ")";
		return false;
	}
	DWORD code = 0, len = sizeof(code);
	WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
	                    &code, &len, WINHTTP_NO_HEADER_INDEX);
	if (status)
		*status = (int)code;
	if (code < 200 || code >= 300) {
		error = "The server answered " + std::to_string((unsigned long)code) + ".";
		return false;
	}
	DWORD total32 = 0;
	len = sizeof(total32);
	int64_t total = 0;
	if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
	                        &total32, &len, WINHTTP_NO_HEADER_INDEX))
		total = total32;

	std::ofstream out(file, std::ios::binary | std::ios::trunc);
	if (!out) {
		error = "Can't write " + file.u8string() + ".";
		return false;
	}
	std::vector<char> buf(1 << 16);
	int64_t done = 0;
	for (;;) {
		DWORD got = 0;
		if (!WinHttpReadData(request.h, buf.data(), (DWORD)buf.size(), &got)) {
			error = lastError("Downloading");
			out.close();
			std::error_code ec;
			fs::remove(file, ec);
			return false;
		}
		if (got == 0)
			break;
		out.write(buf.data(), got);
		done += got;
		if (progress && !progress(done, total)) {
			error = "Cancelled.";
			out.close();
			std::error_code ec;
			fs::remove(file, ec);
			return false;
		}
	}
	out.close();
	if (!out) {
		error = "Can't write " + file.u8string() + " (is the disk full?).";
		return false;
	}
	return true;
}

#elif defined(__ANDROID__)

// ---------------------------------------------------------------------------
// Android: TemplarActivity.httpDownload (Java's HttpURLConnection)
// ---------------------------------------------------------------------------

bool httpDownload(const HttpRequest &req, const fs::path &file, const HttpProgress &progress,
                  std::string &error, int *status) {
	return androidHttpDownload(req.url, req.accept, req.userAgent, file.u8string(), progress, error, status);
}

#else

// ---------------------------------------------------------------------------
// Linux and macOS: the system's libcurl, loaded at run time (nothing to link
// or ship); the curl program if there is no library.
// ---------------------------------------------------------------------------

namespace {

typedef void CURL;
struct CurlApi {
	void *lib = nullptr;
	int (*global_init)(long) = nullptr;
	CURL *(*easy_init)() = nullptr;
	int (*easy_setopt)(CURL *, int, ...) = nullptr;
	int (*easy_perform)(CURL *) = nullptr;
	int (*easy_getinfo)(CURL *, int, ...) = nullptr;
	void (*easy_cleanup)(CURL *) = nullptr;
	const char *(*easy_strerror)(int) = nullptr;
	void *(*slist_append)(void *, const char *) = nullptr;
	void (*slist_free_all)(void *) = nullptr;
};

// From curl/curl.h (stable ABI).
enum {
	kOptWriteData = 10001, kOptUrl = 10002, kOptUserAgent = 10018, kOptHttpHeader = 10023,
	kOptWriteFunction = 20011, kOptXferInfoFunction = 20219, kOptXferInfoData = 10057,
	kOptNoProgress = 43, kOptFailOnError = 45, kOptFollowLocation = 52, kOptMaxRedirs = 68,
	kOptConnectTimeout = 78, kOptLowSpeedLimit = 19, kOptLowSpeedTime = 20,
	kInfoResponseCode = 0x200000 + 2,
	kCurlGlobalDefault = 3,
	kCurleAbortedByCallback = 42
};

const CurlApi *curlApi() {
	static CurlApi api;
	static std::once_flag once;
	std::call_once(once, [] {
		if (getenv("TEMPLAR_HTTP_NO_LIBCURL"))
			return; // tests: use the curl program
		static const char *const kNames[] = {
#ifdef __APPLE__
			"/usr/lib/libcurl.4.dylib", "libcurl.4.dylib", "libcurl.dylib",
#else
			"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl-nss.so.4", "libcurl.so",
#endif
			nullptr
		};
		void *lib = nullptr;
		for (int i = 0; kNames[i] && !lib; i++)
			lib = dlopen(kNames[i], RTLD_NOW | RTLD_LOCAL);
		if (!lib)
			return;
		CurlApi a;
		a.lib = lib;
		a.global_init = (int (*)(long))dlsym(lib, "curl_global_init");
		a.easy_init = (CURL * (*)()) dlsym(lib, "curl_easy_init");
		a.easy_setopt = (int (*)(CURL *, int, ...))dlsym(lib, "curl_easy_setopt");
		a.easy_perform = (int (*)(CURL *))dlsym(lib, "curl_easy_perform");
		a.easy_getinfo = (int (*)(CURL *, int, ...))dlsym(lib, "curl_easy_getinfo");
		a.easy_cleanup = (void (*)(CURL *))dlsym(lib, "curl_easy_cleanup");
		a.easy_strerror = (const char *(*)(int))dlsym(lib, "curl_easy_strerror");
		a.slist_append = (void *(*)(void *, const char *))dlsym(lib, "curl_slist_append");
		a.slist_free_all = (void (*)(void *))dlsym(lib, "curl_slist_free_all");
		if (!a.global_init || !a.easy_init || !a.easy_setopt || !a.easy_perform || !a.easy_getinfo ||
		    !a.easy_cleanup || !a.easy_strerror || !a.slist_append || !a.slist_free_all) {
			dlclose(lib);
			return;
		}
		a.global_init(kCurlGlobalDefault);
		api = a;
	});
	return api.lib ? &api : nullptr;
}

struct Transfer {
	FILE *out = nullptr;
	const HttpProgress *progress = nullptr;
	bool writeFailed = false;
};

size_t onWrite(char *data, size_t size, size_t n, void *user) {
	Transfer *t = (Transfer *)user;
	const size_t wrote = fwrite(data, size, n, t->out);
	if (wrote != n)
		t->writeFailed = true;
	return wrote * size;
}

int onProgress(void *user, int64_t total, int64_t done, int64_t, int64_t) {
	Transfer *t = (Transfer *)user;
	if (t->progress && *t->progress && !(*t->progress)(done, total))
		return 1;
	return 0;
}

bool downloadLibcurl(const CurlApi &c, const HttpRequest &req, const fs::path &file, const HttpProgress &progress,
                     std::string &error, int *status) {
	CURL *h = c.easy_init();
	if (!h) {
		error = "libcurl failed to start.";
		return false;
	}
	Transfer t;
	t.progress = &progress;
	t.out = fopen(file.c_str(), "wb");
	if (!t.out) {
		c.easy_cleanup(h);
		error = "Can't write " + file.u8string() + ".";
		return false;
	}
	void *headers = nullptr;
	if (!req.accept.empty())
		headers = c.slist_append(headers, ("Accept: " + req.accept).c_str());
	c.easy_setopt(h, kOptUrl, req.url.c_str());
	c.easy_setopt(h, kOptUserAgent, req.userAgent.empty() ? "Templar" : req.userAgent.c_str());
	if (headers)
		c.easy_setopt(h, kOptHttpHeader, headers);
	c.easy_setopt(h, kOptFollowLocation, 1L);
	c.easy_setopt(h, kOptMaxRedirs, 10L);
	c.easy_setopt(h, kOptFailOnError, 1L);
	c.easy_setopt(h, kOptConnectTimeout, 15L);
	c.easy_setopt(h, kOptLowSpeedLimit, 1L);
	c.easy_setopt(h, kOptLowSpeedTime, 30L);
	c.easy_setopt(h, kOptWriteFunction, onWrite);
	c.easy_setopt(h, kOptWriteData, &t);
	c.easy_setopt(h, kOptNoProgress, 0L);
	c.easy_setopt(h, kOptXferInfoFunction, onProgress);
	c.easy_setopt(h, kOptXferInfoData, &t);
	const int r = c.easy_perform(h);
	long code = 0;
	c.easy_getinfo(h, kInfoResponseCode, &code);
	if (status)
		*status = (int)code;
	c.easy_cleanup(h);
	if (headers)
		c.slist_free_all(headers);
	const bool closed = fclose(t.out) == 0;
	if (r != 0 || t.writeFailed || !closed) {
		if (r == kCurleAbortedByCallback)
			error = "Cancelled.";
		else if (t.writeFailed || !closed)
			error = "Can't write " + file.u8string() + " (is the disk full?).";
		else if (code >= 300)
			error = "The server answered " + std::to_string(code) + ".";
		else
			error = c.easy_strerror(r);
		std::error_code ec;
		fs::remove(file, ec);
		return false;
	}
	return true;
}

bool downloadCurlProgram(const HttpRequest &req, const fs::path &file, const HttpProgress &progress,
                         std::string &error, int *status) {
	std::vector<std::string> args = { "curl", "-sS", "-f", "-L", "--max-redirs", "10", "--connect-timeout", "15",
	                                  "-A", req.userAgent.empty() ? std::string("Templar") : req.userAgent,
	                                  "-o", file.u8string() };
	if (!req.accept.empty()) {
		args.push_back("-H");
		args.push_back("Accept: " + req.accept);
	}
	args.push_back(req.url);
	std::vector<char *> argv;
	for (auto &a : args)
		argv.push_back(&a[0]);
	argv.push_back(nullptr);
	pid_t pid;
	if (posix_spawnp(&pid, "curl", nullptr, nullptr, argv.data(), environ) != 0) {
		error = "No way to download here (neither libcurl nor the curl program was found).";
		return false;
	}
	int st = 0;
	for (;;) {
		const pid_t w = waitpid(pid, &st, WNOHANG);
		if (w == pid)
			break;
		if (w < 0) {
			error = "curl failed.";
			return false;
		}
		struct stat sb;
		const int64_t done = stat(file.c_str(), &sb) == 0 ? (int64_t)sb.st_size : 0;
		if (progress && !progress(done, 0)) {
			kill(pid, SIGTERM);
			waitpid(pid, &st, 0);
			std::error_code ec;
			fs::remove(file, ec);
			error = "Cancelled.";
			return false;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
		const int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
		error = code == 22 ? "The server answered with an error." : "curl failed (exit " + std::to_string(code) + ").";
		if (status && code == 22)
			*status = 404;
		std::error_code ec;
		fs::remove(file, ec);
		return false;
	}
	if (status)
		*status = 200;
	return true;
}

} // namespace

bool httpDownload(const HttpRequest &req, const fs::path &file, const HttpProgress &progress,
                  std::string &error, int *status) {
	if (status)
		*status = 0;
	if (const CurlApi *c = curlApi())
		return downloadLibcurl(*c, req, file, progress, error, status);
	return downloadCurlProgram(req, file, progress, error, status);
}

#endif

bool httpGetString(const HttpRequest &req, const fs::path &tempFile, std::string &body, std::string &error, int *status) {
	body.clear();
	int code = 0;
	const bool ok = httpDownload(req, tempFile, HttpProgress(), error, &code);
	if (status)
		*status = code;
	// GitHub explains errors in the body (rate limits): read it either way.
	std::ifstream in(tempFile, std::ios::binary);
	if (in) {
		std::ostringstream ss;
		ss << in.rdbuf();
		body = ss.str();
	}
	in.close();
	std::error_code ec;
	fs::remove(tempFile, ec);
	return ok;
}

} // End of namespace Templar
