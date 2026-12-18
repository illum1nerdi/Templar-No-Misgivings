/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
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
 *
 */

#include "ultima/ultima8/gfx/palette_fader_process.h"
#include "ultima/ultima8/gfx/palette.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/ultima8.h"
#ifdef TEMPLAR
#include "ultima/ultima8/gfx/cycle_process.h"
#endif

namespace Ultima {
namespace Ultima8 {

PaletteFaderProcess *PaletteFaderProcess::_fader = nullptr;

// p_dynamic_class stuff
DEFINE_RUNTIME_CLASSTYPE_CODE(PaletteFaderProcess)

PaletteFaderProcess::PaletteFaderProcess() : Process(), _priority(0),
	_counter(0), _maxCounter(0) {
}

#ifdef TEMPLAR
// Templar: the original stops the palette cycler while a fade runs (the fade
// process constructor, 1440:0000, sets the cycler's paused flag, +0x40 of
// 1438:001c's process) and starts it again when the fade ends (1440:0f2f).
static void pauseCyclerForFade() {
	if (GAME_IS_CRUSADER && CycleProcess::get_instance())
		CycleProcess::get_instance()->pauseCycle();
}

static void resumeCyclerAfterFade() {
	if (GAME_IS_CRUSADER && CycleProcess::get_instance())
		CycleProcess::get_instance()->resumeCycle();
}

void PaletteFaderProcess::terminate() {
	resumeCyclerAfterFade();
	Process::terminate();
}
#endif

PaletteFaderProcess::PaletteFaderProcess(PalTransforms trans,
		int priority, int frames) : _priority(priority),
	_counter(frames), _maxCounter(frames) {
#ifdef TEMPLAR
	pauseCyclerForFade();
#endif
	PaletteManager  *pm = PaletteManager::get_instance();
	Palette *pal = pm->getPalette(PaletteManager::Pal_Game);
	for (int i = 0; i < 12; i++) _oldMatrix[i] = pal->_matrix[i];
	pm->getTransformMatrix(_newMatrix, trans);
	pal->_transform = trans;
}

PaletteFaderProcess::PaletteFaderProcess(uint32 col32, bool from,
		int priority, int frames, bool current) : _priority(priority),
	_counter(frames), _maxCounter(frames) {
#ifdef TEMPLAR
	pauseCyclerForFade();
#endif
	PaletteManager *pm = PaletteManager::get_instance();
	Palette *pal = pm->getPalette(PaletteManager::Pal_Game);
	if (!from) {
		if (current)
			for (int i = 0; i < 12; i++) _oldMatrix[i] = pal->_matrix[i];
		else
			pm->getTransformMatrix(_oldMatrix, pal->_transform);
		pm->getTransformMatrix(_newMatrix, col32);
	} else {
		pm->getTransformMatrix(_oldMatrix, col32);
		if (current)
			for (int i = 0; i < 12; i++) _newMatrix[i] = pal->_matrix[i];
		else
			pm->getTransformMatrix(_newMatrix, pal->_transform);
	}
}

PaletteFaderProcess::PaletteFaderProcess(const int16 from[12], const int16 to[12],
		int priority, int frames) : _priority(priority),
	_counter(frames), _maxCounter(frames) {
#ifdef TEMPLAR
	pauseCyclerForFade();
#endif
	int i;
	for (i = 0; i < 12; i++) _oldMatrix[i] = from[i];
	for (i = 0; i < 12; i++) _newMatrix[i] = to[i];
}

PaletteFaderProcess::~PaletteFaderProcess(void) {
	if (_fader == this)
		_fader = nullptr;
}

void PaletteFaderProcess::run() {
	int16   matrix[12];

#ifdef TEMPLAR
	if (isStepFade()) {
		// _counter counts the steps taken. A step is 1 of 63 DAC levels.
		_counter++;
		PaletteManager *pm = PaletteManager::get_instance();
		const int32 limit = (_counter * 255) / 63;
		const Palette *pal = pm->getPalette(PaletteManager::Pal_Game);
		if (_counter >= 63 || (pal && pal->stepFadeDistance(_oldMatrix, _newMatrix) <= limit)) {
			pm->transformPalette(PaletteManager::Pal_Game, _newMatrix);
			terminate();
		} else {
			pm->stepFadePalette(PaletteManager::Pal_Game, _oldMatrix, _newMatrix, limit);
		}
		return;
	}
#endif

	for (int i = 0; i < 12; i++) {
		int32 o = _oldMatrix[i] * _counter;
		int32 n = _newMatrix[i] * (_maxCounter - _counter);
		matrix[i] = static_cast<int16>((o + n) / _maxCounter);
	}

	PaletteManager::get_instance()->transformPalette(
	    PaletteManager::Pal_Game,
	    matrix);

	if (!_counter--) terminate();
}

void PaletteFaderProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);

	ws->writeUint32LE(static_cast<uint32>(_priority));
	ws->writeUint32LE(static_cast<uint32>(_counter));
	ws->writeUint32LE(static_cast<uint32>(_maxCounter));
	unsigned int i;
	for (i = 0; i < 12; ++i)
		ws->writeUint16LE(_oldMatrix[i]);
	for (i = 0; i < 12; ++i)
		ws->writeUint16LE(_newMatrix[i]);
}

bool PaletteFaderProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;

	_priority = static_cast<int>(rs->readUint32LE());
	_counter = static_cast<int>(rs->readUint32LE());
	_maxCounter = static_cast<int>(rs->readUint32LE());

	unsigned int i;
	for (i = 0; i < 12; ++i)
		_oldMatrix[i] = rs->readUint16LE();
	for (i = 0; i < 12; ++i)
		_newMatrix[i] = rs->readUint16LE();

	_fader = this; //static
	return true;
}

uint32 PaletteFaderProcess::I_fadeToPaletteTransform(const uint8 *args,
		unsigned int /*argsize*/) {
	ARG_UINT16(transform);
	ARG_UINT16(priority);

	// If current _fader has higher _priority, we do nothing
	if (_fader && _fader->_priority > priority)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

	_fader = new PaletteFaderProcess(static_cast<PalTransforms>(transform),
	                                priority, 45);

	return Kernel::get_instance()->addProcess(_fader);
}

#ifdef TEMPLAR
static uint32 startStepFade(const int16 to[12], unsigned int argsize, const uint8 *args);
#endif

uint32 PaletteFaderProcess::I_fadeToBlack(const uint8 *args,
		unsigned int argsize) {
	if (_fader && _fader->_priority > 0x7FFF)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

#ifdef TEMPLAR
	if (GAME_IS_CRUSADER) {
		static const int16 black[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
		return startStepFade(black, argsize, args);
	}
#endif

	int nsteps = (GAME_IS_U8 ? 30 : 40);
	if (argsize > 0) {
		ARG_UINT16(n);
		nsteps = n;
		if (argsize > 2) {
			ARG_UINT16(unk);
			warning("PaletteFaderProcess::I_fadeToBlackWithParam: Ignoring param %d", unk);
		}
	}

	_fader = new PaletteFaderProcess(TEX32_PACK_RGBA(0x00, 0x00, 0x00, 0x00), false, 0x7FFF, nsteps, true);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_fadeFromBlack(const uint8 *args,
		unsigned int argsize) {
	if (_fader && _fader->_priority > 0x7FFF)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

	int nsteps = (GAME_IS_U8 ? 30 : 40);
	if (argsize > 0) {
		ARG_UINT16(n);
		nsteps = n;
		if (argsize > 2) {
			ARG_UINT16(unk);
			warning("PaletteFaderProcess::I_fadeFromBlackWithParam: Ignoring param %d", unk);
		}
	}

	_fader = new PaletteFaderProcess(TEX32_PACK_RGBA(0x00, 0x00, 0x00, 0x00), true, 0x7FFF, nsteps, false);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_fadeToWhite(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

	_fader = new PaletteFaderProcess(TEX32_PACK_RGBA(0xFF, 0xFF, 0xFF, 0x00), false, 0x7FFF, 30, true);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_fadeFromWhite(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

	_fader = new PaletteFaderProcess(TEX32_PACK_RGBA(0xFF, 0xFF, 0xFF, 0x00), true, 0x7FFF, 30, false);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_lightningBolt(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > -1)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

	_fader = new PaletteFaderProcess(TEX32_PACK_RGBA(0xCF, 0xCF, 0xCF, 0x3F), true, -1, 10, false);
	return Kernel::get_instance()->addProcess(_fader);
}

static const int16 NoFadeMatrix[] = {0x800, 0, 0, 0,
					0, 0x800, 0, 0,
					0, 0, 0x800, 0
};
// Transform used in Crusader is Yib.  We only care about Y:
// Y = (r * 0.299 + g * 0.587 + b * 0.114)
static const int16 GreyFadeMatrix[] = {612, 1202, 233, 0,
					612, 1202, 233, 0,
					612, 1202, 233, 0
};

static const int16 AllWhiteMatrix[] = {0, 0, 0, 0x7ff,
					0, 0, 0, 0x7ff,
					0, 0, 0, 0x7ff
};

static const int16 AllBlackMatrix[] = {0, 0, 0, 0,
					0, 0, 0, 0,
					0, 0, 0, 0
};

#ifdef TEMPLAR
PaletteFaderProcess *PaletteFaderProcess::makeGreyFade(int frames) {
	Palette *pal = PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game);
	return new PaletteFaderProcess(pal->_matrix, GreyFadeMatrix, 0x7FFF, frames);
}

PaletteFaderProcess *PaletteFaderProcess::makeStepFade(const int16 from[12], const int16 to[12], int priority) {
	PaletteFaderProcess *fader = new PaletteFaderProcess(from, to, priority, 1);
	fader->_counter = 0;
	fader->_maxCounter = -1;
	return fader;
}

// The original's fade to the game palette or to black (intrinsics 07B, 09C,
// 09D: 1440:07cc, 1440:06f4, 1440:0bc6; 078, 09E: 1440:06e6, 1440:04ea). The
// number passed in only matters when it is 0: then the palette is set at once
// (1440:0000). Otherwise it is a step fade from the palette on screen.
static uint32 startStepFade(const int16 to[12], unsigned int argsize, const uint8 *args) {
	PaletteManager *pm = PaletteManager::get_instance();
	if (argsize >= 2 && (args[0] | (args[1] << 8)) == 0) {
		pm->transformPalette(PaletteManager::Pal_Game, to);
		return 0;
	}
	int16 from[12];
	pm->getTransformMatrix(from, PaletteManager::Pal_Game);
	PaletteFaderProcess::_fader = PaletteFaderProcess::makeStepFade(from, to, 0x7FFF);
	return Kernel::get_instance()->addProcess(PaletteFaderProcess::_fader);
}

#endif
uint32 PaletteFaderProcess::I_fadeToGreyScale(const uint8 * /*args*/,
unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	_fader = new PaletteFaderProcess(NoFadeMatrix, GreyFadeMatrix, 0x7FFF, 1);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_fadeToGivenColor(const uint8 *args,
		unsigned int argsize) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	// TODO: guessing that color order should be same as other one below?
	ARG_UINT8(r);
	ARG_UINT8(g);
	ARG_UINT8(b);
#ifdef TEMPLAR
	// CRUSADER.EXE 1440:0ab2: r, g and b are VGA levels (0-63, asserted),
	// made into a palette of that one colour (1260:0253) and faded to with
	// the same step fade process and arguments as the fade to the game
	// palette (1440:0000; 1440:0bc6). ScummVM read them as 0-255 levels, so
	// the colour came out at a quarter of its brightness, and used a timed
	// fade instead of the step fade.
	if (GAME_IS_CRUSADER) {
		const int16 to[12] = {0, 0, 0, static_cast<int16>(MIN<int>(r, 63) * 0x800 / 63),
		                      0, 0, 0, static_cast<int16>(MIN<int>(g, 63) * 0x800 / 63),
		                      0, 0, 0, static_cast<int16>(MIN<int>(b, 63) * 0x800 / 63)};
		return startStepFade(to, argsize >= 6 ? argsize - 6 : 0, args);
	}
#endif
	ARG_UINT16(nsteps);
	ARG_UINT16(unk);

	uint32 target = (r << 16) | (g << 8) | (b << 0);

	warning("PaletteFaderProcess::I_fadeToGivenColor: Ignoring param %d", unk);

	_fader = new PaletteFaderProcess(target, true, 0x7FFF, nsteps, false);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_fadeToGamePal(const uint8 *args,
		unsigned int argsize) {
	if (_fader && _fader->_priority > 0x7FFF)
		return 0;
	else if (_fader && !_fader->is_terminated())
		_fader->terminate();

#ifdef TEMPLAR
	if (GAME_IS_CRUSADER)
		return startStepFade(NoFadeMatrix, argsize, args);
#endif

	int nsteps = (GAME_IS_U8 ? 30 : 20);
	if (argsize > 0) {
		ARG_UINT16(n);
		nsteps = n;
		if (argsize > 2) {
			ARG_UINT16(unk);
			warning("PaletteFaderProcess::I_fadeToGamePalWithParam: Ignoring param %d", unk);
		}
	}

	int16 curmatrix[12];
	PaletteManager *pm = PaletteManager::get_instance();
	pm->getTransformMatrix(curmatrix, PaletteManager::Pal_Game);
	_fader = new PaletteFaderProcess(curmatrix, NoFadeMatrix, 0x7FFF, nsteps);
	return Kernel::get_instance()->addProcess(_fader);
}

uint32 PaletteFaderProcess::I_jumpToGreyScale(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	PaletteManager::get_instance()->transformPalette(PaletteManager::Pal_Game,
													 GreyFadeMatrix);
#ifdef TEMPLAR
	// Templar: the original (1028:0605) also stops the palette cycler.
	pauseCyclerForFade();
#endif
	return 0;
}

uint32 PaletteFaderProcess::I_jumpToAllBlack(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	PaletteManager::get_instance()->transformPalette(PaletteManager::Pal_Game,
													 AllBlackMatrix);
#ifdef TEMPLAR
	// Templar: the original (1440:07da) also stops the palette cycler.
	pauseCyclerForFade();
#endif
	return 0;
}

uint32 PaletteFaderProcess::I_jumpToAllWhite(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	PaletteManager::get_instance()->transformPalette(PaletteManager::Pal_Game,
													 AllWhiteMatrix);
#ifdef TEMPLAR
	// Templar: the original (1440:0853) also stops the palette cycler.
	pauseCyclerForFade();
#endif
	return 0;
}

uint32 PaletteFaderProcess::I_jumpToAllGivenColor(const uint8 *args,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	ARG_UINT8(r);
	ARG_UINT8(g);
	ARG_UINT8(b);

	// Transform matrix goes 0~2048, scale 0-63 vals from input
	const int16 r16 = static_cast<int16>(r) * 32;
	const int16 g16 = static_cast<int16>(g) * 32;
	const int16 b16 = static_cast<int16>(b) * 32;

	const int16 color_matrix[] = {0, 0, 0, r16,
						0, 0, 0, g16,
						0, 0, 0, b16
	};

	PaletteManager::get_instance()->transformPalette(PaletteManager::Pal_Game,
													 color_matrix);
	return 0;
}

uint32 PaletteFaderProcess::I_jumpToNormalPalette(const uint8 * /*args*/,
		unsigned int /*argsize*/) {
	if (_fader && _fader->_priority > 0x7FFF) return 0;
	else if (_fader) _fader->terminate();

	PaletteManager::get_instance()->transformPalette(PaletteManager::Pal_Game,
													 NoFadeMatrix);
#ifdef TEMPLAR
	// Templar: the original (1440:0a7c) starts the palette cycler again.
	resumeCyclerAfterFade();
#endif
	return 0;
}

} // End of namespace Ultima8
} // End of namespace Ultima
