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
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gfx/wpn_ovlay_dat.h"
#include "ultima/ultima8/world/actors/weapon_overlay.h"
#include "ultima/ultima8/world/weapon_info.h"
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

// White edge, mid grey inside, black shadow.
static const uint8 kBorderGrey = 255, kFillGrey = 104;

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
	// stance_icon_scale: a percentage (50, 66, 75, 100) instead of the default.
	if (ConfMan.hasKey("stance_icon_scale")) {
		const int pct = ConfMan.getInt("stance_icon_scale");
		if (pct == 66 || pct == 67) { num = 2; den = 3; return; }
		if (pct > 0 && pct <= 100) { num = pct; den = 100; return; }
	}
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

// The Silencer's starting pistol (BA-40): its weapon overlay goes in his
// hand for the stances with the weapon out.
static const uint32 kPistolShape = 0x32e;

static bool spriteMask(Stance s, std::vector<unsigned char> &mask, int &w, int &h) {
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	Shape *shape = shapes ? shapes->getShape(1) : nullptr;
	const AnimAction *aa = shapes ? shapes->getAnim(1, kActions[s]) : nullptr;
	if (!shape || !aa || aa->getDirCount() == 0 || aa->getSize() == 0)
		return false;
	const AnimFrame &af = aa->getFrame(kIconDir, 0);
	if (!shape->getFrame(af._frame))
		return false;
	const bool mirrored = af.is_flipped() || af.is_cruflipped();

	// Paint the frame (and the pistol) the way the world does, around the
	// same anchor point, then keep every pixel that isn't the key colour.
	const int cw = 256, ch = 256, ax = cw / 2, ay = ch * 3 / 4;
	Graphics::PixelFormat fmt(4, 8, 8, 8, 8, 24, 16, 8, 0);
	RenderSurface canvas(cw, ch, fmt);
	const uint32 key = TEX32_PACK_RGB(255, 0, 255);
	canvas.BeginPainting();
	canvas.fill32(key, 0, 0, cw, ch);
	canvas.Paint(shape, af._frame, ax, ay, mirrored);
	if (s == kStanceTactical || s == kStanceCrouch) {
		const ShapeInfo *si = shapes->getShapeInfo(kPistolShape);
		const WeaponInfo *wi = si ? si->_weaponInfo : nullptr;
		const WpnOvlayDat *ovl = gd->getWeaponOverlay();
		const WeaponOverlayFrame *wf = (wi && ovl) ? ovl->getOverlayFrame(kActions[s], wi->_overlayType, kIconDir, 0) : nullptr;
		Shape *wshape = wi ? shapes->getShape(wi->_overlayShape) : nullptr;
		if (wf && wshape && wshape->getFrame(wf->_frame))
			canvas.Paint(wshape, wf->_frame, ax + wf->_xOff, ay + wf->_yOff, false);
	}
	canvas.EndPainting();

	const Graphics::ManagedSurface *raw = canvas.getRawSurface();
	const uint32 keyCol = fmt.RGBToColor(255, 0, 255);
	int x0 = cw, y0 = ch, x1 = -1, y1 = -1;
	for (int y = 0; y < ch; y++)
		for (int x = 0; x < cw; x++)
			if (*(const uint32 *)raw->getBasePtr(x, y) != keyCol) {
				x0 = MIN(x0, x);
				y0 = MIN(y0, y);
				x1 = MAX(x1, x);
				y1 = MAX(y1, y);
			}
	if (x1 < 0)
		return false;
	w = x1 - x0 + 1;
	h = y1 - y0 + 1;
	mask.assign(w * h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			mask[y * w + x] = *(const uint32 *)raw->getBasePtr(x0 + x, y0 + y) != keyCol;
	return true;
}

int stanceIconBorder() {
	return ConfMan.hasKey("stance_icon_border") ? CLIP(ConfMan.getInt("stance_icon_border"), 1, 2) : 1;
}

const StanceIcon *stanceIcon(Stance s, int num, int den) {
	static std::map<int, StanceIcon> cache;
	const int border = stanceIconBorder();
	const int key = ((num * 64 + den) * 4 + border) * kStanceCount + s;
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
		icon = outlineIcon(small, sw, sh, border);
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
	// At the left of the slot, standing on its bottom edge.
	const int x0 = 0, y0 = _dims.height() - icon->h;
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
