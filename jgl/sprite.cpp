// jgl.dll's sprite object (jgl/include/jgl/sprite.h): its construction and
// destruction, its pixels made and freed, and its accessors. Its draws are
// jgl/sprite_draw.cpp's and the files beside it.
//
// The sprites' memory is counted in two globals: the pixels of every sprite
// (jgl::globals::sprite_pixels), and the bytes that trimming saved
// (0x10070d9c), which stays 0, as no sprite is trimmed
// (jgl::sprite_flag::trimmed): the makes and the free here leave out what
// the originals do with a trimmed sprite.

#include "jgl/crt.h"
#include "jgl/object.h"
#include "platform/sync.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/sprite.h"
#include "jgl/graphsy.h"
#include "civ3/guest/bytes.h"

namespace jgl::sprite {
Sprite delete_object(Sprite self, uint32_t flags);
uint32_t free_pixels(Sprite self);
Sprite copy(Sprite self, Sprite from);
uint32_t make_8(Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t, uint32_t);
uint32_t make_16(Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t, uint32_t);
uint32_t create(Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t bits, uint32_t flag, Palette palette);
Palette set_palette(Sprite self, Palette palette);
Palette get_palette(Sprite self);
int32_t set_key(Sprite self, int32_t key);
civ3::gaddr<uint8_t> pixel_data(Sprite self);
int32_t bit_depth(Sprite self);
int32_t pitch(Sprite self);
int32_t width(Sprite self);
int32_t height(Sprite self);
int32_t scale_set(Graphsy, int32_t x, int32_t y, int32_t unit);
int32_t scale_get(Graphsy, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y, civ3::gaddr<int32_t> unit);
}

namespace {

JGL_GLOBAL(sprite_pixels, sprite_pixels, uint32_t);

using jgl::Sprite;

constexpr uint32_t out_of_memory = 4;

// The sprite's pixels made for `width` by `height` of `bits`, `bytes` of
// them counting `counted` pixels, after its old ones are freed; the pixels
// copied from `from` (`copied` bytes of them) where it is not null.
uint32_t make(Sprite s, civ3::gaddr<const uint8_t> from, uint32_t width, uint32_t height, int32_t bits, uint32_t bytes, uint32_t counted, uint32_t copied) {
	s.release_pixels();
	s.width() = static_cast<int32_t>(width);
	s.height() = static_cast<int32_t>(height);
	s.bits() = bits;
	s.bytes() = static_cast<int32_t>(bytes);
	const civ3::gaddr<void> pixels = jgl::crt::malloc(bytes);
	s.pixels().set(pixels);
	if (!pixels) return out_of_memory;
	sprite_pixels() += counted;
	if (from) civ3::Bytes(pixels).copy_forward(civ3::Bytes(from), copied);
	s.pitch() = static_cast<int32_t>(width);
	return 0;
}

} // namespace

// The constructor (0x10007e80): of `holder`'s, with no pixels and the key
// colour index 0xff.
Sprite jgl::sprite::construct(Sprite self, civ3::gaddr<civ3::gaddr<struct Sprite>> holder) {
	const Sprite s = self;
	jgl::object::construct(s.as<Object>());
	s.holder().set(holder);
	s.vtable() = JGL_VTABLE(sprite_vtable);
	s.unknown_08() = 0;
	s.palette() = nullptr;
	s.pixels() = nullptr;
	s.flags() = 0;
	s.runs() = nullptr;
	s.bits() = 0;
	s.bytes() = 0;
	s.key() = 0xff;
	s.pitch() = 0;
	s.width() = 0;
	s.height() = 0;
	platform::sync::initialize(civ3::Bytes(s.lock().ptr()).host());
	return s;
}

// The destructor (0x10007ed0): the holder's pointer to it cleared, its lock
// deleted, its pixels freed, then the base's. The original stores its
// abstract base's vtable (0x100684e8) before the base's destructor, which
// stores its own over it before anything reads it.
void jgl::sprite::destruct(Sprite self) {
	const Sprite s = self;
	s.vtable() = JGL_VTABLE(sprite_vtable);
	if (s.holder()) *s.holder() = 0;
	platform::sync::destroy(civ3::Bytes(s.lock().ptr()).host());
	jgl::sprite::free_pixels(s);
	jgl::object::destruct(s.as<Object>());
}

// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
Sprite jgl::sprite::delete_object(Sprite self, uint32_t flags) {
	jgl::sprite::destruct(self);
	if (flags & 1) jgl::crt::operator_delete(self.ptr());
	return self;
}

// Slot 0x08: its pixels and its rows' runs freed, and the counts taken back.
uint32_t jgl::sprite::free_pixels(Sprite self) {
	const Sprite s = self;
	if (const gaddr<void> pixels = s.pixels().get()) {
		const uint32_t width = static_cast<uint32_t>(s.width().get()), height = static_cast<uint32_t>(s.height().get());
		sprite_pixels() -= height * width;
		jgl::crt::free(pixels);
		s.pixels() = nullptr;
	}
	// What the original leaves in eax: the runs' pointer, 0, or what freeing
	// them returned.
	uint32_t result = 0;
	if (const gaddr<void> runs = s.runs().get()) {
		result = jgl::crt::free(runs);
		s.runs() = nullptr;
	}
	s.pitch() = 0;
	s.width() = 0;
	s.height() = 0;
	s.flags() = 0;
	s.bytes() = 0;
	return result;
}

// Slot 0x0c (0x10009eb0, the exe's sprite_copy, civ3/engine/sprites.cpp): its
// pixels freed (slot 0x08), then `from`'s palette, flags, sizes, pitch, key,
// bits and pixels copied into new ones from malloc, which it doesn't test.
// The pixels' count (jgl::globals::sprite_pixels) is left as it was, so the
// free of the copy takes back pixels that nothing counted. `from` copied
// from itself is freed first: no pixels. The original copies a trimmed
// sprite's runs too; none is trimmed (jgl::sprite_flag::trimmed), and
// both have none after the free.
Sprite jgl::sprite::copy(Sprite self, Sprite from) {
	const Sprite s = self;

	s.release_pixels();
	s.palette().set(from.palette().get());
	s.flags() = from.flags().get();
	s.height() = from.height().get();
	s.width() = from.width().get();
	s.pitch() = from.pitch().get();
	s.key() = from.key().get();
	s.bits() = from.bits().get();
	const uint32_t bytes = static_cast<uint32_t>(from.bytes().get());
	s.bytes() = from.bytes().get();
	const civ3::gaddr<void> pixels = jgl::crt::malloc(bytes);
	s.pixels().set(pixels);
	civ3::Bytes(pixels).copy_forward(civ3::Bytes(from.pixels()), bytes);
	return s;
}

// The makes of slot 0x04 (pixels, width, height, bits, unused): an 8-bit
// sprite's pixels, a byte each, and a 16-bit one's, two bytes each, of which
// the original counts and copies only a byte each.
uint32_t jgl::sprite::make_8(Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t, uint32_t) {
	const uint32_t size = width * height;
	return make(self, pixels, width, height, 8, size, size, size);
}

uint32_t jgl::sprite::make_16(Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t, uint32_t) {
	const uint32_t size = width * height;
	return make(self, pixels, width, height, 16, 2 * size, size, size);
}

// Slot 0x04: the sprite made of 8 or 16 bits from `pixels`, and given
// `palette` where that worked. For other bits, what the original leaves in
// eax: the fifth argument, unless it is null and the palette is set.
uint32_t jgl::sprite::create(Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height, uint32_t bits, uint32_t flag, Palette palette) {
	uint32_t result;
	if (bits == 8) {
		result = jgl::sprite::make_8(self, pixels, width, height, 8, flag);
	} else if (bits == 16) {
		result = jgl::sprite::make_16(self, pixels, width, height, 0x10, flag);
	} else {
		result = flag;
	}
	if (result) return result;
	self.set_palette(palette);
	return 0;
}

// The accessors of slots 0x10 to 0x34.
jgl::Palette jgl::sprite::set_palette(Sprite self, Palette palette) {
	self.palette() = palette;
	return palette;
}
jgl::Palette jgl::sprite::get_palette(Sprite self) { return *self.palette(); }
int32_t jgl::sprite::set_key(Sprite self, int32_t key) {
	self.key() = static_cast<int32_t>(key);
	return key;
}
civ3::gaddr<uint8_t> jgl::sprite::pixel_data(Sprite self) { return self.pixels().get().as<uint8_t>(); }
int32_t jgl::sprite::bit_depth(Sprite self) { return self.bits(); }
int32_t jgl::sprite::pitch(Sprite self) { return self.pitch(); }
int32_t jgl::sprite::width(Sprite self) { return self.width(); }
int32_t jgl::sprite::height(Sprite self) { return self.height(); }

// Graphsy slots 0x9c and 0xa0: the sprites' scale set, and copied out.
int32_t jgl::sprite::scale_set(Graphsy, int32_t x, int32_t y, int32_t unit) {
	sprite_scale_x() = x;
	sprite_scale_y() = y;
	sprite_scale_unit() = unit;
	return x;
}

int32_t jgl::sprite::scale_get(Graphsy, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y, civ3::gaddr<int32_t> unit) {
	civ3::deref(x) = sprite_scale_x().get();
	civ3::deref(y) = sprite_scale_y().get();
	civ3::deref(unit) = sprite_scale_unit().get();
	// What the original leaves in eax: y.
	return sprite_scale_y().get();
}

