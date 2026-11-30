// jgl's objects' classes: each class's identity, its original vtable, and
// the methods called through it, each the function its vtable's slot holds.
#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/object.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"
#include "jgl/vtable_methods.h"
#include "civ3/guest/jgl_override.h"
#include "civ3/guest/vtable.h"

// jgl::object_vtable
civ3::Vtable jgl::Object::class_vtable() const { return JGL_VTABLE(object_vtable); }
uint32_t jgl::Object::delete_object(uint32_t) { civ3::detail::vtable_dropped_trap("jgl::object_vtable", 0x0, "interface_vtables"); }

// jgl::object_node_vtable
civ3::Vtable jgl::ObjectNode::class_vtable() const { return JGL_VTABLE(object_node_vtable); }
uint32_t jgl::ObjectNode::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::object::node_scalar_deleting_destructor(this, a0))); }

// jgl::surface_vtable
civ3::Vtable jgl::Surface::class_vtable() const { return JGL_VTABLE(surface_vtable); }
uint32_t jgl::Surface::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::surface::scalar_deleting_destructor(this, a0))); }
uint32_t jgl::Surface::create(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::surface::create(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3); }
uint32_t jgl::Surface::destroy() { return jgl::surface::destroy(this); }
uint8_t* jgl::Surface::pixel(int32_t a0, int32_t a1) { return jgl::surface::pixel(this, a0, a1); }
uint8_t* jgl::Surface::lock_pixels() { return jgl::surface::lock(this); }
uint8_t* jgl::Surface::pixel8(int32_t a0, int32_t a1) { return jgl::surface::pixel_sized(this, a0, a1); }
uint8_t* jgl::Surface::bits8() { return jgl::surface::lock_sized(this); }
uint16_t* jgl::Surface::pixel16(int32_t a0, int32_t a1) { return reinterpret_cast<uint16_t*>(jgl::surface::pixel_sized(this, a0, a1)); }
uint16_t* jgl::Surface::bits16() { return reinterpret_cast<uint16_t*>(jgl::surface::lock_sized(this)); }
uint32_t jgl::Surface::unlock(uint32_t a0) { return static_cast<uint32_t>(jgl::surface::unlock(this, static_cast<int32_t>(a0))); }
uint32_t jgl::Surface::hold_dc() { return jgl::surface::hold_dc(this); }
uint32_t jgl::Surface::release_dc(uint32_t a0) { return static_cast<uint32_t>(jgl::surface::release_dc(this, static_cast<int32_t>(a0))); }
uint32_t jgl::Surface::set_clip(Rect* a0) { return jgl::surface::set_clip(this, a0); }
uint32_t jgl::Surface::copy_masked_area(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7) { return jgl::surface::draw_behind(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), static_cast<int32_t>(a3), static_cast<int32_t>(a4), static_cast<int32_t>(a5), static_cast<int32_t>(a6), a7); }
uint32_t jgl::Surface::copy_rects(Surface* a0, Rect* a1, Rect* a2) { return jgl::surface::stretch_to(this, a0, a1, a2); }
uint32_t jgl::Surface::fill(Rect* a0, int32_t a1) { return jgl::surface::fill(this, a0, a1); }
uint32_t jgl::Surface::tint(Rect* a0, int32_t a1, int32_t a2) { return jgl::surface::tint(this, a0, a1, a2); }
uint32_t jgl::Surface::shade(Rect* a0, Surface* a1, int32_t a2, const uint16_t* a3) { return jgl::surface::shade(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::replace_colour(Rect* a0, uint32_t a1, uint32_t a2) { return jgl::surface::replace(this, a0, a1, a2); }
uint32_t jgl::Surface::remap(Rect* a0, const uint8_t* a1) { return jgl::surface::remap(this, a0, a1); }
uint32_t jgl::Surface::line(int32_t a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4, uint32_t a5) { return jgl::surface::line(this, a0, a1, a2, a3, a4, a5); }
uint32_t jgl::Surface::copy_at(Surface* a0, uint32_t a1, uint32_t a2) { return jgl::surface::draw(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2)); }
uint32_t jgl::Surface::copy_keyed(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(static_cast<void*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
uint32_t jgl::Surface::copy_blended(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
uint32_t jgl::Surface::copy_shaded(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
uint32_t jgl::Surface::copy_filtered(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
void jgl::Surface::select_font(Font** a0) { jgl::surface::select_font(this, a0); }
void jgl::Surface::deselect_font() { jgl::surface::deselect_font(this); }
void jgl::Surface::set_text_index(uint32_t a0) { jgl::surface::text_index(this, static_cast<uint16_t>(a0)); }
void jgl::Surface::set_text_rgb(uint32_t a0, uint32_t a1, uint32_t a2) { jgl::surface::text_rgb(this, static_cast<uint8_t>(a0), static_cast<uint8_t>(a1), static_cast<uint8_t>(a2)); }
void jgl::Surface::text_out(uint32_t a0, uint32_t a1, const char* a2, uint32_t a3) { jgl::surface::text_out(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1), a2, static_cast<int32_t>(a3)); }
uint32_t jgl::Surface::get_clear_colour() { return jgl::surface::clear_colour(this); }
uint32_t jgl::Surface::reset_clip() { return jgl::surface::reset_clip(this); }
uint32_t jgl::Surface::get_clip(Rect* a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::surface::get_clip(this, a0))); }
jgl::Rect* jgl::Surface::clip_rect() { return jgl::surface::clip(this); }
void jgl::Surface::get_bounds(Rect* a0) { jgl::surface::get_bounds(this, a0); }
jgl::Rect* jgl::Surface::bounds_rect() { return jgl::surface::bounds(this); }
uint32_t jgl::Surface::get_width() { return static_cast<uint32_t>(jgl::surface::width(this)); }
uint32_t jgl::Surface::get_height() { return static_cast<uint32_t>(jgl::surface::height(this)); }
uint32_t jgl::Surface::get_pitch() { return static_cast<uint32_t>(jgl::surface::pitch(this)); }
jgl::SurfaceFormat* jgl::Surface::format() { return jgl::surface::format(this); }
jgl::Palette* jgl::Surface::get_palette() { return jgl::surface::palette(this); }
uint32_t jgl::Surface::set_palette(Palette* a0) { return jgl::surface::set_palette(this, a0); }

// jgl::sprite_vtable
civ3::Vtable jgl::Sprite::class_vtable() const { return JGL_VTABLE(sprite_vtable); }
uint32_t jgl::Sprite::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::sprite::delete_object(this, a0))); }
uint32_t jgl::Sprite::create(const uint8_t* a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, Palette* a5) { return jgl::sprite::create(this, a0, a1, a2, a3, a4, a5); }
uint32_t jgl::Sprite::release_pixels() { return jgl::sprite::free_pixels(this); }
jgl::Sprite* jgl::Sprite::copy_from(Sprite* a0) { return jgl::sprite::copy(this, a0); }
uint32_t jgl::Sprite::set_palette(Palette* a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::sprite::set_palette(this, a0))); }
jgl::Palette* jgl::Sprite::get_palette() { return jgl::sprite::get_palette(this); }
void jgl::Sprite::set_key(uint32_t a0) { jgl::sprite::set_key(this, static_cast<int32_t>(a0)); }
uint8_t* jgl::Sprite::pixel_data() { return jgl::sprite::pixel_data(this); }
uint32_t jgl::Sprite::written(uint32_t a0) { jgl::graphsy::ignored_1(static_cast<void*>(this), a0); return 0; }
uint32_t jgl::Sprite::bit_depth() { return static_cast<uint32_t>(jgl::sprite::bit_depth(this)); }
uint32_t jgl::Sprite::get_pitch() { return static_cast<uint32_t>(jgl::sprite::pitch(this)); }
uint32_t jgl::Sprite::get_width() { return static_cast<uint32_t>(jgl::sprite::width(this)); }
uint32_t jgl::Sprite::get_height() { return static_cast<uint32_t>(jgl::sprite::height(this)); }
uint32_t jgl::Sprite::draw(Surface* a0, uint32_t a1, uint32_t a2, Palette* a3) { return jgl::sprite::draw(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3); }
uint32_t jgl::Sprite::draw_alpha(Sprite* a0, Surface* a1, Surface* a2, uint32_t a3, uint32_t a4, Palette* a5) { return jgl::sprite::draw_alpha(this, a0, a1, a2, static_cast<int32_t>(a3), static_cast<int32_t>(a4), a5); }
uint32_t jgl::Sprite::draw_masked(Sprite* a0, Surface* a1, uint32_t a2, uint32_t a3, Palette* a4) { return jgl::sprite::draw_masked(this, a0, a1, static_cast<int32_t>(a2), static_cast<int32_t>(a3), a4); }
uint32_t jgl::Sprite::draw_direct(Surface* a0, uint32_t a1, uint32_t a2, Palette* a3) { return jgl::sprite::draw_direct(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3); }
uint32_t jgl::Sprite::draw_keyed(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, Palette* a4) { return jgl::sprite::draw_keyed(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), static_cast<int32_t>(a3), a4); }
uint32_t jgl::Sprite::draw_shaded(Surface* a0, uint32_t a1, uint32_t a2, const uint16_t* a3, Palette* a4) { return jgl::sprite::draw_shaded(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3, a4); }
uint32_t jgl::Sprite::draw_filtered(Surface* a0, uint32_t a1, uint32_t a2, const uint8_t* a3, Palette* a4) { return jgl::sprite::draw_filtered(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), reinterpret_cast<const uint16_t*>(a3), a4); }
uint32_t jgl::Sprite::draw_blended_scaled(Surface* a0, Surface* a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, const uint8_t* a7, Palette* a8) { return jgl::sprite::draw_blended_scaled(this, a0, a1, static_cast<int32_t>(a2), static_cast<int32_t>(a3), static_cast<int32_t>(a4), static_cast<int32_t>(a5), static_cast<int32_t>(a6), reinterpret_cast<const uint16_t*>(a7), a8); }
uint32_t jgl::Sprite::draw_blended(Surface* a0, Surface* a1, uint32_t a2, uint32_t a3, const uint8_t* a4, Palette* a5) { return jgl::sprite::draw_blended(this, a0, a1, static_cast<int32_t>(a2), static_cast<int32_t>(a3), reinterpret_cast<const uint16_t*>(a4), a5); }
uint32_t jgl::Sprite::draw_tinted(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, Palette* a4, uint32_t a5) { return jgl::sprite::draw_translucent(this, a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3, a4, a5); }

// jgl::palette_vtable
civ3::Vtable jgl::Palette::class_vtable() const { return JGL_VTABLE(palette_vtable); }
uint32_t jgl::Palette::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::palette::delete_object(this, a0))); }
void jgl::Palette::reset() { jgl::palette::reset(this); }
uint32_t jgl::Palette::invalidate() { return jgl::palette::invalidate(this); }
void jgl::Palette::animate() { jgl::palette::animate(this); }
uint32_t jgl::Palette::get_entries(uint8_t* a0, uint32_t a1, uint32_t a2) { return jgl::palette::get_entries(this, a0, a1, static_cast<int32_t>(a2)); }
uint32_t jgl::Palette::set_entries(const uint8_t* a0, uint32_t a1, uint32_t a2) { return jgl::palette::set_entries(this, a0, a1, static_cast<int32_t>(a2)); }
uint16_t* jgl::Palette::rgb555_table() { return jgl::palette::rgb555_table(this); }
uint16_t* jgl::Palette::rgb565_table() { return jgl::palette::rgb565_table(this); }
uint8_t* jgl::Palette::entry_colour(uint32_t a0) { return jgl::palette::entry_rgb(this, a0); }

// jgl::font_base_vtable
civ3::Vtable jgl::FontBase::font_class() const { return JGL_VTABLE(font_base_vtable); }
uint32_t jgl::FontBase::delete_font(uint32_t) { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0x0, "interface_vtables"); }
uint32_t jgl::FontBase::load_font(const char* a0, const char* a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(static_cast<void*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a1)), a2, a3); }
uint32_t jgl::FontBase::make_font(const char*, uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0x8, "interface_vtables"); }
uint32_t jgl::FontBase::release_font() { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0xc, "interface_vtables"); }
uint32_t jgl::FontBase::text_width(const char*, uint32_t) { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0x10, "interface_vtables"); }

// jgl::font_vtable, and the object base's jgl::font_object_vtable
civ3::Vtable jgl::Font::font_class() const { return JGL_VTABLE(font_vtable); }
civ3::Vtable jgl::Font::class_vtable() const { return JGL_VTABLE(font_object_vtable); }
uint32_t jgl::Font::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::font::delete_from_base(static_cast<Object*>(this), a0))); }
uint32_t jgl::Font::delete_font(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::font::delete_object(this, a0))); }
uint32_t jgl::Font::load_font(const char* a0, const char* a1, uint32_t a2, uint32_t a3) { return jgl::font::load(this, a0, a1, a2, a3); }
uint32_t jgl::Font::make_font(const char* a0, uint32_t a1, uint32_t a2) { return jgl::font::create(this, a0, a1, a2); }
uint32_t jgl::Font::release_font() { return jgl::font::release(this); }
uint32_t jgl::Font::text_width(const char* a0, uint32_t a1) { return static_cast<uint32_t>(jgl::font::text_width(this, a0, a1)); }

// jgl::graphsy_base_vtable
civ3::Vtable jgl::GraphsyBase::class_vtable() const { return JGL_VTABLE(graphsy_base_vtable); }
uint32_t jgl::GraphsyBase::delete_object(uint32_t) { civ3::detail::vtable_dropped_trap("jgl::graphsy_base_vtable", 0x0, "interface_vtables"); }
uint32_t jgl::GraphsyBase::initialize(EventSink*, const char*, EngineSurface*, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x4, "_purecall"); }
void jgl::GraphsyBase::shutdown() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x8, "_purecall"); }
void jgl::GraphsyBase::release() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xc, "_purecall"); }
uint32_t jgl::GraphsyBase::start() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x10, "_purecall"); }
uint32_t jgl::GraphsyBase::window_handle() { return jgl::graphsy::is_rgb565(static_cast<void*>(this)); }
uint32_t jgl::GraphsyBase::instance_handle() { return jgl::graphsy::is_rgb565(this); }
void jgl::GraphsyBase::place_window(uint32_t, uint32_t, uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("jgl::graphsy_base_vtable", 0x28, "interface_vtables"); }
void jgl::GraphsyBase::screen_to_client(int32_t*, int32_t*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x2c, "_purecall"); }
uint32_t jgl::GraphsyBase::invalidate_window(Rect*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x30, "_purecall"); }
void jgl::GraphsyBase::window_rect(Rect*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x38, "_purecall"); }
uint32_t jgl::GraphsyBase::set_mode(int32_t, int32_t, int32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x58, "_purecall"); }
uint32_t jgl::GraphsyBase::set_mode_refresh(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x5c, "_purecall"); }
uint32_t jgl::GraphsyBase::keep_mode(int32_t, int32_t, int32_t, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x60, "_purecall"); }
uint32_t jgl::GraphsyBase::change_mode(int32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x64, "_purecall"); }
jgl::GrowingArray* jgl::GraphsyBase::modes() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x68, "_purecall"); }
uint32_t jgl::GraphsyBase::switch_mode(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x6c, "_purecall"); }
uint32_t jgl::GraphsyBase::restore_mode() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x70, "_purecall"); }
jgl::Font* jgl::GraphsyBase::make_font(Font**) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x74, "_purecall"); }
jgl::Palette* jgl::GraphsyBase::make_palette(PaletteHolder*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x78, "_purecall"); }
jgl::Surface* jgl::GraphsyBase::make_surface(EngineSurface*, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x7c, "_purecall"); }
jgl::Sprite* jgl::GraphsyBase::make_sprite(Sprite**, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x80, "_purecall"); }
void jgl::GraphsyBase::destroy_font(Font*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x88, "_purecall"); }
uint32_t jgl::GraphsyBase::destroy_surface(Surface*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x8c, "_purecall"); }
void jgl::GraphsyBase::destroy_palette(Palette*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x90, "_purecall"); }
void jgl::GraphsyBase::destroy_sprite(Sprite*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x94, "_purecall"); }
uint32_t jgl::GraphsyBase::set_sprite_scale(uint32_t, uint32_t, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x9c, "_purecall"); }
void jgl::GraphsyBase::get_sprite_scale(uint32_t*, uint32_t*, uint32_t*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xa0, "_purecall"); }
void jgl::GraphsyBase::present(Rect*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xa4, "_purecall"); }
uint32_t jgl::GraphsyBase::screen_width() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xa8, "_purecall"); }
uint32_t jgl::GraphsyBase::screen_height() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xac, "_purecall"); }
int32_t jgl::GraphsyBase::screen_bits() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xb0, "_purecall"); }
uint32_t jgl::GraphsyBase::is_rgb565() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xb4, "_purecall"); }
uint32_t jgl::GraphsyBase::initialize_fonts() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xb8, "_purecall"); }
void jgl::GraphsyBase::shutdown_fonts() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xbc, "_purecall"); }
uint32_t jgl::GraphsyBase::init_global_palette(PaletteHolder*, PaletteHolder*) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xc0, "_purecall"); }
uint32_t jgl::GraphsyBase::release_global_palette() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xc4, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_frame() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x124, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_message() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x128, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_other() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x12c, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_paint() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x130, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_key() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x134, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_char() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x138, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_mouse() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x13c, "_purecall"); }
void jgl::GraphsyBase::discard_keys() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x148, "_purecall"); }
void jgl::GraphsyBase::discard_mouse() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x14c, "_purecall"); }
uint32_t jgl::GraphsyBase::pump_timers() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x150, "_purecall"); }

// jgl::graphsy_vtable
civ3::Vtable jgl::Graphsy::class_vtable() const { return JGL_VTABLE(graphsy_vtable); }
uint32_t jgl::Graphsy::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(jgl::graphsy::delete_object(this, a0))); }
uint32_t jgl::Graphsy::initialize(EventSink* a0, const char* a1, EngineSurface* a2, uint32_t a3) { return jgl::graphsy::init(this, a0, a1, a2, a3); }
void jgl::Graphsy::shutdown() { jgl::graphsy::shutdown(this); }
void jgl::Graphsy::release() { return jgl::graphsy::release(this); }
uint32_t jgl::Graphsy::start() { return jgl::graphsy::show(this); }
uint32_t jgl::Graphsy::window_handle() { return jgl::graphsy::window(this); }
uint32_t jgl::Graphsy::instance_handle() { return jgl::graphsy::instance(this); }
void jgl::Graphsy::place_window(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) { jgl::graphsy::place_window(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2), static_cast<int32_t>(a3)); }
void jgl::Graphsy::screen_to_client(int32_t* a0, int32_t* a1) { jgl::graphsy::pointer(this, a0, a1); }
uint32_t jgl::Graphsy::invalidate_window(Rect* a0) { return jgl::graphsy::invalidate(this, a0); }
void jgl::Graphsy::window_rect(Rect* a0) { jgl::graphsy::window_rect(this, a0); }
uint32_t jgl::Graphsy::set_mode(int32_t a0, int32_t a1, int32_t a2) { return jgl::graphsy::set_mode(this, a0, a1, a2); }
uint32_t jgl::Graphsy::set_mode_refresh(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4) { return jgl::graphsy::set_mode_refresh(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3, static_cast<int32_t>(a4)); }
uint32_t jgl::Graphsy::keep_mode(int32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return jgl::graphsy::keep_mode(this, a0, a1, a2, a3); }
uint32_t jgl::Graphsy::change_mode(int32_t a0) { return jgl::graphsy::change_mode(this, a0); }
jgl::GrowingArray* jgl::Graphsy::modes() { return jgl::graphsy::modes(this); }
uint32_t jgl::Graphsy::switch_mode(int32_t a0, int32_t a1) { return jgl::graphsy::switch_mode(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t jgl::Graphsy::restore_mode() { return jgl::graphsy::restore_mode(this); }
jgl::Font* jgl::Graphsy::make_font(Font** a0) { return jgl::graphsy::new_font(this, reinterpret_cast<jgl::FontHolder*>(a0)); }
jgl::Palette* jgl::Graphsy::make_palette(PaletteHolder* a0) { return jgl::graphsy::new_palette(this, a0); }
jgl::Surface* jgl::Graphsy::make_surface(EngineSurface* a0, uint32_t a1) { return jgl::graphsy::new_surface(this, a0, a1); }
jgl::Sprite* jgl::Graphsy::make_sprite(Sprite** a0, uint32_t a1) { return jgl::graphsy::new_sprite(this, a0, a1); }
void jgl::Graphsy::destroy_font(Font* a0) { return jgl::graphsy::delete_graphics_object(this, static_cast<jgl::Object*>(a0)); }
uint32_t jgl::Graphsy::destroy_surface(Surface* a0) { jgl::graphsy::delete_graphics_object(this, static_cast<jgl::Object*>(a0)); return 0; }
void jgl::Graphsy::destroy_palette(Palette* a0) { return jgl::graphsy::delete_graphics_object(this, static_cast<jgl::Object*>(a0)); }
void jgl::Graphsy::destroy_sprite(Sprite* a0) { return jgl::graphsy::delete_graphics_object(this, static_cast<jgl::Object*>(a0)); }
uint32_t jgl::Graphsy::set_sprite_scale(uint32_t a0, uint32_t a1, uint32_t a2) { return static_cast<uint32_t>(jgl::sprite::scale_set(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2))); }
void jgl::Graphsy::get_sprite_scale(uint32_t* a0, uint32_t* a1, uint32_t* a2) { jgl::sprite::scale_get(this, reinterpret_cast<int32_t*>(a0), reinterpret_cast<int32_t*>(a1), reinterpret_cast<int32_t*>(a2)); }
void jgl::Graphsy::present(Rect* a0) { jgl::graphsy::present(this, a0); }
uint32_t jgl::Graphsy::screen_width() { return static_cast<uint32_t>(jgl::graphsy::width(this)); }
uint32_t jgl::Graphsy::screen_height() { return static_cast<uint32_t>(jgl::graphsy::height(this)); }
int32_t jgl::Graphsy::screen_bits() { return jgl::graphsy::bits(this); }
uint32_t jgl::Graphsy::is_rgb565() { return jgl::graphsy::is_rgb565(static_cast<void*>(this)); }
uint32_t jgl::Graphsy::initialize_fonts() { return jgl::graphsy::fonts_begin(this); }
void jgl::Graphsy::shutdown_fonts() { jgl::graphsy::fonts_end(this); }
uint32_t jgl::Graphsy::init_global_palette(PaletteHolder* a0, PaletteHolder* a1) { return jgl::graphsy::set_palette(this, a0, a1); }
uint32_t jgl::Graphsy::release_global_palette() { return jgl::graphsy::release_palette(this); }
uint32_t jgl::Graphsy::pump_frame() { return jgl::graphsy::pump_frame(this); }
uint32_t jgl::Graphsy::pump_message() { return jgl::graphsy::pump_message(this); }
uint32_t jgl::Graphsy::pump_other() { return jgl::graphsy::pump_other(this); }
uint32_t jgl::Graphsy::pump_paint() { return jgl::graphsy::pump_paint(this); }
uint32_t jgl::Graphsy::pump_key() { return jgl::graphsy::pump_key(this); }
uint32_t jgl::Graphsy::pump_char() { return jgl::graphsy::pump_char(this); }
uint32_t jgl::Graphsy::pump_mouse() { return jgl::graphsy::pump_mouse(this); }
void jgl::Graphsy::discard_keys() { jgl::graphsy::discard_keys(this); }
void jgl::Graphsy::discard_mouse() { jgl::graphsy::discard_mouse(this); }
uint32_t jgl::Graphsy::pump_timers() { return jgl::graphsy::pump_timers(this); }

