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
#include "ui/templar-ui.h"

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
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/usecode/uc_list.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/loop_script.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "common/system.h"
#include "game/loadout.h"
#include "ui/ui-draw.h"

#include <map>
#include <math.h>

namespace Templar {

using namespace Ultima::Ultima8;

// Illuminerdi's stance art (data/stance-art): black inside, light grey (192)
// edge; the visor is black too, a flat helmet (Illuminerdi's pick).
static const unsigned int kArtFill = 0xFF000000u, kArtEdge = 0xFFC0C0C0u, kArtHole = 0xFF000000u;

/** stance_icon_opacity: percent, 10 to 100 (default 60). */
static int stanceIconOpacity() {
	// templar.ini lists the key empty until set: empty is the default.
	if (!ConfMan.hasKey("stance_icon_opacity") || ConfMan.get("stance_icon_opacity").empty())
		return 60;
	return CLIP(ConfMan.getInt("stance_icon_opacity"), 10, 100);
}
// Walk figure height in HUD pixels at 100% (the Silencer's sprite height):
// the scale settings are percentages of it.
static const int kArtFullHeight = 83;

/** Art pixels to HUD pixels at a scale. */
static double artScale(int num, int den) {
	return kArtFullHeight * (double)num / den / stanceArtWalkHeight();
}

/** The art's icon at HUD size: hard pixels, a ring of stance_icon_border px around it. */
static const ArgbImage *artIcon(Stance s, int num, int den) {
	static std::map<long, ArgbImage> cache;
	const int ring = stanceIconBorder();
	const long key = (((long)num * 1024 + den) * 4 + ring) * kStanceCount + s;
	auto it = cache.find(key);
	if (it == cache.end())
		it = cache.emplace(key, stanceArtCrisp(s, artScale(num, den), ring, kArtFill, kArtEdge)).first;
	return it->second.w ? &it->second : nullptr;
}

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
	if (!av)
		return kStanceRun;
	// Crouched, whether or not the trigger is held (Illuminerdi).
	if (av->isKneeling())
		return kStanceCrouch;
	if (g_lastInputWasPad) {
		// Tactical while the left trigger is held, else the walk/run toggle.
		if (padAimHeld() && padGameplayActive())
			return kStanceTactical;
		return padWalkMode() ? kStanceWalk : kStanceRun;
	}
	// Keyboard and mouse: weapon drawn and not running is tactical; walking
	// shows walk, anything else run.
	const Animation::Sequence a = av->getLastAnim();
	if (av->isInCombat() && a != Animation::run && a != Animation::combatRunSmallWeapon &&
	    a != Animation::combatRunLargeWeapon)
		return kStanceTactical;
	return a == Animation::walk ? kStanceWalk : kStanceRun;
}

void stanceIconScale(int &num, int &den) {
	// stance_icon_scale: a percentage (50, 66, 75, 100) instead of the default.
	if (ConfMan.hasKey("stance_icon_scale")) {
		const int pct = ConfMan.getInt("stance_icon_scale");
		if (pct == 66 || pct == 67) { num = 2; den = 3; return; }
		if (pct > 0 && pct <= 100) { num = pct; den = 100; return; }
	}
	// Illuminerdi's picks: 75% below 720 px tall (a 62 px walk figure at 640x480),
	// 77% from 720 up (96 screen pixels at 1080p and its 1.5x zoom).
	int ow = 0, oh = 0;
	displayOutputSize(ow, oh);
	num = (oh > 0 && oh < 720) ? 75 : 77;
	den = 100;
}

// Each stance's animation (Illuminerdi picked frame 3 of walk and run), facing down-right on screen
// (direction east in the world: dir 4 of 16).
static uint32 kActions[kStanceCount] = {
	Animation::walkCru, Animation::runCru, Animation::combatStandSmallWeapon, Animation::kneelingWithSmallWeapon
};
static const Direction kIconDir = dir_east;
// The gun drawn 1.5x its size (in tenths), so it shows in the icon (Illuminerdi).
static const int kWeaponScale = 15;

// The Silencer's starting pistol (BA-40): its weapon overlay goes in his
// hand for the stances with the weapon out.
static const uint32 kPistolShape = 0x32e;

// Frame of each stance's animation the icon uses (0 = first). Mockups change it.
static int g_stanceFrame[kStanceCount] = { 2, 2, 0, 0 };

void setStanceIconAction(Stance s, unsigned int action) {
	kActions[s] = action;
}

void setStanceIconFrame(Stance s, int frame) {
	g_stanceFrame[s] = frame;
}

int stanceAnimFrames(Stance s) {
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	const AnimAction *aa = shapes ? shapes->getAnim(1, kActions[s]) : nullptr;
	return aa ? (int)aa->getSize() : 0;
}

static bool spriteMask(Stance s, uint32 weaponShape, std::vector<unsigned char> &mask, int &w, int &h) {
	GameData *gd = GameData::get_instance();
	MainShapeArchive *shapes = gd ? gd->getMainShapes() : nullptr;
	Shape *shape = shapes ? shapes->getShape(1) : nullptr;
	const ShapeInfo *wsi = (shapes && weaponShape) ? shapes->getShapeInfo(weaponShape) : nullptr;
	const WeaponInfo *wi = wsi ? wsi->_weaponInfo : nullptr;
	// Big guns have their own stances.
	uint32 action = kActions[s];
	if (wi && !wi->_small) {
		if (s == kStanceTactical)
			action = Animation::combatStandLargeWeapon;
		else if (s == kStanceCrouch)
			action = Animation::kneelingWithLargeWeapon;
	}
	const AnimAction *aa = shapes ? shapes->getAnim(1, action) : nullptr;
	if (!shape || !aa || aa->getDirCount() == 0 || aa->getSize() == 0)
		return false;
	const int fi = CLIP<int>(g_stanceFrame[s], 0, (int)aa->getSize() - 1);
	const AnimFrame &af = aa->getFrame(kIconDir, fi);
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
	if ((s == kStanceTactical || s == kStanceCrouch) && wi) {
		const WpnOvlayDat *ovl = gd->getWeaponOverlay();
		const WeaponOverlayFrame *wf = ovl ? ovl->getOverlayFrame(action, wi->_overlayType, kIconDir, fi) : nullptr;
		Shape *wshape = wi ? shapes->getShape(wi->_overlayShape) : nullptr;
		if (wf && wshape && wshape->getFrame(wf->_frame)) {
			const int wx = ax + wf->_xOff, wy = ay + wf->_yOff;
			if (kWeaponScale <= 10) {
				canvas.Paint(wshape, wf->_frame, wx, wy, false);
			} else {
				// The gun drawn bigger around the point the game hangs it from.
				RenderSurface gun(cw, ch, fmt);
				gun.BeginPainting();
				gun.fill32(key, 0, 0, cw, ch);
				gun.Paint(wshape, wf->_frame, wx, wy, false);
				gun.EndPainting();
				const Graphics::ManagedSurface *g = gun.getRawSurface();
				int wxs = wx, wys = wy;
				Graphics::ManagedSurface *c = canvas.getRawSurface();
				const uint32 keyCol = fmt.RGBToColor(255, 0, 255);
				const int k = kWeaponScale;
				// Scale around where the gun meets his hand: the middle of the
				// gun pixels next to his own (else the middle of the gun).
				{
					long sx = 0, sy = 0, n = 0, bx = 0, by = 0, bn = 0;
					for (int y = 1; y < ch - 1; y++)
						for (int x = 1; x < cw - 1; x++) {
							if (*(const uint32 *)g->getBasePtr(x, y) == keyCol)
								continue;
							bx += x; by += y; bn++;
							bool touch = false;
							for (int dy = -1; dy <= 1 && !touch; dy++)
								for (int dx = -1; dx <= 1 && !touch; dx++)
									touch = *(const uint32 *)c->getBasePtr(x + dx, y + dy) != keyCol;
							if (touch) { sx += x; sy += y; n++; }
						}
					if (n) { wxs = (int)(sx / n); wys = (int)(sy / n); }
					else if (bn) { wxs = (int)(bx / bn); wys = (int)(by / bn); }
				}
				for (int y = 0; y < ch; y++)
					for (int x = 0; x < cw; x++) {
						const int sx = wxs + (int)floor((x - wxs + 0.5) * 10.0 / k - 0.5 + 0.5);
						const int sy = wys + (int)floor((y - wys + 0.5) * 10.0 / k - 0.5 + 0.5);
						if (sx < 0 || sy < 0 || sx >= cw || sy >= ch)
							continue;
						const uint32 v = *(const uint32 *)g->getBasePtr(sx, sy);
						if (v != keyCol)
							*(uint32 *)c->getBasePtr(x, y) = v;
					}
			}
		}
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
	buildStanceIcon(s, kPistolShape, num, den, border, icon);
	return icon.w ? &icon : nullptr;
}

bool buildStanceIcon(Stance s, uint32 weaponShape, int num, int den, int border, StanceIcon &icon) {
	std::vector<unsigned char> mask;
	int w = 0, h = 0;
	icon = StanceIcon();
	if (!spriteMask(s, weaponShape, mask, w, h))
		return false;
	cleanSpecks(mask, w, h);
	int sw = 0, sh = 0;
	std::vector<unsigned char> small = scaleMask(mask, w, h, num, den, sw, sh);
	fillHoles(small, sw, sh);
	icon = outlineIcon(small, sw, sh, border);
	return true;
}

void stanceSlotSize(int num, int den, int &w, int &h) {
	w = h = 0;
	for (int s = 0; s < kStanceCount; s++)
		if (const ArgbImage *i = artIcon((Stance)s, num, den)) {
			w = MAX(w, i->w);
			h = MAX(h, i->h);
		}
}

void paintStanceIcon(Gump *owner, RenderSurface *surf, int slotH, int num, int den) {
	const MainActor *av = getMainActor();
	if (!av || av->isDead())
		return;
	const Stance stance = currentStance();
	const ArgbImage *icon = artIcon(stance, num, den);
	if (!icon)
		return;
	Graphics::ManagedSurface *raw = surf->getRawSurface();
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	const Common::Rect32 clip = surf->getClippingRect();
	const Graphics::PixelFormat &fmt = raw->format;
	// At the left of the slot (the weapon box's left edge: the icon's
	// leftmost pixel, edge included, lines up with the box's), standing on
	// the slot's bottom edge.
	const int x0 = 0, y0 = slotH - icon->h;

	// Drawn bigger than one game pixel per icon pixel (the HUD's scale times
	// the zoom): smoothed at the screen's own resolution instead, handed to
	// the platform layer to draw on top. Only while nothing can cover it (no
	// menu or dialog open): otherwise the plain icon goes into the HUD with
	// everything else.
	const double outScale = displayZoom() * (double)Gump::_templarHudNum / Gump::_templarHudDen;
	if (outScale > 1.01 && padGameplayActive()) {
		static std::map<long long, ArgbImage> smoothCache;
		const int opacity = stanceIconOpacity();
		const long long key = (((((long long)(outScale * 1000 + 0.5) * 8 + stance) * 4 + stanceIconBorder()) * 1024 + num) * 128 + den) * 128 + opacity;
		auto it = smoothCache.find(key);
		if (it == smoothCache.end()) {
			// One screen pixel of white inside the outline and the border
			// setting's outside it (Illuminerdi: 1 + 1), the visor left black.
			ArgbImage img = stanceArtSmooth(stance, artScale(num, den) * outScale, 1.0,
			                                stanceIconBorder(), kArtFill, kArtEdge, kArtHole);
			// stance_icon_opacity: the whole icon, edge included.
			for (unsigned int &c : img.px)
				c = (((c >> 24) * opacity + 50) / 100) << 24 | (c & 0xFFFFFF);
			it = smoothCache.emplace(key, std::move(img)).first;
		}
		const ArgbImage &img = it->second;
		const double zoom = displayZoom();
		int32 gx = x0, gy = slotH;
		owner->GumpToScreenSpace(gx, gy);
		gy -= (int)(img.h / zoom + 0.5);
		if (img.w > 0)
			displaySetHudImage(img.px.data(), img.w, img.h, img.w, gx, gy);
		return;
	}

	// Blended over what is under it at stance_icon_opacity.
	const int a = stanceIconOpacity();
	for (int y = 0; y < icon->h; y++)
		for (int x = 0; x < icon->w; x++) {
			const unsigned int c = icon->px[y * icon->w + x];
			if (!(c >> 24) || !clip.contains(x0 + x, y0 + y))
				continue;
			const int px = x0 + x + ox, py = y0 + y + oy;
			if (px < 0 || py < 0 || px >= raw->w || py >= raw->h)
				continue;
			const uint32 under = fmt.bytesPerPixel == 4 ? *(const uint32 *)raw->getBasePtr(px, py)
			                                            : *(const uint16 *)raw->getBasePtr(px, py);
			uint8 ur, ug, ub;
			fmt.colorToRGB(under, ur, ug, ub);
			auto mix = [a](int over, int u) { return (uint8)((over * a + u * (100 - a) + 50) / 100); };
			const uint32 col = fmt.RGBToColor(mix((c >> 16) & 0xFF, ur), mix((c >> 8) & 0xFF, ug), mix(c & 0xFF, ub));
			if (fmt.bytesPerPixel == 4)
				*(uint32 *)raw->getBasePtr(px, py) = col;
			else
				*(uint16 *)raw->getBasePtr(px, py) = (uint16)col;
		}
}

// ---------------------------------------------------------------------------
// Placed bombs
// ---------------------------------------------------------------------------

static const uint16 kDetPacShape = 0x55F; // as MainActor::detonateBomb

int placedBombCount() {
	static int cached = 0;
	static uint32 at = 0;
	static bool valid = false;
	Kernel *k = Kernel::get_instance();
	MainActor *av = getMainActor();
	if (!k || !av || !World::get_instance() || !World::get_instance()->getCurrentMap())
		return 0;
	const uint32 now = k->getTickNum();
	if (valid && now - at < 10 && now >= at)
		return cached;
	// The same search detonateBomb makes: what Detonate would set off.
	UCList uclist(2);
	LOOPSCRIPT(script, LS_SHAPE_EQUAL(kDetPacShape));
	const Point3 pt = av->getLocation();
	World::get_instance()->getCurrentMap()->areaSearch(&uclist, script, sizeof(script), nullptr, 0x800, true, pt.x, pt.y);
	int n = 0;
	for (unsigned int i = 0; i < uclist.getSize(); ++i) {
		const Item *it = getItem(uclist.getuint16(i));
		if (it && !it->hasFlags(Item::FLG_CONTAINED))
			n++;
	}
	cached = n;
	at = now;
	valid = true;
	return n;
}

void paintBombIndicator(RenderSurface *surf, int x, int bottom) {
	const MainActor *av = getMainActor();
	if (!av || av->isDead())
		return;
	const int count = placedBombCount();
	if (count <= 0)
		return;
	uint16 gs, gf;
	if (!itemIcon(kDetPacShape, gs, gf))
		return;
	Shape *sh = GameData::get_instance()->getGumps()->getShape(gs);
	if (!sh)
		return;
	const Common::Point sz = UI::Painter::shapeSize(sh, gf);
	const int w = sz.x, h = sz.y;
	// The Detonate button (its own binding, else holding Holster), shown
	// while a controller is in use: its glyph overlaps the icon's top left.
	int input = kPadInputNone;
	if (g_lastInputWasPad) {
		input = padBinding(kPadBomb);
		if (input == kPadInputNone)
			input = padBinding(kPadHolster);
	}
	const int gx = 0, gy = bottom - h - 7;
	const int iconX = input != kPadInputNone ? x + 10 : x;
	// Painter mixes origin-relative and absolute drawing: draw from 0,0.
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	surf->SetOrigin(0, 0);
	// It may stand above the status bar's own area (stance icon off).
	const Common::Rect32 clip = surf->getClippingRect();
	surf->setClippingRect(Common::Rect32(0, 0, surf->getRawSurface()->w, surf->getRawSurface()->h));
	UI::Painter p(surf);
	const int left = ox + iconX, top = oy + bottom - h;
	// Live bombs: a red glow, pulsing about once a second.
	const double t = g_system->getMillis() / 1000.0;
	const int alpha = 120 + (int)(120 * (0.5 + 0.5 * sin(t * 2 * M_PI)));
	p.shapeGlow(sh, gf, left, top, 5, UI::rgba(0xFF, 0x18, 0x08, alpha));
	p.shape(sh, gf, left, top);
	// The count, centred, outlined in black so it reads over the icon.
	const Common::String num = Common::String::format("%d", count);
	const int font = UI::kFontSmall;
	const int tx = left + w / 2, ty = top + (h - UI::Painter::fontHeight(font)) / 2;
	for (int dy = -1; dy <= 1; dy++)
		for (int dx = -1; dx <= 1; dx++)
			if (dx || dy)
				p.text(font, num, tx + dx, ty + dy, UI::kAlignCenter, UI::rgba(0, 0, 0, 255));
	p.text(font, num, tx, ty, UI::kAlignCenter, UI::rgba(0xFF, 0xFF, 0xFF, 255));
	surf->setClippingRect(clip);
	surf->SetOrigin(ox, oy);
	if (input != kPadInputNone)
		paintInputGlyph(surf, x + gx, gy, input);
}

} // End of namespace Templar
