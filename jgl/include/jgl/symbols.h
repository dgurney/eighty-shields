// Original symbol addresses for jgl.dll globals, literals, and vtables.
#pragma once

#include <cstdint>

namespace jgl::globals {
inline constexpr uint32_t copy_data_callback = 0x10070f38u;
inline constexpr uint32_t display_mode_records = 0x10070f1cu;
inline constexpr uint32_t display_modes = 0x10070ef4u;
inline constexpr uint32_t entry_rgb = 0x10070f40u;
inline constexpr uint32_t event_sink = 0x10070f3cu;
inline constexpr uint32_t font_base_vtable = 0x100688c4u;
inline constexpr uint32_t font_object_vtable = 0x100688c0u;
inline constexpr uint32_t font_vtable = 0x100688acu;
inline constexpr uint32_t global_hpalette = 0x10070f44u;
inline constexpr uint32_t global_palette_holder = 0x10070f48u;
inline constexpr uint32_t global_palette_second_holder = 0x10070f4cu;
inline constexpr uint32_t graphsy = 0x10070d30u;
inline constexpr uint32_t graphsy_base_vtable = 0x10068750u;
inline constexpr uint32_t graphsy_owned = 0x10070f30u;
inline constexpr uint32_t graphsy_vtable = 0x100685f8u;
inline constexpr uint32_t measuring_dc = 0x10070f34u;
inline constexpr uint32_t object_list = 0x10070d34u;
inline constexpr uint32_t object_node_vtable = 0x10068220u;
inline constexpr uint32_t object_vtable = 0x1006821cu;
inline constexpr uint32_t palette_vtable = 0x10068938u;
inline constexpr uint32_t random_scale = 0x10068228u;
inline constexpr uint32_t sprite_pixels = 0x10070d98u;
inline constexpr uint32_t sprite_scale_unit = 0x1006c104u;
inline constexpr uint32_t sprite_scale_x = 0x1006c0fcu;
inline constexpr uint32_t sprite_scale_y = 0x1006c100u;
inline constexpr uint32_t sprite_vtable = 0x10068440u;
inline constexpr uint32_t str_draw_buffer_failed = 0x1006c050u;
inline constexpr uint32_t str_fatal_error = 0x1006c088u;
inline constexpr uint32_t surface_vtable = 0x10068238u;
inline constexpr uint32_t system_colours_first = 0x100688e8u;
inline constexpr uint32_t system_colours_last = 0x10068910u;
inline constexpr uint32_t window_class_name = 0x1006c12cu;
} // namespace jgl::globals
