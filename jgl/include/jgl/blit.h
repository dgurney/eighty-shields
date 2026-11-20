// What jgl.dll's sprite blits share (jgl/sprite_draw.cpp): the sprites'
// scale, the ratios their originals compute from it on the x87, the
// rectangle on the surface, and the walk over the sprite's pixels for each
// pixel of the clipped rectangle, unscaled or in 16.16 fixed point, as the
// originals make them, their quirks included.
//
// The scale is x and y over the unit (jgl::globals::sprite_scale_*): a blit
// whose x and y are as large as the unit is unscaled, and below 0 mirrors.
// The originals' mirrored walks are not mirror images: vertically they start
// at the rectangle's first row and go up (unscaled), or step down past it
// (scaled), and both mirrored scaled walks go on the wrong side; the
// sessions never mirror (sprite_draw_scaled and the other exe callers pass
// a scale above 0), and the walks here are the originals' all the same.
#pragma once

#include "platform/guest_rect.h"
#include "jgl/sprite.h"

#include <cstdint>

namespace jgl::blit {

// The original's cdq; xor; sub, which leaves INT32_MIN as it is.
inline int32_t magnitude(int32_t v) { return v < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(v)) : v; }

struct Scale {
	int32_t x, y, unit;

	explicit Scale(const rc::Cpu& c)
	    : x(static_cast<int32_t>(rc::rd32(c.mem, globals::sprite_scale_x))),
	      y(static_cast<int32_t>(rc::rd32(c.mem, globals::sprite_scale_y))),
	      unit(static_cast<int32_t>(rc::rd32(c.mem, globals::sprite_scale_unit))) {}

	bool unscaled() const { return magnitude(x) == magnitude(unit) && magnitude(y) == magnitude(unit); }
};

// The scale's ratios, x and y over the unit, which the originals compute on
// the x87 at its precision and keep as floats: here as the bytes a float
// store leaves, so that loading one gives what loading the original's gives.
struct Ratios {
	uint8_t x[4], y[4];

	// The originals' fild unit; fild |x|; fdiv st, st(1); fstp x; fild |y|;
	// fdiv st, st(1); fstp y; fstp st(0), on the guest's x87.
	Ratios(rc::Cpu& c, const Scale& s) {
		rc::fpush(c, static_cast<double>(s.unit));
		rc::fpush(c, static_cast<double>(magnitude(s.x)));
		rc::farith(c, 0, FST(1), '/', false);
		rc::wrf32(x, 0, static_cast<float>(FST(0)));
		rc::fpop(c);
		rc::fpush(c, static_cast<double>(magnitude(s.y)));
		rc::farith(c, 0, FST(1), '/', false);
		rc::wrf32(y, 0, static_cast<float>(FST(0)));
		rc::fpop(c);
		rc::fpop(c);
	}
};

// MSVC's _ftol (jgl's 0x1004d9ec): ST(0) truncated and popped; its low dword.
inline uint32_t ftol(rc::Cpu& c) {
	const int64_t r = rc::fist_trunc<int64_t>(c, FST(0));
	rc::fpop(c);
	return static_cast<uint32_t>(r);
}

inline uint32_t call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}
// The same from below a local at `depth` under the entry esp: a call while
// such a local is live must be made from there, or what the callee pushes,
// and its own locals below its esp, overwrite the local.
inline uint32_t call_at(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t slot,
                        std::initializer_list<uint32_t> args = {}) {
	return civ3::virtual_at(c, depth, self, slot, args);
}

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The sprite's rectangle on the surface, at `at` in guest memory, clipped
// to the surface's clip with IntersectRect from `depth` below the entry esp:
// whether anything is left.
inline bool clip(rc::Cpu& c, Surface surface, Rect r, uint32_t depth) {
	const uint32_t clip = call_at(c, depth, surface.addr, surface_slot::clip);
	return civ3::platform_at<platform::rect::intersect>(c, depth, r.addr, r.addr, clip) != 0;
}

// The walk over an 8-bit sprite onto a 16-bit surface, from the scale's
// test on: `pixel(from, to)` draws the sprite's pixel at `from` onto the
// surface's at `to`. The rectangle is the local at `depth` below the entry
// esp, where the original's frame has it. `from_pitch` and `to_pitch` are
// the sprite's and the surface's pitches as the original read them first.
template <class Pixel>
uint32_t walk_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, const Scale& s,
                      const Ratios& ratios, uint32_t from_pitch, uint32_t to_pitch, uint32_t depth, Pixel pixel) {
	const Rect r(c, c.esp - depth);
	if (s.unscaled()) {
		r.left() = x;
		r.top() = y;
		r.right() = static_cast<int32_t>(u32(sprite.width()) + u32(x));
		r.bottom() = static_cast<int32_t>(u32(sprite.height()) + u32(y));
		if (!clip(c, surface, r, depth)) {
			call_at(c, depth, surface.addr, surface_slot::unlock, {1});
			return 0;
		}
		const uint32_t left = u32(r.left()), top = u32(r.top());
		uint32_t from = (top - u32(y)) * from_pitch - u32(x) + left + sprite.pixels().get();
		uint32_t to = call_at(c, depth, surface.addr, surface_slot::bits16) + 2 * (to_pitch * top + left);
		const uint32_t rows = u32(r.bottom()) - top, width = u32(r.right()) - left;
		// The step along a row and to the next one, as each mirroring has it.
		const uint32_t step = s.x < 0 ? ~0u : 1u;
		const uint32_t next = s.y < 0 ? 0u - (from_pitch + step * width) : from_pitch - step * width;
		const uint32_t to_next = 2 * (to_pitch - width);
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += step, to += 2) pixel(from, to);
			from += next;
			to += to_next;
		}
		call_at(c, depth, surface.addr, surface_slot::unlock, {2});
		return 0;
	}
	// Scaled: the rectangle from the ratios, and with them truncated, offset.
	rc::fpush(c, rc::ldf32(ratios.y, 0));
	const uint32_t top = u32(y) + ftol(c);
	rc::fpush(c, rc::ldf32(ratios.x, 0));
	const uint32_t left = u32(x) + ftol(c);
	rc::fpush(c, static_cast<double>(sprite.width().get()));
	rc::farith(c, 0, rc::ldf32(ratios.x, 0), '*', false);
	const uint32_t right = left + ftol(c);
	rc::fpush(c, static_cast<double>(sprite.height().get()));
	rc::farith(c, 0, rc::ldf32(ratios.y, 0), '*', false);
	const uint32_t bottom = top + ftol(c);
	r.left() = static_cast<int32_t>(left);
	r.top() = static_cast<int32_t>(top);
	r.right() = static_cast<int32_t>(right);
	r.bottom() = static_cast<int32_t>(bottom);
	if (!clip(c, surface, r, depth)) {
		call_at(c, depth, surface.addr, surface_slot::unlock, {1});
		return 0;
	}
	const uint32_t to_left = u32(r.left()), to_top = u32(r.top());
	uint32_t to = call_at(c, depth, surface.addr, surface_slot::bits16) + 2 * (to_pitch * to_top + to_left);
	const uint32_t to_next = 2 * (call_at(c, depth, surface.addr, surface_slot::pitch) - (u32(r.right()) - to_left));
	const uint32_t width = u32(r.right()) - to_left;
	uint32_t rows = u32(r.bottom()) - to_top;
	// The steps through the sprite for each pixel and row of the surface,
	// in 16.16 fixed point: the unit over each magnitude, as idiv makes
	// them.
	const auto step_of = [&](int32_t scale) {
		const int32_t n = static_cast<int32_t>(u32(s.unit) << 16), d = magnitude(scale);
		if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error(c, "a sprite's blit");
		return u32(n / d);
	};
	const uint32_t step_x = step_of(s.x);
	const uint32_t step_y = step_of(s.y);
	// Where the clipped rectangle starts in the sprite, and the sprite's
	// pixels a row takes, as fractions whose low halves stay the fraction.
	const uint32_t start_y = (to_top - top) * step_y, start_x = (to_left - left) * step_x;
	const uint32_t row_span = (step_x * width + (start_x & 0xffff)) >> 16;
	const uint32_t whole_y = start_y >> 16 & 0xffff, whole_x = start_x >> 16 & 0xffff;
	const uint32_t rows_y = step_y >> 16 & 0xffff, step_whole_x = step_x >> 16 & 0xffff;
	const uint32_t pixels = sprite.pixels().get(), height = u32(sprite.height()), sprite_width = u32(sprite.width());
	uint32_t from, next;
	if (s.x >= 0 && s.y >= 0) {
		from = pixels + whole_y * from_pitch + whole_x;
		next = (rows_y - 1) * from_pitch + (from_pitch - row_span);
	} else if (s.x >= 0) {
		from = pixels + (height - whole_y - 1) * from_pitch + whole_x;
		next = rows_y * from_pitch + row_span;
	} else if (s.y >= 0) {
		from = pixels + whole_y * from_pitch - whole_x + sprite_width - 1;
		next = rows_y * from_pitch + row_span;
	} else {
		from = pixels + (height - whole_y - 1) * from_pitch - whole_x + sprite_width - 1;
		next = rows_y * from_pitch - row_span;
	}
	// A row whose fraction carries steps one more row of the sprite.
	const uint32_t next_carry = next + from_pitch;
	const bool backwards = s.x < 0;
	// The fractions, y's in the upper half and x's in the lower, and the
	// count of a row's pixels in the upper half of the x step, as the
	// original's registers hold them: its loop ends when that goes below 0.
	uint32_t fractions = start_y << 16 | (start_x & 0xffff);
	const uint32_t count = (width - 1) << 16;
	do {
		uint32_t counter = count | (step_x & 0xffff);
		uint32_t fx = start_x & 0xffff;
		do {
			pixel(from, to);
			fx += counter & 0xffff;
			const uint32_t carry = fx >> 16;
			fx &= 0xffff;
			from = backwards ? from - step_whole_x - carry : from + step_whole_x + carry;
			to += 2;
			counter -= 0x10000;
		} while (static_cast<int32_t>(counter) >= 0);
		fractions = (fractions & 0xffff0000) | fx;
		to += to_next;
		const uint32_t before = fractions;
		fractions += step_y << 16;
		from += fractions < before ? next_carry : next;
	} while (--rows != 0);
	call_at(c, depth, surface.addr, surface_slot::unlock, {2});
	return 0;
}

// The RGB555 pixel that is `sixteenths` of `from` and the rest of `onto`, in
// each channel rounded down; bit 15 of either is dropped. jgl.dll's 15
// translucent kernels (0x10015f90 to 0x100242cf) do this with shifts and
// masks, one kernel for each number of sixteenths, and give this pixel for
// every pair of 16-bit pixels: their instructions, run over all 2^32 pairs,
// and this function agree.
inline uint16_t blend_555(uint32_t sixteenths, uint32_t from, uint32_t onto) {
	const auto channel = [&](uint32_t shift) {
		return (sixteenths * (from >> shift & 0x1f) + (16 - sixteenths) * (onto >> shift & 0x1f)) >> 4 << shift;
	};
	return static_cast<uint16_t>(channel(10) | channel(5) | channel(0));
}

// The same walk onto an 8-bit surface (0x10036cc0's and the other 8-to-8
// blits'), whose pixels are bytes: the surface's 8-bit pixels (its slot
// 0x18), and its rows' skips in bytes. Its originals reach their two row
// steps through the pointers at 0x1006c118 and 0x1006c11c, where the 16-bit
// walk's are at 0x1006c108 and 0x1006c10c; the steps are the same.
template <class Pixel>
uint32_t walk_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, const Scale& s,
                     const Ratios& ratios, uint32_t from_pitch, uint32_t to_pitch, uint32_t depth, Pixel pixel) {
	const Rect r(c, c.esp - depth);
	if (s.unscaled()) {
		r.left() = x;
		r.top() = y;
		r.right() = static_cast<int32_t>(u32(sprite.width()) + u32(x));
		r.bottom() = static_cast<int32_t>(u32(sprite.height()) + u32(y));
		if (!clip(c, surface, r, depth)) {
			call_at(c, depth, surface.addr, surface_slot::unlock, {1});
			return 0;
		}
		const uint32_t left = u32(r.left()), top = u32(r.top());
		uint32_t from = (top - u32(y)) * from_pitch - u32(x) + left + sprite.pixels().get();
		uint32_t to = call_at(c, depth, surface.addr, surface_slot::bits8) + to_pitch * top + left;
		const uint32_t rows = u32(r.bottom()) - top, width = u32(r.right()) - left;
		const uint32_t step = s.x < 0 ? ~0u : 1u;
		const uint32_t next = s.y < 0 ? 0u - (from_pitch + step * width) : from_pitch - step * width;
		const uint32_t to_next = to_pitch - width;
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += step, ++to) pixel(from, to);
			from += next;
			to += to_next;
		}
		call_at(c, depth, surface.addr, surface_slot::unlock, {2});
		return 0;
	}
	rc::fpush(c, rc::ldf32(ratios.y, 0));
	const uint32_t top = u32(y) + ftol(c);
	rc::fpush(c, rc::ldf32(ratios.x, 0));
	const uint32_t left = u32(x) + ftol(c);
	rc::fpush(c, static_cast<double>(sprite.width().get()));
	rc::farith(c, 0, rc::ldf32(ratios.x, 0), '*', false);
	const uint32_t right = left + ftol(c);
	rc::fpush(c, static_cast<double>(sprite.height().get()));
	rc::farith(c, 0, rc::ldf32(ratios.y, 0), '*', false);
	const uint32_t bottom = top + ftol(c);
	r.left() = static_cast<int32_t>(left);
	r.top() = static_cast<int32_t>(top);
	r.right() = static_cast<int32_t>(right);
	r.bottom() = static_cast<int32_t>(bottom);
	if (!clip(c, surface, r, depth)) {
		call_at(c, depth, surface.addr, surface_slot::unlock, {1});
		return 0;
	}
	const uint32_t to_left = u32(r.left()), to_top = u32(r.top());
	uint32_t to = call_at(c, depth, surface.addr, surface_slot::bits8) + to_pitch * to_top + to_left;
	const uint32_t to_next = call_at(c, depth, surface.addr, surface_slot::pitch) - (u32(r.right()) - to_left);
	const uint32_t width = u32(r.right()) - to_left;
	uint32_t rows = u32(r.bottom()) - to_top;
	const auto step_of = [&](int32_t scale) {
		const int32_t n = static_cast<int32_t>(u32(s.unit) << 16), d = magnitude(scale);
		if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error(c, "a sprite's blit");
		return u32(n / d);
	};
	const uint32_t step_x = step_of(s.x);
	const uint32_t step_y = step_of(s.y);
	const uint32_t start_y = (to_top - top) * step_y, start_x = (to_left - left) * step_x;
	const uint32_t row_span = (step_x * width + (start_x & 0xffff)) >> 16;
	const uint32_t whole_y = start_y >> 16 & 0xffff, whole_x = start_x >> 16 & 0xffff;
	const uint32_t rows_y = step_y >> 16 & 0xffff, step_whole_x = step_x >> 16 & 0xffff;
	const uint32_t pixels = sprite.pixels().get(), height = u32(sprite.height()), sprite_width = u32(sprite.width());
	uint32_t from, next;
	if (s.x >= 0 && s.y >= 0) {
		from = pixels + whole_y * from_pitch + whole_x;
		next = (rows_y - 1) * from_pitch + (from_pitch - row_span);
	} else if (s.x >= 0) {
		from = pixels + (height - whole_y - 1) * from_pitch + whole_x;
		next = rows_y * from_pitch + row_span;
	} else if (s.y >= 0) {
		from = pixels + whole_y * from_pitch - whole_x + sprite_width - 1;
		next = rows_y * from_pitch + row_span;
	} else {
		from = pixels + (height - whole_y - 1) * from_pitch - whole_x + sprite_width - 1;
		next = rows_y * from_pitch - row_span;
	}
	const uint32_t next_carry = next + from_pitch;
	const bool backwards = s.x < 0;
	uint32_t fractions = start_y << 16 | (start_x & 0xffff);
	const uint32_t count = (width - 1) << 16;
	do {
		uint32_t counter = count | (step_x & 0xffff);
		uint32_t fx = start_x & 0xffff;
		do {
			pixel(from, to);
			fx += counter & 0xffff;
			const uint32_t carry = fx >> 16;
			fx &= 0xffff;
			from = backwards ? from - step_whole_x - carry : from + step_whole_x + carry;
			++to;
			counter -= 0x10000;
		} while (static_cast<int32_t>(counter) >= 0);
		fractions = (fractions & 0xffff0000) | fx;
		to += to_next;
		const uint32_t before = fractions;
		fractions += step_y << 16;
		from += fractions < before ? next_carry : next;
	} while (--rows != 0);
	call_at(c, depth, surface.addr, surface_slot::unlock, {2});
	return 0;
}

} // namespace jgl::blit
