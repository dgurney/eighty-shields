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
// differences. Slot 0x84's exception registration, whose handler only
// unwinds, is left out.

#include "civ3/engine/rectangle.h"
#include "jgl/state.h"
#include "jgl/blit.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"
#include "civ3/guest/native.h"

#include <utility>

namespace jgl::surface {

// The accessors.
gaddr<uint8_t> pixel(Surface* s, int32_t x, int32_t y);
gaddr<uint8_t> lock(Surface* s);
int32_t unlock(Surface* s, int32_t count);
gaddr<uint8_t> pixel_sized(Surface* s, int32_t x, int32_t y);
gaddr<uint8_t> lock_sized(Surface* s);
uint32_t clear_colour(Surface* s);
uint32_t reset_clip(Surface* s);
Rect* get_clip(Surface* s, Rect* out);
Rect* clip(Surface* s);
Rect* get_bounds(Surface* s, Rect* out);
Rect* bounds(Surface* s);
int32_t width(Surface* s);
int32_t height(Surface* s);
int32_t pitch(Surface* s);
SurfaceFormat* format(Surface* s);
Palette* palette(Surface* s);

// The drawing slots and their kernels.
uint32_t fill(Surface* s, Rect* rect, int32_t colour);
uint32_t fill_16(Surface* s, Rect* rect, int32_t colour);
uint32_t fill_all_16(Surface* s, int32_t colour);
uint32_t fill_row_16(civ3::gaddr<uint8_t> to, uint32_t colour, int32_t count);
uint32_t fill_8(Surface* s, Rect* rect, int32_t colour);
uint32_t fill_all_8(Surface* s, int32_t colour);
uint32_t line(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour, uint32_t unused);
civ3::Word line_16(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour);
civ3::Word hline_16(Surface* s, int32_t x0, int32_t x1, int32_t y, int32_t colour);
civ3::Word vline_16(Surface* s, int32_t x, int32_t y0, int32_t y1, int32_t colour);
civ3::Word line_8(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour);
civ3::Word hline_8(Surface* s, int32_t x0, int32_t x1, int32_t y, int32_t colour);
civ3::Word vline_8(Surface* s, int32_t x, int32_t y0, int32_t y1, int32_t colour);
uint32_t tint(Surface* s, Rect* rect, int32_t colour, int32_t percent);
uint32_t tint_16(Surface* s, Rect* rect, int32_t colour, int32_t percent);
uint32_t shade(Surface* s, Rect* rect, Surface* from, int32_t level, civ3::gaddr<const uint16_t> table);
uint32_t shade_16(Surface* s, Rect* rect, Surface* from, int32_t level, civ3::gaddr<const uint16_t> table);
uint32_t replace(Surface* s, Rect* rect, uint32_t from, uint32_t to);
uint32_t replace_16(Surface* s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from, uint32_t to);
uint32_t replace_8(Surface* s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from, uint32_t to);
uint32_t remap(Surface* s, Rect* rect, civ3::gaddr<const uint8_t> table);
uint32_t remap_8(Surface* s, int32_t left, int32_t top, int32_t right, int32_t bottom, civ3::gaddr<const uint8_t> table);
uint32_t draw(Surface* s, Surface* onto, int32_t x, int32_t y);

} // namespace jgl::surface

namespace jgl::surface {

namespace {

constexpr uint32_t no_pixels = 3;    // shade_16's: the rectangle outside the bounds
constexpr uint32_t not_locked = 7;   // the first pixel's address is null
constexpr uint32_t no_argument = 0x10;
constexpr uint32_t bad_bits = 0x17;  // neither 8 nor 16 bits, where a slot asks

// The originals' wrapping arithmetic on signed values.

// A copy of a RECT into the local at `to`.
void copy(Rect* to, Rect* from) {
	to->left = from->left;
	to->top = from->top;
	to->right = from->right;
	to->bottom = from->bottom;
}

// `colour`, where it is 0 or more, as the pixel of its low byte in the
// surface's palette, or the global holder's where the surface has none, in
// the surface's 16-bit format, RGB555 (SurfaceFormat), whose test the
// originals make first is left out; with no palette it stays as it is.
void to_pixel(Surface* s, int32_t& colour) {
	if (colour < 0) return;
	Palette* palette = &*s->palette;
	if (!palette) {
		PaletteHolder* holder = &*global_palette_holder();
		if (!holder) return;
		palette = holder->palette;
		if (!palette) return;
	}
	const civ3::gaddr<uint16_t> table = palette->rgb555_table();
	colour = civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * (static_cast<uint32_t>(colour) & 0xff));
}

// `rep stos` of `n` elements of `v` from `to` on, in the direction the
// direction flag gives, as the originals that don't clear it first do;
// where they do (`pushf; cld ... popf`), forwards() clears it around the
// store and puts it back.
template <class T> civ3::gaddr<uint8_t> store(civ3::gaddr<uint8_t> to, uint32_t v, uint32_t n) {
	for (uint32_t i = 0; i < n; ++i, to += static_cast<int32_t>(sizeof(T))) civ3::store<T>(civ3::raw_bytes(to), static_cast<T>(v));
	return to;
}
} // namespace

// Slot 0x0c: the address of the pixel at (x, y), locking the pixels once
// more (slot 0x10), or null where x or y is past the bounds' width or height
// or there are no pixels. Neither is tested against 0, and a size other than
// 8, 16, 24 or 32 bits gives null with the lock taken.
gaddr<uint8_t> pixel(Surface* s, int32_t x, int32_t y) {
	if (x >= static_cast<int32_t>(s->get_width())) return nullptr;
	if (y >= static_cast<int32_t>(s->get_height())) return nullptr;
	const gaddr<uint8_t> pixels = s->lock_pixels();
	if (!pixels) return nullptr;
	const uint32_t at = static_cast<uint32_t>(s->pitch) * static_cast<uint32_t>(y) + static_cast<uint32_t>(x);
	switch (s->bits) {
	case 8: return pixels + static_cast<int32_t>(at);
	case 16: return pixels + static_cast<int32_t>(2 * at);
	case 24: return pixels + static_cast<int32_t>(3 * at);
	case 32: return pixels + static_cast<int32_t>(4 * at);
	default: return nullptr;
	}
}

// Slot 0x10: its pixels, which it holds as locked, counting the lock where
// there are some.
gaddr<uint8_t> lock(Surface* s) {
	const gaddr<uint8_t> pixels = s->pixels;
	s->locked = pixels;
	if (pixels) s->locks += 1;
	return pixels;
}

// Slot 0x24: `count` locks undone, and at none or fewer, the count and the
// locked pixels cleared. The count, as it went.
int32_t unlock(Surface* s, int32_t count) {
	const int32_t left = s->locks - count;
	s->locks = left;
	if (left <= 0) {
		s->locked = nullptr;
		s->locks = 0;
	}
	return left;
}

// Slots 0x14 and 0x1c, for 8- and 16-bit pixels: slot 0x0c's.
gaddr<uint8_t> pixel_sized(Surface* s, int32_t x, int32_t y) {
	return s->pixel(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
}

// Slots 0x18 and 0x20: slot 0x10's.
gaddr<uint8_t> lock_sized(Surface* s) { return s->lock_pixels(); }

// Slot 0xc0: the colour that clears it.
uint32_t clear_colour(Surface* s) { return s->clear_colour; }

// Slot 0xc4: the clip its bounds, through slot 0x34.
uint32_t reset_clip(Surface* s) { return s->set_clip(&s->bounds); }

// Slots 0xc8 to 0xe8: its clip and bounds, copied out or where they are, the
// bounds' width and height, its pitch, format and palette.
Rect* get_clip(Surface* s, Rect* out) {
	copy(out, &s->clip);
	return out;
}
Rect* clip(Surface* s) { return &s->clip; }
Rect* get_bounds(Surface* s, Rect* out) {
	copy(out, &s->bounds);
	return out;
}
Rect* bounds(Surface* s) { return &s->bounds; }
int32_t width(Surface* s) { return s->bounds.right - s->bounds.left; }
int32_t height(Surface* s) { return s->bounds.bottom - s->bounds.top; }
int32_t pitch(Surface* s) { return s->pitch; }
SurfaceFormat* format(Surface* s) { return civ3::cast<SurfaceFormat*>(&s->bits); }
Palette* palette(Surface* s) { return s->palette; }

// Slot 0x44: `rect`, or where it is null the whole surface, filled with
// `colour`, by the pixel size; anything else is left.
uint32_t fill(Surface* s, Rect* rect, int32_t colour) {
	const int32_t bits = s->format()->bits;
	if (bits == 8) fill_8(s, rect, colour);
	else if (bits == 16) fill_16(s, rect, colour);
	return 0;
}

// The 16-bit fill of `rect` within the clip, or of the whole surface where
// it is null.
uint32_t fill_16(Surface* s, Rect* rect, int32_t colour) {
	if (!rect) {
		fill_all_16(s, colour);
		return 0;
	}
	to_pixel(s, colour);
	// The rectangle, clipped, where the original's frame has it, for
	// IntersectRect.
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	copy(r, rect);
	const uint32_t pixel = static_cast<uint32_t>(colour) & 0xffff;
	Rect* clip = s->clip_rect();
	if (civ3::set_rect(r, civ3::get_rect(r).intersect(civ3::get_rect(clip))).empty()) return 0;
	gaddr<uint8_t> to = s->pixel16(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	if (!to) return 0;
	const int32_t width = r->right - r->left;
	const uint32_t rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	// The original keeps the row skip this pitch gives in a static that
	// nothing reads.
	s->get_pitch();
	for (uint32_t row = rows; row != 0; --row) {
		fill_row_16(to, pixel, width);
		to += 2 * s->get_pitch();
	}
	s->unlock(1);
	return 0;
}

// The whole 16-bit surface filled: where the clip is the bounds, its rows'
// pixels as one run of the bounds' right times bottom; otherwise the clip
// through slot 0x44, with the colour converted already, which slot 0x44
// converts again where it is still 0 or more.
uint32_t fill_all_16(Surface* s, int32_t colour) {
	to_pixel(s, colour);
	Rect* bounds = s->bounds_rect();
	Rect* clip = s->clip_rect();
	if (civ3::get_rect(clip) != civ3::get_rect(bounds))
		return s->fill(s->clip_rect(), colour);
	const civ3::gaddr<uint8_t> to = s->bits16().as<uint8_t>();
	const uint32_t bottom = static_cast<uint32_t>(s->bounds_rect()->bottom);
	const uint32_t right = static_cast<uint32_t>(s->bounds_rect()->right);
	fill_row_16(to, static_cast<uint32_t>(colour), static_cast<int32_t>(right * bottom));
	return s->unlock(1);
}

// `count` 16-bit pixels of the low 16 bits of `colour` from `to` on: one
// where the count is odd, then the rest in pairs. What the original leaves
// in eax: the pair, or with no pairs to store, half the count.
uint32_t fill_row_16(civ3::gaddr<uint8_t> to, uint32_t colour, int32_t count) {
	const uint32_t pair = (colour & 0xffff) << 16 | (colour & 0xffff);
	civ3::gaddr<uint8_t> at = to;
	if (count & 1) {
		civ3::store<uint16_t>(civ3::raw_bytes(at), static_cast<uint16_t>(colour));
		at += 2;
	}
	const int32_t pairs = count / 2;
	if (pairs <= 0) return static_cast<uint32_t>(pairs);
	store<uint32_t>(at, pair, static_cast<uint32_t>(pairs));
	return pair;
}

// The 8-bit fill of `rect` within the clip, or of the whole surface where it
// is null, with the low byte of `colour`.
uint32_t fill_8(Surface* s, Rect* rect, int32_t colour) {
	if (!rect) {
		fill_all_8(s, colour);
		return 0;
	}
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	copy(r, rect);
	Rect* clip = s->clip_rect();
	if (civ3::set_rect(r, civ3::get_rect(r).intersect(civ3::get_rect(clip))).empty()) return 0;
	gaddr<uint8_t> to = s->pixel8(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	if (!to) return 0;
	const uint32_t rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	const uint32_t width = static_cast<uint32_t>(r->right) - static_cast<uint32_t>(r->left);
	const uint32_t skip = s->get_pitch() - width;
	const uint32_t quad = (static_cast<uint32_t>(colour) & 0xff) * 0x01010101u;
	// The intersection is not empty, so neither count is 0.
	for (uint32_t row = rows; row != 0; --row) {
		to = store<uint32_t>(to, quad, width >> 2);
		to = store<uint8_t>(to, quad, width & 3);
		to += static_cast<int32_t>(skip);
	}
	s->unlock(1);
	return 0;
}

// The whole 8-bit surface filled: where the clip is the bounds, the bounds'
// bottom times its right rounded up to dwords, from the pixels on; otherwise
// the clip through slot 0x44.
uint32_t fill_all_8(Surface* s, int32_t colour) {
	Rect* bounds = s->bounds_rect();
	Rect* clip = s->clip_rect();
	if (civ3::get_rect(clip) != civ3::get_rect(bounds))
		return s->fill(s->clip_rect(), colour);
	const civ3::gaddr<uint8_t> to = s->bits8();
	const uint32_t bottom = static_cast<uint32_t>(s->bounds_rect()->bottom);
	const uint32_t right = static_cast<uint32_t>(s->bounds_rect()->right);
	const uint32_t quads = ((right >> 2) + ((right & 3) != 0 ? 1 : 0)) * bottom;
	store<uint32_t>(to, (static_cast<uint32_t>(colour) & 0xff) * 0x01010101u, quads);
	return s->unlock(1);
}

// Slot 0x64: a line from (x0, y0) to (x1, y1), both ends drawn, by the
// pixel size. The exe passes a sixth argument, 1, which nothing reads.
uint32_t line(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour, uint32_t) {
	const int32_t bits = s->format()->bits;
	if (bits == 8)
		line_8(s, x0, y0, x1, y1, colour);
	else if (bits == 16)
		line_16(s, x0, y0, x1, y1, colour);
	return 0;
}

namespace {

// The line of 8 or 16 bits (the originals 0x10005190 and 0x10002810, the same
// code but for the pixel's size): Bresenham's from the left end, starting
// where the line enters the clip, of `pixel`, the first one's address
// through `bits` (slot 0x18 or 0x20), whose lock is never undone, as the
// originals leave it.
template <class P>
uint32_t bresenham(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, P pixel) {
	constexpr uint32_t size = sizeof(P);
	const auto put = [&](civ3::gaddr<uint8_t> at) { civ3::store<P>(civ3::raw_bytes(at), pixel); };
	if (x1 < x0) {
		std::swap(x0, x1);
		std::swap(y0, y1);
	}
	if (!s->lock_pixels()) return 0;
	// The clip, copied out to the original's local.
	Rect clip_storage{};
	Rect* clip = civ3::local_view<Rect>(clip_storage);
	s->get_clip(clip);
	const int32_t left = clip->left, top = clip->top, right = clip->right, bottom = clip->bottom;
	const auto done = [&] { return s->unlock(1); };
	const auto pitch = [&] { return s->get_pitch(); };
	const int32_t dx = x1 - x0, dy = y1 - y0;
	int32_t x = x0, y = y0;
	// The first pixel's address, by the pitch and then `bits`.
	const auto first = [&] {
		const uint32_t row = pitch();
		const civ3::gaddr<uint8_t> pixels = size == 1 ? s->bits8() : s->bits16().as<uint8_t>();
		return pixels + static_cast<int32_t>(size * (row * static_cast<uint32_t>(y) + static_cast<uint32_t>(x)));
	};
	if (y0 < y1) {
		if (x0 > right || y0 > bottom || x1 < left || y1 < top) return done();
		if (dx >= dy) {
			const int32_t step = dy + dy, diagonal = dy - dx + dy - dx;
			int32_t error = dy + dy - dx;
			while (x < left || y < top) {
				if (error > 0) {
					error = error + diagonal;
					y = y + 1;
				} else {
					error = error + step;
				}
				x = x + 1;
			}
			if (x >= right || y >= bottom) return done();
			civ3::gaddr<uint8_t> to = first();
			put(to);
			if (x1 >= right) x1 = right - 1;
			if (x >= x1) return done();
			do {
				if (error > 0) {
					y = y + 1;
					if (y >= bottom) return done();
					error = error + diagonal;
					to += static_cast<int32_t>(size * pitch());
				} else {
					error = error + step;
				}
				to += static_cast<int32_t>(size);
				x = x + 1;
				put(to);
			} while (x < x1);
			return done();
		}
		const int32_t step = dx + dx, diagonal = dx - dy + dx - dy;
		int32_t error = dx + dx - dy;
		while (x < left || y < top) {
			if (error > 0) {
				error = error + diagonal;
				x = x + 1;
			} else {
				error = error + step;
			}
			y = y + 1;
		}
		if (x >= right || y >= bottom) return done();
		civ3::gaddr<uint8_t> to = first();
		put(to);
		if (y1 >= bottom) y1 = bottom - 1;
		if (y >= y1) return done();
		do {
			if (error > 0) {
				x = x + 1;
				if (x >= right) return done();
				error = error + diagonal;
				to += static_cast<int32_t>(size);
			} else {
				error = error + step;
			}
			y = y + 1;
			to += static_cast<int32_t>(size * pitch());
			put(to);
		} while (y < y1);
		return done();
	}
	// Going up.
	if (x0 > right || y0 < top || x1 < left || y1 > bottom) return done();
	const int32_t rise = civ3::wrapping_abs(dy);
	if (dx >= rise) {
		const int32_t step = rise + rise, diagonal = rise - dx + rise - dx;
		int32_t error = rise + rise - dx;
		while (x < left || y >= bottom) {
			if (error > 0) {
				error = error + diagonal;
				y = y - 1;
			} else {
				error = error + step;
			}
			x = x + 1;
		}
		if (x >= right || y < top) return done();
		civ3::gaddr<uint8_t> to = first();
		put(to);
		if (x1 >= right) x1 = right - 1;
		if (x >= x1) return done();
		do {
			if (error > 0) {
				y = y - 1;
				if (y < top) return done();
				error = error + diagonal;
				to -= static_cast<int32_t>(size * pitch());
			} else {
				error = error + step;
			}
			to += static_cast<int32_t>(size);
			x = x + 1;
			put(to);
		} while (x < x1);
		return done();
	}
	const int32_t step = dx + dx, diagonal = dx - rise + dx - rise;
	int32_t error = dx + dx - rise;
	while (x < left || y >= bottom) {
		if (error > 0) {
			error = error + diagonal;
			x = x + 1;
		} else {
			error = error + step;
		}
		y = y - 1;
	}
	if (x >= right || y < top) return done();
	civ3::gaddr<uint8_t> to = first();
	put(to);
	if (y1 < top) y1 = top;
	if (y <= y1) return done();
	do {
		if (error > 0) {
			x = x + 1;
			if (x >= right) return done();
			error = error + diagonal;
			to += static_cast<int32_t>(size);
		} else {
			error = error + step;
		}
		y = y - 1;
		to -= static_cast<int32_t>(size * pitch());
		put(to);
	} while (y > y1);
	return done();
}

} // namespace

// The 16-bit line: a vertical or horizontal one by its own kernel, else
// Bresenham's.
civ3::Word line_16(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour) {
	if (x0 == x1) return vline_16(s, x0, y0, y1, colour);
	if (y0 == y1) return hline_16(s, x0, x1, y0, colour);
	to_pixel(s, colour);
	return bresenham(s, x0, y0, x1, y1, static_cast<uint16_t>(colour));
}

// The 8-bit line, as the 16-bit one of the colour's low byte, an index.
civ3::Word line_8(Surface* s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t colour) {
	if (x0 == x1) return vline_8(s, x0, y0, y1, colour);
	if (y0 == y1) return hline_8(s, x0, x1, y0, colour);
	return bresenham(s, x0, y0, x1, y1, static_cast<uint8_t>(colour));
}

// A horizontal 16-bit line from x0 to x1 on row y, both ends drawn, within
// the clip, which it asks for at each test. None where x0 is x1. What the
// original leaves in eax where it draws nothing: the clip's address, or
// with no first pixel, null.
civ3::Word hline_16(Surface* s, int32_t x0, int32_t x1, int32_t y, int32_t colour) {
	const auto clip = [&] { return s->clip_rect(); };
	Rect* r = clip();
	if (y < r->top) return r;
	r = clip();
	if (y >= r->bottom) return r;
	if (x0 == x1) return r;
	to_pixel(s, colour);
	const uint32_t pixel = static_cast<uint32_t>(colour) & 0xffff;
	if (x0 > x1) std::swap(x0, x1);
	r = clip();
	if (x0 >= r->right) return r;
	r = clip();
	if (x1 < r->left) return r;
	if (x0 < clip()->left) x0 = clip()->left;
	if (x1 >= clip()->right) x1 = clip()->right - 1;
	gaddr<uint8_t> to = s->pixel16(static_cast<uint32_t>(x0), static_cast<uint32_t>(y)).as<uint8_t>();
	if (!to) return 0;
	const int32_t n = x1 - x0 + 1;
	if (n > 0) {
		to = store<uint32_t>(to, pixel << 16 | pixel, static_cast<uint32_t>(n) >> 1);
		store<uint16_t>(to, pixel, static_cast<uint32_t>(n) & 1);
	}
	return s->unlock(1);
}

// A vertical 16-bit line from y0 to y1 in column x, both ends drawn, within
// the clip, as hline_16. None where y0 is y1, which the original leaves in
// eax.
civ3::Word vline_16(Surface* s, int32_t x, int32_t y0, int32_t y1, int32_t colour) {
	const auto clip = [&] { return s->clip_rect(); };
	Rect* r = clip();
	if (x < r->left) return r;
	r = clip();
	if (x >= r->right) return r;
	if (y0 == y1) return static_cast<uint32_t>(y1);
	to_pixel(s, colour);
	const uint16_t pixel = static_cast<uint16_t>(colour);
	if (y0 > y1) std::swap(y0, y1);
	r = clip();
	if (y0 >= r->bottom) return r;
	r = clip();
	if (y1 < r->top) return r;
	if (y0 < clip()->top) y0 = clip()->top;
	if (y1 >= clip()->bottom) y1 = clip()->bottom - 1;
	gaddr<uint8_t> to = s->pixel16(static_cast<uint32_t>(x), static_cast<uint32_t>(y0)).as<uint8_t>();
	if (!to) return 0;
	const uint32_t step = 2 * s->get_pitch();
	// The original's `loop`, which runs at least once.
	uint32_t n = static_cast<uint32_t>(y1) - static_cast<uint32_t>(y0) + 1;
	do {
		civ3::store<uint16_t>(civ3::raw_bytes(to), pixel);
		to += static_cast<int32_t>(step);
	} while (--n != 0);
	return s->unlock(1);
}

// A horizontal 8-bit line, as hline_16 of the colour's low byte, an index,
// and its first pixel's address through slot 0x14.
civ3::Word hline_8(Surface* s, int32_t x0, int32_t x1, int32_t y, int32_t colour) {
	const auto clip = [&] { return s->clip_rect(); };
	Rect* r = clip();
	if (y < r->top) return r;
	r = clip();
	if (y >= r->bottom) return r;
	if (x0 == x1) return r;
	if (x0 > x1) std::swap(x0, x1);
	r = clip();
	if (x0 >= r->right) return r;
	r = clip();
	if (x1 < r->left) return r;
	if (x0 < clip()->left) x0 = clip()->left;
	if (x1 >= clip()->right) x1 = clip()->right - 1;
	gaddr<uint8_t> to = s->pixel8(static_cast<uint32_t>(x0), static_cast<uint32_t>(y)).as<uint8_t>();
	if (!to) return 0;
	const uint32_t pixel = static_cast<uint32_t>(colour) & 0xff;
	const int32_t n = x1 - x0 + 1;
	if (n > 0) {
		to = store<uint32_t>(to, pixel * 0x01010101u, static_cast<uint32_t>(n) >> 2);
		store<uint8_t>(to, pixel, static_cast<uint32_t>(n) & 3);
	}
	return s->unlock(1);
}

// A vertical 8-bit line, as vline_16 of the colour's low byte, its first
// pixel's address through slot 0x14; where y0 is y1, the clip's address is
// what the original leaves in eax.
civ3::Word vline_8(Surface* s, int32_t x, int32_t y0, int32_t y1, int32_t colour) {
	const auto clip = [&] { return s->clip_rect(); };
	Rect* r = clip();
	if (x < r->left) return r;
	r = clip();
	if (x >= r->right) return r;
	if (y0 == y1) return r;
	if (y0 > y1) std::swap(y0, y1);
	r = clip();
	if (y0 >= r->bottom) return r;
	r = clip();
	if (y1 < r->top) return r;
	if (y0 < clip()->top) y0 = clip()->top;
	if (y1 >= clip()->bottom) y1 = clip()->bottom - 1;
	gaddr<uint8_t> to = s->pixel8(static_cast<uint32_t>(x), static_cast<uint32_t>(y0)).as<uint8_t>();
	if (!to) return 0;
	const uint32_t step = s->get_pitch();
	const uint8_t pixel = static_cast<uint8_t>(colour);
	// The original's `loop`, which runs at least once.
	uint32_t n = static_cast<uint32_t>(y1) - static_cast<uint32_t>(y0) + 1;
	do {
		civ3::raw_bytes(to)[0] = pixel;
		to += static_cast<int32_t>(step);
	} while (--n != 0);
	return s->unlock(1);
}

// Slot 0x48: the 16-bit pixels of `rect`, or of the bounds where it is
// null, mixed with `colour`: `percent` of 100 of each pixel's channels
// (0 to 100), the rest the colour's.
uint32_t tint(Surface* s, Rect* rect, int32_t colour, int32_t percent) {
	if (s->format()->bits != 16) return bad_bits;
	return tint_16(s, rect, colour, percent);
}

namespace {

// The tint's blend of a colour into 16-bit pixels (slot 0x48): each channel
// at the top of a byte.
struct Tint {
		// The pixels' share in 256ths of `percent` of 100 (0 to 100), and the
	// colour's.
	int32_t keep, mix;
	// The colour's channels, and for a row their share in it.
	int32_t red, green, blue;
	int32_t mixed_red = 0, mixed_green = 0, mixed_blue = 0;

	Tint(uint32_t colour, int32_t percent)
	    : keep(((percent < 0 ? 0 : percent > 100 ? 100 : percent) << 8) / 100),
	      mix(0x100 - keep), red(static_cast<int32_t>(red_of(colour))), green(static_cast<int32_t>(green_of(colour))), blue(static_cast<int32_t>(blue_of(colour))) {}

	// The originals ask graphsy's IsRGB565 (slot 0xb4) before each channel
	// and pixel; it answers 0 (SurfaceFormat), so these are RGB555's.
	static uint32_t red_of(uint32_t p) { return p >> 7 & 0xf8; }
	static uint32_t green_of(uint32_t p) { return p >> 2 & 0xf8; }
	static uint32_t blue_of(uint32_t p) { return p << 3 & 0xff; }

	// At the start of each row that has pixels to blend.
	void row() {
		mixed_red = (red * mix) >> 8;
		mixed_green = (green * mix) >> 8;
		mixed_blue = (blue * mix) >> 8;
	}

	void blend(civ3::gaddr<uint8_t> at) const {
		const uint32_t pr = red_of(civ3::load<uint16_t>(civ3::raw_bytes(at)));
		const uint32_t pg = green_of(civ3::load<uint16_t>(civ3::raw_bytes(at)));
		const uint32_t r = static_cast<uint32_t>(((static_cast<int32_t>(pr) * keep) >> 8) + mixed_red) & 0xff;
		const uint32_t g = static_cast<uint32_t>(((static_cast<int32_t>(pg) * keep) >> 8) + mixed_green) & 0xff;
		const uint32_t b = static_cast<uint32_t>(((static_cast<int32_t>(blue_of(civ3::raw_bytes(at)[0])) * keep) >> 8) + mixed_blue) & 0xff;
		const uint32_t out = ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
		civ3::store<uint16_t>(civ3::raw_bytes(at), static_cast<uint16_t>(out));
	}
};

// The rectangle of slot 0x48's 16-bit kernel: `rect`, or
// the bounds where it is null, clipped, in the local at `depth` where the
// originals' frames have it; the address of its first pixel, or null.
civ3::gaddr<uint8_t> clipped_16(Surface* s, Rect*& rect, Rect* r) {
	if (!rect) rect = s->bounds_rect();
	copy(r, rect);
	Rect* clip = s->clip_rect();
	if (civ3::set_rect(r, civ3::get_rect(r).intersect(civ3::get_rect(clip))).empty()) return nullptr;
	return s->pixel16(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
}

} // namespace

uint32_t tint_16(Surface* s, Rect* rect, int32_t colour, int32_t percent) {
	to_pixel(s, colour);
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	civ3::gaddr<uint8_t> to = clipped_16(s, rect, r);
	if (!to) return 0;
	const uint32_t rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	const int32_t width = r->right - r->left;
	Tint tint(static_cast<uint32_t>(colour) & 0xffff, percent);
	for (uint32_t row = rows; row != 0; --row) {
		if (width > 0) {
			tint.row();
			for (int32_t k = width; k != 0; --k, to += 2) tint.blend(to);
		}
		to += 2 * (s->get_pitch() - static_cast<uint32_t>(width));
	}
	s->unlock(1);
	return 0;
}

// Slot 0x54: the 16-bit pixels of `rect` within the bounds through `table`,
// at `level` of 100 (of 15 levels, the table's 32768 pixels each, the last
// the pixels as they are); a pixel of RGB555's magenta takes the pixel of
// `from` at the same place instead. Both surfaces' first pixels' locks
// (slot 0x1c) are never undone, as the original leaves them.
uint32_t shade(Surface* s, Rect* rect, Surface* from, int32_t level, civ3::gaddr<const uint16_t> table) {
	if (s->format()->bits != 16) return bad_bits;
	if (from->format()->bits != 16) return bad_bits;
	return shade_16(s, rect, from, level, table);
}

uint32_t shade_16(Surface* s, Rect* rect, Surface* from, int32_t level, civ3::gaddr<const uint16_t> table) {
	const double scaled = (static_cast<double>(level) * static_cast<double>(0.01f)) * static_cast<double>(15.0f);
	const uint32_t base = (15u - blit::ftol(scaled)) << 15;
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	Rect* bounds = s->bounds_rect();
	if (civ3::set_rect(r, civ3::get_rect(rect).intersect(civ3::get_rect(bounds))).empty()) return no_pixels;
	gaddr<uint8_t> to = s->pixel16(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	civ3::gaddr<uint8_t> at = from->pixel16(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	const uint32_t width = static_cast<uint32_t>(r->right) - static_cast<uint32_t>(r->left);
	const uint32_t rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	// Both surfaces' rows skip what this one's pitch leaves.
	const uint32_t skip = 2 * (s->get_pitch() - width);
	// The original counts in 16 bits, from the low halves.
	uint16_t row = static_cast<uint16_t>(rows);
	do {
		uint16_t k = static_cast<uint16_t>(width);
		do {
			const uint32_t own = civ3::load<uint16_t>(civ3::raw_bytes(to));
			const uint32_t index = base | (own == 0x7c1f ? civ3::load<uint16_t>(civ3::raw_bytes(at)) : own);
			civ3::store<uint16_t>(civ3::raw_bytes(to), civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * index));
			at += 2;
			to += 2;
		} while (--k != 0);
		at += static_cast<int32_t>(skip);
		to += static_cast<int32_t>(skip);
	} while (--row != 0);
	return 0;
}

// Slot 0x58: the pixels of `rect` within the clip that are `from` made `to`,
// by the pixel size (their low byte for 8 bits, their low 16 bits for 16).
uint32_t replace(Surface* s, Rect* rect, uint32_t from, uint32_t to) {
	if (!rect) return no_argument;
	const int32_t bits = s->format()->bits;
	const int32_t x = rect->left, y = rect->top;
	const int32_t w = rect->right - x, h = rect->bottom - y;
	if (bits == 16) return replace_16(s, x, y, w, h, from, to);
	if (bits == 8) return replace_8(s, x, y, w, h, from, to);
	return bad_bits;
}

uint32_t replace_16(Surface* s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from, uint32_t to) {
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	r->left = x;
	r->top = y;
	r->right = x + width;
	r->bottom = y + height;
	Rect* clip = s->clip_rect();
	if (civ3::set_rect(r, civ3::get_rect(clip).intersect(civ3::get_rect(r))).empty()) return 0;
	civ3::gaddr<uint8_t> at = s->pixel16(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	if (!at) return not_locked;
	const uint32_t w = static_cast<uint32_t>(r->right) - static_cast<uint32_t>(r->left), rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	const uint32_t skip = 2 * (static_cast<uint32_t>(s->pitch) - w);
	const uint16_t was = static_cast<uint16_t>(from), now = static_cast<uint16_t>(to);
	uint32_t row = rows;
	do {
		uint32_t k = w;
		do {
			if (civ3::load<uint16_t>(civ3::raw_bytes(at)) == was) civ3::store<uint16_t>(civ3::raw_bytes(at), now);
			at += 2;
		} while (--k != 0);
		at += static_cast<int32_t>(skip);
	} while (--row != 0);
	s->unlock(1);
	return 0;
}

uint32_t replace_8(Surface* s, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t from, uint32_t to) {
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	r->left = x;
	r->top = y;
	r->right = x + width;
	r->bottom = y + height;
	Rect* clip = s->clip_rect();
	if (civ3::set_rect(r, civ3::get_rect(clip).intersect(civ3::get_rect(r))).empty()) return 0;
	civ3::gaddr<uint8_t> at = s->pixel8(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	if (!at) return not_locked;
	const uint32_t w = static_cast<uint32_t>(r->right) - static_cast<uint32_t>(r->left), rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	const uint32_t skip = static_cast<uint32_t>(s->pitch) - w;
	const uint8_t was = static_cast<uint8_t>(from), now = static_cast<uint8_t>(to);
	uint32_t row = rows;
	do {
		uint32_t k = w;
		do {
			if (civ3::raw_bytes(at)[0] == was) civ3::raw_bytes(at)[0] = now;
			at += 1;
		} while (--k != 0);
		at += static_cast<int32_t>(skip);
	} while (--row != 0);
	s->unlock(1);
	return 0;
}

// Slot 0x5c: the 8-bit pixels of `rect` within the clip through `table`, of
// 256 bytes; a surface of another size is left.
uint32_t remap(Surface* s, Rect* rect, civ3::gaddr<const uint8_t> table) {
	if (s->format()->bits != 8) return 0;
	return remap_8(s, rect->left, rect->top, rect->right, rect->bottom, table);
}

uint32_t remap_8(Surface* s, int32_t left, int32_t top, int32_t right, int32_t bottom, civ3::gaddr<const uint8_t> table) {
	if (!table) return no_argument;
	Rect r_storage{};
	Rect* r = civ3::local_view<Rect>(r_storage);
	r->left = left;
	r->top = top;
	r->right = right;
	r->bottom = bottom;
	Rect* clip = s->clip_rect();
	if (civ3::set_rect(r, civ3::get_rect(r).intersect(civ3::get_rect(clip))).empty()) return 0;
	const uint32_t width = static_cast<uint32_t>(r->right) - static_cast<uint32_t>(r->left), rows = static_cast<uint32_t>(r->bottom) - static_cast<uint32_t>(r->top);
	const uint32_t skip = s->get_pitch() - width;
	civ3::gaddr<uint8_t> at = s->pixel(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top)).as<uint8_t>();
	if (!at) return not_locked;
	uint32_t row = rows;
	do {
		uint32_t k = width;
		do {
			const uint8_t index = civ3::raw_bytes(at)[0];
			civ3::raw_bytes(at)[0] = civ3::raw_bytes(table)[index];
			at += 1;
		} while (--k != 0);
		at += static_cast<int32_t>(skip);
	} while (--row != 0);
	s->unlock(1);
	return 0;
}

namespace {

// Slot 0x84: a sprite on the stack, where the original's frame
// has it, that has the surface's pixels, locked, its size and pitch, its
// palette and its clear colour as the key; `blit` draws it with the
// surface's palette (slot 0xe8), and then the sprite gives the pixels back
// (they are not its own to free) and is destroyed.
template <class Blit> uint32_t through_sprite(Surface* s, Blit blit) {
	Sprite sprite_storage{};
	Sprite* sprite = civ3::local_view<Sprite>(sprite_storage);
	sprite::construct(sprite, nullptr);
	sprite->bits = s->bits;
	sprite->pixels = s->lock_pixels();
	sprite->flags = 0;
	sprite->pitch = s->pitch;
	sprite->width = static_cast<int32_t>(s->get_width());
	sprite->height = static_cast<int32_t>(s->get_height());
	sprite->palette = s->palette;
	sprite->key = static_cast<int32_t>(s->clear_colour);
	Palette* palette = s->get_palette();
	const uint32_t result = blit(sprite, palette);
	s->unlock(1);
	sprite->pixels = nullptr;
	sprite::destruct(sprite);
	return result;
}

} // namespace

// Slot 0x84: the surface drawn onto `onto` with its top left corner at (x,
// y), but where it has its clear colour (sprite slot 0x44's draw).
uint32_t draw(Surface* s, Surface* onto, int32_t x, int32_t y) {
	return through_sprite(s, [&](Sprite* sprite, Palette* palette) {
		return jgl::sprite::draw(sprite, onto, x, y, palette);
	});
}

} // namespace jgl::surface

