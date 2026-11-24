// A frame of sprites drawn around a rectangle: the windows', buttons' and
// list boxes' borders.

#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/guest/override.h"

namespace {
uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

// draw_sprite_frame(rect, frame): the corners drawn at the rectangle's corners, the
// edges tiled between them, and the pattern over the inside; each part's
// area also tiled from the pattern, masked, where the frame has one.
uint32_t civ3::engine::surface_draw_sprite_frame(rc::Cpu& c, Surface surface, Clip rect, SurfaceFrame frame) {
	if (!rect || !frame) return previous_result(c);
	if (const JglObject jgl = *jgl_object_ptr(c); jgl) jgl.set_sprite_scale(c, 1, 1, 1);
	const int32_t left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	const auto masked = [&](int32_t x, int32_t y, int32_t w, int32_t h) {
		if (const Surface pattern = *frame.background(); pattern)
			civ3::direct<surface_tile_masked>(c, surface.addr, pattern.addr,
			                                  u(x), u(y), u(x), u(y), u(w), u(h), frame.key());
	};
	const auto corner = [&](Sprite sprite, int32_t x, int32_t y) {
		if (!sprite) return;
		civ3::direct<sprite_draw>(c, sprite, surface, u(x), u(y), Palette(c, 0));
		masked(x, y, sprite.width(), sprite.height());
	};
	const auto edge = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct<surface_tile_sprite>(c, surface.addr, sprite.addr, 0, 0, u(x), u(y), u(w), u(h));
		masked(x, y, w, h);
	};
	corner(*frame.corners()[0], left, top);
	if (const Sprite s = *frame.corners()[1]; s) corner(s, right - s.width(), top);
	if (const Sprite s = *frame.corners()[2]; s) corner(s, left, bottom - s.height());
	if (const Sprite s = *frame.corners()[3]; s) corner(s, right - s.width(), bottom - s.height());
	if (const Sprite s = *frame.horizontal()[0]; s) {
		int32_t x = left, w = right - left;
		if (frame.corners()[0]) x += frame.corners()[0]->width(), w -= frame.corners()[0]->width();
		if (frame.corners()[1]) w -= frame.corners()[1]->width();
		edge(s, x, top, w, s.height());
	}
	if (const Sprite s = *frame.horizontal()[1]; s) {
		const int32_t h = s.height();
		int32_t x = left, w = right - left;
		if (frame.corners()[2]) w -= frame.corners()[2]->width(), x += frame.corners()[2]->width();
		if (frame.corners()[3]) w -= frame.corners()[3]->width();
		edge(s, x, bottom - h, w, h);
	}
	if (const Sprite s = *frame.vertical()[0]; s) {
		int32_t y = top, h = bottom - top;
		if (frame.corners()[0]) y += frame.corners()[0]->height(), h -= frame.corners()[0]->height();
		if (frame.corners()[2]) h -= frame.corners()[2]->height();
		edge(s, left, y, s.width(), h);
	}
	if (const Sprite s = *frame.vertical()[1]; s) {
		const int32_t w = s.width();
		int32_t y = top, h = bottom - top;
		if (frame.corners()[1]) y += frame.corners()[1]->height(), h -= frame.corners()[1]->height();
		if (frame.corners()[3]) h -= frame.corners()[3]->height();
		edge(s, right - w, y, w, h);
	}
	const Surface pattern = *frame.background();
	if (!pattern) return 0;
	int32_t x = left, y = top, w = right - left, h = bottom - top;
	if (frame.vertical()[0]) x += frame.vertical()[0]->width(), w -= frame.vertical()[0]->width();
	if (frame.horizontal()[0]) y += frame.horizontal()[0]->height(), h -= frame.horizontal()[0]->height();
	if (frame.vertical()[1]) w -= frame.vertical()[1]->width();
	if (frame.horizontal()[1]) h -= frame.horizontal()[1]->height();
	return civ3::direct<surface_tile>(c, surface.addr, pattern.addr, u(x), u(y), u(x), u(y), u(w), u(h));
}
CIV3_ADAPTER(surface_draw_sprite_frame, civ3::engine::surface_draw_sprite_frame);
