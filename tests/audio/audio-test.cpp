/* Templar: No Misgivings
 *
 * Offline checks of the audio stages (src/audio/): resamplers (including movie
 * audio fed through a queue that runs dry), music room,
 * output limiter and the remaster cleanup and cache. Needs no game data:
 * every signal is made here. Run by tests/run_tests.py --smoke-only.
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

#include "audio/audiostream.h"
#include "audio/mixer.h"
#include "audio/rate.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

static int g_fails = 0;

static void check(bool ok, const char *what, double value) {
	printf("%s %s (%.2f)\n", ok ? "ok  " : "FAIL", what, value);
	if (!ok)
		g_fails++;
}

class VectorStream : public Audio::AudioStream {
public:
	VectorStream(std::vector<int16> d, int rate, bool stereo = false) : _d(std::move(d)), _rate(rate), _stereo(stereo) {}
	int readBuffer(int16 *buffer, const int numSamples) override {
		const int n = (int)std::min<size_t>(numSamples, _d.size() - _pos);
		memcpy(buffer, _d.data() + _pos, n * 2);
		_pos += n;
		return n;
	}
	bool isStereo() const override { return _stereo; }
	int getRate() const override { return _rate; }
	bool endOfData() const override { return _pos >= _d.size(); }

private:
	std::vector<int16> _d;
	size_t _pos = 0;
	int _rate;
	bool _stereo;
};

/**
 * The contract of ScummVM's QueuingAudioStream (which needs g_system for its mutex): data
 * is queued in pieces, endOfData is true whenever the queue is empty, and endOfStream only
 * once finish() was called and the queue is empty.
 */
class TestQueue : public Audio::AudioStream {
public:
	explicit TestQueue(int rate) : _rate(rate) {}
	void queue(const std::vector<int16> &d) { _d.insert(_d.end(), d.begin(), d.end()); }
	void finish() { _finished = true; }
	int readBuffer(int16 *buffer, const int numSamples) override {
		const int n = (int)std::min<size_t>(numSamples, _d.size() - _pos);
		memcpy(buffer, _d.data() + _pos, n * 2);
		_pos += n;
		return n;
	}
	bool isStereo() const override { return false; }
	int getRate() const override { return _rate; }
	bool endOfData() const override { return _pos >= _d.size(); }
	bool endOfStream() const override { return _finished && endOfData(); }

private:
	std::vector<int16> _d;
	size_t _pos = 0;
	int _rate;
	bool _finished = false;
};

static std::vector<int16> sine(int rate, double hz, double seconds, double amp) {
	std::vector<int16> v((size_t)(rate * seconds));
	for (size_t i = 0; i < v.size(); i++)
		v[i] = (int16)std::lrint(amp * std::sin(2 * M_PI * hz * i / rate));
	return v;
}

/** Run a converter to the end; returns the left channel. */
static std::vector<double> convertAll(Audio::RateConverter *c, Audio::AudioStream &s) {
	std::vector<double> out;
	std::vector<int32> buf(2 * 512);
	for (int guard = 0; guard < 100000; guard++) {
		if (s.endOfData() && !c->needsDraining())
			break;
		std::fill(buf.begin(), buf.end(), 0);
		const int n = c->convert(s, (byte *)buf.data(), 4, 512, Audio::Mixer::kMaxMixerVolume, Audio::Mixer::kMaxMixerVolume, Audio::MIX_ADD);
		for (int i = 0; i < n; i++)
			out.push_back(buf[2 * i]);
		if (n == 0)
			break;
	}
	return out;
}

/** Power of x at frequency hz (single-bin DFT, Hann window), in dB relative to full scale. */
static double toneDb(const std::vector<double> &x, size_t from, size_t n, int rate, double hz) {
	double re = 0, im = 0, wsum = 0;
	for (size_t i = 0; i < n; i++) {
		const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / n);
		re += w * x[from + i] * std::cos(2 * M_PI * hz * i / rate);
		im += w * x[from + i] * std::sin(2 * M_PI * hz * i / rate);
		wsum += w;
	}
	const double amp = 2 * std::sqrt(re * re + im * im) / wsum;
	return 20 * std::log10(amp / 32768.0 + 1e-12);
}

static void testResamplers() {
	// An 11025 Hz tone of 3 kHz up to 48 kHz. The first image is at 11025 - 3000 = 8025 Hz.
	for (int sinc = 0; sinc < 2; sinc++) {
		VectorStream s(sine(11025, 3000, 1.0, 16000), 11025);
		Audio::RateConverter *c = Templar::makeRateConverterOfKind(sinc, 11025, 48000, false, true, false);
		std::vector<double> out = convertAll(c, s);
		delete c;
		const double tone = toneDb(out, 4800, 24000, 48000, 3000);
		const double image = toneDb(out, 4800, 24000, 48000, 8025);
		char what[128];
		snprintf(what, sizeof(what), "%s: output length 1 s at 48 kHz", sinc ? "sinc" : "hold");
		check(std::abs((double)out.size() - 48000) < 64, what, (double)out.size());
		snprintf(what, sizeof(what), "%s: tone level kept", sinc ? "sinc" : "hold");
		check(std::abs(tone - 20 * std::log10(16000 / 32768.0)) < (sinc ? 0.3 : 3.0), what, tone);
		snprintf(what, sizeof(what), "%s: image at 8025 Hz below the tone (dB)", sinc ? "sinc" : "hold");
		check(sinc ? image - tone < -70 : image - tone > -20, what, image - tone);
	}

	// Same rate in and out: an exact copy.
	{
		std::vector<int16> in = sine(48000, 1000, 0.1, 12000);
		VectorStream s(in, 48000);
		Audio::RateConverter *c = Templar::makeRateConverterOfKind(true, 48000, 48000, false, true, false);
		std::vector<double> out = convertAll(c, s);
		delete c;
		bool same = out.size() == in.size();
		for (size_t i = 0; same && i < in.size(); i++)
			same = out[i] == in[i];
		check(same, "sinc: 48 kHz in, 48 kHz out is an exact copy", (double)out.size());
	}

	// Pitched up (input rate above the output's): no aliasing of a tone above the new Nyquist.
	{
		VectorStream s(sine(11025, 5000, 1.0, 16000), 11025);
		Audio::RateConverter *c = Templar::makeRateConverterOfKind(true, 11025, 48000, false, true, false);
		c->setInputRate(11025 * 6); // 5 kHz plays as 30 kHz: above 24 kHz, must vanish
		std::vector<double> out = convertAll(c, s);
		delete c;
		const double alias = toneDb(out, 0, std::min<size_t>(out.size(), 4096), 48000, 48000 - 30000);
		check(alias < -60, "sinc: a tone pitched past Nyquist is filtered, not aliased (dBFS)", alias);
		check(std::abs((double)out.size() - 48000.0 / 6) < 200, "sinc: pitched output length", (double)out.size());
	}

	// Stereo input, reversed, with volume.
	{
		std::vector<int16> st;
		for (int i = 0; i < 4410; i++) {
			st.push_back(10000);
			st.push_back(-10000);
		}
		VectorStream s(st, 44100, true);
		Audio::RateConverter *c = Templar::makeRateConverterOfKind(true, 44100, 48000, true, true, true);
		std::vector<int32> buf(2 * 2000, 0);
		c->convert(s, (byte *)buf.data(), 4, 2000, 128, 256, Audio::MIX_ADD);
		delete c;
		check(std::abs(buf[2 * 1000] - (-5000)) < 20 && std::abs(buf[2 * 1000 + 1] - 10000) < 40,
		      "sinc: stereo, reverse stereo and volume", buf[2 * 1000]);
	}
}

static void testOutput() {
	Templar::AudioSettings a;
	a.quality = Templar::kAudioEnhanced;
	Templar::setAudioSettings(a);
	int32 in[5] = { 0, 16384, 32767, 65536, -200000 };
	float out[5];
	Templar::mixToFloat(in, out, 5);
	check(std::abs(out[1] - 0.5f) < 1e-6f, "limiter: linear below the knee", out[1]);
	check(out[3] <= 1.0f && out[3] > 0.95f && out[4] >= -1.0f && out[4] < -0.95f, "limiter: loud sums stay inside full scale", out[3]);
	a.quality = Templar::kAudioOriginal;
	Templar::setAudioSettings(a);
	Templar::mixToFloat(in, out, 5);
	check(std::abs(out[3] - 32767 / 32768.0f) < 1e-6f, "original: hard clip like a 16-bit mixer", out[3]);
}

static void testMusicRoom() {
	Templar::AudioSettings a;
	a.quality = Templar::kAudioEnhanced;
	a.musicReverb = true;
	Templar::setAudioSettings(a);
	// A burst of noise, then silence: the room's tail must be there and quieter than the dry sound.
	std::vector<int16> st(2 * 48000, 0);
	uint32 r = 1;
	for (int i = 0; i < 2 * 4800; i++) {
		r = r * 1664525 + 1013904223;
		st[i] = (int16)((int)(r >> 16) % 16000 - 8000);
	}
	Audio::AudioStream *s = Templar::wrapMusicStream(new VectorStream(st, 48000, true));
	std::vector<int16> out(st.size());
	s->readBuffer(out.data(), (int)out.size());
	delete s;
	double dry = 0, tail = 0;
	for (int i = 0; i < 2 * 4800; i++)
		dry += (double)st[i] * st[i];
	for (int i = 2 * 4800; i < 2 * 24000; i++)
		tail += (double)out[i] * out[i];
	const double db = 10 * std::log10(tail / dry + 1e-12);
	check(db < -10 && db > -40, "music room: a quiet tail after the sound (dB)", db);
	check(Templar::musicChannelPanOffset(0) == 0, "music stereo: 0 keeps the original centre pan", 0);
	a.musicStereo = 100;
	Templar::setAudioSettings(a);
	check(Templar::musicChannelPanOffset(0) < 0 && Templar::musicChannelPanOffset(1) > 0, "music stereo: channels spread", Templar::musicChannelPanOffset(1));
}

static std::vector<int8_t> quantised(const std::vector<double> &x) {
	std::vector<int8_t> q(x.size());
	uint32 r = 7;
	for (size_t i = 0; i < x.size(); i++) {
		r = r * 1664525 + 1013904223;
		const double hiss = ((int)(r >> 16) % 1000) / 1000.0 * 1.2; // about a step of recording hiss
		q[i] = (int8_t)std::max(-128.0, std::min(127.0, std::floor(x[i] * 128 + hiss)));
	}
	return q;
}

static void testRemaster() {
	// A 440 Hz tone with silence after it, through 8 bits plus hiss.
	const int rate = 11025;
	std::vector<double> clean(rate * 2, 0.0);
	for (int i = 0; i < rate; i++)
		clean[i] = 0.5 * std::sin(2 * M_PI * 440 * i / rate);
	std::vector<int8_t> q = quantised(clean);
	std::vector<int16_t> rm = Templar::remasterSample(q.data(), q.size());
	check(rm.size() == q.size(), "remaster: same length", (double)rm.size());
	auto rms = [](auto get, size_t a, size_t b) {
		double s = 0;
		for (size_t i = a; i < b; i++)
			s += get(i) * get(i);
		return std::sqrt(s / (b - a));
	};
	double mean = 0;
	for (int8_t v : q)
		mean += v;
	mean /= q.size();
	const double before = rms([&](size_t i) { return (q[i] - mean) / 128.0; }, rate + 2000, 2 * rate - 2000);
	const double after = rms([&](size_t i) { return rm[i] / 32768.0; }, rate + 2000, 2 * rate - 2000);
	const double reduction = 20 * std::log10(after / before);
	check(reduction < -10, "remaster: hiss in the quiet part reduced (dB)", reduction);
	std::vector<double> rmd(rm.begin(), rm.end());
	const double tone = toneDb(rmd, 2000, 4096, rate, 440);
	check(std::abs(tone - 20 * std::log10(0.5)) < 1.0, "remaster: the tone keeps its level (dBFS)", tone);

	// A fake game folder: a sound flex with two ASFX entries and one AMF module.
	const fs::path dir = fs::temp_directory_path() / "templar-audio-test";
	fs::remove_all(dir);
	fs::create_directories(dir / "SOUND");
	std::vector<uint8_t> flex(0x80 + 8 * 3, 0);
	flex[0x54] = 3;
	auto addEntry = [&](int idx, const std::vector<uint8_t> &data) {
		const uint32 off = (uint32)flex.size(), size = (uint32)data.size();
		memcpy(&flex[0x80 + 8 * idx], &off, 4);
		memcpy(&flex[0x80 + 8 * idx + 4], &size, 4);
		flex.insert(flex.end(), data.begin(), data.end());
	};
	std::vector<uint8_t> asfx(32, 0);
	memcpy(asfx.data(), "ASFX", 4);
	asfx.insert(asfx.end(), (uint8_t *)q.data(), (uint8_t *)q.data() + 4000);
	addEntry(1, asfx);
	asfx.resize(32);
	asfx.insert(asfx.end(), (uint8_t *)q.data() + 5000, (uint8_t *)q.data() + 8000);
	addEntry(2, asfx);
	std::ofstream(dir / "SOUND" / "SOUND.FLX", std::ios::binary).write((const char *)flex.data(), flex.size());
	std::vector<uint8_t> amf(38 + 256 + 64 * 37, 0);
	memcpy(amf.data(), "ASYLUM Music Format V1.0", 24);
	amf[34] = 1; // one sample
	amf[35] = 1; // one pattern
	const uint32 slen = 2000;
	memcpy(&amf[38 + 256 + 25], &slen, 4);
	amf.resize(amf.size() + 64 * 8 * 4, 0);
	amf.insert(amf.end(), (uint8_t *)q.data() + 100, (uint8_t *)q.data() + 100 + slen);
	std::ofstream(dir / "SOUND" / "m01.amf", std::ios::binary).write((const char *)amf.data(), amf.size());

	const std::string cache = (dir / "cache" / "remaster-audio.bin").u8string();
	Templar::RemasterStats st;
	const bool built = Templar::buildRemasterCache(dir.u8string(), cache, &st);
	check(built && st.samples == 3, "remaster cache: built from a sound flex and a module", st.samples);
	check(Templar::remasterCacheValid(cache), "remaster cache: valid", 1);
	Templar::startRemaster(dir.u8string(), cache, false);
	std::vector<int16_t> got;
	const bool found = Templar::remasteredSample(q.data() + 5000, 3000, got);
	std::vector<int16_t> want = Templar::remasterSample(q.data() + 5000, 3000);
	check(found && got == want, "remaster cache: a sample is found again by its contents", (double)got.size());
	check(!Templar::remasteredSample(q.data() + 1, 3000, got), "remaster cache: an unknown sample is not found", 0);
	int16 amfOut[slen];
	check(Templar::remasteredSampleInto((const int8 *)q.data() + 100, slen, amfOut), "remaster cache: a module instrument is found", slen);
	fs::remove_all(dir);
}

/**
 * Movie audio reaches the mixer through a queuing stream that the AVI decoder fills a few
 * frames ahead of the picture. Such a queue reports endOfData whenever it is momentarily
 * empty (at the start, before the first frame is decoded, or after a stall); only
 * endOfStream means the sound is over. A converter that took the first for the second went
 * silent for the rest of the movie and froze the audio clock the video follows.
 */
static void testQueuedAudio() {
	for (int sinc = 0; sinc < 2; sinc++) {
		const char *kind = sinc ? "sinc" : "hold";
		TestQueue *q = new TestQueue(22050);
		Audio::RateConverter *c = Templar::makeRateConverterOfKind(sinc != 0, 22050, 48000, false, true, false);
		std::vector<int32> buf(2 * 1024);
		auto pull = [&]() {
			std::fill(buf.begin(), buf.end(), 0);
			return c->convert(*q, (byte *)buf.data(), 4, 1024, Audio::Mixer::kMaxMixerVolume,
			                  Audio::Mixer::kMaxMixerVolume, Audio::MIX_ADD);
		};
		auto queueTone = [&](double seconds) {
			q->queue(sine(22050, 440, seconds, 12000));
		};
		char what[160];

		// Empty at the start: nothing out, but the channel must stay alive.
		const int first = pull();
		snprintf(what, sizeof(what), "%s: an empty movie queue at the start is a pause, not the end", kind);
		check(first == 0 && c->needsDraining() && !q->endOfStream(), what, first);

		// The first frame's audio arrives: sound comes out.
		queueTone(0.2);
		int got = 0;
		double peak = 0;
		for (int i = 0; i < 20; i++) {
			const int n = pull();
			got += n;
			for (int k = 0; k < n; k++)
				peak = std::max(peak, (double)std::abs(buf[2 * k]));
			if (n == 0)
				break;
		}
		snprintf(what, sizeof(what), "%s: movie audio queued after the start plays", kind);
		check(got > 48000 * 0.15 && peak > 8000, what, got);

		// Runs dry mid-way (a stalled frame), then more arrives.
		snprintf(what, sizeof(what), "%s: a movie queue that runs dry resumes when audio arrives", kind);
		const int dry = pull();
		queueTone(0.2);
		int more = 0;
		for (int i = 0; i < 20; i++) {
			const int n = pull();
			more += n;
			if (n == 0)
				break;
		}
		check(dry == 0 && more > 48000 * 0.15, what, more);

		// The decoder says it's finished: the tail drains and the channel ends.
		q->finish();
		for (int i = 0; i < 20 && c->needsDraining(); i++)
			pull();
		snprintf(what, sizeof(what), "%s: a finished movie queue drains and ends", kind);
		check(q->endOfStream() && !c->needsDraining(), what, 0);
		delete c;
		delete q;
	}
}

int main() {
	testResamplers();
	testQueuedAudio();
	testOutput();
	testMusicRoom();
	testRemaster();
	printf("%s\n", g_fails ? "audio checks FAILED" : "audio checks passed");
	return g_fails ? 1 : 0;
}
