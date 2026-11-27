// Constant vtable definitions for jgl.dll.

#include "civ3/guest/jgl_override.h"
#include "jgl/vtable_methods.h"
#include "jgl/object.h"
#include "jgl/sprite.h"
#include "jgl/surface.h"

namespace jgl::vtables {

// 0x1006821c (1 slot)
JGL_VTABLE_DEF(object_vtable, JGL_VDROPPED(0x10001330u, "interface_vtables"));

// 0x10068220 (1 slot)
JGL_VTABLE_DEF(object_node_vtable, JGL_VSLOT(jgl::object::node_scalar_deleting_destructor));

// 0x10068238 (60 slots)
JGL_VTABLE_DEF(surface_vtable,
	JGL_VSLOT(jgl::surface::scalar_deleting_destructor), // 0x0
	JGL_VSLOT(jgl::surface::create), // 0x4
	JGL_VSLOT(jgl::surface::destroy), // 0x8
	JGL_VSLOT(jgl::surface::pixel), // 0xc
	JGL_VSLOT(jgl::surface::lock), // 0x10
	JGL_VSLOT(jgl::surface::pixel_sized), // 0x14
	JGL_VSLOT(jgl::surface::lock_sized), // 0x18
	JGL_VSLOT(jgl::surface::pixel_sized), // 0x1c
	JGL_VSLOT(jgl::surface::lock_sized), // 0x20
	JGL_VSLOT(jgl::surface::unlock), // 0x24
	JGL_VSLOT(jgl::surface::hold_dc), // 0x28
	JGL_VSLOT(jgl::surface::release_dc), // 0x2c
	JGL_VSLOT(jgl::graphsy::ignored_1), // 0x30
	JGL_VSLOT(jgl::surface::set_clip), // 0x34
	JGL_VSLOT(jgl::surface::draw_behind), // 0x38
	JGL_VDROPPED(0x10001fa0u, "unused_surface_slots"), // 0x3c
	JGL_VSLOT(jgl::surface::stretch_to), // 0x40
	JGL_VSLOT(jgl::surface::fill), // 0x44
	JGL_VSLOT(jgl::surface::tint), // 0x48
	JGL_VDROPPED(0x10002360u, "unused_surface_slots"), // 0x4c
	JGL_VDROPPED(0x100023d0u, "unused_surface_slots"), // 0x50
	JGL_VSLOT(jgl::surface::shade), // 0x54
	JGL_VSLOT(jgl::surface::replace), // 0x58
	JGL_VSLOT(jgl::surface::remap), // 0x5c
	JGL_VDROPPED(0x100021e0u, "unused_surface_slots"), // 0x60
	JGL_VSLOT(jgl::surface::line), // 0x64
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x68
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x6c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x70
	JGL_VDROPPED(0x10007bb0u, "load_png"), // 0x74
	JGL_VDROPPED(0x100025d0u, "pcx_writer"), // 0x78
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x7c
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x80
	JGL_VSLOT(jgl::surface::draw), // 0x84
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x88
	JGL_VDROPPED(0x100024f0u, "unused_surface_slots"), // 0x8c
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x90
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x94
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x98
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x9c
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0xa0
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0xa4
	JGL_VSLOT(jgl::surface::select_font), // 0xa8
	JGL_VSLOT(jgl::surface::deselect_font), // 0xac
	JGL_VSLOT(jgl::surface::text_index), // 0xb0
	JGL_VSLOT(jgl::surface::text_rgb), // 0xb4
	JGL_VSLOT(jgl::surface::text_out), // 0xb8
	JGL_VDROPPED(0x10002600u, "unused_surface_slots"), // 0xbc
	JGL_VSLOT(jgl::surface::clear_colour), // 0xc0
	JGL_VSLOT(jgl::surface::reset_clip), // 0xc4
	JGL_VSLOT(jgl::surface::get_clip), // 0xc8
	JGL_VSLOT(jgl::surface::clip), // 0xcc
	JGL_VSLOT(jgl::surface::get_bounds), // 0xd0
	JGL_VSLOT(jgl::surface::bounds), // 0xd4
	JGL_VSLOT(jgl::surface::width), // 0xd8
	JGL_VSLOT(jgl::surface::height), // 0xdc
	JGL_VSLOT(jgl::surface::pitch), // 0xe0
	JGL_VSLOT(jgl::surface::format), // 0xe4
	JGL_VSLOT(jgl::surface::palette), // 0xe8
	JGL_VSLOT(jgl::surface::set_palette) // 0xec
);

// 0x10068440 (41 slots)
JGL_VTABLE_DEF(sprite_vtable,
	JGL_VSLOT(jgl::sprite::delete_object), // 0x0
	JGL_VSLOT(jgl::sprite::create), // 0x4
	JGL_VSLOT(jgl::sprite::free_pixels), // 0x8
	JGL_VSLOT(jgl::sprite::copy), // 0xc
	JGL_VSLOT(jgl::sprite::set_palette), // 0x10
	JGL_VSLOT(jgl::sprite::get_palette), // 0x14
	JGL_VSLOT(jgl::sprite::set_key), // 0x18
	JGL_VDROPPED(0x10009740u, "unused_sprite_slots"), // 0x1c
	JGL_VSLOT(jgl::sprite::pixel_data), // 0x20
	JGL_VSLOT(jgl::graphsy::ignored_1), // 0x24
	JGL_VSLOT(jgl::sprite::bit_depth), // 0x28
	JGL_VSLOT(jgl::sprite::pitch), // 0x2c
	JGL_VSLOT(jgl::sprite::width), // 0x30
	JGL_VSLOT(jgl::sprite::height), // 0x34
	JGL_VDROPPED(0x10008030u, "unused_sprite_slots"), // 0x38
	JGL_VDROPPED(0x10008b10u, "unused_sprite_slots"), // 0x3c
	JGL_VDROPPED(0x100089d0u, "unused_sprite_slots"), // 0x40
	JGL_VSLOT(jgl::sprite::draw), // 0x44
	JGL_VDROPPED(0x10009950u, "unused_sprite_slots"), // 0x48
	JGL_VDROPPED(0x100099c0u, "unused_sprite_slots"), // 0x4c
	JGL_VSLOT(jgl::sprite::draw_alpha), // 0x50
	JGL_VDROPPED(0x10009a30u, "unused_sprite_slots"), // 0x54
	JGL_VSLOT(jgl::sprite::draw_masked), // 0x58
	JGL_VSLOT(jgl::sprite::draw_direct), // 0x5c
	JGL_VDROPPED(0x10008db0u, "unused_sprite_slots"), // 0x60
	JGL_VDROPPED(0x10008ca0u, "unused_sprite_slots"), // 0x64
	JGL_VDROPPED(0x10008be0u, "unused_sprite_slots"), // 0x68
	JGL_VDROPPED(0x10008860u, "unused_sprite_slots"), // 0x6c
	JGL_VDROPPED(0x10008750u, "unused_sprite_slots"), // 0x70
	JGL_VSLOT(jgl::sprite::draw_keyed), // 0x74
	JGL_VDROPPED(0x100098f0u, "unused_sprite_slots"), // 0x78
	JGL_VSLOT(jgl::sprite::draw_shaded), // 0x7c
	JGL_VDROPPED(0x10008e30u, "unused_sprite_slots"), // 0x80
	JGL_VSLOT(jgl::sprite::draw_filtered), // 0x84
	JGL_VSLOT(jgl::sprite::draw_blended_scaled), // 0x88
	JGL_VSLOT(jgl::sprite::draw_blended), // 0x8c
	JGL_VDROPPED(0x10009140u, "unused_sprite_slots"), // 0x90
	JGL_VSLOT(jgl::sprite::draw_translucent), // 0x94
	JGL_VDROPPED(0x10009750u, "unused_sprite_slots"), // 0x98
	JGL_VDROPPED(0x10008310u, "unused_sprite_slots"), // 0x9c
	JGL_VDROPPED(0x10008490u, "unused_sprite_slots") // 0xa0
);

// 0x100685f8 (86 slots)
JGL_VTABLE_DEF(graphsy_vtable,
	JGL_VSLOT(jgl::graphsy::delete_object), // 0x0
	JGL_VSLOT(jgl::graphsy::init), // 0x4
	JGL_VSLOT(jgl::graphsy::shutdown), // 0x8
	JGL_VSLOT(jgl::graphsy::release), // 0xc
	JGL_VSLOT(jgl::graphsy::show), // 0x10
	JGL_VDROPPED(0x1003beb0u, "unused_graphsy_slots"), // 0x14
	JGL_VDROPPED(0x1003bec0u, "unused_graphsy_slots"), // 0x18
	JGL_VDROPPED(0x1003bed0u, "unused_graphsy_slots"), // 0x1c
	JGL_VSLOT(jgl::graphsy::window), // 0x20
	JGL_VSLOT(jgl::graphsy::instance), // 0x24
	JGL_VSLOT(jgl::graphsy::place_window), // 0x28
	JGL_VSLOT(jgl::graphsy::pointer), // 0x2c
	JGL_VSLOT(jgl::graphsy::invalidate), // 0x30
	JGL_VDROPPED(0x1003bb90u, "unused_graphsy_slots"), // 0x34
	JGL_VSLOT(jgl::graphsy::window_rect), // 0x38
	JGL_VDROPPED(0x1003b7a0u, "unused_graphsy_slots"), // 0x3c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x40
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x44
	JGL_VSLOT(jgl::graphsy::is_rgb565), // 0x48
	JGL_VDROPPED(0x1003c6b0u, "interface_vtables"), // 0x4c
	JGL_VDROPPED(0x1003b7b0u, "unused_graphsy_slots"), // 0x50
	JGL_VDROPPED(0x1003b9b0u, "unused_graphsy_slots"), // 0x54
	JGL_VSLOT(jgl::graphsy::set_mode), // 0x58
	JGL_VSLOT(jgl::graphsy::set_mode_refresh), // 0x5c
	JGL_VSLOT(jgl::graphsy::keep_mode), // 0x60
	JGL_VSLOT(jgl::graphsy::change_mode), // 0x64
	JGL_VSLOT(jgl::graphsy::modes), // 0x68
	JGL_VSLOT(jgl::graphsy::switch_mode), // 0x6c
	JGL_VSLOT(jgl::graphsy::restore_mode), // 0x70
	JGL_VSLOT(jgl::graphsy::new_font), // 0x74
	JGL_VSLOT(jgl::graphsy::new_palette), // 0x78
	JGL_VSLOT(jgl::graphsy::new_surface), // 0x7c
	JGL_VSLOT(jgl::graphsy::new_sprite), // 0x80
	JGL_VDROPPED(0x1003bde0u, "interface_vtables"), // 0x84
	JGL_VSLOT(jgl::graphsy::delete_graphics_object), // 0x88
	JGL_VSLOT(jgl::graphsy::delete_graphics_object), // 0x8c
	JGL_VSLOT(jgl::graphsy::delete_graphics_object), // 0x90
	JGL_VSLOT(jgl::graphsy::delete_graphics_object), // 0x94
	JGL_VSLOT(jgl::graphsy::ignored_1), // 0x98
	JGL_VSLOT(jgl::sprite::scale_set), // 0x9c
	JGL_VSLOT(jgl::sprite::scale_get), // 0xa0
	JGL_VSLOT(jgl::graphsy::present), // 0xa4
	JGL_VSLOT(jgl::graphsy::width), // 0xa8
	JGL_VSLOT(jgl::graphsy::height), // 0xac
	JGL_VSLOT(jgl::graphsy::bits), // 0xb0
	JGL_VSLOT(jgl::graphsy::is_rgb565), // 0xb4
	JGL_VSLOT(jgl::graphsy::fonts_begin), // 0xb8
	JGL_VSLOT(jgl::graphsy::fonts_end), // 0xbc
	JGL_VSLOT(jgl::graphsy::set_palette), // 0xc0
	JGL_VSLOT(jgl::graphsy::release_palette), // 0xc4
	JGL_VDROPPED(0x1003bdf0u, "interface_vtables"), // 0xc8
	JGL_VDROPPED(0x1003bdf0u, "interface_vtables"), // 0xcc
	JGL_VDROPPED(0x1003bdf0u, "interface_vtables"), // 0xd0
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0xd4
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xd8
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xdc
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xe0
	JGL_VDROPPED(0x1003be00u, "interface_vtables"), // 0xe4
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xe8
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0xec
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xf0
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xf4
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xf8
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xfc
	JGL_VDROPPED(0x1003be30u, "interface_vtables"), // 0x100
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x104
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0x108
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x10c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x110
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x114
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x118
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x11c
	JGL_VDROPPED(0x1003d850u, "unused_graphsy_slots"), // 0x120
	JGL_VSLOT(jgl::graphsy::pump_frame), // 0x124
	JGL_VSLOT(jgl::graphsy::pump_message), // 0x128
	JGL_VSLOT(jgl::graphsy::pump_other), // 0x12c
	JGL_VSLOT(jgl::graphsy::pump_paint), // 0x130
	JGL_VSLOT(jgl::graphsy::pump_key), // 0x134
	JGL_VSLOT(jgl::graphsy::pump_char), // 0x138
	JGL_VSLOT(jgl::graphsy::pump_mouse), // 0x13c
	JGL_VDROPPED(0x1003d630u, "unused_graphsy_slots"), // 0x140
	JGL_VDROPPED(0x1003d680u, "unused_graphsy_slots"), // 0x144
	JGL_VSLOT(jgl::graphsy::discard_keys), // 0x148
	JGL_VSLOT(jgl::graphsy::discard_mouse), // 0x14c
	JGL_VSLOT(jgl::graphsy::pump_timers), // 0x150
	JGL_VDROPPED(0x1003c180u, "unused_graphsy_slots") // 0x154
);

// 0x10068750 (86 slots)
JGL_VTABLE_DEF(graphsy_base_vtable,
	JGL_VDROPPED(0x1003be60u, "interface_vtables"), // 0x0
	JGL_VPURE(), // 0x4
	JGL_VPURE(), // 0x8
	JGL_VPURE(), // 0xc
	JGL_VPURE(), // 0x10
	JGL_VPURE(), // 0x14
	JGL_VPURE(), // 0x18
	JGL_VPURE(), // 0x1c
	JGL_VSLOT(jgl::graphsy::is_rgb565), // 0x20
	JGL_VSLOT(jgl::graphsy::is_rgb565), // 0x24
	JGL_VDROPPED(0x1003bdd0u, "interface_vtables"), // 0x28
	JGL_VPURE(), // 0x2c
	JGL_VPURE(), // 0x30
	JGL_VPURE(), // 0x34
	JGL_VPURE(), // 0x38
	JGL_VPURE(), // 0x3c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x40
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x44
	JGL_VSLOT(jgl::graphsy::is_rgb565), // 0x48
	JGL_VDROPPED(0x1003c6b0u, "interface_vtables"), // 0x4c
	JGL_VPURE(), // 0x50
	JGL_VPURE(), // 0x54
	JGL_VPURE(), // 0x58
	JGL_VPURE(), // 0x5c
	JGL_VPURE(), // 0x60
	JGL_VPURE(), // 0x64
	JGL_VPURE(), // 0x68
	JGL_VPURE(), // 0x6c
	JGL_VPURE(), // 0x70
	JGL_VPURE(), // 0x74
	JGL_VPURE(), // 0x78
	JGL_VPURE(), // 0x7c
	JGL_VPURE(), // 0x80
	JGL_VDROPPED(0x1003bde0u, "interface_vtables"), // 0x84
	JGL_VPURE(), // 0x88
	JGL_VPURE(), // 0x8c
	JGL_VPURE(), // 0x90
	JGL_VPURE(), // 0x94
	JGL_VSLOT(jgl::graphsy::ignored_1), // 0x98
	JGL_VPURE(), // 0x9c
	JGL_VPURE(), // 0xa0
	JGL_VPURE(), // 0xa4
	JGL_VPURE(), // 0xa8
	JGL_VPURE(), // 0xac
	JGL_VPURE(), // 0xb0
	JGL_VPURE(), // 0xb4
	JGL_VPURE(), // 0xb8
	JGL_VPURE(), // 0xbc
	JGL_VPURE(), // 0xc0
	JGL_VPURE(), // 0xc4
	JGL_VDROPPED(0x1003bdf0u, "interface_vtables"), // 0xc8
	JGL_VDROPPED(0x1003bdf0u, "interface_vtables"), // 0xcc
	JGL_VDROPPED(0x1003bdf0u, "interface_vtables"), // 0xd0
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0xd4
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xd8
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xdc
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xe0
	JGL_VDROPPED(0x1003be00u, "interface_vtables"), // 0xe4
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xe8
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0xec
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xf0
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xf4
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xf8
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0xfc
	JGL_VDROPPED(0x1003be30u, "interface_vtables"), // 0x100
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x104
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0x108
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x10c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x110
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x114
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x118
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x11c
	JGL_VPURE(), // 0x120
	JGL_VPURE(), // 0x124
	JGL_VPURE(), // 0x128
	JGL_VPURE(), // 0x12c
	JGL_VPURE(), // 0x130
	JGL_VPURE(), // 0x134
	JGL_VPURE(), // 0x138
	JGL_VPURE(), // 0x13c
	JGL_VPURE(), // 0x140
	JGL_VPURE(), // 0x144
	JGL_VPURE(), // 0x148
	JGL_VPURE(), // 0x14c
	JGL_VPURE(), // 0x150
	JGL_VSLOT(jgl::graphsy::ignored_1) // 0x154
);

// 0x100688ac (5 slots)
JGL_VTABLE_DEF(font_vtable,
	JGL_VSLOT(jgl::font::delete_object), // 0x0
	JGL_VSLOT(jgl::font::load), // 0x4
	JGL_VSLOT(jgl::font::create), // 0x8
	JGL_VSLOT(jgl::font::release), // 0xc
	JGL_VSLOT(jgl::font::text_width) // 0x10
);

// 0x100688c0 (1 slot)
JGL_VTABLE_DEF(font_object_vtable, JGL_VSLOT(jgl::font::delete_from_base));

// 0x100688c4 (5 slots)
JGL_VTABLE_DEF(font_base_vtable,
	JGL_VDROPPED(0x1003c6d0u, "interface_vtables"), // 0x0
	JGL_VSLOT(jgl::graphsy::unimplemented_4), // 0x4
	JGL_VDROPPED(0x1003be00u, "interface_vtables"), // 0x8
	JGL_VDROPPED(0x1003c6b0u, "interface_vtables"), // 0xc
	JGL_VDROPPED(0x1003c6c0u, "interface_vtables") // 0x10
);

// 0x10068938 (9 slots)
JGL_VTABLE_DEF(palette_vtable,
	JGL_VSLOT(jgl::palette::delete_object), // 0x0
	JGL_VSLOT(jgl::palette::reset), // 0x4
	JGL_VSLOT(jgl::palette::invalidate), // 0x8
	JGL_VSLOT(jgl::palette::animate), // 0xc
	JGL_VSLOT(jgl::palette::get_entries), // 0x10
	JGL_VSLOT(jgl::palette::set_entries), // 0x14
	JGL_VSLOT(jgl::palette::rgb555_table), // 0x18
	JGL_VSLOT(jgl::palette::rgb565_table), // 0x1c
	JGL_VSLOT(jgl::palette::entry_rgb) // 0x20
);

} // namespace jgl::vtables
