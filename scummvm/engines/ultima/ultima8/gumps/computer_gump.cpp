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

#include "ultima/ultima8/gumps/computer_gump.h"
#ifdef TEMPLAR
#include "ui/templar-ui.h"
#endif

#include "common/keyboard.h"
#include "common/str.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/fonts/rendered_text.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/usecode/uc_machine.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(ComputerGump)

static const int COMPUTER_FONT = 6;
static const int COMPUTER_GUMP_SHAPE = 30;
static const int COMPUTER_GUMP_SOUND = 0x33;
static const int MAX_LINE_LEN = 19;

static const int TEXT_XOFF = 41;
static const int TEXT_YOFF = 38;

ComputerGump::ComputerGump()
	: ModalGump(), _curTextLine(0), _charOff(0), _nextCharTick(0), _paused(false), _curDisplayLine(0), _tick(0) {
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		_renderedLines[i] = nullptr;
	}
}

ComputerGump::ComputerGump(const Common::String &msg) :
	ModalGump(0, 0, 100, 100), _curTextLine(0), _curDisplayLine(0),
	_charOff(0), _nextCharTick(0), _paused(false), _tick(0) {
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		_renderedLines[i] = nullptr;
	}

#ifdef TEMPLAR
	_cruText = cruWrap(msg);
	return;
#endif
	// Split the string on ^ or flow to 20 char lines.
	debug("M '%s'", msg.c_str());
	uint32 start = 0;
	uint32 end = 0;
	for (uint32 i = 0; i < msg.size(); i++) {
		if (msg[i] == '^') {
			_textLines.push_back(msg.substr(start, end - start));
			debug("^ %d %d %d '%s'", i, start, end, _textLines.back().c_str());
			end = i + 1;
			start = i + 1;
			continue;
		}
		end++;
		if (end >= msg.size())
			break;
		if (end - start >= MAX_LINE_LEN) {
			while (end > start && msg[end] != ' ')
				end--;
			_textLines.push_back(msg.substr(start, end - start));
			debug("L %d %d %d '%s'", i, start, end, _textLines.back().c_str());
			i = end;
			end = i + 1;
			start = i + 1;
		}
	}
	if (start < msg.size())
		_textLines.push_back(msg.substr(start));
}

ComputerGump::~ComputerGump(void) {
#ifdef TEMPLAR
	cruClearRendered();
#endif
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		if (_renderedLines[i])
			delete _renderedLines[i];
	}
}

void ComputerGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);

	Shape *shape = GameData::get_instance()->getGumps()->
							getShape(COMPUTER_GUMP_SHAPE);
	if (!shape) {
		error("Couldn't load shape for computer");
		return;
	}

	const ShapeFrame *topFrame = shape->getFrame(0);
	const ShapeFrame *botFrame = shape->getFrame(1);
	if (!topFrame || !botFrame) {
		error("Couldn't load shape frames for computer");
		return;
	}

	_dims.left = 0;
	_dims.top = 0;
	_dims.setWidth(topFrame->_width);
	_dims.setHeight(topFrame->_height + botFrame->_height);

	Gump *topGump = new Gump(0, 0, topFrame->_width, topFrame->_height);
	topGump->SetShape(shape, 0);
	topGump->InitGump(this, false);
	Gump *botGump = new Gump(0, topFrame->_height, botFrame->_width, botFrame->_height);
	botGump->SetShape(shape, 1);
	botGump->InitGump(this, false);

}

void ComputerGump::run() {
	ModalGump::run();

	_tick++;
#ifdef TEMPLAR
	// 1398:08d2: one character per run, a pause for '*', the typing sound
	// for anything else (the original waits 1 tick of its 60 Hz timer per
	// character and 1470:0692(0x12c0) for '*': rates kept from ScummVM).
	if (_paused || cruAtEnd() || _tick < _nextCharTick)
		return;
	cruRevealChar();
	_nextCharTick = _tick + 2;
	if (_cruText[_cruShown - 1] == '*') {
		_nextCharTick += 10;
		return;
	}
	if (AudioProcess *a = AudioProcess::get_instance()) {
		if (a->isSFXPlaying(COMPUTER_GUMP_SOUND))
			a->stopSFX(COMPUTER_GUMP_SOUND, 0);
		a->playSFX(COMPUTER_GUMP_SOUND, 0x80, 0, 1);
	}
	return;
#endif
	if (_paused || _tick < _nextCharTick)
		return;

	bool playsound = nextChar();

	AudioProcess *audio = AudioProcess::get_instance();
	if (playsound && audio) {
		if (audio->isSFXPlaying(COMPUTER_GUMP_SOUND))
			audio->stopSFX(COMPUTER_GUMP_SOUND, 0);
		audio->playSFX(COMPUTER_GUMP_SOUND, 0x80, 0, 1);
	}
}


bool ComputerGump::nextChar() {
	Font *computerfont = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true);

	if (_charOff >= _textLines[_curTextLine].size()) {
		_curTextLine++;
		_curDisplayLine++;
		_charOff = 0;

		if (_curTextLine >= _textLines.size()) {
			_paused = true;
			return false;
		}
	}

	_nextCharTick = _tick + 2;

	Common::String display;
	if (_curDisplayLine == ARRAYSIZE(_renderedLines) - 1) {
		display = "<MORE>";
		_paused = true;
	} else {
		const Common::String &curline = _textLines[_curTextLine];
		if (_charOff < curline.size() && curline[_charOff] == '*') {
			_nextCharTick += 10;
			_charOff++;
			return false;
		}
		_charOff++;
		for (uint32 i = 0; i < _charOff && i < curline.size(); i++) {
			char next = curline[i];
			if (next == '*')
				display += ' ';
			else
				display += next;
		}
	}

	// Render the new line
	unsigned int remaining;
	RenderedText *rendered = computerfont->renderText(display, remaining);

	if (_renderedLines[_curDisplayLine] != nullptr) {
		delete _renderedLines[_curDisplayLine];
	}
	_renderedLines[_curDisplayLine] = rendered;

	return true;
}


void ComputerGump::Paint(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	ModalGump::Paint(surf, lerp_factor, scaled);
#ifdef TEMPLAR
	// 1398:0487: each shown character of the page on the grid at
	// (col * 8 + 41, row * 9 + 38); '*' and \x01 take no column, '^' starts a
	// row, column 20 wraps; "<MORE>" on row 13 once the page is full.
	{
		Font *font = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true);
		if (_cruRenderedUpTo > _cruShown)
			cruClearRendered();
		// Carry on from where the last paint stopped (cleared on a new page).
		int col = _cruRenderedCol, row = _cruRenderedRow;
		uint32 i = MAX(_cruPageStart, _cruRenderedUpTo);
		for (; i < _cruShown && row < 13; i++) {
			const char ch = _cruText[i];
			if (ch == '^') {
				col = 0;
				row++;
			} else if (ch != '\x01' && ch != '*') {
				unsigned int remaining;
				_cruRendered.push_back(CruChar{col, row, font->renderText(Common::String(ch), remaining)});
				col++;
			}
			if (col > 19) {
				col = 0;
				row++;
			}
		}
		_cruRenderedUpTo = i;
		_cruRenderedCol = col;
		_cruRenderedRow = row;
		for (const CruChar &c : _cruRendered)
			if (c.text)
				c.text->draw(surf, _x + TEXT_XOFF + c.col * 8, _y + TEXT_YOFF + c.row * 9);
		if (_paused) {
			if (!_cruMore) {
				unsigned int remaining;
				_cruMore = font->renderText("<MORE>", remaining);
			}
			_cruMore->draw(surf, _x + TEXT_XOFF, _y + TEXT_YOFF + 13 * 9);
		}
		if (Templar::g_lastInputWasPad && !IsHidden())
			Templar::paintTerminalPad(surf, _x + _dims.left + _dims.width() / 2, _y + _dims.bottom + 3, cruPadState());
		return;
	}
#endif
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		if (_renderedLines[i] != nullptr)
			_renderedLines[i]->draw(surf, _x + TEXT_XOFF, _y + TEXT_YOFF + i * 9);
	}
#ifdef TEMPLAR
	// Controller prompts under the terminal: what A does now, and B to leave.
	if (Templar::g_lastInputWasPad && !IsHidden()) {
		const int state = !_paused ? 0 : (_curTextLine < _textLines.size() ? 1 : 2);
		Templar::paintTerminalPad(surf, _x + _dims.left + _dims.width() / 2, _y + _dims.bottom + 3, state);
	}
#endif
}

void ComputerGump::nextScreen() {
	_nextCharTick = 0;
	_charOff = 0;
	_paused = false;
	_curTextLine++;
	_curDisplayLine = 0;

	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		if (_renderedLines[i] != nullptr) {
			delete _renderedLines[i];
			_renderedLines[i] = nullptr;
		}
	}

	if (_curTextLine >= _textLines.size())
		Close();
}

Gump *ComputerGump::onMouseDown(int button, int32 mx, int32 my) {
#ifdef TEMPLAR
	// 1398:0887: a click shows the rest of the page while typing (and does
	// nothing on a full page: only a key turns it); once all is shown it closes.
	if (cruAtEnd())
		Close();
	else
		cruSkipPage();
	return this;
#endif
	if (_paused) {
		nextScreen();
	} else {
		// Not super efficient but it does the job.
		while (!_paused)
			nextChar();
	}
	return this;
}

bool ComputerGump::OnKeyDown(int key, int mod) {
#ifdef TEMPLAR
	// 1398:0a2a: on a full page any key turns it; otherwise only Esc and
	// Enter count: at the end either closes, while typing Esc shows the rest
	// of the page (ScummVM closed on Esc and skipped on any key).
	if (_paused) {
		cruNextPage();
		return true;
	}
	if (key == Common::KEYCODE_ESCAPE || key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) {
		if (cruAtEnd())
			Close();
		else if (key == Common::KEYCODE_ESCAPE)
			cruSkipPage();
	}
	return true;
#endif
	if (key == Common::KEYCODE_ESCAPE) {
		_paused = true;
		Close();
	}

	if (_paused) {
		nextScreen();
	} else {
		// Not super efficient but it does the job.
		while (!_paused)
			nextChar();
	}

	return true;
}

#ifdef TEMPLAR
// 1398:03c8: copy the text, then for each character: a space is a break
// candidate, '^' restarts the count; once more than 19 characters are on the
// line, the last space becomes '^' (\x01 isn't counted).
Common::String ComputerGump::cruWrap(const Common::String &msg) {
	Common::String t = msg;
	int lastSpace = -1, count = 0;
	for (int i = 0; i < (int)t.size(); i++) {
		if (t[i] == ' ')
			lastSpace = i;
		if (t[i] == '^') {
			count = 0;
			lastSpace = -1;
		}
		if (count > 19 && lastSpace >= 0) {
			t.setChar('^', lastSpace);
			count = i - lastSpace;
			lastSpace = -1;
		}
		if (t[i] != '\x01')
			count++;
	}
	return t;
}

// 1398:0487's walk over the page: full once row 13 is reached.
bool ComputerGump::cruPageFull() const {
	int col = 0, row = 0;
	for (uint32 i = _cruPageStart; i < _cruShown; i++) {
		const char ch = _cruText[i];
		if (ch == '^') {
			col = 0;
			row++;
		} else if (ch != '\x01' && ch != '*') {
			col++;
		}
		if (col > 19) {
			col = 0;
			row++;
		}
		if (row == 13)
			return true;
	}
	return false;
}

void ComputerGump::cruRevealChar() {
	if (_paused || cruAtEnd())
		return;
	_cruShown++;
	if (cruPageFull())
		_paused = true;
}

// 1398:08d2 with the skip flag (+0x4a): reveal until the page is full or all is shown.
void ComputerGump::cruSkipPage() {
	while (!_paused && !cruAtEnd())
		cruRevealChar();
}

// 1398:0a2a on a full page: the next page starts at the next character.
void ComputerGump::cruNextPage() {
	_paused = false;
	_cruPageStart = _cruShown;
	cruClearRendered();
}

void ComputerGump::cruClearRendered() {
	for (CruChar &c : _cruRendered)
		delete c.text;
	_cruRendered.clear();
	_cruRenderedUpTo = 0;
	_cruRenderedCol = _cruRenderedRow = 0;
	delete _cruMore;
	_cruMore = nullptr;
}

int ComputerGump::cruPadState() const {
	return cruAtEnd() ? 2 : (_paused ? 1 : 0);
}

void ComputerGump::padAdvance() {
	if (cruAtEnd())
		Close();
	else if (_paused)
		cruNextPage();
	else
		cruSkipPage();
}
#endif

uint32 ComputerGump::I_readComputer(const uint8 *args, unsigned int /*argsize*/) {
	ARG_STRING(str);

	Gump *gump = new ComputerGump(str);
	gump->InitGump(0);
	gump->setRelativePosition(CENTER);

	return 0;
}

void ComputerGump::saveData(Common::WriteStream *ws) {
	warning("Trying to save ModalGump");
}

bool ComputerGump::loadData(Common::ReadStream *rs, uint32 version) {
	warning("Trying to load ModalGump");

	return false;
}

} // End of namespace Ultima8
} // End of namespace Ultima
