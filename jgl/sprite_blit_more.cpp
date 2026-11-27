// More of the sprites' draws (jgl/include/jgl/sprite.h): the 8-bit sprites'
// draws onto 8-bit surfaces, and the draws of sprite slots 0x50, 0x58, 0x88
// and 0x8c with their kernels.
//
// As jgl/sprite_draw.cpp's, the originals keep their loops' state in statics
// of jgl's .data, which every read of them follows their own function's write
// of on every path (`recomp scratch game_gog/Conquests/jgl.dll 10070e84
// 10070edc` and `... 10070dd0 10070e34`), and the hand-written draws keep it
// in C++ locals (civ3/state/shadow_known.cpp has them as the shadow check's
// known differences).

#include "jgl/blit.h"
#include "jgl/sprite.h"

namespace jgl::sprite {

namespace {

constexpr uint32_t ok = 0;
constexpr uint32_t bad_format = 1;
constexpr uint32_t no_pixels = 3;
constexpr uint32_t no_palette = 0x10;
constexpr uint32_t bad_bits = 0x17;
constexpr uint32_t past_end = 0x1b;

using blit::u32;

// The key colour of 16-bit surfaces, RGB555 magenta, which the blended
// draws read as where `onto` shows `under`.
constexpr uint16_t magenta = 0x7c1f;

// The sprite's palette, or the global holder's, which the originals take
// without asking whether there is a holder.
civ3::gaddr<Palette> palette_of(rc::Cpu& c, Sprite sprite) {
	const gaddr<Palette> own = sprite.palette().get();
	return own ? own : global_palette_holder(c)->palette().get();
}

// The palette's table of 16-bit pixels of the surface's format, which is
// RGB555 (SurfaceFormat): the originals' error for another format is left
// out.
civ3::gaddr<uint16_t> table_of(rc::Cpu& c, Palette palette) { return palette.rgb555_table(c); }

// The sprite's rectangle at (x, y), the local at `depth` below the entry
// esp, clipped to `surface`'s clip: whether anything is left.
bool clipped(rc::Cpu& c, Sprite sprite, Surface surface, Rect r, int32_t x, int32_t y, uint32_t depth) {
	r.left() = x;
	r.top() = y;
	r.right() = static_cast<int32_t>(u32(sprite.width()) + u32(x));
	r.bottom() = static_cast<int32_t>(u32(sprite.height()) + u32(y));
	return blit::clip(c, surface, r, depth);
}

// A blended pixel: the sprite's `index` at `to`, a palette index below 0xe0,
// else a level of `shades` (0xe0 to 0xef are levels 0xf to 0x1e, 0xf0 to
// 0xfe levels 0 to 0xe) of the pixel there, or of `under`'s where that is
// the key colour. The level's table is the pixel's bits OR'd with the
// level's above bit 15, which a pixel with bit 15 set shares with the
// level's lowest bit.
// It takes guest memory's base, which the draws keep in a local: their
// writes would otherwise make the compiler load it again for each access.
void blend(rc::Cpu& c, uint32_t index, civ3::gaddr<uint16_t> table, civ3::gaddr<const uint16_t> shades, gaddr<uint8_t> under,
           gaddr<uint8_t> to) {
	if (index < 0xe0) {
		civ3::Bytes(c, to).at<uint16_t>(0) = (civ3::Bytes(c, table) + 2 * index).at<uint16_t>(0).get();
		return;
	}
	const uint32_t level = index < 0xf0 ? index - 0xd1 : index - 0xf0;
	const uint16_t there = civ3::Bytes(c, to).at<uint16_t>(0).get();
	const uint32_t pixel = there == magenta ? civ3::Bytes(c, under).at<uint16_t>(0).get() : there;
	civ3::Bytes(c, to).at<uint16_t>(0) = civ3::Bytes(c, shades).at<uint16_t>(2 * (level << 15 | pixel)).get();
}

// An 8-bit sprite onto an 8-bit surface: its indices below `transparent`.
uint32_t draw_8_to_8_from(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t transparent) {
	if (!sprite.pixels().get() || !surface || !surface.lock_pixels(c)) return no_pixels;
	const blit::Scale scale(c);
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = surface.get_pitch(c);
	return blit::walk_8_to_8(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                         [&](gaddr<uint8_t> from, gaddr<uint8_t> to) {
		                         const uint8_t index = civ3::Bytes(c, from).at<uint8_t>(0).get();
		                         if (index < transparent) civ3::Bytes(c, to).at<uint8_t>(0) = index;
	                         });
}

} // namespace

// An 8-bit sprite onto an 8-bit surface, but its indices 0xfe and 0xff.
uint32_t draw_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	return draw_8_to_8_from(c, sprite, surface, x, y, 0xfe);
}

// The same but for its index 0xff alone (sprite slot 0x5c's).
uint32_t draw_direct_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	return draw_8_to_8_from(c, sprite, surface, x, y, 0xff);
}

// Scaled, the original loads `colour` into al and then clears eax before
// each row, so its scaled walks draw the shape in index 0.
uint32_t draw_keyed_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint8_t colour) {
	if (!sprite.pixels().get() || !surface || !surface.lock_pixels(c)) return no_pixels;
	const blit::Scale scale(c);
	const blit::Ratios ratios(scale);
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = surface.get_pitch(c);
	const uint8_t drawn = scale.unscaled() ? colour : 0;
	return blit::walk_8_to_8(c, sprite, surface, x, y, scale, ratios, from_pitch, to_pitch, 0x1c,
	                         [&](gaddr<uint8_t> from, gaddr<uint8_t> to) {
		                         if (civ3::Bytes(c, from).at<uint8_t>(0).get() < 0xfe) civ3::Bytes(c, to).at<uint8_t>(0) = drawn;
	                         });
}

// Sprite slot 0x50: an 8-bit sprite and an 8-bit alpha sprite of its size
// onto a 16-bit surface. The palette is the sprite's for the draw alone.
uint32_t draw_alpha(rc::Cpu& c, Sprite sprite, Sprite alpha, Surface under, Surface onto, int32_t x, int32_t y,
                    civ3::gaddr<Palette> palette) {
	if (under.format(c).bits() != 16) return bad_bits;
	if (sprite.bit_depth(c) != 8) return bad_bits;
	if (alpha.bit_depth(c) != 8) return bad_bits;
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	const uint32_t result = civ3::direct<draw_alpha_8_to_16>(c, sprite, alpha, under, onto, x, y);
	sprite.palette() = own;
	return result;
}

// Sprite slot 0x58: an 8-bit sprite onto a 16-bit surface at (x, y) through
// an 8-bit mask sprite, which is read at the sprite's index of each pixel.
// Where the sprite's index is not 0xff, the palette's red, green and blue of
// it (asked for whatever the mask) where the mask is not 0xff, blended with
// the pixel there by (mask + 1) / 256 in each of red, green and blue, each a
// byte that the sum wraps; where the mask is 0, the palette's pixel is
// written first and that blended by 1 / 256. The surface is walked from its
// pixel at (x, y) by its bounds' width, unclipped, and the draw stops with
// 0x1b at the first pixel past the surface's last row's end, where the
// width and height give it. The pixel's address locks the surface once more,
// which the original never undoes. The palette is the sprite's for the draw
// alone; it is the sprite's own where none is given, which the original
// takes without asking whether it has one. Its tests of graphsy's IsRGB565
// (slot 0xb4) are left out, which answers 0 (SurfaceFormat).
uint32_t draw_masked(rc::Cpu& c, Sprite sprite, Sprite mask, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<Palette> palette) {
	const uint32_t height = surface.get_height(c);
	const uint32_t area = height * surface.get_width(c);
	const uint32_t last = area - surface.get_width(c) * u32(y) - u32(x);
	if (surface.format(c).bits() != 16) return bad_bits;
	if (sprite.bit_depth(c) != 8) return bad_bits;
	if (mask.bit_depth(c) != 8) return bad_bits;
	const uint32_t skip = surface.get_width(c) - u32(sprite.width());
	const gaddr<uint8_t> pixels = sprite.pixel_data(c);
	const gaddr<uint8_t> through = mask.pixel_data(c);
	const gaddr<uint8_t> to = surface.pixel(c, u32(x), u32(y)).as<uint8_t>();
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	const auto pixel = [](uint32_t red, uint32_t green, uint32_t blue) {
		return static_cast<uint16_t>((red >> 3) << 10 | (green >> 3) << 5 | blue >> 3);
	};
	uint32_t at = 0, index = 0;
	for (int32_t row = 0; row < sprite.height(); ++row) {
		for (int32_t column = 0; column < sprite.width(); ++column, ++at, ++index) {
			if (static_cast<int32_t>(at) > static_cast<int32_t>(last)) {
				sprite.palette() = own;
				return past_end;
			}
			const uint32_t i = (civ3::Bytes(c, pixels) + index).at<uint8_t>(0).get();
			if (i == 0xff) continue;
			const civ3::gaddr<uint8_t> rgb = Palette(c, sprite.palette().get()).entry_colour(c, i);
			const uint32_t red = civ3::Bytes(c, rgb).at<uint8_t>(0).get(), green = (civ3::Bytes(c, rgb) + 1).at<uint8_t>(0).get(), blue = (civ3::Bytes(c, rgb) + 2).at<uint8_t>(0).get();
			const uint32_t m = (civ3::Bytes(c, through) + index).at<uint8_t>(0).get();
			if (m == 0xff) continue;
			const gaddr<uint8_t> dst = to + 2 * at;
			if (m == 0) civ3::Bytes(c, dst).at<uint16_t>(0) = pixel(red, green, blue);
			const uint32_t a = m + 1, rest = 0x100 - a;
			const uint32_t there = civ3::Bytes(c, dst).at<uint16_t>(0).get();
			const auto mix = [&](uint32_t mine, uint32_t theirs) { return ((mine * rest >> 8) + (theirs * a >> 8)) & 0xff; };
			civ3::Bytes(c, dst).at<uint16_t>(0) = pixel(mix(red, there >> 7 & 0xf8), mix(green, there >> 2 & 0xf8), mix(blue, there << 3 & 0xf8));
		}
		at += skip;
	}
	sprite.palette() = own;
	return ok;
}

// Where the sprite has neither index 0xff nor alpha 0xff: its palette's
// pixel where the alpha is 0, else that pixel with `under`'s added to it in
// each of red, green and blue, scaled by alpha / 256, which can carry into
// the next one's bits. Only `under` is unlocked, more often than locked.
// The alpha sprite is walked with the sprite's pitch, and `onto` with
// `under`'s.
uint32_t draw_alpha_8_to_16(rc::Cpu& c, Sprite sprite, Sprite alpha, Surface under, Surface onto, int32_t x,
                            int32_t y) {
	const Palette palette(c, palette_of(c, sprite));
	if (!palette) {
		under.unlock(c, 1);
		return no_palette;
	}
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = under.get_pitch(c);
	const civ3::gaddr<uint16_t> table = table_of(c, palette);
	// The rectangle where the original's frame has it (ebp-0x14).
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<Rect> r_storage{};
	const Rect r = civ3::local_view<Rect>(r_storage);
	if (!clipped(c, sprite, under, r, x, y, depth)) {
		under.unlock_at(c, depth, 1);
		return ok;
	}
	const uint32_t left = u32(r.left()), top = u32(r.top());
	const uint32_t offset = (top - u32(y)) * from_pitch - u32(x) + left;
	gaddr<uint8_t> from = sprite.pixels().get().as<uint8_t>() + offset, through = alpha.pixels().get().as<uint8_t>() + offset;
	gaddr<uint8_t> from_under = under.bits16_at(c, depth).as<uint8_t>() + 2 * (to_pitch * top + left);
	gaddr<uint8_t> to = onto.bits16_at(c, depth).as<uint8_t>() + 2 * (to_pitch * top + left);
	const uint32_t rows = u32(r.bottom()) - top, width = u32(r.right()) - left;
	const uint32_t next = from_pitch - width, to_next = 2 * (to_pitch - width);
	// A channel at bits 3 to 7 of the sprite's and `under`'s, the sum's.
	const auto channel = [](uint32_t mine, uint32_t theirs, uint32_t a) { return ((theirs * a >> 8) + mine) >> 3; };
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = width; k != 0; --k, from += 1, through += 1, from_under += 2, to += 2) {
			const uint32_t index = civ3::Bytes(c, from).at<uint8_t>(0).get();
			if (index >= 0xff) continue;
			const uint32_t a = civ3::Bytes(c, through).at<uint8_t>(0).get();
			if (a >= 0xff) continue;
			const uint32_t mine = (civ3::Bytes(c, table) + 2 * index).at<uint16_t>(0).get();
			if (a == 0) {
				civ3::Bytes(c, to).at<uint16_t>(0) = static_cast<uint16_t>(mine);
				continue;
			}
			const uint32_t theirs = civ3::Bytes(c, from_under).at<uint16_t>(0).get();
			const uint32_t red = channel(mine >> 7 & 0xf8, theirs >> 7 & 0xf8, a);
			const uint32_t green = channel(mine >> 2 & 0xf8, theirs >> 2 & 0xf8, a);
			const uint32_t blue = channel(mine << 3 & 0xf8, theirs << 3 & 0xf8, a);
			civ3::Bytes(c, to).at<uint16_t>(0) = static_cast<uint16_t>(red << 10 | green << 5 | blue);
		}
		from += next;
		through += next;
		from_under += to_next;
		to += to_next;
	}
	under.unlock_at(c, depth, 2);
	return ok;
}

// Sprite slot 0x8c: the palette is the sprite's for the draw alone.
uint32_t draw_blended(rc::Cpu& c, Sprite sprite, Surface under, Surface onto, int32_t x, int32_t y,
                      civ3::gaddr<const uint16_t> shades, civ3::gaddr<Palette> palette) {
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	const uint32_t result = civ3::direct<draw_blended_8_to_16>(c, sprite, under, x, y, shades, onto);
	sprite.palette() = own;
	return result;
}

// Sprite slot 0x88: the same scaled, where x and y scale alike.
uint32_t draw_blended_scaled(rc::Cpu& c, Sprite sprite, Surface under, Surface onto, int32_t x, int32_t y,
                             int32_t scale_x, int32_t scale_y, int32_t unit, civ3::gaddr<const uint16_t> shades,
                             civ3::gaddr<Palette> palette) {
	if (scale_x != scale_y) return bad_format;
	const Palette own(c, sprite.palette().get());
	if (palette) sprite.palette() = Palette(c, palette);
	const uint32_t result =
	    civ3::direct<draw_blended_scaled_8_to_16>(c, sprite, under, x, y, scale_x, unit, shades, onto);
	sprite.palette() = own;
	return result;
}

// The blended draw, unscaled: a scaled one unlocks `under` twice and draws
// nothing. `onto` is locked for nothing first, and walked with `under`'s
// pitch from its first row on.
uint32_t draw_blended_8_to_16(rc::Cpu& c, Sprite sprite, Surface under, int32_t x, int32_t y, civ3::gaddr<const uint16_t> shades,
                              Surface onto) {
	if (!onto) return no_pixels;
	onto.bits16(c);
	if (!sprite.pixels().get() || !under || !under.lock_pixels(c)) return no_pixels;
	const Palette palette(c, palette_of(c, sprite));
	if (!palette) {
		under.unlock(c, 1);
		return no_palette;
	}
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = under.get_pitch(c);
	const civ3::gaddr<uint16_t> table = table_of(c, palette);
	if (!blit::Scale(c).unscaled()) {
		under.unlock(c, 2);
		return ok;
	}
	// The rectangle where the original's frame has it (ebp-0x10).
	constexpr uint32_t depth = 0x14;
	civ3::storage_t<Rect> r_storage{};
	const Rect r = civ3::local_view<Rect>(r_storage);
	if (!clipped(c, sprite, under, r, x, y, depth)) {
		under.unlock_at(c, depth, 1);
		return ok;
	}
	const uint32_t left = u32(r.left()), top = u32(r.top());
	gaddr<uint8_t> from = sprite.pixels().get().as<uint8_t>() + ((top - u32(y)) * from_pitch - u32(x) + left);
	gaddr<uint8_t> from_under = under.bits16_at(c, depth).as<uint8_t>() + 2 * (to_pitch * top + left);
	const uint32_t onto_pitch = onto.get_pitch_at(c, depth);
	gaddr<uint8_t> to = onto.bits16_at(c, depth).as<uint8_t>() + 2 * (onto_pitch * top + left);
	const uint32_t rows = u32(r.bottom()) - top, width = u32(r.right()) - left;
	const uint32_t next = from_pitch - width, to_next = 2 * (to_pitch - width);
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = width; k != 0;) {
			// Index 0xff draws nothing, so eight of it are passed over at
			// once (#385). Nothing is written between their reads, so this
			// reads what the pixel loop would.
			if (k >= 8 && civ3::Bytes(c, from).fits(8) && civ3::Bytes(c, from).at<uint64_t>(0).get() == ~uint64_t{0}) {
				k -= 8;
				from += 8;
				from_under += 16;
				to += 16;
				continue;
			}
			const uint32_t index = civ3::Bytes(c, from).at<uint8_t>(0).get();
			if (index < 0xff) blend(c, index, table, shades, from_under, to);
			--k;
			from += 1;
			from_under += 2;
			to += 2;
		}
		from += next;
		from_under += to_next;
		to += to_next;
	}
	under.unlock_at(c, depth, 2);
	return ok;
}

// The blended draw scaled by the sprites' scale over `unit` (graphsy slot
// 0x9c's, which the exe's callers set to `scale` over `unit` first), where
// the scale is not below 0: it clips the scaled rectangle, but walks the
// sprite from its first pixel on, every other pixel of each row and the
// rows the step's whole part gives, and unlocks nothing. `onto` is walked
// with `under`'s pitch.
uint32_t draw_blended_scaled_8_to_16(rc::Cpu& c, Sprite sprite, Surface under, int32_t x, int32_t y,
                                     int32_t scale, int32_t unit, civ3::gaddr<const uint16_t> shades, Surface onto) {
	if (!onto) return no_pixels;
	const gaddr<uint8_t> onto_pixels = onto.bits16(c).as<uint8_t>();
	blit::Scale s(c);
	s.unit = unit;
	const blit::Ratios ratios(s);
	const uint32_t top = u32(y) + blit::ftol(ratios.y);
	const uint32_t left = u32(x) + blit::ftol(ratios.x);
	const uint32_t right = left + blit::ftol(static_cast<double>(sprite.width().get()) * ratios.x);
	const uint32_t bottom = top + blit::ftol(static_cast<double>(sprite.height().get()) * ratios.y);
	// The rectangle where the original's frame has it (ebp-0x14).
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<Rect> r_storage{};
	const Rect r = civ3::local_view<Rect>(r_storage);
	r.left() = static_cast<int32_t>(left);
	r.top() = static_cast<int32_t>(top);
	r.right() = static_cast<int32_t>(right);
	r.bottom() = static_cast<int32_t>(bottom);
	if (!blit::clip(c, under, r, depth)) {
		under.unlock_at(c, depth, 1);
		return ok;
	}
	const Palette palette(c, palette_of(c, sprite));
	if (!palette) {
		under.unlock_at(c, depth, 1);
		return no_palette;
	}
	const uint32_t from_pitch = static_cast<uint32_t>(sprite.pitch().get());
	const uint32_t to_pitch = under.get_pitch_at(c, depth);
	const uint32_t to_left = u32(r.left()), to_top = u32(r.top());
	const uint32_t offset = 2 * (to_pitch * to_top + to_left);
	gaddr<uint8_t> from = sprite.pixels().get().as<uint8_t>();
	gaddr<uint8_t> from_under = under.bits16_at(c, depth).as<uint8_t>() + offset;
	gaddr<uint8_t> to = onto_pixels + offset;
	uint32_t rows = u32(r.bottom()) - to_top;
	const uint32_t width = u32(r.right()) - to_left;
	const uint32_t to_next = 2 * (to_pitch - width);
	// The step through the sprite for each pixel of the surface, in 16.16
	// fixed point, as idiv makes it.
	const int32_t n = static_cast<int32_t>(u32(unit) << 16), d = blit::magnitude(scale);
	if (d == 0 || (n == INT32_MIN && d == -1)) civ3::divide_error(c, "a sprite's blended blit");
	const uint32_t step = u32(n / d);
	const civ3::gaddr<uint16_t> table = table_of(c, palette);
	if (scale < 0) return ok;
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
			const uint32_t index = civ3::Bytes(c, from).at<uint8_t>(0).get();
			if (index < 0xff) blend(c, index, table, shades, from_under, to);
			from += 2;
			from_under += 2;
			to += 2;
			counter -= 0x10000;
		} while (static_cast<int32_t>(counter) >= 0);
		from_under += to_next;
		to += to_next;
		from += next;
	} while (--rows != 0);
	return ok;
}

} // namespace jgl::sprite

JGL_ADAPTER(sprite_blit_8_to_8, jgl::sprite::draw_8_to_8);
JGL_ADAPTER(sprite_blit_direct_8_to_8, jgl::sprite::draw_direct_8_to_8);
JGL_ADAPTER(sprite_blit_keyed_8_to_8, jgl::sprite::draw_keyed_8_to_8);
JGL_ADAPTER(sprite_blit_alpha, jgl::sprite::draw_alpha);
JGL_ADAPTER(sprite_blit_alpha_8_to_16, jgl::sprite::draw_alpha_8_to_16);
JGL_ADAPTER(sprite_blit_masked, jgl::sprite::draw_masked);
JGL_ADAPTER(sprite_blit_blended, jgl::sprite::draw_blended);
JGL_ADAPTER(sprite_blit_blended_scaled, jgl::sprite::draw_blended_scaled);
JGL_ADAPTER(sprite_blit_blended_8_to_16, jgl::sprite::draw_blended_8_to_16);
JGL_ADAPTER(sprite_blit_blended_scaled_8_to_16, jgl::sprite::draw_blended_scaled_8_to_16);
