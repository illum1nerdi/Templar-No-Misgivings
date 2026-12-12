/* Templar: No Misgivings
 *
 * Implementations for the GUI stand-ins in gui/templar-gui.h.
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

#include "gui/templar-gui.h"
#include "common/system.h"
#include "common/textconsole.h"

#include <SDL3/SDL.h>

namespace Common {
DECLARE_SINGLETON(GUI::GuiManager);
}

namespace GUI {

static Common::U32StringArray makeButtons(const Common::U32String &def, const Common::U32String &alt) {
	Common::U32StringArray b;
	b.push_back(def.empty() ? Common::U32String("OK") : def);
	if (!alt.empty())
		b.push_back(alt);
	return b;
}

MessageDialog::MessageDialog(const Common::U32String &message)
	: _message(message), _buttons(makeButtons(Common::U32String(), Common::U32String())), _url(nullptr) {}

MessageDialog::MessageDialog(const Common::String &message)
	: _message(message), _buttons(makeButtons(Common::U32String(), Common::U32String())), _url(nullptr) {}

MessageDialog::MessageDialog(const Common::U32String &message, const Common::U32String &defaultButton,
                             const Common::U32String &altButton, Graphics::TextAlign alignment,
                             const char *url, const Common::U32String &extraMessage)
	: _message(message), _buttons(makeButtons(defaultButton, altButton)), _url(url) {
	if (!extraMessage.empty())
		_message += Common::U32String("\n\n") + extraMessage;
}

MessageDialog::MessageDialog(const Common::String &message, const Common::String &defaultButton,
                             const Common::String &altButton, Graphics::TextAlign alignment, const char *url)
	: _message(message), _buttons(makeButtons(Common::U32String(defaultButton), Common::U32String(altButton))), _url(url) {}

MessageDialog::MessageDialog(const Common::U32String &message, const Common::U32String &defaultButton,
                             const Common::U32StringArray &altButtons, Graphics::TextAlign alignment)
	: _message(message), _buttons(makeButtons(defaultButton, Common::U32String())), _url(nullptr) {
	for (const auto &b : altButtons)
		_buttons.push_back(b);
}

int MessageDialog::runModal() {
	Common::String text = _message.encode();
	if (_url)
		text += Common::String::format("\n\n%s", _url);

	debug(1, "Message: %s", text.c_str());

	Common::Array<Common::String> labels;
	for (const auto &b : _buttons)
		labels.push_back(b.encode());

	// SDL lists buttons right-to-left on Windows; keep the default button first for the user.
	Common::Array<SDL_MessageBoxButtonData> buttons;
	for (uint i = 0; i < labels.size(); i++) {
		SDL_MessageBoxButtonData d;
		d.flags = 0;
		if (i == 0)
			d.flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
		if (i == labels.size() - 1)
			d.flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
		d.buttonID = (int)i;
		d.text = labels[i].c_str();
		buttons.push_back(d);
	}

	SDL_MessageBoxData data;
	data.flags = SDL_MESSAGEBOX_INFORMATION;
	data.window = SDL_GL_GetCurrentWindow();
	data.title = "Templar: No Misgivings";
	data.message = text.c_str();
	data.numbuttons = (int)buttons.size();
	data.buttons = buttons.data();
	data.colorScheme = nullptr;

	int pressed = -1;
	if (!SDL_ShowMessageBox(&data, &pressed) || pressed < 0)
		return labels.size() > 1 ? (int)labels.size() - 1 : kMessageOK;
	return pressed;
}

TimedMessageDialog::TimedMessageDialog(const Common::U32String &message, uint32 duration)
	: MessageDialog(message) {}

int TimedMessageDialog::runModal() {
	// Non-blocking: just log, there is no OSD yet.
	debug(1, "%s", _message.encode().c_str());
	return kMessageOK;
}

MessageDialogWithURL::MessageDialogWithURL(const Common::U32String &message, const char *url)
	: MessageDialog(message, Common::U32String("OK"), Common::U32String(), Graphics::kTextAlignCenter, url) {}

MessageDialogWithURL::MessageDialogWithURL(const Common::String &message, const char *url)
	: MessageDialog(Common::U32String(message), Common::U32String("OK"), Common::U32String(), Graphics::kTextAlignCenter, url) {}

MessageDialogWithURL::MessageDialogWithURL(const Common::U32String &message, const char *url, const Common::U32String &defaultButton, Graphics::TextAlign alignment)
	: MessageDialog(message, defaultButton, Common::U32String(), alignment, url) {}

MessageDialogWithURL::MessageDialogWithURL(const Common::String &message, const char *url, const char *defaultButton, Graphics::TextAlign alignment)
	: MessageDialog(Common::U32String(message), Common::U32String(defaultButton), Common::U32String(), alignment, url) {}

void displayErrorDialog(const Common::Error &error, const Common::U32String &extraText) {
	Common::U32String text = Common::U32String(error.getDesc());
	if (!extraText.empty())
		text = extraText + Common::U32String(" ") + text;
	MessageDialog(text).runModal();
}

void displayErrorDialog(const Common::U32String &text) {
	MessageDialog(text).runModal();
}

} // End of namespace GUI
