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
Sprite delete_object(rc::Cpu& c, Sprite self, uint32_t flags);
uint32_t free_pixels(rc::Cpu& c, Sprite self);
Sprite copy(rc::Cpu& c, Sprite self, Sprite from);
uint32_t make_8(rc::Cpu& c, Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height,
                uint32_t, uint32_t);
uint32_t make_16(rc::Cpu& c, Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height,
                 uint32_t, uint32_t);
uint32_t create(rc::Cpu& c, Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width, uint32_t height,
                uint32_t bits, uint32_t flag, Palette palette);
Palette set_palette(rc::Cpu&, Sprite self, Palette palette);
Palette get_palette(rc::Cpu&, Sprite self);
int32_t set_key(rc::Cpu&, Sprite self, int32_t key);
civ3::gaddr<uint8_t> pixel_data(rc::Cpu&, Sprite self);
int32_t bit_depth(rc::Cpu&, Sprite self);
int32_t pitch(rc::Cpu&, Sprite self);
int32_t width(rc::Cpu&, Sprite self);
int32_t height(rc::Cpu&, Sprite self);
int32_t scale_set(rc::Cpu& c, Graphsy, int32_t x, int32_t y, int32_t unit);
int32_t scale_get(rc::Cpu& c, Graphsy, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y, civ3::gaddr<int32_t> unit);
}

JGL_NATIVE(thiscall, jgl::sprite::delete_object, sprite_object_delete);
JGL_NATIVE(thiscall, jgl::sprite::free_pixels, sprite_object_free);
JGL_NATIVE(thiscall, jgl::sprite::copy, sprite_object_copy);
JGL_NATIVE(thiscall, jgl::sprite::make_8, sprite_object_make_8);
JGL_NATIVE(thiscall, jgl::sprite::make_16, sprite_object_make_16);
JGL_NATIVE(thiscall, jgl::sprite::create, sprite_object_create);
JGL_NATIVE(thiscall, jgl::sprite::set_palette, sprite_object_set_palette);
JGL_NATIVE(thiscall, jgl::sprite::get_palette, sprite_object_palette);
JGL_NATIVE(thiscall, jgl::sprite::set_key, sprite_object_set_key);
JGL_NATIVE(thiscall, jgl::sprite::pixel_data, sprite_object_pixels);
JGL_NATIVE(thiscall, jgl::sprite::bit_depth, sprite_object_bits);
JGL_NATIVE(thiscall, jgl::sprite::pitch, sprite_object_pitch);
JGL_NATIVE(thiscall, jgl::sprite::width, sprite_object_width);
JGL_NATIVE(thiscall, jgl::sprite::height, sprite_object_height);
JGL_NATIVE(thiscall, jgl::sprite::scale_set, sprite_scale_set);
JGL_NATIVE(thiscall, jgl::sprite::scale_get, sprite_scale_get);

namespace {

JGL_GLOBAL(sprite_pixels, sprite_pixels, uint32_t);

using jgl::Sprite;

constexpr uint32_t out_of_memory = 4;

// The sprite's pixels made for `width` by `height` of `bits`, `bytes` of
// them counting `counted` pixels, after its old ones are freed; the pixels
// copied from `from` (`copied` bytes of them) where it is not null.
uint32_t make(rc::Cpu& c, Sprite s, civ3::gaddr<const uint8_t> from, uint32_t width, uint32_t height, int32_t bits, uint32_t bytes,
              uint32_t counted, uint32_t copied) {
	s.release_pixels(c);
	s.width() = static_cast<int32_t>(width);
	s.height() = static_cast<int32_t>(height);
	s.bits() = bits;
	s.bytes() = static_cast<int32_t>(bytes);
	const civ3::gaddr<void> pixels = civ3::direct<jgl::crt::malloc>(c, bytes);
	s.pixels().set(pixels);
	if (!pixels) return out_of_memory;
	sprite_pixels(c) += counted;
	if (from) civ3::Bytes(c, pixels).copy_forward(c, civ3::Bytes(c, from), copied);
	s.pitch() = static_cast<int32_t>(width);
	return 0;
}

} // namespace

// The constructor (0x10007e80): of `holder`'s, with no pixels and the key
// colour index 0xff.
Sprite jgl::sprite::construct(rc::Cpu& c, Sprite self, civ3::gaddr<civ3::gaddr<struct Sprite>> holder) {
	const Sprite s = self;
	civ3::direct<jgl::object::construct>(c, s.as<Object>());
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
	platform::sync::initialize(civ3::Bytes(c, s.lock().ptr()).host());
	return s;
}

// The destructor (0x10007ed0): the holder's pointer to it cleared, its lock
// deleted, its pixels freed, then the base's. The original stores its
// abstract base's vtable (0x100684e8) before the base's destructor, which
// stores its own over it before anything reads it.
void jgl::sprite::destruct(rc::Cpu& c, Sprite self) {
	const Sprite s = self;
	s.vtable() = JGL_VTABLE(sprite_vtable);
	if (s.holder()) *s.holder() = 0;
	platform::sync::destroy(civ3::Bytes(c, s.lock().ptr()).host());
	civ3::direct<jgl::sprite::free_pixels>(c, s);
	civ3::direct<jgl::object::destruct>(c, s.as<Object>());
}

// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
Sprite jgl::sprite::delete_object(rc::Cpu& c, Sprite self, uint32_t flags) {
	civ3::direct<jgl::sprite::destruct>(c, self);
	if (flags & 1) civ3::direct<jgl::crt::operator_delete>(c, self.ptr());
	return self;
}

// Slot 0x08: its pixels and its rows' runs freed, and the counts taken back.
uint32_t jgl::sprite::free_pixels(rc::Cpu& c, Sprite self) {
	const Sprite s = self;
	if (const gaddr<void> pixels = s.pixels().get()) {
		const uint32_t width = static_cast<uint32_t>(s.width().get()), height = static_cast<uint32_t>(s.height().get());
		sprite_pixels(c) -= height * width;
		civ3::direct<jgl::crt::free>(c, pixels);
		s.pixels() = nullptr;
	}
	// What the original leaves in eax: the runs' pointer, 0, or what freeing
	// them returned.
	uint32_t result = 0;
	if (const gaddr<void> runs = s.runs().get()) {
		result = civ3::direct<jgl::crt::free>(c, runs);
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
Sprite jgl::sprite::copy(rc::Cpu& c, Sprite self, Sprite from) {
	const Sprite s = self;

	s.release_pixels(c);
	s.palette().set(from.palette().get());
	s.flags() = from.flags().get();
	s.height() = from.height().get();
	s.width() = from.width().get();
	s.pitch() = from.pitch().get();
	s.key() = from.key().get();
	s.bits() = from.bits().get();
	const uint32_t bytes = static_cast<uint32_t>(from.bytes().get());
	s.bytes() = from.bytes().get();
	const civ3::gaddr<void> pixels = civ3::direct<jgl::crt::malloc>(c, bytes);
	s.pixels().set(pixels);
	civ3::Bytes(c, pixels).copy_forward(c, civ3::Bytes(from.pixels()), bytes);
	return s;
}

// The makes of slot 0x04 (pixels, width, height, bits, unused): an 8-bit
// sprite's pixels, a byte each, and a 16-bit one's, two bytes each, of which
// the original counts and copies only a byte each.
uint32_t jgl::sprite::make_8(rc::Cpu& c, Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width,
                             uint32_t height, uint32_t, uint32_t) {
	const uint32_t size = width * height;
	return make(c, self, pixels, width, height, 8, size, size, size);
}

uint32_t jgl::sprite::make_16(rc::Cpu& c, Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width,
                              uint32_t height, uint32_t, uint32_t) {
	const uint32_t size = width * height;
	return make(c, self, pixels, width, height, 16, 2 * size, size, size);
}

// Slot 0x04: the sprite made of 8 or 16 bits from `pixels`, and given
// `palette` where that worked. For other bits, what the original leaves in
// eax: the fifth argument, unless it is null and the palette is set.
uint32_t jgl::sprite::create(rc::Cpu& c, Sprite self, civ3::gaddr<const uint8_t> pixels, uint32_t width,
                             uint32_t height, uint32_t bits, uint32_t flag, Palette palette) {
	uint32_t result;
	if (bits == 8) {
		result = civ3::direct<jgl::sprite::make_8>(c, self, pixels, width, height, 8, flag);
	} else if (bits == 16) {
		result = civ3::direct<jgl::sprite::make_16>(c, self, pixels, width, height, 0x10, flag);
	} else {
		result = flag;
	}
	if (result) return result;
	self.set_palette(c, palette);
	return 0;
}

// The accessors of slots 0x10 to 0x34.
jgl::Palette jgl::sprite::set_palette(rc::Cpu&, Sprite self, Palette palette) {
	self.palette() = palette;
	return palette;
}
jgl::Palette jgl::sprite::get_palette(rc::Cpu&, Sprite self) { return *self.palette(); }
int32_t jgl::sprite::set_key(rc::Cpu&, Sprite self, int32_t key) {
	self.key() = static_cast<int32_t>(key);
	return key;
}
civ3::gaddr<uint8_t> jgl::sprite::pixel_data(rc::Cpu&, Sprite self) { return self.pixels().get().as<uint8_t>(); }
int32_t jgl::sprite::bit_depth(rc::Cpu&, Sprite self) { return self.bits(); }
int32_t jgl::sprite::pitch(rc::Cpu&, Sprite self) { return self.pitch(); }
int32_t jgl::sprite::width(rc::Cpu&, Sprite self) { return self.width(); }
int32_t jgl::sprite::height(rc::Cpu&, Sprite self) { return self.height(); }

// Graphsy slots 0x9c and 0xa0: the sprites' scale set, and copied out.
int32_t jgl::sprite::scale_set(rc::Cpu& c, Graphsy, int32_t x, int32_t y, int32_t unit) {
	sprite_scale_x(c) = x;
	sprite_scale_y(c) = y;
	sprite_scale_unit(c) = unit;
	return x;
}

int32_t jgl::sprite::scale_get(rc::Cpu& c, Graphsy, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y,
                               civ3::gaddr<int32_t> unit) {
	civ3::deref(c, x) = sprite_scale_x(c).get();
	civ3::deref(c, y) = sprite_scale_y(c).get();
	civ3::deref(c, unit) = sprite_scale_unit(c).get();
	// What the original leaves in eax: y.
	return sprite_scale_y(c).get();
}

JGL_ADAPTER(sprite_object_construct, jgl::sprite::construct);
JGL_ADAPTER(sprite_object_destruct, jgl::sprite::destruct);
JGL_ADAPTER(sprite_object_delete, jgl::sprite::delete_object);
JGL_ADAPTER(sprite_object_free, jgl::sprite::free_pixels);
JGL_ADAPTER(sprite_object_copy, jgl::sprite::copy);
JGL_ADAPTER(sprite_object_make_8, jgl::sprite::make_8);
JGL_ADAPTER(sprite_object_make_16, jgl::sprite::make_16);
JGL_ADAPTER(sprite_object_create, jgl::sprite::create);
JGL_ADAPTER(sprite_object_set_palette, jgl::sprite::set_palette);
JGL_ADAPTER(sprite_object_palette, jgl::sprite::get_palette);
JGL_ADAPTER(sprite_object_set_key, jgl::sprite::set_key);
JGL_ADAPTER(sprite_object_pixels, jgl::sprite::pixel_data);
JGL_ADAPTER(sprite_object_bits, jgl::sprite::bit_depth);
JGL_ADAPTER(sprite_object_pitch, jgl::sprite::pitch);
JGL_ADAPTER(sprite_object_width, jgl::sprite::width);
JGL_ADAPTER(sprite_object_height, jgl::sprite::height);
JGL_ADAPTER(sprite_scale_set, jgl::sprite::scale_set);
JGL_ADAPTER(sprite_scale_get, jgl::sprite::scale_get);
