// Keyed, shaded, and filtered sprite draws (sprite slots 0x74, 0x7c, 0x84).

#include "civ3/engine/flc.h"
#include "jgl/blit.h"
#include "jgl/state.h"
#include "jgl/sprite.h"

namespace jgl::sprite {

namespace {

constexpr uint32_t ok = 0;
constexpr uint32_t no_pixels = 3;
constexpr uint32_t not_drawable = 7;
// A null pointer where there must be an object: the surface, the sprite's
// pixels or the palette.
constexpr uint32_t null_pointer = 0x10;
constexpr uint32_t bad_bits = 0x17;

// The sprite's own palette, which the slots replace with the one they are
// given while they draw, and give back once they have asked for its pixels.
struct OwnPalette {
	Sprite* sprite;
	Palette* own;

	OwnPalette(Sprite* sprite, Palette* palette)
	    : sprite(sprite), own(sprite->palette) {
		if (palette) sprite->palette = palette;
	}

	// The palette back and the sprite's pixels done with, whatever the draw
	// gave.
	uint32_t done(uint32_t result) const {
		sprite->palette = own;
		sprite->written(1);
		return result;
	}
};

// The palette the 8-bit draws onto 16 bits index: the sprite's, or the
// global holder's, which the originals take without asking whether there is
// a holder.
Palette* palette_of(Sprite* sprite) {
	Palette* palette = sprite->palette;
	return palette ? palette : global_palette_holder()->jgl_palette;
}

// What the 8-bit draws onto 16 bits ask for before their walk: the sprite's
// pixels, the surface and its lock, and the palette, which it gives, or 0
// with the draw's `result`.
Palette* start_8_to_16(Sprite* sprite, Surface* surface, uint32_t& result) {
	result = no_pixels;
	if (!sprite->pixels || !surface || !surface->lock_pixels()) return nullptr;
	Palette* palette = palette_of(sprite);
	if (!palette) {
		surface->unlock(1);
		result = null_pointer;
	}
	return palette;
}

// The pixel of the shaded and filtered draws: the table's entry of a level
// and the surface's pixel, of 2^15 entries a level.
uint16_t through(const uint16_t* table, uint32_t level, uint8_t* to) {
	const uint16_t pixel = civ3::load<uint16_t>(civ3::raw_bytes(to));
	return civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * (level << 15 | pixel));
}

// Slots 0x7c and 0x84: the 8-bit sprite onto a 16-bit surface by `from_8`,
// the 16-bit one by `from_16`, and onto another surface nothing.
template <auto from_8, auto from_16>
uint32_t draw_through(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table, Palette* palette) {
	const OwnPalette own(sprite, palette);
	// Without a surface or pixels the original returns before it gives the
	// palette back.
	if (!surface) return null_pointer;
	if (!sprite->pixel_data()) return not_drawable;
	const int32_t bits = sprite->bits;
	if (bits != 8 && bits != 16) return own.done(bad_bits);
	const int32_t onto = surface->format()->bits;
	// The original's test of a trimmed sprite, which it does not draw, is
	// left out, as no sprite is trimmed (sprite_flag::trimmed).
	if (bits == 16) {
		if (onto != 16) return own.done(bad_bits);
		return own.done((sprite->*from_16)(surface, x, y, table));
	}
	if (onto == 8) return own.done(ok);
	if (onto != 16) return own.done(bad_bits);
	return own.done((sprite->*from_8)(surface, x, y, table));
}

} // namespace

} // namespace jgl::sprite

uint32_t jgl::Sprite::do_draw_keyed(Surface* surface, int32_t x, int32_t y, int32_t colour, Palette* palette) {
	Sprite* sprite = this;
	const sprite::OwnPalette own(sprite, palette);
	// Without a surface or pixels the original returns before it gives the
	// palette back.
	if (!surface || !sprite->pixel_data()) return sprite::null_pointer;
	const int32_t bits = sprite->bits;
	if (bits != 8 && bits != 16) return own.done(sprite::bad_bits);
	// The original asks for a 16-bit sprite's surface's format, and goes no
	// further.
	SurfaceFormat* format = surface->format();
	if (bits == 16) return own.done(sprite::bad_bits);
	const int32_t onto = format->bits;
	// The original's draws of a trimmed sprite are left out, as no sprite is
	// trimmed (sprite_flag::trimmed).
	if (onto == 16) return own.done(sprite->Sprite::draw_keyed_8_to_16(surface, x, y, colour));
	if (onto == 8) return own.done(sprite->Sprite::draw_keyed_8_to_8(surface, x, y, colour));
	return own.done(sprite::bad_bits);
}

uint32_t jgl::Sprite::do_draw_shaded(Surface* surface, int32_t x, int32_t y, const uint16_t* table, Palette* palette) {
	Sprite* sprite = this;
	return sprite::draw_through<&Sprite::draw_shaded_8_to_16, &Sprite::draw_shaded_16>(sprite, surface, x, y, table, palette);
}

uint32_t jgl::Sprite::do_draw_filtered(Surface* surface, int32_t x, int32_t y, const uint16_t* table, Palette* palette) {
	Sprite* sprite = this;
	return sprite::draw_through<&Sprite::draw_filtered_8_to_16, &Sprite::draw_unsupported_16>(sprite, surface, x, y, table, palette);
}

// The 8-bit sprite's pixels below index 0xfe in one colour onto a 16-bit
// surface.
uint32_t jgl::Sprite::draw_keyed_8_to_16(Surface* surface, int32_t x, int32_t y, int32_t colour) {
	Sprite* sprite = this;
	uint32_t result;
	Palette* palette(sprite::start_8_to_16(sprite, surface, result));
	if (!palette) return result;
	const blit::Scale scale;
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = surface->get_pitch();
	uint16_t pixel = static_cast<uint16_t>(colour);
	if (colour >= 0) {
		// The table of the surface's format, which is RGB555 (SurfaceFormat).
		uint16_t* const table = palette->rgb555_table();
		pixel = civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * (static_cast<uint32_t>(colour) & 0xff));
	}
	return blit::walk_8_to_16(sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, [&](uint8_t* from, uint8_t* to) {
		                          const uint8_t index = civ3::raw_bytes(from)[0];
		                          if (index < 0xfe) civ3::store<uint16_t>(civ3::raw_bytes(to), pixel);
	                          });
}

// The 8-bit sprite onto a 16-bit surface through `table`: below index 0xfe,
// the index plus 8 (in its byte) is the level.
uint32_t jgl::Sprite::draw_shaded_8_to_16(Surface* surface, int32_t x, int32_t y, const uint16_t* table) {
	Sprite* sprite = this;
	// The palette only has to be there.
	uint32_t result;
	if (!sprite::start_8_to_16(sprite, surface, result)) return result;
	const blit::Scale scale;
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = surface->get_pitch();
	return blit::walk_8_to_16(sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, [&](uint8_t* from, uint8_t* to) {
		                          const uint32_t index = civ3::raw_bytes(from)[0];
		                          if (index < 0xfe)
		                            civ3::store<uint16_t>(civ3::raw_bytes(to), sprite::through(table, (index + 8) & 0xff, to));
	                          });
}

// The same, but index 0 is black and the indices 1 to 15 are the levels 0
// to 14: the others leave the surface as it is.
uint32_t jgl::Sprite::draw_filtered_8_to_16(Surface* surface, int32_t x, int32_t y, const uint16_t* table) {
	Sprite* sprite = this;
	// The palette only has to be there.
	uint32_t result;
	if (!sprite::start_8_to_16(sprite, surface, result)) return result;
	const blit::Scale scale;
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	const uint32_t to_pitch = surface->get_pitch();
	return blit::walk_8_to_16(sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, [&](uint8_t* from, uint8_t* to) {
		                          const uint32_t index = civ3::raw_bytes(from)[0];
		                          if (index == 0) civ3::store<uint16_t>(civ3::raw_bytes(to), 0);
		                          else if (index - 1 < 0xf) civ3::store<uint16_t>(civ3::raw_bytes(to), sprite::through(table, index - 1, to));
	                          });
}

// A 16-bit sprite onto a 16-bit surface through `table`, unscaled: where a
// pixel's low byte is not 0xff, the entry at the byte offset of the sprite's
// pixel in the upper half and the surface's in the lower. Scaled, it draws
// nothing but asks the surface for its pixels and pitch, and divides as the
// other scaled draws do; mirrored, nothing.
uint32_t jgl::Sprite::draw_shaded_16(Surface* surface, int32_t x, int32_t y, const uint16_t* table) {
	Sprite* sprite = this;
	if (!sprite->pixels || !surface || !surface->lock_pixels()) return sprite::no_pixels;
	const blit::Scale s;
	const blit::Ratios ratios(s);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite->pitch);
	sprite->key = 0xff;
	const uint32_t to_pitch = surface->get_pitch();
	Rect r_storage{};
	Rect* r = &r_storage;
	r->left = x;
	r->top = y;
	if (s.unscaled()) {
		r->right = static_cast<int32_t>(static_cast<uint32_t>(sprite->width) + static_cast<uint32_t>(x));
		r->bottom = static_cast<int32_t>(static_cast<uint32_t>(sprite->height) + static_cast<uint32_t>(y));
		if (!blit::clip(surface, r) || s.x < 0 || s.y < 0) {
			surface->unlock(1);
			return sprite::ok;
		}
		const uint32_t left = static_cast<uint32_t>(r->left), top = static_cast<uint32_t>(r->top);
		uint8_t* from = static_cast<uint8_t*>(sprite->pixels) + static_cast<int32_t>(2 * ((top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left));
		uint8_t* to = reinterpret_cast<uint8_t*>(surface->bits16()) + static_cast<int32_t>(2 * (to_pitch * top + left));
		const uint32_t rows = static_cast<uint32_t>(r->bottom) - top, width = static_cast<uint32_t>(r->right) - left;
		const uint32_t from_next = 2 * (from_pitch - width), to_next = 2 * (to_pitch - width);
		// The intersection is not empty, so neither count is 0.
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += 2, to += 2) {
				if (civ3::raw_bytes(from)[0] == 0xff) continue;
				const uint32_t at = static_cast<uint32_t>(civ3::load<uint16_t>(civ3::raw_bytes(from))) << 16 | civ3::load<uint16_t>(civ3::raw_bytes(to));
				civ3::store<uint16_t>(civ3::raw_bytes(to), civ3::load<uint16_t>(civ3::raw_bytes(table) + at));
			}
			from += static_cast<int32_t>(from_next);
			to += static_cast<int32_t>(to_next);
		}
		surface->unlock(1);
		return sprite::ok;
	}
	// Scaled: the rectangle's size from the ratios, at (x, y).
	r->right = static_cast<int32_t>(blit::ftol(static_cast<double>(sprite->width) * ratios.x) + static_cast<uint32_t>(x));
	r->bottom = static_cast<int32_t>(blit::ftol(static_cast<double>(sprite->height) * ratios.y) + static_cast<uint32_t>(y));
	if (blit::clip(surface, r)) {
		surface->bits16();
		surface->get_pitch();
		// The steps in 16.16 fixed point that the other scaled draws walk
		// by, which this one only computes: idiv's divide error is all that
		// is left of them.
		for (const int32_t scale : {s.x, s.y}) {
			const int32_t n = static_cast<int32_t>(static_cast<uint32_t>(s.unit) << 16), d = civ3::wrapping_abs(scale);
			if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error("a sprite's shaded blit");
		}
	}
	surface->unlock(1);
	return sprite::ok;
}

// A 16-bit sprite filtered: nothing drawn.
uint32_t jgl::Sprite::draw_unsupported_16(Surface*, int32_t, int32_t, const uint16_t*) {
	return sprite::ok;
}

