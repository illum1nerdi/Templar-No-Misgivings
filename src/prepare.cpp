/* Templar: No Misgivings
 *
 * The windowless setup step: find the game in the player's copy, check it
 * against ScummVM's detection table and copy what the engine reads into
 * <data>/game. Prints "progress <0..1> <text>" lines for RecompLauncher.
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

#include "prepare.h"
#include "audio/remaster.h"
#include "disc-image.h"
#include "installs.h"
#include "settings.h"
#include "templar-metaengine.h"

#include "common/md5.h"
#include "common/memstream.h"
#include "engines/advancedDetector.h"
#include "ultima/detection.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <stdio.h>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace Templar {

// Bump when the import's contents or layout change, so every install re-imports.
// 2: the credits files a store install keeps only on its CD image.
static const char *kImportVersion = "templar-import 2";
static const char *kDoneMarker = "templar-import.done";

// Top level folders of the game that the engine reads ("data" is No Regret's German release).
static const char *const kGameFolders[] = { "static", "usecode", "sound", "flics", "data", nullptr };

void (*g_prepareProgressHook)(double fraction, const char *text) = nullptr;
void (*g_prepareMessageHook)(const char *text) = nullptr;

static void progress(double f, const std::string &text) {
	printf("progress %.3f %s\n", f, text.c_str());
	fflush(stdout);
	if (g_prepareProgressHook)
		g_prepareProgressHook(f, text.c_str());
}

static void failure(const std::string &text) {
	printf("%s\n", text.c_str());
	fflush(stdout);
	if (g_prepareMessageHook)
		g_prepareMessageHook(text.c_str());
}

static std::string lower(std::string s) {
	for (char &c : s)
		if (c >= 'A' && c <= 'Z')
			c = c - 'A' + 'a';
	return s;
}

static bool isDiscImageName(const std::string &lowerName) {
	std::string ext = lowerName.size() > 4 ? lowerName.substr(lowerName.size() - 4) : std::string();
	return lowerName == "game.gog" || lowerName == "game.bin" || ext == ".iso" || ext == ".cue";
}

static fs::path toPath(const Common::String &s) {
	return fs::u8path(s.c_str());
}

/** A source of game files: a folder on disk or a CD image. */
class GameSource {
public:
	virtual ~GameSource() {}
	/** Relative paths (lowercase, '/' separated) of every file, and their sizes. */
	virtual bool list(std::vector<std::pair<std::string, uint64>> &out) = 0;
	virtual bool read(const std::string &rel, std::vector<byte> &data, uint64 maxBytes = UINT64_MAX) = 0;
	virtual bool copyTo(const std::string &rel, const fs::path &dst) = 0;
};

class FolderSource : public GameSource {
public:
	explicit FolderSource(const fs::path &root) : _root(root) {}

	bool list(std::vector<std::pair<std::string, uint64>> &out) override {
		std::error_code ec;
		for (auto it = fs::recursive_directory_iterator(_root, fs::directory_options::follow_directory_symlink, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
			if (it.depth() > 4) {
				it.disable_recursion_pending();
				continue;
			}
			if (!it->is_regular_file(ec))
				continue;
			std::string rel = lower(fs::relative(it->path(), _root, ec).generic_u8string());
			_real[rel] = it->path();
			out.push_back(std::make_pair(rel, (uint64)it->file_size(ec)));
		}
		return !out.empty();
	}

	bool read(const std::string &rel, std::vector<byte> &data, uint64 maxBytes) override {
		auto it = _real.find(rel);
		if (it == _real.end())
			return false;
		std::ifstream in(it->second, std::ios::binary);
		if (!in)
			return false;
		std::error_code ec;
		uint64 size = std::min<uint64>(fs::file_size(it->second, ec), maxBytes);
		data.resize((size_t)size);
		in.read((char *)data.data(), (std::streamsize)size);
		return (uint64)in.gcount() == size;
	}

	bool copyTo(const std::string &rel, const fs::path &dst) override {
		auto it = _real.find(rel);
		if (it == _real.end())
			return false;
		std::error_code ec;
		fs::copy_file(it->second, dst, fs::copy_options::overwrite_existing, ec);
		return !ec;
	}

	/** The file's path on disk (the listing's names are lowercase). */
	fs::path realPath(const std::string &rel) const {
		auto it = _real.find(rel);
		return it == _real.end() ? _root / fs::u8path(rel) : it->second;
	}

private:
	fs::path _root;
	std::map<std::string, fs::path> _real;
};

class DiscSource : public GameSource {
public:
	explicit DiscSource(DiscImage *disc) : _disc(disc) {}

	bool list(std::vector<std::pair<std::string, uint64>> &out) override {
		for (const auto &e : _disc->files())
			out.push_back(std::make_pair(lower(e.path), e.size));
		return !out.empty();
	}

	bool read(const std::string &rel, std::vector<byte> &data, uint64 maxBytes) override {
		const DiscImage::Entry *e = find(rel);
		return e && _disc->read(*e, data, maxBytes);
	}

	bool copyTo(const std::string &rel, const fs::path &dst) override {
		const DiscImage::Entry *e = find(rel);
		return e && _disc->extract(*e, dst);
	}

private:
	const DiscImage::Entry *find(const std::string &rel) const {
		for (const auto &e : _disc->files())
			if (lower(e.path) == rel)
				return &e;
		return nullptr;
	}
	std::unique_ptr<DiscImage> _disc;
};

// A .cue sheet names the .bin that holds the data track: return that file, or the
// path unchanged when it is not a cue sheet.
static fs::path resolveCueSheet(const fs::path &path) {
	if (lower(path.extension().u8string()) != ".cue")
		return path;
	std::ifstream in(path);
	std::string line;
	while (std::getline(in, line)) {
		size_t at = line.find_first_not_of(" \t");
		if (at == std::string::npos || lower(line.substr(at, 5)) != "file ")
			continue;
		size_t open = line.find('"', at);
		size_t close = open == std::string::npos ? open : line.find('"', open + 1);
		std::string name;
		if (close != std::string::npos) {
			name = line.substr(open + 1, close - open - 1);
		} else {
			// Unquoted: FILE name.bin BINARY
			size_t start = line.find_first_not_of(" \t", at + 5);
			size_t end = line.find_last_of(" \t");
			if (start != std::string::npos && end != std::string::npos && end > start)
				name = line.substr(start, end - start);
		}
		if (!name.empty())
			return path.parent_path() / fs::u8path(name);
	}
	return path;
}

static std::string readMarker(const fs::path &gameDir) {
	std::ifstream in(gameDir / kDoneMarker);
	std::string line;
	if (in)
		std::getline(in, line);
	return line;
}

/** Lowercase names of the files in dir/static (any case of "static"). */
static std::vector<std::string> staticFileNames(const fs::path &dir) {
	std::vector<std::string> out;
	std::error_code ec;
	for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
		std::error_code ec2;
		if (!it->is_directory(ec2) || lower(it->path().filename().u8string()) != "static")
			continue;
		for (auto f = fs::directory_iterator(it->path(), ec2); !ec2 && f != fs::directory_iterator(); f.increment(ec2)) {
			std::error_code ec3;
			if (f->is_regular_file(ec3))
				out.push_back(lower(f->path().filename().u8string()));
		}
	}
	return out;
}

static fs::path findDiscImageUnderPath(const fs::path &dir) {
	fs::path best;
	size_t bestDepth = 99;
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
		if (it.depth() >= 3)
			it.disable_recursion_pending();
		std::error_code ec2;
		if (it->is_regular_file(ec2) && isDiscImageName(lower(it->path().filename().u8string())) && (size_t)it.depth() < bestDepth) {
			best = it->path();
			bestDepth = it.depth();
		}
	}
	return best;
}

static int copyCdOnlyFilesPath(const fs::path &image, const fs::path &haveDir, const fs::path &outDir) {
	std::string err;
	std::unique_ptr<DiscImage> disc(DiscImage::open(resolveCueSheet(image), err));
	if (!disc)
		return -1;
	std::vector<std::string> have = staticFileNames(haveDir);
	std::vector<std::string> haveOut = staticFileNames(outDir);
	have.insert(have.end(), haveOut.begin(), haveOut.end());
	int copied = 0;
	for (const auto &e : disc->files()) {
		std::string rel = lower(e.path);
		// The game's static folder sits at the root of the CD.
		if (rel.compare(0, 7, "static/") != 0 || rel.find('/', 7) != std::string::npos)
			continue;
		std::string name = rel.substr(7);
		bool present = false;
		for (const auto &h : have)
			present = present || h == name;
		if (present)
			continue;
		std::error_code ec;
		fs::create_directories(outDir / "static", ec);
		if (!disc->extract(e, outDir / "static" / fs::u8path(name)))
			return -1;
		copied++;
	}
	return copied;
}

static int runImport(const Common::String &dataDir, const Common::String &gameCopy, const Common::String &gameId) {
	const fs::path data = toPath(dataDir);
	const fs::path gameDir = data / "game";
	const fs::path tmpDir = data / "game.importing";
	std::error_code ec;

	// A cancelled run may have left a half-finished import behind.
	fs::remove_all(tmpDir, ec);

	const bool reimportOwnCopy = gameCopy.empty();
	if (reimportOwnCopy && !fs::is_directory(gameDir)) {
		failure("There is no copy of the game to set up from. Choose your Crusader: No Remorse copy "
		        "(the GOG folder, GAME.GOG, a CD image or a folder of the CD's files).");
		return 4;
	}

	progress(0.0, "Looking at your copy of the game");

	std::unique_ptr<GameSource> source;
	fs::path copyPath = reimportOwnCopy ? gameDir : toPath(gameCopy);
	// "auto": the first store install found on this computer (Steam, then GOG).
	if (!reimportOwnCopy && gameCopy.equalsIgnoreCase("auto")) {
		std::vector<InstalledCopy> found = findInstalledCopies(gameId.c_str());
		if (found.empty()) {
			failure("No Steam or GOG install of the game was found on this computer. "
			        "Name your copy with --game=<folder or CD image>.");
			return 4;
		}
		copyPath = found[0].path;
		printf("found %s %s\n", found[0].store.c_str(), copyPath.u8string().c_str());
	}
	// "fd:N": an open file handed over by the system (Android's file picker).
	const bool fromHandle = gameCopy.hasPrefix("fd:");
	if (fromHandle) {
		std::string err;
		DiscImage *disc = DiscImage::open(copyPath, err);
		if (!disc) {
			failure("wrong-input game " + err);
			return 5;
		}
		source.reset(new DiscSource(disc));
	} else if (fs::is_directory(copyPath, ec)) {
		source.reset(new FolderSource(copyPath));
	} else if (fs::is_regular_file(copyPath, ec)) {
		std::string err;
		DiscImage *disc = DiscImage::open(resolveCueSheet(copyPath), err);
		if (!disc) {
			failure("wrong-input game " + err);
			return 5;
		}
		source.reset(new DiscSource(disc));
	} else {
		failure("The copy of the game at " + copyPath.u8string() + " can't be found or opened.");
		return 4;
	}

	std::vector<std::pair<std::string, uint64>> files;
	if (!source->list(files)) {
		failure("wrong-input game No files were found in " + copyPath.u8string() + ".");
		return 5;
	}

	// Find the game's root: the folder holding usecode/<x>usecode.flx.
	std::string root;
	std::string usecodeRel;
	Common::Array<Common::String> candidates = detectionFiles(gameId);
	auto findRoot = [&]() {
	for (const auto &f : files) {
		for (const auto &c : candidates) {
			std::string want = lower(c.c_str());
			if (f.first.size() >= want.size() && f.first.compare(f.first.size() - want.size(), want.size(), want) == 0 &&
			    (f.first.size() == want.size() || f.first[f.first.size() - want.size() - 1] == '/')) {
				std::string r = f.first.substr(0, f.first.size() - want.size());
				// Prefer the shallowest match (the CD has the game at its root).
				if (usecodeRel.empty() || r.size() < root.size()) {
					root = r;
					usecodeRel = f.first;
				}
			}
		}
	}
	};
	findRoot();
	bool readFromImage = !dynamic_cast<FolderSource *>(source.get());
	// A store folder that holds only the CD image (GOG's GAME.GOG, the Steam
	// release's GAME.BIN, or an .iso/.cue): read the game from the image.
	if (usecodeRel.empty() && dynamic_cast<FolderSource *>(source.get())) {
		std::string best;
		for (const auto &f : files) {
			std::string name = f.first.substr(f.first.rfind('/') + 1);
			if (isDiscImageName(name) && (best.empty() || f.first.size() < best.size()))
				best = f.first;
		}
		if (!best.empty()) {
			fs::path imagePath = static_cast<FolderSource *>(source.get())->realPath(best);
			std::string err;
			DiscImage *disc = DiscImage::open(resolveCueSheet(imagePath), err);
			if (disc) {
				printf("reading the CD image %s\n", imagePath.u8string().c_str());
				source.reset(new DiscSource(disc));
				readFromImage = true;
				files.clear();
				source->list(files);
				findRoot();
			} else {
				failure("wrong-input game " + imagePath.filename().u8string() + " can't be read: " + err);
				return 5;
			}
		}
	}
	if (usecodeRel.empty()) {
		failure("wrong-input game This isn't Crusader: No Remorse: there is no usecode/eusecode.flx in it.");
		return 5;
	}

	std::vector<byte> head;
	uint64 usecodeSize = 0;
	for (const auto &f : files)
		if (f.first == usecodeRel)
			usecodeSize = f.second;
	if (!source->read(usecodeRel, head, 5000)) {
		failure("Reading " + usecodeRel + " from your copy failed. The copy may be damaged.");
		return 4;
	}
	Common::MemoryReadStream headStream(head.data(), (uint32)head.size());
	Common::String md5 = Common::computeStreamMD5AsString(headStream, 5000);
	const Ultima::UltimaGameDescription *desc =
		matchDetectionFile(usecodeRel.substr(root.size()).c_str(), md5, (int64)usecodeSize, gameId);
	if (!desc) {
		failure("wrong-input game This version of Crusader isn't one Templar knows (" + usecodeRel + " " +
		        std::string(md5.c_str()) + ", " + std::to_string(usecodeSize) + " bytes).");
		return 5;
	}
	if (desc->desc.flags & ADGF_UNSTABLE)
		printf("warning This copy is %s. It is not fully supported; the GOG release (version 1.21) plays best.\n",
		       describeGame(desc).c_str());
	progress(0.05, std::string("Found ") + describeGame(desc).c_str());

	std::string markerWanted = std::string(kImportVersion) + " " + md5.c_str();
	// <data>/game holding only a CD image (GAME.GOG dropped there): extract it like any other copy.
	const bool ownFolder = reimportOwnCopy || (!fromHandle && fs::equivalent(copyPath, gameDir, ec));
	if (ownFolder && !readFromImage) {
		if (readMarker(gameDir) == markerWanted) {
			progress(1.0, "Already built");
			return 0;
		}
		// Re-importing from <data>/game itself: the files are already in place.
		fs::remove(gameDir / kDoneMarker, ec);
		std::ofstream out(gameDir / kDoneMarker);
		out << markerWanted << "\n";
		progress(1.0, "Checked the game files");
		return 0;
	}
	if (readMarker(gameDir) == markerWanted) {
		progress(1.0, "Already built");
		return 0;
	}

	// Copy the game folders into a temporary folder, then swap it in.
	fs::remove(gameDir / kDoneMarker, ec);
	std::vector<std::pair<std::string, uint64>> toCopy;
	uint64 totalBytes = 0;
	for (const auto &f : files) {
		if (f.first.compare(0, root.size(), root) != 0)
			continue;
		std::string rel = f.first.substr(root.size());
		std::string top = rel.substr(0, rel.find('/'));
		bool wanted = false;
		for (int i = 0; kGameFolders[i]; i++)
			wanted = wanted || (top == kGameFolders[i] && rel.find('/') != std::string::npos);
		if (!wanted)
			continue;
		toCopy.push_back(f);
		totalBytes += f.second;
	}

	fs::create_directories(tmpDir, ec);
	uint64 done = 0;
	int lastPct = -1;
	for (const auto &f : toCopy) {
		std::string rel = f.first.substr(root.size());
		fs::path dst = tmpDir / fs::u8path(rel);
		fs::create_directories(dst.parent_path(), ec);
		if (!source->copyTo(f.first, dst)) {
			failure("Copying " + rel + " failed. Check that there is enough free space and that the copy isn't damaged.");
			fs::remove_all(tmpDir, ec);
			return 1;
		}
		done += f.second;
		int pct = totalBytes ? (int)(done * 100 / totalBytes) : 100;
		if (pct != lastPct) {
			progress(0.05 + 0.9 * done / (double)(totalBytes ? totalBytes : 1), "Copying the game files");
			lastPct = pct;
		}
	}

	// A store install keeps a few files only on its CD image (GOG's GAME.GOG): the
	// credits, as the original reads them from the CD drive. Take the missing ones.
	if (dynamic_cast<FolderSource *>(source.get())) {
		fs::path image = findDiscImageUnderPath(copyPath);
		if (!image.empty()) {
			int n = copyCdOnlyFilesPath(image, tmpDir, tmpDir);
			if (n > 0)
				printf("copied %d file%s found only on the CD image %s\n", n, n == 1 ? "" : "s", image.u8string().c_str());
		}
	}

	// Close the copy (Windows can't move an open file), and keep CD images the
	// player put in <data>/game: they move into the new folder.
	source.reset();
	std::vector<fs::path> keep;
	for (auto it = fs::directory_iterator(gameDir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
		std::error_code ec2;
		std::string name = lower(it->path().filename().u8string());
		if (it->is_regular_file(ec2) && (isDiscImageName(name) || (name.size() > 4 && name.substr(name.size() - 4) == ".bin")))
			keep.push_back(it->path());
	}
	for (const auto &k : keep) {
		std::error_code ec2;
		fs::rename(k, tmpDir / k.filename(), ec2);
		if (ec2) {
			failure("Could not keep " + k.u8string() + " while setting up the game: " + ec2.message());
			fs::remove_all(tmpDir, ec2);
			return 1;
		}
	}
	ec.clear();
	fs::remove_all(gameDir, ec);
	fs::rename(tmpDir, gameDir, ec);
	if (ec) {
		failure("Could not move the imported files into place: " + ec.message());
		return 1;
	}
	{
		std::ofstream out(gameDir / kDoneMarker);
		out << markerWanted << "\n";
	}
	progress(1.0, "Done");
	return 0;
}

Common::String findDiscImageIn(const Common::String &dir) {
	std::error_code ec;
	for (auto it = fs::directory_iterator(toPath(dir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
		std::error_code ec2;
		std::string name = it->path().filename().u8string();
		if (it->is_regular_file(ec2) && isDiscImageName(lower(name)))
			return Common::String(name.c_str());
	}
	return Common::String();
}

Common::String findDiscImageUnder(const Common::String &dir) {
	return Common::String(findDiscImageUnderPath(toPath(dir)).u8string().c_str());
}

int copyCdOnlyFiles(const Common::String &image, const Common::String &haveDir, const Common::String &outDir) {
	return copyCdOnlyFilesPath(toPath(image), toPath(haveDir), toPath(outDir));
}

int runPrepare(const Common::String &dataDir, const Common::String &gameCopy, const Common::String &gameId) {
	const int rc = runImport(dataDir, gameCopy, gameId);
	if (rc != 0)
		return rc;
	// The remastered sounds (audio/remaster.h): cleaned once from the imported files.
	const fs::path data = toPath(dataDir);
	const std::string cache = (data / "cache" / "remaster-audio.bin").u8string();
	// Rebuilt on every prepare (it takes under a second), so a different copy of the game is picked up.
	progress(0.99, "Cleaning up the sounds");
	RemasterStats st;
	if (buildRemasterCache((data / "game").u8string(), cache, &st))
		printf("Remastered %d sounds (%.1f minutes of audio) in %.1f s on %d threads\n", st.samples,
		       st.frames / 11025.0 / 60.0, st.seconds, st.threads);
	progress(1.0, "Done");
	return 0;
}

} // End of namespace Templar
