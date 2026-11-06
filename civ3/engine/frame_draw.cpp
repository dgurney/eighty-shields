// A frame of sprites drawn around a rectangle (docs/re/engine-drawing.md,
// "Frames"): the windows', buttons' and list boxes' borders.

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"
#include "civ3/view.h"

CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_tile_sprite);
CIV3_HAND_WRITTEN(surface_tile_masked);
CIV3_HAND_WRITTEN(surface_tile);

namespace {

// Its parts: the four corners' sprites, the four edges' (each tiled along
// its side), and a pattern surface tiled over the whole of it, with the
// argument its masked tiling takes. Any may be null.
struct FrameLayout {
	uint32_t top_left, top_right, bottom_left, bottom_right;  // 0x00
	uint32_t top, bottom, left, right;                        // 0x10
	uint32_t pattern;                                         // 0x20, a Surface
	uint32_t pattern_mask;                                    // 0x24
};
static_assert(offsetof(FrameLayout, top) == 0x10);
static_assert(offsetof(FrameLayout, pattern) == 0x20);
static_assert(sizeof(FrameLayout) == 0x28);
struct Frame : civ3::View<Frame, FrameLayout> {
	using View::View;
	CIV3_FIELDS(top_left, top_right, bottom_left, bottom_right, top, bottom, left, right, pattern, pattern_mask)
};

int32_t width(const rc::Cpu& c, uint32_t sprite) { return civ3::Sprite(c, sprite).width(); }
int32_t height(const rc::Cpu& c, uint32_t sprite) { return civ3::Sprite(c, sprite).height(); }

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

// draw_sprite_frame(rect, frame): the corners drawn at the rectangle's corners, the
// edges tiled between them, and the pattern over the inside; each part's
// area also tiled from the pattern, masked, where the frame has one.
CIV3_THISCALL(surface_draw_sprite_frame, 2) {
	const uint32_t surface = c.ecx;
	const civ3::Clip rect(c, A(0));
	const Frame frame(c, A(1));
	if (!rect.addr || !frame.addr) return c.eax;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
	const int32_t left = rect.left(), top = rect.top(), right = rect.right(), bottom = rect.bottom();
	const auto masked = [&](int32_t x, int32_t y, int32_t w, int32_t h) {
		if (const uint32_t pattern = frame.pattern())
			civ3::call_method(c, civ3_surface_tile_masked, surface,
			                  {pattern, u(x), u(y), u(x), u(y), u(w), u(h), frame.pattern_mask()});
	};
	const auto corner = [&](uint32_t sprite, int32_t x, int32_t y) {
		if (!sprite) return;
		civ3::call_method(c, civ3_sprite_draw, sprite, {surface, u(x), u(y), 0});
		masked(x, y, width(c, sprite), height(c, sprite));
	};
	const auto edge = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::call_method(c, civ3_surface_tile_sprite, surface, {sprite, 0, 0, u(x), u(y), u(w), u(h)});
		masked(x, y, w, h);
	};
	corner(frame.top_left(), left, top);
	if (const uint32_t s = frame.top_right()) corner(s, right - width(c, s), top);
	if (const uint32_t s = frame.bottom_left()) corner(s, left, bottom - height(c, s));
	if (const uint32_t s = frame.bottom_right()) corner(s, right - width(c, s), bottom - height(c, s));
	if (const uint32_t s = frame.top()) {
		int32_t x = left, w = right - left;
		if (frame.top_left()) x += width(c, frame.top_left()), w -= width(c, frame.top_left());
		if (frame.top_right()) w -= width(c, frame.top_right());
		edge(s, x, top, w, height(c, s));
	}
	if (const uint32_t s = frame.bottom()) {
		const int32_t h = height(c, s);
		int32_t x = left, w = right - left;
		if (frame.bottom_left()) w -= width(c, frame.bottom_left()), x += width(c, frame.bottom_left());
		if (frame.bottom_right()) w -= width(c, frame.bottom_right());
		edge(s, x, bottom - h, w, h);
	}
	if (const uint32_t s = frame.left()) {
		int32_t y = top, h = bottom - top;
		if (frame.top_left()) y += height(c, frame.top_left()), h -= height(c, frame.top_left());
		if (frame.bottom_left()) h -= height(c, frame.bottom_left());
		edge(s, left, y, width(c, s), h);
	}
	if (const uint32_t s = frame.right()) {
		const int32_t w = width(c, s);
		int32_t y = top, h = bottom - top;
		if (frame.top_right()) y += height(c, frame.top_right()), h -= height(c, frame.top_right());
		if (frame.bottom_right()) h -= height(c, frame.bottom_right());
		edge(s, right - w, y, w, h);
	}
	const uint32_t pattern = frame.pattern();
	if (!pattern) return pattern;
	int32_t x = left, y = top, w = right - left, h = bottom - top;
	if (frame.left()) x += width(c, frame.left()), w -= width(c, frame.left());
	if (frame.top()) y += height(c, frame.top()), h -= height(c, frame.top());
	if (frame.right()) w -= width(c, frame.right());
	if (frame.bottom()) h -= height(c, frame.bottom());
	return civ3::call_method(c, civ3_surface_tile, surface, {pattern, u(x), u(y), u(x), u(y), u(w), u(h)});
}
