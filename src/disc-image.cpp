/* Templar: No Misgivings
 *
 * Read-only ISO 9660 reader for CD images.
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

#include "disc-image.h"

#include <cstring>
#include <cstdlib>
#ifndef WIN32
#include <unistd.h>
#endif

namespace Templar {

static const byte kSync[12] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };

static FILE *openFile(const std::filesystem::path &p) {
#ifdef WIN32
	return _wfopen(p.wstring().c_str(), L"rb");
#else
	// "fd:N": an already open file (Android's file picker hands these over).
	const std::string s = p.native();
	if (s.compare(0, 3, "fd:") == 0) {
		int fd = dup(atoi(s.c_str() + 3));
		FILE *f = fd >= 0 ? fdopen(fd, "rb") : nullptr;
		if (!f && fd >= 0)
			close(fd);
		return f;
	}
	return fopen(p.c_str(), "rb");
#endif
}

static bool seek64(FILE *f, uint64 pos) {
#ifdef WIN32
	return _fseeki64(f, (long long)pos, SEEK_SET) == 0;
#else
	return fseeko(f, (off_t)pos, SEEK_SET) == 0;
#endif
}

DiscImage::~DiscImage() {
	if (_f)
		fclose(_f);
}

bool DiscImage::readBlock(uint32 lba, byte *out) {
	if (!seek64(_f, (uint64)lba * _sectorSize + _dataOffset))
		return false;
	return fread(out, 1, 2048, _f) == 2048;
}

DiscImage *DiscImage::open(const std::filesystem::path &file, std::string &error) {
	DiscImage *d = new DiscImage();
	d->_f = openFile(file);
	if (!d->_f) {
		error = "The file " + file.u8string() + " can't be opened.";
		delete d;
		return nullptr;
	}

	byte head[16];
	if (fread(head, 1, 16, d->_f) == 16 && memcmp(head, kSync, 12) == 0) {
		// Raw sectors: mode 1 has its data after a 16-byte header, mode 2 form 1 after 24.
		d->_sectorSize = 2352;
		d->_dataOffset = head[15] == 2 ? 24 : 16;
	}

	byte pvd[2048];
	if (!d->readBlock(16, pvd) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0) {
		error = "This file is not a CD image Templar can read (no ISO 9660 file system). "
		        "Choose the Steam or GOG install folder, GAME.GOG, GAME.BIN, an .iso or a .bin/.cue.";
		delete d;
		return nullptr;
	}

	const byte *root = pvd + 156;
	uint32 extent = READ_LE_UINT32(root + 2);
	uint32 size = READ_LE_UINT32(root + 10);
	if (!d->scanDirectory(extent, size, "", 0) || d->_files.empty()) {
		error = "The CD image's file list can't be read. The image may be damaged.";
		delete d;
		return nullptr;
	}
	return d;
}

bool DiscImage::scanDirectory(uint32 extent, uint32 size, const std::string &prefix, int depth) {
	if (depth > 8)
		return true;
	std::vector<byte> buf(2048);
	for (uint32 off = 0; off < size; off += 2048) {
		if (!readBlock(extent + off / 2048, buf.data()))
			return false;
		uint32 pos = 0;
		while (pos < 2048) {
			byte len = buf[pos];
			if (len == 0)
				break; // rest of this block is padding
			if (pos + len > 2048 || len < 34)
				return false;
			const byte *rec = buf.data() + pos;
			uint32 recExtent = READ_LE_UINT32(rec + 2);
			uint32 recSize = READ_LE_UINT32(rec + 10);
			byte flags = rec[25];
			byte nameLen = rec[32];
			std::string name((const char *)rec + 33, nameLen);
			pos += len;

			if (nameLen == 1 && (name[0] == 0 || name[0] == 1))
				continue; // "." and ".."
			size_t semi = name.find(';');
			if (semi != std::string::npos)
				name.resize(semi);
			if (!name.empty() && name.back() == '.')
				name.pop_back();

			std::string path = prefix.empty() ? name : prefix + "/" + name;
			if (flags & 0x02) {
				if (!scanDirectory(recExtent, recSize, path, depth + 1))
					return false;
			} else {
				Entry e;
				e.path = path;
				e.extent = recExtent;
				e.size = recSize;
				_files.push_back(e);
			}
		}
	}
	return true;
}

bool DiscImage::read(const Entry &e, std::vector<byte> &data, uint64 maxBytes) {
	uint64 size = e.size < maxBytes ? e.size : maxBytes;
	data.resize((size_t)size);
	byte block[2048];
	for (uint64 done = 0; done < size; done += 2048) {
		if (!readBlock(e.extent + (uint32)(done / 2048), block))
			return false;
		uint64 n = size - done < 2048 ? size - done : 2048;
		memcpy(data.data() + done, block, (size_t)n);
	}
	return true;
}

bool DiscImage::extract(const Entry &e, const std::filesystem::path &dst) {
#ifdef WIN32
	FILE *out = _wfopen(dst.wstring().c_str(), L"wb");
#else
	FILE *out = fopen(dst.c_str(), "wb");
#endif
	if (!out)
		return false;
	byte block[2048];
	bool ok = true;
	for (uint64 done = 0; done < e.size && ok; done += 2048) {
		ok = readBlock(e.extent + (uint32)(done / 2048), block);
		uint64 n = e.size - done < 2048 ? e.size - done : 2048;
		ok = ok && fwrite(block, 1, (size_t)n, out) == n;
	}
	ok = (fclose(out) == 0) && ok;
	return ok;
}

} // End of namespace Templar
