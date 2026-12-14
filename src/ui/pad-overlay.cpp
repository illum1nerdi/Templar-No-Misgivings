/* Templar: No Misgivings
 *
 * Controller help drawn over the engine's own keypad and terminal gumps:
 * the keypad's selected button and the button prompts under both.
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

#include "ui/ui-draw.h"
#include "ui/templar-ui.h"
#include "game/pad-controls.h"

#include "ultima/ultima8/gfx/render_surface.h"

namespace Templar {

int g_lastKeypadResult = -2;

namespace {

using namespace UI;

struct PromptItem {
	Glyph glyph;
	const char *label;
};

/**
 * Painter draws some pixels straight into the surface, so draw with the
 * surface's origin at 0,0 and move our coordinates by it instead.
 */
class AbsoluteOrigin {
public:
	explicit AbsoluteOrigin(Ultima::Ultima8::RenderSurface *surf) : _surf(surf) {
		_surf->GetOrigin(_ox, _oy);
		_surf->SetOrigin(0, 0);
	}
	~AbsoluteOrigin() { _surf->SetOrigin(_ox, _oy); }
	int x(int v) const { return v + _ox; }
	int y(int v) const { return v + _oy; }
private:
	Ultima::Ultima8::RenderSurface *_surf;
	int32 _ox = 0, _oy = 0;
};

const int kGap = 4;      // between a glyph and its label
const int kSpacing = 9;  // between two prompts
const int kStripH = 17;

int promptsWidth(const PromptItem *items, int n) {
	int w = 0;
	for (int i = 0; i < n; i++) {
		if (i)
			w += kSpacing;
		w += Painter::glyphWidth(items[i].glyph) + kGap + Painter::textWidth(kFontSmall, items[i].label);
	}
	return w;
}

/** A dark strip with the prompts centred on cx; top at y (absolute). */
void drawPrompts(Painter &p, const PromptItem *items, int n, int cx, int y) {
	const int w = promptsWidth(items, n) + 12;
	int left = cx - w / 2;
	left = MAX(2, MIN(left, p.width() - w - 2));
	y = MAX(2, MIN(y, p.height() - kStripH - 2));
	const Common::Rect strip(left, y, left + w, y + kStripH);
	p.blend(strip, rgba(0, 0, 0, 190));
	p.hline(strip.left, strip.right, strip.top, kColGreenDim);
	int x = left + 6;
	for (int i = 0; i < n; i++) {
		x += p.glyph(items[i].glyph, x, y + 2) + kGap;
		x += p.text(kFontSmall, items[i].label, x, y + 4, kAlignLeft, kColGreen) + kSpacing;
	}
}

} // namespace

void paintInputGlyph(Ultima::Ultima8::RenderSurface *surf, int x, int y, int input) {
	AbsoluteOrigin o(surf);
	Painter p(surf);
	Glyph g = kGlyphKey;
	switch (input) {
	case Common::JOYSTICK_BUTTON_A: g = kGlyphA; break;
	case Common::JOYSTICK_BUTTON_B: g = kGlyphB; break;
	case Common::JOYSTICK_BUTTON_X: g = kGlyphX; break;
	case Common::JOYSTICK_BUTTON_Y: g = kGlyphY; break;
	case Common::JOYSTICK_BUTTON_LEFT_SHOULDER: g = kGlyphLB; break;
	case Common::JOYSTICK_BUTTON_RIGHT_SHOULDER: g = kGlyphRB; break;
	case Common::JOYSTICK_BUTTON_START: g = kGlyphStart; break;
	default: break;
	}
	p.glyph(g, o.x(x), o.y(y), g == kGlyphKey ? padInputName(input) : Common::String());
}

void paintKeypadPad(Ultima::Ultima8::RenderSurface *surf, const Common::Rect &sel, int cx, int y) {
	AbsoluteOrigin o(surf);
	Painter p(surf);
	if (!sel.isEmpty()) {
		// Phosphor green frame just outside the button, with HUD corner marks.
		const Common::Rect r(o.x(sel.left) - 1, o.y(sel.top) - 1, o.x(sel.right) + 1, o.y(sel.bottom) + 1);
		p.frame(r, kColGreenBright);
		p.brackets(Common::Rect(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2), kColGreen, 4);
	}
	static const PromptItem items[] = {
		{ kGlyphDpad, "Move" }, { kGlyphA, "Press" }, { kGlyphX, "Delete" },
		{ kGlyphStart, "Enter" }, { kGlyphB, "Cancel" }
	};
	drawPrompts(p, items, ARRAYSIZE(items), o.x(cx), o.y(y));
}

void paintTerminalPad(Ultima::Ultima8::RenderSurface *surf, int cx, int y, int state) {
	AbsoluteOrigin o(surf);
	Painter p(surf);
	static const char *const labels[] = { "Skip", "More", "Done" };
	const PromptItem items[] = { { kGlyphA, labels[CLIP(state, 0, 2)] }, { kGlyphB, "Close" } };
	drawPrompts(p, items, ARRAYSIZE(items), o.x(cx), o.y(y));
}

} // End of namespace Templar
