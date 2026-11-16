// jgl.dll's surfaces' own code (jgl/include/jgl/surface.h): the accessors of
// their vtable (0x10068238) and their software drawing, the slots and the
// kernels of each pixel size that the slots pick. The originals call the
// surface's own slots through its vtable, as these do, and a slot that jumps
// to another (`jmp [eax+slot]`) calls it.
//
// A colour is a 16-bit pixel or, where it is 0 or more, a palette index
// (to_pixel). The 16-bit kernels write the low 16 bits of what they convert,
// and the 8-bit ones the low byte of what they are given.
//
// Two kernels keep a row skip in a static of jgl's .data that nothing reads
// after them: the 16-bit fill's at 0x10070d5c, which nothing reads at all,
// and the 8-bit fill's at 0x10070d64, which only its own loop reads after
// its own write (`recomp scratch game_gog/Conquests/jgl.dll 10070d5c
// 10070d68`). These keep them as C++ locals, or drop the unread one, and
// civ3/state/shadow_known.cpp has them as the shadow check's known
// differences. Their exception registrations (slots 0x84 and 0x8c), whose
// handlers only unwind, are left out.

#include "jgl/blit.h"
#include "jgl/override.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"
#include "civ3/native.h"

#include <initializer_list>
#include <utility>

JGL_HAND_WRITTEN(sprite_object_construct);
JGL_HAND_WRITTEN(sprite_object_destruct);
JGL_RECOMPILED(jgl_surface_line_8);
JGL_RECOMPILED(sprite_blit_shadowed);

namespace jgl::surface {

// The accessors.
uint32_t pixel(rc::Cpu& c, Surface s, int32_t x, int32_t y);
uint32_t lock(rc::Cpu& c, Surface s);
int32_t unlock(rc::Cpu& c, Surface s, int32_t count);
uint32_t pixel_sized(rc::Cpu& c, Surface s, int32_t x, int32_t y);
uint32_t lock_sized(rc::Cpu& c, Surface s);
uint32_t set_clear_colour(rc::Cpu& c, Surface s, uint32_t colour);
uint32_t clear_colour(rc::Cpu& c, Surface s);
uint32_t reset_clip(rc::Cpu& c, Surface s);
Rect get_clip(rc::Cpu& c, Surface s, Rect out);
Rect clip(rc::Cpu& c, Surface s);
Rect get_bounds(rc::Cpu& c, Surface s, Rect out);
Rect bounds(rc::Cpu& c, Surface s);
int32_t width(rc::Cpu& c, Surface s);
int32_t height(rc::Cpu& c, Surface s);
int32_t pitch(rc::Cpu& c, Surface s);
SurfaceFormat format(rc::Cpu& c, Surface s);
uint32_t palette(rc::Cpu& c, Surface s);

// The drawing slots and their kernels.
uint32_t fill(rc::Cpu& c, Surface s, Rect rect, int32_t colour);
uint32_t fill_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour);
uint32_t fill_all_16(rc::Cpu& c, Surface s, int32_t colour);
uint32_t fill_row_16(rc::Cpu& c, civ3::gaddr<void> to, uint32_t colour, int32_t count);
uint32_t fill_8(rc::Cpu& c, Surface s, Rect rect, int32_t colour);
uint32_t fill_all_8(rc::Cpu& c, Surface s, int32_t colour);
uint32_t line(rc::Cpu& c, Surface s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour, uint32_t unused);
uint32_t line_16(rc::Cpu& c, Surface s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour);
uint32_t hline_16(rc::Cpu& c, Surface s, int32_t x0, int32_t x1, int32_t y, int32_t colour);
uint32_t vline_16(rc::Cpu& c, Surface s, int32_t x, int32_t y0, int32_t y1, int32_t colour);
uint32_t tint(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent);
uint32_t tint_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent);
uint32_t stipple(rc::Cpu& c, Surface s, Rect rect, int32_t colour);
uint32_t stipple_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour);
uint32_t stipple_8(rc::Cpu& c, Surface s, Rect rect, int32_t colour);
uint32_t stipple_tint(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent);
uint32_t stipple_tint_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent);
uint32_t shade(rc::Cpu& c, Surface s, Rect rect, Surface from, int32_t level, civ3::gaddr<const uint16_t> table);
uint32_t shade_16(rc::Cpu& c, Surface s, Rect rect, Surface from, int32_t level,
                  civ3::gaddr<const uint16_t> table);
uint32_t replace(rc::Cpu& c, Surface s, Rect rect, uint32_t from, uint32_t to);
uint32_t replace_16(rc::Cpu& c, Surface s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from,
                    uint32_t to);
uint32_t replace_8(rc::Cpu& c, Surface s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from,
                   uint32_t to);
uint32_t remap(rc::Cpu& c, Surface s, Rect rect, civ3::gaddr<const uint8_t> table);
uint32_t remap_8(rc::Cpu& c, Surface s, int32_t left, int32_t top, int32_t right, int32_t bottom,
                 civ3::gaddr<const uint8_t> table);
uint32_t draw(rc::Cpu& c, Surface s, Surface onto, int32_t x, int32_t y);
uint32_t draw_shadowed(rc::Cpu& c, Surface s, Surface onto, int32_t x, int32_t y,
                       civ3::gaddr<const uint16_t> table);

} // namespace jgl::surface

JGL_NATIVE(thiscall, jgl::surface::pixel, jgl_surface_pixel);
JGL_NATIVE(thiscall, jgl::surface::lock, jgl_surface_lock);
JGL_NATIVE(thiscall, jgl::surface::unlock, jgl_surface_unlock);
JGL_NATIVE(thiscall, jgl::surface::pixel_sized, jgl_surface_pixel_sized);
JGL_NATIVE(thiscall, jgl::surface::lock_sized, jgl_surface_lock_sized);
JGL_NATIVE(thiscall, jgl::surface::set_clear_colour, jgl_surface_set_clear_colour);
JGL_NATIVE(thiscall, jgl::surface::clear_colour, jgl_surface_clear_colour);
JGL_NATIVE(thiscall, jgl::surface::reset_clip, jgl_surface_reset_clip);
JGL_NATIVE(thiscall, jgl::surface::get_clip, jgl_surface_get_clip);
JGL_NATIVE(thiscall, jgl::surface::clip, jgl_surface_clip);
JGL_NATIVE(thiscall, jgl::surface::get_bounds, jgl_surface_get_bounds);
JGL_NATIVE(thiscall, jgl::surface::bounds, jgl_surface_bounds);
JGL_NATIVE(thiscall, jgl::surface::width, jgl_surface_width);
JGL_NATIVE(thiscall, jgl::surface::height, jgl_surface_height);
JGL_NATIVE(thiscall, jgl::surface::pitch, jgl_surface_pitch);
JGL_NATIVE(thiscall, jgl::surface::format, jgl_surface_format);
JGL_NATIVE(thiscall, jgl::surface::palette, jgl_surface_palette);
JGL_NATIVE(thiscall, jgl::surface::fill, jgl_surface_fill);
JGL_NATIVE(thiscall, jgl::surface::fill_16, jgl_surface_fill_16);
JGL_NATIVE(thiscall, jgl::surface::fill_all_16, jgl_surface_fill_all_16);
JGL_NATIVE(cdecl, jgl::surface::fill_row_16, jgl_surface_fill_row_16);
JGL_NATIVE(thiscall, jgl::surface::fill_8, jgl_surface_fill_8);
JGL_NATIVE(thiscall, jgl::surface::fill_all_8, jgl_surface_fill_all_8);
JGL_NATIVE(thiscall, jgl::surface::line, jgl_surface_line);
JGL_NATIVE(thiscall, jgl::surface::line_16, jgl_surface_line_16);
JGL_NATIVE(thiscall, jgl::surface::hline_16, jgl_surface_hline_16);
JGL_NATIVE(thiscall, jgl::surface::vline_16, jgl_surface_vline_16);
JGL_NATIVE(thiscall, jgl::surface::tint, jgl_surface_tint);
JGL_NATIVE(thiscall, jgl::surface::tint_16, jgl_surface_tint_16);
JGL_NATIVE(thiscall, jgl::surface::stipple, jgl_surface_stipple);
JGL_NATIVE(thiscall, jgl::surface::stipple_16, jgl_surface_stipple_16);
JGL_NATIVE(thiscall, jgl::surface::stipple_8, jgl_surface_stipple_8);
JGL_NATIVE(thiscall, jgl::surface::stipple_tint, jgl_surface_stipple_tint);
JGL_NATIVE(thiscall, jgl::surface::stipple_tint_16, jgl_surface_stipple_tint_16);
JGL_NATIVE(thiscall, jgl::surface::shade, jgl_surface_shade);
JGL_NATIVE(thiscall, jgl::surface::shade_16, jgl_surface_shade_16);
JGL_NATIVE(thiscall, jgl::surface::replace, jgl_surface_replace);
JGL_NATIVE(thiscall, jgl::surface::replace_16, jgl_surface_replace_16);
JGL_NATIVE(thiscall, jgl::surface::replace_8, jgl_surface_replace_8);
JGL_NATIVE(thiscall, jgl::surface::remap, jgl_surface_remap);
JGL_NATIVE(thiscall, jgl::surface::remap_8, jgl_surface_remap_8);
JGL_NATIVE(thiscall, jgl::surface::draw, jgl_surface_draw);
JGL_NATIVE(thiscall, jgl::surface::draw_shadowed, jgl_surface_draw_shadowed);

namespace jgl::surface {

namespace {

constexpr uint32_t no_pixels = 3;    // shade_16's: the rectangle outside the bounds
constexpr uint32_t not_locked = 7;   // the first pixel's address is null
constexpr uint32_t no_argument = 0x10;
constexpr uint32_t bad_bits = 0x17;  // neither 8 nor 16 bits, where a slot asks
constexpr uint32_t bad_format = 0x18; // neither RGB555 nor RGB565

// graphsy's slot (jgl::globals::graphsy) that the tint asks for each channel
// of each pixel: 1 where 16-bit pixels are RGB565.
constexpr uint32_t graphsy_is_rgb565 = 0xb4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
// The originals' wrapping arithmetic on signed values.
int32_t add(int32_t a, int32_t b) { return s32(u32(a) + u32(b)); }
int32_t sub(int32_t a, int32_t b) { return s32(u32(a) - u32(b)); }

uint32_t call(rc::Cpu& c, Surface s, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, s.addr, slot, args);
}
// The same from below a local at `depth` under the entry esp, whose address
// the original passes on.
uint32_t call_at(rc::Cpu& c, uint32_t depth, Surface s, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::virtual_at(c, depth, s.addr, slot, args);
}

// A copy of a RECT into the local at `to`.
void copy(Rect to, Rect from) {
	to.left() = from.left().get();
	to.top() = from.top().get();
	to.right() = from.right().get();
	to.bottom() = from.bottom().get();
}

// `colour`, where it is 0 or more, as the pixel of its low byte in the
// surface's palette, or the global holder's where the surface has none, in
// the surface's 16-bit format; with no palette it stays as it is. False
// where the format is neither RGB555 nor RGB565, which `format` then holds.
bool to_pixel(rc::Cpu& c, Surface s, int32_t& colour, int32_t& format) {
	if (colour < 0) return true;
	uint32_t palette = s.palette();
	if (!palette) {
		const uint32_t holder = rc::rd32(c.mem, globals::global_palette_holder);
		if (!holder) return true;
		palette = rc::rd32(c.mem, holder + 4);
		if (!palette) return true;
	}
	format = SurfaceFormat(c, call(c, s, surface_slot::format)).rgb565();
	if (format != 0 && format != 1) return false;
	const uint32_t table = civ3::call_virtual(c, palette, format ? palette_slot::rgb565 : palette_slot::rgb555);
	colour = rc::rd16(c.mem, table + 2 * (u32(colour) & 0xff));
	return true;
}

// `rep stos` of `n` elements of `v` from `to` on, in the direction the
// direction flag gives, as the originals that don't clear it first do;
// where they do (`pushf; cld ... popf`), forwards() clears it around the
// store and puts it back.
template <class T> uint32_t store(rc::Cpu& c, uint32_t to, uint32_t v, uint32_t n) {
	uint32_t esi = 0;
	rc::rep_stos<T>(c, c.mem, v, n, esi, to);
	return to;
}
template <class T> uint32_t forwards(rc::Cpu& c, uint32_t to, uint32_t v, uint32_t n) {
	const uint32_t df = c.df;
	c.df = 0;
	to = store<T>(c, to, v, n);
	c.df = df;
	return to;
}

} // namespace

// Slot 0x0c: the address of the pixel at (x, y), locking the pixels once
// more (slot 0x10), or null where x or y is past the bounds' width or height
// or there are no pixels. Neither is tested against 0, and a size other than
// 8, 16, 24 or 32 bits gives null with the lock taken.
uint32_t pixel(rc::Cpu& c, Surface s, int32_t x, int32_t y) {
	if (x >= s32(call(c, s, surface_slot::width))) return 0;
	if (y >= s32(call(c, s, surface_slot::height))) return 0;
	const uint32_t pixels = call(c, s, surface_slot::lock);
	if (!pixels) return 0;
	const uint32_t at = u32(s.pitch()) * u32(y) + u32(x);
	switch (s.bits()) {
	case 8: return pixels + at;
	case 16: return pixels + 2 * at;
	case 24: return pixels + 3 * at;
	case 32: return pixels + 4 * at;
	default: return 0;
	}
}

// Slot 0x10: its pixels, which it holds as locked, counting the lock where
// there are some.
uint32_t lock(rc::Cpu&, Surface s) {
	const uint32_t pixels = s.pixels().get();
	s.locked().set(pixels);
	if (pixels) s.locks() += 1;
	return pixels;
}

// Slot 0x24: `count` locks undone, and at none or fewer, the count and the
// locked pixels cleared. The count, as it went.
int32_t unlock(rc::Cpu&, Surface s, int32_t count) {
	const int32_t left = sub(s.locks(), count);
	s.locks() = left;
	if (left <= 0) {
		s.locked() = nullptr;
		s.locks() = 0;
	}
	return left;
}

// Slots 0x14 and 0x1c, for 8- and 16-bit pixels: slot 0x0c's.
uint32_t pixel_sized(rc::Cpu& c, Surface s, int32_t x, int32_t y) {
	return call(c, s, surface_slot::pixel, {u32(x), u32(y)});
}

// Slots 0x18 and 0x20: slot 0x10's.
uint32_t lock_sized(rc::Cpu& c, Surface s) { return call(c, s, surface_slot::lock); }

// Slots 0xbc and 0xc0: the colour that clears it.
uint32_t set_clear_colour(rc::Cpu&, Surface s, uint32_t colour) {
	s.clear_colour() = colour;
	return 0;
}
uint32_t clear_colour(rc::Cpu&, Surface s) { return s.clear_colour(); }

// Slot 0xc4: the clip its bounds, through slot 0x34.
uint32_t reset_clip(rc::Cpu& c, Surface s) { return call(c, s, surface_slot::set_clip, {s.bounds().addr}); }

// Slots 0xc8 to 0xe8: its clip and bounds, copied out or where they are, the
// bounds' width and height, its pitch, format and palette.
Rect get_clip(rc::Cpu&, Surface s, Rect out) {
	copy(out, s.clip());
	return out;
}
Rect clip(rc::Cpu&, Surface s) { return s.clip(); }
Rect get_bounds(rc::Cpu&, Surface s, Rect out) {
	copy(out, s.bounds());
	return out;
}
Rect bounds(rc::Cpu&, Surface s) { return s.bounds(); }
int32_t width(rc::Cpu&, Surface s) { return sub(s.bounds().right(), s.bounds().left()); }
int32_t height(rc::Cpu&, Surface s) { return sub(s.bounds().bottom(), s.bounds().top()); }
int32_t pitch(rc::Cpu&, Surface s) { return s.pitch(); }
SurfaceFormat format(rc::Cpu& c, Surface s) { return SurfaceFormat(c, s.addr + offsetof(SurfaceLayout, bits)); }
uint32_t palette(rc::Cpu&, Surface s) { return s.palette(); }

// Slot 0x44: `rect`, or where it is null the whole surface, filled with
// `colour`, by the pixel size; anything else is left.
uint32_t fill(rc::Cpu& c, Surface s, Rect rect, int32_t colour) {
	const int32_t bits = SurfaceFormat(c, call(c, s, surface_slot::format)).bits();
	if (bits == 8) civ3::direct<fill_8>(c, s, rect, colour);
	else if (bits == 16) civ3::direct<fill_16>(c, s, rect, colour);
	return 0;
}

// The 16-bit fill of `rect` within the clip, or of the whole surface where
// it is null.
uint32_t fill_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour) {
	if (!rect) {
		civ3::direct<fill_all_16>(c, s, colour);
		return 0;
	}
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return bad_format;
	// The rectangle, clipped, where the original's frame has it, for
	// IntersectRect.
	constexpr uint32_t depth = 0x10;
	const Rect r(c, c.esp - depth);
	copy(r, rect);
	const uint32_t pixel = u32(colour) & 0xffff;
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, r.addr, clip})) return 0;
	uint32_t to = call_at(c, depth, s, surface_slot::pixel16, {u32(r.left()), u32(r.top())});
	if (!to) return 0;
	const int32_t width = sub(r.right(), r.left());
	const uint32_t rows = u32(r.bottom()) - u32(r.top());
	// The original keeps the row skip this pitch gives in a static that
	// nothing reads.
	call_at(c, depth, s, surface_slot::pitch);
	for (uint32_t row = rows; row != 0; --row) {
		civ3::direct_at<fill_row_16>(c, depth, civ3::gaddr<void>(to), pixel, width);
		to += 2 * call_at(c, depth, s, surface_slot::pitch);
	}
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// The whole 16-bit surface filled: where the clip is the bounds, its rows'
// pixels as one run of the bounds' right times bottom; otherwise the clip
// through slot 0x44, with the colour converted already, which slot 0x44
// converts again where it is still 0 or more.
uint32_t fill_all_16(rc::Cpu& c, Surface s, int32_t colour) {
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return u32(format - 1);
	const uint32_t bounds = call(c, s, surface_slot::bounds);
	const uint32_t clip = call(c, s, surface_slot::clip);
	if (!civ3::call_import(c, imports::EqualRect, {clip, bounds}))
		return call(c, s, surface_slot::fill, {call(c, s, surface_slot::clip), u32(colour)});
	const uint32_t to = call(c, s, surface_slot::bits16);
	const uint32_t bottom = u32(Rect(c, call(c, s, surface_slot::bounds)).bottom());
	const uint32_t right = u32(Rect(c, call(c, s, surface_slot::bounds)).right());
	civ3::direct<fill_row_16>(c, civ3::gaddr<void>(to), u32(colour), s32(right * bottom));
	return call(c, s, surface_slot::unlock, {1});
}

// `count` 16-bit pixels of the low 16 bits of `colour` from `to` on: one
// where the count is odd, then the rest in pairs. What the original leaves
// in eax: the pair, or with no pairs to store, half the count.
uint32_t fill_row_16(rc::Cpu& c, civ3::gaddr<void> to, uint32_t colour, int32_t count) {
	const uint32_t pair = (colour & 0xffff) << 16 | (colour & 0xffff);
	uint32_t at = to.addr;
	if (count & 1) {
		rc::wr16(c.mem, at, static_cast<uint16_t>(colour));
		at += 2;
	}
	const int32_t pairs = count / 2;
	if (pairs <= 0) return u32(pairs);
	store<uint32_t>(c, at, pair, u32(pairs));
	return pair;
}

// The 8-bit fill of `rect` within the clip, or of the whole surface where it
// is null, with the low byte of `colour`.
uint32_t fill_8(rc::Cpu& c, Surface s, Rect rect, int32_t colour) {
	if (!rect) {
		civ3::direct<fill_all_8>(c, s, colour);
		return 0;
	}
	constexpr uint32_t depth = 0x20;
	const Rect r(c, c.esp - depth);
	copy(r, rect);
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, r.addr, clip})) return 0;
	uint32_t to = call_at(c, depth, s, surface_slot::pixel8, {u32(r.left()), u32(r.top())});
	if (!to) return 0;
	const uint32_t rows = u32(r.bottom()) - u32(r.top());
	const uint32_t width = u32(r.right()) - u32(r.left());
	const uint32_t skip = call_at(c, depth, s, surface_slot::pitch) - width;
	const uint32_t quad = (u32(colour) & 0xff) * 0x01010101u;
	// The intersection is not empty, so neither count is 0.
	for (uint32_t row = rows; row != 0; --row) {
		to = forwards<uint32_t>(c, to, quad, width >> 2);
		to = forwards<uint8_t>(c, to, quad, width & 3);
		to += skip;
	}
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// The whole 8-bit surface filled: where the clip is the bounds, the bounds'
// bottom times its right rounded up to dwords, from the pixels on; otherwise
// the clip through slot 0x44.
uint32_t fill_all_8(rc::Cpu& c, Surface s, int32_t colour) {
	const uint32_t bounds = call(c, s, surface_slot::bounds);
	const uint32_t clip = call(c, s, surface_slot::clip);
	if (!civ3::call_import(c, imports::EqualRect, {clip, bounds}))
		return call(c, s, surface_slot::fill, {call(c, s, surface_slot::clip), u32(colour)});
	const uint32_t to = call(c, s, surface_slot::bits8);
	const uint32_t bottom = u32(Rect(c, call(c, s, surface_slot::bounds)).bottom());
	const uint32_t right = u32(Rect(c, call(c, s, surface_slot::bounds)).right());
	const uint32_t quads = ((right >> 2) + ((right & 3) != 0 ? 1 : 0)) * bottom;
	forwards<uint32_t>(c, to, (u32(colour) & 0xff) * 0x01010101u, quads);
	return call(c, s, surface_slot::unlock, {1});
}

// Slot 0x64: a line from (x0, y0) to (x1, y1), both ends drawn, by the
// pixel size. The exe passes a sixth argument, 1, which nothing reads.
uint32_t line(rc::Cpu& c, Surface s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour, uint32_t) {
	const int32_t bits = SurfaceFormat(c, call(c, s, surface_slot::format)).bits();
	if (bits == 8)
		civ3::call_method(c, jgl_jgl_surface_line_8, s.addr, {u32(x0), u32(y0), u32(x1), u32(y1), u32(colour)});
	else if (bits == 16)
		civ3::direct<line_16>(c, s, x0, y0, x1, y1, colour);
	return 0;
}

// The 16-bit line: a vertical or horizontal one by its own kernel, else
// Bresenham's from the left end, starting where the line enters the clip.
// The lock the first pixel's address takes (slot 0x20) is never undone,
// as the original leaves it.
uint32_t line_16(rc::Cpu& c, Surface s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour) {
	if (x0 == x1) return civ3::direct<vline_16>(c, s, x0, y0, y1, colour);
	if (y0 == y1) return civ3::direct<hline_16>(c, s, x0, x1, y0, colour);
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return u32(format - 1);
	const uint16_t pixel = static_cast<uint16_t>(colour);
	if (x1 < x0) {
		std::swap(x0, x1);
		std::swap(y0, y1);
	}
	if (!call(c, s, surface_slot::lock)) return 0;
	// The clip, copied out to the original's local.
	constexpr uint32_t depth = 0x10;
	const Rect clip(c, c.esp - depth);
	call_at(c, depth, s, surface_slot::get_clip, {clip.addr});
	const int32_t left = clip.left(), top = clip.top(), right = clip.right(), bottom = clip.bottom();
	const auto done = [&] { return call_at(c, depth, s, surface_slot::unlock, {1}); };
	const auto pitch = [&] { return call_at(c, depth, s, surface_slot::pitch); };
	const int32_t dx = sub(x1, x0), dy = sub(y1, y0);
	int32_t x = x0, y = y0;
	// The first pixel's address, by the pitch and then slot 0x20.
	const auto first = [&] {
		const uint32_t row = pitch();
		return call_at(c, depth, s, surface_slot::bits16) + 2 * (row * u32(y) + u32(x));
	};
	if (y0 < y1) {
		if (x0 > right || y0 > bottom || x1 < left || y1 < top) return done();
		if (dx >= dy) {
			const int32_t step = add(dy, dy), diagonal = add(sub(dy, dx), sub(dy, dx));
			int32_t error = sub(add(dy, dy), dx);
			while (x < left || y < top) {
				if (error > 0) {
					error = add(error, diagonal);
					y = add(y, 1);
				} else {
					error = add(error, step);
				}
				x = add(x, 1);
			}
			if (x >= right || y >= bottom) return done();
			uint32_t to = first();
			rc::wr16(c.mem, to, pixel);
			if (x1 >= right) x1 = sub(right, 1);
			if (x >= x1) return done();
			do {
				if (error > 0) {
					y = add(y, 1);
					if (y >= bottom) return done();
					error = add(error, diagonal);
					to += 2 * pitch();
				} else {
					error = add(error, step);
				}
				to += 2;
				x = add(x, 1);
				rc::wr16(c.mem, to, pixel);
			} while (x < x1);
			return done();
		}
		const int32_t step = add(dx, dx), diagonal = add(sub(dx, dy), sub(dx, dy));
		int32_t error = sub(add(dx, dx), dy);
		while (x < left || y < top) {
			if (error > 0) {
				error = add(error, diagonal);
				x = add(x, 1);
			} else {
				error = add(error, step);
			}
			y = add(y, 1);
		}
		if (x >= right || y >= bottom) return done();
		uint32_t to = first();
		rc::wr16(c.mem, to, pixel);
		if (y1 >= bottom) y1 = sub(bottom, 1);
		if (y >= y1) return done();
		do {
			if (error > 0) {
				x = add(x, 1);
				if (x >= right) return done();
				error = add(error, diagonal);
				to += 2;
			} else {
				error = add(error, step);
			}
			y = add(y, 1);
			to += 2 * pitch();
			rc::wr16(c.mem, to, pixel);
		} while (y < y1);
		return done();
	}
	// Going up.
	if (x0 > right || y0 < top || x1 < left || y1 > bottom) return done();
	const int32_t rise = blit::magnitude(dy);
	if (dx >= rise) {
		const int32_t step = add(rise, rise), diagonal = add(sub(rise, dx), sub(rise, dx));
		int32_t error = sub(add(rise, rise), dx);
		while (x < left || y >= bottom) {
			if (error > 0) {
				error = add(error, diagonal);
				y = sub(y, 1);
			} else {
				error = add(error, step);
			}
			x = add(x, 1);
		}
		if (x >= right || y < top) return done();
		uint32_t to = first();
		rc::wr16(c.mem, to, pixel);
		if (x1 >= right) x1 = sub(right, 1);
		if (x >= x1) return done();
		do {
			if (error > 0) {
				y = sub(y, 1);
				if (y < top) return done();
				error = add(error, diagonal);
				to -= 2 * pitch();
			} else {
				error = add(error, step);
			}
			to += 2;
			x = add(x, 1);
			rc::wr16(c.mem, to, pixel);
		} while (x < x1);
		return done();
	}
	const int32_t step = add(dx, dx), diagonal = add(sub(dx, rise), sub(dx, rise));
	int32_t error = sub(add(dx, dx), rise);
	while (x < left || y >= bottom) {
		if (error > 0) {
			error = add(error, diagonal);
			x = add(x, 1);
		} else {
			error = add(error, step);
		}
		y = sub(y, 1);
	}
	if (x >= right || y < top) return done();
	uint32_t to = first();
	rc::wr16(c.mem, to, pixel);
	if (y1 < top) y1 = top;
	if (y <= y1) return done();
	do {
		if (error > 0) {
			x = add(x, 1);
			if (x >= right) return done();
			error = add(error, diagonal);
			to += 2;
		} else {
			error = add(error, step);
		}
		y = sub(y, 1);
		to -= 2 * pitch();
		rc::wr16(c.mem, to, pixel);
	} while (y > y1);
	return done();
}

// A horizontal 16-bit line from x0 to x1 on row y, both ends drawn, within
// the clip, which it asks for at each test. None where x0 is x1. What the
// original leaves in eax where it draws nothing: the clip's address, or
// with no first pixel, null.
uint32_t hline_16(rc::Cpu& c, Surface s, int32_t x0, int32_t x1, int32_t y, int32_t colour) {
	const auto clip = [&] { return Rect(c, call(c, s, surface_slot::clip)); };
	Rect r = clip();
	if (y < r.top()) return r.addr;
	r = clip();
	if (y >= r.bottom()) return r.addr;
	if (x0 == x1) return r.addr;
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return u32(format - 1);
	const uint32_t pixel = u32(colour) & 0xffff;
	if (x0 > x1) std::swap(x0, x1);
	r = clip();
	if (x0 >= r.right()) return r.addr;
	r = clip();
	if (x1 < r.left()) return r.addr;
	if (x0 < clip().left()) x0 = clip().left();
	if (x1 >= clip().right()) x1 = sub(clip().right(), 1);
	uint32_t to = call(c, s, surface_slot::pixel16, {u32(x0), u32(y)});
	if (!to) return 0;
	const int32_t n = add(sub(x1, x0), 1);
	if (n > 0) {
		to = store<uint32_t>(c, to, pixel << 16 | pixel, u32(n) >> 1);
		store<uint16_t>(c, to, pixel, u32(n) & 1);
	}
	return call(c, s, surface_slot::unlock, {1});
}

// A vertical 16-bit line from y0 to y1 in column x, both ends drawn, within
// the clip, as hline_16. None where y0 is y1, which the original leaves in
// eax.
uint32_t vline_16(rc::Cpu& c, Surface s, int32_t x, int32_t y0, int32_t y1, int32_t colour) {
	const auto clip = [&] { return Rect(c, call(c, s, surface_slot::clip)); };
	Rect r = clip();
	if (x < r.left()) return r.addr;
	r = clip();
	if (x >= r.right()) return r.addr;
	if (y0 == y1) return u32(y1);
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return u32(format - 1);
	const uint16_t pixel = static_cast<uint16_t>(colour);
	if (y0 > y1) std::swap(y0, y1);
	r = clip();
	if (y0 >= r.bottom()) return r.addr;
	r = clip();
	if (y1 < r.top()) return r.addr;
	if (y0 < clip().top()) y0 = clip().top();
	if (y1 >= clip().bottom()) y1 = sub(clip().bottom(), 1);
	uint32_t to = call(c, s, surface_slot::pixel16, {u32(x), u32(y0)});
	if (!to) return 0;
	const uint32_t step = 2 * call(c, s, surface_slot::pitch);
	// The original's `loop`, which runs at least once.
	uint32_t n = u32(y1) - u32(y0) + 1;
	do {
		rc::wr16(c.mem, to, pixel);
		to += step;
	} while (--n != 0);
	return call(c, s, surface_slot::unlock, {1});
}

// Slot 0x48: the 16-bit pixels of `rect`, or of the bounds where it is
// null, mixed with `colour`: `percent` of 100 of each pixel's channels
// (0 to 100), the rest the colour's.
uint32_t tint(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent) {
	if (SurfaceFormat(c, call(c, s, surface_slot::format)).bits() != 16) return bad_bits;
	return civ3::direct<tint_16>(c, s, rect, colour, percent);
}

namespace {

// The tint's blend of a colour into 16-bit pixels (slots 0x48 and 0x50):
// each channel at the top of a byte, for the format that graphsy gives,
// which the originals ask for again for each channel they take apart and
// for each pixel they put together.
struct Tint {
	rc::Cpu& c;
	uint32_t depth;
	// The pixels' share in 256ths of `percent` of 100 (0 to 100), and the
	// colour's.
	int32_t keep, mix;
	// The colour's channels, and for a row their share in it.
	int32_t red, green, blue;
	int32_t mixed_red = 0, mixed_green = 0, mixed_blue = 0;

	Tint(rc::Cpu& c, uint32_t depth, uint32_t colour, int32_t percent)
	    : c(c), depth(depth), keep(((percent < 0 ? 0 : percent > 100 ? 100 : percent) << 8) / 100),
	      mix(0x100 - keep), red(s32(red_of(colour))), green(s32(green_of(colour))), blue(s32(blue_of(colour))) {}

	bool rgb565() const {
		return civ3::virtual_at(c, depth, rc::rd32(c.mem, globals::graphsy), graphsy_is_rgb565) == 1;
	}
	uint32_t red_of(uint32_t p) const { return rgb565() ? (p >> 8 & 0xf8) : (p >> 7 & 0xf8); }
	uint32_t green_of(uint32_t p) const { return rgb565() ? (p >> 3 & 0xfc) : (p >> 2 & 0xf8); }
	static uint32_t blue_of(uint32_t p) { return p << 3 & 0xff; }

	// At the start of each row that has pixels to blend.
	void row() {
		mixed_red = (red * mix) >> 8;
		mixed_green = (green * mix) >> 8;
		mixed_blue = (blue * mix) >> 8;
	}

	void blend(uint32_t at) const {
		const uint32_t pr = red_of(rc::rd16(c.mem, at));
		const uint32_t pg = green_of(rc::rd16(c.mem, at));
		const uint32_t r = u32(((s32(pr) * keep) >> 8) + mixed_red) & 0xff;
		const uint32_t g = u32(((s32(pg) * keep) >> 8) + mixed_green) & 0xff;
		const uint32_t b = u32(((s32(blue_of(rc::rd8(c.mem, at))) * keep) >> 8) + mixed_blue) & 0xff;
		const uint32_t out = rgb565() ? ((r >> 3 | 0xfff00000u) << 6 | g >> 2) << 5 | b >> 3
		                              : ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
		rc::wr16(c.mem, at, static_cast<uint16_t>(out));
	}
};

// The rectangle of slots 0x48, 0x4c and 0x50's 16-bit kernels: `rect`, or
// the bounds where it is null, clipped, in the local at `depth` where the
// originals' frames have it; the address of its first pixel, or null.
uint32_t clipped_16(rc::Cpu& c, Surface s, Rect& rect, Rect r, uint32_t depth) {
	if (!rect) rect = Rect(c, call(c, s, surface_slot::bounds));
	copy(r, rect);
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, r.addr, clip})) return 0;
	return call_at(c, depth, s, surface_slot::pixel16, {u32(r.left()), u32(r.top())});
}

} // namespace

uint32_t tint_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent) {
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return bad_format;
	constexpr uint32_t depth = 0x10;
	const Rect r(c, c.esp - depth);
	uint32_t to = clipped_16(c, s, rect, r, depth);
	if (!to) return 0;
	const uint32_t rows = u32(r.bottom()) - u32(r.top());
	const int32_t width = sub(r.right(), r.left());
	Tint tint(c, depth, u32(colour) & 0xffff, percent);
	for (uint32_t row = rows; row != 0; --row) {
		if (width > 0) {
			tint.row();
			for (int32_t k = width; k != 0; --k, to += 2) tint.blend(to);
		}
		to += 2 * (call_at(c, depth, s, surface_slot::pitch) - u32(width));
	}
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// Slot 0x4c: every other pixel of `rect`, or of the whole surface where it
// is null, within the clip, filled with `colour`, as a checkerboard, by the
// pixel size.
uint32_t stipple(rc::Cpu& c, Surface s, Rect rect, int32_t colour) {
	const int32_t bits = SurfaceFormat(c, call(c, s, surface_slot::format)).bits();
	if (bits == 8) return civ3::direct<stipple_8>(c, s, rect, colour);
	if (bits == 16) return civ3::direct<stipple_16>(c, s, rect, colour);
	return bad_bits;
}

namespace {

// The checkerboard's walk over the rows of a 16-bit rectangle (slots 0x4c
// and 0x50): from the last row's parity, a row whose count of rows after it
// is odd starts a pixel in, and each takes every other pixel from there,
// `pixel(at)`; `row()` comes first in each row that has some. A row of an
// odd width that starts at its first pixel steps a pixel more than its
// width, so the next row starts a pixel late, as the original's do.
template <class Row, class Pixel>
void checkerboard_16(rc::Cpu& c, Surface s, uint32_t depth, uint32_t to, uint32_t rows, uint32_t width, Row row,
                     Pixel pixel) {
	while (rows != 0) {
		--rows;
		uint32_t in = 0, n = width;
		if (s32(rows) % 2 != 0) {
			to += 2;
			in = 1;
			n = width - 1;
		}
		if (s32(n) > 0) {
			row();
			for (uint32_t k = ((n - 1) >> 1) + 1; k != 0; --k, to += 4) pixel(to);
		}
		to += 2 * (call_at(c, depth, s, surface_slot::pitch) - in - width);
	}
}

} // namespace

uint32_t stipple_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour) {
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return bad_format;
	const uint16_t pixel = static_cast<uint16_t>(colour);
	constexpr uint32_t depth = 0x10;
	const Rect r(c, c.esp - depth);
	const uint32_t to = clipped_16(c, s, rect, r, depth);
	if (!to) return 0;
	const uint32_t rows = u32(r.bottom()) - u32(r.top()), width = u32(r.right()) - u32(r.left());
	checkerboard_16(c, s, depth, to, rows, width, [] {}, [&](uint32_t at) { rc::wr16(c.mem, at, pixel); });
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// The 8-bit checkerboard, with the low byte of `colour`: a row whose count
// of rows from it on is odd starts a pixel in, and each ends at its width.
uint32_t stipple_8(rc::Cpu& c, Surface s, Rect rect, int32_t colour) {
	if (!rect) rect = Rect(c, call(c, s, surface_slot::bounds));
	constexpr uint32_t depth = 0x20;
	const Rect r(c, c.esp - depth);
	copy(r, rect);
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, r.addr, clip})) return 0;
	uint32_t to = call_at(c, depth, s, surface_slot::pixel8, {u32(r.left()), u32(r.top())});
	if (!to) return 0;
	const uint32_t rows = u32(r.bottom()) - u32(r.top()), width = u32(r.right()) - u32(r.left());
	const uint32_t skip = call_at(c, depth, s, surface_slot::pitch) - width;
	const uint8_t pixel = static_cast<uint8_t>(colour);
	// The intersection is not empty, so neither count is 0.
	uint32_t row = rows;
	do {
		const bool in = (row & 1) != 0;
		if (in) ++to;
		for (uint32_t k = width >> 1; k != 0; --k, to += 2) rc::wr8(c.mem, to, pixel);
		if (in) {
			if (!(width & 1)) --to;
		} else if (width & 1) {
			rc::wr8(c.mem, to, pixel);
			++to;
		}
		to += skip;
	} while (--row != 0);
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// Slot 0x50: the tint of slot 0x48 on the checkerboard of slot 0x4c, of
// 16-bit pixels only.
uint32_t stipple_tint(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent) {
	if (SurfaceFormat(c, call(c, s, surface_slot::format)).bits() != 16) return bad_bits;
	return civ3::direct<stipple_tint_16>(c, s, rect, colour, percent);
}

uint32_t stipple_tint_16(rc::Cpu& c, Surface s, Rect rect, int32_t colour, int32_t percent) {
	int32_t format = 0;
	if (!to_pixel(c, s, colour, format)) return bad_format;
	constexpr uint32_t depth = 0x10;
	const Rect r(c, c.esp - depth);
	const uint32_t to = clipped_16(c, s, rect, r, depth);
	if (!to) return 0;
	const uint32_t rows = u32(r.bottom()) - u32(r.top()), width = u32(r.right()) - u32(r.left());
	Tint tint(c, depth, u32(colour) & 0xffff, percent);
	checkerboard_16(c, s, depth, to, rows, width, [&] { tint.row(); }, [&](uint32_t at) { tint.blend(at); });
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// Slot 0x54: the 16-bit pixels of `rect` within the bounds through `table`,
// at `level` of 100 (of 15 levels, the table's 32768 pixels each, the last
// the pixels as they are); a pixel of RGB555's magenta takes the pixel of
// `from` at the same place instead. Both surfaces' first pixels' locks
// (slot 0x1c) are never undone, as the original leaves them.
uint32_t shade(rc::Cpu& c, Surface s, Rect rect, Surface from, int32_t level, civ3::gaddr<const uint16_t> table) {
	if (SurfaceFormat(c, call(c, s, surface_slot::format)).bits() != 16) return bad_bits;
	if (SurfaceFormat(c, call(c, from, surface_slot::format)).bits() != 16) return bad_bits;
	return civ3::direct<shade_16>(c, s, rect, from, level, table);
}

uint32_t shade_16(rc::Cpu& c, Surface s, Rect rect, Surface from, int32_t level,
                  civ3::gaddr<const uint16_t> table) {
	// fild level; fmul 0.01f; fmul 15.0f; _ftol, on the guest's x87.
	rc::fpush(c, static_cast<double>(level));
	rc::farith(c, 0, static_cast<double>(0.01f), '*', false);
	rc::farith(c, 0, static_cast<double>(15.0f), '*', false);
	const uint32_t base = (15u - blit::ftol(c)) << 15;
	constexpr uint32_t depth = 0x20;
	const Rect r(c, c.esp - depth);
	const uint32_t bounds = call_at(c, depth, s, surface_slot::bounds);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, rect.addr, bounds})) return no_pixels;
	uint32_t to = call_at(c, depth, s, surface_slot::pixel16, {u32(r.left()), u32(r.top())});
	uint32_t at = call_at(c, depth, from, surface_slot::pixel16, {u32(r.left()), u32(r.top())});
	const uint32_t width = u32(r.right()) - u32(r.left());
	const uint32_t rows = u32(r.bottom()) - u32(r.top());
	// Both surfaces' rows skip what this one's pitch leaves.
	const uint32_t skip = 2 * (call_at(c, depth, s, surface_slot::pitch) - width);
	// The original counts in 16 bits, from the low halves.
	uint16_t row = static_cast<uint16_t>(rows);
	do {
		uint16_t k = static_cast<uint16_t>(width);
		do {
			const uint32_t own = rc::rd16(c.mem, to);
			const uint32_t index = base | (own == 0x7c1f ? rc::rd16(c.mem, at) : own);
			rc::wr16(c.mem, to, rc::rd16(c.mem, table.addr + 2 * index));
			at += 2;
			to += 2;
		} while (--k != 0);
		at += skip;
		to += skip;
	} while (--row != 0);
	return 0;
}

// Slot 0x58: the pixels of `rect` within the clip that are `from` made `to`,
// by the pixel size (their low byte for 8 bits, their low 16 bits for 16).
uint32_t replace(rc::Cpu& c, Surface s, Rect rect, uint32_t from, uint32_t to) {
	if (!rect) return no_argument;
	const int32_t bits = SurfaceFormat(c, call(c, s, surface_slot::format)).bits();
	const int32_t x = rect.left(), y = rect.top();
	const int32_t w = sub(rect.right(), x), h = sub(rect.bottom(), y);
	if (bits == 16) return civ3::direct<replace_16>(c, s, x, y, w, h, from, to);
	if (bits == 8) return civ3::direct<replace_8>(c, s, x, y, w, h, from, to);
	return bad_bits;
}

uint32_t replace_16(rc::Cpu& c, Surface s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from,
                    uint32_t to) {
	constexpr uint32_t depth = 0x18;
	const Rect r(c, c.esp - depth);
	r.left() = x;
	r.top() = y;
	r.right() = add(x, width);
	r.bottom() = add(y, height);
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, clip, r.addr})) return 0;
	uint32_t at = call_at(c, depth, s, surface_slot::pixel16, {u32(r.left()), u32(r.top())});
	if (!at) return not_locked;
	const uint32_t w = u32(r.right()) - u32(r.left()), rows = u32(r.bottom()) - u32(r.top());
	const uint32_t skip = 2 * (u32(s.pitch()) - w);
	const uint16_t was = static_cast<uint16_t>(from), now = static_cast<uint16_t>(to);
	uint32_t row = rows;
	do {
		uint32_t k = w;
		do {
			if (rc::rd16(c.mem, at) == was) rc::wr16(c.mem, at, now);
			at += 2;
		} while (--k != 0);
		at += skip;
	} while (--row != 0);
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

uint32_t replace_8(rc::Cpu& c, Surface s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from,
                   uint32_t to) {
	constexpr uint32_t depth = 0x18;
	const Rect r(c, c.esp - depth);
	r.left() = x;
	r.top() = y;
	r.right() = add(x, width);
	r.bottom() = add(y, height);
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, clip, r.addr})) return 0;
	uint32_t at = call_at(c, depth, s, surface_slot::pixel8, {u32(r.left()), u32(r.top())});
	if (!at) return not_locked;
	const uint32_t w = u32(r.right()) - u32(r.left()), rows = u32(r.bottom()) - u32(r.top());
	const uint32_t skip = u32(s.pitch()) - w;
	const uint8_t was = static_cast<uint8_t>(from), now = static_cast<uint8_t>(to);
	uint32_t row = rows;
	do {
		uint32_t k = w;
		do {
			if (rc::rd8(c.mem, at) == was) rc::wr8(c.mem, at, now);
			++at;
		} while (--k != 0);
		at += skip;
	} while (--row != 0);
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

// Slot 0x5c: the 8-bit pixels of `rect` within the clip through `table`, of
// 256 bytes; a surface of another size is left.
uint32_t remap(rc::Cpu& c, Surface s, Rect rect, civ3::gaddr<const uint8_t> table) {
	if (SurfaceFormat(c, call(c, s, surface_slot::format)).bits() != 8) return 0;
	return civ3::direct<remap_8>(c, s, rect.left(), rect.top(), rect.right(), rect.bottom(), table);
}

uint32_t remap_8(rc::Cpu& c, Surface s, int32_t left, int32_t top, int32_t right, int32_t bottom,
                 civ3::gaddr<const uint8_t> table) {
	if (!table.addr) return no_argument;
	constexpr uint32_t depth = 0x18;
	const Rect r(c, c.esp - depth);
	r.left() = left;
	r.top() = top;
	r.right() = right;
	r.bottom() = bottom;
	const uint32_t clip = call_at(c, depth, s, surface_slot::clip);
	if (!civ3::import_at(c, depth, imports::IntersectRect, {r.addr, r.addr, clip})) return 0;
	const uint32_t width = u32(r.right()) - u32(r.left()), rows = u32(r.bottom()) - u32(r.top());
	const uint32_t skip = call_at(c, depth, s, surface_slot::pitch) - width;
	uint32_t at = call_at(c, depth, s, surface_slot::pixel, {u32(r.left()), u32(r.top())});
	if (!at) return not_locked;
	uint32_t row = rows;
	do {
		uint32_t k = width;
		do {
			rc::wr8(c.mem, at, rc::rd8(c.mem, table.addr + rc::rd8(c.mem, at)));
			++at;
		} while (--k != 0);
		at += skip;
	} while (--row != 0);
	call_at(c, depth, s, surface_slot::unlock, {1});
	return 0;
}

namespace {

// Slots 0x84 and 0x8c: a sprite on the stack, where the original's frame
// has it, that has the surface's pixels, locked, its size and pitch, its
// palette and its clear colour as the key; `blit` draws it with the
// surface's palette (slot 0xe8), and then the sprite gives the pixels back
// (they are not its own to free) and is destroyed.
template <class Blit> uint32_t through_sprite(rc::Cpu& c, Surface s, Blit blit) {
	constexpr uint32_t depth = 0x5c;
	const Sprite sprite(c, c.esp - depth);
	civ3::method_at(c, depth, jgl_sprite_object_construct, sprite.addr, {0});
	sprite.bits() = s.bits().get();
	sprite.pixels().set(call_at(c, depth, s, surface_slot::lock));
	sprite.flags() = 0;
	sprite.pitch() = s.pitch().get();
	sprite.width() = s32(call_at(c, depth, s, surface_slot::width));
	sprite.height() = s32(call_at(c, depth, s, surface_slot::height));
	sprite.palette().set(s.palette());
	sprite.key() = s32(s.clear_colour());
	const uint32_t palette = call_at(c, depth, s, surface_slot::palette);
	const uint32_t result = blit(depth, sprite, palette);
	call_at(c, depth, s, surface_slot::unlock, {1});
	sprite.pixels() = nullptr;
	civ3::method_at(c, depth, jgl_sprite_object_destruct, sprite.addr);
	return result;
}

} // namespace

// Slot 0x84: the surface drawn onto `onto` with its top left corner at (x,
// y), but where it has its clear colour (sprite slot 0x44's draw).
uint32_t draw(rc::Cpu& c, Surface s, Surface onto, int32_t x, int32_t y) {
	return through_sprite(c, s, [&](uint32_t depth, Sprite sprite, uint32_t palette) {
		return civ3::direct_at<jgl::sprite::draw>(c, depth, sprite, onto, x, y, civ3::gaddr<Palette>(palette));
	});
}

// Slot 0x8c: the same with sprite slot 0x6c's draw, which takes `table`
// too.
uint32_t draw_shadowed(rc::Cpu& c, Surface s, Surface onto, int32_t x, int32_t y,
                       civ3::gaddr<const uint16_t> table) {
	return through_sprite(c, s, [&](uint32_t depth, Sprite sprite, uint32_t palette) {
		return civ3::method_at(c, depth, jgl_sprite_blit_shadowed, sprite.addr,
		                       {onto.addr, u32(x), u32(y), table.addr, palette});
	});
}

} // namespace jgl::surface

JGL_ADAPTER(jgl_surface_pixel, jgl::surface::pixel);
JGL_ADAPTER(jgl_surface_lock, jgl::surface::lock);
JGL_ADAPTER(jgl_surface_unlock, jgl::surface::unlock);
JGL_ADAPTER(jgl_surface_pixel_sized, jgl::surface::pixel_sized);
JGL_ADAPTER(jgl_surface_lock_sized, jgl::surface::lock_sized);
JGL_ADAPTER(jgl_surface_set_clear_colour, jgl::surface::set_clear_colour);
JGL_ADAPTER(jgl_surface_clear_colour, jgl::surface::clear_colour);
JGL_ADAPTER(jgl_surface_reset_clip, jgl::surface::reset_clip);
JGL_ADAPTER(jgl_surface_get_clip, jgl::surface::get_clip);
JGL_ADAPTER(jgl_surface_clip, jgl::surface::clip);
JGL_ADAPTER(jgl_surface_get_bounds, jgl::surface::get_bounds);
JGL_ADAPTER(jgl_surface_bounds, jgl::surface::bounds);
JGL_ADAPTER(jgl_surface_width, jgl::surface::width);
JGL_ADAPTER(jgl_surface_height, jgl::surface::height);
JGL_ADAPTER(jgl_surface_pitch, jgl::surface::pitch);
JGL_ADAPTER(jgl_surface_format, jgl::surface::format);
JGL_ADAPTER(jgl_surface_palette, jgl::surface::palette);
JGL_ADAPTER(jgl_surface_fill, jgl::surface::fill);
JGL_ADAPTER(jgl_surface_fill_16, jgl::surface::fill_16);
JGL_ADAPTER(jgl_surface_fill_all_16, jgl::surface::fill_all_16);
JGL_ADAPTER(jgl_surface_fill_row_16, jgl::surface::fill_row_16);
JGL_ADAPTER(jgl_surface_fill_8, jgl::surface::fill_8);
JGL_ADAPTER(jgl_surface_fill_all_8, jgl::surface::fill_all_8);
JGL_ADAPTER(jgl_surface_line, jgl::surface::line);
JGL_ADAPTER(jgl_surface_line_16, jgl::surface::line_16);
JGL_ADAPTER(jgl_surface_hline_16, jgl::surface::hline_16);
JGL_ADAPTER(jgl_surface_vline_16, jgl::surface::vline_16);
JGL_ADAPTER(jgl_surface_tint, jgl::surface::tint);
JGL_ADAPTER(jgl_surface_tint_16, jgl::surface::tint_16);
JGL_ADAPTER(jgl_surface_stipple, jgl::surface::stipple);
JGL_ADAPTER(jgl_surface_stipple_16, jgl::surface::stipple_16);
JGL_ADAPTER(jgl_surface_stipple_8, jgl::surface::stipple_8);
JGL_ADAPTER(jgl_surface_stipple_tint, jgl::surface::stipple_tint);
JGL_ADAPTER(jgl_surface_stipple_tint_16, jgl::surface::stipple_tint_16);
JGL_ADAPTER(jgl_surface_shade, jgl::surface::shade);
JGL_ADAPTER(jgl_surface_shade_16, jgl::surface::shade_16);
JGL_ADAPTER(jgl_surface_replace, jgl::surface::replace);
JGL_ADAPTER(jgl_surface_replace_16, jgl::surface::replace_16);
JGL_ADAPTER(jgl_surface_replace_8, jgl::surface::replace_8);
JGL_ADAPTER(jgl_surface_remap, jgl::surface::remap);
JGL_ADAPTER(jgl_surface_remap_8, jgl::surface::remap_8);
JGL_ADAPTER(jgl_surface_draw, jgl::surface::draw);
JGL_ADAPTER(jgl_surface_draw_shadowed, jgl::surface::draw_shadowed);
