// A sprite captured from an 8-bit surface (docs/re/engine-drawing.md,
// "Capturing sprites"): the rectangle's pixels, trimmed of the rows and
// columns at its edges that are all transparent where the trim flag asks,
// into a new jgl sprite with the surface's palette. The plain capture's
// transparent pixels are index 0xff; the ranged one's those of a range of
// indices, which the copy also turns into its transparent index.

#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(sprite_release);

namespace {

// The jgl surface's slots it calls, thiscall: its pixels taken (lock) and
// given back (unlock(1); unlock(2) after a capture that found nothing),
// the address of a pixel, its size, pitch and palette.
constexpr uint32_t lock = 0x10, pixel_at = 0x14, unlock = 0x24, width_slot = 0xd8, height_slot = 0xdc,
	pitch_slot = 0xe0, palette_slot = 0xe8;
// jgl's: a new sprite (owner field, flags); the sprite's transparent index
// and its load (pixels, width, height, bits, flags, palette).
constexpr uint32_t create_sprite = 0x80, sprite_transparent = 0x18, sprite_load = 0x04;
constexpr uint8_t transparent = 0xff;

} // namespace

namespace {

// What a capture is given: the rectangle, the transparent index and range,
// the sprite's flags and whether to trim; and whether the range's pixels
// are replaced in the copy.
struct Capture {
	uint32_t source;
	int32_t x, y, width, height;
	uint32_t index;                    // the sprite's transparent index; its low byte replaces
	int32_t low, high;
	uint32_t flags;
	bool trim, replace;
};

uint32_t capture(rc::Cpu& c, const civ3::Sprite sprite, const Capture& a) {
	const civ3::Surface source(c, a.source);
	const int32_t x = a.x, y = a.y, width = a.width, height = a.height;
	if (!source.addr || !source.jgl_surface() || !civ3::call_virtual(c, source.jgl_surface(), lock)) return 3;
	civ3::call_method(c, civ3_sprite_release, sprite.addr);
	if (!width || !height) return 3;
	const uint32_t jgl = source.jgl_surface();
	const auto slot = [&](uint32_t s, std::initializer_list<uint32_t> args = {}) {
		return jgl ? civ3::call_virtual(c, jgl, s, args) : 0;
	};
	// The surface stays taken on these returns, as the original leaves it.
	if (x + width > static_cast<int32_t>(slot(width_slot))) return 3;
	if (y + height > static_cast<int32_t>(slot(height_slot))) return 3;
	const uint32_t global = rc::rd32(c.mem, civ3::globals::jgl);
	const uint32_t made = civ3::call_virtual(c, global, create_sprite, {sprite.addr ? sprite.addr + 4 : 0, a.flags});
	sprite.jgl_sprite() = made;
	sprite.flags() = a.flags;
	civ3::call_virtual(c, made, sprite_transparent, {a.index});
	sprite.height() = height;
	sprite.width() = width;
	const auto at = [&](int32_t px, int32_t py) {
		return slot(pixel_at, {static_cast<uint32_t>(px), static_cast<uint32_t>(py)});
	};
	const auto in_range = [&](uint32_t p) {
		const int32_t v = rc::rd8(c.mem, p);
		return v >= a.low && v <= a.high;
	};
	const auto clear = [&](uint32_t p) { return in_range(p) && a.trim; };
	uint32_t row = at(x, y);
	if (!row) {
		slot(unlock, {1});
		return 7;
	}
	const uint32_t pitch = slot(pitch_slot);
	// The rows at the top that are all transparent.
	sprite.origin_y() = 0;
	for (int32_t r = 0; r < height; ++r) {
		bool blank = true;
		for (int32_t k = 0; k < width && blank; ++k) blank = clear(row + k);
		if (!blank) break;
		row += pitch;
		sprite.origin_y() += 1;
	}
	if (sprite.origin_y() == height) {
		slot(unlock, {2});
		return 9;
	}
	slot(unlock, {1});
	// Those at the bottom.
	row = at(x, y + height - 1);
	sprite.uncut_height() = height - sprite.origin_y();
	for (int32_t r = 0; r < height; ++r) {
		bool blank = true;
		for (int32_t k = width; k > 0 && blank; --k) blank = clear(row + k - 1);
		if (!blank) break;
		row -= pitch;
		sprite.uncut_height() -= 1;
	}
	if (!sprite.uncut_height()) {
		slot(unlock, {2});
		return 9;
	}
	slot(unlock, {1});
	// The columns at the left: the fewest transparent pixels a row starts with.
	row = at(x, y + sprite.origin_y());
	sprite.origin_x() = width;
	for (int32_t r = sprite.uncut_height(); r > 0; --r) {
		int32_t k = 0;
		while (k < width && clear(row + k)) ++k;
		if (k < sprite.origin_x()) sprite.origin_x() = k;
		row += pitch;
	}
	slot(unlock, {1});
	// And at the right.
	row = at(x, y + sprite.origin_y());
	int32_t right = width;
	for (int32_t r = sprite.uncut_height(); r > 0; --r) {
		int32_t k = 0;
		for (int32_t p = width; p > 0 && clear(row + p - 1); --p) ++k;
		if (k < right) right = k;
		row += pitch;
	}
	slot(unlock, {1});
	sprite.unknown_10() = width - right - sprite.origin_x();
	if (!sprite.unknown_10()) return 9;
	const uint32_t cut_width = static_cast<uint32_t>(sprite.unknown_10().get());
	const uint32_t cut_height = static_cast<uint32_t>(sprite.uncut_height().get());
	const uint32_t buffer = civ3::direct<civ3::crt::malloc>(c, cut_height * cut_width).addr;
	if (!buffer) {
		civ3::call_method(c, civ3_sprite_release, sprite.addr);
		return 4;
	}
	row = at(x + sprite.origin_x(), y + sprite.origin_y());
	for (uint32_t r = 0, to = buffer; r < cut_height; ++r, row += pitch, to += cut_width) {
		civ3::copy_forward(c, to, row, cut_width);
		if (a.replace)
			for (uint32_t k = 0; k < cut_width; ++k)
				if (in_range(to + k)) rc::wr8(c.mem, to + k, static_cast<uint8_t>(a.index));
	}
	const uint32_t palette = civ3::call_virtual(c, jgl, palette_slot);
	const uint32_t loaded = civ3::call_virtual(c, sprite.jgl_sprite(), sprite_load,
	                                           {buffer, cut_width, cut_height, 8, a.flags, palette});
	if (loaded) {
		// The copy's block stays, as the original leaves it.
		civ3::call_method(c, civ3_sprite_release, sprite.addr);
		return loaded;
	}
	civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(buffer));
	slot(unlock, {1});
	return 0;
}

int32_t arg(const rc::Cpu& c, int k) { return static_cast<int32_t>(rc::rd32(c.mem, c.esp + 4 + 4 * k)); }

} // namespace

// capture8(surface, x, y, width, height, flags, trim): 0, or 3 without a
// surface with pixels or a size, or for a rectangle past the surface's size,
// 7 where its pixel address is none, 9 where it has no pixel left after
// trimming, 4 where the copy's block cannot be had, else what the sprite's
// load gives. The sprite keeps the rectangle's size, and the trimmed one and
// where it starts in it as its cut size and origin.
CIV3_THISCALL(sprite_capture8, 7) {
	return capture(c, civ3::Sprite(c, c.ecx),
	               {A(0), arg(c, 1), arg(c, 2), arg(c, 3), arg(c, 4), transparent, transparent, transparent, A(5),
	                rc::rd8(c.mem, c.esp + 4 * 7) != 0, false});
}

// capture_scaled8(surface, x, y, width, height, index, low, high, flags,
// trim): the same, its transparent pixels those from low to high, which
// become `index` in the sprite.
CIV3_THISCALL(sprite_capture_scaled8, 10) {
	return capture(c, civ3::Sprite(c, c.ecx),
	               {A(0), arg(c, 1), arg(c, 2), arg(c, 3), arg(c, 4), A(5), arg(c, 6),
	                arg(c, 7), A(8), rc::rd8(c.mem, c.esp + 4 * 10) != 0, true});
}
