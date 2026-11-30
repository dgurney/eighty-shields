// Shared sprite blit helpers: scale ratios, clipping, and unscaled / 16.16
// fixed-point pixel walks matching jgl.dll's original behavior (mirrored quirks included).
#pragma once

#include "civ3/engine/rectangle.h"
#include "jgl/state.h"
#include "civ3/guest/frame.h"
#include "civ3/raw.h"
#include "jgl/sprite.h"

#include <cstdint>

namespace jgl::blit {

using civ3::gaddr;

// Matches x86 cdq/xor/sub abs, which leaves INT32_MIN unchanged.

struct Scale {
	int32_t x, y, unit;

	explicit Scale()
	    : x(sprite_scale_x()),
	      y(sprite_scale_y()),
	      unit(sprite_scale_unit()) {}

	bool unscaled() const { return civ3::wrapping_abs(x) == civ3::wrapping_abs(unit) && civ3::wrapping_abs(y) == civ3::wrapping_abs(unit); }
};

struct Ratios {
	float x, y;

	explicit Ratios(const Scale& s)
	    : x(static_cast<float>(static_cast<double>(civ3::wrapping_abs(s.x)) / static_cast<double>(s.unit))),
	      y(static_cast<float>(static_cast<double>(civ3::wrapping_abs(s.y)) / static_cast<double>(s.unit))) {}
};

// MSVC _ftol (0x1004d9ec).
inline uint32_t ftol(double v) { return static_cast<uint32_t>(civ3::ftol(v)); }

inline bool clip(Surface* surface, Rect* r) {
	Rect* clip = surface->clip_rect();
	return !civ3::set_rect(r, civ3::get_rect(r).intersect(civ3::get_rect(clip))).empty();
}

// Walk an 8-bit sprite onto a 16-bit surface, invoking pixel(from, to) per clipped pixel.
template <class Pixel>
uint32_t walk_8_to_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const Scale& s, const Ratios& ratios, uint32_t from_pitch, uint32_t to_pitch, Pixel pixel) {
	Rect rect_storage{};
	Rect* r = civ3::local_view<Rect>(rect_storage);
	if (s.unscaled()) {
		r->left = x;
		r->top = y;
		r->right = static_cast<int32_t>(static_cast<uint32_t>(sprite->width) + static_cast<uint32_t>(x));
		r->bottom = static_cast<int32_t>(static_cast<uint32_t>(sprite->height) + static_cast<uint32_t>(y));
		if (!clip(surface, r)) {
			surface->unlock(1);
			return 0;
		}
		const uint32_t left = static_cast<uint32_t>(r->left), top = static_cast<uint32_t>(r->top);
		// Byte pointers, as the original steps through both in bytes.
		gaddr<uint8_t> from = sprite->pixels.as<uint8_t>() + static_cast<int32_t>(((top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left));
		gaddr<uint8_t> to = surface->bits16().as<uint8_t>() + static_cast<int32_t>(2 * (to_pitch * top + left));
		const uint32_t rows = static_cast<uint32_t>(r->bottom) - top, width = static_cast<uint32_t>(r->right) - left;
		// The step along a row and to the next one, as each mirroring has it.
		const uint32_t step = s.x < 0 ? ~0u : 1u;
		const uint32_t next = s.y < 0 ? 0u - (from_pitch + step * width) : from_pitch - step * width;
		const uint32_t to_next = 2 * (to_pitch - width);
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += static_cast<int32_t>(step), to += 2) pixel(from, to);
			from += static_cast<int32_t>(next);
			to += static_cast<int32_t>(to_next);
		}
		surface->unlock(2);
		return 0;
	}
	// Scaled: the rectangle from the ratios, and with them truncated, offset.
	const uint32_t top = static_cast<uint32_t>(y) + ftol(ratios.y);
	const uint32_t left = static_cast<uint32_t>(x) + ftol(ratios.x);
	const uint32_t right = left + ftol(static_cast<double>(sprite->width) * ratios.x);
	const uint32_t bottom = top + ftol(static_cast<double>(sprite->height) * ratios.y);
	r->left = static_cast<int32_t>(left);
	r->top = static_cast<int32_t>(top);
	r->right = static_cast<int32_t>(right);
	r->bottom = static_cast<int32_t>(bottom);
	if (!clip(surface, r)) {
		surface->unlock(1);
		return 0;
	}
	const uint32_t to_left = static_cast<uint32_t>(r->left), to_top = static_cast<uint32_t>(r->top);
	gaddr<uint8_t> to = surface->bits16().as<uint8_t>() + static_cast<int32_t>(2 * (to_pitch * to_top + to_left));
	const uint32_t to_next = 2 * (surface->get_pitch() - (static_cast<uint32_t>(r->right) - to_left));
	const uint32_t width = static_cast<uint32_t>(r->right) - to_left;
	uint32_t rows = static_cast<uint32_t>(r->bottom) - to_top;
	// The steps through the sprite for each pixel and row of the surface,
	// in 16.16 fixed point: the unit over each magnitude, as idiv makes
	// them.
	const auto step_of = [&](int32_t scale) {
		const int32_t n = static_cast<int32_t>(static_cast<uint32_t>(s.unit) << 16), d = civ3::wrapping_abs(scale);
		if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error("a sprite's blit");
		return static_cast<uint32_t>(n / d);
	};
	const uint32_t step_x = step_of(s.x);
	const uint32_t step_y = step_of(s.y);
	// Where the clipped rectangle starts in the sprite, and the sprite's
	// pixels a row takes, as fractions whose low halves stay the fraction.
	const uint32_t start_y = (to_top - top) * step_y, start_x = (to_left - left) * step_x;
	const uint32_t row_span = (step_x * width + (start_x & 0xffff)) >> 16;
	const uint32_t whole_y = start_y >> 16 & 0xffff, whole_x = start_x >> 16 & 0xffff;
	const uint32_t rows_y = step_y >> 16 & 0xffff, step_whole_x = step_x >> 16 & 0xffff;
	const gaddr<uint8_t> pixels = sprite->pixels.as<uint8_t>();
	const uint32_t height = static_cast<uint32_t>(sprite->height), sprite_width = static_cast<uint32_t>(sprite->width);
	gaddr<uint8_t> from;
	uint32_t next;
	if (s.x >= 0 && s.y >= 0) {
		from = pixels + static_cast<int32_t>((whole_y * from_pitch + whole_x));
		next = (rows_y - 1) * from_pitch + (from_pitch - row_span);
	} else if (s.x >= 0) {
		from = pixels + static_cast<int32_t>(((height - whole_y - 1) * from_pitch + whole_x));
		next = rows_y * from_pitch + row_span;
	} else if (s.y >= 0) {
		from = pixels + static_cast<int32_t>((whole_y * from_pitch - whole_x + sprite_width - 1));
		next = rows_y * from_pitch + row_span;
	} else {
		from = pixels + static_cast<int32_t>(((height - whole_y - 1) * from_pitch - whole_x + sprite_width - 1));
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
			from = backwards ? from - static_cast<int32_t>((step_whole_x + carry)) : from + static_cast<int32_t>((step_whole_x + carry));
			to += 2;
			counter -= 0x10000;
		} while (static_cast<int32_t>(counter) >= 0);
		fractions = (fractions & 0xffff0000) | fx;
		to += static_cast<int32_t>(to_next);
		const uint32_t before = fractions;
		fractions += step_y << 16;
		from += static_cast<int32_t>(fractions < before ? next_carry : next);
	} while (--rows != 0);
	surface->unlock(2);
	return 0;
}

// Blend RGB555 pixels by `sixteenths`/16, matching jgl.dll's 15 translucent kernels (0x10015f90..0x100242cf).
inline uint16_t blend_555(uint32_t sixteenths, uint32_t from, uint32_t onto) {
	const auto channel = [&](uint32_t shift) {
		return (sixteenths * (from >> shift & 0x1f) + (16 - sixteenths) * (onto >> shift & 0x1f)) >> 4 << shift;
	};
	return static_cast<uint16_t>(channel(10) | channel(5) | channel(0));
}

// Walk an 8-bit sprite onto an 8-bit surface (0x10036cc0).
template <class Pixel>
uint32_t walk_8_to_8(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const Scale& s, const Ratios& ratios, uint32_t from_pitch, uint32_t to_pitch, Pixel pixel) {
	Rect rect_storage{};
	Rect* r = civ3::local_view<Rect>(rect_storage);
	if (s.unscaled()) {
		r->left = x;
		r->top = y;
		r->right = static_cast<int32_t>(static_cast<uint32_t>(sprite->width) + static_cast<uint32_t>(x));
		r->bottom = static_cast<int32_t>(static_cast<uint32_t>(sprite->height) + static_cast<uint32_t>(y));
		if (!clip(surface, r)) {
			surface->unlock(1);
			return 0;
		}
		const uint32_t left = static_cast<uint32_t>(r->left), top = static_cast<uint32_t>(r->top);
		gaddr<uint8_t> from = sprite->pixels.as<uint8_t>() + static_cast<int32_t>(((top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left));
		gaddr<uint8_t> to = surface->bits8() + static_cast<int32_t>((to_pitch * top + left));
		const uint32_t rows = static_cast<uint32_t>(r->bottom) - top, width = static_cast<uint32_t>(r->right) - left;
		const uint32_t step = s.x < 0 ? ~0u : 1u;
		const uint32_t next = s.y < 0 ? 0u - (from_pitch + step * width) : from_pitch - step * width;
		const uint32_t to_next = to_pitch - width;
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += static_cast<int32_t>(step), to += 1) pixel(from, to);
			from += static_cast<int32_t>(next);
			to += static_cast<int32_t>(to_next);
		}
		surface->unlock(2);
		return 0;
	}
	const uint32_t top = static_cast<uint32_t>(y) + ftol(ratios.y);
	const uint32_t left = static_cast<uint32_t>(x) + ftol(ratios.x);
	const uint32_t right = left + ftol(static_cast<double>(sprite->width) * ratios.x);
	const uint32_t bottom = top + ftol(static_cast<double>(sprite->height) * ratios.y);
	r->left = static_cast<int32_t>(left);
	r->top = static_cast<int32_t>(top);
	r->right = static_cast<int32_t>(right);
	r->bottom = static_cast<int32_t>(bottom);
	if (!clip(surface, r)) {
		surface->unlock(1);
		return 0;
	}
	const uint32_t to_left = static_cast<uint32_t>(r->left), to_top = static_cast<uint32_t>(r->top);
	gaddr<uint8_t> to = surface->bits8() + static_cast<int32_t>((to_pitch * to_top + to_left));
	const uint32_t to_next = surface->get_pitch() - (static_cast<uint32_t>(r->right) - to_left);
	const uint32_t width = static_cast<uint32_t>(r->right) - to_left;
	uint32_t rows = static_cast<uint32_t>(r->bottom) - to_top;
	const auto step_of = [&](int32_t scale) {
		const int32_t n = static_cast<int32_t>(static_cast<uint32_t>(s.unit) << 16), d = civ3::wrapping_abs(scale);
		if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error("a sprite's blit");
		return static_cast<uint32_t>(n / d);
	};
	const uint32_t step_x = step_of(s.x);
	const uint32_t step_y = step_of(s.y);
	const uint32_t start_y = (to_top - top) * step_y, start_x = (to_left - left) * step_x;
	const uint32_t row_span = (step_x * width + (start_x & 0xffff)) >> 16;
	const uint32_t whole_y = start_y >> 16 & 0xffff, whole_x = start_x >> 16 & 0xffff;
	const uint32_t rows_y = step_y >> 16 & 0xffff, step_whole_x = step_x >> 16 & 0xffff;
	const gaddr<uint8_t> pixels = sprite->pixels.as<uint8_t>();
	const uint32_t height = static_cast<uint32_t>(sprite->height), sprite_width = static_cast<uint32_t>(sprite->width);
	gaddr<uint8_t> from;
	uint32_t next;
	if (s.x >= 0 && s.y >= 0) {
		from = pixels + static_cast<int32_t>((whole_y * from_pitch + whole_x));
		next = (rows_y - 1) * from_pitch + (from_pitch - row_span);
	} else if (s.x >= 0) {
		from = pixels + static_cast<int32_t>(((height - whole_y - 1) * from_pitch + whole_x));
		next = rows_y * from_pitch + row_span;
	} else if (s.y >= 0) {
		from = pixels + static_cast<int32_t>((whole_y * from_pitch - whole_x + sprite_width - 1));
		next = rows_y * from_pitch + row_span;
	} else {
		from = pixels + static_cast<int32_t>(((height - whole_y - 1) * from_pitch - whole_x + sprite_width - 1));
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
			from = backwards ? from - static_cast<int32_t>((step_whole_x + carry)) : from + static_cast<int32_t>((step_whole_x + carry));
			to += 1;
			counter -= 0x10000;
		} while (static_cast<int32_t>(counter) >= 0);
		fractions = (fractions & 0xffff0000) | fx;
		to += static_cast<int32_t>(to_next);
		const uint32_t before = fractions;
		fractions += step_y << 16;
		from += static_cast<int32_t>(fractions < before ? next_carry : next);
	} while (--rows != 0);
	surface->unlock(2);
	return 0;
}

} // namespace jgl::blit
