// Sprites and the FLC player's drawing state.
#include "civ3/engine/native/sprites.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/engine_statics.h"
#include "civ3/engine/native/flc.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {
using civ3::Bytes;
using civ3::FlcPlayer;
using civ3::gaddr;
using civ3::JglPalette;
using civ3::Local;
using civ3::Palette;
using civ3::Sprite;
using civ3::Surface;
namespace engine = civ3::engine;

CIV3_GLOBAL(temporary_surface, sprite_temporary_surface, Surface);

gaddr<JglPalette> palette(Palette p) { return p ? p.jgl_palette().get() : nullptr; }

void dimensions(Sprite s, uint32_t w, uint32_t h) {
	s.trimmed_width() = w;
	s.width() = w;
	s.trimmed_height() = h;
	s.height() = h;
	s.origin_x() = 0;
	s.origin_y() = 0;
}

uint32_t deferred(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t key, bool keyed) {
	const Surface temp = temporary_surface();
	const uint32_t result = engine::pcx_read(temp, s.path().get().as<const char>(), Palette::none(), 10, 0xec, 0);
	if (result) return result;
	const uint32_t copied = keyed ? engine::surface_copy_keyed(temp, dest, x, y, key)
	                              : engine::surface_copy_at(temp, dest, x, y);
	engine::surface_release(temp);
	return copied;
}

// The unscaled destinations share the same checks and error order.
uint32_t direct_draw_error(Sprite s, Surface dest) {
	if (s.path()) return 0x18;
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	return 0;
}

uint32_t scaled_origin(int32_t origin, uint32_t numerator, uint32_t denominator) {
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(origin) * numerator) /
	                             static_cast<int32_t>(denominator));
}

template <auto Draw, class Mode>
uint32_t scaled_draw(Sprite s, Surface dest, uint32_t x, uint32_t y, Mode mode, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {

	civ3::storage_t<uint32_t> oldx_storage{};
	const Local<uint32_t> oldx = civ3::local_view<uint32_t>(oldx_storage);
	civ3::storage_t<uint32_t> oldy_storage{};
	const Local<uint32_t> oldy = civ3::local_view<uint32_t>(oldy_storage);
	civ3::storage_t<uint32_t> oldden_storage{};
	const Local<uint32_t> oldden = civ3::local_view<uint32_t>(oldden_storage);
	civ3::jgl_object_ptr()->get_sprite_scale(oldx.ptr(), oldy.ptr(), oldden.ptr());
	civ3::jgl_object_ptr()->set_sprite_scale(sx, sy, den);
	const int32_t ox = s.origin_x(), oy = s.origin_y();
	s.origin_x() = scaled_origin(ox, sx, den);
	s.origin_y() = scaled_origin(oy, sy, den);
	const uint32_t result = Draw(s, dest, x, y, mode, pal);
	s.origin_x() = ox;
	s.origin_y() = oy;
	civ3::jgl_object_ptr()->set_sprite_scale(oldx, oldy, oldden);
	return result;
}

using civ3::SpriteArray;
} // namespace

civ3::Sprite civ3::engine::sprite_construct(const civ3::Sprite s) {
	s.vtable() = CIV3_VTABLE(sprite_vtable);
	s.jgl_sprite() = 0;
	s.path() = nullptr;
	s.palette() = nullptr;
	dimensions(s, 0, 0);
	return s;
}
void civ3::engine::sprite_destruct(const civ3::Sprite s) {
	s.vtable() = CIV3_VTABLE(sprite_vtable);
	sprite_release(s);
}
// The vector deleting destructor (slot 0): with the flags' bit 1 an array
// of sprites, its count in the dword before it, destroyed by the iterator,
// else the one sprite; then the block freed where bit 0 asks.
gaddr<void> civ3::engine::sprite_vector_delete(Sprite s, uint32_t flags) {
	gaddr<void> block = s.ptr();
	if (flags & 2) {
		const SpriteArray array = SpriteArray::from_first(s);
		block = array.ptr();
		civ3::crt::eh_vector_destructor_iterator(s.ptr(), Sprite::size, array.count(), code_of<&sprite_destruct>());
	} else {
		s.vtable() = CIV3_VTABLE(sprite_vtable);
		sprite_release(s);
	}
	if (flags & 1) civ3::crt::operator_delete(block);
	return block;
}
void civ3::engine::sprite_release(const civ3::Sprite s) {
	if (!jgl_object_ptr()) return;
	if (s.jgl_sprite()) jgl_object_ptr()->destroy_sprite(s.jgl_sprite());
	if (s.path().get()) {
		civ3::crt::free(s.path().get());
		s.path() = nullptr;
	}
	if (const Palette p = *s.palette(); p) {
		palette_destruct(p);
		civ3::crt::operator_delete(p.ptr());
		s.palette() = nullptr;
	}
	dimensions(s, 0, 0);
}
uint32_t civ3::engine::sprite_defer_file(Sprite s, gaddr<const char> path, uint32_t w, uint32_t h) {
	if (!path) return 0x10;
	sprite_release(s);
	const Bytes source(path);
	const uint32_t bytes = static_cast<uint32_t>(source.str().size()) + 1;
	const gaddr<void> name = civ3::crt::malloc(bytes);
	s.path().set(name.as<int8_t>());
	if (!name) return 4;
	Bytes(name).copy(source, bytes);
	dimensions(s, w, h);
	return 0;
}
uint32_t civ3::engine::sprite_from_surface(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim) {
	if (!source) return 0x10;
	if (!source.jgl_surface()) return 7;
	if (drawing_surface(source).format().bits() != 8) return 0;
	if (w > 1 && (w & 1)) --w;
	return sprite_capture8(s, source, x, y, w, h, flags, trim);
}
uint32_t civ3::engine::sprite_from_surface_scaled(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim) {
	if (!source) return 0x10;
	if (!source.jgl_surface()) return 7;
	if (drawing_surface(source).format().bits() != 8) return 0;
	if (w > 1 && (w & 1)) --w;
	return sprite_capture_scaled8(s, source, x, y, w, h, index, low, high, flags, trim);
}
void civ3::engine::sprite_copy_surface(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flags, uint32_t trim) {
	sprite_from_surface(s, source, x, y, w, h, flags, trim);
	s.palette() = source.own_palette();
	source.own_palette() = nullptr;
}
void civ3::engine::sprite_copy_surface_scaled(Sprite s, Surface source, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high, uint32_t flags, uint32_t trim) {
	sprite_from_surface_scaled(s, source, x, y, w, h, index, low, high, flags, trim);
	s.palette() = source.own_palette();
	source.own_palette() = nullptr;
}
uint32_t civ3::engine::sprite_draw_direct(Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s).draw_direct(dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, palette(pal));
}
uint32_t civ3::engine::sprite_draw_shaded(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint16_t> shade, Palette pal) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s).draw_shaded(dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, shade, palette(pal));
}
uint32_t civ3::engine::sprite_draw_filtered(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint8_t> filter, Palette pal) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s).draw_filtered(dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, filter, palette(pal));
}
uint32_t civ3::engine::sprite_draw_keyed(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t key, Palette pal) {
	if (s.path()) return deferred(s, dest, x, y, key, true);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	return drawing_sprite(s).draw_keyed(dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, key, palette(pal));
}
uint32_t civ3::engine::sprite_draw_keyed_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	return scaled_draw<sprite_draw_keyed>(s, dest, x, y, key, sx, sy, den, pal);
}
uint32_t civ3::engine::sprite_draw_shaded_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint16_t> shade, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	return scaled_draw<sprite_draw_shaded>(s, dest, x, y, shade, sx, sy, den, pal);
}
uint32_t civ3::engine::sprite_draw_filtered_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, gaddr<const uint8_t> filter, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	return scaled_draw<sprite_draw_filtered>(s, dest, x, y, filter, sx, sy, den, pal);
}
// The sprite onto `onto` through the alpha sprite, lightened by `under`'s
// pixels (jgl/sprite_blit_more.cpp, draw_alpha at slot 0x50).
uint32_t civ3::engine::sprite_draw_for_hud(Sprite s, Sprite alpha, Surface under, Surface onto, uint32_t x, uint32_t y, Palette pal) {
	if (!under || !alpha) return 0x10;
	if (!s.jgl_sprite() || !under.jgl_surface() || !alpha.jgl_sprite() || !onto.jgl_surface()) return 7;
	return drawing_sprite(s).draw_alpha(alpha.jgl_sprite().get(), under.jgl_surface().get(), onto.jgl_surface().get(), x, y, palette(pal));
}
// The player list in main_gui.cpp passes its images 9 and 10 and the form's
// surface. draw_masked (jgl/sprite_blit_more.cpp) blends through the mask.
uint32_t civ3::engine::sprite_draw_masked(Sprite s, Sprite mask, Surface dest, uint32_t x, uint32_t y, Palette pal) {
	if (!mask || !dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface() || !mask.jgl_sprite()) return 7;
	return drawing_sprite(s).draw_masked(mask.jgl_sprite().get(), dest.jgl_surface().get(), x, y, palette(pal));
}
uint32_t civ3::engine::sprite_draw_blended(Sprite s, Surface under, Surface onto, uint32_t x, uint32_t y, gaddr<const uint8_t> mode, Palette pal) {
	if (s.path()) return 0x18;
	if (!under || !onto) return 0x10;
	if (!s.jgl_sprite() || !onto.jgl_surface() || !under.jgl_surface()) return 7;
	return drawing_sprite(s).draw_blended(under.jgl_surface().get(), onto.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, mode, palette(pal));
}
uint32_t civ3::engine::sprite_draw_tinted(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t amount, Palette pal, uint32_t tint) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(s).draw_tinted(dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, amount, palette(pal), tint);
}
void civ3::engine::sprite_copy(Sprite s, Sprite source) {
	if (!source.jgl_sprite()) return;
	sprite_release(s);
	s.path() = source.path();
	s.trimmed_width() = source.trimmed_width();
	s.trimmed_height() = source.trimmed_height();
	s.width() = source.width();
	s.height() = source.height();
	s.origin_x() = source.origin_x();
	s.origin_y() = source.origin_y();
	s.flags() = source.flags();
	s.jgl_sprite() = jgl_object_ptr()->make_sprite(s.jgl_sprite().ptr(), s.flags());
	drawing_sprite(s).set_key(0xff);
	drawing_sprite(s).copy(source.jgl_sprite().get());
}
uint32_t civ3::engine::sprite_create8(Sprite s, uint32_t w, uint32_t h) {
	sprite_release(s);
	s.jgl_sprite() = jgl_object_ptr()->make_sprite(s ? s.jgl_sprite().ptr() : nullptr, 1);
	drawing_sprite(s).set_key(0xff);
	const uint32_t result = drawing_sprite(s).load(nullptr, w, h, 8, 1, palette(primary_palette()));
	if (!result) dimensions(s, w, h);
	return result;
}
uint32_t civ3::engine::sprite_create_screen(Sprite s, uint32_t w, uint32_t h) {
	sprite_release(s);
	s.jgl_sprite() = jgl_object_ptr()->make_sprite(s ? s.jgl_sprite().ptr() : nullptr, 1);
	drawing_sprite(s).set_key(0xff);
	const gaddr<const uint32_t> format = screen_pixel_format();
	const uint32_t result = drawing_sprite(s).load(nullptr, w, h, deref(format), 1, palette(primary_palette()));
	// This variant reverses the success test of create8 in the original.
	if (result) dimensions(s, w, h);
	return 0;
}
civ3::FlcPlayer civ3::engine::flc_player_construct(const civ3::FlcPlayer p) {
	sprite_construct(p.sprite());
	p.vtable()=CIV3_VTABLE(flc_player_vtable);
	p.flc() = nullptr;
	p.cache() = nullptr;
	p.chunk() = nullptr;
	p.frame() = 0;
	p.direction() = -1;
	return p;
}
void civ3::engine::flc_player_release(FlcPlayer p) {
	p.flc() = nullptr;
	p.chunk() = nullptr;
	p.frame() = 0;
	p.direction() = -1;
	if (p.cache()) {
		civ3::cast<FlcAttachment>(p.cache().get()).delete_owned_object(3);
		p.cache() = nullptr;
	}
	sprite_release(p.sprite());
}
civ3::Sprite civ3::engine::flc_player_sprite(FlcPlayer p) {
	return p.flc() ? p.sprite() : Sprite::none();
}
civ3::Sprite civ3::engine::flc_player_decode(FlcPlayer p, uint32_t direction, uint32_t frame, Sprite target) {
	return p.flc() ? flc_decode_frame(*p.flc(), direction, frame, p, target) : Sprite::none();
}
uint32_t civ3::engine::sprite_draw(Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal) {
	if (s.path()) return deferred(s, dest, x, y, 0, false);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;

	civ3::storage_t<uint32_t> sx_storage{};
	const Local<uint32_t> sx = civ3::local_view<uint32_t>(sx_storage);
	civ3::storage_t<uint32_t> sy_storage{};
	const Local<uint32_t> sy = civ3::local_view<uint32_t>(sy_storage);
	civ3::storage_t<uint32_t> den_storage{};
	const Local<uint32_t> den = civ3::local_view<uint32_t>(den_storage);
	jgl_object_ptr()->get_sprite_scale(sx.ptr(), sy.ptr(), den.ptr());
	return drawing_sprite(s).draw(dest.jgl_surface().get(), scaled_origin(s.origin_x(), sx, den) + x, scaled_origin(s.origin_y(), sy, den) + y, palette(pal));
}
uint32_t civ3::engine::sprite_draw_scaled(Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	if (s.path()) return deferred(s, dest, x, y, 0, false);

	civ3::storage_t<uint32_t> oldx_storage{};
	const Local<uint32_t> oldx = civ3::local_view<uint32_t>(oldx_storage);
	civ3::storage_t<uint32_t> oldy_storage{};
	const Local<uint32_t> oldy = civ3::local_view<uint32_t>(oldy_storage);
	civ3::storage_t<uint32_t> oldden_storage{};
	const Local<uint32_t> oldden = civ3::local_view<uint32_t>(oldden_storage);
	jgl_object_ptr()->get_sprite_scale(oldx.ptr(), oldy.ptr(), oldden.ptr());
	jgl_object_ptr()->set_sprite_scale(sx, sy, den);
	drawing_sprite(s).draw(dest.jgl_surface().get(), scaled_origin(s.origin_x(), sx, den) + x, scaled_origin(s.origin_y(), sy, den) + y, palette(pal));
	jgl_object_ptr()->set_sprite_scale(oldx, oldy, oldden);
	return 0;
}
uint32_t civ3::engine::sprite_draw_blended_scaled(Sprite s, Surface under, Surface onto, uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den, gaddr<const uint8_t> mode, Palette pal) {
	if (!under) return 0x10;
	if (!s.jgl_sprite() || !under.jgl_surface()) return 7;

	civ3::storage_t<uint32_t> oldx_storage{};
	const Local<uint32_t> oldx = civ3::local_view<uint32_t>(oldx_storage);
	civ3::storage_t<uint32_t> oldy_storage{};
	const Local<uint32_t> oldy = civ3::local_view<uint32_t>(oldy_storage);
	civ3::storage_t<uint32_t> oldden_storage{};
	const Local<uint32_t> oldden = civ3::local_view<uint32_t>(oldden_storage);
	const int32_t ox = s.origin_x(), oy = s.origin_y();
	jgl_object_ptr()->get_sprite_scale(oldx.ptr(), oldy.ptr(), oldden.ptr());
	jgl_object_ptr()->set_sprite_scale(sx, sy, den);
	s.origin_x() = scaled_origin(ox, sx, den);
	s.origin_y() = scaled_origin(oy, sy, den);
	const uint32_t result = drawing_sprite(s).draw_blended_scaled(under.jgl_surface().get(), onto.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, sx, sy, den, mode, palette(pal));
	s.origin_x() = ox;
	s.origin_y() = oy;
	jgl_object_ptr()->set_sprite_scale(oldx, oldy, oldden);
	return result;
}
uint32_t civ3::engine::flc_player_attach(FlcPlayer p, Flc flc, uint32_t cache) {
	if (!flc) return 0x10;
	if (!flc.data()) return 7;
	flc_player_release(p);
	p.flc() = flc;
	const FlcHeader header = *flc.header();
	const uint32_t result = sprite_create8(p.sprite(), header.width(), header.height());
	if (result) {
		flc_player_release(p);
		return result;
	}
	const Sprite main = p.sprite();
	main.origin_x() = header.left();
	main.origin_y() = header.top();
	main.width() = header.sprite_width();
	main.height() = header.sprite_height();
	const Palette pal = flc.palette() ? *flc.palette() : *default_palette_ptr();
	if (main.jgl_sprite() && pal) drawing_sprite(main).set_palette(palette(pal));
	if (cache) {
		const uint32_t count = header.directions();
		const gaddr<void> block = civ3::crt::operator_new(count * Sprite::size + SpriteArray::header_size);
		const SpriteArray array = SpriteArray(block.as<SpriteArray>());
		p.cache() = array ? array.first().ptr() : nullptr;
		if (array) {
			array.count() = count;
			civ3::crt::eh_vector_constructor_iterator(array.first().ptr(), Sprite::size, count, code_of<&sprite_construct>(), code_of<&sprite_destruct>());
			const uint32_t mask = header.direction_mask();
			for (uint32_t i = 0; i < header.directions(); ++i) {
				if (mask && !(mask & (1u << (i & 31)))) continue;
				const Sprite frame = SpriteArray::from_first(*p.cache()).at(i);
				const uint32_t made = sprite_create8(frame, header.width(), header.height());
				if (made) {
					flc_player_release(p);
					return made;
				}
				frame.origin_x() = header.left();
				frame.origin_y() = header.top();
				frame.width() = header.sprite_width();
				frame.height() = header.sprite_height();
				if (!flc_player_decode(p, i, 0xffffffff, frame)) return 1;
			}
		}
	}
	return !flc_player_decode(p, 0, 0xffffffff, Sprite(0));
}
