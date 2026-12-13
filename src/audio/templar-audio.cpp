/* Templar: No Misgivings
 *
 * Audio quality: resamplers, music effects and the float output stage.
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
#include "audio/templar-audio.h"
#include "audio/remaster.h"

#include "audio/audiostream.h"
#include "audio/mixer.h"
#include "audio/rate.h"
#include "common/config-manager.h"

#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace Templar {

static AudioSettings g_audio;

const AudioSettings &audioSettings() {
	return g_audio;
}

void setAudioSettings(const AudioSettings &s) {
	g_audio = s;
	g_audio.musicStereo = CLIP(g_audio.musicStereo, 0, 100);
}

const char *audioQualityKey(AudioQuality q) {
	switch (q) {
	case kAudioOriginal: return "original";
	case kAudioRemastered: return "remastered";
	default: return "enhanced";
	}
}

AudioQuality parseAudioQuality(const char *s) {
	Common::String v(s ? s : "");
	v.toLowercase();
	if (v == "original" || v == "classic")
		return kAudioOriginal;
	if (v == "remastered")
		return kAudioRemastered;
	return kAudioEnhanced;
}

void reloadAudioSettings() {
	AudioSettings s;
	if (ConfMan.hasKey("audio_quality"))
		s.quality = parseAudioQuality(ConfMan.get("audio_quality").c_str());
	if (ConfMan.hasKey("music_stereo"))
		s.musicStereo = ConfMan.getInt("music_stereo");
	if (ConfMan.hasKey("music_reverb"))
		s.musicReverb = ConfMan.getBool("music_reverb");
	setAudioSettings(s);
}

bool remasteredActive() {
	return g_audio.quality == kAudioRemastered && remasterReady();
}

// ---------------------------------------------------------------------------
// Resampling
// ---------------------------------------------------------------------------

namespace {

double besselI0(double x) {
	double sum = 1.0, term = 1.0;
	for (int k = 1; k < 50; k++) {
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
		if (term < sum * 1e-12)
			break;
	}
	return sum;
}

/**
 * A Kaiser-windowed sinc low-pass, tabulated at kPhases fractional positions
 * (linear interpolation between them). Cutoff is in cycles per input sample.
 */
struct SincTable {
	enum { kPhases = 256 };
	int taps;
	std::vector<float> h; // (kPhases + 1) rows of taps

	SincTable(int t, double cutoff) : taps(t), h((kPhases + 1) * t) {
		const double beta = 8.6; // about -85 dB stop band
		const double i0b = besselI0(beta);
		const int half = taps / 2;
		for (int p = 0; p <= kPhases; p++) {
			const double frac = (double)p / kPhases;
			double sum = 0;
			for (int k = 0; k < taps; k++) {
				// tap k weighs input sample (i - half + 1 + k) for output position i + frac
				const double t = (k - half + 1) - frac;
				const double x = 2.0 * cutoff * t;
				const double sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x);
				const double r = t / (half + 0.0);
				const double w = std::fabs(r) >= 1.0 ? 0.0 : besselI0(beta * std::sqrt(1.0 - r * r)) / i0b;
				const double v = 2.0 * cutoff * sinc * w;
				h[p * taps + k] = (float)v;
				sum += v;
			}
			// unity gain at DC for every phase
			for (int k = 0; k < taps; k++)
				h[p * taps + k] = (float)(h[p * taps + k] / sum);
		}
	}
};

std::shared_ptr<const SincTable> sincTableFor(double ratio /* in / out */) {
	// Upsampling (and close to 1:1): 64 taps, cutoff just under the input's Nyquist.
	// Downsampling (pitch shifted up): narrower cutoff, longer kernel.
	int taps = 64;
	double cutoff = 0.46;
	if (ratio > 1.0) {
		cutoff = 0.46 / ratio;
		taps = MIN(256, (int)std::ceil(64 * ratio / 2.0) * 2);
	}
	const int key = taps * 100000 + (int)std::lround(cutoff * 10000);
	static std::mutex mutex;
	static std::map<int, std::shared_ptr<const SincTable>> tables;
	std::lock_guard<std::mutex> lock(mutex);
	auto it = tables.find(key);
	if (it != tables.end())
		return it->second;
	auto table = std::make_shared<const SincTable>(taps, cutoff);
	tables[key] = table;
	return table;
}

/**
 * A rate converter that keeps a buffer of float input frames and either holds
 * each input sample (Original) or filters with the sinc table (Enhanced).
 */
class TemplarConverter : public Audio::RateConverter {
public:
	TemplarConverter(bool sinc, uint32 inRate, uint32 outRate, bool inStereo, bool outStereo, bool reverseStereo)
		: _sinc(sinc), _inRate(inRate), _outRate(outRate), _inCh(inStereo ? 2 : 1), _outStereo(outStereo),
		  _reverse(reverseStereo) {
		updateRatio();
		// History before the first sample, so the first output is centred on input 0.
		_half = _table ? _table->taps / 2 : 0;
		_maxHalf = 128;
		_buf.assign((size_t)_maxHalf * _inCh, 0.0f);
		_pos = _maxHalf;
	}

	int convert(Audio::AudioStream &input, byte *outBuffer, uint outBytesPerSample, Audio::st_size_t numSamples,
	            Audio::st_volume_t volL, Audio::st_volume_t volR, Audio::MixMode mixMode) override {
		const float gl = volL / (float)Audio::Mixer::kMaxMixerVolume;
		const float gr = volR / (float)Audio::Mixer::kMaxMixerVolume;
		int16 *out16 = outBytesPerSample == 2 ? (int16 *)outBuffer : nullptr;
		int32 *out32 = outBytesPerSample == 4 ? (int32 *)outBuffer : nullptr;
		const int outCh = _outStereo ? 2 : 1;
		uint written = 0;
		while (written < numSamples) {
			const int half = _table ? _table->taps / 2 : 0;
			const int64 idx = (int64)_pos;
			// Frames needed: idx + half (sinc) or idx (hold).
			const int64 need = idx + (half ? half : 1);
			if (!fill(input, need))
				break;
			if (_realEnd >= 0 && idx >= _realEnd) {
				_done = true;
				break;
			}
			float l, r;
			sampleAt(idx, _pos - (double)idx, l, r);
			if (_reverse)
				std::swap(l, r);
			l *= gl;
			r *= gr;
			if (outCh == 1) {
				l = (l + r) * 0.5f;
				r = l;
			}
			for (int c = 0; c < outCh; c++) {
				const int v = (int)std::lrint(c == 0 ? l : r);
				if (out32) {
					if (mixMode == Audio::MIX_ADD)
						out32[written * outCh + c] += v;
					else
						Audio::processSample<Audio::MIX_CLAMPED_ADD>(out32[written * outCh + c], v);
				} else if (out16) {
					if (mixMode == Audio::MIX_ADD)
						out16[written * outCh + c] += v;
					else
						Audio::processSample<Audio::MIX_CLAMPED_ADD>(out16[written * outCh + c], v);
				}
			}
			written++;
			_pos += _step;
			compact();
		}
		return written;
	}

	void setInputRate(Audio::st_rate_t inputRate) override {
		_inRate = inputRate;
		updateRatio();
	}
	void setOutputRate(Audio::st_rate_t outputRate) override {
		_outRate = outputRate;
		updateRatio();
	}
	Audio::st_rate_t getInputRate() const override { return _inRate; }
	Audio::st_rate_t getOutputRate() const override { return _outRate; }
	bool needsDraining() const override { return !_done && (_realEnd < 0 || (int64)_pos < _realEnd); }

private:
	void updateRatio() {
		_step = (double)_inRate / (double)_outRate;
		if (_sinc)
			_table = sincTableFor(_step);
	}

	/** Make sure frames [0, need] are in the buffer; false when the stream has nothing more right now. */
	bool fill(Audio::AudioStream &input, int64 need) {
		while (_base + frames() <= need) {
			if (_realEnd >= 0) {
				// Past the end: zeros, so the filter's tail plays out.
				_buf.resize(_buf.size() + 256 * _inCh, 0.0f);
				continue;
			}
			int16 tmp[1024];
			const int want = (1024 / _inCh) * _inCh;
			const int got = input.readBuffer(tmp, want);
			if (got <= 0) {
				// endOfStream, not endOfData: a queuing stream (movie audio) reports
				// endOfData whenever its queue is momentarily empty, and treating that
				// as the end silenced the movie and froze the clock its video follows.
				if (input.endOfStream()) {
					_realEnd = _base + frames();
					continue;
				}
				return false; // starved (a queuing stream): try again next callback
			}
			const size_t at = _buf.size();
			_buf.resize(at + got - got % _inCh);
			for (int i = 0; i < got - got % _inCh; i++)
				_buf[at + i] = tmp[i];
		}
		return true;
	}

	int64 frames() const { return (int64)(_buf.size() / _inCh); }

	inline float frame(int64 i, int c) const {
		return _buf[(size_t)(i - _base) * _inCh + (_inCh == 2 ? c : 0)];
	}

	void sampleAt(int64 idx, double frac, float &l, float &r) const {
		if (!_table || (frac == 0.0 && _step == 1.0)) {
			l = frame(idx, 0);
			r = frame(idx, 1);
			return;
		}
		const SincTable &t = *_table;
		const double fp = frac * SincTable::kPhases;
		const int p = MIN((int)fp, (int)SincTable::kPhases - 1);
		const float a = (float)(fp - p);
		const float *h0 = &t.h[p * t.taps];
		const float *h1 = h0 + t.taps;
		const int half = t.taps / 2;
		const int64 first = idx - half + 1;
		const float *x = &_buf[(size_t)(first - _base) * _inCh];
		float sl = 0, sr = 0;
		if (_inCh == 1) {
			for (int k = 0; k < t.taps; k++) {
				const float w = h0[k] + a * (h1[k] - h0[k]);
				sl += w * x[k];
			}
			sr = sl;
		} else {
			for (int k = 0; k < t.taps; k++) {
				const float w = h0[k] + a * (h1[k] - h0[k]);
				sl += w * x[2 * k];
				sr += w * x[2 * k + 1];
			}
		}
		l = sl;
		r = sr;
	}

	void compact() {
		const int64 keepFrom = (int64)_pos - _maxHalf - 2;
		if (keepFrom - _base > 4096) {
			const int64 drop = keepFrom - _base;
			_buf.erase(_buf.begin(), _buf.begin() + (size_t)drop * _inCh);
			_base += drop;
		}
	}

	bool _sinc;
	uint32 _inRate, _outRate;
	int _inCh;
	bool _outStereo, _reverse;
	double _step = 1.0;
	std::shared_ptr<const SincTable> _table;
	std::vector<float> _buf; // input frames from _base on
	int64 _base = 0;
	double _pos = 0;     // output position in input frames (absolute)
	int64 _realEnd = -1; // frame index where the stream ended
	int _half = 0, _maxHalf = 128;
	bool _done = false;
};

} // namespace

Audio::RateConverter *makeRateConverterOfKind(bool sinc, uint32 inRate, uint32 outRate, bool inStereo, bool outStereo, bool reverseStereo) {
	return new TemplarConverter(sinc, inRate, outRate, inStereo, outStereo, reverseStereo);
}

Audio::RateConverter *makeRateConverter(uint32 inRate, uint32 outRate, bool inStereo, bool outStereo, bool reverseStereo) {
	return makeRateConverterOfKind(g_audio.quality != kAudioOriginal, inRate, outRate, inStereo, outStereo, reverseStereo);
}

// ---------------------------------------------------------------------------
// Music
// ---------------------------------------------------------------------------

int musicInterpolation() {
	return g_audio.quality == kAudioOriginal ? 0 : 2;
}

int musicChannelPanOffset(int channel) {
	// Alternate sides in pairs, like a four-channel tracker's L R R L, scaled by the setting.
	static const int kSide[8] = { -1, 1, 1, -1, -1, 1, 1, -1 };
	if (g_audio.quality == kAudioOriginal)
		return 0;
	return kSide[channel & 7] * g_audio.musicStereo * 72 / 100;
}

namespace {

/** A small Schroeder/Moorer room (four damped combs and two all-passes per side). */
class Room {
public:
	explicit Room(int rate) {
		static const int kComb[4] = { 1116, 1188, 1277, 1356 };
		static const int kAll[2] = { 556, 441 };
		const double s = rate / 44100.0 * 0.6; // a small room
		for (int side = 0; side < 2; side++) {
			const int spread = side ? 23 : 0;
			for (int i = 0; i < 4; i++)
				_comb[side][i].assign((size_t)((kComb[i] + spread) * s), 0.0f);
			for (int i = 0; i < 2; i++)
				_all[side][i].assign((size_t)((kAll[i] + spread) * s), 0.0f);
		}
	}

	void process(float inL, float inR, float &outL, float &outR) {
		const float in = (inL + inR) * 0.5f * 0.03f;
		for (int side = 0; side < 2; side++) {
			float acc = 0;
			for (int i = 0; i < 4; i++) {
				std::vector<float> &b = _comb[side][i];
				size_t &p = _combPos[side][i];
				const float y = b[p];
				_damp[side][i] = y * 0.6f + _damp[side][i] * 0.4f;
				b[p] = in + _damp[side][i] * 0.78f;
				p = (p + 1) % b.size();
				acc += y;
			}
			for (int i = 0; i < 2; i++) {
				std::vector<float> &b = _all[side][i];
				size_t &p = _allPos[side][i];
				const float bo = b[p];
				b[p] = acc + bo * 0.5f;
				acc = bo - acc;
				p = (p + 1) % b.size();
			}
			(side ? outR : outL) = acc;
		}
	}

private:
	std::vector<float> _comb[2][4], _all[2][2];
	size_t _combPos[2][4] = {}, _allPos[2][2] = {};
	float _damp[2][4] = {};
};

class MusicFxStream : public Audio::AudioStream {
public:
	explicit MusicFxStream(Audio::AudioStream *in) : _in(in), _room(in->getRate()) {}
	~MusicFxStream() override { delete _in; }

	int readBuffer(int16 *buffer, const int numSamples) override {
		const int got = _in->readBuffer(buffer, numSamples);
		if (!g_audio.musicReverb || !_in->isStereo() || g_audio.quality == kAudioOriginal)
			return got;
		const float wet = 0.35f;
		for (int i = 0; i + 1 < got; i += 2) {
			float l = buffer[i], r = buffer[i + 1], rl, rr;
			_room.process(l, r, rl, rr);
			l += rl * wet * 4.0f;
			r += rr * wet * 4.0f;
			buffer[i] = (int16)CLIP<int>((int)std::lrint(l), -32768, 32767);
			buffer[i + 1] = (int16)CLIP<int>((int)std::lrint(r), -32768, 32767);
		}
		return got;
	}
	bool isStereo() const override { return _in->isStereo(); }
	int getRate() const override { return _in->getRate(); }
	bool endOfData() const override { return _in->endOfData(); }
	bool endOfStream() const override { return _in->endOfStream(); }

private:
	Audio::AudioStream *_in;
	Room _room;
};

} // namespace

Audio::AudioStream *wrapMusicStream(Audio::AudioStream *stream) {
	return stream ? new MusicFxStream(stream) : nullptr;
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

void mixToFloat(const int32 *in, float *out, int samples) {
	const float scale = 1.0f / 32768.0f;
	if (g_audio.quality == kAudioOriginal) {
		for (int i = 0; i < samples; i++)
			out[i] = CLIP<int32>(in[i], -32768, 32767) * scale;
		return;
	}
	// Soft knee: linear up to 0.89 (-1 dBFS), then a tanh curve that never passes 1.
	const float knee = 0.89f, room = 1.0f - knee;
	for (int i = 0; i < samples; i++) {
		const float x = in[i] * scale;
		const float a = std::fabs(x);
		out[i] = a <= knee ? x : std::copysign(knee + room * std::tanh((a - knee) / room), x);
	}
}

} // End of namespace Templar
