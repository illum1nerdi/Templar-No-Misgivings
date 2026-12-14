/* Templar: No Misgivings
 *
 * Drawing helpers for Templar's menus: text in the game's own fonts (with
 * tinting), procedural panels and frames in the game's red/green style,
 * controller button glyphs, and the integer scaler that lets one menu
 * layout fit both 640x480 and widescreen resolutions.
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

#ifndef TEMPLAR_UI_UI_DRAW_H
#define TEMPLAR_UI_UI_DRAW_H

#include "common/rect.h"
#include "common/str.h"

namespace Ultima {
namespace Ultima8 {
class RenderSurface;
class Shape;
class ShapeFrame;
}
}

namespace Templar {
namespace UI {

using Ultima::Ultima8::RenderSurface;
using Ultima::Ultima8::Shape;

// Colours (TEX32 packed, alpha in the top byte).
uint32 rgb(int r, int g, int b);
uint32 rgba(int r, int g, int b, int a);

extern const uint32 kColRedBright;
extern const uint32 kColRed;
extern const uint32 kColRedDark;
extern const uint32 kColGreen;
extern const uint32 kColGreenBright;
extern const uint32 kColGreenDim;
extern const uint32 kColAmber;
extern const uint32 kColGrey;
extern const uint32 kColWhite;

// Game fonts used by the menus.
enum {
	kFontTitle = 16,    // big credits font, drawn with a red gradient
	kFontTitle2 = 17,   // big orange credits font
	kFontItem = 14,     // large sci-fi font, drawn flat in the tint colour
	kFontTerminal = 6,  // green computer terminal font
	kFontSmall = 4,     // light grey small font
	kFontLabel = 13,    // red small capitals
	kFontYellow = 15    // yellow small font
};

enum Align { kAlignLeft, kAlignCenter, kAlignRight };

/** The pad and keyboard prompts drawn in the button bar. */
enum Glyph {
	kGlyphA, kGlyphB, kGlyphX, kGlyphY,
	kGlyphLB, kGlyphRB, kGlyphStart, kGlyphDpad,
	kGlyphLBRound, kGlyphRBRound, // the bumpers as round buttons (HUD boxes)
	kGlyphKey // keyboard key cap: label given separately
};

class Painter {
public:
	explicit Painter(RenderSurface *surf);

	RenderSurface *surface() const { return _surf; }
	int width() const { return _w; }
	int height() const { return _h; }
	uint32 time() const { return _time; }
	void setTime(uint32 ms) { _time = ms; }

	void fill(const Common::Rect &r, uint32 col);
	void blend(const Common::Rect &r, uint32 col);
	void frame(const Common::Rect &r, uint32 col);
	void hline(int x1, int x2, int y, uint32 col);
	void vline(int x, int y1, int y2, uint32 col);

	/** Dark translucent panel with a red border and corner brackets. */
	void panel(const Common::Rect &r, bool bright = false);
	/** A panel title strip: red bar with the title in the item font. */
	void panelHeader(const Common::Rect &r, const Common::String &title);
	/** The animated focus bar behind the selected menu entry. */
	void focusBar(const Common::Rect &r);
	/** Corner brackets only. */
	void brackets(const Common::Rect &r, uint32 col, int len);
	/**
	 * The HUD's see-through box (gump 1, frame 0) at any size: the light
	 * top/left edge, the body and the dark bottom/right edge, blended the
	 * way the engine's translucency indices 12, 13 and 14 are.
	 */
	void hudBox(const Common::Rect &r);
	/** Horizontal scanlines over a rectangle (CRT look). */
	void scanlines(const Common::Rect &r, int alpha);
	/** Procedural backdrop: black, a faint red grid and scanlines. */
	void techBackdrop(const Common::Rect &r);

	/** Draw a gump shape frame with its top-left corner at x,y. */
	void shape(Shape *s, uint32 frame, int x, int y);
	/**
	 * A gump shape frame at half size (each 2x2 block of its pixels averaged,
	 * edges blended by how much of the block is covered), top-left at x,y.
	 */
	void shapeHalf(Shape *s, uint32 frame, int x, int y);
	/** shapeHalf's silhouette in one colour (for shadows and outlines). */
	void shapeHalfTint(Shape *s, uint32 frame, int x, int y, uint32 rgba);
	/**
	 * A glow around shape's picture (shapeHalf's when half) at the same x,y:
	 * col (its alpha at full strength) fading out over radius pixels from
	 * the picture's edge.
	 */
	void shapeGlow(Shape *s, uint32 frame, int x, int y, int radius, uint32 col, bool half = false);
	/** Size of a shape frame (0,0 if missing). */
	static Common::Point shapeSize(Shape *s, uint32 frame);

	/**
	 * Draw text. y is the top of the line. tint=0 keeps the font's own
	 * colours, otherwise the glyphs are blended towards tint (its alpha
	 * says how strongly). Returns the width drawn.
	 */
	int text(int font, const Common::String &str, int x, int y, Align align = kAlignLeft, uint32 tint = 0);
	/** Word-wrapped text inside width w. Returns the height used. */
	int textWrapped(int font, const Common::String &str, int x, int y, int w, uint32 tint = 0, int lineGap = 2);
	static int textWidth(int font, const Common::String &str);
	static int fontHeight(int font);

	/** A controller button / key prompt; returns its width. */
	int glyph(Glyph g, int x, int y, const Common::String &keyLabel = Common::String());
	static int glyphWidth(Glyph g, const Common::String &keyLabel = Common::String());
	/**
	 * glyph() with each of its pixels drawn as a scale x scale block and its
	 * alpha times alpha/255 (see-through prompts over the game). Returns the
	 * width drawn.
	 */
	int glyphScaled(Glyph g, int x, int y, int scale, int alpha, const Common::String &keyLabel = Common::String());

	/**
	 * A vertical scroll bar for a list showing rows first..first+visible-1 of
	 * total: an up arrow at the top of r, a down arrow at the bottom (each lit
	 * while there is more that way) and a thumb on the track between them.
	 * kScrollBarWidth is the width to leave for it.
	 */
	void scrollBar(const Common::Rect &r, int first, int visible, int total);
	static const int kScrollBarWidth = 11;
	/** The arrow boxes scrollBar() draws in r (for mouse clicks). */
	static Common::Rect scrollBarUp(const Common::Rect &r);
	static Common::Rect scrollBarDown(const Common::Rect &r);

	/** A horizontal slider bar. */
	void slider(const Common::Rect &r, int value, int min, int max, bool focused);

	/** A filled disc with a 1px rim. */
	void disc(int cx, int cy, int r, uint32 col, uint32 rim);
	/** A 1px line (blended when col has alpha). */
	void line(int x0, int y0, int x1, int y1, uint32 col);

	/** Blend one pixel (rgba's alpha says how much). */
	void blendPixel(int x, int y, uint32 rgba);

private:
	void glyphPixel(int x, int y, int px, int py, uint32 col);
	void paintMaskedGlyph(const Ultima::Ultima8::ShapeFrame *f, int left, int top, int lineTop, int lineH, uint32 tint);

	RenderSurface *_surf;
	int _w, _h;
	uint32 _time;
	int _glyphScale = 1, _glyphAlpha = 255; // glyphScaled
};

/**
 * Scale src (canvas) up by an integer factor into dst at (ox, oy),
 * nearest-neighbour, so the game's pixel art stays sharp.
 */
void scaleBlit(RenderSurface *src, RenderSurface *dst, int scale, int ox, int oy);
/** The inverse: sample dst's pixels down into the canvas (for overlays). */
void downSample(RenderSurface *screen, RenderSurface *canvas, int scale, int ox, int oy);

/**
 * The canvas a menu is laid out in for a screen of w x h: the largest
 * integer scale at which a 640x480 layout still fits, and the logical
 * size that results (640x480 stays 640x480; 1920x1080 is 960x540 at 2x).
 */
struct CanvasMetrics {
	int scale;
	int width, height; // logical canvas size
	int offsetX, offsetY; // where the scaled canvas sits on screen
};
CanvasMetrics canvasFor(int screenW, int screenH);

} // End of namespace UI
} // End of namespace Templar

#endif
