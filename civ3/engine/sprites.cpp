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
using civ3::Frame;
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

uint32_t deferred(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t key, bool keyed,
                  uint32_t depth) {
	const Surface temp = temporary_surface(c);
	const uint32_t result = civ3::direct_at<engine::pcx_read>(c, depth, temp, s.path().get().as<const char>(), Palette::none(c), 10, 0xec, 0);
	if (result) return result;
	const uint32_t copied = keyed ? civ3::direct_at<engine::surface_copy_keyed>(c, depth, temp, dest, x, y, key)
	                              : civ3::direct_at<engine::surface_copy_at>(c, depth, temp, dest, x, y);
	civ3::direct_at<engine::surface_release>(c, depth, temp);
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
uint32_t scaled_draw(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, Mode mode,
                     uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	constexpr uint32_t depth = 0x1c;
	const Frame frame(c);
	const Local<uint32_t> oldx = frame.local<uint32_t>(4);
	const Local<uint32_t> oldy = frame.local<uint32_t>(8);
	const Local<uint32_t> oldden = frame.local<uint32_t>(12);
	civ3::jgl_object_ptr(c)->get_sprite_scale_at(c, depth, oldx.ptr(), oldy.ptr(), oldden.ptr());
	civ3::jgl_object_ptr(c)->set_sprite_scale_at(c, depth, sx, sy, den);
	const int32_t ox = s.origin_x(), oy = s.origin_y();
	s.origin_x() = scaled_origin(ox, sx, den);
	s.origin_y() = scaled_origin(oy, sy, den);
	const uint32_t result = civ3::direct_at<Draw>(c, depth, s, dest, x, y, mode, pal);
	s.origin_x() = ox;
	s.origin_y() = oy;
	civ3::jgl_object_ptr(c)->set_sprite_scale_at(c, depth, oldx, oldy, oldden);
	return result;
}

// The count precedes the first sprite in the MSVC array allocation
// (sprite_vector_delete, 0x00419160).
struct SpriteArrayLayout {
	int32_t count;
	civ3::embed<Sprite> first;
};
static_assert(offsetof(SpriteArrayLayout, first) == 4);
struct SpriteArray : civ3::View<SpriteArray, SpriteArrayLayout> {
	using View::View;
	CIV3_FIELDS(count, first)

	static constexpr uint32_t header_size = offsetof(SpriteArrayLayout, first);
	static SpriteArray from_first(Sprite sprite) { return civ3::containing<SpriteArray>(sprite, header_size); }
	Sprite at(uint32_t i) const { return member_at<Sprite>(header_size + i * Sprite::size); }
};
} // namespace

civ3::Sprite civ3::engine::sprite_construct(rc::Cpu&, const civ3::Sprite s) {
	s.vtable() = CIV3_VTABLE(sprite_vtable);
	s.jgl_sprite() = 0;
	s.path() = nullptr;
	s.palette() = nullptr;
	dimensions(s, 0, 0);
	return s;
}
CIV3_ADAPTER(sprite_construct, civ3::engine::sprite_construct);

void civ3::engine::sprite_destruct(rc::Cpu& c, const civ3::Sprite s) {
	s.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<sprite_release>(c, s);
}
CIV3_ADAPTER(sprite_destruct, civ3::engine::sprite_destruct);
// The vector deleting destructor (slot 0): with the flags' bit 1 an array
// of sprites, its count in the dword before it, destroyed by the iterator,
// else the one sprite; then the block freed where bit 0 asks.
gaddr<void> civ3::engine::sprite_vector_delete(rc::Cpu& c, Sprite s, uint32_t flags) {
	gaddr<void> block = s.ptr();
	if (flags & 2) {
		const SpriteArray array = SpriteArray::from_first(s);
		block = array.ptr();
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, s.ptr(), Sprite::size, array.count(),
		                                                       code_of<&sprite_destruct>());
	} else {
		s.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::direct<sprite_release>(c, s);
	}
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, block);
	return block;
}
CIV3_ADAPTER(sprite_vector_delete, civ3::engine::sprite_vector_delete);

void civ3::engine::sprite_release(rc::Cpu& c, const civ3::Sprite s) {
	if (!jgl_object_ptr(c)) return;
	if (s.jgl_sprite()) jgl_object_ptr(c)->destroy_sprite(c, s.jgl_sprite());
	if (s.path().get()) {
		civ3::direct<civ3::crt::free>(c, s.path().get());
		s.path() = nullptr;
	}
	if (const Palette p = *s.palette(); p) {
		civ3::direct<palette_destruct>(c, p);
		civ3::direct<civ3::crt::operator_delete>(c, p.ptr());
		s.palette() = nullptr;
	}
	dimensions(s, 0, 0);
}
CIV3_ADAPTER(sprite_release, civ3::engine::sprite_release);

uint32_t civ3::engine::sprite_defer_file(rc::Cpu& c, Sprite s, gaddr<const char> path, uint32_t w, uint32_t h) {
	if (!path) return 0x10;
	civ3::direct<sprite_release>(c, s);
	const Bytes source(c, path);
	const uint32_t bytes = static_cast<uint32_t>(source.str().size()) + 1;
	const gaddr<void> name = civ3::direct<civ3::crt::malloc>(c, bytes);
	s.path().set(name.as<int8_t>());
	if (!name) return 4;
	Bytes(c, name).copy(source, bytes);
	dimensions(s, w, h);
	return 0;
}
CIV3_ADAPTER(sprite_defer_file, civ3::engine::sprite_defer_file);

uint32_t civ3::engine::sprite_from_surface(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                          int32_t w, int32_t h, uint32_t flags, uint32_t trim) {
	if (!source) return 0x10;
	if (!source.jgl_surface()) return 7;
	if (drawing_surface(c, source).format(c).bits() != 8) return 0;
	if (w > 1 && (w & 1)) --w;
	return civ3::direct<sprite_capture8>(c, s, source, x, y, w, h, flags, trim);
}
CIV3_ADAPTER(sprite_from_surface, civ3::engine::sprite_from_surface);

uint32_t civ3::engine::sprite_from_surface_scaled(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                                 int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high,
                                                 uint32_t flags, uint32_t trim) {
	if (!source) return 0x10;
	if (!source.jgl_surface()) return 7;
	if (drawing_surface(c, source).format(c).bits() != 8) return 0;
	if (w > 1 && (w & 1)) --w;
	return civ3::direct<sprite_capture_scaled8>(c, s, source, x, y, w, h, index, low, high, flags, trim);
}
CIV3_ADAPTER(sprite_from_surface_scaled, civ3::engine::sprite_from_surface_scaled);

void civ3::engine::sprite_copy_surface(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                      int32_t w, int32_t h, uint32_t flags, uint32_t trim) {
	civ3::direct<sprite_from_surface>(c, s, source, x, y, w, h, flags, trim);
	s.palette() = source.own_palette();
	source.own_palette() = nullptr;
}
CIV3_ADAPTER(sprite_copy_surface, civ3::engine::sprite_copy_surface);

void civ3::engine::sprite_copy_surface_scaled(rc::Cpu& c, Sprite s, Surface source, int32_t x, int32_t y,
                                             int32_t w, int32_t h, uint32_t index, int32_t low, int32_t high,
                                             uint32_t flags, uint32_t trim) {
	civ3::direct<sprite_from_surface_scaled>(c, s, source, x, y, w, h, index, low, high, flags, trim);
	s.palette() = source.own_palette();
	source.own_palette() = nullptr;
}
CIV3_ADAPTER(sprite_copy_surface_scaled, civ3::engine::sprite_copy_surface_scaled);

uint32_t civ3::engine::sprite_draw_direct(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(c, s).draw_direct(c, dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, palette(pal));
}
CIV3_ADAPTER(sprite_draw_direct, civ3::engine::sprite_draw_direct);

uint32_t civ3::engine::sprite_draw_shaded(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                        gaddr<const uint16_t> shade, Palette pal) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(c, s).draw_shaded(c, dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, shade, palette(pal));
}
CIV3_ADAPTER(sprite_draw_shaded, civ3::engine::sprite_draw_shaded);

uint32_t civ3::engine::sprite_draw_filtered(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                          gaddr<const uint8_t> filter, Palette pal) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(c, s).draw_filtered(c, dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, filter, palette(pal));
}
CIV3_ADAPTER(sprite_draw_filtered, civ3::engine::sprite_draw_filtered);

uint32_t civ3::engine::sprite_draw_keyed(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                       uint32_t key, Palette pal) {
	if (s.path()) return deferred(c, s, dest, x, y, key, true, 4);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	return drawing_sprite(c, s).draw_keyed(c, dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y, key, palette(pal));
}
CIV3_ADAPTER(sprite_draw_keyed, civ3::engine::sprite_draw_keyed);

uint32_t civ3::engine::sprite_draw_keyed_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                              uint32_t key, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	return scaled_draw<sprite_draw_keyed>(c, s, dest, x, y, key, sx, sy, den, pal);
}
CIV3_ADAPTER(sprite_draw_keyed_scaled, civ3::engine::sprite_draw_keyed_scaled);

uint32_t civ3::engine::sprite_draw_shaded_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                               gaddr<const uint16_t> shade, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	return scaled_draw<sprite_draw_shaded>(c, s, dest, x, y, shade, sx, sy, den, pal);
}
CIV3_ADAPTER(sprite_draw_shaded_scaled, civ3::engine::sprite_draw_shaded_scaled);

uint32_t civ3::engine::sprite_draw_filtered_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                                 gaddr<const uint8_t> filter, uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	return scaled_draw<sprite_draw_filtered>(c, s, dest, x, y, filter, sx, sy, den, pal);
}
CIV3_ADAPTER(sprite_draw_filtered_scaled, civ3::engine::sprite_draw_filtered_scaled);

// The sprite onto `onto` through the alpha sprite, lightened by `under`'s
// pixels (jgl/sprite_blit_more.cpp, draw_alpha at slot 0x50).
uint32_t civ3::engine::sprite_draw_for_hud(rc::Cpu& c, Sprite s, Sprite alpha, Surface under, Surface onto,
                                         uint32_t x, uint32_t y, Palette pal) {
	if (!under || !alpha) return 0x10;
	if (!s.jgl_sprite() || !under.jgl_surface() || !alpha.jgl_sprite() || !onto.jgl_surface()) return 7;
	return drawing_sprite(c, s).draw_alpha(c, alpha.jgl_sprite().get(), under.jgl_surface().get(), onto.jgl_surface().get(),
	                                        x, y, palette(pal));
}
CIV3_ADAPTER(sprite_draw_for_hud, civ3::engine::sprite_draw_for_hud);

// The player list in main_gui.cpp passes its images 9 and 10 and the form's
// surface. draw_masked (jgl/sprite_blit_more.cpp) blends through the mask.
uint32_t civ3::engine::sprite_draw_masked(rc::Cpu& c, Sprite s, Sprite mask, Surface dest,
                                        uint32_t x, uint32_t y, Palette pal) {
	if (!mask || !dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface() || !mask.jgl_sprite()) return 7;
	return drawing_sprite(c, s).draw_masked(c, mask.jgl_sprite().get(), dest.jgl_surface().get(), x, y, palette(pal));
}
CIV3_ADAPTER(sprite_draw_masked, civ3::engine::sprite_draw_masked);

uint32_t civ3::engine::sprite_draw_blended(rc::Cpu& c, Sprite s, Surface under, Surface onto,
                                         uint32_t x, uint32_t y, gaddr<const uint8_t> mode, Palette pal) {
	if (s.path()) return 0x18;
	if (!under || !onto) return 0x10;
	if (!s.jgl_sprite() || !onto.jgl_surface() || !under.jgl_surface()) return 7;
	return drawing_sprite(c, s).draw_blended(c, under.jgl_surface().get(), onto.jgl_surface().get(),
	                                          s.origin_x() + x, s.origin_y() + y, mode, palette(pal));
}
CIV3_ADAPTER(sprite_draw_blended, civ3::engine::sprite_draw_blended);

uint32_t civ3::engine::sprite_draw_tinted(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                        uint32_t amount, Palette pal, uint32_t tint) {
	if (const uint32_t error = direct_draw_error(s, dest)) return error;
	return drawing_sprite(c, s).draw_tinted(c, dest.jgl_surface().get(), s.origin_x() + x, s.origin_y() + y,
	                                        amount, palette(pal), tint);
}
CIV3_ADAPTER(sprite_draw_tinted, civ3::engine::sprite_draw_tinted);

void civ3::engine::sprite_copy(rc::Cpu& c, Sprite s, Sprite source) {
	if (!source.jgl_sprite()) return;
	civ3::direct<sprite_release>(c, s);
	s.path() = source.path();
	s.trimmed_width() = source.trimmed_width();
	s.trimmed_height() = source.trimmed_height();
	s.width() = source.width();
	s.height() = source.height();
	s.origin_x() = source.origin_x();
	s.origin_y() = source.origin_y();
	s.flags() = source.flags();
	s.jgl_sprite() = jgl_object_ptr(c)->make_sprite(c, s.jgl_sprite().ptr(), s.flags());
	drawing_sprite(c, s).set_key(c, 0xff);
	drawing_sprite(c, s).copy(c, source.jgl_sprite().get());
}
CIV3_ADAPTER(sprite_copy, civ3::engine::sprite_copy);

uint32_t civ3::engine::sprite_create8(rc::Cpu& c, Sprite s, uint32_t w, uint32_t h) {
	civ3::direct<sprite_release>(c, s);
	s.jgl_sprite() = jgl_object_ptr(c)->make_sprite(c, s ? s.jgl_sprite().ptr() : nullptr, 1);
	drawing_sprite(c, s).set_key(c, 0xff);
	const uint32_t result = drawing_sprite(c, s).load(c, nullptr, w, h, 8, 1, palette(primary_palette(c)));
	if (!result) dimensions(s, w, h);
	return result;
}
CIV3_ADAPTER(sprite_create8, civ3::engine::sprite_create8);

uint32_t civ3::engine::sprite_create_screen(rc::Cpu& c, Sprite s, uint32_t w, uint32_t h) {
	civ3::direct<sprite_release>(c, s);
	s.jgl_sprite() = jgl_object_ptr(c)->make_sprite(c, s ? s.jgl_sprite().ptr() : nullptr, 1);
	drawing_sprite(c, s).set_key(c, 0xff);
	const gaddr<const uint32_t> format = civ3::direct<screen_pixel_format>(c);
	const uint32_t result = drawing_sprite(c, s).load(c, nullptr, w, h, deref(c, format), 1, palette(primary_palette(c)));
	// This variant reverses the success test of create8 in the original.
	if (result) dimensions(s, w, h);
	return 0;
}
CIV3_ADAPTER(sprite_create_screen, civ3::engine::sprite_create_screen);

civ3::FlcPlayer civ3::engine::flc_player_construct(rc::Cpu& c, const civ3::FlcPlayer p) {
	civ3::direct<sprite_construct>(c, p.sprite());
	p.vtable()=CIV3_VTABLE(flc_player_vtable);
	p.flc() = nullptr;
	p.cache() = nullptr;
	p.chunk() = nullptr;
	p.frame() = 0;
	p.direction() = -1;
	return p;
}
CIV3_ADAPTER(flc_player_construct, civ3::engine::flc_player_construct);

void civ3::engine::flc_player_release(rc::Cpu& c, FlcPlayer p) {
	p.flc() = nullptr;
	p.chunk() = nullptr;
	p.frame() = 0;
	p.direction() = -1;
	if (p.cache()) {
		civ3::cast<FlcAttachment>(c, p.cache().get()).delete_owned_object(c, 3);
		p.cache() = nullptr;
	}
	civ3::direct<sprite_release>(c, p.sprite());
}
CIV3_ADAPTER(flc_player_release, civ3::engine::flc_player_release);

civ3::Sprite civ3::engine::flc_player_sprite(rc::Cpu& c, FlcPlayer p) {
	return p.flc() ? p.sprite() : Sprite::none(c);
}
CIV3_ADAPTER(flc_player_sprite, civ3::engine::flc_player_sprite);

civ3::Sprite civ3::engine::flc_player_decode(rc::Cpu& c, FlcPlayer p, uint32_t direction, uint32_t frame, Sprite target) {
	return p.flc() ? civ3::direct<flc_decode_frame>(c, *p.flc(), direction, frame, p, target) : Sprite::none(c);
}
CIV3_ADAPTER(flc_player_decode, civ3::engine::flc_player_decode);

uint32_t civ3::engine::sprite_draw(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, Palette pal) {
	if (s.path()) return deferred(c, s, dest, x, y, 0, false, 0x14);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	constexpr uint32_t depth = 0x18;
	const Frame frame(c);
	const Local<uint32_t> sx = frame.local<uint32_t>(12);
	const Local<uint32_t> sy = frame.local<uint32_t>(4);
	const Local<uint32_t> den = frame.local<uint32_t>(8);
	jgl_object_ptr(c)->get_sprite_scale_at(c, depth, sx.ptr(), sy.ptr(), den.ptr());
	return drawing_sprite(c, s).draw_at(c, depth, dest.jgl_surface().get(),
	                                    scaled_origin(s.origin_x(), sx, den) + x,
	                                    scaled_origin(s.origin_y(), sy, den) + y, palette(pal));
}
CIV3_ADAPTER(sprite_draw, civ3::engine::sprite_draw);

uint32_t civ3::engine::sprite_draw_scaled(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y,
                                        uint32_t sx, uint32_t sy, uint32_t den, Palette pal) {
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	if (s.path()) return deferred(c, s, dest, x, y, 0, false, 0x14);
	constexpr uint32_t depth = 0x1c;
	const Frame frame(c);
	const Local<uint32_t> oldx = frame.local<uint32_t>(4);
	const Local<uint32_t> oldy = frame.local<uint32_t>(12);
	const Local<uint32_t> oldden = frame.local<uint32_t>(8);
	jgl_object_ptr(c)->get_sprite_scale_at(c, depth, oldx.ptr(), oldy.ptr(), oldden.ptr());
	jgl_object_ptr(c)->set_sprite_scale_at(c, depth, sx, sy, den);
	drawing_sprite(c, s).draw_at(c, depth, dest.jgl_surface().get(), scaled_origin(s.origin_x(), sx, den) + x,
	                            scaled_origin(s.origin_y(), sy, den) + y, palette(pal));
	jgl_object_ptr(c)->set_sprite_scale_at(c, depth, oldx, oldy, oldden);
	return 0;
}
CIV3_ADAPTER(sprite_draw_scaled, civ3::engine::sprite_draw_scaled);

uint32_t civ3::engine::sprite_draw_blended_scaled(rc::Cpu& c, Sprite s, Surface under, Surface onto,
                                                uint32_t x, uint32_t y, uint32_t sx, uint32_t sy, uint32_t den,
                                                gaddr<const uint8_t> mode, Palette pal) {
	if (!under) return 0x10;
	if (!s.jgl_sprite() || !under.jgl_surface()) return 7;
	constexpr uint32_t depth = 0x24;
	const Frame frame(c);
	const Local<uint32_t> oldx = frame.local<uint32_t>(4);
	const Local<uint32_t> oldy = frame.local<uint32_t>(8);
	const Local<uint32_t> oldden = frame.local<uint32_t>(12);
	const int32_t ox = s.origin_x(), oy = s.origin_y();
	jgl_object_ptr(c)->get_sprite_scale_at(c, depth, oldx.ptr(), oldy.ptr(), oldden.ptr());
	jgl_object_ptr(c)->set_sprite_scale_at(c, depth, sx, sy, den);
	s.origin_x() = scaled_origin(ox, sx, den);
	s.origin_y() = scaled_origin(oy, sy, den);
	const uint32_t result = drawing_sprite(c, s).draw_blended_scaled_at(c, depth, under.jgl_surface().get(), onto.jgl_surface().get(),
	                                                                    s.origin_x() + x, s.origin_y() + y,
	                                                                    sx, sy, den, mode, palette(pal));
	s.origin_x() = ox;
	s.origin_y() = oy;
	jgl_object_ptr(c)->set_sprite_scale_at(c, depth, oldx, oldy, oldden);
	return result;
}
CIV3_ADAPTER(sprite_draw_blended_scaled, civ3::engine::sprite_draw_blended_scaled);

uint32_t civ3::engine::flc_player_attach(rc::Cpu& c, FlcPlayer p, Flc flc, uint32_t cache) {
	if (!flc) return 0x10;
	if (!flc.data()) return 7;
	civ3::direct<flc_player_release>(c, p);
	p.flc() = flc;
	const FlcHeader header = *flc.header();
	const uint32_t result = civ3::direct<sprite_create8>(c, p.sprite(), header.width(), header.height());
	if (result) {
		civ3::direct<flc_player_release>(c, p);
		return result;
	}
	const Sprite main = p.sprite();
	main.origin_x() = header.left();
	main.origin_y() = header.top();
	main.width() = header.sprite_width();
	main.height() = header.sprite_height();
	const Palette pal = flc.palette() ? *flc.palette() : *default_palette_ptr(c);
	if (main.jgl_sprite() && pal) drawing_sprite(c, main).set_palette(c, palette(pal));
	if (cache) {
		const uint32_t count = header.directions();
		const gaddr<void> block = civ3::direct<civ3::crt::operator_new>(c, count * Sprite::size + SpriteArray::header_size);
		const SpriteArray array = SpriteArray(c, block.as<SpriteArray>());
		p.cache() = array ? array.first().ptr() : nullptr;
		if (array) {
			array.count() = count;
			civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, array.first().ptr(), Sprite::size, count,
			                                                          code_of<&sprite_construct>(),
			                                                          code_of<&sprite_destruct>());
			const uint32_t mask = header.direction_mask();
			for (uint32_t i = 0; i < header.directions(); ++i) {
				if (mask && !(mask & (1u << (i & 31)))) continue;
				const Sprite frame = SpriteArray::from_first(*p.cache()).at(i);
				const uint32_t made = civ3::direct<sprite_create8>(c, frame, header.width(), header.height());
				if (made) {
					civ3::direct<flc_player_release>(c, p);
					return made;
				}
				frame.origin_x() = header.left();
				frame.origin_y() = header.top();
				frame.width() = header.sprite_width();
				frame.height() = header.sprite_height();
				if (!civ3::direct<flc_player_decode>(c, p, i, 0xffffffff, frame)) return 1;
			}
		}
	}
	return !civ3::direct<flc_player_decode>(c, p, 0, 0xffffffff, Sprite(c, 0));
}
CIV3_ADAPTER(flc_player_attach, civ3::engine::flc_player_attach);
