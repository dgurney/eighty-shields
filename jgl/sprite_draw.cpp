// The sprites' draws onto surfaces (jgl/include/jgl/sprite.h): sprite slot
// 0x44, which picks the draw of the sprite's and the surface's kinds, slot
// 0x94, which picks a translucent draw by its level, and the draws themselves.
//
// The original draws keep their loops' counters and row skips in statics of
// jgl's .data, around 0x10070da0, rather than in registers or on the stack.
// Every read of one of them in jgl.dll comes after its own function's write of
// it on every path, and nothing holds their addresses (`recomp scratch
// game_gog/Conquests/jgl.dll 10070da0 10070dd0`, and `10070dd0 10070e34` but
// for two pointers that shadow_known.cpp argues), so what a draw leaves there
// is read by nothing, and the hand-written draws keep them as C++ locals
// (civ3/state/shadow_known.cpp has them as the shadow check's known
// differences). Nor do they keep the scale's two ratios that the originals
// store there as floats, which only their scaled paths read.

#include "jgl/blit.h"
#include "jgl/sprite.h"

JGL_RECOMPILED(sprite_blit_8_to_8);
JGL_RECOMPILED(sprite_blit_trimmed_8_to_16);
JGL_RECOMPILED(sprite_blit_direct_8_to_8);
JGL_RECOMPILED(sprite_blit_translucent_565_1);
JGL_RECOMPILED(sprite_blit_translucent_565_2);
JGL_RECOMPILED(sprite_blit_translucent_565_3);
JGL_RECOMPILED(sprite_blit_translucent_565_4);
JGL_RECOMPILED(sprite_blit_translucent_565_5);
JGL_RECOMPILED(sprite_blit_translucent_565_6);
JGL_RECOMPILED(sprite_blit_translucent_565_7);
JGL_RECOMPILED(sprite_blit_translucent_565_8);
JGL_RECOMPILED(sprite_blit_translucent_565_9);
JGL_RECOMPILED(sprite_blit_translucent_565_10);
JGL_RECOMPILED(sprite_blit_translucent_565_11);
JGL_RECOMPILED(sprite_blit_translucent_565_12);
JGL_RECOMPILED(sprite_blit_translucent_565_13);
JGL_RECOMPILED(sprite_blit_translucent_565_14);
JGL_RECOMPILED(sprite_blit_translucent_565_15);

namespace jgl::sprite {

namespace {

constexpr uint32_t ok = 0;
constexpr uint32_t bad_format = 1;
constexpr uint32_t no_pixels = 3;
constexpr uint32_t bad_level = 3;
constexpr uint32_t not_drawable = 7;
constexpr uint32_t no_palette = 0x10;
constexpr uint32_t no_surface = 0x10;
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
// surface's format: `pixel(table, index, to)` draws the sprite's pixel of
// `index` onto the surface's at `to`, with the table's address.
template <class Pixel>
uint32_t draw_8_to_16_with(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, Pixel pixel) {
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
	                          [&](uint32_t from, uint32_t to) { pixel(table, rc::rd8(c.mem, from), to); });
}

// The same, but for the indices from `transparent` on.
uint32_t draw_8_to_16_from(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t transparent) {
	return draw_8_to_16_with(c, sprite, surface, x, y, [&](uint32_t table, uint32_t index, uint32_t to) {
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

// Through the RGB565 table where the surface's format says so, as the
// original, but blended as RGB555 all the same: draw_translucent() takes the
// RGB565 kernels for such a surface.
template <uint32_t Sixteenths>
uint32_t draw_translucent_555(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                              uint32_t skip_last_eight) {
	const uint32_t transparent = static_cast<uint8_t>(skip_last_eight) ? 0xf8 : 0xff;
	return draw_8_to_16_with(c, sprite, surface, x, y, [&](uint32_t table, uint32_t index, uint32_t to) {
		if (index < transparent)
			rc::wr16(c.mem, to, blit::blend_555(Sixteenths, rc::rd16(c.mem, table + 2 * index), rc::rd16(c.mem, to)));
	});
}

namespace {

// The edges between the levels' sixteenths lie 1/32 off them (jgl's float at
// 0x1006843c).
constexpr double thirty_second = 0.03125;

// fld a; fcomp b, on the guest's x87.
void fld_fcomp(rc::Cpu& c, double a, double b) {
	rc::fpush(c, a);
	rc::fcom(c, FST(0), b);
	rc::fpop(c);
}

// The sixteenth nearest the level, from 0 (nothing drawn) to 15, as the
// original finds it on the x87: in a tree of tests against the edges, each
// made as a sixteenth plus or minus 1/32, whose ties go to the even sixteenth.
// A NaN takes 8, and anything above 15/16 takes 15.
uint32_t sixteenths_of(rc::Cpu& c, double level) {
	// fld level; fld 1/32; fadd or fsubr `sixteenth`; fcompp: how the level
	// and that edge order, unordered for a NaN.
	const auto versus = [&](double sixteenth, char op) {
		rc::fpush(c, level);
		rc::fpush(c, thirty_second);
		rc::farith(c, 0, sixteenth, op, op == '-');
		const double edge = FST(0);
		rc::fcom(c, edge, FST(1));
		rc::fpop(c);
		rc::fpop(c);
		return level <=> edge;
	};
	// Whether the level is above k/16 + 1/32, or below k/16 - 1/32.
	const auto above = [&](uint32_t k) { return versus(k / 16.0, '+') > 0; };
	const auto below = [&](uint32_t k) { return versus(k / 16.0, '-') < 0; };
	if (!above(8)) {
		if (!below(8)) return 8;
		if (above(4)) {
			if (above(6)) return 7;
			return below(6) ? 5 : 6;
		}
		if (!below(4)) return 4;
		if (above(2)) return 3;
		if (!below(2)) return 2;
		fld_fcomp(c, level, thirty_second);
		return level > thirty_second ? 1 : 0;
	}
	if (!above(12)) {
		if (!below(12)) return 12;
		if (above(10)) return 11;
		return below(10) ? 9 : 10;
	}
	if (!above(14)) return below(14) ? 13 : 14;
	// fld 100; fsub 1/32; fcomp level: the original draws the sprite whole
	// (slot 0x44) where the level is above that, which the test against 1
	// before has ruled out.
	rc::fpush(c, 100.0);
	rc::farith(c, 0, thirty_second, '-', false);
	rc::fcom(c, FST(0), level);
	rc::fpop(c);
	return 15;
}

using Translucent = uint32_t (*)(rc::Cpu&, Sprite, Surface, int32_t, int32_t, uint32_t);

template <uint32_t Sixteenths>
uint32_t direct_555(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t skip_last_eight) {
	return civ3::direct<&draw_translucent_555<Sixteenths>>(c, sprite, surface, x, y, skip_last_eight);
}

// The kernels of 1 to 15 sixteenths.
constexpr Translucent translucent_555[] = {
	&direct_555<1>, &direct_555<2>,  &direct_555<3>,  &direct_555<4>,  &direct_555<5>,
	&direct_555<6>, &direct_555<7>,  &direct_555<8>,  &direct_555<9>,  &direct_555<10>,
	&direct_555<11>, &direct_555<12>, &direct_555<13>, &direct_555<14>, &direct_555<15>,
};
constexpr rc::HostFn translucent_565[] = {
	jgl_sprite_blit_translucent_565_1,  jgl_sprite_blit_translucent_565_2,  jgl_sprite_blit_translucent_565_3,
	jgl_sprite_blit_translucent_565_4,  jgl_sprite_blit_translucent_565_5,  jgl_sprite_blit_translucent_565_6,
	jgl_sprite_blit_translucent_565_7,  jgl_sprite_blit_translucent_565_8,  jgl_sprite_blit_translucent_565_9,
	jgl_sprite_blit_translucent_565_10, jgl_sprite_blit_translucent_565_11, jgl_sprite_blit_translucent_565_12,
	jgl_sprite_blit_translucent_565_13, jgl_sprite_blit_translucent_565_14, jgl_sprite_blit_translucent_565_15,
};

} // namespace

uint32_t draw_translucent(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t level_bits,
                          civ3::gaddr<Palette> palette, uint32_t skip_last_eight) {
	const Palette own(c, sprite.palette().get());
	if (palette.addr) sprite.palette() = Palette(c, palette.addr);
	// Without a surface or pixels, the sprite keeps the palette it was given.
	if (!surface) return no_surface;
	if (!virtual_call(c, sprite.addr, sprite_slot::pixels)) return not_drawable;
	const bool rgb565 = SurfaceFormat(c, virtual_call(c, surface.addr, surface_slot::format)).rgb565() == 1;
	const auto done = [&](uint32_t result) {
		sprite.palette() = own;
		virtual_call(c, sprite.addr, sprite_slot::written, {1});
		return result;
	};
	if (sprite.bits() != 8) return done(bad_bits);
	const int32_t onto = SurfaceFormat(c, virtual_call(c, surface.addr, surface_slot::format)).bits();
	if (onto == 8) return done(ok);
	if (onto != 16) return done(bad_bits);
	if (sprite.flags() & sprite_flag::trimmed) return done(ok);
	// The level as fld loads it.
	uint8_t bytes[4];
	rc::wr32(bytes, 0, level_bits);
	const double level = rc::ldf32(bytes, 0);
	fld_fcomp(c, level, 0.0);
	if (level < 0) return done(bad_level);
	fld_fcomp(c, level, 1.0);
	if (level > 1) return done(bad_level);
	const uint32_t k = sixteenths_of(c, level);
	if (k == 0) return done(ok);
	if (rgb565)
		return done(civ3::call_method(c, translucent_565[k - 1], sprite.addr,
		                              {surface.addr, static_cast<uint32_t>(x), static_cast<uint32_t>(y), skip_last_eight}));
	return done(translucent_555[k - 1](c, sprite, surface, x, y, skip_last_eight));
}

} // namespace jgl::sprite

JGL_ADAPTER(sprite_blit, jgl::sprite::draw);
JGL_ADAPTER(sprite_blit_8_to_16, jgl::sprite::draw_8_to_16);
JGL_ADAPTER(sprite_blit_direct, jgl::sprite::draw_direct);
JGL_ADAPTER(sprite_blit_direct_8_to_16, jgl::sprite::draw_direct_8_to_16);
JGL_ADAPTER(sprite_blit_16, jgl::sprite::draw_16);
JGL_ADAPTER(sprite_blit_translucent, jgl::sprite::draw_translucent);
JGL_ADAPTER(sprite_blit_translucent_555_1, jgl::sprite::draw_translucent_555<1>);
JGL_ADAPTER(sprite_blit_translucent_555_2, jgl::sprite::draw_translucent_555<2>);
JGL_ADAPTER(sprite_blit_translucent_555_3, jgl::sprite::draw_translucent_555<3>);
JGL_ADAPTER(sprite_blit_translucent_555_4, jgl::sprite::draw_translucent_555<4>);
JGL_ADAPTER(sprite_blit_translucent_555_5, jgl::sprite::draw_translucent_555<5>);
JGL_ADAPTER(sprite_blit_translucent_555_6, jgl::sprite::draw_translucent_555<6>);
JGL_ADAPTER(sprite_blit_translucent_555_7, jgl::sprite::draw_translucent_555<7>);
JGL_ADAPTER(sprite_blit_translucent_555_8, jgl::sprite::draw_translucent_555<8>);
JGL_ADAPTER(sprite_blit_translucent_555_9, jgl::sprite::draw_translucent_555<9>);
JGL_ADAPTER(sprite_blit_translucent_555_10, jgl::sprite::draw_translucent_555<10>);
JGL_ADAPTER(sprite_blit_translucent_555_11, jgl::sprite::draw_translucent_555<11>);
JGL_ADAPTER(sprite_blit_translucent_555_12, jgl::sprite::draw_translucent_555<12>);
JGL_ADAPTER(sprite_blit_translucent_555_13, jgl::sprite::draw_translucent_555<13>);
JGL_ADAPTER(sprite_blit_translucent_555_14, jgl::sprite::draw_translucent_555<14>);
JGL_ADAPTER(sprite_blit_translucent_555_15, jgl::sprite::draw_translucent_555<15>);
