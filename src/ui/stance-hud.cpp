/* Templar: No Misgivings
 *
 * Stance icon on the HUD (see stance-hud.h).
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

#include "ui/stance-hud.h"

#include "common/config-manager.h"
#include "game/pad-controls.h"
#include "platform/zoom.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/misc/direction.h"
#include "ultima/ultima8/world/actors/anim_action.h"
#include "ultima/ultima8/world/actors/animation.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

#include <map>

namespace Templar {

using namespace Ultima::Ultima8;

// Light grey ring (the meter numbers' grey), mid grey inside, black shadow.
static const uint8 kBorderGrey = 174, kFillGrey = 96;

bool stanceIconOn() {
	return !ConfMan.hasKey("stance_icon") || ConfMan.getBool("stance_icon");
}

static int g_forced = -1;

bool forceStance(const char *name) {
	static const char *const kNames[] = { "walk", "run", "tactical", "crouch" };
	for (int i = 0; i < kStanceCount; i++)
		if (!strcmp(name, kNames[i])) {
			g_forced = i;
			return true;
		}
	if (!strcmp(name, "off")) {
		g_forced = -1;
		return true;
	}
	return false;
}

Stance currentStance() {
	if (g_forced >= 0)
		return (Stance)g_forced;
	const MainActor *av = getMainActor();
	if (av && av->isKneeling())
		return kStanceCrouch;
	if (av && av->isInCombat()) {
		const Animation::Sequence a = av->getLastAnim();
		if (a != Animation::run && a != Animation::combatRunSmallWeapon && a != Animation::combatRunLargeWeapon)
			return kStanceTactical;
	}
	return padWalkMode() ? kStanceWalk : kStanceRun;
}

void stanceIconScale(int &num, int &den) {
	int ow = 0, oh = 0;
	displayOutputSize(ow, oh);
	if (oh > 0 && oh < 720) {
		num = 1;
		den = 2;
	} else {
		num = 2;
		den = 3;
	}
}

// The first frame of each stance's animation, facing down-right on screen
// (direction east in the world: dir 4 of 16).
static const uint32 kActions[kStanceCount] = {
	Animation::walkCru, Animation::runCru, Animation::combatStandSmallWeapon, Animation::kneelingWithSmallWeapon
};
static const Direction kIconDir = dir_east;

static bool spriteMask(Stance s, std::vector<unsigned char> &mask, int &w, int &h) {
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	Shape *shape = shapes ? shapes->getShape(1) : nullptr;
	const AnimAction *aa = shapes ? shapes->getAnim(1, kActions[s]) : nullptr;
	if (!shape || !aa || aa->getDirCount() == 0 || aa->getSize() == 0)
		return false;
	const AnimFrame &af = aa->getFrame(kIconDir, 0);
	const ShapeFrame *fr = shape->getFrame(af._frame);
	if (!fr || fr->_width <= 0 || fr->_height <= 0)
		return false;
	const bool mirrored = af.is_flipped() || af.is_cruflipped();
	const Graphics::Surface &src = fr->getSurface();
	w = src.w;
	h = src.h;
	mask.assign(w * h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			mask[y * w + (mirrored ? w - 1 - x : x)] = *(const uint8 *)src.getBasePtr(x, y) != fr->_keycolor;
	return true;
}

const StanceIcon *stanceIcon(Stance s, int num, int den) {
	static std::map<int, StanceIcon> cache;
	const int key = (num * 64 + den) * kStanceCount + s;
	auto it = cache.find(key);
	if (it != cache.end())
		return it->second.w ? &it->second : nullptr;
	StanceIcon &icon = cache[key];
	std::vector<unsigned char> mask;
	int w = 0, h = 0;
	if (spriteMask(s, mask, w, h)) {
		int sw = 0, sh = 0;
		std::vector<unsigned char> small = scaleMask(mask, w, h, num, den, sw, sh);
		fillHoles(small, sw, sh);
		icon = outlineIcon(small, sw, sh);
	}
	return icon.w ? &icon : nullptr;
}

void stanceSlotSize(int num, int den, int &w, int &h) {
	w = h = 0;
	for (int s = 0; s < kStanceCount; s++)
		if (const StanceIcon *i = stanceIcon((Stance)s, num, den)) {
			w = MAX(w, i->w);
			h = MAX(h, i->h);
		}
}

class CruStanceGump : public Gump {
public:
	ENABLE_RUNTIME_CLASSTYPE()
	CruStanceGump(int x, int y, int w, int h, int num, int den);
	bool PointOnGump(int mx, int my) override { return false; }
	uint16 TraceObjId(int32 mx, int32 my) override { return 0; }
	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;
private:
	int _num, _den;
};

DEFINE_RUNTIME_CLASSTYPE_CODE(CruStanceGump)

Gump *newStanceGump(int x, int y, int w, int h, int num, int den) {
	return new CruStanceGump(x, y, w, h, num, den);
}

CruStanceGump::CruStanceGump(int x, int y, int w, int h, int num, int den)
	: Gump(x, y, w, h, 0, FLAG_DONT_SAVE), _num(num), _den(den) {}

void CruStanceGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	const MainActor *av = getMainActor();
	if (!av || av->isDead())
		return;
	const StanceIcon *icon = stanceIcon(currentStance(), _num, _den);
	if (!icon)
		return;
	Graphics::ManagedSurface *raw = surf->getRawSurface();
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	const Common::Rect32 clip = surf->getClippingRect();
	const Graphics::PixelFormat &fmt = raw->format;
	const uint32 cols[4] = { 0, fmt.RGBToColor(0, 0, 0), fmt.RGBToColor(kFillGrey, kFillGrey, kFillGrey),
	                         fmt.RGBToColor(kBorderGrey, kBorderGrey, kBorderGrey) };
	// Centred in the slot, standing on its bottom edge.
	const int x0 = (_dims.width() - icon->w) / 2, y0 = _dims.height() - icon->h;
	for (int y = 0; y < icon->h; y++)
		for (int x = 0; x < icon->w; x++) {
			const unsigned char k = icon->at(x, y);
			if (!k || !clip.contains(x0 + x, y0 + y))
				continue;
			const int px = x0 + x + ox, py = y0 + y + oy;
			if (px < 0 || py < 0 || px >= raw->w || py >= raw->h)
				continue;
			if (fmt.bytesPerPixel == 4)
				*(uint32 *)raw->getBasePtr(px, py) = cols[k];
			else
				*(uint16 *)raw->getBasePtr(px, py) = (uint16)cols[k];
		}
}

} // End of namespace Templar
