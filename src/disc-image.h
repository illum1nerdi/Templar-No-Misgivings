/* Templar: No Misgivings
 *
 * Read-only ISO 9660 reader for CD images: plain 2048-byte sector images
 * (.iso, GOG's GAME.GOG) and raw 2352-byte sector images (.bin).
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

#ifndef TEMPLAR_DISC_IMAGE_H
#define TEMPLAR_DISC_IMAGE_H

#include "common/scummsys.h"
#include "common/endian.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace Templar {

class DiscImage {
public:
	struct Entry {
		std::string path;   // '/' separated, as on the disc (version suffix removed)
		uint32 extent;      // first logical block
		uint64 size;
	};

	/** Open an image; returns nullptr and a reason a player can act on if it isn't a readable CD image. */
	static DiscImage *open(const std::filesystem::path &file, std::string &error);
	~DiscImage();

	const std::vector<Entry> &files() const { return _files; }
	bool read(const Entry &e, std::vector<byte> &data, uint64 maxBytes = UINT64_MAX);
	bool extract(const Entry &e, const std::filesystem::path &dst);

private:
	DiscImage() : _f(nullptr), _sectorSize(2048), _dataOffset(0) {}
	bool readBlock(uint32 lba, byte *out);
	bool scanDirectory(uint32 extent, uint32 size, const std::string &prefix, int depth);

	FILE *_f;
	uint32 _sectorSize;
	uint32 _dataOffset;
	std::vector<Entry> _files;
};

} // End of namespace Templar

#endif
