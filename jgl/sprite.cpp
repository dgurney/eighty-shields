// jgl.dll's sprite object (jgl/include/jgl/sprite.h): its construction and
// destruction, its pixels made and freed, and its accessors. Its draws are
// jgl/sprite_draw.cpp's and the files beside it.
//
// The sprites' memory is counted in two globals: the pixels of every sprite
// (jgl::globals::sprite_pixels), and the bytes that trimming saved
// (0x10070d9c), which stays 0, as no sprite is trimmed
// (jgl::sprite_flag::trimmed): the makes and the free here leave out what
// the originals do with a trimmed sprite.

#include "jgl/override.h"
#include "jgl/sprite.h"

JGL_HAND_WRITTEN(object_construct);
JGL_HAND_WRITTEN(object_destruct);
JGL_HAND_WRITTEN(crt_operator_delete);
JGL_HAND_WRITTEN(crt_malloc);
JGL_HAND_WRITTEN(crt_free);
JGL_HAND_WRITTEN(sprite_object_destruct);
JGL_HAND_WRITTEN(sprite_object_free);
JGL_HAND_WRITTEN(sprite_object_make_8);
JGL_HAND_WRITTEN(sprite_object_make_16);

namespace {

using jgl::Sprite;

constexpr uint32_t out_of_memory = 4;

uint32_t virtual_call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}

// The sprite's pixels made for `width` by `height` of `bits`, `bytes` of
// them counting `counted` pixels, after its old ones are freed; the pixels
// copied from `from` (`copied` bytes of them) where it is not null.
uint32_t make(rc::Cpu& c, Sprite s, uint32_t from, uint32_t width, uint32_t height, int32_t bits, uint32_t bytes,
              uint32_t counted, uint32_t copied) {
	virtual_call(c, s.addr, jgl::sprite_slot::free);
	s.width() = static_cast<int32_t>(width);
	s.height() = static_cast<int32_t>(height);
	s.bits() = bits;
	s.bytes() = static_cast<int32_t>(bytes);
	const uint32_t pixels = civ3::call(c, jgl_crt_malloc, {bytes});
	s.pixels().set(pixels);
	if (!pixels) return out_of_memory;
	rc::wr32(c.mem, jgl::globals::sprite_pixels, rc::rd32(c.mem, jgl::globals::sprite_pixels) + counted);
	if (from) civ3::copy_forward(c, pixels, from, copied);
	s.pitch() = static_cast<int32_t>(width);
	return 0;
}

} // namespace

// The constructor (0x10007e80): of `holder`'s, with no pixels and the key
// colour index 0xff.
JGL_THISCALL(sprite_object_construct, 1) {
	const Sprite s(c, c.ecx);
	civ3::call_method(c, jgl_object_construct, s.addr);
	s.holder().set(A(0));
	s.vtable() = jgl::globals::sprite_vtable;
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
	civ3::call_import(c, jgl::imports::InitializeCriticalSection, {s.addr + 0x38});
	return s.addr;
}

// The destructor (0x10007ed0): the holder's pointer to it cleared, its lock
// deleted, its pixels freed, then the base's. The original stores its
// abstract base's vtable (0x100684e8) before the base's destructor, which
// stores its own over it before anything reads it.
JGL_THISCALL(sprite_object_destruct, 0) {
	const Sprite s(c, c.ecx);
	s.vtable() = jgl::globals::sprite_vtable;
	if (const uint32_t holder = s.holder().get()) rc::wr32(c.mem, holder, 0);
	civ3::call_import(c, jgl::imports::DeleteCriticalSection, {s.addr + 0x38});
	civ3::call_method(c, jgl_sprite_object_free, s.addr);
	civ3::call_method(c, jgl_object_destruct, s.addr);
	return c.eax;
}

// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
JGL_THISCALL(sprite_object_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, jgl_sprite_object_destruct, self);
	if (A(0) & 1) civ3::call(c, jgl_crt_operator_delete, {self});
	return self;
}

// Slot 0x08: its pixels and its rows' runs freed, and the counts taken back.
JGL_THISCALL(sprite_object_free, 0) {
	const Sprite s(c, c.ecx);
	if (const uint32_t pixels = s.pixels().get()) {
		const uint32_t width = static_cast<uint32_t>(s.width().get()), height = static_cast<uint32_t>(s.height().get());
		rc::wr32(c.mem, jgl::globals::sprite_pixels, rc::rd32(c.mem, jgl::globals::sprite_pixels) - height * width);
		civ3::call(c, jgl_crt_free, {pixels});
		s.pixels() = nullptr;
	}
	// What the original leaves in eax: the runs' pointer, 0, or what freeing
	// them returned.
	uint32_t result = 0;
	if (const uint32_t runs = s.runs().get()) {
		result = civ3::call(c, jgl_crt_free, {runs});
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
JGL_THISCALL(sprite_object_copy, 1) {
	const Sprite s(c, c.ecx), from(c, A(0));
	virtual_call(c, s.addr, jgl::sprite_slot::free);
	s.palette().set(from.palette().get());
	s.flags() = from.flags().get();
	s.height() = from.height().get();
	s.width() = from.width().get();
	s.pitch() = from.pitch().get();
	s.key() = from.key().get();
	s.bits() = from.bits().get();
	const uint32_t bytes = static_cast<uint32_t>(from.bytes().get());
	s.bytes() = from.bytes().get();
	const uint32_t pixels = civ3::call(c, jgl_crt_malloc, {bytes});
	s.pixels().set(pixels);
	civ3::copy_forward(c, pixels, from.pixels().get(), bytes);
	return s.addr;
}

// The makes of slot 0x04 (pixels, width, height, bits, unused): an 8-bit
// sprite's pixels, a byte each, and a 16-bit one's, two bytes each, of which
// the original counts and copies only a byte each.
JGL_THISCALL(sprite_object_make_8, 5) {
	const uint32_t width = A(1), height = A(2), size = width * height;
	return make(c, Sprite(c, c.ecx), A(0), width, height, 8, size, size, size);
}

JGL_THISCALL(sprite_object_make_16, 5) {
	const uint32_t width = A(1), height = A(2), size = width * height;
	return make(c, Sprite(c, c.ecx), A(0), width, height, 16, 2 * size, size, size);
}

// Slot 0x04: the sprite made of 8 or 16 bits from `pixels`, and given
// `palette` where that worked. For other bits, what the original leaves in
// eax: the fifth argument, unless it is null and the palette is set.
JGL_THISCALL(sprite_object_create, 6) {
	const uint32_t self = c.ecx, bits = A(3);
	uint32_t result;
	if (bits == 8) {
		result = civ3::call_method(c, jgl_sprite_object_make_8, self, {A(0), A(1), A(2), 8, A(4)});
	} else if (bits == 16) {
		result = civ3::call_method(c, jgl_sprite_object_make_16, self, {A(0), A(1), A(2), 0x10, A(4)});
	} else {
		result = A(4);
	}
	if (result) return result;
	virtual_call(c, self, jgl::sprite_slot::set_palette, {A(5)});
	return 0;
}

// The accessors of slots 0x10 to 0x34.
JGL_THISCALL(sprite_object_set_palette, 1) {
	rc::wr32(c.mem, c.ecx + 0x10, A(0));
	return A(0);
}
JGL_THISCALL(sprite_object_palette, 0) { return Sprite(c, c.ecx).palette().get(); }
JGL_THISCALL(sprite_object_set_key, 1) {
	Sprite(c, c.ecx).key() = static_cast<int32_t>(A(0));
	return A(0);
}
JGL_THISCALL(sprite_object_pixels, 0) { return Sprite(c, c.ecx).pixels().get(); }
JGL_THISCALL(sprite_object_bits, 0) { return static_cast<uint32_t>(Sprite(c, c.ecx).bits().get()); }
JGL_THISCALL(sprite_object_pitch, 0) { return static_cast<uint32_t>(Sprite(c, c.ecx).pitch().get()); }
JGL_THISCALL(sprite_object_width, 0) { return static_cast<uint32_t>(Sprite(c, c.ecx).width().get()); }
JGL_THISCALL(sprite_object_height, 0) { return static_cast<uint32_t>(Sprite(c, c.ecx).height().get()); }

// Graphsy slots 0x9c and 0xa0: the sprites' scale set, and copied out.
JGL_THISCALL(sprite_scale_set, 3) {
	rc::wr32(c.mem, jgl::globals::sprite_scale_x, A(0));
	rc::wr32(c.mem, jgl::globals::sprite_scale_y, A(1));
	rc::wr32(c.mem, jgl::globals::sprite_scale_unit, A(2));
	return A(0);
}

JGL_THISCALL(sprite_scale_get, 3) {
	rc::wr32(c.mem, A(0), rc::rd32(c.mem, jgl::globals::sprite_scale_x));
	rc::wr32(c.mem, A(1), rc::rd32(c.mem, jgl::globals::sprite_scale_y));
	rc::wr32(c.mem, A(2), rc::rd32(c.mem, jgl::globals::sprite_scale_unit));
	// What the original leaves in eax: y.
	return rc::rd32(c.mem, jgl::globals::sprite_scale_y);
}
