/* Templar: No Misgivings
 *
 * Stand-ins for ScummVM's plugin manager (base/plugins.cpp) and version
 * strings (base/version.cpp). Templar links one engine statically and has no
 * music driver or scaler plugins.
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

#include "base/plugins.h"
#include "base/version.h"
#include "audio/musicplugin.h"
#include "graphics/scalerplugin.h"

const char gScummVMVersion[] = TEMPLAR_VERSION;
const char gScummVMBuildDate[] = __DATE__ " " __TIME__;
const char gScummVMCompiler[] = "";
const char gScummVMFullVersion[] = "Templar: No Misgivings " TEMPLAR_VERSION " (ScummVM " SCUMMVM_UPSTREAM_COMMIT ")";
const char gScummVMFeatures[] = "";

static PluginList g_noPlugins;

PluginType Plugin::getType() const {
	return _type;
}

const char *Plugin::getName() const {
	return _pluginObject ? _pluginObject->getName() : "";
}

namespace Common {
DECLARE_SINGLETON(MusicManager);
DECLARE_SINGLETON(ScalerManager);
}

const PluginList &MusicManager::getPlugins() const {
	return g_noPlugins;
}

const PluginList &ScalerManager::getPlugins() const {
	return g_noPlugins;
}

uint ScalerManager::getMaxExtraPixels() const {
	return 0;
}
