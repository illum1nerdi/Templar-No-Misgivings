# Audio

## What the game's sound is

Measured on the GOG v1.21 data:

| | Format |
| --- | --- |
| Sound effects and speech | `sound/sound.flx`: 269 `ASFX` entries (32-byte header), 8-bit signed mono at 11,025 Hz, about 7 minutes in all |
| Music | `sound/*.amf`: 20 "ASYLUM Music Format" modules, 8 channels, 8-bit instrument samples, every channel panned to the middle |
| Movie sound | `flics/*.avi`: 8-bit mono PCM at 22,050 Hz |

Before this work the mixer ran at 44.1 kHz in 16 bits. ScummVM's rate converter turns 11,025 Hz
into 44,100 Hz by repeating each sample four times (the ratio is a whole number). That "staircase"
leaves mirror images of the sound above 5.5 kHz (an 8 kHz whine on a 3 kHz tone, only 8.5 dB below
it). The music player used no interpolation at all.

## Audio quality setting

Options > Sound > Audio quality, or `audio_quality` in templar.ini. It changes live: new sounds
use the new setting, and music changes at the next track.

| Choice | What it does |
| --- | --- |
| Original | Each sample held until the next one (like a Sound Blaster's DAC, and like ScummVM before), no music interpolation, hard clipping |
| Enhanced | Kaiser-windowed sinc resampling (64 taps, more when a sound is pitched up), cubic interpolation in the music player, and a float output with a soft knee above -1 dBFS instead of hard clipping |
| Remastered (default) | Enhanced, using the cleaned samples described below once they're built |

Two music options apply to Enhanced and Remastered: `music_stereo` (0-100, Options > Sound > Music
stereo) spreads the eight channels left and right in pairs, and `music_reverb` (Music room) adds
a small, quiet room (four damped combs and two all-passes per side, its tail about 20 dB under the music).

The mixer always runs at 48 kHz, mixing into 32-bit integers without clipping per channel; the
SDL callback turns the sum into float (`Templar::mixToFloat`).

## Remastered samples

Classic DSP only, no machine learning. Every 8-bit sample (sound effects, speech and the music's
instruments, 591 in all) gets:

1. the DC offset removed;
2. spectral noise reduction: a 512-point STFT with 75% overlap. The noise floor per frequency is
   the 8-bit quantisation noise (q²/12), raised to the recording's own hiss where a long clip shows
   it (the quiet end of each bin, capped). The gain is power subtraction held over a few frames,
   smoothed across bins and never below -15 dB, so nothing sounds underwater;
3. a 16-bit result at the original rate and length (loops are unchanged). The sinc resampler does
   the rest.

The cache is built from the player's own files, never stored in the repository:
`<data>/cache/remaster-audio.bin` (about 16 MB). Each sample is found again by a hash of its
original bytes, so any version or language of the game works, and a sample the cache doesn't
have plays as it is. `--prepare` builds it after importing. If it's missing when the game starts with
sound and Remastered chosen, a background thread builds it and the game plays Enhanced until it's
ready. It takes about half a second on four cores (0.4 s for all 591 samples in the cloud
build). Bump `kRemasterRecipe` in `src/audio/remaster.h` when the cleanup changes.

## Code

- `src/audio/templar-audio.{h,cpp}`: settings, the resamplers (`TemplarConverter`), music room and
  stereo spread, output stage.
- `src/audio/remaster.{h,cpp}`: the cleanup, the cache and its background build.
- ScummVM hooks (all `#ifdef TEMPLAR`, listed in UPSTREAM.md): `audio/rate.cpp`,
  `audio/mods/mod_xm_s3m.cpp`, `audio/mods/module_mod_xm_s3m.cpp`,
  `engines/ultima/ultima8/audio/sound_flex.{h,cpp}`, `cru_music_process.cpp`.
- `tests/audio/audio-test.cpp` (`templar-audio-test`, run by `tests/run_tests.py --smoke-only`)
  checks these with signals it makes itself: image rejection (-100 dB for sinc against -8.5 dB for
  hold), exact copy at 1:1, no aliasing when pitched up, stereo and volume, the limiter, the room's
  tail level, hiss reduction (-12 dB with the tone's level kept) and the cache round trip.
