// The sprites' keyed, shaded and filtered draws (jgl/include/jgl/sprite.h):
// sprite slots 0x74, 0x7c and 0x84, which pick the draw of the sprite's and
// the surface's kinds, and the draws themselves.
//
// As jgl/sprite_draw.cpp's, the original draws keep their loops' state in
// statics of jgl's .data that nothing reads after them (`recomp scratch
// game_gog/Conquests/jgl.dll 10070da0 10070dd0` and `10070dd0 10070e34`;
// civ3/state/shadow_known.cpp has them as the shadow check's known
// differences), and the hand-written ones keep it in C++ locals.

#include "jgl/blit.h"
#include "jgl/sprite.h"

namespace jgl::sprite {

namespace {

using blit::u32;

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
	rc::Cpu& c;
	Sprite sprite;
	Palette own;

	OwnPalette(rc::Cpu& c, Sprite sprite, civ3::gaddr<Palette> palette)
	    : c(c), sprite(sprite), own(c, sprite.palette().get()) {
		if (palette) sprite.palette() = Palette(c, palette);
	}

	// The palette back and the sprite's pixels done with, whatever the draw
	// gave.
	uint32_t done(uint32_t result) const {
		sprite.palette() = own;
		sprite.written(c, 1);
		return result;
	}
};

// The palette the 8-bit draws onto 16 bits index: the sprite's, or the
// global holder's, which the originals take without asking whether there is
// a holder.
civ3::gaddr<Palette> palette_of(rc::Cpu& c, Sprite sprite) {
	const gaddr<Palette> palette = sprite.palette().get();
	return palette ? palette : global_palette_holder(c)->palette().get();
}

// What the 8-bit draws onto 16 bits ask for before their walk: the sprite's
// pixels, the surface and its lock, and the palette, which it gives, or 0
// with the draw's `result`.
civ3::gaddr<Palette> start_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, uint32_t& result) {
	result = no_pixels;
	if (!sprite.pixels().get() || !surface || !surface.lock_pixels(c)) return nullptr;
	const civ3::gaddr<Palette> palette = palette_of(c, sprite);
	if (!palette) {
		surface.unlock(c, 1);
		result = null_pointer;
	}
	return palette;
}

// The pixel of the shaded and filtered draws: the table's entry of a level
// and the surface's pixel, of 2^15 entries a level.
uint16_t through(rc::Cpu& c, civ3::gaddr<const uint16_t> table, uint32_t level, gaddr<uint8_t> to) {
	const uint16_t pixel = civ3::Bytes(c, to).at<uint16_t>(0);
	return civ3::Bytes(c, table).at<uint16_t>(2 * (level << 15 | pixel));
}

// Slots 0x7c and 0x84: the 8-bit sprite onto a 16-bit surface by `from_8`,
// the 16-bit one by `from_16`, and onto another surface nothing.
template <auto from_8, auto from_16>
uint32_t draw_through(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                      civ3::gaddr<const uint16_t> table, civ3::gaddr<Palette> palette) {
	const OwnPalette own(c, sprite, palette);
	// Without a surface or pixels the original returns before it gives the
	// palette back.
	if (!surface) return null_pointer;
	if (!sprite.pixel_data(c)) return not_drawable;
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return own.done(bad_bits);
	const int32_t onto = surface.format(c).bits();
	// The original's test of a trimmed sprite, which it does not draw, is
	// left out, as no sprite is trimmed (sprite_flag::trimmed).
	if (bits == 16) {
		if (onto != 16) return own.done(bad_bits);
		return own.done(civ3::direct<from_16>(c, sprite, surface, x, y, table));
	}
	if (onto == 8) return own.done(ok);
	if (onto != 16) return own.done(bad_bits);
	return own.done(civ3::direct<from_8>(c, sprite, surface, x, y, table));
}

} // namespace

uint32_t draw_keyed(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, int32_t colour,
                    civ3::gaddr<Palette> palette) {
	const OwnPalette own(c, sprite, palette);
	// Without a surface or pixels the original returns before it gives the
	// palette back.
	if (!surface || !sprite.pixel_data(c)) return null_pointer;
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return own.done(bad_bits);
	// The original asks for a 16-bit sprite's surface's format, and goes no
	// further.
	const SurfaceFormat format = surface.format(c);
	if (bits == 16) return own.done(bad_bits);
	const int32_t onto = format.bits();
	// The original's draws of a trimmed sprite are left out, as no sprite is
	// trimmed (sprite_flag::trimmed).
	if (onto == 16) return own.done(civ3::direct<draw_keyed_8_to_16>(c, sprite, surface, x, y, colour));
	if (onto == 8) return own.done(civ3::direct<draw_keyed_8_to_8>(c, sprite, surface, x, y, colour));
	return own.done(bad_bits);
}

uint32_t draw_shaded(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<const uint16_t> table, civ3::gaddr<Palette> palette) {
	return draw_through<draw_shaded_8_to_16, draw_shaded_16>(c, sprite, surface, x, y, table, palette);
}

uint32_t draw_filtered(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                       civ3::gaddr<const uint16_t> table, civ3::gaddr<Palette> palette) {
	return draw_through<draw_filtered_8_to_16, draw_unsupported_16>(c, sprite, surface, x, y, table, palette);
}

// The 8-bit sprite's pixels below index 0xfe in one colour onto a 16-bit
// surface.
uint32_t draw_keyed_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, int32_t colour) {
	uint32_t result;
	const Palette palette(c, start_8_to_16(c, sprite, surface, result));
	if (!palette) return result;
	const blit::Scale scale(c);
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = u32(sprite.pitch());
	const uint32_t to_pitch = surface.get_pitch(c);
	uint16_t pixel = static_cast<uint16_t>(colour);
	if (colour >= 0) {
		// The table of the surface's format, which is RGB555 (SurfaceFormat).
		const civ3::gaddr<uint16_t> table = palette.rgb555_table(c);
		pixel = (civ3::Bytes(c, table) + 2 * (u32(colour) & 0xff)).at<uint16_t>(0).get();
	}
	// The original's rectangle is at ebp-0x1c.
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x20,
	                          [&](gaddr<uint8_t> from, gaddr<uint8_t> to) {
		                          const uint8_t index = civ3::Bytes(c, from).at<uint8_t>(0);
		                          if (index < 0xfe) civ3::Bytes(c, to).at<uint16_t>(0) = pixel;
	                          });
}

// The 8-bit sprite onto a 16-bit surface through `table`: below index 0xfe,
// the index plus 8 (in its byte) is the level.
uint32_t draw_shaded_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                             civ3::gaddr<const uint16_t> table) {
	// The palette only has to be there.
	uint32_t result;
	if (!start_8_to_16(c, sprite, surface, result)) return result;
	const blit::Scale scale(c);
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = u32(sprite.pitch());
	const uint32_t to_pitch = surface.get_pitch(c);
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                          [&](gaddr<uint8_t> from, gaddr<uint8_t> to) {
		                          const uint32_t index = civ3::Bytes(c, from).at<uint8_t>(0).get();
		                          if (index < 0xfe)
		                            civ3::Bytes(c, to).at<uint16_t>(0) = through(c, table, (index + 8) & 0xff, to);
	                          });
}

// The same, but index 0 is black and the indices 1 to 15 are the levels 0
// to 14: the others leave the surface as it is.
uint32_t draw_filtered_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                               civ3::gaddr<const uint16_t> table) {
	// The palette only has to be there.
	uint32_t result;
	if (!start_8_to_16(c, sprite, surface, result)) return result;
	const blit::Scale scale(c);
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = u32(sprite.pitch());
	const uint32_t to_pitch = surface.get_pitch(c);
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                          [&](gaddr<uint8_t> from, gaddr<uint8_t> to) {
		                          const uint32_t index = civ3::Bytes(c, from).at<uint8_t>(0).get();
		                          if (index == 0) civ3::Bytes(c, to).at<uint16_t>(0) = 0;
		                          else if (index - 1 < 0xf) civ3::Bytes(c, to).at<uint16_t>(0) = through(c, table, index - 1, to);
	                          });
}

// A 16-bit sprite onto a 16-bit surface through `table`, unscaled: where a
// pixel's low byte is not 0xff, the entry at the byte offset of the sprite's
// pixel in the upper half and the surface's in the lower. Scaled, it draws
// nothing but asks the surface for its pixels and pitch, and divides as the
// other scaled draws do; mirrored, nothing.
uint32_t draw_shaded_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                        civ3::gaddr<const uint16_t> table) {
	if (!sprite.pixels().get() || !surface || !surface.lock_pixels(c)) return no_pixels;
	const blit::Scale s(c);
	const blit::Ratios ratios(s);
	const uint32_t from_pitch = u32(sprite.pitch());
	sprite.key() = 0xff;
	const uint32_t to_pitch = surface.get_pitch(c);
	// The original's rectangle is at ebp-0x14.
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<Rect> r_storage{};
	const Rect r = civ3::local_view<Rect>(r_storage);
	r.left() = x;
	r.top() = y;
	if (s.unscaled()) {
		r.right() = static_cast<int32_t>(u32(sprite.width()) + u32(x));
		r.bottom() = static_cast<int32_t>(u32(sprite.height()) + u32(y));
		if (!blit::clip(c, surface, r, depth) || s.x < 0 || s.y < 0) {
			surface.unlock_at(c, depth, 1);
			return ok;
		}
		const uint32_t left = u32(r.left()), top = u32(r.top());
		gaddr<uint8_t> from = sprite.pixels().get().as<uint8_t>() + 2 * ((top - u32(y)) * from_pitch - u32(x) + left);
		gaddr<uint8_t> to = surface.bits16_at(c, depth).as<uint8_t>() + 2 * (to_pitch * top + left);
		const uint32_t rows = u32(r.bottom()) - top, width = u32(r.right()) - left;
		const uint32_t from_next = 2 * (from_pitch - width), to_next = 2 * (to_pitch - width);
		// The intersection is not empty, so neither count is 0.
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += 2, to += 2) {
				if (civ3::Bytes(c, from).at<uint8_t>(0).get() == 0xff) continue;
				const uint32_t at = u32(civ3::Bytes(c, from).at<uint16_t>(0).get()) << 16 | civ3::Bytes(c, to).at<uint16_t>(0).get();
				civ3::Bytes(c, to).at<uint16_t>(0) = (civ3::Bytes(c, table) + at).at<uint16_t>(0).get();
			}
			from += from_next;
			to += to_next;
		}
		surface.unlock_at(c, depth, 1);
		return ok;
	}
	// Scaled: the rectangle's size from the ratios, at (x, y).
	r.right() = static_cast<int32_t>(blit::ftol(static_cast<double>(sprite.width().get()) * ratios.x) + u32(x));
	r.bottom() = static_cast<int32_t>(blit::ftol(static_cast<double>(sprite.height().get()) * ratios.y) + u32(y));
	if (blit::clip(c, surface, r, depth)) {
		surface.bits16_at(c, depth);
		surface.get_pitch_at(c, depth);
		// The steps in 16.16 fixed point that the other scaled draws walk
		// by, which this one only computes: idiv's divide error is all that
		// is left of them.
		for (const int32_t scale : {s.x, s.y}) {
			const int32_t n = static_cast<int32_t>(u32(s.unit) << 16), d = blit::magnitude(scale);
			if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error(c, "a sprite's shaded blit");
		}
	}
	surface.unlock_at(c, depth, 1);
	return ok;
}

// A 16-bit sprite filtered: nothing drawn.
uint32_t draw_unsupported_16(rc::Cpu&, Sprite, Surface, int32_t, int32_t, civ3::gaddr<const uint16_t>) {
	return ok;
}

} // namespace jgl::sprite

JGL_ADAPTER(sprite_blit_keyed, jgl::sprite::draw_keyed);
JGL_ADAPTER(sprite_blit_keyed_8_to_16, jgl::sprite::draw_keyed_8_to_16);
JGL_ADAPTER(sprite_blit_shaded, jgl::sprite::draw_shaded);
JGL_ADAPTER(sprite_blit_shaded_8_to_16, jgl::sprite::draw_shaded_8_to_16);
JGL_ADAPTER(sprite_blit_shaded_16, jgl::sprite::draw_shaded_16);
JGL_ADAPTER(sprite_blit_filtered, jgl::sprite::draw_filtered);
JGL_ADAPTER(sprite_blit_filtered_8_to_16, jgl::sprite::draw_filtered_8_to_16);
JGL_ADAPTER(sprite_blit_unsupported_16, jgl::sprite::draw_unsupported_16);
