/* Templar: No Misgivings
 *
 * Audio quality: the resamplers the mixer uses, the music effects (stereo
 * spread, room reverb) and the float output stage. See docs/audio.md.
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

#ifndef TEMPLAR_AUDIO_TEMPLAR_AUDIO_H
#define TEMPLAR_AUDIO_TEMPLAR_AUDIO_H

#include "common/scummsys.h"

namespace Audio {
class AudioStream;
class RateConverter;
}

namespace Templar {

enum AudioQuality {
	kAudioOriginal = 0,   ///< samples held between steps (the "staircase" a Sound Blaster DAC put out), no music interpolation
	kAudioEnhanced = 1,   ///< windowed-sinc resampling, cubic music interpolation, float output with a soft limiter
	kAudioRemastered = 2  ///< Enhanced, plus the cleaned-up samples built once from the player's own files
};

struct AudioSettings {
	AudioQuality quality = kAudioEnhanced;
	int musicStereo = 0;    ///< 0 (original: every music channel in the middle) to 100 (channels spread left and right)
	bool musicReverb = false; ///< a small, quiet room on the music
};

/** The mixer's output rate and format: 48 kHz stereo; channels mix into 32-bit integers. */
enum { kMixRate = 48000 };

const AudioSettings &audioSettings();
void setAudioSettings(const AudioSettings &s);
/** Read audio_quality, music_stereo and music_reverb from the config manager. */
void reloadAudioSettings();
const char *audioQualityKey(AudioQuality q);
AudioQuality parseAudioQuality(const char *s);

/** True when the remastered samples are wanted and ready. */
bool remasteredActive();
/** True once the remaster cache is loaded (audio/remaster.h). */
bool remasterReady();
/** Start building the remaster cache now if start-up skipped it. */
void ensureRemasterBuilding();
/** The cleaned 16-bit version of an 8-bit signed sample, written to out (len samples). */
bool remasteredSampleInto(const int8 *data, uint32 len, int16 *out);

/** ScummVM's makeRateConverter() comes here (scummvm/audio/rate.cpp, TEMPLAR). */
Audio::RateConverter *makeRateConverter(uint32 inRate, uint32 outRate, bool inStereo, bool outStereo, bool reverseStereo);
/** A converter of a given kind, for tests. */
Audio::RateConverter *makeRateConverterOfKind(bool sinc, uint32 inRate, uint32 outRate, bool inStereo, bool outStereo, bool reverseStereo);

/** Wrap the music stream with the stereo spread and reverb stage (both follow the settings live). */
Audio::AudioStream *wrapMusicStream(Audio::AudioStream *stream);

/** Music interpolation for the tracker player: 0 none (original), 2 cubic. */
int musicInterpolation();
/** Pan offset for a music channel from the stereo spread setting (added to the module's own pan). */
int musicChannelPanOffset(int channel);

/**
 * The output stage: 32-bit mixed samples (16-bit scale) to float. Original clips hard
 * like a 16-bit mixer; the other modes use a soft knee above -1 dBFS instead.
 */
void mixToFloat(const int32 *in, float *out, int samples);

} // End of namespace Templar

#endif
