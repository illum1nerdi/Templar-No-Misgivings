/* Templar: No Misgivings
 *
 * Remastered samples (see remaster.h and docs/audio.md).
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
#include "audio/remaster.h"
#include "audio/templar-audio.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

namespace fs = std::filesystem;

namespace Templar {

static const char kMagic[8] = { 'T', 'P', 'L', 'R', 'M', 'S', 'T', 'R' };

uint64_t remasterHash(const int8_t *data, size_t len) {
	uint64_t h = 1469598103934665603ULL;
	for (size_t i = 0; i < len; i++) {
		h ^= (uint8_t)data[i];
		h *= 1099511628211ULL;
	}
	h ^= len;
	h *= 1099511628211ULL;
	return h;
}

// ---------------------------------------------------------------------------
// The cleanup
// ---------------------------------------------------------------------------

namespace {

const int kFft = 512;  // 46 ms at 11 kHz
const int kHop = 128;  // 75% overlap

void fft(std::complex<float> *a, int n) {
	for (int i = 1, j = 0; i < n; i++) {
		int bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j)
			std::swap(a[i], a[j]);
	}
	for (int len = 2; len <= n; len <<= 1) {
		const float ang = -2.0f * (float)M_PI / len;
		const std::complex<float> wl(std::cos(ang), std::sin(ang));
		for (int i = 0; i < n; i += len) {
			std::complex<float> w(1.0f, 0.0f);
			for (int k = 0; k < len / 2; k++) {
				const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
				a[i + k] = u + v;
				a[i + k + len / 2] = u - v;
				w *= wl;
			}
		}
	}
}

void ifft(std::complex<float> *a, int n) {
	for (int i = 0; i < n; i++)
		a[i] = std::conj(a[i]);
	fft(a, n);
	for (int i = 0; i < n; i++)
		a[i] = std::conj(a[i]) / (float)n;
}

} // namespace

std::vector<int16_t> remasterSample(const int8_t *data, size_t len) {
	std::vector<int16_t> out(len);
	if (!len)
		return out;

	// 8-bit to float, without the DC offset (8-bit recordings often sit a step off zero).
	double mean = 0;
	for (size_t i = 0; i < len; i++)
		mean += data[i];
	mean /= (double)len;
	const int pad = kFft;
	const size_t total = len + 2 * pad;
	std::vector<float> x(total, 0.0f);
	for (size_t i = 0; i < len; i++)
		x[pad + i] = (float)((data[i] - mean) / 128.0);

	// sqrt-Hann analysis and synthesis windows; the overlap sum is divided out per sample.
	float win[kFft];
	double winPow = 0;
	for (int i = 0; i < kFft; i++) {
		win[i] = (float)std::sqrt(0.5 - 0.5 * std::cos(2.0 * M_PI * i / kFft));
		winPow += win[i] * win[i];
	}
	const int frames = (int)((total - kFft) / kHop) + 1;
	const int bins = kFft / 2 + 1;

	// Spectra of every frame.
	std::vector<std::complex<float>> spec((size_t)frames * kFft);
	std::vector<float> power((size_t)frames * bins);
	for (int f = 0; f < frames; f++) {
		std::complex<float> *s = &spec[(size_t)f * kFft];
		for (int i = 0; i < kFft; i++)
			s[i] = x[(size_t)f * kHop + i] * win[i];
		fft(s, kFft);
		for (int b = 0; b < bins; b++)
			power[(size_t)f * bins + b] = std::norm(s[b]);
	}

	// Noise floor per bin. 8-bit quantisation is flat noise of q^2/12 per sample
	// (q = 1/128). On longer clips the recording's own hiss is measured too: the
	// quiet end (15th percentile) of each bin, scaled to a mean and capped so that steady tones survive.
	const float quant = (float)((1.0 / 128.0) * (1.0 / 128.0) / 12.0 * winPow);
	std::vector<float> noise(bins, quant);
	// Frames that hold signal (not the zero padding).
	const int f0 = pad / kHop, f1 = std::max(f0 + 1, (int)((pad + len) / kHop) - kFft / kHop);
	if (f1 - f0 >= 12) {
		std::vector<float> col;
		for (int b = 0; b < bins; b++) {
			col.clear();
			for (int f = f0; f < f1; f++)
				col.push_back(power[(size_t)f * bins + b]);
			const size_t k = col.size() * 15 / 100;
			std::nth_element(col.begin(), col.begin() + k, col.end());
			// The 15th percentile of an exponentially distributed power is 0.16 of its mean.
			noise[b] = std::min(std::max(quant, col[k] * 6.15f), quant * 10.0f);
		}
	}

	// Spectral subtraction gain, held for a few frames on the way down (less
	// "musical noise"), smoothed across neighbouring bins, never below -15 dB.
	const float alpha = 2.0f, floorGain = 0.18f;
	std::vector<float> held(bins, 1.0f), g(bins), gs(bins);
	std::vector<float> y(total, 0.0f), wsum(total, 0.0f);
	for (int f = 0; f < frames; f++) {
		std::complex<float> *s = &spec[(size_t)f * kFft];
		for (int b = 0; b < bins; b++) {
			const float p = power[(size_t)f * bins + b];
			float gain = p > 0 ? 1.0f - alpha * noise[b] / p : 0.0f;
			gain = std::sqrt(std::max(gain, 0.0f));
			gain = std::max(gain, held[b] * 0.65f);
			held[b] = gain;
			g[b] = gain;
		}
		for (int b = 0; b < bins; b++) {
			const float l = g[std::max(b - 1, 0)], r = g[std::min(b + 1, bins - 1)];
			gs[b] = std::max(floorGain, 0.25f * l + 0.5f * g[b] + 0.25f * r);
		}
		for (int b = 0; b < bins; b++) {
			s[b] *= gs[b];
			if (b > 0 && b < kFft / 2)
				s[kFft - b] = std::conj(s[b]);
		}
		ifft(s, kFft);
		for (int i = 0; i < kFft; i++) {
			y[(size_t)f * kHop + i] += s[i].real() * win[i];
			wsum[(size_t)f * kHop + i] += win[i] * win[i];
		}
	}

	for (size_t i = 0; i < len; i++) {
		const float w = wsum[pad + i];
		const float v = w > 1e-6f ? y[pad + i] / w : 0.0f;
		out[i] = (int16_t)std::max(-32768L, std::min(32767L, std::lrint(v * 32768.0f)));
	}
	return out;
}

// ---------------------------------------------------------------------------
// Finding the samples in the game's files
// ---------------------------------------------------------------------------

namespace {

std::string lower(std::string s) {
	for (char &c : s)
		c = (char)std::tolower((unsigned char)c);
	return s;
}

fs::path findChild(const fs::path &dir, const std::string &name) {
	std::error_code ec;
	for (const auto &e : fs::directory_iterator(dir, ec))
		if (lower(e.path().filename().u8string()) == name)
			return e.path();
	return fs::path();
}

bool readFile(const fs::path &p, std::vector<uint8_t> &out) {
	std::ifstream in(p, std::ios::binary);
	if (!in)
		return false;
	out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	return true;
}

uint32_t le32(const uint8_t *p) {
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

struct Piece {
	const int8_t *data;
	size_t len;
};

/** Sound effects and speech: ASFX entries of the sound flex (32-byte header, then 8-bit signed 11025 Hz). */
void soundFlexPieces(const std::vector<uint8_t> &f, std::vector<Piece> &out) {
	if (f.size() < 0x80)
		return;
	const uint32_t count = le32(&f[0x54]);
	for (uint32_t i = 1; i < count && 0x80 + 8 * (i + 1) <= f.size(); i++) {
		const uint32_t off = le32(&f[0x80 + 8 * i]), size = le32(&f[0x80 + 8 * i + 4]);
		if (size <= 32 || (uint64_t)off + size > f.size() || memcmp(&f[off], "ASFX", 4) != 0)
			continue;
		out.push_back(Piece{ (const int8_t *)&f[off + 32], size - 32 });
	}
}

/** Music instruments: the 8-bit samples at the end of an AMF ("ASYLUM Music Format") module. */
void amfPieces(const std::vector<uint8_t> &f, std::vector<Piece> &out) {
	if (f.size() < 38 + 256 + 64 * 37 || memcmp(&f[0], "ASYLUM Music Format V1.0", 24) != 0)
		return;
	const int numSamples = f[34], numPatterns = f[35];
	size_t pos = 38 + 256 + 64 * 37 + (size_t)numPatterns * 64 * 8 * 4;
	for (int i = 0; i < numSamples && i < 64; i++) {
		const size_t len = le32(&f[38 + 256 + i * 37 + 25]);
		if (pos + len > f.size())
			break;
		if (len)
			out.push_back(Piece{ (const int8_t *)&f[pos], len });
		pos += len;
	}
}

} // namespace

bool buildRemasterCache(const std::string &gameDir, const std::string &cacheFile, RemasterStats *stats) {
	const auto t0 = std::chrono::steady_clock::now();
	const fs::path soundDir = findChild(fs::u8path(gameDir), "sound");
	if (soundDir.empty())
		return false;

	std::vector<std::vector<uint8_t>> files;
	std::vector<Piece> pieces;
	std::error_code ec;
	std::vector<fs::path> paths;
	for (const auto &e : fs::directory_iterator(soundDir, ec))
		paths.push_back(e.path());
	std::sort(paths.begin(), paths.end());
	files.reserve(paths.size());
	for (const fs::path &p : paths) {
		const std::string n = lower(p.filename().u8string());
		const bool flex = n == "sound.flx", amf = n.size() > 4 && n.substr(n.size() - 4) == ".amf";
		if (!flex && !amf)
			continue;
		files.emplace_back();
		if (!readFile(p, files.back()))
			continue;
		if (flex)
			soundFlexPieces(files.back(), pieces);
		else
			amfPieces(files.back(), pieces);
	}
	// The same sample can appear more than once.
	std::map<uint64_t, Piece> unique;
	for (const Piece &p : pieces)
		unique.emplace(remasterHash(p.data, p.len), p);
	if (unique.empty())
		return false;

	std::vector<std::pair<uint64_t, Piece>> work(unique.begin(), unique.end());
	std::vector<std::vector<int16_t>> results(work.size());
	std::atomic<size_t> next(0);
	const int threads = std::max(1, std::min(8, (int)std::thread::hardware_concurrency()));
	auto worker = [&]() {
		for (size_t i; (i = next++) < work.size();)
			results[i] = remasterSample(work[i].second.data, work[i].second.len);
	};
	std::vector<std::thread> pool;
	for (int t = 1; t < threads; t++)
		pool.emplace_back(worker);
	worker();
	for (std::thread &t : pool)
		t.join();

	// TPLRMSTR, recipe, count, then (hash, offset, length) entries and the 16-bit data.
	const fs::path out = fs::u8path(cacheFile);
	fs::create_directories(out.parent_path(), ec);
	const fs::path tmp = out.u8string() + ".tmp";
	{
		std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
		if (!o)
			return false;
		const uint32_t recipe = kRemasterRecipe, count = (uint32_t)work.size();
		o.write(kMagic, 8);
		o.write((const char *)&recipe, 4);
		o.write((const char *)&count, 4);
		uint64_t offset = 16 + (uint64_t)count * 20;
		for (size_t i = 0; i < work.size(); i++) {
			const uint32_t len = (uint32_t)results[i].size();
			o.write((const char *)&work[i].first, 8);
			o.write((const char *)&offset, 8);
			o.write((const char *)&len, 4);
			offset += (uint64_t)len * 2;
		}
		for (const auto &r : results)
			o.write((const char *)r.data(), r.size() * 2);
		if (!o)
			return false;
	}
	fs::remove(out, ec);
	fs::rename(tmp, out, ec);
	if (ec)
		return false;
	if (stats) {
		stats->samples = (int)work.size();
		stats->frames = 0;
		for (const auto &w : work)
			stats->frames += w.second.len;
		stats->threads = threads;
		stats->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	}
	return true;
}

// ---------------------------------------------------------------------------
// Using the cache
// ---------------------------------------------------------------------------

namespace {

struct Entry {
	uint64_t offset;
	uint32_t len;
};

std::mutex g_mutex;
std::map<uint64_t, Entry> g_index;
std::string g_cacheFile;
std::atomic<bool> g_ready(false);
struct Builder {
	std::thread thread;
	~Builder() {
		if (thread.joinable())
			thread.join();
	}
} g_builder;

bool loadIndex(const std::string &cacheFile) {
	std::ifstream in(fs::u8path(cacheFile), std::ios::binary);
	char magic[8];
	uint32_t recipe = 0, count = 0;
	if (!in.read(magic, 8) || memcmp(magic, kMagic, 8) != 0 || !in.read((char *)&recipe, 4) ||
	    recipe != kRemasterRecipe || !in.read((char *)&count, 4))
		return false;
	std::map<uint64_t, Entry> index;
	for (uint32_t i = 0; i < count; i++) {
		uint64_t h, off;
		uint32_t len;
		if (!in.read((char *)&h, 8) || !in.read((char *)&off, 8) || !in.read((char *)&len, 4))
			return false;
		index[h] = Entry{ off, len };
	}
	std::lock_guard<std::mutex> lock(g_mutex);
	g_index.swap(index);
	g_cacheFile = cacheFile;
	return true;
}

} // namespace

bool remasterCacheValid(const std::string &cacheFile) {
	std::ifstream in(fs::u8path(cacheFile), std::ios::binary);
	char magic[8];
	uint32_t recipe = 0;
	return in.read(magic, 8) && memcmp(magic, kMagic, 8) == 0 && in.read((char *)&recipe, 4) && recipe == kRemasterRecipe;
}

static std::string g_startGameDir, g_startCacheFile;

void ensureRemasterBuilding() {
	if (!g_ready && !g_startCacheFile.empty())
		startRemaster(g_startGameDir, g_startCacheFile, true);
}

void startRemaster(const std::string &gameDir, const std::string &cacheFile, bool buildIfMissing) {
	g_startGameDir = gameDir;
	g_startCacheFile = cacheFile;
	if (loadIndex(cacheFile)) {
		g_ready = true;
		return;
	}
	if (!buildIfMissing || g_builder.thread.joinable())
		return;
	g_builder.thread = std::thread([gameDir, cacheFile]() {
		RemasterStats st;
		if (buildRemasterCache(gameDir, cacheFile, &st) && loadIndex(cacheFile)) {
			g_ready = true;
			fprintf(stderr, "Remastered %d samples in %.1f s (%d threads)\n", st.samples, st.seconds, st.threads);
		}
	});
}

bool remasterReady() {
	return g_ready;
}

void waitForRemaster() {
	if (g_builder.thread.joinable())
		g_builder.thread.join();
}

bool remasteredSampleInto(const int8 *data, uint32 len, int16 *out) {
	std::vector<int16_t> v;
	if (!remasteredSample((const int8_t *)data, len, v))
		return false;
	memcpy(out, v.data(), (size_t)len * 2);
	return true;
}

bool remasteredSample(const int8_t *data, size_t len, std::vector<int16_t> &out) {
	if (!g_ready)
		return false;
	const uint64_t h = remasterHash(data, len);
	Entry e;
	std::string file;
	{
		std::lock_guard<std::mutex> lock(g_mutex);
		auto it = g_index.find(h);
		if (it == g_index.end() || it->second.len != len)
			return false;
		e = it->second;
		file = g_cacheFile;
	}
	std::ifstream in(fs::u8path(file), std::ios::binary);
	out.resize(len);
	return in.seekg((std::streamoff)e.offset) && in.read((char *)out.data(), (std::streamsize)len * 2);
}

} // End of namespace Templar
