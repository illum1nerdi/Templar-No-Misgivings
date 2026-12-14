/* Templar: No Misgivings
 *
 * The Credits menu item: the game's own credits screens (ScummVM's
 * CruCreditsGump over the CD's static/credits.dat and cred.dat), followed by
 * a few screens for Templar itself.
 *
 * The GOG and Steam installs leave the credits files on the CD image, as the
 * DOS game reads them from the CD drive. A copy imported with --prepare takes
 * them from the image (prepare.cpp). For older imports or --game-dir they are
 * copied out of the CD image on first use into <data>/cache/cd/static.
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

#include "ui/credits.h"

#include "installs.h"
#include "prepare.h"
#include "settings.h"
#include "ui/templar-ui.h"

#include "common/archive.h"
#include "common/config-manager.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/memstream.h"

#include "ultima/ultima8/gfx/xform_blend.h"
#include "ultima/ultima8/audio/music_process.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gumps/cru_credits_gump.h"
#include "ultima/ultima8/gumps/gump_notify_process.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/ultima8.h"

namespace Templar {

using namespace Ultima::Ultima8;

static Common::String s_dataDir;
static bool s_cdFolderAdded = false;

void setCreditsDataDir(const Common::String &dataDir) {
	s_dataDir = dataDir;
}

// Templar's own screens after the game's: '@' a title line, '$' a name line,
// '*' ends a screen (each '*' one second). The credits fonts have capitals,
// spaces, commas and full stops, but no digits, colons or apostrophes; a
// line wider than the screen (about 30 letters) wraps.
static const char *const kTemplarCredits[] = {
	"@TEMPLAR", "@NO MISGIVINGS", "$A REBUILD FOR MODERN COMPUTERS", "$FREE SOFTWARE UNDER THE GPL", "***",
	"@BUILT ON", "$THE ULTIMA EIGHT ENGINE", "$OF SCUMMVM", "@BY", "$THE SCUMMVM TEAM", "$AND THE PENTAGRAM TEAM", "****",
	"@CONTROLLER DRAWINGS", "$XUMR, OPENGAMEART", "$CREATIVE COMMONS ATTRIBUTION", "***",
	"@PLATFORM", "$SIMPLE DIRECTMEDIA LAYER", "***",
	nullptr
};

/** Runs when the credits close in a mission: the level music back, then the game menu again. */
class CreditsEndProcess : public Process {
public:
	explicit CreditsEndProcess(bool restoreMusic) : _restoreMusic(restoreMusic) {
		_flags |= PROC_PREVENT_SAVE;
	}

	void run() override {
		MusicProcess *music = MusicProcess::get_instance();
		if (_restoreMusic && music)
			music->restoreTrackState();
		openMainMenu();
		terminate();
	}

private:
	bool _restoreMusic;
};

static bool creditsFilesPresent() {
	return Common::File::exists("static/credits.dat") && Common::File::exists("static/cred.dat");
}

static void addCdFolder(const Common::String &dir) {
	if (s_cdFolderAdded)
		return;
	Common::FSNode node(Common::Path(dir, Common::Path::kNativeSeparator));
	if (!node.isDirectory())
		return;
	SearchMan.addDirectory("templar-cd", node, 0, 2);
	s_cdFolderAdded = true;
}

static void loadCreditsPalette() {
	Common::File pf;
	if (!pf.open("static/cred.pal"))
		return;
	Common::MemoryReadStream xfds(CruXFormPal, 1024);
	PaletteManager::get_instance()->load(PaletteManager::Pal_Cred, pf, xfds);
}

/** Find the credits files: already there, copied before, or out of a CD image now. */
bool findCreditsFiles(Common::String &problem) {
	if (creditsFilesPresent())
		return true;
	const Common::String cacheDir = joinPath(joinPath(s_dataDir, "cache"), "cd");
	if (!s_dataDir.empty()) {
		addCdFolder(cacheDir);
		if (creditsFilesPresent()) {
			loadCreditsPalette();
			return true;
		}
	}

	// A CD image in the game folder, or in a Steam or GOG install of this computer.
	const Common::String gameDir = ConfMan.getPath("path").toString(Common::Path::kNativeSeparator);
	Common::Array<Common::String> images;
	Common::String image = findDiscImageUnder(gameDir);
	if (!image.empty())
		images.push_back(image);
	for (const auto &copy : findInstalledCopies(ConfMan.get("gameid") == "regret" ? "regret" : "remorse")) {
		image = findDiscImageUnder(Common::String(copy.path.u8string().c_str()));
		if (!image.empty())
			images.push_back(image);
	}
	for (const auto &img : images) {
		if (s_dataDir.empty() || copyCdOnlyFiles(img, gameDir, cacheDir) < 0)
			continue;
		addCdFolder(cacheDir);
		if (creditsFilesPresent()) {
			debug("Credits: copied from %s", img.c_str());
			loadCreditsPalette();
			return true;
		}
	}
	problem = "The credits are on the game's CD, and no CD image (such as GAME.GOG) was found.";
	return false;
}

bool playCredits(bool reopenMenu) {
	Common::File txt, bmp;
	if (!txt.open("static/credits.dat") || !bmp.open("static/cred.dat"))
		return false;

	// The game's text, cut at its end (an empty line), then Templar's screens.
	Common::Array<byte> text;
	text.resize(txt.size());
	txt.read(text.data(), text.size());
	size_t end = MIN<size_t>(4, text.size());
	while (end < text.size() && text[end] != 0) {
		while (end < text.size() && text[end] != 0)
			end++;
		end++; // past the line's terminator
	}
	text.resize(MIN(end, (size_t)text.size()));
	// The file ends without a terminator after its last line ("...&#").
	if (!text.empty() && text.back() != 0)
		text.push_back(0);
	for (int i = 0; kTemplarCredits[i]; i++) {
		const char *line = kTemplarCredits[i];
		for (const char *c = line; *c; c++)
			text.push_back((byte)*c);
		text.push_back(0);
	}
	text.push_back(0);

	Common::MemoryReadStream txtStream(text.data(), text.size());
	// In a mission: keep the level track's place under the credits music, as
	// the game menu does.
	MusicProcess *music = reopenMenu ? MusicProcess::get_instance() : nullptr;
	if (music)
		music->saveTrackState();
	Gump *gump = new CruCreditsGump(&txtStream, &bmp);
	gump->InitGump(nullptr);
	if (reopenMenu) {
		gump->CreateNotifier();
		Process *after = new CreditsEndProcess(music != nullptr);
		Kernel::get_instance()->addProcess(after);
		after->waitFor(gump->GetNotifyProcess()->getPid());
	}
	return true;
}

} // End of namespace Templar
