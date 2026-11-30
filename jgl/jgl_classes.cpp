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
uint32_t jgl::ObjectNode::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(ObjectNode::scalar_deleting_destructor(a0))); }

// jgl::surface_vtable
civ3::Vtable jgl::Surface::class_vtable() const { return JGL_VTABLE(surface_vtable); }
uint32_t jgl::Surface::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Surface::scalar_deleting_destructor(a0))); }
uint32_t jgl::Surface::create(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) { return Surface::do_create(static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3); }
uint16_t* jgl::Surface::pixel16(int32_t a0, int32_t a1) { return reinterpret_cast<uint16_t*>(Surface::pixel8(a0, a1)); }
uint16_t* jgl::Surface::bits16() { return reinterpret_cast<uint16_t*>(Surface::bits8()); }
uint32_t jgl::Surface::unlock(uint32_t a0) { return static_cast<uint32_t>(Surface::do_unlock(static_cast<int32_t>(a0))); }
uint32_t jgl::Surface::release_dc(uint32_t a0) { return static_cast<uint32_t>(Surface::do_release_dc(static_cast<int32_t>(a0))); }
uint32_t jgl::Surface::copy_masked_area(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7) { return Surface::draw_behind(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), static_cast<int32_t>(a3), static_cast<int32_t>(a4), static_cast<int32_t>(a5), static_cast<int32_t>(a6), a7); }
uint32_t jgl::Surface::copy_at(Surface* a0, uint32_t a1, uint32_t a2) { return Surface::draw(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2)); }
uint32_t jgl::Surface::copy_keyed(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(static_cast<void*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
uint32_t jgl::Surface::copy_blended(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
uint32_t jgl::Surface::copy_shaded(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
uint32_t jgl::Surface::copy_filtered(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return jgl::graphsy::unimplemented_4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0)), a1, a2, a3); }
void jgl::Surface::select_font(Font** a0) { Surface::do_select_font(a0); }
void jgl::Surface::deselect_font() { Surface::do_deselect_font(); }
void jgl::Surface::set_text_index(uint32_t a0) { Surface::text_index(static_cast<uint16_t>(a0)); }
void jgl::Surface::set_text_rgb(uint32_t a0, uint32_t a1, uint32_t a2) { Surface::text_rgb(static_cast<uint8_t>(a0), static_cast<uint8_t>(a1), static_cast<uint8_t>(a2)); }
void jgl::Surface::text_out(uint32_t a0, uint32_t a1, const char* a2, uint32_t a3) { Surface::do_text_out(static_cast<int32_t>(a0), static_cast<int32_t>(a1), a2, static_cast<int32_t>(a3)); }
uint32_t jgl::Surface::get_clip(Rect* a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Surface::do_get_clip(a0))); }
jgl::Rect* jgl::Surface::clip_rect() { return Surface::do_clip(); }
void jgl::Surface::get_bounds(Rect* a0) { Surface::do_get_bounds(a0); }
jgl::Rect* jgl::Surface::bounds_rect() { return Surface::do_bounds(); }
uint32_t jgl::Surface::get_width() { return static_cast<uint32_t>(Surface::do_width()); }
uint32_t jgl::Surface::get_height() { return static_cast<uint32_t>(Surface::do_height()); }
uint32_t jgl::Surface::get_pitch() { return static_cast<uint32_t>(Surface::do_pitch()); }
jgl::SurfaceFormat* jgl::Surface::format() { return Surface::do_format(); }
jgl::Palette* jgl::Surface::get_palette() { return Surface::do_palette(); }

// jgl::sprite_vtable
civ3::Vtable jgl::Sprite::class_vtable() const { return JGL_VTABLE(sprite_vtable); }
uint32_t jgl::Sprite::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Sprite::do_delete_object(a0))); }
jgl::Sprite* jgl::Sprite::copy_from(Sprite* a0) { return Sprite::copy(a0); }
uint32_t jgl::Sprite::set_palette(Palette* a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Sprite::do_set_palette(a0))); }
jgl::Palette* jgl::Sprite::get_palette() { return Sprite::do_get_palette(); }
void jgl::Sprite::set_key(uint32_t a0) { Sprite::do_set_key(static_cast<int32_t>(a0)); }
uint32_t jgl::Sprite::written(uint32_t a0) { jgl::graphsy::ignored_1(static_cast<void*>(this), a0); return 0; }
uint32_t jgl::Sprite::bit_depth() { return static_cast<uint32_t>(Sprite::do_bit_depth()); }
uint32_t jgl::Sprite::get_pitch() { return static_cast<uint32_t>(Sprite::do_pitch()); }
uint32_t jgl::Sprite::get_width() { return static_cast<uint32_t>(Sprite::do_width()); }
uint32_t jgl::Sprite::get_height() { return static_cast<uint32_t>(Sprite::do_height()); }
uint32_t jgl::Sprite::draw(Surface* a0, uint32_t a1, uint32_t a2, Palette* a3) { return Sprite::do_draw(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3); }
uint32_t jgl::Sprite::draw_alpha(Sprite* a0, Surface* a1, Surface* a2, uint32_t a3, uint32_t a4, Palette* a5) { return Sprite::do_draw_alpha(a0, a1, a2, static_cast<int32_t>(a3), static_cast<int32_t>(a4), a5); }
uint32_t jgl::Sprite::draw_masked(Sprite* a0, Surface* a1, uint32_t a2, uint32_t a3, Palette* a4) { return Sprite::do_draw_masked(a0, a1, static_cast<int32_t>(a2), static_cast<int32_t>(a3), a4); }
uint32_t jgl::Sprite::draw_direct(Surface* a0, uint32_t a1, uint32_t a2, Palette* a3) { return Sprite::do_draw_direct(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3); }
uint32_t jgl::Sprite::draw_keyed(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, Palette* a4) { return Sprite::do_draw_keyed(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), static_cast<int32_t>(a3), a4); }
uint32_t jgl::Sprite::draw_shaded(Surface* a0, uint32_t a1, uint32_t a2, const uint16_t* a3, Palette* a4) { return Sprite::do_draw_shaded(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3, a4); }
uint32_t jgl::Sprite::draw_filtered(Surface* a0, uint32_t a1, uint32_t a2, const uint8_t* a3, Palette* a4) { return Sprite::do_draw_filtered(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), reinterpret_cast<const uint16_t*>(a3), a4); }
uint32_t jgl::Sprite::draw_blended_scaled(Surface* a0, Surface* a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, const uint8_t* a7, Palette* a8) { return Sprite::do_draw_blended_scaled(a0, a1, static_cast<int32_t>(a2), static_cast<int32_t>(a3), static_cast<int32_t>(a4), static_cast<int32_t>(a5), static_cast<int32_t>(a6), reinterpret_cast<const uint16_t*>(a7), a8); }
uint32_t jgl::Sprite::draw_blended(Surface* a0, Surface* a1, uint32_t a2, uint32_t a3, const uint8_t* a4, Palette* a5) { return Sprite::do_draw_blended(a0, a1, static_cast<int32_t>(a2), static_cast<int32_t>(a3), reinterpret_cast<const uint16_t*>(a4), a5); }
uint32_t jgl::Sprite::draw_tinted(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, Palette* a4, uint32_t a5) { return Sprite::draw_translucent(a0, static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3, a4, a5); }

// jgl::palette_vtable
civ3::Vtable jgl::Palette::class_vtable() const { return JGL_VTABLE(palette_vtable); }
uint32_t jgl::Palette::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Palette::do_delete_object(a0))); }
void jgl::Palette::reset() { Palette::do_reset(); }
void jgl::Palette::animate() { Palette::do_animate(); }
uint32_t jgl::Palette::get_entries(uint8_t* a0, uint32_t a1, uint32_t a2) { return Palette::do_get_entries(a0, a1, static_cast<int32_t>(a2)); }
uint32_t jgl::Palette::set_entries(const uint8_t* a0, uint32_t a1, uint32_t a2) { return Palette::do_set_entries(a0, a1, static_cast<int32_t>(a2)); }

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
uint32_t jgl::Font::delete_font(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Font::do_delete_object(a0))); }
uint32_t jgl::Font::text_width(const char* a0, uint32_t a1) { return static_cast<uint32_t>(Font::do_text_width(a0, a1)); }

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
uint32_t jgl::Graphsy::delete_object(uint32_t a0) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Graphsy::do_delete_object(a0))); }
void jgl::Graphsy::shutdown() { Graphsy::do_shutdown(); }
void jgl::Graphsy::place_window(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) { Graphsy::do_place_window(static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2), static_cast<int32_t>(a3)); }
void jgl::Graphsy::screen_to_client(int32_t* a0, int32_t* a1) { Graphsy::pointer(a0, a1); }
void jgl::Graphsy::window_rect(Rect* a0) { Graphsy::do_window_rect(a0); }
uint32_t jgl::Graphsy::set_mode_refresh(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4) { return Graphsy::do_set_mode_refresh(static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2), a3, static_cast<int32_t>(a4)); }
jgl::GrowingArray* jgl::Graphsy::modes() { return Graphsy::do_modes(); }
uint32_t jgl::Graphsy::switch_mode(int32_t a0, int32_t a1) { return Graphsy::do_switch_mode(static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
jgl::Font* jgl::Graphsy::make_font(Font** a0) { return Graphsy::new_font(reinterpret_cast<jgl::FontHolder*>(a0)); }
jgl::Palette* jgl::Graphsy::make_palette(PaletteHolder* a0) { return Graphsy::new_palette(a0); }
jgl::Surface* jgl::Graphsy::make_surface(EngineSurface* a0, uint32_t a1) { return Graphsy::new_surface(a0, a1); }
jgl::Sprite* jgl::Graphsy::make_sprite(Sprite** a0, uint32_t a1) { return Graphsy::new_sprite(a0, a1); }
void jgl::Graphsy::destroy_font(Font* a0) { return Graphsy::delete_graphics_object(static_cast<jgl::Object*>(a0)); }
uint32_t jgl::Graphsy::destroy_surface(Surface* a0) { Graphsy::delete_graphics_object(static_cast<jgl::Object*>(a0)); return 0; }
void jgl::Graphsy::destroy_palette(Palette* a0) { return Graphsy::delete_graphics_object(static_cast<jgl::Object*>(a0)); }
void jgl::Graphsy::destroy_sprite(Sprite* a0) { return Graphsy::delete_graphics_object(static_cast<jgl::Object*>(a0)); }
uint32_t jgl::Graphsy::set_sprite_scale(uint32_t a0, uint32_t a1, uint32_t a2) { return static_cast<uint32_t>(Graphsy::scale_set(static_cast<int32_t>(a0), static_cast<int32_t>(a1), static_cast<int32_t>(a2))); }
void jgl::Graphsy::get_sprite_scale(uint32_t* a0, uint32_t* a1, uint32_t* a2) { Graphsy::scale_get(reinterpret_cast<int32_t*>(a0), reinterpret_cast<int32_t*>(a1), reinterpret_cast<int32_t*>(a2)); }
void jgl::Graphsy::present(Rect* a0) { Graphsy::do_present(a0); }
uint32_t jgl::Graphsy::screen_width() { return static_cast<uint32_t>(Graphsy::do_width()); }
uint32_t jgl::Graphsy::screen_height() { return static_cast<uint32_t>(Graphsy::do_height()); }
uint32_t jgl::Graphsy::is_rgb565() { return jgl::graphsy::is_rgb565(static_cast<void*>(this)); }
void jgl::Graphsy::shutdown_fonts() { Graphsy::fonts_end(); }
void jgl::Graphsy::discard_keys() { Graphsy::do_discard_keys(); }
void jgl::Graphsy::discard_mouse() { Graphsy::do_discard_mouse(); }

