/* Templar: No Misgivings
 *
 * Minimal stand-ins for the parts of ScummVM's GUI (gui/) that the engine
 * framework and the Crusader engine refer to. ScummVM's launcher and dialog
 * toolkit are not part of Templar; message boxes go to SDL and the other
 * dialogs are inert until Templar grows its own front end.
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

#ifndef TEMPLAR_SHIMS_GUI_H
#define TEMPLAR_SHIMS_GUI_H

#include "common/scummsys.h"
#include "common/str.h"
#include "common/ustr.h"
#include "common/str-array.h"
#include "common/error.h"
#include "common/keyboard.h"
#include "common/singleton.h"
#include "graphics/font.h"

class Engine;
class MetaEngine;
struct DetectedGame;

namespace GUI {

enum {
	kMessageOK = 0,
	kMessageAlt = 1
};

enum {
	kCloseCmd = 'clos',
	kOKCmd = 'ok  '
};

class CommandSender {
public:
	virtual ~CommandSender() {}
};

class CommandReceiver {
public:
	virtual ~CommandReceiver() {}
	virtual void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {}
};

class GuiObject : public CommandReceiver {
public:
	~GuiObject() override {}
};

class Dialog : public GuiObject {
public:
	~Dialog() override {}
	virtual int runModal() { return -1; }
	virtual void reflowLayout() {}
	virtual void handleTickle() {}
	virtual void handleKeyDown(Common::KeyState state) {}
	virtual void handleMouseWheel(int x, int y, int direction) {}
	virtual void close() {}
};

class MessageDialog : public Dialog {
public:
	MessageDialog(const Common::U32String &message);
	MessageDialog(const Common::String &message);
	MessageDialog(const Common::U32String &message,
	              const Common::U32String &defaultButton,
	              const Common::U32String &altButton = Common::U32String(),
	              Graphics::TextAlign alignment = Graphics::kTextAlignCenter,
	              const char *url = nullptr,
	              const Common::U32String &extraMessage = Common::U32String());
	MessageDialog(const Common::String &message,
	              const Common::String &defaultButton,
	              const Common::String &altButton = Common::String(),
	              Graphics::TextAlign alignment = Graphics::kTextAlignCenter,
	              const char *url = nullptr);
	MessageDialog(const Common::U32String &message,
	              const Common::U32String &defaultButton,
	              const Common::U32StringArray &altButtons,
	              Graphics::TextAlign alignment = Graphics::kTextAlignCenter);

	int runModal() override;

protected:
	Common::U32String _message;
	Common::U32StringArray _buttons; // [0] is the default button
	const char *_url;
};

class TimedMessageDialog : public MessageDialog {
public:
	TimedMessageDialog(const Common::U32String &message, uint32 duration);
	int runModal() override;
};

class MessageDialogWithURL : public MessageDialog {
public:
	MessageDialogWithURL(const Common::U32String &message, const char *url);
	MessageDialogWithURL(const Common::String &message, const char *url);
	MessageDialogWithURL(const Common::U32String &message, const char *url, const Common::U32String &defaultButton, Graphics::TextAlign alignment = Graphics::kTextAlignCenter);
	MessageDialogWithURL(const Common::String &message, const char *url, const char *defaultButton, Graphics::TextAlign alignment = Graphics::kTextAlignCenter);
};

class ChooserDialog : public Dialog {
public:
	ChooserDialog(const Common::U32String &title, Common::String dialogId = "Browser") {}
	void setList(const Common::U32StringArray &list) {}
};

class UnknownGameDialog : public Dialog {
public:
	UnknownGameDialog(const DetectedGame &detectedGame) {}
};

class SaveLoadChooser {
public:
	SaveLoadChooser(bool saveMode) {}
	SaveLoadChooser(const Common::U32String &title, const Common::U32String &buttonLabel, bool saveMode) {}
	~SaveLoadChooser() {}
	void selectChooser(const MetaEngine *engine) {}
	int runModalWithCurrentTarget() { return -1; }
	int runModalWithMetaEngineAndTarget(const MetaEngine *engine, const Common::String &target) { return -1; }
	const Common::U32String &getResultString() const { return _result; }
	static Common::String createDefaultSaveDescription(const int slot) { return Common::String::format("Save %d", slot); }
private:
	Common::U32String _result;
};

class OptionsContainerWidget : public GuiObject {
public:
	~OptionsContainerWidget() override {}
	virtual void load() {}
	virtual bool save() { return true; }
};

class OptionsDialog : public Dialog {
};

class GuiManager : public Common::Singleton<GuiManager> {
public:
	GuiManager() : _launched(true) {}
	bool isActive() const { return false; }
	void initTextToSpeech() {}
	bool _launched;
};

void displayErrorDialog(const Common::Error &error, const Common::U32String &extraText = Common::U32String());
void displayErrorDialog(const Common::U32String &text);

} // End of namespace GUI

#define g_gui (GUI::GuiManager::instance())

#endif
