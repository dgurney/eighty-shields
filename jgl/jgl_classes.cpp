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
uint32_t jgl::ObjectNode::delete_object(uint32_t a0) { return civ3::detail::call_slot<&jgl::object::node_scalar_deleting_destructor, uint32_t>(this, a0); }

// jgl::surface_vtable
civ3::Vtable jgl::Surface::class_vtable() const { return JGL_VTABLE(surface_vtable); }
uint32_t jgl::Surface::delete_object(uint32_t a0) { return civ3::detail::call_slot<&jgl::surface::scalar_deleting_destructor, uint32_t>(this, a0); }
uint32_t jgl::Surface::create(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::surface::create, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::destroy() { return civ3::detail::call_slot<&jgl::surface::destroy, uint32_t>(this); }
uint8_t* jgl::Surface::pixel(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&jgl::surface::pixel, uint8_t*>(this, a0, a1); }
uint8_t* jgl::Surface::lock_pixels() { return civ3::detail::call_slot<&jgl::surface::lock, uint8_t*>(this); }
uint8_t* jgl::Surface::pixel8(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&jgl::surface::pixel_sized, uint8_t*>(this, a0, a1); }
uint8_t* jgl::Surface::bits8() { return civ3::detail::call_slot<&jgl::surface::lock_sized, uint8_t*>(this); }
uint16_t* jgl::Surface::pixel16(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&jgl::surface::pixel_sized, uint16_t*>(this, a0, a1); }
uint16_t* jgl::Surface::bits16() { return civ3::detail::call_slot<&jgl::surface::lock_sized, uint16_t*>(this); }
uint32_t jgl::Surface::unlock(uint32_t a0) { return civ3::detail::call_slot<&jgl::surface::unlock, uint32_t>(this, a0); }
uint32_t jgl::Surface::hold_dc() { return civ3::detail::call_slot<&jgl::surface::hold_dc, uint32_t>(this); }
uint32_t jgl::Surface::release_dc(uint32_t a0) { return civ3::detail::call_slot<&jgl::surface::release_dc, uint32_t>(this, a0); }
uint32_t jgl::Surface::set_clip(Rect* a0) { return civ3::detail::call_slot<&jgl::surface::set_clip, uint32_t>(this, a0); }
uint32_t jgl::Surface::copy_masked_area(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7) { return civ3::detail::call_slot<&jgl::surface::draw_behind, uint32_t>(this, a0, a1, a2, a3, a4, a5, a6, a7); }
uint32_t jgl::Surface::copy_rects(Surface* a0, Rect* a1, Rect* a2) { return civ3::detail::call_slot<&jgl::surface::stretch_to, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Surface::fill(Rect* a0, int32_t a1) { return civ3::detail::call_slot<&jgl::surface::fill, uint32_t>(this, a0, a1); }
uint32_t jgl::Surface::tint(Rect* a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&jgl::surface::tint, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Surface::shade(Rect* a0, Surface* a1, int32_t a2, const uint16_t* a3) { return civ3::detail::call_slot<&jgl::surface::shade, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::replace_colour(Rect* a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::surface::replace, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Surface::remap(Rect* a0, const uint8_t* a1) { return civ3::detail::call_slot<&jgl::surface::remap, uint32_t>(this, a0, a1); }
uint32_t jgl::Surface::line(int32_t a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4, uint32_t a5) { return civ3::detail::call_slot<&jgl::surface::line, uint32_t>(this, a0, a1, a2, a3, a4, a5); }
uint32_t jgl::Surface::copy_at(Surface* a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::surface::draw, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Surface::copy_keyed(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::unimplemented_4, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::copy_blended(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::unimplemented_4, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::copy_shaded(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::unimplemented_4, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::copy_filtered(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::unimplemented_4, uint32_t>(this, a0, a1, a2, a3); }
void jgl::Surface::select_font(Font** a0) { return civ3::detail::call_slot<&jgl::surface::select_font, void>(this, a0); }
void jgl::Surface::deselect_font() { return civ3::detail::call_slot<&jgl::surface::deselect_font, void>(this); }
void jgl::Surface::set_text_index(uint32_t a0) { return civ3::detail::call_slot<&jgl::surface::text_index, void>(this, a0); }
void jgl::Surface::set_text_rgb(uint32_t a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::surface::text_rgb, void>(this, a0, a1, a2); }
void jgl::Surface::text_out(uint32_t a0, uint32_t a1, const char* a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::surface::text_out, void>(this, a0, a1, a2, a3); }
uint32_t jgl::Surface::get_clear_colour() { return civ3::detail::call_slot<&jgl::surface::clear_colour, uint32_t>(this); }
uint32_t jgl::Surface::reset_clip() { return civ3::detail::call_slot<&jgl::surface::reset_clip, uint32_t>(this); }
uint32_t jgl::Surface::get_clip(Rect* a0) { return civ3::detail::call_slot<&jgl::surface::get_clip, uint32_t>(this, a0); }
jgl::Rect* jgl::Surface::clip_rect() { return civ3::detail::call_slot<&jgl::surface::clip, jgl::Rect*>(this); }
void jgl::Surface::get_bounds(Rect* a0) { return civ3::detail::call_slot<&jgl::surface::get_bounds, void>(this, a0); }
jgl::Rect* jgl::Surface::bounds_rect() { return civ3::detail::call_slot<&jgl::surface::bounds, jgl::Rect*>(this); }
uint32_t jgl::Surface::get_width() { return civ3::detail::call_slot<&jgl::surface::width, uint32_t>(this); }
uint32_t jgl::Surface::get_height() { return civ3::detail::call_slot<&jgl::surface::height, uint32_t>(this); }
uint32_t jgl::Surface::get_pitch() { return civ3::detail::call_slot<&jgl::surface::pitch, uint32_t>(this); }
jgl::SurfaceFormat* jgl::Surface::format() { return civ3::detail::call_slot<&jgl::surface::format, jgl::SurfaceFormat*>(this); }
jgl::Palette* jgl::Surface::get_palette() { return civ3::detail::call_slot<&jgl::surface::palette, jgl::Palette*>(this); }
uint32_t jgl::Surface::set_palette(Palette* a0) { return civ3::detail::call_slot<&jgl::surface::set_palette, uint32_t>(this, a0); }

// jgl::sprite_vtable
civ3::Vtable jgl::Sprite::class_vtable() const { return JGL_VTABLE(sprite_vtable); }
uint32_t jgl::Sprite::delete_object(uint32_t a0) { return civ3::detail::call_slot<&jgl::sprite::delete_object, uint32_t>(this, a0); }
uint32_t jgl::Sprite::create(const uint8_t* a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, Palette* a5) { return civ3::detail::call_slot<&jgl::sprite::create, uint32_t>(this, a0, a1, a2, a3, a4, a5); }
uint32_t jgl::Sprite::release_pixels() { return civ3::detail::call_slot<&jgl::sprite::free_pixels, uint32_t>(this); }
jgl::Sprite* jgl::Sprite::copy_from(Sprite* a0) { return civ3::detail::call_slot<&jgl::sprite::copy, jgl::Sprite*>(this, a0); }
uint32_t jgl::Sprite::set_palette(Palette* a0) { return civ3::detail::call_slot<&jgl::sprite::set_palette, uint32_t>(this, a0); }
jgl::Palette* jgl::Sprite::get_palette() { return civ3::detail::call_slot<&jgl::sprite::get_palette, jgl::Palette*>(this); }
void jgl::Sprite::set_key(uint32_t a0) { return civ3::detail::call_slot<&jgl::sprite::set_key, void>(this, a0); }
uint8_t* jgl::Sprite::pixel_data() { return civ3::detail::call_slot<&jgl::sprite::pixel_data, uint8_t*>(this); }
uint32_t jgl::Sprite::written(uint32_t a0) { return civ3::detail::call_slot<&jgl::graphsy::ignored_1, uint32_t>(this, a0); }
uint32_t jgl::Sprite::bit_depth() { return civ3::detail::call_slot<&jgl::sprite::bit_depth, uint32_t>(this); }
uint32_t jgl::Sprite::get_pitch() { return civ3::detail::call_slot<&jgl::sprite::pitch, uint32_t>(this); }
uint32_t jgl::Sprite::get_width() { return civ3::detail::call_slot<&jgl::sprite::width, uint32_t>(this); }
uint32_t jgl::Sprite::get_height() { return civ3::detail::call_slot<&jgl::sprite::height, uint32_t>(this); }
uint32_t jgl::Sprite::draw(Surface* a0, uint32_t a1, uint32_t a2, Palette* a3) { return civ3::detail::call_slot<&jgl::sprite::draw, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Sprite::draw_alpha(Sprite* a0, Surface* a1, Surface* a2, uint32_t a3, uint32_t a4, Palette* a5) { return civ3::detail::call_slot<&jgl::sprite::draw_alpha, uint32_t>(this, a0, a1, a2, a3, a4, a5); }
uint32_t jgl::Sprite::draw_masked(Sprite* a0, Surface* a1, uint32_t a2, uint32_t a3, Palette* a4) { return civ3::detail::call_slot<&jgl::sprite::draw_masked, uint32_t>(this, a0, a1, a2, a3, a4); }
uint32_t jgl::Sprite::draw_direct(Surface* a0, uint32_t a1, uint32_t a2, Palette* a3) { return civ3::detail::call_slot<&jgl::sprite::draw_direct, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Sprite::draw_keyed(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, Palette* a4) { return civ3::detail::call_slot<&jgl::sprite::draw_keyed, uint32_t>(this, a0, a1, a2, a3, a4); }
uint32_t jgl::Sprite::draw_shaded(Surface* a0, uint32_t a1, uint32_t a2, const uint16_t* a3, Palette* a4) { return civ3::detail::call_slot<&jgl::sprite::draw_shaded, uint32_t>(this, a0, a1, a2, a3, a4); }
uint32_t jgl::Sprite::draw_filtered(Surface* a0, uint32_t a1, uint32_t a2, const uint8_t* a3, Palette* a4) { return civ3::detail::call_slot<&jgl::sprite::draw_filtered, uint32_t>(this, a0, a1, a2, a3, a4); }
uint32_t jgl::Sprite::draw_blended_scaled(Surface* a0, Surface* a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, const uint8_t* a7, Palette* a8) { return civ3::detail::call_slot<&jgl::sprite::draw_blended_scaled, uint32_t>(this, a0, a1, a2, a3, a4, a5, a6, a7, a8); }
uint32_t jgl::Sprite::draw_blended(Surface* a0, Surface* a1, uint32_t a2, uint32_t a3, const uint8_t* a4, Palette* a5) { return civ3::detail::call_slot<&jgl::sprite::draw_blended, uint32_t>(this, a0, a1, a2, a3, a4, a5); }
uint32_t jgl::Sprite::draw_tinted(Surface* a0, uint32_t a1, uint32_t a2, uint32_t a3, Palette* a4, uint32_t a5) { return civ3::detail::call_slot<&jgl::sprite::draw_translucent, uint32_t>(this, a0, a1, a2, a3, a4, a5); }

// jgl::palette_vtable
civ3::Vtable jgl::Palette::class_vtable() const { return JGL_VTABLE(palette_vtable); }
uint32_t jgl::Palette::delete_object(uint32_t a0) { return civ3::detail::call_slot<&jgl::palette::delete_object, uint32_t>(this, a0); }
void jgl::Palette::reset() { return civ3::detail::call_slot<&jgl::palette::reset, void>(this); }
uint32_t jgl::Palette::invalidate() { return civ3::detail::call_slot<&jgl::palette::invalidate, uint32_t>(this); }
void jgl::Palette::animate() { return civ3::detail::call_slot<&jgl::palette::animate, void>(this); }
uint32_t jgl::Palette::get_entries(uint8_t* a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::palette::get_entries, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Palette::set_entries(const uint8_t* a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::palette::set_entries, uint32_t>(this, a0, a1, a2); }
uint16_t* jgl::Palette::rgb555_table() { return civ3::detail::call_slot<&jgl::palette::rgb555_table, uint16_t*>(this); }
uint16_t* jgl::Palette::rgb565_table() { return civ3::detail::call_slot<&jgl::palette::rgb565_table, uint16_t*>(this); }
uint8_t* jgl::Palette::entry_colour(uint32_t a0) { return civ3::detail::call_slot<&jgl::palette::entry_rgb, uint8_t*>(this, a0); }

// jgl::font_base_vtable
civ3::Vtable jgl::FontBase::font_class() const { return JGL_VTABLE(font_base_vtable); }
uint32_t jgl::FontBase::delete_font(uint32_t) { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0x0, "interface_vtables"); }
uint32_t jgl::FontBase::load_font(const char* a0, const char* a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::unimplemented_4, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::FontBase::make_font(const char*, uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0x8, "interface_vtables"); }
uint32_t jgl::FontBase::release_font() { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0xc, "interface_vtables"); }
uint32_t jgl::FontBase::text_width(const char*, uint32_t) { civ3::detail::vtable_dropped_trap("jgl::font_base_vtable", 0x10, "interface_vtables"); }

// jgl::font_vtable, and the object base's jgl::font_object_vtable
civ3::Vtable jgl::Font::font_class() const { return JGL_VTABLE(font_vtable); }
civ3::Vtable jgl::Font::class_vtable() const { return JGL_VTABLE(font_object_vtable); }
uint32_t jgl::Font::delete_object(uint32_t a0) { return civ3::detail::call_slot<&jgl::font::delete_from_base, uint32_t>(static_cast<Object*>(this), a0); }
uint32_t jgl::Font::delete_font(uint32_t a0) { return civ3::detail::call_slot<&jgl::font::delete_object, uint32_t>(this, a0); }
uint32_t jgl::Font::load_font(const char* a0, const char* a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::font::load, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Font::make_font(const char* a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::font::create, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Font::release_font() { return civ3::detail::call_slot<&jgl::font::release, uint32_t>(this); }
uint32_t jgl::Font::text_width(const char* a0, uint32_t a1) { return civ3::detail::call_slot<&jgl::font::text_width, uint32_t>(this, a0, a1); }

// jgl::graphsy_base_vtable
civ3::Vtable jgl::GraphsyBase::class_vtable() const { return JGL_VTABLE(graphsy_base_vtable); }
uint32_t jgl::GraphsyBase::delete_object(uint32_t) { civ3::detail::vtable_dropped_trap("jgl::graphsy_base_vtable", 0x0, "interface_vtables"); }
uint32_t jgl::GraphsyBase::initialize(EventSink*, const char*, EngineSurface*, uint32_t) { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x4, "_purecall"); }
void jgl::GraphsyBase::shutdown() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x8, "_purecall"); }
void jgl::GraphsyBase::release() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0xc, "_purecall"); }
uint32_t jgl::GraphsyBase::start() { civ3::detail::vtable_purecall_trap("jgl::graphsy_base_vtable", 0x10, "_purecall"); }
uint32_t jgl::GraphsyBase::window_handle() { return civ3::detail::call_slot<&jgl::graphsy::is_rgb565, uint32_t>(this); }
uint32_t jgl::GraphsyBase::instance_handle() { return civ3::detail::call_slot<&jgl::graphsy::is_rgb565, uint32_t>(this); }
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
uint32_t jgl::Graphsy::delete_object(uint32_t a0) { return civ3::detail::call_slot<&jgl::graphsy::delete_object, uint32_t>(this, a0); }
uint32_t jgl::Graphsy::initialize(EventSink* a0, const char* a1, EngineSurface* a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::init, uint32_t>(this, a0, a1, a2, a3); }
void jgl::Graphsy::shutdown() { return civ3::detail::call_slot<&jgl::graphsy::shutdown, void>(this); }
void jgl::Graphsy::release() { return civ3::detail::call_slot<&jgl::graphsy::release, void>(this); }
uint32_t jgl::Graphsy::start() { return civ3::detail::call_slot<&jgl::graphsy::show, uint32_t>(this); }
uint32_t jgl::Graphsy::window_handle() { return civ3::detail::call_slot<&jgl::graphsy::window, uint32_t>(this); }
uint32_t jgl::Graphsy::instance_handle() { return civ3::detail::call_slot<&jgl::graphsy::instance, uint32_t>(this); }
void jgl::Graphsy::place_window(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::place_window, void>(this, a0, a1, a2, a3); }
void jgl::Graphsy::screen_to_client(int32_t* a0, int32_t* a1) { return civ3::detail::call_slot<&jgl::graphsy::pointer, void>(this, a0, a1); }
uint32_t jgl::Graphsy::invalidate_window(Rect* a0) { return civ3::detail::call_slot<&jgl::graphsy::invalidate, uint32_t>(this, a0); }
void jgl::Graphsy::window_rect(Rect* a0) { return civ3::detail::call_slot<&jgl::graphsy::window_rect, void>(this, a0); }
uint32_t jgl::Graphsy::set_mode(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&jgl::graphsy::set_mode, uint32_t>(this, a0, a1, a2); }
uint32_t jgl::Graphsy::set_mode_refresh(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4) { return civ3::detail::call_slot<&jgl::graphsy::set_mode_refresh, uint32_t>(this, a0, a1, a2, a3, a4); }
uint32_t jgl::Graphsy::keep_mode(int32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::detail::call_slot<&jgl::graphsy::keep_mode, uint32_t>(this, a0, a1, a2, a3); }
uint32_t jgl::Graphsy::change_mode(int32_t a0) { return civ3::detail::call_slot<&jgl::graphsy::change_mode, uint32_t>(this, a0); }
jgl::GrowingArray* jgl::Graphsy::modes() { return civ3::detail::call_slot<&jgl::graphsy::modes, jgl::GrowingArray*>(this); }
uint32_t jgl::Graphsy::switch_mode(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&jgl::graphsy::switch_mode, uint32_t>(this, a0, a1); }
uint32_t jgl::Graphsy::restore_mode() { return civ3::detail::call_slot<&jgl::graphsy::restore_mode, uint32_t>(this); }
jgl::Font* jgl::Graphsy::make_font(Font** a0) { return civ3::detail::call_slot<&jgl::graphsy::new_font, jgl::Font*>(this, a0); }
jgl::Palette* jgl::Graphsy::make_palette(PaletteHolder* a0) { return civ3::detail::call_slot<&jgl::graphsy::new_palette, jgl::Palette*>(this, a0); }
jgl::Surface* jgl::Graphsy::make_surface(EngineSurface* a0, uint32_t a1) { return civ3::detail::call_slot<&jgl::graphsy::new_surface, jgl::Surface*>(this, a0, a1); }
jgl::Sprite* jgl::Graphsy::make_sprite(Sprite** a0, uint32_t a1) { return civ3::detail::call_slot<&jgl::graphsy::new_sprite, jgl::Sprite*>(this, a0, a1); }
void jgl::Graphsy::destroy_font(Font* a0) { return civ3::detail::call_slot<&jgl::graphsy::delete_graphics_object, void>(this, a0); }
uint32_t jgl::Graphsy::destroy_surface(Surface* a0) { return civ3::detail::call_slot<&jgl::graphsy::delete_graphics_object, uint32_t>(this, a0); }
void jgl::Graphsy::destroy_palette(Palette* a0) { return civ3::detail::call_slot<&jgl::graphsy::delete_graphics_object, void>(this, a0); }
void jgl::Graphsy::destroy_sprite(Sprite* a0) { return civ3::detail::call_slot<&jgl::graphsy::delete_graphics_object, void>(this, a0); }
uint32_t jgl::Graphsy::set_sprite_scale(uint32_t a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&jgl::sprite::scale_set, uint32_t>(this, a0, a1, a2); }
void jgl::Graphsy::get_sprite_scale(uint32_t* a0, uint32_t* a1, uint32_t* a2) { return civ3::detail::call_slot<&jgl::sprite::scale_get, void>(this, a0, a1, a2); }
void jgl::Graphsy::present(Rect* a0) { return civ3::detail::call_slot<&jgl::graphsy::present, void>(this, a0); }
uint32_t jgl::Graphsy::screen_width() { return civ3::detail::call_slot<&jgl::graphsy::width, uint32_t>(this); }
uint32_t jgl::Graphsy::screen_height() { return civ3::detail::call_slot<&jgl::graphsy::height, uint32_t>(this); }
int32_t jgl::Graphsy::screen_bits() { return civ3::detail::call_slot<&jgl::graphsy::bits, int32_t>(this); }
uint32_t jgl::Graphsy::is_rgb565() { return civ3::detail::call_slot<&jgl::graphsy::is_rgb565, uint32_t>(this); }
uint32_t jgl::Graphsy::initialize_fonts() { return civ3::detail::call_slot<&jgl::graphsy::fonts_begin, uint32_t>(this); }
void jgl::Graphsy::shutdown_fonts() { return civ3::detail::call_slot<&jgl::graphsy::fonts_end, void>(this); }
uint32_t jgl::Graphsy::init_global_palette(PaletteHolder* a0, PaletteHolder* a1) { return civ3::detail::call_slot<&jgl::graphsy::set_palette, uint32_t>(this, a0, a1); }
uint32_t jgl::Graphsy::release_global_palette() { return civ3::detail::call_slot<&jgl::graphsy::release_palette, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_frame() { return civ3::detail::call_slot<&jgl::graphsy::pump_frame, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_message() { return civ3::detail::call_slot<&jgl::graphsy::pump_message, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_other() { return civ3::detail::call_slot<&jgl::graphsy::pump_other, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_paint() { return civ3::detail::call_slot<&jgl::graphsy::pump_paint, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_key() { return civ3::detail::call_slot<&jgl::graphsy::pump_key, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_char() { return civ3::detail::call_slot<&jgl::graphsy::pump_char, uint32_t>(this); }
uint32_t jgl::Graphsy::pump_mouse() { return civ3::detail::call_slot<&jgl::graphsy::pump_mouse, uint32_t>(this); }
void jgl::Graphsy::discard_keys() { return civ3::detail::call_slot<&jgl::graphsy::discard_keys, void>(this); }
void jgl::Graphsy::discard_mouse() { return civ3::detail::call_slot<&jgl::graphsy::discard_mouse, void>(this); }
uint32_t jgl::Graphsy::pump_timers() { return civ3::detail::call_slot<&jgl::graphsy::pump_timers, uint32_t>(this); }

