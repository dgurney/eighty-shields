// A sprite captured from an 8-bit surface: the rectangle's pixels, trimmed
// of the rows and columns at its edges that are all transparent where the
// trim flag asks, into a new jgl sprite with the surface's palette. The
// plain capture's transparent pixels are index 0xff; the ranged one's those
// of a range of indices, which the copy also turns into its transparent
// index.

#include "civ3/crt/runtime.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Bytes;
using civ3::gaddr;
using civ3::JglPalette;
using civ3::JglSprite;
using civ3::JglSurface;
using civ3::Sprite;
using civ3::Surface;
constexpr uint8_t transparent = 0xff;

// What a capture is given: the rectangle, the transparent index and range,
// the sprite's flags and whether to trim; and whether the range's pixels
// are replaced in the copy.
struct Capture {
	Surface source;
	int32_t x, y, width, height;
	uint32_t index;                    // the sprite's transparent index; its low byte replaces
	int32_t low, high;
	uint32_t flags;
	bool trim, replace;
};

uint32_t capture(rc::Cpu& c, const civ3::Sprite sprite, const Capture& a) {
	const Surface source = a.source;
	const int32_t x = a.x, y = a.y, width = a.width, height = a.height;
	if (!source || !source.jgl_surface() || !drawing_surface(c, source).lock(c)) return 3;
	civ3::direct<civ3::engine::sprite_release>(c, sprite);
	if (!width || !height) return 3;
	const JglSurface jgl = drawing_surface(c, source);
	// The surface stays taken on these returns, as the original leaves it.
	if (x + width > static_cast<int32_t>(jgl ? jgl.width(c) : 0)) return 3;
	if (y + height > static_cast<int32_t>(jgl ? jgl.height(c) : 0)) return 3;
	const JglSprite made(c, civ3::jgl_object_ptr(c)->make_sprite(c, sprite ? sprite.jgl_sprite().addr : 0, a.flags));
	sprite.jgl_sprite() = made.addr;
	sprite.flags() = a.flags;
	made.set_key(c, a.index);
	sprite.height() = height;
	sprite.width() = width;
	const auto at = [&](int32_t px, int32_t py) {
		return Bytes(c, jgl ? jgl.pixel8(c, px, py) : 0);
	};
	const auto in_range = [&](const Bytes& pixel) {
		const int32_t value = pixel.at<uint8_t>(0);
		return value >= a.low && value <= a.high;
	};
	const auto clear = [&](const Bytes& pixel) { return in_range(pixel) && a.trim; };
	Bytes row = at(x, y);
	if (!row) {
		if (jgl) jgl.unlock(c, 1);
		return 7;
	}
	const uint32_t pitch = jgl ? jgl.pitch(c) : 0;
	// The rows at the top that are all transparent.
	sprite.origin_y() = 0;
	for (int32_t r = 0; r < height; ++r) {
		bool blank = true;
		for (int32_t k = 0; k < width && blank; ++k) blank = clear(row + k);
		if (!blank) break;
		row = row + pitch;
		sprite.origin_y() += 1;
	}
	if (sprite.origin_y() == height) {
		jgl.unlock(c, 2);
		return 9;
	}
	jgl.unlock(c, 1);
	// Those at the bottom.
	row = at(x, y + height - 1);
	sprite.trimmed_height() = height - sprite.origin_y();
	for (int32_t r = 0; r < height; ++r) {
		bool blank = true;
		for (int32_t k = width; k > 0 && blank; --k) blank = clear(row + (k - 1));
		if (!blank) break;
		row = row + (0u - pitch);
		sprite.trimmed_height() -= 1;
	}
	if (!sprite.trimmed_height()) {
		jgl.unlock(c, 2);
		return 9;
	}
	jgl.unlock(c, 1);
	// The columns at the left: the fewest transparent pixels a row starts with.
	row = at(x, y + sprite.origin_y());
	sprite.origin_x() = width;
	for (int32_t r = sprite.trimmed_height(); r > 0; --r) {
		int32_t k = 0;
		while (k < width && clear(row + k)) ++k;
		if (k < sprite.origin_x()) sprite.origin_x() = k;
		row = row + pitch;
	}
	jgl.unlock(c, 1);
	// And at the right.
	row = at(x, y + sprite.origin_y());
	int32_t right = width;
	for (int32_t r = sprite.trimmed_height(); r > 0; --r) {
		int32_t k = 0;
		for (int32_t p = width; p > 0 && clear(row + (p - 1)); --p) ++k;
		if (k < right) right = k;
		row = row + pitch;
	}
	jgl.unlock(c, 1);
	sprite.trimmed_width() = width - right - sprite.origin_x();
	if (!sprite.trimmed_width()) return 9;
	const uint32_t cut_width = static_cast<uint32_t>(sprite.trimmed_width().get());
	const uint32_t cut_height = static_cast<uint32_t>(sprite.trimmed_height().get());
	const gaddr<void> buffer = civ3::direct<civ3::crt::malloc>(c, cut_height * cut_width);
	if (!buffer.addr) {
		civ3::direct<civ3::engine::sprite_release>(c, sprite);
		return 4;
	}
	row = at(x + sprite.origin_x(), y + sprite.origin_y());
	Bytes to(c, buffer);
	for (uint32_t r = 0; r < cut_height; ++r) {
		to.copy_forward(c, row, cut_width);
		if (a.replace) {
			for (uint32_t k = 0; k < cut_width; ++k)
				if (in_range(to + k)) to.at<uint8_t>(k) = static_cast<uint8_t>(a.index);
		}
		row = row + pitch;
		to = to + cut_width;
	}
	const gaddr<JglPalette> palette = jgl.palette(c);
	const uint32_t loaded = drawing_sprite(c, sprite).load(c, buffer.as<const uint8_t>(), cut_width, cut_height,
	                                                      8, a.flags, palette);
	if (loaded) {
		// The copy's block stays, as the original leaves it.
		civ3::direct<civ3::engine::sprite_release>(c, sprite);
		return loaded;
	}
	civ3::direct<civ3::crt::free>(c, buffer);
	jgl.unlock(c, 1);
	return 0;
}

} // namespace

// capture8(surface, x, y, width, height, flags, trim): 0, or 3 without a
// surface with pixels or a size, or for a rectangle past the surface's size,
// 7 where its pixel address is none, 9 where it has no pixel left after
// trimming, 4 where the copy's block cannot be had, else what the sprite's
// load gives. The sprite keeps the rectangle's size, and the trimmed one and
// where it starts in it as its cut size and origin.
uint32_t civ3::engine::sprite_capture8(rc::Cpu& c, Sprite sprite, Surface source, int32_t x, int32_t y,
                                       int32_t width, int32_t height, uint32_t flags, uint32_t trim) {
	return capture(c, sprite, {source, x, y, width, height, transparent, transparent, transparent,
	                           flags, static_cast<uint8_t>(trim) != 0, false});
}
CIV3_ADAPTER(sprite_capture8, civ3::engine::sprite_capture8);

// The ranged capture replaces pixels from low to high with index.
uint32_t civ3::engine::sprite_capture_scaled8(rc::Cpu& c, Sprite sprite, Surface source, int32_t x, int32_t y,
                                              int32_t width, int32_t height, uint32_t index, int32_t low,
                                              int32_t high, uint32_t flags, uint32_t trim) {
	return capture(c, sprite, {source, x, y, width, height, index, low, high,
	                           flags, static_cast<uint8_t>(trim) != 0, true});
}
CIV3_ADAPTER(sprite_capture_scaled8, civ3::engine::sprite_capture_scaled8);
