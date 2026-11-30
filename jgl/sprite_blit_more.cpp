// 8-to-8 sprite draws and alpha/masked/blended sprite slots (0x50, 0x58, 0x88, 0x8c).

#include "civ3/engine/flc.h"
#include "jgl/blit.h"
#include "jgl/state.h"
#include "jgl/sprite.h"

namespace jgl::sprite {

namespace {

constexpr uint32_t ok = 0;
constexpr uint32_t bad_format = 1;
constexpr uint32_t no_pixels = 3;
constexpr uint32_t no_palette = 0x10;
constexpr uint32_t bad_bits = 0x17;
constexpr uint32_t past_end = 0x1b;

// The key colour of 16-bit surfaces, RGB555 magenta, which the blended
// draws read as where `onto` shows `under`.
constexpr uint16_t magenta = 0x7c1f;

// The sprite's palette, or the global holder's, which the originals take
// without asking whether there is a holder.
Palette* palette_of(Sprite* sprite) {
	Palette* own = sprite->palette;
	return own ? own : global_palette_holder()->jgl_palette;
}

// The palette's table of 16-bit pixels of the surface's format, which is
// RGB555 (SurfaceFormat): the originals' error for another format is left
// out.
uint16_t* table_of(Palette* palette) { return palette->rgb555_table(); }

bool clipped(Sprite* sprite, Surface* surface, Rect* r, int32_t x, int32_t y) {
	r->left = x;
	r->top = y;
	r->right = static_cast<int32_t>(static_cast<uint32_t>(sprite->width) + static_cast<uint32_t>(x));
	r->bottom = static_cast<int32_t>(static_cast<uint32_t>(sprite->height) + static_cast<uint32_t>(y));
	return blit::clip(surface, r);
}

// Below 0xe0: palette lookup; 0xe0..0xef -> shade levels 0xf..0x1e,
// 0xf0..0xfe -> levels 0..0xe over `to` (or `under` where `to` is magenta).
void blend(uint32_t index, uint16_t* table, const uint16_t* shades, uint8_t* under, uint8_t* to) {
	if (index < 0xe0) {
		civ3::store<uint16_t>(civ3::raw_bytes(to), civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * index));
		return;
	}
	const uint32_t level = index < 0xf0 ? index - 0xd1 : index - 0xf0;
	const uint16_t there = civ3::load<uint16_t>(civ3::raw_bytes(to));
	const uint32_t pixel = there == magenta ? civ3::load<uint16_t>(civ3::raw_bytes(under)) : there;
	civ3::store<uint16_t>(civ3::raw_bytes(to), civ3::load<uint16_t>(civ3::raw_bytes(shades) + 2 * (level << 15 | pixel)));
}

// An 8-bit sprite onto an 8-bit surface: its indices below `transparent`.
uint32_t draw_8_to_8_from(Sprite* sprite, Surface* surface, int32_t x, int32_t y, uint32_t transparent) {
	if (!sprite->pixels || !surface || !surface->lock_pixels()) return no_pixels;
	const blit::Scale scale;
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = surface->get_pitch();
	return blit::walk_8_to_8(sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, [&](uint8_t* from, uint8_t* to) {
		                         const uint8_t index = civ3::raw_bytes(from)[0];
		                         if (index < transparent) civ3::raw_bytes(to)[0] = index;
	                         });
}

} // namespace

} // namespace jgl::sprite

// An 8-bit sprite onto an 8-bit surface, but its indices 0xfe and 0xff.
uint32_t jgl::Sprite::draw_8_to_8(Surface* surface, int32_t x, int32_t y) {
	Sprite* sprite = this;
	return sprite::draw_8_to_8_from(sprite, surface, x, y, 0xfe);
}

// The same but for its index 0xff alone (sprite slot 0x5c's).
uint32_t jgl::Sprite::draw_direct_8_to_8(Surface* surface, int32_t x, int32_t y) {
	Sprite* sprite = this;
	return sprite::draw_8_to_8_from(sprite, surface, x, y, 0xff);
}

// Scaled, the original loads `colour` into al and then clears eax before
// each row, so its scaled walks draw the shape in index 0.
uint32_t jgl::Sprite::draw_keyed_8_to_8(Surface* surface, int32_t x, int32_t y, uint8_t colour) {
	Sprite* sprite = this;
	if (!sprite->pixels || !surface || !surface->lock_pixels()) return sprite::no_pixels;
	const blit::Scale scale;
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = surface->get_pitch();
	const uint8_t drawn = scale.unscaled() ? colour : 0;
	return blit::walk_8_to_8(sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, [&](uint8_t* from, uint8_t* to) {
		                         if (civ3::raw_bytes(from)[0] < 0xfe) civ3::raw_bytes(to)[0] = drawn;
	                         });
}

// Sprite slot 0x50: an 8-bit sprite and an 8-bit alpha sprite of its size
// onto a 16-bit surface. The palette is the sprite's for the draw alone.
uint32_t jgl::Sprite::do_draw_alpha(Sprite* alpha, Surface* under, Surface* onto, int32_t x, int32_t y, Palette* palette) {
	Sprite* sprite = this;
	if (under->format()->bits != 16) return sprite::bad_bits;
	if (sprite->bit_depth() != 8) return sprite::bad_bits;
	if (alpha->bit_depth() != 8) return sprite::bad_bits;
	Palette* own(sprite->palette);
	if (palette) sprite->palette = static_cast<Palette*>(palette);
	const uint32_t result = sprite->Sprite::draw_alpha_8_to_16(alpha, under, onto, x, y);
	sprite->palette = own;
	return result;
}

// Sprite slot 0x58: unclipped blend onto 16-bit surface through 8-bit `mask`,
// stopping with 0x1b past the surface end (original never unlocks surface.pixel).
uint32_t jgl::Sprite::do_draw_masked(Sprite* mask, Surface* surface, int32_t x, int32_t y, Palette* palette) {
	Sprite* sprite = this;
	const uint32_t height = surface->get_height();
	const uint32_t area = height * surface->get_width();
	const uint32_t last = area - surface->get_width() * static_cast<uint32_t>(y) - static_cast<uint32_t>(x);
	if (surface->format()->bits != 16) return sprite::bad_bits;
	if (sprite->bit_depth() != 8) return sprite::bad_bits;
	if (mask->bit_depth() != 8) return sprite::bad_bits;
	const uint32_t skip = surface->get_width() - static_cast<uint32_t>(sprite->width);
	uint8_t* const pixels = sprite->pixel_data();
	uint8_t* const through = mask->pixel_data();
	uint8_t* const to = surface->pixel(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	Palette* own(sprite->palette);
	if (palette) sprite->palette = static_cast<Palette*>(palette);
	const auto pixel = [](uint32_t red, uint32_t green, uint32_t blue) {
		return static_cast<uint16_t>((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3);
	};
	uint32_t at = 0, index = 0;
	for (int32_t row = 0; row < sprite->height; ++row) {
		for (int32_t column = 0; column < sprite->width; ++column, ++at, ++index) {
			if (static_cast<int32_t>(at) > static_cast<int32_t>(last)) {
				sprite->palette = own;
				return sprite::past_end;
			}
			const uint32_t i = civ3::raw_bytes(pixels)[index];
			if (i == 0xff) continue;
			uint8_t* const rgb = static_cast<Palette*>(sprite->palette)->entry_colour(i);
			const uint32_t red = civ3::raw_bytes(rgb)[0], green = civ3::raw_bytes(rgb)[1], blue = civ3::raw_bytes(rgb)[2];
			const uint32_t m = civ3::raw_bytes(through)[index];
			if (m == 0xff) continue;
			uint8_t* const dst = to + static_cast<int32_t>(2 * at);
			if (m == 0) civ3::store<uint16_t>(civ3::raw_bytes(dst), pixel(red, green, blue));
			const uint32_t a = m + 1, rest = 0x100 - a;
			const uint32_t there = civ3::load<uint16_t>(civ3::raw_bytes(dst));
			const auto mix = [&](uint32_t mine, uint32_t theirs) { return ((mine * rest >> 8) + (theirs * a >> 8)) & 0xff; };
			civ3::store<uint16_t>(civ3::raw_bytes(dst), pixel(mix(red, there >> 7 & 0xf8), mix(green, there >> 2 & 0xf8), mix(blue, there << 3 & 0xf8)));
		}
		at += skip;
	}
	sprite->palette = own;
	return sprite::ok;
}

// Where the sprite has neither index 0xff nor alpha 0xff: its palette's
// pixel where the alpha is 0, else that pixel with `under`'s added to it in
// each of red, green and blue, scaled by alpha / 256, which can carry into
// the next one's bits. Only `under` is unlocked, more often than locked.
// The alpha sprite is walked with the sprite's pitch, and `onto` with
// `under`'s.
uint32_t jgl::Sprite::draw_alpha_8_to_16(Sprite* alpha, Surface* under, Surface* onto, int32_t x, int32_t y) {
	Sprite* sprite = this;
	Palette* palette(sprite::palette_of(sprite));
	if (!palette) {
		under->unlock(1);
		return sprite::no_palette;
	}
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = under->get_pitch();
	uint16_t* const table = sprite::table_of(palette);
	Rect r_storage{};
	Rect* r = &r_storage;
	if (!sprite::clipped(sprite, under, r, x, y)) {
		under->unlock(1);
		return sprite::ok;
	}
	const uint32_t left = static_cast<uint32_t>(r->left), top = static_cast<uint32_t>(r->top);
	const uint32_t offset = (top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left;
	uint8_t* from = static_cast<uint8_t*>(sprite->pixels) + static_cast<int32_t>(offset), *through = static_cast<uint8_t*>(alpha->pixels) + static_cast<int32_t>(offset);
	uint8_t* from_under = reinterpret_cast<uint8_t*>(under->bits16()) + static_cast<int32_t>(2 * (to_pitch * top + left));
	uint8_t* to = reinterpret_cast<uint8_t*>(onto->bits16()) + static_cast<int32_t>(2 * (to_pitch * top + left));
	const uint32_t rows = static_cast<uint32_t>(r->bottom) - top, width = static_cast<uint32_t>(r->right) - left;
	const uint32_t next = from_pitch - width, to_next = 2 * (to_pitch - width);
	// A channel at bits 3 to 7 of the sprite's and `under`'s, the sum's.
	const auto channel = [](uint32_t mine, uint32_t theirs, uint32_t a) { return ((theirs * a >> 8) + mine) >> 3; };
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = width; k != 0; --k, from += 1, through += 1, from_under += 2, to += 2) {
			const uint32_t index = civ3::raw_bytes(from)[0];
			if (index >= 0xff) continue;
			const uint32_t a = civ3::raw_bytes(through)[0];
			if (a >= 0xff) continue;
			const uint32_t mine = civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * index);
			if (a == 0) {
				civ3::store<uint16_t>(civ3::raw_bytes(to), static_cast<uint16_t>(mine));
				continue;
			}
			const uint32_t theirs = civ3::load<uint16_t>(civ3::raw_bytes(from_under));
			const uint32_t red = channel(mine >> 7 & 0xf8, theirs >> 7 & 0xf8, a);
			const uint32_t green = channel(mine >> 2 & 0xf8, theirs >> 2 & 0xf8, a);
			const uint32_t blue = channel(mine << 3 & 0xf8, theirs << 3 & 0xf8, a);
			civ3::store<uint16_t>(civ3::raw_bytes(to), static_cast<uint16_t>(red << 10 | green << 5 | blue));
		}
		from += static_cast<int32_t>(next);
		through += static_cast<int32_t>(next);
		from_under += static_cast<int32_t>(to_next);
		to += static_cast<int32_t>(to_next);
	}
	under->unlock(2);
	return sprite::ok;
}

// Sprite slot 0x8c: the palette is the sprite's for the draw alone.
uint32_t jgl::Sprite::do_draw_blended(Surface* under, Surface* onto, int32_t x, int32_t y, const uint16_t* shades, Palette* palette) {
	Sprite* sprite = this;
	Palette* own(sprite->palette);
	if (palette) sprite->palette = static_cast<Palette*>(palette);
	const uint32_t result = sprite->Sprite::draw_blended_8_to_16(under, x, y, shades, onto);
	sprite->palette = own;
	return result;
}

// Sprite slot 0x88: the same scaled, where x and y scale alike.
uint32_t jgl::Sprite::do_draw_blended_scaled(Surface* under, Surface* onto, int32_t x, int32_t y, int32_t scale_x, int32_t scale_y, int32_t unit, const uint16_t* shades, Palette* palette) {
	Sprite* sprite = this;
	if (scale_x != scale_y) return sprite::bad_format;
	Palette* own(sprite->palette);
	if (palette) sprite->palette = static_cast<Palette*>(palette);
	const uint32_t result =
	    sprite->Sprite::draw_blended_scaled_8_to_16(under, x, y, scale_x, unit, shades, onto);
	sprite->palette = own;
	return result;
}

// The blended draw, unscaled: a scaled one unlocks `under` twice and draws
// nothing. `onto` is locked for nothing first, and walked with `under`'s
// pitch from its first row on.
uint32_t jgl::Sprite::draw_blended_8_to_16(Surface* under, int32_t x, int32_t y, const uint16_t* shades, Surface* onto) {
	Sprite* sprite = this;
	if (!onto) return sprite::no_pixels;
	onto->bits16();
	if (!sprite->pixels || !under || !under->lock_pixels()) return sprite::no_pixels;
	Palette* palette(sprite::palette_of(sprite));
	if (!palette) {
		under->unlock(1);
		return sprite::no_palette;
	}
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = under->get_pitch();
	uint16_t* const table = sprite::table_of(palette);
	if (!blit::Scale().unscaled()) {
		under->unlock(2);
		return sprite::ok;
	}
	Rect r_storage{};
	Rect* r = &r_storage;
	if (!sprite::clipped(sprite, under, r, x, y)) {
		under->unlock(1);
		return sprite::ok;
	}
	const uint32_t left = static_cast<uint32_t>(r->left), top = static_cast<uint32_t>(r->top);
	uint8_t* from = static_cast<uint8_t*>(sprite->pixels) + static_cast<int32_t>(((top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left));
	uint8_t* from_under = reinterpret_cast<uint8_t*>(under->bits16()) + static_cast<int32_t>(2 * (to_pitch * top + left));
	const uint32_t onto_pitch = onto->get_pitch();
	uint8_t* to = reinterpret_cast<uint8_t*>(onto->bits16()) + static_cast<int32_t>(2 * (onto_pitch * top + left));
	const uint32_t rows = static_cast<uint32_t>(r->bottom) - top, width = static_cast<uint32_t>(r->right) - left;
	const uint32_t next = from_pitch - width, to_next = 2 * (to_pitch - width);
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = width; k != 0;) {
			// Index 0xff draws nothing, so skip eight transparent pixels at
			// once. Nothing is written between their reads, so this
			// reads what the pixel loop would.
			if (k >= 8 && 8 <= UINTPTR_MAX - reinterpret_cast<uintptr_t>(civ3::raw_bytes(from)) && civ3::load<uint64_t>(civ3::raw_bytes(from)) == ~uint64_t{0}) {
				k -= 8;
				from += 8;
				from_under += 16;
				to += 16;
				continue;
			}
			const uint32_t index = civ3::raw_bytes(from)[0];
			if (index < 0xff) sprite::blend(index, table, shades, from_under, to);
			--k;
			from += 1;
			from_under += 2;
			to += 2;
		}
		from += static_cast<int32_t>(next);
		from_under += static_cast<int32_t>(to_next);
		to += static_cast<int32_t>(to_next);
	}
	under->unlock(2);
	return sprite::ok;
}

// The blended draw scaled by the sprites' scale over `unit` (graphsy slot
// 0x9c's, which the exe's callers set to `scale` over `unit` first), where
// the scale is not below 0: it clips the scaled rectangle, but walks the
// sprite from its first pixel on, every other pixel of each row and the
// rows the step's whole part gives, and unlocks nothing. `onto` is walked
// with `under`'s pitch.
uint32_t jgl::Sprite::draw_blended_scaled_8_to_16(Surface* under, int32_t x, int32_t y, int32_t scale, int32_t unit, const uint16_t* shades, Surface* onto) {
	Sprite* sprite = this;
	if (!onto) return sprite::no_pixels;
	uint8_t* const onto_pixels = reinterpret_cast<uint8_t*>(onto->bits16());
	blit::Scale s;
	s.unit = unit;
	const blit::Ratios ratios(s);
	const uint32_t top = static_cast<uint32_t>(y) + blit::ftol(ratios.y);
	const uint32_t left = static_cast<uint32_t>(x) + blit::ftol(ratios.x);
	const uint32_t right = left + blit::ftol(static_cast<double>(sprite->width) * ratios.x);
	const uint32_t bottom = top + blit::ftol(static_cast<double>(sprite->height) * ratios.y);
	// The rectangle where the original's frame has it (ebp-0x14).
	Rect r_storage{};
	Rect* r = &r_storage;
	r->left = static_cast<int32_t>(left);
	r->top = static_cast<int32_t>(top);
	r->right = static_cast<int32_t>(right);
	r->bottom = static_cast<int32_t>(bottom);
	if (!blit::clip(under, r)) {
		under->unlock(1);
		return sprite::ok;
	}
	Palette* palette(sprite::palette_of(sprite));
	if (!palette) {
		under->unlock(1);
		return sprite::no_palette;
	}
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = under->get_pitch();
	const uint32_t to_left = static_cast<uint32_t>(r->left), to_top = static_cast<uint32_t>(r->top);
	const uint32_t offset = 2 * (to_pitch * to_top + to_left);
	uint8_t* from = static_cast<uint8_t*>(sprite->pixels);
	uint8_t* from_under = reinterpret_cast<uint8_t*>(under->bits16()) + static_cast<int32_t>(offset);
	uint8_t* to = onto_pixels + static_cast<int32_t>(offset);
	uint32_t rows = static_cast<uint32_t>(r->bottom) - to_top;
	const uint32_t width = static_cast<uint32_t>(r->right) - to_left;
	const uint32_t to_next = 2 * (to_pitch - width);
	// The step through the sprite for each pixel of the surface, in 16.16
	// fixed point, as idiv makes it.
	const int32_t n = static_cast<int32_t>(static_cast<uint32_t>(unit) << 16), d = civ3::wrapping_abs(scale);
	if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error("a sprite's blended blit");
	const uint32_t step = static_cast<uint32_t>(n / d);
	uint16_t* const table = sprite::table_of(palette);
	if (scale < 0) return sprite::ok;
	// The next row of the sprite: the step's whole part less one rows on,
	// from the end of what a row of the surface took, two pixels a pixel
	// whatever the step, but as the step has it.
	const uint32_t row_span = step * width >> 16;
	const uint32_t next = ((step >> 16 & 0xffff) - 1) * from_pitch + (from_pitch - row_span);
	// The count of a row's pixels in the upper half, as the original's
	// register holds it: its loop ends when that goes below 0.
	const uint32_t count = (width - 1) << 16;
	do {
		uint32_t counter = count;
		do {
			const uint32_t index = civ3::raw_bytes(from)[0];
			if (index < 0xff) sprite::blend(index, table, shades, from_under, to);
			from += 2;
			from_under += 2;
			to += 2;
			counter -= 0x10000;
		} while (static_cast<int32_t>(counter) >= 0);
		from_under += static_cast<int32_t>(to_next);
		to += static_cast<int32_t>(to_next);
		from += static_cast<int32_t>(next);
	} while (--rows != 0);
	return sprite::ok;
}

