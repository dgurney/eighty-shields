// The sprites' draws onto surfaces (jgl/include/jgl/sprite.h): sprite slot
// 0x44, which picks the draw of the sprite's and the surface's kinds, and the
// draws themselves.
//
// The original draws keep their loops' counters and row skips in statics of
// jgl's .data, around 0x10070da0, rather than in registers or on the stack.
// Every read of one of them in jgl.dll comes after its own function's write of
// it on every path, and nothing holds their addresses (`recomp scratch
// game_gog/Conquests/jgl.dll 10070da0 10070dd0`), so what a draw leaves there
// is read by nothing, and the hand-written draws keep them as C++ locals
// (civ3/state/shadow_known.cpp has them as the shadow check's known
// differences). Nor do they keep the scale's two ratios that the originals
// store there as floats, which only their scaled paths read.

#include "jgl/blit.h"
#include "jgl/sprite.h"

JGL_RECOMPILED(sprite_blit_8_to_8);
JGL_RECOMPILED(sprite_blit_trimmed_8_to_16);
JGL_RECOMPILED(sprite_blit_direct_8_to_8);

namespace jgl::sprite {

namespace {

constexpr uint32_t ok = 0;
constexpr uint32_t bad_format = 1;
constexpr uint32_t no_pixels = 3;
constexpr uint32_t not_drawable = 7;
constexpr uint32_t no_palette = 0x10;
constexpr uint32_t bad_bits = 0x17;

uint32_t virtual_call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}

// The scale's magnitude in x and in y, and its unit's: the draws compare
// them, and mirror where x or y is below 0.
int32_t magnitude(uint32_t global, const rc::Cpu& c) {
	const int32_t v = static_cast<int32_t>(rc::rd32(c.mem, global));
	// The original's cdq; xor; sub, which leaves INT32_MIN as it is.
	return v < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(v)) : v;
}

} // namespace

uint32_t draw(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, civ3::gaddr<Palette> palette) {
	if (!surface || !virtual_call(c, sprite.addr, sprite_slot::pixels)) return not_drawable;
	const Palette own(c, sprite.palette().get());
	if (palette.addr) sprite.palette() = Palette(c, palette.addr);
	// The draw of the sprite's kind onto the surface's, and the sprite's own
	// palette back, whatever it gave.
	const auto done = [&](uint32_t result) {
		sprite.palette() = own;
		virtual_call(c, sprite.addr, sprite_slot::written, {1});
		return result;
	};
	const bool trimmed = (sprite.flags() & sprite_flag::trimmed) != 0;
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return done(bad_bits);
	const int32_t onto = SurfaceFormat(c, virtual_call(c, surface.addr, surface_slot::format)).bits();
	if (onto != 8 && onto != 16) return done(bad_bits);
	const auto recompiled = [&](rc::HostFn fn) {
		return civ3::call_method(c, fn, sprite.addr, {surface.addr, static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
	};
	// A trimmed sprite is drawn only as 8 bits onto 16 (#378: nothing makes
	// one); the others' draws give y back, as their original leaves it in eax.
	if (bits == 16) return done(trimmed ? static_cast<uint32_t>(y) : civ3::direct<draw_16>(c, sprite, surface, x, y));
	if (onto == 16)
		return done(trimmed ? recompiled(jgl_sprite_blit_trimmed_8_to_16)
		                    : civ3::direct<draw_8_to_16>(c, sprite, surface, x, y));
	return done(trimmed ? static_cast<uint32_t>(y) : recompiled(jgl_sprite_blit_8_to_8));
}

// Sprite slot 0x5c: as draw(), but the 8-bit sprites' index 0xfe is drawn
// too, and a 16-bit sprite is not drawn.
uint32_t draw_direct(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<Palette> palette) {
	if (!surface || !virtual_call(c, sprite.addr, sprite_slot::pixels)) return not_drawable;
	const Palette own(c, sprite.palette().get());
	if (palette.addr) sprite.palette() = Palette(c, palette.addr);
	const auto done = [&](uint32_t result) {
		sprite.palette() = own;
		virtual_call(c, sprite.addr, sprite_slot::written, {1});
		return result;
	};
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return done(bad_bits);
	const int32_t onto = SurfaceFormat(c, virtual_call(c, surface.addr, surface_slot::format)).bits();
	if (bits == 16 || (onto != 8 && onto != 16)) return done(bad_bits);
	if (sprite.flags() & sprite_flag::trimmed) return done(static_cast<uint32_t>(y));
	if (onto == 16) return done(civ3::direct<draw_direct_8_to_16>(c, sprite, surface, x, y));
	return done(civ3::call_method(c, jgl_sprite_blit_direct_8_to_8, sprite.addr,
	                              {surface.addr, static_cast<uint32_t>(x), static_cast<uint32_t>(y)}));
}

// A 16-bit sprite onto a surface of 16-bit pixels (or one of 8, whose pixels
// it writes as 16 bits all the same), unscaled: the scaled and the mirrored
// draws draw nothing.
uint32_t draw_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	if (!sprite.pixels().get() || !surface) return no_pixels;
	if (sprite.key() >= 0) {
		// The key's index into the palette's pixel: the surface's palette,
		// which the original asks for again, or the global one.
		uint32_t palette = virtual_call(c, surface.addr, surface_slot::palette);
		if (palette) {
			palette = virtual_call(c, surface.addr, surface_slot::palette);
		} else if (const uint32_t holder = rc::rd32(c.mem, globals::global_palette_holder)) {
			palette = rc::rd32(c.mem, holder + 4);
		}
		if (palette) {
			const int32_t rgb565 = SurfaceFormat(c, virtual_call(c, surface.addr, surface_slot::format)).rgb565();
			if (rgb565 != 0 && rgb565 != 1) return bad_format;
			const uint32_t table =
			    virtual_call(c, palette, rgb565 ? palette_slot::rgb565 : palette_slot::rgb555);
			sprite.key() = rc::rd16(c.mem, table + 2 * (static_cast<uint32_t>(sprite.key()) & 0xff));
		}
	}
	const uint16_t key = static_cast<uint16_t>(sprite.key());
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = virtual_call(c, surface.addr, surface_slot::pitch);
	const int32_t unit = magnitude(globals::sprite_scale_unit, c);
	if (magnitude(globals::sprite_scale_x, c) != unit || magnitude(globals::sprite_scale_y, c) != unit) {
		virtual_call(c, surface.addr, surface_slot::unlock, {1});
		return ok;
	}
	// The sprite's rectangle on the surface, clipped, where the original's
	// frame has it (ebp-0x14), for IntersectRect.
	const uint32_t at = c.esp - 0x18;
	const Rect r(c, at);
	r.left() = x;
	r.top() = y;
	r.right() = static_cast<int32_t>(static_cast<uint32_t>(sprite.width().get()) + static_cast<uint32_t>(x));
	r.bottom() = static_cast<int32_t>(static_cast<uint32_t>(sprite.height().get()) + static_cast<uint32_t>(y));
	const uint32_t clip = virtual_call(c, surface.addr, surface_slot::clip);
	if (!civ3::import_at(c, 0x18, imports::IntersectRect, {at, at, clip})) {
		virtual_call(c, surface.addr, surface_slot::unlock, {1});
		return ok;
	}
	if (static_cast<int32_t>(rc::rd32(c.mem, globals::sprite_scale_x)) < 0 ||
	    static_cast<int32_t>(rc::rd32(c.mem, globals::sprite_scale_y)) < 0) {
		virtual_call(c, surface.addr, surface_slot::unlock, {1});
		return ok;
	}
	const uint32_t left = static_cast<uint32_t>(r.left().get()), top = static_cast<uint32_t>(r.top().get());
	uint32_t from = sprite.pixels().get() +
	                2 * ((top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left);
	uint32_t to = virtual_call(c, surface.addr, surface_slot::bits16) + 2 * (to_pitch * top + left);
	const uint32_t rows = static_cast<uint32_t>(r.bottom().get()) - top;
	const uint32_t width = static_cast<uint32_t>(r.right().get()) - left;
	// The intersection is not empty, so neither count is 0.
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = width; k != 0; --k, from += 2, to += 2) {
			const uint16_t pixel = rc::rd16(c.mem, from);
			if (pixel != key) rc::wr16(c.mem, to, pixel);
		}
		from += 2 * (from_pitch - width);
		to += 2 * (to_pitch - width);
	}
	virtual_call(c, surface.addr, surface_slot::unlock, {1});
	return ok;
}

namespace {

// An 8-bit sprite onto a 16-bit surface, through the palette's table of the
// surface's format, but for the indices from `transparent` on.
uint32_t draw_8_to_16_from(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t transparent) {
	if (!sprite.pixels().get() || !surface || !virtual_call(c, surface.addr, surface_slot::lock)) return no_pixels;
	// The sprite's palette, or the global holder's, which the original
	// takes without asking whether there is a holder.
	uint32_t palette = sprite.palette().get();
	if (!palette) palette = rc::rd32(c.mem, rc::rd32(c.mem, globals::global_palette_holder) + 4);
	if (!palette) {
		virtual_call(c, surface.addr, surface_slot::unlock, {1});
		return no_palette;
	}
	const blit::Scale scale(c);
	const blit::Ratios ratios(c, scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = virtual_call(c, surface.addr, surface_slot::pitch);
	const int32_t rgb565 = SurfaceFormat(c, virtual_call(c, surface.addr, surface_slot::format)).rgb565();
	if (rgb565 != 0 && rgb565 != 1) {
		virtual_call(c, surface.addr, surface_slot::unlock, {1});
		return bad_format;
	}
	const uint32_t table = virtual_call(c, palette, rgb565 ? palette_slot::rgb565 : palette_slot::rgb555);
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                          [&](uint32_t from, uint32_t to) {
		                          const uint32_t index = rc::rd8(c.mem, from);
		                          if (index < transparent) rc::wr16(c.mem, to, rc::rd16(c.mem, table + 2 * index));
	                          });
}

} // namespace

// An 8-bit sprite onto a 16-bit surface, but its indices 0xfe and 0xff.
uint32_t draw_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	return draw_8_to_16_from(c, sprite, surface, x, y, 0xfe);
}

// The same but for its index 0xff alone (sprite slot 0x5c's).
uint32_t draw_direct_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	return draw_8_to_16_from(c, sprite, surface, x, y, 0xff);
}

} // namespace jgl::sprite

JGL_ADAPTER(sprite_blit, jgl::sprite::draw);
JGL_ADAPTER(sprite_blit_8_to_16, jgl::sprite::draw_8_to_16);
JGL_ADAPTER(sprite_blit_direct, jgl::sprite::draw_direct);
JGL_ADAPTER(sprite_blit_direct_8_to_16, jgl::sprite::draw_direct_8_to_16);
JGL_ADAPTER(sprite_blit_16, jgl::sprite::draw_16);
