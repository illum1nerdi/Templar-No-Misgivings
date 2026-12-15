/* Templar: No Misgivings
 *
 * The accuracy reticle on screen (see reticle-hud.h).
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

#include "ui/reticle-hud.h"
#include "game/reticle-art.h"
#include "game/pad-controls.h"
#include "platform/zoom.h"

#include "common/util.h"
#include "common/config-manager.h"
#include "graphics/managed_surface.h"
#include "ultima/ultima8/gfx/render_surface.h"

#include <math.h>
#include <string.h>

namespace Templar {

using Ultima::Ultima8::RenderSurface;

void reticlePaint(RenderSurface *surf, double cx, double cy, double sizePct) {
	if (!surf || sizePct <= 0)
		return;
	int32 ox, oy;
	surf->GetOrigin(ox, oy);
	// The game picture's own pixels.
	const double gx = cx + ox, gy = cy + oy;
	const bool onTop = padGameplayActive();
	const double scale = onTop ? displayZoom() : 1.0;

	// The image's corner goes on a whole game pixel (the platform layer
	// places HUD images there, at the rounded output pixel); the reticle's
	// centre is drawn to a fraction of an image pixel from it.
	const double half = reticleHalfExtent(sizePct, scale);
	const int x0 = (int)floor(gx - half) - 2, y0 = (int)floor(gy - half) - 2;
	const double dx = gx * scale - floor(x0 * scale + 0.5), dy = gy * scale - floor(y0 * scale + 0.5);
	static ReticleImage art;
	drawReticle(art, sizePct, scale, dx - floor(dx), dy - floor(dy));
	const int padX = MAX(0, (int)floor(dx) - (int)floor(art.cx));
	const int padY = MAX(0, (int)floor(dy) - (int)floor(art.cy));
	ReticleImage img;
	img.w = art.w + padX;
	img.h = art.h + padY;
	img.px.assign((size_t)img.w * img.h, 0);
	for (int y = 0; y < art.h; y++)
		memcpy(&img.px[(size_t)(y + padY) * img.w + padX], &art.px[(size_t)y * art.w], art.w * 4);

	// reticle_opacity: the whole reticle, rim included.
	const int opacity = CLIP(ConfMan.getInt("reticle_opacity"), 10, 100);
	if (opacity < 100)
		for (uint32_t &c : img.px)
			c = (((c >> 24) * opacity + 50) / 100) << 24 | (c & 0xFFFFFF);

	if (onTop) {
		displaySetHudImage(img.px.data(), img.w, img.h, img.w, x0, y0, kHudImageReticle);
		return;
	}

	// Into the game picture, blended, inside the surface's clipping.
	Graphics::ManagedSurface *raw = surf->getRawSurface();
	if (!raw)
		return;
	const int px0 = x0, py0 = y0;
	Common::Rect32 clip = surf->getClippingRect();
	clip.translate(ox, oy);
	clip.clip(Common::Rect32(px0, py0, px0 + img.w, py0 + img.h));
	clip.clip(Common::Rect32(0, 0, raw->w, raw->h));
	const Graphics::PixelFormat &fmt = raw->format;
	for (int py = clip.top; py < clip.bottom; py++) {
		for (int px = clip.left; px < clip.right; px++) {
			const uint32 c = img.px[(size_t)(py - py0) * img.w + (px - px0)];
			const uint32 a = c >> 24;
			if (!a)
				continue;
			uint8 r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
			byte *dst = (byte *)raw->getBasePtr(px, py);
			if (a < 255) {
				const uint32 old = fmt.bytesPerPixel == 4 ? *(const uint32 *)dst : *(const uint16 *)dst;
				uint8 or_, og, ob;
				fmt.colorToRGB(old, or_, og, ob);
				r = (r * a + or_ * (255 - a) + 127) / 255;
				g = (g * a + og * (255 - a) + 127) / 255;
				b = (b * a + ob * (255 - a) + 127) / 255;
			}
			const uint32 col = fmt.RGBToColor(r, g, b);
			if (fmt.bytesPerPixel == 4)
				*(uint32 *)dst = col;
			else
				*(uint16 *)dst = (uint16)col;
		}
	}
}

} // namespace Templar
