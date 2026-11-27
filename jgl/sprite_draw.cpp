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

#include "civ3/engine/rectangle.h"
#include "jgl/blit.h"
#include "jgl/keyed.h"
#include "jgl/sprite.h"

namespace jgl::sprite {

namespace {

constexpr uint32_t ok = 0;
constexpr uint32_t no_pixels = 3;
constexpr uint32_t bad_level = 3;
constexpr uint32_t not_drawable = 7;
constexpr uint32_t no_palette = 0x10;
constexpr uint32_t no_surface = 0x10;
constexpr uint32_t bad_bits = 0x17;

} // namespace

uint32_t draw(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, civ3::gaddr<Palette> palette) {
	if (!surface || !sprite.pixel_data(c)) return not_drawable;
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	// The draw of the sprite's kind onto the surface's, and the sprite's own
	// palette back, whatever it gave.
	const auto done = [&](uint32_t result) {
		sprite.palette() = own;
		sprite.written(c, 1);
		return result;
	};
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return done(bad_bits);
	const int32_t onto = surface.format(c).bits();
	if (onto != 8 && onto != 16) return done(bad_bits);
	// The original's draws of a trimmed sprite are left out, as no sprite is
	// trimmed (sprite_flag::trimmed).
	if (bits == 16) return done(civ3::direct<draw_16>(c, sprite, surface, x, y));
	if (onto == 16) return done(civ3::direct<draw_8_to_16>(c, sprite, surface, x, y));
	return done(civ3::direct<draw_8_to_8>(c, sprite, surface, x, y));
}

// Sprite slot 0x5c: as draw(), but the 8-bit sprites' index 0xfe is drawn
// too, and a 16-bit sprite is not drawn.
uint32_t draw_direct(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<Palette> palette) {
	if (!surface || !sprite.pixel_data(c)) return not_drawable;
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	const auto done = [&](uint32_t result) {
		sprite.palette() = own;
		sprite.written(c, 1);
		return result;
	};
	const int32_t bits = sprite.bits();
	if (bits != 8 && bits != 16) return done(bad_bits);
	const int32_t onto = surface.format(c).bits();
	if (bits == 16 || (onto != 8 && onto != 16)) return done(bad_bits);
	if (onto == 16) return done(civ3::direct<draw_direct_8_to_16>(c, sprite, surface, x, y));
	return done(civ3::direct<draw_direct_8_to_8>(c, sprite, surface, x, y));
}

// A 16-bit sprite onto a surface of 16-bit pixels (or one of 8, whose pixels
// it writes as 16 bits all the same), unscaled: the scaled and the mirrored
// draws draw nothing.
uint32_t draw_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	if (!sprite.pixels().get() || !surface) return no_pixels;
	if (sprite.key() >= 0) {
		// The key's index into the palette's pixel: the surface's palette,
		// which the original asks for again, or the global one.
		Palette palette(c, surface.get_palette(c));
		if (palette) {
			palette = Palette(c, surface.get_palette(c));
		} else if (const PaletteHolder holder = *global_palette_holder(c)) {
			palette = *holder.palette();
		}
		if (palette) {
			// The table of the surface's format, which is RGB555 (SurfaceFormat).
			const civ3::gaddr<uint16_t> table = palette.rgb555_table(c);
			sprite.key() = (civ3::Bytes(c, table) + 2 * (static_cast<uint32_t>(sprite.key()) & 0xff)).at<uint16_t>(0).get();
		}
	}
	const uint16_t key = static_cast<uint16_t>(sprite.key());
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = surface.get_pitch(c);
	const int32_t unit = blit::magnitude(sprite_scale_unit(c));
	if (blit::magnitude(sprite_scale_x(c)) != unit || blit::magnitude(sprite_scale_y(c)) != unit) {
		surface.unlock(c, 1);
		return ok;
	}
	// The sprite's rectangle on the surface, clipped, where the original's
	// frame has it (ebp-0x14), for IntersectRect.
	civ3::storage_t<Rect> r_storage{};
	const Rect r = civ3::local_view<Rect>(r_storage);
	r.left() = x;
	r.top() = y;
	r.right() = static_cast<int32_t>(static_cast<uint32_t>(sprite.width().get()) + static_cast<uint32_t>(x));
	r.bottom() = static_cast<int32_t>(static_cast<uint32_t>(sprite.height().get()) + static_cast<uint32_t>(y));
	const Rect clip = surface.clip_rect_at(c, 0x18);
	if (!platform::rect::intersect(civ3::rect_storage(c, r), civ3::rect_storage(c, r), civ3::rect_storage(c, clip))) {
		surface.unlock_at(c, 0x18, 1);
		return ok;
	}
	if (sprite_scale_x(c) < 0 ||
	    sprite_scale_y(c) < 0) {
		surface.unlock_at(c, 0x18, 1);
		return ok;
	}
	const uint32_t left = static_cast<uint32_t>(r.left().get()), top = static_cast<uint32_t>(r.top().get());
	gaddr<void> from = sprite.pixels().get() +
	                2 * ((top - static_cast<uint32_t>(y)) * from_pitch - static_cast<uint32_t>(x) + left);
	gaddr<uint8_t> to = surface.bits16_at(c, 0x18).as<uint8_t>() + 2 * (to_pitch * top + left);
	const uint32_t rows = static_cast<uint32_t>(r.bottom().get()) - top;
	const uint32_t width = static_cast<uint32_t>(r.right().get()) - left;
	// The intersection is not empty, so neither count is 0. The stack audit's
	// build keeps the pixel loop, whose reads and writes it records.
#ifdef RC_STACK_AUDIT
	constexpr bool audited = true;
#else
	constexpr bool audited = false;
#endif
	for (uint32_t row = rows; row != 0; --row, from += 2 * from_pitch, to += 2 * to_pitch) {
		const civ3::Bytes source(c, from), destination(c, to);
		if (!audited && source.disjoint(destination, uint64_t{2} * width)) {
			keyed::copy(destination.contiguous_data(), source.contiguous_data(), width, key);
			continue;
		}
		for (uint32_t k = 0; k != width; ++k) {
			const uint16_t pixel = source.at<uint16_t>(2 * k).get();
			if (pixel != key) destination.at<uint16_t>(2 * k) = pixel;
		}
	}
	surface.unlock_at(c, 0x18, 1);
	return ok;
}

namespace {

// An 8-bit sprite onto a 16-bit surface, through the palette's table of the
// surface's format: `pixel(table, index, to)` draws the sprite's pixel of
// `index` onto the surface's at `to`, with the table's address.
template <class Pixel>
uint32_t draw_8_to_16_with(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, Pixel pixel) {
	if (!sprite.pixels().get() || !surface || !surface.lock_pixels(c)) return no_pixels;
	// The sprite's palette, or the global holder's, which the original
	// takes without asking whether there is a holder.
	Palette palette = *sprite.palette();
	if (!palette) palette = *global_palette_holder(c)->palette();
	if (!palette) {
		surface.unlock(c, 1);
		return no_palette;
	}
	const blit::Scale scale(c);
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = surface.get_pitch(c);
	// The table of the surface's format, which is RGB555 (SurfaceFormat).
	const civ3::Bytes table(c, palette.rgb555_table(c));
	return blit::walk_8_to_16(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                          [&](gaddr<uint8_t> from, gaddr<uint8_t> to) {
		                          const uint8_t index = civ3::Bytes(c, from).at<uint8_t>(0);
		                          pixel(table, index, civ3::Bytes(c, to));
	                          });
}

// The same, but for the indices from `transparent` on.
uint32_t draw_8_to_16_from(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t transparent) {
	return draw_8_to_16_with(c, sprite, surface, x, y, [&](const civ3::Bytes& table, uint32_t index, const civ3::Bytes& to) {
		if (index < transparent) to.at<uint16_t>(0) = table.at<uint16_t>(2 * index).get();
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
	return draw_8_to_16_with(c, sprite, surface, x, y, [&](const civ3::Bytes& table, uint32_t index, const civ3::Bytes& to) {
		if (index < transparent) {
			const uint16_t colour = table.at<uint16_t>(2 * index);
			to.at<uint16_t>(0) = blit::blend_555(Sixteenths, colour, to.at<uint16_t>(0));
		}
	});
}

namespace {

// The edges between the levels' sixteenths lie 1/32 off them (jgl's float at
// 0x1006843c).
constexpr double thirty_second = 0.03125;

// The sixteenth nearest the level, from 0 (nothing drawn) to 15, as the
// original finds it: in a tree of tests against the edges, each made as a
// sixteenth plus or minus 1/32, whose ties go to the even sixteenth.
// A NaN takes 8, and anything above 15/16 takes 15.
uint32_t sixteenths_of(double level) {
	// Whether the level is above k/16 + 1/32, or below k/16 - 1/32 (both false for NaN).
	const auto above = [&](uint32_t k) { return level > k / 16.0 + thirty_second; };
	const auto below = [&](uint32_t k) { return level < k / 16.0 - thirty_second; };
	if (!above(8)) {
		if (!below(8)) return 8;
		if (above(4)) {
			if (above(6)) return 7;
			return below(6) ? 5 : 6;
		}
		if (!below(4)) return 4;
		if (above(2)) return 3;
		if (!below(2)) return 2;
		return level > thirty_second ? 1 : 0;
	}
	if (!above(12)) {
		if (!below(12)) return 12;
		if (above(10)) return 11;
		return below(10) ? 9 : 10;
	}
	if (!above(14)) return below(14) ? 13 : 14;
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

} // namespace

uint32_t draw_translucent(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t level_bits,
                          civ3::gaddr<Palette> palette, uint32_t skip_last_eight) {
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	// Without a surface or pixels, the sprite keeps the palette it was given.
	if (!surface) return no_surface;
	if (!sprite.pixel_data(c)) return not_drawable;
	const auto done = [&](uint32_t result) {
		sprite.palette() = own;
		sprite.written(c, 1);
		return result;
	};
	if (sprite.bits() != 8) return done(bad_bits);
	const int32_t onto = surface.format(c).bits();
	if (onto == 8) return done(ok);
	if (onto != 16) return done(bad_bits);
	const double level = static_cast<double>(std::bit_cast<float>(level_bits));
	if (level < 0.0) return done(bad_level);
	if (level > 1.0) return done(bad_level);
	const uint32_t k = sixteenths_of(level);
	if (k == 0) return done(ok);
	// The original's RGB565 kernels are left out, as every surface is RGB555
	// (SurfaceFormat).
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
