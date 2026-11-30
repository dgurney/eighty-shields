// jgl.dll sprite object: lifecycle, pixel allocation, and accessors.
// Trimmed sprites (sprite_flag::trimmed) never occur and their paths are omitted.

#include "jgl/crt.h"
#include "jgl/state.h"
#include "jgl/object.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/sprite.h"
#include "jgl/graphsy.h"
#include "civ3/guest/global.h"
#include "civ3/raw.h"

namespace jgl::sprite {
uint32_t make_8(Sprite* self, const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t, uint32_t);
uint32_t make_16(Sprite* self, const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t, uint32_t);
}

namespace {

JGL_GLOBAL(sprite_pixels, sprite_pixels, uint32_t);

using jgl::Sprite;

constexpr uint32_t out_of_memory = 4;

// The sprite's pixels made for `width` by `height` of `bits`, `bytes` of
// them counting `counted` pixels, after its old ones are freed; the pixels
// copied from `from` (`copied` bytes of them) where it is not null.
uint32_t make(Sprite* s, const uint8_t* from, uint32_t width, uint32_t height, int32_t bits, uint32_t bytes, uint32_t counted, uint32_t copied) {
	s->release_pixels();
	s->width = static_cast<int32_t>(width);
	s->height = static_cast<int32_t>(height);
	s->bits = bits;
	s->bytes = static_cast<int32_t>(bytes);
	uint8_t* const pixels = static_cast<uint8_t*>(jgl::crt::malloc(bytes));
	s->pixels = pixels;
	if (!pixels) return out_of_memory;
	sprite_pixels() += counted;
	if (from) civ3::copy_forward(civ3::raw_bytes(pixels), civ3::raw_bytes(from), copied);
	s->pitch = static_cast<int32_t>(width);
	return 0;
}

} // namespace

// The constructor (0x10007e80): of `holder`'s, with no pixels and the key
// colour index 0xff.
Sprite* jgl::sprite::construct(Sprite* self, struct Sprite** holder) {
	Sprite* s = self;
	jgl::object::construct(s);
	s->holder = holder;
	new (s) Sprite;
	s->unknown_08 = 0;
	s->palette = nullptr;
	s->pixels = nullptr;
	s->flags = 0;
	s->runs = nullptr;
	s->bits = 0;
	s->bytes = 0;
	s->key = 0xff;
	s->pitch = 0;
	s->width = 0;
	s->height = 0;
	// The original initializes the critical section `lock` here, which
	// nothing ever enters.
	return s;
}

// The destructor (0x10007ed0): the holder's pointer to it cleared, its
// pixels freed, then the base's; the deletion of its never-entered lock is
// left out. The original stores its abstract base's vtable (0x100684e8)
// before the base's destructor, which stores its own over it before
// anything reads it.
void jgl::Sprite::destruct() {
	Sprite* self = this;
	Sprite* s = self;
	if (s->holder) *s->holder = 0;
	s->Sprite::release_pixels();
	s->Object::destruct();
}

// Slot 0x00: destroyed, and freed for bit 0 of `flags`.
jgl::Sprite* jgl::Sprite::do_delete_object(uint32_t flags) {
	Sprite* self = this;
	self->Sprite::destruct();
	if (flags & 1) jgl::crt::operator_delete(self);
	return self;
}

// Slot 0x08: its pixels and its rows' runs freed, and the counts taken back.
uint32_t jgl::Sprite::release_pixels() {
	Sprite* self = this;
	Sprite* s = self;
	if (uint8_t* const pixels = s->pixels) {
		const uint32_t width = static_cast<uint32_t>(s->width), height = static_cast<uint32_t>(s->height);
		sprite_pixels() -= height * width;
		jgl::crt::free(pixels);
		s->pixels = nullptr;
	}
	// What the original leaves in eax: the runs' pointer, 0, or what freeing
	// them returned.
	uint32_t result = 0;
	if (void* const runs = s->runs) {
		result = jgl::crt::free(runs);
		s->runs = nullptr;
	}
	s->pitch = 0;
	s->width = 0;
	s->height = 0;
	s->flags = 0;
	s->bytes = 0;
	return result;
}

// Slot 0x0c (0x10009eb0): copy metadata and pixels without updating sprite_pixels count.
jgl::Sprite* jgl::Sprite::copy(Sprite* from) {
	Sprite* self = this;
	Sprite* s = self;
	s->release_pixels();
	s->palette = from->palette;
	s->flags = from->flags;
	s->height = from->height;
	s->width = from->width;
	s->pitch = from->pitch;
	s->key = from->key;
	s->bits = from->bits;
	const uint32_t bytes = static_cast<uint32_t>(from->bytes);
	s->bytes = from->bytes;
	uint8_t* const pixels = static_cast<uint8_t*>(jgl::crt::malloc(bytes));
	s->pixels = pixels;
	civ3::copy_forward(civ3::raw_bytes(pixels), civ3::raw_bytes(from->pixels), bytes);
	return s;
}

// The makes of slot 0x04 (pixels, width, height, bits, unused): an 8-bit
// sprite's pixels, a byte each, and a 16-bit one's, two bytes each, of which
// the original counts and copies only a byte each.
uint32_t jgl::sprite::make_8(Sprite* self, const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t, uint32_t) {
	const uint32_t size = width * height;
	return make(self, pixels, width, height, 8, size, size, size);
}

uint32_t jgl::sprite::make_16(Sprite* self, const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t, uint32_t) {
	const uint32_t size = width * height;
	return make(self, pixels, width, height, 16, 2 * size, size, size);
}

// Slot 0x04: the sprite made of 8 or 16 bits from `pixels`, and given
// `palette` where that worked. For other bits, what the original leaves in
// eax: the fifth argument, unless it is null and the palette is set.
uint32_t jgl::Sprite::create(const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t bits, uint32_t flag, Palette* palette) {
	Sprite* self = this;
	uint32_t result;
	if (bits == 8) {
		result = jgl::sprite::make_8(self, pixels, width, height, 8, flag);
	} else if (bits == 16) {
		result = jgl::sprite::make_16(self, pixels, width, height, 0x10, flag);
	} else {
		result = flag;
	}
	if (result) return result;
	self->set_palette(palette);
	return 0;
}

// The accessors of slots 0x10 to 0x34.
jgl::Palette* jgl::Sprite::do_set_palette(Palette* palette) {
	Sprite* self = this;
	self->palette = palette;
	return palette;
}
jgl::Palette* jgl::Sprite::do_get_palette() {
	Sprite* self = this;
	return self->palette;
}
int32_t jgl::Sprite::do_set_key(int32_t key) {
	Sprite* self = this;
	self->key = static_cast<int32_t>(key);
	return key;
}
uint8_t* jgl::Sprite::pixel_data() {
	Sprite* self = this;
	return static_cast<uint8_t*>(self->pixels);
}
int32_t jgl::Sprite::do_bit_depth() {
	Sprite* self = this;
	return self->bits;
}
int32_t jgl::Sprite::do_pitch() {
	Sprite* self = this;
	return self->pitch;
}
int32_t jgl::Sprite::do_width() {
	Sprite* self = this;
	return self->width;
}
int32_t jgl::Sprite::do_height() {
	Sprite* self = this;
	return self->height;
}

// Graphsy slots 0x9c and 0xa0: the sprites' scale set, and copied out.
int32_t jgl::Graphsy::scale_set(int32_t x, int32_t y, int32_t unit) {
	sprite_scale_x() = x;
	sprite_scale_y() = y;
	sprite_scale_unit() = unit;
	return x;
}

int32_t jgl::Graphsy::scale_get(int32_t* x, int32_t* y, int32_t* unit) {
	(*x) = sprite_scale_x();
	(*y) = sprite_scale_y();
	(*unit) = sprite_scale_unit();
	// What the original leaves in eax: y.
	return sprite_scale_y();
}

