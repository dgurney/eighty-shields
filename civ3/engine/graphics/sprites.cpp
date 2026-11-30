// Sprites and the FLC player's drawing state.
#include "civ3/engine/sprites.h"
#include "civ3/engine/state.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"

#include <cstring>

namespace {
using civ3::FlcPlayer;
using civ3::JglPalette;
using civ3::Palette;
using civ3::Sprite;
using civ3::Surface;
namespace engine = civ3::engine;

JglPalette* palette(Palette* p) { return p ? p->jgl_palette : nullptr; }

void dimensions(Sprite* s, uint32_t w, uint32_t h) {
	s->trimmed_width = w;
	s->width = w;
	s->trimmed_height = h;
	s->height = h;
	s->origin_x = 0;
	s->origin_y = 0;
}

uint32_t deferred(Sprite* s, Surface* dest, uint32_t x, uint32_t y, uint32_t key, bool keyed) {
	Surface* temp = &civ3::sprite_temporary_surface();
	const uint32_t result = temp->Surface::read_pcx(reinterpret_cast<const char*>(s->path), nullptr, 10, 0xec, 0);
	if (result) return result;
	const uint32_t copied = keyed ? temp->Surface::copy_keyed(dest, x, y, key)
	                              : temp->Surface::copy_at(dest, x, y);
	temp->Surface::release_surface();
	return copied;
}

// The unscaled destinations share the same checks and error order.
uint32_t direct_draw_error(Sprite* s, Surface* dest) {
	if (s->path) return 0x18;
	if (!dest) return 0x10;
	if (!s->jgl_sprite || !dest->jgl_surface) return 7;
	return 0;
}

uint32_t scaled_origin(int32_t origin, uint32_t numerator, uint32_t denominator) {
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(origin) * numerator) /
	                             static_cast<int32_t>(denominator));
}

template <auto Draw, class Mode>
uint32_t scaled_draw(Sprite* s, Surface* dest, uint32_t x, uint32_t y, Mode mode, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal) {

	uint32_t oldx{};
	uint32_t oldy{};
	uint32_t oldden{};
	civ3::the_jgl()->get_sprite_scale(&oldx, &oldy, &oldden);
	civ3::the_jgl()->set_sprite_scale(sx, sy, den);
	const int32_t ox = s->origin_x, oy = s->origin_y;
	s->origin_x = scaled_origin(ox, sx, den);
	s->origin_y = scaled_origin(oy, sy, den);
	const uint32_t result = (s->*Draw)(dest, x, y, mode, pal);
	s->origin_x = ox;
	s->origin_y = oy;
	civ3::the_jgl()->set_sprite_scale(oldx, oldy, oldden);
	return result;
}

using civ3::SpriteArray;
} // namespace

civ3::Sprite* civ3::engine::sprite_construct(civ3::Sprite* s) {
	new (s) civ3::Sprite;
	s->jgl_sprite = 0;
	s->path = nullptr;
	s->palette = nullptr;
	dimensions(s, 0, 0);
	return s;
}
void civ3::engine::sprite_destruct(civ3::Sprite* s) {
	s->release();
}
// The vector deleting destructor (slot 0): with the flags' bit 1 an array
// of sprites, its count in the dword before it, destroyed by the iterator,
// else the one sprite; then the block freed where bit 0 asks.
void* civ3::Sprite::vector_deleting_destructor(uint32_t flags) {
	Sprite* s = this;
	void* block = s;
	if (flags & 2) {
		civ3::crt::ArrayHeader* array = civ3::crt::array_header<Sprite>(s);
		block = array;
		civ3::crt::eh_vector_destructor_iterator(s, Sprite::size, array->count, &engine::sprite_destruct);
	} else {
		s->release();
	}
	if (flags & 1) civ3::crt::operator_delete(block);
	return block;
}
void civ3::Sprite::release() {
	Sprite* s = this;
	if (!the_jgl()) return;
	if (s->jgl_sprite) the_jgl()->destroy_sprite(s->jgl_sprite);
	if (s->path) {
		civ3::crt::free(s->path);
		s->path = nullptr;
	}
	if (Palette* p = s->palette; p) {
		p->destruct();
		civ3::crt::operator_delete(p);
		s->palette = nullptr;
	}
	dimensions(s, 0, 0);
}
uint32_t civ3::Sprite::defer_file(const char* path, uint32_t w, uint32_t h) {
	Sprite* s = this;
	if (!path) return 0x10;
	s->release();
	const char* const source = path;
	const auto bytes = static_cast<uint32_t>(std::strlen(source)) + 1;
	void* const name = civ3::crt::malloc(bytes);
	s->path = static_cast<int8_t*>(name);
	if (!name) return 4;
	std::memmove((static_cast<char*>(name)), source, bytes);
	dimensions(s, w, h);
	return 0;
}
uint32_t civ3::Sprite::from_surface(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim) {
	Sprite* s = this;
	if (!source) return 0x10;
	if (!source->jgl_surface) return 7;
	if (drawing_surface(source)->format()->bits != 8) return 0;
	if (w > 1 && (w & 1)) --w;
	return s->capture8(source, x, y, w, h, flags, trim);
}
uint32_t civ3::Sprite::from_surface_scaled(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim) {
	Sprite* s = this;
	if (!source) return 0x10;
	if (!source->jgl_surface) return 7;
	if (drawing_surface(source)->format()->bits != 8) return 0;
	if (w > 1 && (w & 1)) --w;
	return s->capture_scaled8(source, x, y, w, h, index, low, high, flags, trim);
}
void civ3::Sprite::copy_surface(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim) {
	Sprite* s = this;
	s->from_surface(source, x, y, w, h, flags, trim);
	s->palette = source->own_palette;
	source->own_palette = nullptr;
}
void civ3::Sprite::copy_surface_scaled(Surface* source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim) {
	Sprite* s = this;
	s->from_surface_scaled(source, x, y, w, h, index, low, high, flags, trim);
	s->palette = source->own_palette;
	source->own_palette = nullptr;
}
uint32_t civ3::Sprite::draw_direct(Surface* dest, uint32_t x, uint32_t y, Palette* pal) {
	Sprite* s = this;
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s)->draw_direct(dest->jgl_surface, s->origin_x + x, s->origin_y + y, ::palette(pal));
}
uint32_t civ3::Sprite::draw_shaded(Surface* dest, uint32_t x, uint32_t y, const uint16_t* shade, Palette* pal) {
	Sprite* s = this;
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s)->draw_shaded(dest->jgl_surface, s->origin_x + x, s->origin_y + y, shade, ::palette(pal));
}
uint32_t civ3::Sprite::draw_filtered(Surface* dest, uint32_t x, uint32_t y, const uint8_t* filter, Palette* pal) {
	Sprite* s = this;
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s)->draw_filtered(dest->jgl_surface, s->origin_x + x, s->origin_y + y, filter, ::palette(pal));
}
uint32_t civ3::Sprite::draw_keyed(Surface* dest, uint32_t x, uint32_t y, uint32_t key, Palette* pal) {
	Sprite* s = this;
	if (s->path) return deferred(s, dest, x, y, key, true);
	if (!dest) return 0x10;
	if (!s->jgl_sprite || !dest->jgl_surface) return 7;
	return drawing_sprite(s)->draw_keyed(dest->jgl_surface, s->origin_x + x, s->origin_y + y, key, ::palette(pal));
}
uint32_t civ3::Sprite::draw_keyed_scaled(Surface* dest, uint32_t x, uint32_t y, uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal) {
	Sprite* s = this;
	return scaled_draw<&Sprite::draw_keyed>(s, dest, x, y, key, sx, sy, den, pal);
}
uint32_t civ3::Sprite::draw_shaded_scaled(Surface* dest, uint32_t x, uint32_t y, const uint16_t* shade, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal) {
	Sprite* s = this;
	return scaled_draw<&Sprite::draw_shaded>(s, dest, x, y, shade, sx, sy, den, pal);
}
uint32_t civ3::Sprite::draw_filtered_scaled(Surface* dest, uint32_t x, uint32_t y, const uint8_t* filter, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal) {
	Sprite* s = this;
	return scaled_draw<&Sprite::draw_filtered>(s, dest, x, y, filter, sx, sy, den, pal);
}
// The sprite onto `onto` through the alpha sprite, lightened by `under`'s
// pixels (jgl/sprite_blit_more.cpp, draw_alpha at slot 0x50).
uint32_t civ3::Sprite::draw_for_hud(Sprite* alpha, Surface* under, Surface* onto, uint32_t x, uint32_t y, Palette* pal) {
	Sprite* s = this;
	if (!under || !alpha) return 0x10;
	if (!s->jgl_sprite || !under->jgl_surface || !alpha->jgl_sprite || !onto->jgl_surface) return 7;
	return drawing_sprite(s)->draw_alpha(alpha->jgl_sprite, under->jgl_surface, onto->jgl_surface, x, y, ::palette(pal));
}
// The player list in main_gui.cpp passes its images 9 and 10 and the form's
// surface. draw_masked (jgl/sprite_blit_more.cpp) blends through the mask.
uint32_t civ3::Sprite::draw_masked(Sprite* mask, Surface* dest, uint32_t x, uint32_t y, Palette* pal) {
	Sprite* s = this;
	if (!mask || !dest) return 0x10;
	if (!s->jgl_sprite || !dest->jgl_surface || !mask->jgl_sprite) return 7;
	return drawing_sprite(s)->draw_masked(mask->jgl_sprite, dest->jgl_surface, x, y, ::palette(pal));
}
uint32_t civ3::Sprite::draw_blended(Surface* under, Surface* onto, uint32_t x, uint32_t y, const uint8_t* mode, Palette* pal) {
	Sprite* s = this;
	if (s->path) return 0x18;
	if (!under || !onto) return 0x10;
	if (!s->jgl_sprite || !onto->jgl_surface || !under->jgl_surface) return 7;
	return drawing_sprite(s)->draw_blended(under->jgl_surface, onto->jgl_surface, s->origin_x + x, s->origin_y + y, mode, ::palette(pal));
}
uint32_t civ3::Sprite::draw_tinted(Surface* dest, uint32_t x, uint32_t y, uint32_t amount, Palette* pal, uint32_t tint) {
	Sprite* s = this;
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s)->draw_tinted(dest->jgl_surface, s->origin_x + x, s->origin_y + y, amount, ::palette(pal), tint);
}
void civ3::Sprite::copy(Sprite* source) {
	Sprite* s = this;
	if (!source->jgl_sprite) return;
	s->release();
	s->path = source->path;
	s->trimmed_width = source->trimmed_width;
	s->trimmed_height = source->trimmed_height;
	s->width = source->width;
	s->height = source->height;
	s->origin_x = source->origin_x;
	s->origin_y = source->origin_y;
	s->flags = source->flags;
	s->jgl_sprite = the_jgl()->make_sprite(&s->jgl_sprite, s->flags);
	drawing_sprite(s)->set_key(0xff);
	drawing_sprite(s)->copy_from(source->jgl_sprite);
}
uint32_t civ3::Sprite::create8(uint32_t w, uint32_t h) {
	Sprite* s = this;
	s->release();
	s->jgl_sprite = the_jgl()->make_sprite(s ? &s->jgl_sprite : nullptr, 1);
	drawing_sprite(s)->set_key(0xff);
	const uint32_t result = drawing_sprite(s)->create(nullptr, w, h, 8, 1, ::palette(&primary_palette()));
	if (!result) dimensions(s, w, h);
	return result;
}
uint32_t civ3::Sprite::create_screen(uint32_t w, uint32_t h) {
	Sprite* s = this;
	s->release();
	s->jgl_sprite = the_jgl()->make_sprite(s ? &s->jgl_sprite : nullptr, 1);
	drawing_sprite(s)->set_key(0xff);
	const uint32_t* const format = engine::screen_pixel_format();
	const uint32_t result = drawing_sprite(s)->create(nullptr, w, h, (*format), 1, ::palette(&primary_palette()));
	// This variant reverses the success test of create8 in the original.
	if (result) dimensions(s, w, h);
	return 0;
}
civ3::FlcPlayer* civ3::engine::flc_player_construct(civ3::FlcPlayer* p) {
	new (p) civ3::FlcPlayer;
	sprite_construct(&p->sprite);
	p->flc = nullptr;
	p->cache = nullptr;
	p->chunk = nullptr;
	p->frame = 0;
	p->direction = -1;
	return p;
}
void civ3::FlcPlayer::release() {
	FlcPlayer* p = this;
	p->flc = nullptr;
	p->chunk = nullptr;
	p->frame = 0;
	p->direction = -1;
	if (p->cache) {
		p->cache->delete_with(3);
		p->cache = nullptr;
	}
	p->sprite.release();
}
civ3::Sprite* civ3::FlcPlayer::loaded_sprite() {
	FlcPlayer* p = this;
	return p->flc ? &p->sprite : nullptr;
}
civ3::Sprite* civ3::FlcPlayer::decode(uint32_t direction, uint32_t frame, Sprite* target) {
	FlcPlayer* p = this;
	return p->flc ? p->flc->decode_frame(direction, frame, p, target) : nullptr;
}
uint32_t civ3::Sprite::draw(Surface* dest, uint32_t x, uint32_t y, Palette* pal) {
	Sprite* s = this;
	if (s->path) return deferred(s, dest, x, y, 0, false);
	if (!dest) return 0x10;
	if (!s->jgl_sprite || !dest->jgl_surface) return 7;

	uint32_t sx{};
	uint32_t sy{};
	uint32_t den{};
	the_jgl()->get_sprite_scale(&sx, &sy, &den);
	return drawing_sprite(s)->draw(dest->jgl_surface, scaled_origin(s->origin_x, sx, den) + x, scaled_origin(s->origin_y, sy, den) + y, ::palette(pal));
}
uint32_t civ3::Sprite::draw_scaled(Surface* dest, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, Palette* pal) {
	Sprite* s = this;
	if (!dest) return 0x10;
	if (!s->jgl_sprite || !dest->jgl_surface) return 7;
	if (s->path) return deferred(s, dest, x, y, 0, false);

	uint32_t oldx{};
	uint32_t oldy{};
	uint32_t oldden{};
	the_jgl()->get_sprite_scale(&oldx, &oldy, &oldden);
	the_jgl()->set_sprite_scale(sx, sy, den);
	drawing_sprite(s)->draw(dest->jgl_surface, scaled_origin(s->origin_x, sx, den) + x, scaled_origin(s->origin_y, sy, den) + y, ::palette(pal));
	the_jgl()->set_sprite_scale(oldx, oldy, oldden);
	return 0;
}
uint32_t civ3::Sprite::draw_blended_scaled(Surface* under, Surface* onto, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, const uint8_t* mode, Palette* pal) {
	Sprite* s = this;
	if (!under) return 0x10;
	if (!s->jgl_sprite || !under->jgl_surface) return 7;

	uint32_t oldx{};
	uint32_t oldy{};
	uint32_t oldden{};
	const int32_t ox = s->origin_x, oy = s->origin_y;
	the_jgl()->get_sprite_scale(&oldx, &oldy, &oldden);
	the_jgl()->set_sprite_scale(sx, sy, den);
	s->origin_x = scaled_origin(ox, sx, den);
	s->origin_y = scaled_origin(oy, sy, den);
	const uint32_t result = drawing_sprite(s)->draw_blended_scaled(under->jgl_surface, onto->jgl_surface, s->origin_x + x, s->origin_y + y, sx, sy, den, mode, ::palette(pal));
	s->origin_x = ox;
	s->origin_y = oy;
	the_jgl()->set_sprite_scale(oldx, oldy, oldden);
	return result;
}
uint32_t civ3::FlcPlayer::attach(Flc* flc, uint32_t cache) {
	FlcPlayer* p = this;
	if (!flc) return 0x10;
	if (!flc->data) return 7;
	p->FlcPlayer::release();
	p->flc = flc;
	FlcHeader* header = flc->header;
	const uint32_t result = p->sprite.create8(header->width, header->height);
	if (result) {
		p->FlcPlayer::release();
		return result;
	}
	Sprite* main = &p->sprite;
	main->origin_x = header->left;
	main->origin_y = header->top;
	main->width = header->sprite_width;
	main->height = header->sprite_height;
	Palette* pal = flc->palette ? flc->palette : default_palette();
	if (main->jgl_sprite && pal) drawing_sprite(main)->set_palette(::palette(pal));
	if (cache) {
		const uint32_t count = header->directions;
		void* const block = civ3::crt::operator_new(count * Sprite::size + SpriteArray::header_size);
		SpriteArray* array = static_cast<SpriteArray*>(block);
		p->cache = array ? &array->first : nullptr;
		if (array) {
			array->count = count;
			civ3::crt::eh_vector_constructor_iterator(&array->first, Sprite::size, count, &engine::sprite_construct, &engine::sprite_destruct);
			const uint32_t mask = header->direction_mask;
			for (uint32_t i = 0; i < header->directions; ++i) {
				if (mask && !(mask & (1u << (i & 31)))) continue;
				Sprite* frame = &p->cache[i];
				const uint32_t made = frame->create8(header->width, header->height);
				if (made) {
					p->FlcPlayer::release();
					return made;
				}
				frame->origin_x = header->left;
				frame->origin_y = header->top;
				frame->width = header->sprite_width;
				frame->height = header->sprite_height;
				if (!p->FlcPlayer::decode(i, 0xffffffff, frame)) return 1;
			}
		}
	}
	return !p->FlcPlayer::decode(0, 0xffffffff, nullptr);
}
