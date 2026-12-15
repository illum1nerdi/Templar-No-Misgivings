/* Templar: No Misgivings
 *
 * Update checker: versions, release JSON, SHA-256, zips and the file swap
 * (see update-logic.h).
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

#include "platform/update-logic.h"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <system_error>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace Templar {
namespace Update {

// ---------------------------------------------------------------------------
// Versions
// ---------------------------------------------------------------------------

std::vector<int> parseVersion(const std::string &s) {
	std::vector<int> parts;
	size_t i = 0;
	if (i < s.size() && (s[i] == 'v' || s[i] == 'V'))
		i++;
	while (i < s.size()) {
		if (!isdigit((unsigned char)s[i]))
			break;
		long n = 0;
		while (i < s.size() && isdigit((unsigned char)s[i])) {
			n = n * 10 + (s[i] - '0');
			if (n > 1000000000)
				return std::vector<int>();
			i++;
		}
		parts.push_back((int)n);
		if (i < s.size() && s[i] == '.' && i + 1 < s.size() && isdigit((unsigned char)s[i + 1]))
			i++;
		else
			break;
	}
	// Only a suffix like "-beta" or "+build" may follow.
	if (i < s.size() && s[i] != '-' && s[i] != '+')
		return std::vector<int>();
	return parts;
}

int compareVersions(const std::string &a, const std::string &b) {
	const std::vector<int> va = parseVersion(a), vb = parseVersion(b);
	const size_t n = std::max(va.size(), vb.size());
	for (size_t i = 0; i < n; i++) {
		const int x = i < va.size() ? va[i] : 0;
		const int y = i < vb.size() ? vb[i] : 0;
		if (x != y)
			return x < y ? -1 : 1;
	}
	return 0;
}

bool isNewer(const std::string &candidate, const std::string &current) {
	if (parseVersion(candidate).empty() || parseVersion(current).empty())
		return false;
	return compareVersions(candidate, current) > 0;
}

// ---------------------------------------------------------------------------
// A small JSON reader: enough for GitHub's release object
// ---------------------------------------------------------------------------

namespace {

struct Json {
	enum Type { kNull, kBool, kNumber, kString, kArray, kObject } type = kNull;
	bool b = false;
	double num = 0;
	std::string str;
	std::vector<Json> items;
	std::vector<std::pair<std::string, Json>> members;

	const Json *get(const char *key) const {
		for (const auto &m : members)
			if (m.first == key)
				return &m.second;
		return nullptr;
	}
	std::string getString(const char *key) const {
		const Json *j = get(key);
		return j && j->type == kString ? j->str : std::string();
	}
	bool getBool(const char *key) const {
		const Json *j = get(key);
		return j && j->type == kBool && j->b;
	}
	double getNumber(const char *key) const {
		const Json *j = get(key);
		return j && j->type == kNumber ? j->num : 0.0;
	}
};

class JsonReader {
public:
	explicit JsonReader(const std::string &s) : _s(s) {}

	bool parse(Json &out) {
		if (!value(out, 0))
			return false;
		ws();
		return _i == _s.size();
	}

private:
	void ws() {
		while (_i < _s.size() && (_s[_i] == ' ' || _s[_i] == '\t' || _s[_i] == '\n' || _s[_i] == '\r'))
			_i++;
	}

	bool literal(const char *word) {
		const size_t n = strlen(word);
		if (_s.compare(_i, n, word) != 0)
			return false;
		_i += n;
		return true;
	}

	static void utf8(std::string &out, uint32_t c) {
		if (c < 0x80) {
			out += (char)c;
		} else if (c < 0x800) {
			out += (char)(0xC0 | (c >> 6));
			out += (char)(0x80 | (c & 0x3F));
		} else if (c < 0x10000) {
			out += (char)(0xE0 | (c >> 12));
			out += (char)(0x80 | ((c >> 6) & 0x3F));
			out += (char)(0x80 | (c & 0x3F));
		} else {
			out += (char)(0xF0 | (c >> 18));
			out += (char)(0x80 | ((c >> 12) & 0x3F));
			out += (char)(0x80 | ((c >> 6) & 0x3F));
			out += (char)(0x80 | (c & 0x3F));
		}
	}

	bool hex4(uint32_t &c) {
		if (_i + 4 > _s.size())
			return false;
		c = 0;
		for (int k = 0; k < 4; k++) {
			const char h = _s[_i++];
			c <<= 4;
			if (h >= '0' && h <= '9') c |= h - '0';
			else if (h >= 'a' && h <= 'f') c |= h - 'a' + 10;
			else if (h >= 'A' && h <= 'F') c |= h - 'A' + 10;
			else return false;
		}
		return true;
	}

	bool string(std::string &out) {
		if (_i >= _s.size() || _s[_i] != '"')
			return false;
		_i++;
		while (_i < _s.size()) {
			const char c = _s[_i++];
			if (c == '"')
				return true;
			if ((unsigned char)c < 0x20)
				return false;
			if (c != '\\') {
				out += c;
				continue;
			}
			if (_i >= _s.size())
				return false;
			const char e = _s[_i++];
			switch (e) {
			case '"': out += '"'; break;
			case '\\': out += '\\'; break;
			case '/': out += '/'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'n': out += '\n'; break;
			case 'r': out += '\r'; break;
			case 't': out += '\t'; break;
			case 'u': {
				uint32_t cp;
				if (!hex4(cp))
					return false;
				if (cp >= 0xD800 && cp < 0xDC00 && _i + 6 <= _s.size() && _s[_i] == '\\' && _s[_i + 1] == 'u') {
					_i += 2;
					uint32_t lo;
					if (!hex4(lo))
						return false;
					if (lo >= 0xDC00 && lo < 0xE000)
						cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
				}
				utf8(out, cp);
				break;
			}
			default:
				return false;
			}
		}
		return false;
	}

	bool value(Json &out, int depth) {
		if (depth > 64)
			return false;
		ws();
		if (_i >= _s.size())
			return false;
		const char c = _s[_i];
		if (c == '{') {
			out.type = Json::kObject;
			_i++;
			ws();
			if (_i < _s.size() && _s[_i] == '}') {
				_i++;
				return true;
			}
			for (;;) {
				ws();
				std::string key;
				if (!string(key))
					return false;
				ws();
				if (_i >= _s.size() || _s[_i] != ':')
					return false;
				_i++;
				out.members.emplace_back(key, Json());
				if (!value(out.members.back().second, depth + 1))
					return false;
				ws();
				if (_i < _s.size() && _s[_i] == ',') {
					_i++;
					continue;
				}
				if (_i < _s.size() && _s[_i] == '}') {
					_i++;
					return true;
				}
				return false;
			}
		}
		if (c == '[') {
			out.type = Json::kArray;
			_i++;
			ws();
			if (_i < _s.size() && _s[_i] == ']') {
				_i++;
				return true;
			}
			for (;;) {
				out.items.emplace_back();
				if (!value(out.items.back(), depth + 1))
					return false;
				ws();
				if (_i < _s.size() && _s[_i] == ',') {
					_i++;
					continue;
				}
				if (_i < _s.size() && _s[_i] == ']') {
					_i++;
					return true;
				}
				return false;
			}
		}
		if (c == '"') {
			out.type = Json::kString;
			return string(out.str);
		}
		if (literal("true")) {
			out.type = Json::kBool;
			out.b = true;
			return true;
		}
		if (literal("false")) {
			out.type = Json::kBool;
			return true;
		}
		if (literal("null"))
			return true;
		if (c == '-' || isdigit((unsigned char)c)) {
			const size_t start = _i;
			_i++;
			while (_i < _s.size() && (isdigit((unsigned char)_s[_i]) || _s[_i] == '.' || _s[_i] == 'e' ||
			                          _s[_i] == 'E' || _s[_i] == '+' || _s[_i] == '-'))
				_i++;
			out.type = Json::kNumber;
			out.num = strtod(_s.substr(start, _i - start).c_str(), nullptr);
			return true;
		}
		return false;
	}

	const std::string &_s;
	size_t _i = 0;
};

std::string lower(std::string s) {
	for (char &c : s)
		c = (char)tolower((unsigned char)c);
	return s;
}

bool endsWith(const std::string &s, const std::string &end) {
	return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

} // namespace

bool parseRelease(const std::string &json, Release &out, std::string *error) {
	out = Release();
	Json root;
	if (!JsonReader(json).parse(root) || root.type != Json::kObject) {
		if (error)
			*error = "The answer from GitHub isn't JSON.";
		return false;
	}
	out.tag = root.getString("tag_name");
	if (out.tag.empty()) {
		const std::string msg = root.getString("message");
		if (error)
			*error = msg.empty() ? "GitHub's answer has no release in it." : "GitHub: " + msg;
		return false;
	}
	out.version = out.tag;
	if (!out.version.empty() && (out.version[0] == 'v' || out.version[0] == 'V'))
		out.version.erase(0, 1);
	if (parseVersion(out.version).empty()) {
		if (error)
			*error = "The latest release's tag (" + out.tag + ") isn't a version number.";
		return false;
	}
	out.name = root.getString("name");
	out.page = root.getString("html_url");
	out.draft = root.getBool("draft");
	out.prerelease = root.getBool("prerelease");
	const Json *assets = root.get("assets");
	if (assets && assets->type == Json::kArray) {
		for (const Json &a : assets->items) {
			if (a.type != Json::kObject)
				continue;
			Asset as;
			as.name = a.getString("name");
			as.url = a.getString("browser_download_url");
			as.size = (int64_t)a.getNumber("size");
			const std::string digest = lower(a.getString("digest"));
			if (digest.compare(0, 7, "sha256:") == 0 && digest.size() == 7 + 64)
				as.sha256 = digest.substr(7);
			if (!as.name.empty() && !as.url.empty())
				out.assets.push_back(as);
		}
	}
	return true;
}

const char *assetSuffix(Kind kind) {
	switch (kind) {
	case kKindWindowsZip: return "-windows-x64.zip";
	case kKindLinuxTar: return "-linux-x64.tar.xz";
	case kKindAppImage: return "-linux-x86_64.AppImage";
	case kKindMacZip: return "-macos-universal.zip";
	case kKindAndroidApk: return "-android-arm64.apk";
	default: return "";
	}
}

const char *kindName(Kind kind) {
	switch (kind) {
	case kKindWindowsZip: return "windows-zip";
	case kKindLinuxTar: return "linux-tar";
	case kKindAppImage: return "appimage";
	case kKindMacZip: return "macos-app";
	case kKindAndroidApk: return "android-apk";
	default: return "none";
	}
}

const Asset *findAsset(const Release &r, Kind kind) {
	const std::string suffix = assetSuffix(kind);
	if (suffix.empty())
		return nullptr;
	// Prefer the exact name package_release.py gives it; any file with the right ending will do.
	const std::string exact = "Templar-No-Misgivings-v" + r.version + suffix;
	for (const Asset &a : r.assets)
		if (a.name == exact)
			return &a;
	for (const Asset &a : r.assets)
		if (endsWith(a.name, suffix))
			return &a;
	return nullptr;
}

// ---------------------------------------------------------------------------
// SHA-256
// ---------------------------------------------------------------------------

static const uint32_t kK[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

Sha256::Sha256() {
	static const uint32_t init[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
	                                  0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	memcpy(_h, init, sizeof(_h));
}

void Sha256::block(const uint8_t *p) {
	uint32_t w[64];
	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (int i = 16; i < 64; i++) {
		const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
		const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	uint32_t a = _h[0], b = _h[1], c = _h[2], d = _h[3], e = _h[4], f = _h[5], g = _h[6], h = _h[7];
	for (int i = 0; i < 64; i++) {
		const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
		const uint32_t ch = (e & f) ^ (~e & g);
		const uint32_t t1 = h + S1 + ch + kK[i] + w[i];
		const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
		const uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
		const uint32_t t2 = S0 + mj;
		h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
	}
	_h[0] += a; _h[1] += b; _h[2] += c; _h[3] += d; _h[4] += e; _h[5] += f; _h[6] += g; _h[7] += h;
}

void Sha256::update(const void *data, size_t len) {
	const uint8_t *p = (const uint8_t *)data;
	_len += len;
	while (len > 0) {
		const size_t n = std::min(len, (size_t)64 - _used);
		memcpy(_buf + _used, p, n);
		_used += n;
		p += n;
		len -= n;
		if (_used == 64) {
			block(_buf);
			_used = 0;
		}
	}
}

std::string Sha256::hex() {
	const uint64_t bits = _len * 8;
	const uint8_t one = 0x80, zero = 0;
	update(&one, 1);
	while (_used != 56)
		update(&zero, 1);
	uint8_t lenBytes[8];
	for (int i = 0; i < 8; i++)
		lenBytes[i] = (uint8_t)(bits >> (56 - 8 * i));
	update(lenBytes, 8);
	static const char *const digits = "0123456789abcdef";
	std::string out;
	for (uint32_t v : _h)
		for (int s = 28; s >= 0; s -= 4)
			out += digits[(v >> s) & 15];
	return out;
}

std::string sha256File(const fs::path &file) {
	std::ifstream in(file, std::ios::binary);
	if (!in)
		return std::string();
	Sha256 sha;
	std::vector<char> buf(1 << 16);
	while (in) {
		in.read(buf.data(), buf.size());
		const std::streamsize n = in.gcount();
		if (n > 0)
			sha.update(buf.data(), (size_t)n);
	}
	return sha.hex();
}

// ---------------------------------------------------------------------------
// Zip
// ---------------------------------------------------------------------------

namespace {

uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool fail(std::string *error, const std::string &msg) {
	if (error)
		*error = msg;
	return false;
}

/** A zip entry name as a relative path inside dest, or empty if it would escape. */
fs::path safeRelative(const std::string &name) {
	if (name.empty() || name[0] == '/' || name[0] == '\\' || name.find(':') != std::string::npos)
		return fs::path();
	fs::path rel;
	size_t start = 0;
	while (start <= name.size()) {
		size_t end = name.find_first_of("/\\", start);
		if (end == std::string::npos)
			end = name.size();
		const std::string part = name.substr(start, end - start);
		if (part == "..")
			return fs::path();
		if (!part.empty() && part != ".")
			rel /= fs::u8path(part);
		start = end + 1;
	}
	return rel;
}

} // namespace

bool extractZip(const fs::path &zip, const fs::path &dest, std::string *error) {
	std::ifstream in(zip, std::ios::binary | std::ios::ate);
	if (!in)
		return fail(error, "Can't open the downloaded zip.");
	const std::streamoff size = in.tellg();
	if (size < 22)
		return fail(error, "The downloaded zip is too short.");
	std::vector<uint8_t> data((size_t)size);
	in.seekg(0);
	in.read((char *)data.data(), size);
	if (!in)
		return fail(error, "Can't read the downloaded zip.");

	// End of central directory record: the last one, at most 64 KB of comment from the end.
	size_t eocd = std::string::npos;
	const size_t lowest = data.size() > 22 + 65535 ? data.size() - 22 - 65535 : 0;
	for (size_t i = data.size() - 22 + 1; i-- > lowest;) {
		if (rd32(&data[i]) == 0x06054b50) {
			eocd = i;
			break;
		}
	}
	if (eocd == std::string::npos)
		return fail(error, "The download isn't a zip file.");
	const uint16_t count = rd16(&data[eocd + 10]);
	const uint32_t cdSize = rd32(&data[eocd + 12]);
	const uint32_t cdOffset = rd32(&data[eocd + 16]);
	if (cdOffset == 0xFFFFFFFF || (uint64_t)cdOffset + cdSize > data.size())
		return fail(error, "The zip's directory is damaged (or it is a ZIP64 file).");

	std::error_code ec;
	fs::create_directories(dest, ec);
	size_t p = cdOffset;
	for (unsigned n = 0; n < count; n++) {
		if (p + 46 > data.size() || rd32(&data[p]) != 0x02014b50)
			return fail(error, "The zip's directory is damaged.");
		const uint16_t madeBy = rd16(&data[p + 4]);
		const uint16_t flags = rd16(&data[p + 8]);
		const uint16_t method = rd16(&data[p + 10]);
		const uint32_t crc = rd32(&data[p + 16]);
		const uint32_t csize = rd32(&data[p + 20]);
		const uint32_t usize = rd32(&data[p + 24]);
		const uint16_t nameLen = rd16(&data[p + 28]);
		const uint16_t extraLen = rd16(&data[p + 30]);
		const uint16_t commentLen = rd16(&data[p + 32]);
		const uint32_t extAttr = rd32(&data[p + 38]);
		const uint32_t local = rd32(&data[p + 42]);
		if (p + 46 + nameLen > data.size())
			return fail(error, "The zip's directory is damaged.");
		const std::string name((const char *)&data[p + 46], nameLen);
		p += 46 + nameLen + extraLen + commentLen;

		if (flags & 1)
			return fail(error, "The zip is encrypted.");
		if (csize == 0xFFFFFFFF || usize == 0xFFFFFFFF || local == 0xFFFFFFFF)
			return fail(error, "ZIP64 files aren't supported.");
		const fs::path rel = safeRelative(name);
		if (rel.empty())
			return fail(error, "The zip has an unsafe file name: " + name);
		const fs::path out = dest / rel;
		const bool unixHost = (madeBy >> 8) == 3;
		const uint32_t mode = unixHost ? (extAttr >> 16) : 0;
		const bool isDir = !name.empty() && (name.back() == '/' || name.back() == '\\');
		if (isDir || (mode & 0170000) == 0040000) {
			fs::create_directories(out, ec);
			continue;
		}

		if ((uint64_t)local + 30 > data.size() || rd32(&data[local]) != 0x04034b50)
			return fail(error, "The zip is damaged at " + name + ".");
		const size_t start = local + 30 + rd16(&data[local + 26]) + rd16(&data[local + 28]);
		if ((uint64_t)start + csize > data.size())
			return fail(error, "The zip is cut short at " + name + ".");

		std::vector<uint8_t> bytes;
		if (method == 0) {
			if (csize != usize)
				return fail(error, "The zip is damaged at " + name + ".");
			bytes.assign(data.begin() + start, data.begin() + start + csize);
		} else if (method == 8) {
			bytes.resize(usize);
			z_stream zs;
			memset(&zs, 0, sizeof(zs));
			if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)
				return fail(error, "zlib failed.");
			zs.next_in = const_cast<Bytef *>(&data[start]);
			zs.avail_in = csize;
			zs.next_out = bytes.empty() ? nullptr : bytes.data();
			zs.avail_out = usize;
			const int r = inflate(&zs, Z_FINISH);
			const uLong got = zs.total_out;
			inflateEnd(&zs);
			if (r != Z_STREAM_END || got != usize)
				return fail(error, "The zip is damaged at " + name + ".");
		} else {
			return fail(error, "The zip uses a compression this build can't unpack (" + name + ").");
		}
		if ((uint32_t)crc32(0L, bytes.empty() ? Z_NULL : bytes.data(), (uInt)bytes.size()) != crc)
			return fail(error, "The zip's checksum is wrong at " + name + ".");

		fs::create_directories(out.parent_path(), ec);
		if ((mode & 0170000) == 0120000) {
#ifdef _WIN32
			return fail(error, "The zip holds a symbolic link (" + name + "), which Windows builds don't use.");
#else
			const std::string target(bytes.begin(), bytes.end());
			if (target.empty() || target[0] == '/' || safeRelative(target).empty())
				return fail(error, "The zip has an unsafe link: " + name);
			fs::remove(out, ec);
			if (symlink(target.c_str(), out.c_str()) != 0)
				return fail(error, "Can't create the link " + name + ".");
			continue;
#endif
		}
		std::ofstream o(out, std::ios::binary | std::ios::trunc);
		if (!o)
			return fail(error, "Can't write " + out.u8string() + ".");
		if (!bytes.empty())
			o.write((const char *)bytes.data(), bytes.size());
		o.close();
		if (!o)
			return fail(error, "Can't write " + out.u8string() + " (is the disk full?).");
#ifndef _WIN32
		if (mode & 0777)
			chmod(out.c_str(), mode & 0777);
#endif
	}
	return true;
}

// ---------------------------------------------------------------------------
// Swapping a new build in
// ---------------------------------------------------------------------------

namespace {

const char *const kOldList = ".templar-update-old.txt";

fs::path oldName(const fs::path &target) {
	fs::path old = target;
	old += ".old";
	return old;
}

bool pathExists(const fs::path &p) {
	std::error_code ec;
	return fs::symlink_status(p, ec).type() != fs::file_type::not_found && !ec;
}

void removeAll(const fs::path &p) {
	std::error_code ec;
	fs::remove_all(p, ec);
}

bool swapEntry(const fs::path &src, const fs::path &dst, SwapLog &log, std::string *error) {
	std::error_code ec;
	const bool srcIsDir = fs::is_directory(fs::symlink_status(src, ec));
	if (pathExists(dst)) {
		const fs::path old = oldName(dst);
		// A leftover from an earlier update that couldn't be deleted yet.
		if (pathExists(old))
			removeAll(old);
		if (pathExists(old)) {
			// Still in use: give this one a numbered name instead.
			fs::path alt;
			for (int i = 2; i < 100; i++) {
				alt = dst;
				alt += ".old" + std::to_string(i);
				if (!pathExists(alt))
					break;
			}
			fs::rename(dst, alt, ec);
			if (!ec) {
				log.steps.push_back({ dst, alt });
				fs::rename(src, dst, ec);
				if (ec)
					return fail(error, "Can't move the new " + dst.filename().u8string() + " in: " + ec.message());
				return true;
			}
		} else {
			fs::rename(dst, old, ec);
			if (!ec) {
				log.steps.push_back({ dst, old });
				fs::rename(src, dst, ec);
				if (ec)
					return fail(error, "Can't move the new " + dst.filename().u8string() + " in: " + ec.message());
				return true;
			}
		}
		// The whole folder couldn't be renamed (a file in it is open): merge it file by file.
		if (srcIsDir && fs::is_directory(dst)) {
			for (const auto &e : fs::directory_iterator(src, ec)) {
				if (!swapEntry(e.path(), dst / e.path().filename(), log, error))
					return false;
			}
			return true;
		}
		return fail(error, "Can't replace " + dst.u8string() + ": " + ec.message());
	}
	fs::create_directories(dst.parent_path(), ec);
	fs::rename(src, dst, ec);
	if (ec)
		return fail(error, "Can't move the new " + dst.filename().u8string() + " in: " + ec.message());
	log.steps.push_back({ dst, fs::path() });
	return true;
}

} // namespace

bool swapIn(const fs::path &staged, const fs::path &root, SwapLog &log, std::string *error) {
	std::error_code ec;
	if (!fs::is_directory(staged, ec))
		return fail(error, "The unpacked update is missing.");
	std::vector<fs::path> entries;
	for (const auto &e : fs::directory_iterator(staged, ec))
		entries.push_back(e.path());
	std::sort(entries.begin(), entries.end());
	if (entries.empty())
		return fail(error, "The update is empty.");
	for (const fs::path &e : entries) {
		if (!swapEntry(e, root / e.filename(), log, error)) {
			swapBack(log);
			return false;
		}
	}
	// List the old files for the next start to delete.
	std::ofstream list(root / kOldList, std::ios::app);
	for (const auto &s : log.steps)
		if (!s.old.empty())
			list << s.old.u8string() << "\n";
	return true;
}

void swapBack(SwapLog &log) {
	std::error_code ec;
	for (auto it = log.steps.rbegin(); it != log.steps.rend(); ++it) {
		const fs::path broken = it->target.u8string() + ".failed";
		if (it->old.empty()) {
			fs::remove_all(it->target, ec);
			if (pathExists(it->target))
				fs::rename(it->target, broken, ec);
			continue;
		}
		// The new file may be running (Windows): rename it out of the way rather than delete it.
		fs::remove_all(it->target, ec);
		if (pathExists(it->target))
			fs::rename(it->target, broken, ec);
		fs::rename(it->old, it->target, ec);
	}
	log.steps.clear();
}

int removeOldFiles(const fs::path &root) {
	const fs::path listPath = root / kOldList;
	std::ifstream in(listPath);
	if (!in)
		return 0;
	std::vector<std::string> left;
	std::string line;
	while (std::getline(in, line)) {
		if (line.empty())
			continue;
		const fs::path p = fs::u8path(line);
		// Only ever things the swap named: inside root, ending .old or .oldN.
		const std::string name = p.filename().u8string();
		if (p.parent_path().u8string().compare(0, root.u8string().size(), root.u8string()) != 0 ||
		    name.find(".old") == std::string::npos)
			continue;
		removeAll(p);
		if (pathExists(p))
			left.push_back(line);
	}
	in.close();
	std::error_code ec;
	if (left.empty()) {
		fs::remove(listPath, ec);
	} else {
		std::ofstream out(listPath, std::ios::trunc);
		for (const auto &l : left)
			out << l << "\n";
	}
	return (int)left.size();
}

} // End of namespace Update
} // End of namespace Templar
