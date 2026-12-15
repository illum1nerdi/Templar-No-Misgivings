/* Templar: No Misgivings
 *
 * --dump-gumps: write every gump shape frame and a sample of every game font
 * to PNG files, so menu art can be picked without a separate shape viewer.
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

#include "ui/templar-ui.h"
#include "ui/stance-hud.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/world/weapon_info.h"

#include "common/file.h"
#include "common/fs.h"
#include "common/textconsole.h"
#include "image/png.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/fonts/font_shape_archive.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/world/actors/anim_action.h"

namespace Templar {

using namespace Ultima::Ultima8;

static bool writeSurface(RenderSurface *surf, const Common::Path &path) {
	Common::DumpFile out;
	if (!out.open(path, true))
		return false;
	return Image::writePNG(out, *surf->getRawSurface());
}

// First frame of a few Silencer animations in all 16 directions (stance icon work).
static void dumpSilencerFrames(const Common::Path &base, const Graphics::PixelFormat &fmt) {
	Common::Path sub = base.join("silencer");
	Common::FSNode(sub).createDirectory();
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd->getMainShapes();
	Shape *shape = shapes->getShape(1);
	if (!shape)
		return;
	for (uint32 action = 0; action < 64; action++) {
		const AnimAction *aa = shapes->getAnim(1, action);
		if (!aa || aa->getDirCount() == 0)
			continue;
		for (int d = 0; d < 16; d++) {
			uint32 dd = aa->getDirCount() == 8 ? d / 2 : d;
			if (aa->getDirCount() == 8 && (d & 1))
				continue;
			if (aa->getSize() == 0)
				continue;
			(void)dd;
			const AnimFrame &af = aa->getFrame((Direction)d, 0);
			const ShapeFrame *fr = shape->getFrame(af._frame);
			if (!fr)
				continue;
			bool mir = af.is_flipped() || af.is_cruflipped();
			int W = 160, H = 160;
			RenderSurface surf(W, H, fmt);
			surf.BeginPainting();
			surf.fill32(TEX32_PACK_RGB(255, 0, 255), 0, 0, W, H);
			surf.Paint(shape, af._frame, W / 2, H * 3 / 4, mir);
			surf.EndPainting();
			Common::String name = Common::String::format("act%02u_dir%02d_f%d%s.png", action, d, af._frame, mir ? "_m" : "");
			writeSurface(&surf, sub.join(name));
		}
	}
}

// Every frame of a few world shapes (keycard 0x111, card readers 0x31d/0x31e).
static void dumpWorldShapes(const Common::Path &base, const Graphics::PixelFormat &fmt) {
	Common::Path sub = base.join("world");
	Common::FSNode(sub).createDirectory();
	MainShapeArchive *shapes = GameData::get_instance()->getMainShapes();
	static const uint32 kShapes[] = { 0x111, 0x31d, 0x31e };
	for (uint32 s : kShapes) {
		Shape *shape = shapes->getShape(s);
		if (!shape)
			continue;
		for (uint32 f = 0; f < shape->frameCount(); f++) {
			const ShapeFrame *frame = shape->getFrame(f);
			if (!frame || frame->_width <= 0 || frame->_height <= 0)
				continue;
			RenderSurface surf(frame->_width, frame->_height, fmt);
			surf.BeginPainting();
			surf.fill32(TEX32_PACK_RGB(255, 0, 255), 0, 0, frame->_width, frame->_height);
			surf.Paint(shape, f, frame->_xoff, frame->_yoff);
			surf.EndPainting();
			writeSurface(&surf, sub.join(Common::String::format("shape%04x_%02u_%dx%d.png", s, f, frame->_width, frame->_height)));
		}
	}
}

// Stance icons: the tactical and crouch icons with every weapon that has an
// overlay, and the four plain ones, at 2/3 and full size (RGBA: white edge,
// grey fill, black shadow, transparent).
static void dumpStanceIcons(const Common::Path &base) {
	Common::Path sub = base.join("stance");
	Common::FSNode(sub).createDirectory();
	MainShapeArchive *shapes = GameData::get_instance()->getMainShapes();
	const Graphics::PixelFormat rgba(4, 8, 8, 8, 8, 24, 16, 8, 0);
	auto write = [&](const StanceIcon &icon, const Common::String &name) {
		Graphics::Surface out;
		out.create(icon.w, icon.h, rgba);
		static const uint32 cols[4] = { 0, 0x000000FF, 0x686868FF, 0xFFFFFFFF };
		for (int y = 0; y < icon.h; y++)
			for (int x = 0; x < icon.w; x++)
				*(uint32 *)out.getBasePtr(x, y) = cols[icon.at(x, y)];
		Common::DumpFile f;
		if (f.open(sub.join(name), true))
			Image::writePNG(f, out);
		out.free();
	};
	// Every frame of each stance's animation (and of related ones) at full
	// size, for picking the pose.
	static const struct { int st; unsigned int action, restore; } kPoseAnims[] = {
		{ kStanceWalk, 1, 1 }, { kStanceRun, 3, 3 },
		{ kStanceTactical, 4, 4 }, { kStanceTactical, 7, 4 }, { kStanceTactical, 8, 4 },
		{ kStanceTactical, 36, 4 }, { kStanceTactical, 2, 4 },
		{ kStanceCrouch, 46, 46 }, { kStanceCrouch, 40, 46 }, { kStanceCrouch, 42, 46 },
		{ kStanceCrouch, 52, 46 }, { kStanceCrouch, 51, 46 },
	};
	for (const auto &pa : kPoseAnims) {
		const Stance st = (Stance)pa.st;
		setStanceIconAction(st, pa.action);
		const int n = stanceAnimFrames(st);
		for (int f = 0; f < n; f++) {
			setStanceIconFrame(st, f);
			StanceIcon icon;
			if (buildStanceIcon(st, 0x32e, 1, 1, 1, icon))
				write(icon, Common::String::format("frames_s%d_a%02u_f%02d.png", pa.st, pa.action, f));
		}
		setStanceIconFrame(st, 0);
		setStanceIconAction(st, pa.restore);
	}
	static const struct { int num, den; const char *tag; } kScales[] = { { 2, 3, "66" }, { 1, 1, "100" } };
	for (const auto &sc : kScales) {
		for (int st = 0; st < kStanceCount; st++) {
			StanceIcon icon;
			if (buildStanceIcon((Stance)st, 0x32e, sc.num, sc.den, 1, icon))
				write(icon, Common::String::format("stance%d_%s.png", st, sc.tag));
		}
		for (uint32 sh = 0; sh < shapes->getCount(); sh++) {
			const ShapeInfo *si = shapes->getShapeInfo(sh);
			if (!si || !si->_weaponInfo || !si->_weaponInfo->_overlayShape)
				continue;
			for (int st = kStanceTactical; st <= kStanceCrouch; st++) {
				StanceIcon icon;
				if (buildStanceIcon((Stance)st, sh, sc.num, sc.den, 1, icon))
					write(icon, Common::String::format("weapon_%03x_%s_%d_%s.png", sh,
					      si->_weaponInfo->_name.c_str(), st, sc.tag));
			}
		}
	}
}

void dumpGumpShapes(const Common::String &dir) {
	Common::Path base(dir, Common::Path::kNativeSeparator);
	Common::FSNode(base).createDirectory();

	RenderSurface *screen = Ultima8Engine::get_instance()->getRenderScreen();
	const Graphics::PixelFormat &fmt = screen->getRawSurface()->format;
	GumpShapeArchive *gumps = GameData::get_instance()->getGumps();
	PaletteManager *palman = Ultima::Ultima8::PaletteManager::get_instance();

	static const struct { PaletteManager::PalIndex index; const char *name; } kPals[] = {
		{ Ultima::Ultima8::PaletteManager::Pal_Game, "game" },
		{ Ultima::Ultima8::PaletteManager::Pal_Misc, "misc" },
		{ Ultima::Ultima8::PaletteManager::Pal_Diff, "diff" },
	};

	dumpSilencerFrames(base, fmt);
	dumpWorldShapes(base, fmt);
	dumpStanceIcons(base);
	int written = 0;
	for (const auto &p : kPals) {
		const Palette *pal = palman->getPalette(p.index);
		if (!pal)
			continue;
		Common::Path sub = base.join(p.name);
		Common::FSNode(sub).createDirectory();
		for (uint32 s = 0; s < gumps->getCount(); s++) {
			Shape *shape = gumps->getShape(s);
			if (!shape)
				continue;
			const Palette *old = shape->getPalette();
			shape->setPalette(pal);
			for (uint32 f = 0; f < shape->frameCount(); f++) {
				const ShapeFrame *frame = shape->getFrame(f);
				if (!frame || frame->_width <= 0 || frame->_height <= 0)
					continue;
				RenderSurface surf(frame->_width, frame->_height, fmt);
				surf.BeginPainting();
				surf.fill32(TEX32_PACK_RGB(255, 0, 255), 0, 0, frame->_width, frame->_height);
				surf.Paint(shape, f, frame->_xoff, frame->_yoff);
				surf.EndPainting();
				Common::String name = Common::String::format("gump%03u_%02u_%dx%d.png", s, f, frame->_width, frame->_height);
				if (writeSurface(&surf, sub.join(name)))
					written++;
			}
			shape->setPalette(old);
		}
	}

	// The mouse pointers (static/mouse.shp), in the palette the game uses for them.
	if (Shape *mouse = const_cast<Shape *>(GameData::get_instance()->getMouse())) {
		Common::Path sub = base.join("mouse");
		Common::FSNode(sub).createDirectory();
		for (uint32 f = 0; f < mouse->frameCount(); f++) {
			const ShapeFrame *frame = mouse->getFrame(f);
			if (!frame || frame->_width <= 0 || frame->_height <= 0)
				continue;
			RenderSurface surf(frame->_width, frame->_height, fmt);
			surf.BeginPainting();
			surf.fill32(TEX32_PACK_RGB(255, 0, 255), 0, 0, frame->_width, frame->_height);
			surf.Paint(mouse, f, frame->_xoff, frame->_yoff);
			surf.EndPainting();
			if (writeSurface(&surf, sub.join(Common::String::format("mouse_%02u_%dx%d.png", f, frame->_width, frame->_height))))
				written++;
		}
	}

	// Every glyph of every game font, in rows of 32 (frame n is character n
	// for most fonts). Fonts are shapes; some have empty frames.
	FontShapeArchive *fontArchive = GameData::get_instance()->getFonts();
	Common::Path fonts = base.join("fonts");
	Common::FSNode(fonts).createDirectory();
	for (uint32 i = 0; i < fontArchive->getCount(); i++) {
		// Font 2 in No Remorse is not in the 2D shape format and the shape
		// loader runs off its end; the game never uses it.
		if (i == 2)
			continue;
		Shape *font = fontArchive->getShape(i);
		if (!font || font->frameCount() == 0)
			continue;
		int cellW = 1, cellH = 1;
		for (uint32 f = 0; f < font->frameCount(); f++) {
			const ShapeFrame *fr = font->getFrame(f);
			if (fr) {
				cellW = MAX<int>(cellW, fr->_width + 2);
				cellH = MAX<int>(cellH, fr->_height + 2);
			}
		}
		// The credits fonts (16, 17) are drawn with the credits palette in
		// the game, so write those with it too.
		static const struct { PaletteManager::PalIndex index; const char *suffix; } kFontPals[] = {
			{ Ultima::Ultima8::PaletteManager::Pal_Game, "" },
			{ Ultima::Ultima8::PaletteManager::Pal_Cred, "_cred" },
			{ Ultima::Ultima8::PaletteManager::Pal_Misc, "_misc" },
			{ Ultima::Ultima8::PaletteManager::Pal_Diff, "_diff" },
		};
		const int cols = 32, rows = (font->frameCount() + cols - 1) / cols;
		for (const auto &fp : kFontPals) {
			const Palette *pal = palman->getPalette(fp.index);
			if (!pal || (fp.index != Ultima::Ultima8::PaletteManager::Pal_Game && i != 16 && i != 17))
				continue;
			const Palette *old = font->getPalette();
			if (fp.index != Ultima::Ultima8::PaletteManager::Pal_Game)
				font->setPalette(pal);
			RenderSurface surf(cols * cellW, rows * cellH, fmt);
			surf.BeginPainting();
			surf.fill32(TEX32_PACK_RGB(40, 40, 48), 0, 0, cols * cellW, rows * cellH);
			for (uint32 f = 0; f < font->frameCount(); f++) {
				const ShapeFrame *fr = font->getFrame(f);
				if (fr && fr->_width > 0)
					surf.Paint(font, f, (f % cols) * cellW + 1 + fr->_xoff, (f / cols) * cellH + 1 + fr->_yoff);
			}
			surf.EndPainting();
			font->setPalette(old);
			if (writeSurface(&surf, fonts.join(Common::String::format("font%02u%s_%ux%u.png", i, fp.suffix, cellW, cellH))))
				written++;
		}
	}

	debug("dump-gumps: wrote %d images to %s", written, dir.c_str());
}

} // End of namespace Templar
