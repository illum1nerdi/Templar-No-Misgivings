/* Templar: No Misgivings
 * Stand-in for ScummVM's engines/dialogs.h (global main menu, options dialog).
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef TEMPLAR_SHIMS_ENGINES_DIALOGS_H
#define TEMPLAR_SHIMS_ENGINES_DIALOGS_H

#include "gui/templar-gui.h"
#include "engines/metaengine.h"

class Engine;

class MainMenuDialog : public GUI::Dialog {
public:
	MainMenuDialog(Engine *engine) {}
};

namespace GUI {

class ConfigDialog : public OptionsDialog {
public:
	ConfigDialog() {}
	~ConfigDialog() override {}
};

class ExtraGuiOptionsWidget : public OptionsContainerWidget {
public:
	ExtraGuiOptionsWidget(GuiObject *widgetsBoss, const Common::String &name, const Common::String &domain, const ExtraGuiOptions &options) {}
};

} // End of namespace GUI

#endif
