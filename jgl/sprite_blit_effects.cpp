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

JGL_RECOMPILED(sprite_blit_keyed_trimmed_8_to_16);

namespace jgl::sprite {

namespace {

using blit::call;
using blit::u32;

constexpr uint32_t ok = 0;
constexpr uint32_t bad_format = 1;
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
		if (palette.addr) sprite.palette() = Palette(c, palette.addr);
	}

	// The palette back and the sprite's pixels done with, whatever the draw
	// gave.
	uint32_t done(uint32_t result) const {
		sprite.palette() = own;
		call(c, sprite.addr, sprite_slot::written, {1});
		return result;
	}
};

// The palette the 8-bit draws onto 16 bits index: the sprite's, or the
// global holder's, which the originals take without asking whether there is
// a holder.
uint32_t palette_of(rc::Cpu& c, Sprite sprite) {
	const uint32_t palette = sprite.palette().get();
	return palette ? palette : rc::rd32(c.mem, rc::rd32(c.mem, globals::global_palette_holder) + 4);
}

// What the 8-bit draws onto 16 bits ask for before their walk: the sprite's
// pixels, the surface and its lock, and the palette, which it gives, or 0
// with the draw's `result`.
uint32_t start_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, uint32_t& result) {
	result = no_pixels;
	if (!sprite.pixels().get() || !surface || !call(c, surface.addr, surface_slot::lock)) return 0;
	const uint32_t palette = palette_of(c, sprite);
	if (!palette) {
		call(c, surface.addr, surface_slot::unlock, {1});
		result = null_pointer;
	}
	return palette;
}

// The pixel of the shaded and filtered draws: the table's entry of a level
// and the surface's pixel, of 2^15 entries a level.
uint16_t through(rc::Cpu& c, civ3::gaddr<const uint16_t> table, uint32_t level, uint32_t to) {
	return rc::rd16(c.mem, table.addr + 2 * (level << 15 | rc::rd16(c.mem, to)));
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
	if (!call(c, sprite.addr, sprite_slot::pixels)) return not_drawable;
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return own.done(bad_bits);
	const int32_t onto = SurfaceFormat(c, call(c, surface.addr, surface_slot::format)).bits();
	// A trimmed sprite is not drawn (#378: nothing makes one).
	const bool trimmed = (sprite.flags() & sprite_flag::trimmed) != 0;
	if (bits == 16) {
		if (onto != 16) return own.done(bad_bits);
		return own.done(trimmed ? ok : civ3::direct<from_16>(c, sprite, surface, x, y, table));
	}
	if (onto == 8) return own.done(ok);
	if (onto != 16) return own.done(bad_bits);
	return own.done(trimmed ? ok : civ3::direct<from_8>(c, sprite, surface, x, y, table));
}

} // namespace

uint32_t draw_keyed(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, int32_t colour,
                    civ3::gaddr<Palette> palette) {
	const OwnPalette own(c, sprite, palette);
	// Without a surface or pixels the original returns before it gives the
	// palette back.
	if (!surface || !call(c, sprite.addr, sprite_slot::pixels)) return null_pointer;
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return own.done(bad_bits);
	// The original asks for a 16-bit sprite's surface's format, and goes no
	// further.
	const uint32_t format = call(c, surface.addr, surface_slot::format);
	if (bits == 16) return own.done(bad_bits);
	const int32_t onto = SurfaceFormat(c, format).bits();
	const bool trimmed = (sprite.flags() & sprite_flag::trimmed) != 0;
	const std::initializer_list<uint32_t> args = {surface.addr, u32(x), u32(y), u32(colour)};
	// A trimmed sprite is drawn only onto 16 bits (#378: nothing makes one);
	// onto 8 the original gives back the colour.
	if (onto == 16)
		return own.done(trimmed ? civ3::call_method(c, jgl_sprite_blit_keyed_trimmed_8_to_16, sprite.addr, args)
		                        : civ3::direct<draw_keyed_8_to_16>(c, sprite, surface, x, y, colour));
	if (onto == 8)
		return own.done(trimmed ? u32(colour)
		                        : civ3::direct<draw_keyed_8_to_8>(c, sprite, surface, x, y, colour));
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
	const uint32_t palette = start_8_to_16(c, sprite, surface, result);
	if (!palette) return result;
	const blit::Scale scale(c);
	const blit::Ratios ratios(c, scale);
	const uint32_t from_pitch = u32(sprite.pitch());
	const uint32_t to_pitch = call(c, surface.addr, surface_slot::pitch);
	uint16_t pixel = static_cast<uint16_t>(colour);
	if (colour >= 0) {
		const int32_t rgb565 = SurfaceFormat(c, call(c, surface.addr, surface_slot::format)).rgb565();
		// Unlike the other draws', this one's original leaves the surface
		// locked.
		if (rgb565 != 0 && rgb565 != 1) return bad_format;
		const uint32_t table = call(c, palette, rgb565 ? palette_slot::rgb565 : palette_slot::rgb555);
		pixel = rc::rd16(c.mem, table + 2 * (u32(colour) & 0xff));
	}
	// The original's rectangle is at ebp-0x1c.
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x20,
	                          [&](uint32_t from, uint32_t to) {
		                          if (rc::rd8(c.mem, from) < 0xfe) rc::wr16(c.mem, to, pixel);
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
	const blit::Ratios ratios(c, scale);
	const uint32_t from_pitch = u32(sprite.pitch());
	const uint32_t to_pitch = call(c, surface.addr, surface_slot::pitch);
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                          [&](uint32_t from, uint32_t to) {
		                          const uint32_t index = rc::rd8(c.mem, from);
		                          if (index < 0xfe) rc::wr16(c.mem, to, through(c, table, (index + 8) & 0xff, to));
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
	const blit::Ratios ratios(c, scale);
	const uint32_t from_pitch = u32(sprite.pitch());
	const uint32_t to_pitch = call(c, surface.addr, surface_slot::pitch);
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                          [&](uint32_t from, uint32_t to) {
		                          const uint32_t index = rc::rd8(c.mem, from);
		                          if (index == 0) rc::wr16(c.mem, to, 0);
		                          else if (index - 1 < 0xf) rc::wr16(c.mem, to, through(c, table, index - 1, to));
	                          });
}

// A 16-bit sprite onto a 16-bit surface through `table`, unscaled: where a
// pixel's low byte is not 0xff, the entry at the byte offset of the sprite's
// pixel in the upper half and the surface's in the lower. Scaled, it draws
// nothing but asks the surface for its pixels and pitch, and divides as the
// other scaled draws do; mirrored, nothing.
uint32_t draw_shaded_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                        civ3::gaddr<const uint16_t> table) {
	if (!sprite.pixels().get() || !surface || !call(c, surface.addr, surface_slot::lock)) return no_pixels;
	const blit::Scale s(c);
	const blit::Ratios ratios(c, s);
	const uint32_t from_pitch = u32(sprite.pitch());
	sprite.key() = 0xff;
	const uint32_t to_pitch = call(c, surface.addr, surface_slot::pitch);
	// The original's rectangle is at ebp-0x14.
	constexpr uint32_t depth = 0x18;
	const Rect r(c, c.esp - depth);
	r.left() = x;
	r.top() = y;
	if (s.unscaled()) {
		r.right() = static_cast<int32_t>(u32(sprite.width()) + u32(x));
		r.bottom() = static_cast<int32_t>(u32(sprite.height()) + u32(y));
		if (!blit::clip(c, surface, r, depth) || s.x < 0 || s.y < 0) {
			blit::call_at(c, depth, surface.addr, surface_slot::unlock, {1});
			return ok;
		}
		const uint32_t left = u32(r.left()), top = u32(r.top());
		uint32_t from = sprite.pixels().get() + 2 * ((top - u32(y)) * from_pitch - u32(x) + left);
		uint32_t to = blit::call_at(c, depth, surface.addr, surface_slot::bits16) + 2 * (to_pitch * top + left);
		const uint32_t rows = u32(r.bottom()) - top, width = u32(r.right()) - left;
		const uint32_t from_next = 2 * (from_pitch - width), to_next = 2 * (to_pitch - width);
		// The intersection is not empty, so neither count is 0.
		for (uint32_t row = rows; row != 0; --row) {
			for (uint32_t k = width; k != 0; --k, from += 2, to += 2) {
				if (rc::rd8(c.mem, from) == 0xff) continue;
				const uint32_t at = u32(rc::rd16(c.mem, from)) << 16 | rc::rd16(c.mem, to);
				rc::wr16(c.mem, to, rc::rd16(c.mem, table.addr + at));
			}
			from += from_next;
			to += to_next;
		}
		blit::call_at(c, depth, surface.addr, surface_slot::unlock, {1});
		return ok;
	}
	// Scaled: the rectangle's size from the ratios, at (x, y).
	rc::fpush(c, static_cast<double>(sprite.width().get()));
	rc::farith(c, 0, rc::ldf32(ratios.x, 0), '*', false);
	r.right() = static_cast<int32_t>(blit::ftol(c) + u32(x));
	rc::fpush(c, static_cast<double>(sprite.height().get()));
	rc::farith(c, 0, rc::ldf32(ratios.y, 0), '*', false);
	r.bottom() = static_cast<int32_t>(blit::ftol(c) + u32(y));
	if (blit::clip(c, surface, r, depth)) {
		blit::call_at(c, depth, surface.addr, surface_slot::bits16);
		blit::call_at(c, depth, surface.addr, surface_slot::pitch);
		// The steps in 16.16 fixed point that the other scaled draws walk
		// by, which this one only computes: idiv's divide error is all that
		// is left of them.
		for (const int32_t scale : {s.x, s.y}) {
			const int32_t n = static_cast<int32_t>(u32(s.unit) << 16), d = blit::magnitude(scale);
			if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error(c, "a sprite's shaded blit");
		}
	}
	blit::call_at(c, depth, surface.addr, surface_slot::unlock, {1});
	return ok;
}

// A 16-bit sprite filtered (and slot 0x90's blended draw of one,
// 0x10009140): nothing drawn.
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
