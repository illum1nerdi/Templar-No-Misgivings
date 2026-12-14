/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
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
 *
 */

#include "ultima/ultima8/gumps/gump.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gfx/shape_archive.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gumps/gump_notify_process.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/kernel/object_manager.h"
#include "ultima/ultima8/ultima8.h"
#ifdef TEMPLAR
#include "game/hud-scale.h"
#include "graphics/managed_surface.h"
#endif

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(Gump)

Gump::Gump() : Object(), _parent(nullptr), _owner(0),
	_x(0), _y(0), _flags(0), _layer(0), _index(-1),
	_shape(nullptr), _frameNum(0), _focusChild(nullptr),
	_notifier(0), _processResult(0) {
}

Gump::Gump(int inX, int inY, int width, int height, uint16 inOwner,
		   uint32 inFlags, int32 inLayer) :
	Object(), _owner(inOwner), _parent(nullptr), _x(inX), _y(inY),
	_dims(0, 0, width, height), _flags(inFlags), _layer(inLayer), _index(-1),
	_shape(nullptr), _frameNum(0), _children(), _focusChild(nullptr),
	_notifier(0), _processResult(0) {
	assignObjId(); // gumps always get an objid
}

Gump::~Gump() {
	// Get rid of focus
	if (_focusChild) _focusChild->OnFocus(false);
	_focusChild = nullptr;

	// Delete all children
	for (auto *g : _children) {
		delete g;
	}
}

void Gump::InitGump(Gump *newparent, bool take_focus) {
	if (newparent)
		newparent->AddChild(this, take_focus);
	else
		Ultima8Engine::get_instance()->addGump(this);

	if (_owner && !_notifier) CreateNotifier();
}

void Gump::SetShape(FrameID frame, bool adjustsize) {
	_shape = GameData::get_instance()->getShape(frame);
	_frameNum = frame._frameNum;

	if (adjustsize && _shape) {
		UpdateDimsFromShape();
	}
}

void Gump::UpdateDimsFromShape() {
	const ShapeFrame *sf = _shape->getFrame(_frameNum);
	assert(sf);
	_dims.left = -sf->_xoff;
	_dims.top = -sf->_yoff;
	_dims.setWidth(sf->_width);
	_dims.setHeight(sf->_height);
}

void Gump::CreateNotifier() {
	assert(_notifier == 0);

	// Create us a GumpNotifyProcess
	GumpNotifyProcess *p = new GumpNotifyProcess(_owner);
	p->setGump(this);
	_notifier = Kernel::get_instance()->addProcess(p);
}

void Gump::SetNotifyProcess(GumpNotifyProcess *proc) {
	assert(_notifier == 0);
	_notifier = proc->getPid();
}

GumpNotifyProcess *Gump::GetNotifyProcess() {
	return dynamic_cast<GumpNotifyProcess *>(Kernel::get_instance()->
	        getProcess(_notifier));
}


void Gump::Close(bool no_del) {
	GumpNotifyProcess *p = GetNotifyProcess();
	if (p) {
		p->notifyClosing(_processResult);
	}
	_notifier = 0;

	_flags |= FLAG_CLOSING;
	if (!_parent) {
		if (!no_del)
			delete this;
	} else {
		_parent->ChildNotify(this, Gump::GUMP_CLOSING);
		if (!no_del)
			_flags |= FLAG_CLOSE_AND_DEL;
	}
}

void Gump::RenderSurfaceChanged() {
	for (auto *g : _children) {
		g->RenderSurfaceChanged();
	}
}

void Gump::run() {
	// Iterate all children
	auto it = _children.begin();
	const auto end = _children.end();

	while (it != end) {
		Gump *g = *it;

		// Run the child if it's not closing
		if (!(g->_flags & FLAG_CLOSING))
			g->run();

		// If closing, we can kill it
		if (g->_flags & FLAG_CLOSING) {
			it = _children.erase(it);
			FindNewFocusChild();
			if (g->_flags & FLAG_CLOSE_AND_DEL) delete g;
		} else {
			++it;
		}
	}
}

void Gump::CloseItemDependents() {
	// Close it, and return
	if (_flags & FLAG_ITEM_DEPENDENT) {
		Close();
		return;
	}

	// Pass the MapChanged message to all the children
	auto it = _children.begin();
	const auto end = _children.end();

	while (it != end) {
		Gump *g = *it;

		// Pass to child if it's not closing
		if (!(g->_flags & FLAG_CLOSING)) g->CloseItemDependents();

		// If closing, we can kill it
		if (g->_flags & FLAG_CLOSING) {
			it = _children.erase(it);
			FindNewFocusChild();
			if (g->_flags & FLAG_CLOSE_AND_DEL) delete g;
		} else {
			++it;
		}
	}
}

bool Gump::GetMouseCursor(int32 mx, int32 my, Shape &shape, int32 &frame) {
	ParentToGump(mx, my);

	bool ret = false;

	// This reverse iterates the children
	for (auto it = _children.reverse_begin(); it != _children.end(); --it)
	{
		Gump *g = *it;

		// Not if closing or hidden
		if (g->_flags & FLAG_CLOSING || g->IsHidden())
			continue;

		// It's got the point
		if (g->PointOnGump(mx, my))
			ret = g->GetMouseCursor(mx, my, shape, frame);

		if (ret) break;
	}

	return ret;
}

void Gump::Paint(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	// Don't paint if hidden
	if (IsHidden()) return;
#ifdef TEMPLAR
	if (templarHudScaled()) {
		paintTemplarHud(surf, lerp_factor, scaled);
		return;
	}
#endif

	// Get old Origin
	int32 ox = 0, oy = 0;
	surf->GetOrigin(ox, oy);

	// Set the new Origin
	int32 nx = 0, ny = 0;
	GumpToParent(nx, ny);
	surf->SetOrigin(ox + nx, oy + ny);

	// Get Old Clipping Rect
	Common::Rect32 old_rect = surf->getClippingRect();

	// Set new clipping rect
	Common::Rect32 new_rect(_dims);
	new_rect.clip(old_rect);
	surf->setClippingRect(new_rect);

	// Paint This
	PaintThis(surf, lerp_factor, scaled);

	// Paint children
	PaintChildren(surf, lerp_factor, scaled);

	// Reset The Clipping Rect
	surf->setClippingRect(old_rect);

	// Reset The Origin
	surf->SetOrigin(ox, oy);
}

#ifdef TEMPLAR
int Gump::_templarHudNum = 1;
int Gump::_templarHudDen = 1;
int Gump::_templarMapNum = 1;
int Gump::_templarMapDen = 1;

bool Gump::templarHudScaled() const {
	return templarNum() != templarDen() && _parent && !_parent->_parent && isTemplarHud();
}

namespace {

// A HUD gump drawn at 1x before it's scaled onto the screen.
struct HudCanvas {
	RenderSurface *surf = nullptr;
	int w = 0, h = 0;
	Graphics::PixelFormat format;
	Common::Array<byte> before; // the background it started with
	Common::Array<byte> changed; // per HUD pixel: painted over
};
HudCanvas g_hudCanvas[4];
uint g_hudCanvasNext = 0;

RenderSurface *hudCanvas(int w, int h, const Graphics::PixelFormat &format, HudCanvas *&slot) {
	for (auto &c : g_hudCanvas)
		if (c.surf && c.w == w && c.h == h && c.format == format) {
			slot = &c;
			return c.surf;
		}
	HudCanvas &c = g_hudCanvas[g_hudCanvasNext++ % ARRAYSIZE(g_hudCanvas)];
	delete c.surf;
	c.surf = new RenderSurface(w, h, format);
	c.w = w;
	c.h = h;
	c.format = format;
	slot = &c;
	return c.surf;
}

inline uint32 readPixel(const byte *p, int bpp) {
	switch (bpp) {
	case 4: return *(const uint32 *)p;
	case 2: return *(const uint16 *)p;
	default: return *p;
	}
}

inline void writePixel(byte *p, int bpp, uint32 c) {
	switch (bpp) {
	case 4: *(uint32 *)p = c; break;
	case 2: *(uint16 *)p = (uint16)c; break;
	default: *p = (byte)c; break;
	}
}

struct Tap {
	int i0, i1, t;
};

} // End of anonymous namespace

static int32 templarFloorDiv(int64 a, int64 b) {
	int64 q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0)))
		q--;
	return (int32)q;
}

// Paint into a 1x canvas that starts as the screen under it (so blending
// HUD parts mix with the world), then scale the pixels the HUD painted onto
// the screen: whole scales nearest neighbour, half steps sharp bilinear.
// Pixels the HUD left alone keep the world at full resolution.
void Gump::paintTemplarHud(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	const int w = _dims.width(), h = _dims.height();
	if (w <= 0 || h <= 0)
		return;
	const Templar::HudScale s = { templarNum(), templarDen() };
	Graphics::ManagedSurface *raw = surf->getRawSurface();
	const int bpp = raw->format.bytesPerPixel;
	int32 ox = 0, oy = 0;
	surf->GetOrigin(ox, oy);
	Common::Rect32 clip = surf->getClippingRect();
	clip.translate(ox, oy);
	clip.clip(Common::Rect32(0, 0, raw->w, raw->h));
	// The HUD gump's top left corner on the screen, and its scaled size.
	const int32 x0 = ox + templarFloorDiv((int64)_x * s.num, s.den);
	const int32 y0 = oy + templarFloorDiv((int64)_y * s.num, s.den);
	const int32 dw = (w * s.num + s.den - 1) / s.den, dh = (h * s.num + s.den - 1) / s.den;
	Common::Rect32 dst(x0, y0, x0 + dw, y0 + dh);
	dst.clip(clip);
	if (dst.isEmpty())
		return;

	HudCanvas *slot = nullptr;
	RenderSurface *canvas = hudCanvas(w, h, raw->format, slot);
	Graphics::ManagedSurface *c = canvas->getRawSurface();
	// The background: the screen pixel under each HUD pixel's centre.
	for (int y = 0; y < h; y++) {
		const int32 sy = CLIP<int32>(y0 + templarFloorDiv((int64)(2 * y + 1) * s.num, 2 * s.den), 0, raw->h - 1);
		const byte *in = (const byte *)raw->getBasePtr(0, sy);
		byte *out = (byte *)c->getBasePtr(0, y);
		for (int x = 0; x < w; x++) {
			const int32 sx = CLIP<int32>(x0 + templarFloorDiv((int64)(2 * x + 1) * s.num, 2 * s.den), 0, raw->w - 1);
			memcpy(out + x * bpp, in + sx * bpp, bpp);
		}
	}
	slot->before.resize(w * h * bpp);
	for (int y = 0; y < h; y++)
		memcpy(&slot->before[y * w * bpp], c->getBasePtr(0, y), w * bpp);

	canvas->BeginPainting();
	canvas->SetOrigin(-_dims.left, -_dims.top);
	canvas->setClippingRect(_dims);
	PaintThis(canvas, lerp_factor, scaled);
	PaintChildren(canvas, lerp_factor, scaled);
	canvas->EndPainting();

	slot->changed.resize(w * h);
	bool any = false;
	for (int y = 0; y < h; y++) {
		const byte *now = (const byte *)c->getBasePtr(0, y);
		const byte *was = &slot->before[y * w * bpp];
		for (int x = 0; x < w; x++) {
			const bool ch = memcmp(now + x * bpp, was + x * bpp, bpp) != 0;
			slot->changed[y * w + x] = ch;
			any |= ch;
		}
	}
	if (!any)
		return;

	Common::Array<Tap> tx(dst.width()), ty(dst.height());
	for (int i = 0; i < dst.width(); i++)
		Templar::hudTap(dst.left + i - x0, s, w, tx[i].i0, tx[i].i1, tx[i].t);
	for (int i = 0; i < dst.height(); i++)
		Templar::hudTap(dst.top + i - y0, s, h, ty[i].i0, ty[i].i1, ty[i].t);

	const Graphics::PixelFormat &fmt = raw->format;
	const byte *cp = (const byte *)c->getPixels();
	const int cpitch = c->pitch;
	for (int j = 0; j < dst.height(); j++) {
		const Tap &vy = ty[j];
		byte *out = (byte *)raw->getBasePtr(dst.left, dst.top + j);
		const byte *row0 = cp + vy.i0 * cpitch;
		const byte *row1 = cp + vy.i1 * cpitch;
		const byte *ch0 = &slot->changed[vy.i0 * w];
		const byte *ch1 = &slot->changed[vy.i1 * w];
		for (int i = 0; i < dst.width(); i++, out += bpp) {
			const Tap &vx = tx[i];
			if (vx.t == 0 && vy.t == 0) {
				// Inside one HUD pixel.
				if (ch0[vx.i0])
					writePixel(out, bpp, readPixel(row0 + vx.i0 * bpp, bpp));
				continue;
			}
			if (!(ch0[vx.i0] || ch0[vx.i1] || ch1[vx.i0] || ch1[vx.i1]))
				continue;
			// Where two (or four) HUD pixels meet: blend them.
			const int wx1 = vx.t, wx0 = 256 - wx1, wy1 = vy.t, wy0 = 256 - wy1;
			const int wt[4] = { wx0 * wy0, wx1 * wy0, wx0 * wy1, wx1 * wy1 };
			const byte *px[4] = { row0 + vx.i0 * bpp, row0 + vx.i1 * bpp, row1 + vx.i0 * bpp, row1 + vx.i1 * bpp };
			uint32 r = 0, g = 0, b = 0;
			for (int k = 0; k < 4; k++) {
				if (!wt[k])
					continue;
				uint8 pr, pg, pb;
				fmt.colorToRGB(readPixel(px[k], bpp), pr, pg, pb);
				r += pr * wt[k];
				g += pg * wt[k];
				b += pb * wt[k];
			}
			writePixel(out, bpp, fmt.RGBToColor((r + 32768) >> 16, (g + 32768) >> 16, (b + 32768) >> 16));
		}
	}
}
#endif

void Gump::PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) {
	if (_shape)
		surf->Paint(_shape, _frameNum, 0, 0);
}

void Gump::PaintChildren(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	for (auto *g : _children) {
		// Paint if not closing
		if (!(g->_flags & FLAG_CLOSING))
			g->Paint(surf, lerp_factor, scaled);
	}
}

void Gump::PaintCompositing(RenderSurface *surf, int32 lerp_factor,
							int32 sx, int32 sy) {
	// Don't paint if hidden
	if (IsHidden()) return;

	// Get old Origin
	int32 ox = 0, oy = 0;
	surf->GetOrigin(ox, oy);

	// FIXME - Big accuracy problems here with the origin and clipping rect

	// Set the new Origin
	surf->SetOrigin(0, 0);

	// Get Old Clipping Rect
	Common::Rect32 old_rect = surf->getClippingRect();

	// Set new clipping rect
	Common::Rect32 new_rect(_dims);
	GumpRectToScreenSpace(new_rect, ROUND_OUTSIDE);
	new_rect.clip(old_rect);
	surf->setClippingRect(new_rect);

	// Iterate all children
	auto it = _children.reverse_begin();
	const auto end = _children.end();

	while (it != end) {
		Gump *g = *it;
		// Paint if not closing
		if (!g->IsClosing())
			g->PaintCompositing(surf, lerp_factor, sx, sy);

		--it;
	}

	// Paint This
	PaintComposited(surf, lerp_factor, sx, sy);

	// Reset The Clipping Rect
	surf->setClippingRect(old_rect);

	// Reset The Origin
	surf->SetOrigin(ox, oy);
}

void Gump::PaintComposited(RenderSurface * /*surf*/, int32 /*lerp_factor*/, int32 /*scalex*/, int32 /*scaley*/) {
}

Gump *Gump::FindGump(int mx, int my) {
	int32 gx = mx, gy = my;
	ParentToGump(gx, gy);
	Gump *gump = nullptr;

	// Iterate all children
	auto it = _children.reverse_begin();
	const auto end = _children.end();

	while (it != end && !gump) {
		Gump *g = *it;
		gump = g->FindGump(gx, gy);
		--it;
	}

	// it's over a child
	if (gump)
		return gump;

	// it's over this gump
	if (PointOnGump(mx, my))
		return this;

	return nullptr;
}

void Gump::setRelativePosition(Gump::Position pos, int xoffset, int yoffset) {
	if (_parent) {
		Common::Rect32 rect = _parent->getDims();
#ifdef TEMPLAR
		// A scaled HUD gump lays out in HUD pixels.
		if (templarHudScaled())
			rect = Common::Rect32(0, 0, rect.width() * templarDen() / templarNum(),
			                      rect.height() * templarDen() / templarNum());
#endif

		switch (pos) {
		case CENTER:
			Move(rect.width() / 2 - _dims.width() / 2 + xoffset,
			     rect.height() / 2 - _dims.height() / 2 + yoffset);
			break;
		case TOP_LEFT:
			Move(xoffset, yoffset);
			break;
		case TOP_RIGHT:
			Move(rect.width() - _dims.width() + xoffset, yoffset);
			break;
		case BOTTOM_LEFT:
			Move(xoffset, rect.height() - _dims.height() + yoffset);
			break;
		case BOTTOM_RIGHT:
			Move(rect.width() - _dims.width() + xoffset, rect.height() - _dims.height() + yoffset);
			break;
		case TOP_CENTER:
			Move(rect.width() / 2 - _dims.width() / 2 + xoffset, yoffset);
			break;
		case BOTTOM_CENTER:
			Move(rect.width() / 2 - _dims.width() / 2 + xoffset, rect.height() - _dims.height() + yoffset);
			break;
		case LEFT_CENTER:
			Move(xoffset, rect.height() / 2 - _dims.height() / 2 + yoffset);
			break;
		case RIGHT_CENTER:
			Move(rect.width() - _dims.width() + xoffset, rect.height() / 2 - _dims.height() / 2 + yoffset);
			break;
		default:
			break;
		}
	}
}

bool Gump::PointOnGump(int mx, int my) {
	int32 gx = mx, gy = my;
	ParentToGump(gx, gy);

	// First check again rectangle
	if (!_dims.contains(gx, gy)) {
		return false;
	}

	if (!_shape) {
		// no shape? Then if it's in the rectangle it's on the gump.
		return true;
	}

	const ShapeFrame *sf = _shape->getFrame(_frameNum);
	assert(sf);
	if (sf->hasPoint(gx, gy)) {
		return true;
	}

	// reverse-iterate children
	for (auto it = _children.reverse_begin(); it != _children.end(); --it) {
		Gump *g = *it;

		// It's got the point
		if (g->PointOnGump(gx, gy)) return true;
	}

	return false;
}

// Convert a screen space point to a gump point
void Gump::ScreenSpaceToGump(int32 &sx, int32 &sy, PointRoundDir r) {
	// This is a recursive operation. We get each
	// parent to convert the point into their local
	// coords.
	if (_parent) _parent->ScreenSpaceToGump(sx, sy, r);

	ParentToGump(sx, sy, r);
}

// Convert a gump point to a screen space point
void Gump::GumpToScreenSpace(int32 &gx, int32 &gy, PointRoundDir r) {
	// This is a recursive operation. We get each
	// gump to convert the point to their parent

	GumpToParent(gx, gy, r);

	if (_parent) _parent->GumpToScreenSpace(gx, gy, r);
}

// Convert a parent relative point to a gump point
void Gump::ParentToGump(int32 &px, int32 &py, PointRoundDir) {
#ifdef TEMPLAR
	if (templarHudScaled()) {
		px = templarFloorDiv((int64)px * templarDen(), templarNum());
		py = templarFloorDiv((int64)py * templarDen(), templarNum());
	}
#endif
	px -= _x;
	px += _dims.left;
	py -= _y;
	py += _dims.top;
}

// Convert a gump point to parent relative point
void Gump::GumpToParent(int32 &gx, int32 &gy, PointRoundDir) {
	gx -= _dims.left;
	gx += _x;
	gy -= _dims.top;
	gy += _y;
#ifdef TEMPLAR
	if (templarHudScaled()) {
		gx = templarFloorDiv((int64)gx * templarNum(), templarDen());
		gy = templarFloorDiv((int64)gy * templarNum(), templarDen());
	}
#endif
}

// Transform a rectangle to screenspace from gumpspace
void Gump::GumpRectToScreenSpace(Common::Rect32 &gr, RectRoundDir r) {
	PointRoundDir tl = (r == ROUND_INSIDE ? ROUND_BOTTOMRIGHT : ROUND_TOPLEFT);
	PointRoundDir br = (r == ROUND_OUTSIDE ? ROUND_BOTTOMRIGHT : ROUND_TOPLEFT);

	int32 x1 = gr.left, y1 = gr.top;
	int32 x2 = gr.right, y2 = gr.bottom;
	GumpToScreenSpace(x1, y1, tl);
	GumpToScreenSpace(x2, y2, br);
	gr.moveTo(x1, y1);
	if (gr.width() != 0)
		gr.setWidth(x2 - x1);
	if (gr.height() != 0)
		gr.setHeight(y2 - y1);
}

// Transform a rectangle to gumpspace from screenspace
void Gump::ScreenSpaceToGumpRect(Common::Rect32 &sr, RectRoundDir r) {
	PointRoundDir tl = (r == ROUND_INSIDE ? ROUND_BOTTOMRIGHT : ROUND_TOPLEFT);
	PointRoundDir br = (r == ROUND_OUTSIDE ? ROUND_BOTTOMRIGHT : ROUND_TOPLEFT);

	int32 x1 = sr.left, y1 = sr.top;
	int32 x2 = sr.right, y2 = sr.bottom;
	ScreenSpaceToGump(x1, y1, tl);
	ScreenSpaceToGump(x2, y2, br);
	sr.moveTo(x1, y1);
	if (sr.width() != 0)
		sr.setWidth(x2 - x1);
	if (sr.height() != 0)
		sr.setHeight(y2 - y1);
}

uint16 Gump::TraceObjId(int32 mx, int32 my) {
	// Convert to local coords
	int32 gx = mx, gy = my;
	ParentToGump(gx, gy);

	uint16 objId_ = 0;

	// reverse-iterate children
	for (auto it = _children.reverse_begin(); it != _children.end(); --it) {
		Gump *g = *it;

		// Not if closing or hidden
		if (g->_flags & FLAG_CLOSING || g->IsHidden())
			continue;

		// It's got the point
		if (g->PointOnGump(gx, gy)) objId_ = g->TraceObjId(gx, gy);

		if (objId_ && objId_ != 65535) break;
	}

//	if (!objId_ || objId_ == 65535)
//		if (PointOnGump(mx,my))
//			objId_ = getObjId();

	return objId_;
}

bool Gump::GetLocationOfItem(uint16 itemid, int32 &gx, int32 &gy,
							 int32 lerp_factor) {
	gx = 0;
	gy = 0;
	return false;
}

// Find a child gump that matches the matching function
Gump *Gump::FindGump(const FindGumpPredicate predicate, bool recursive) {
	if (predicate(this))
		return this;

	for (auto *g : _children) {
		// Not if closing
		if (g->_flags & FLAG_CLOSING)
			continue;

		if (predicate(g))
			return g;
	}

	if (!recursive)
		return nullptr;

	// Recursive Iterate all children
	for (auto *g : _children) {
		// Not if closing
		if (g->_flags & FLAG_CLOSING)
			continue;

		Gump *match = g->FindGump(predicate, recursive);

		if (match)
			return match;
	}

	return nullptr;
}

// Makes this gump the focus
void Gump::MakeFocus() {
	// By default we WON'T do anything
	if (_parent) {
		if (_parent->_focusChild) _parent->_focusChild->OnFocus(false);
		_parent->_focusChild = this;
	}
	OnFocus(true);
}

void Gump::FindNewFocusChild() {
	if (_focusChild)
		_focusChild->OnFocus(false);
	_focusChild = nullptr;

	// Now add the gump to use as the new focus
	const auto it = _children.reverse_begin();

	if (it != _children.end()) {
		(*it)->MakeFocus();
	}
}


// Adds a child to the list
void Gump::AddChild(Gump *gump, bool take_focus) {
	if (!gump) return;

	// Remove it if required
	Gump *old_parent = gump->GetParent();
	if (old_parent) old_parent->RemoveChild(gump);

	// Now add the gump in the correct spot
	auto it = _children.begin();
	const auto end = _children.end();

	for (; it != end; ++it) {
		Gump *other = *it;

		// Why don't we check for FLAG_CLOSING here?
		// Because we want to make sure that the sort order is always valid

		// If we are same layer as focus and we won't take it, we will not be
		// placed in front of it
		if (!take_focus && other == _focusChild && other->_layer == gump->_layer)
			break;

		// Lower layers get placed before higher layers
		if (other->_layer > gump->_layer) break;
	}

	// Now add it
	_children.insert(it, gump);
	gump->_parent = this;

	// Make the gump the focus if needed
	if (take_focus || !_focusChild) {
		if (_focusChild) _focusChild->OnFocus(false);
		gump->OnFocus(true);
		_focusChild = gump;
	}
}

// Remove a gump from the list
void Gump::RemoveChild(Gump *gump) {
	if (!gump) return;

	// Remove it
	_children.remove(gump);
	gump->_parent = nullptr;

	// Remove focus, the give upper most gump the focus
	if (gump == _focusChild) {
		FindNewFocusChild();
	}
}

void Gump::MoveChildToFront(Gump *gump) {
	if (!gump) return;

	_children.remove(gump);

	auto it = _children.begin();
	const auto end = _children.end();
	for (; it != end; ++it) {
		Gump *other = *it;

		// Lower layers get placed before higher layers
		if (other->_layer > gump->_layer) break;
	}

	_children.insert(it, gump);
}


Gump *Gump::GetRootGump() {
	if (!_parent) return this;
	return _parent->GetRootGump();
}


bool Gump::onDragStart(int32 mx, int32 my) {
	if (IsDraggable() && _parent) {
		ParentToGump(mx, my);
		Mouse::get_instance()->setDraggingOffset(mx, my);
		_parent->MoveChildToFront(this);
		return true;
	}
	return false;
}

void Gump::onDragStop(int32 mx, int32 my) {
}

void Gump::onDrag(int32 mx, int32 my) {
	int32 dx, dy;
	Mouse::get_instance()->getDraggingOffset(dx, dy);
	Move(mx - dx, my - dy);
}

//
// Input handling
//

Gump *Gump::onMouseDown(int button, int32 mx, int32 my) {
	// Convert to local coords
	ParentToGump(mx, my);

	Gump *handled = nullptr;

	// Iterate children backwards
	for (auto it = _children.reverse_begin(); it != _children.end(); --it) {
		Gump *g = *it;

		// Not if closing or hidden
		if (g->_flags & FLAG_CLOSING || g->IsHidden())
			continue;

		// It's got the point
		if (g->PointOnGump(mx, my)) handled = g->onMouseDown(button, mx, my);

		if (handled) break;
	}

	return handled;
}

Gump *Gump::onMouseMotion(int32 mx, int32 my) {
	// Convert to local coords
	ParentToGump(mx, my);

	Gump *handled = nullptr;

	// Iterate children backwards
	for (auto it = _children.reverse_begin(); it != _children.end(); --it) {
		Gump *g = *it;

		// Not if closing or hidden
		if (g->_flags & FLAG_CLOSING || g->IsHidden())
			continue;

		// It's got the point
		if (g->PointOnGump(mx, my)) handled = g->onMouseMotion(mx, my);

		if (handled) break;
	}

	// All gumps need to handle mouse motion
	if (!handled) handled = this;

	return handled;
}

//
// KeyInput
//
bool Gump::OnKeyDown(int key, int mod) {
	bool handled = false;
	if (_focusChild) handled = _focusChild->OnKeyDown(key, mod);
	return handled;
}

bool Gump::OnKeyUp(int key) {
	bool handled = false;
	if (_focusChild) handled = _focusChild->OnKeyUp(key);
	return handled;
}

bool Gump::OnTextInput(int unicode) {
	bool handled = false;
	if (_focusChild) handled = _focusChild->OnTextInput(unicode);
	return handled;
}

bool Gump::mustSave(bool toplevel) const {
	// DONT_SAVE flag
	if (_flags & FLAG_DONT_SAVE)
		return false;

	// don't save when ready for deletion
	if (_flags & FLAG_CLOSE_AND_DEL)
		return false;

	if (toplevel) {
		// don't save gumps with parents, unless parent is a core gump
		if (_parent && !(_parent->_flags & FLAG_CORE_GUMP))
			return false;
	}

	return true;
}

void Gump::saveData(Common::WriteStream *ws) {
	Object::saveData(ws);

	ws->writeUint16LE(_owner);
	ws->writeUint32LE(static_cast<uint32>(_x));
	ws->writeUint32LE(static_cast<uint32>(_y));
	ws->writeUint32LE(static_cast<uint32>(_dims.left));
	ws->writeUint32LE(static_cast<uint32>(_dims.top));
	ws->writeUint32LE(static_cast<uint32>(_dims.width()));
	ws->writeUint32LE(static_cast<uint32>(_dims.height()));
	ws->writeUint32LE(_flags);
	ws->writeUint32LE(static_cast<uint32>(_layer));
	ws->writeUint32LE(static_cast<uint32>(_index));

	uint16 flex = 0;
	uint32 shapenum = 0;
	if (_shape) {
		_shape->getShapeId(flex, shapenum);
	}
	ws->writeUint16LE(flex);
	ws->writeUint32LE(shapenum);

	ws->writeUint32LE(_frameNum);
	if (_focusChild)
		ws->writeUint16LE(_focusChild->getObjId());
	else
		ws->writeUint16LE(0);
	ws->writeUint16LE(_notifier);
	ws->writeUint32LE(_processResult);

	unsigned int childcount = 0;
	for (auto *g : _children) {
		if (!g->mustSave(false))
			continue;
		childcount++;
	}

	// write children:
	ws->writeUint32LE(childcount);
	for (auto *g : _children) {
		if (!g->mustSave(false))
			continue;

		ObjectManager::get_instance()->saveObject(ws, g);
	}
}

bool Gump::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Object::loadData(rs, version)) return false;

	_owner = rs->readUint16LE();
	_x = static_cast<int32>(rs->readUint32LE());
	_y = static_cast<int32>(rs->readUint32LE());

	int dx = static_cast<int32>(rs->readUint32LE());
	int dy = static_cast<int32>(rs->readUint32LE());
	int dw = static_cast<int32>(rs->readUint32LE());
	int dh = static_cast<int32>(rs->readUint32LE());
	_dims.moveTo(dx, dy);
	_dims.setWidth(dw);
	_dims.setHeight(dh);

	_flags = rs->readUint32LE();
	_layer = static_cast<int32>(rs->readUint32LE());
	_index = static_cast<int32>(rs->readUint32LE());

	_shape = nullptr;
	ShapeArchive *flex = GameData::get_instance()->getShapeFlex(rs->readUint16LE());
	uint32 shapenum = rs->readUint32LE();
	if (flex) {
		_shape = flex->getShape(shapenum);
		if (shapenum > 0 && !_shape) {
			warning("Gump shape %d is not valid. Corrupt save?", shapenum);
			return false;
		}
	}

	_frameNum = rs->readUint32LE();
	uint16 focusid = rs->readUint16LE();
	_focusChild = nullptr;
	_notifier = rs->readUint16LE();
	_processResult = rs->readUint32LE();

	// read children
	uint32 childcount = rs->readUint32LE();

	if (childcount > 65535) {
		warning("Improbable gump child count %d.  Corrupt save?", childcount);
		return false;
	}
	for (unsigned int i = 0; i < childcount; ++i) {
		Object *obj = ObjectManager::get_instance()->loadObject(rs, version);
		Gump *child = dynamic_cast<Gump *>(obj);
		if (!child) return false;

		AddChild(child, false);

		if (child->getObjId() == focusid)
			_focusChild = child;

	}

	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
