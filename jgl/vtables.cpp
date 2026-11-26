// Constant vtable and vbtable definitions for jgl.dll (#483, decision 3 of #440).
// Verified against the mapped image by Civ3Remaster --check-literals (source_literals).

#include "civ3/guest/jgl_override.h"

JGL_HAND_WRITTEN(font_object_create);
JGL_HAND_WRITTEN(font_object_delete);
JGL_HAND_WRITTEN(font_object_delete_from_base);
JGL_HAND_WRITTEN(font_object_load);
JGL_HAND_WRITTEN(font_object_release);
JGL_HAND_WRITTEN(font_object_text_width);
JGL_HAND_WRITTEN(graphsy_bits);
JGL_HAND_WRITTEN(graphsy_change_mode);
JGL_HAND_WRITTEN(graphsy_delete);
JGL_HAND_WRITTEN(graphsy_delete_object);
JGL_HAND_WRITTEN(graphsy_discard_keys);
JGL_HAND_WRITTEN(graphsy_discard_mouse);
JGL_HAND_WRITTEN(graphsy_fonts_begin);
JGL_HAND_WRITTEN(graphsy_fonts_end);
JGL_HAND_WRITTEN(graphsy_height);
JGL_HAND_WRITTEN(graphsy_init);
JGL_HAND_WRITTEN(graphsy_instance);
JGL_HAND_WRITTEN(graphsy_invalidate);
JGL_HAND_WRITTEN(graphsy_keep_mode);
JGL_HAND_WRITTEN(graphsy_modes);
JGL_HAND_WRITTEN(graphsy_new_font);
JGL_HAND_WRITTEN(graphsy_new_palette);
JGL_HAND_WRITTEN(graphsy_new_sprite);
JGL_HAND_WRITTEN(graphsy_new_surface);
JGL_HAND_WRITTEN(graphsy_place_window);
JGL_HAND_WRITTEN(graphsy_pointer);
JGL_HAND_WRITTEN(graphsy_present);
JGL_HAND_WRITTEN(graphsy_pump_char);
JGL_HAND_WRITTEN(graphsy_pump_frame);
JGL_HAND_WRITTEN(graphsy_pump_key);
JGL_HAND_WRITTEN(graphsy_pump_message);
JGL_HAND_WRITTEN(graphsy_pump_mouse);
JGL_HAND_WRITTEN(graphsy_pump_other);
JGL_HAND_WRITTEN(graphsy_pump_paint);
JGL_HAND_WRITTEN(graphsy_pump_timers);
JGL_HAND_WRITTEN(graphsy_release);
JGL_HAND_WRITTEN(graphsy_release_palette);
JGL_HAND_WRITTEN(graphsy_restore_mode);
JGL_HAND_WRITTEN(graphsy_set_mode);
JGL_HAND_WRITTEN(graphsy_set_mode_refresh);
JGL_HAND_WRITTEN(graphsy_set_palette);
JGL_HAND_WRITTEN(graphsy_show);
JGL_HAND_WRITTEN(graphsy_shutdown);
JGL_HAND_WRITTEN(graphsy_switch_mode);
JGL_HAND_WRITTEN(graphsy_width);
JGL_HAND_WRITTEN(graphsy_window);
JGL_HAND_WRITTEN(graphsy_window_rect);
JGL_HAND_WRITTEN(ignored_1);
JGL_HAND_WRITTEN(is_rgb565);
JGL_HAND_WRITTEN(jgl_surface_bounds);
JGL_HAND_WRITTEN(jgl_surface_clear_colour);
JGL_HAND_WRITTEN(jgl_surface_clip);
JGL_HAND_WRITTEN(jgl_surface_create);
JGL_HAND_WRITTEN(jgl_surface_delete);
JGL_HAND_WRITTEN(jgl_surface_deselect_font);
JGL_HAND_WRITTEN(jgl_surface_destroy);
JGL_HAND_WRITTEN(jgl_surface_draw);
JGL_HAND_WRITTEN(jgl_surface_draw_behind);
JGL_HAND_WRITTEN(jgl_surface_fill);
JGL_HAND_WRITTEN(jgl_surface_format);
JGL_HAND_WRITTEN(jgl_surface_get_bounds);
JGL_HAND_WRITTEN(jgl_surface_get_clip);
JGL_HAND_WRITTEN(jgl_surface_height);
JGL_HAND_WRITTEN(jgl_surface_hold_dc);
JGL_HAND_WRITTEN(jgl_surface_line);
JGL_HAND_WRITTEN(jgl_surface_lock);
JGL_HAND_WRITTEN(jgl_surface_lock_sized);
JGL_HAND_WRITTEN(jgl_surface_palette);
JGL_HAND_WRITTEN(jgl_surface_pitch);
JGL_HAND_WRITTEN(jgl_surface_pixel);
JGL_HAND_WRITTEN(jgl_surface_pixel_sized);
JGL_HAND_WRITTEN(jgl_surface_release_dc);
JGL_HAND_WRITTEN(jgl_surface_remap);
JGL_HAND_WRITTEN(jgl_surface_replace);
JGL_HAND_WRITTEN(jgl_surface_reset_clip);
JGL_HAND_WRITTEN(jgl_surface_select_font);
JGL_HAND_WRITTEN(jgl_surface_set_clip);
JGL_HAND_WRITTEN(jgl_surface_set_palette);
JGL_HAND_WRITTEN(jgl_surface_shade);
JGL_HAND_WRITTEN(jgl_surface_stretch_to);
JGL_HAND_WRITTEN(jgl_surface_text_index);
JGL_HAND_WRITTEN(jgl_surface_text_out);
JGL_HAND_WRITTEN(jgl_surface_text_rgb);
JGL_HAND_WRITTEN(jgl_surface_tint);
JGL_HAND_WRITTEN(jgl_surface_unlock);
JGL_HAND_WRITTEN(jgl_surface_width);
JGL_HAND_WRITTEN(object_node_delete);
JGL_HAND_WRITTEN(palette_animate);
JGL_HAND_WRITTEN(palette_entry_rgb);
JGL_HAND_WRITTEN(palette_get_entries);
JGL_HAND_WRITTEN(palette_invalidate);
JGL_HAND_WRITTEN(palette_object_delete);
JGL_HAND_WRITTEN(palette_reset);
JGL_HAND_WRITTEN(palette_rgb555_table);
JGL_HAND_WRITTEN(palette_rgb565_table);
JGL_HAND_WRITTEN(palette_set_entries);
JGL_HAND_WRITTEN(sprite_blit);
JGL_HAND_WRITTEN(sprite_blit_alpha);
JGL_HAND_WRITTEN(sprite_blit_blended);
JGL_HAND_WRITTEN(sprite_blit_blended_scaled);
JGL_HAND_WRITTEN(sprite_blit_direct);
JGL_HAND_WRITTEN(sprite_blit_filtered);
JGL_HAND_WRITTEN(sprite_blit_keyed);
JGL_HAND_WRITTEN(sprite_blit_masked);
JGL_HAND_WRITTEN(sprite_blit_shaded);
JGL_HAND_WRITTEN(sprite_blit_translucent);
JGL_HAND_WRITTEN(sprite_object_bits);
JGL_HAND_WRITTEN(sprite_object_copy);
JGL_HAND_WRITTEN(sprite_object_create);
JGL_HAND_WRITTEN(sprite_object_delete);
JGL_HAND_WRITTEN(sprite_object_free);
JGL_HAND_WRITTEN(sprite_object_height);
JGL_HAND_WRITTEN(sprite_object_palette);
JGL_HAND_WRITTEN(sprite_object_pitch);
JGL_HAND_WRITTEN(sprite_object_pixels);
JGL_HAND_WRITTEN(sprite_object_set_key);
JGL_HAND_WRITTEN(sprite_object_set_palette);
JGL_HAND_WRITTEN(sprite_object_width);
JGL_HAND_WRITTEN(sprite_scale_get);
JGL_HAND_WRITTEN(sprite_scale_set);
JGL_HAND_WRITTEN(unimplemented_4);

namespace jgl::vtables {

// 0x1006821c (1 slot)
JGL_VTABLE_DEF(object_vtable, JGL_VDROPPED(0x10001330u, "interface_vtables"));

// 0x10068220 (1 slot)
JGL_VTABLE_DEF(object_node_vtable, JGL_VSLOT(object_node_delete));

// 0x10068238 (60 slots)
JGL_VTABLE_DEF(surface_vtable,
	JGL_VSLOT(jgl_surface_delete), // 0x0
	JGL_VSLOT(jgl_surface_create), // 0x4
	JGL_VSLOT(jgl_surface_destroy), // 0x8
	JGL_VSLOT(jgl_surface_pixel), // 0xc
	JGL_VSLOT(jgl_surface_lock), // 0x10
	JGL_VSLOT(jgl_surface_pixel_sized), // 0x14
	JGL_VSLOT(jgl_surface_lock_sized), // 0x18
	JGL_VSLOT(jgl_surface_pixel_sized), // 0x1c
	JGL_VSLOT(jgl_surface_lock_sized), // 0x20
	JGL_VSLOT(jgl_surface_unlock), // 0x24
	JGL_VSLOT(jgl_surface_hold_dc), // 0x28
	JGL_VSLOT(jgl_surface_release_dc), // 0x2c
	JGL_VSLOT(ignored_1), // 0x30
	JGL_VSLOT(jgl_surface_set_clip), // 0x34
	JGL_VSLOT(jgl_surface_draw_behind), // 0x38
	JGL_VDROPPED(0x10001fa0u, "unused_surface_slots"), // 0x3c
	JGL_VSLOT(jgl_surface_stretch_to), // 0x40
	JGL_VSLOT(jgl_surface_fill), // 0x44
	JGL_VSLOT(jgl_surface_tint), // 0x48
	JGL_VDROPPED(0x10002360u, "unused_surface_slots"), // 0x4c
	JGL_VDROPPED(0x100023d0u, "unused_surface_slots"), // 0x50
	JGL_VSLOT(jgl_surface_shade), // 0x54
	JGL_VSLOT(jgl_surface_replace), // 0x58
	JGL_VSLOT(jgl_surface_remap), // 0x5c
	JGL_VDROPPED(0x100021e0u, "unused_surface_slots"), // 0x60
	JGL_VSLOT(jgl_surface_line), // 0x64
	JGL_VSLOT(unimplemented_4), // 0x68
	JGL_VSLOT(unimplemented_4), // 0x6c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x70
	JGL_VDROPPED(0x10007bb0u, "load_png"), // 0x74
	JGL_VDROPPED(0x100025d0u, "pcx_writer"), // 0x78
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x7c
	JGL_VSLOT(unimplemented_4), // 0x80
	JGL_VSLOT(jgl_surface_draw), // 0x84
	JGL_VSLOT(unimplemented_4), // 0x88
	JGL_VDROPPED(0x100024f0u, "unused_surface_slots"), // 0x8c
	JGL_VSLOT(unimplemented_4), // 0x90
	JGL_VSLOT(unimplemented_4), // 0x94
	JGL_VSLOT(unimplemented_4), // 0x98
	JGL_VSLOT(unimplemented_4), // 0x9c
	JGL_VSLOT(unimplemented_4), // 0xa0
	JGL_VSLOT(unimplemented_4), // 0xa4
	JGL_VSLOT(jgl_surface_select_font), // 0xa8
	JGL_VSLOT(jgl_surface_deselect_font), // 0xac
	JGL_VSLOT(jgl_surface_text_index), // 0xb0
	JGL_VSLOT(jgl_surface_text_rgb), // 0xb4
	JGL_VSLOT(jgl_surface_text_out), // 0xb8
	JGL_VDROPPED(0x10002600u, "unused_surface_slots"), // 0xbc
	JGL_VSLOT(jgl_surface_clear_colour), // 0xc0
	JGL_VSLOT(jgl_surface_reset_clip), // 0xc4
	JGL_VSLOT(jgl_surface_get_clip), // 0xc8
	JGL_VSLOT(jgl_surface_clip), // 0xcc
	JGL_VSLOT(jgl_surface_get_bounds), // 0xd0
	JGL_VSLOT(jgl_surface_bounds), // 0xd4
	JGL_VSLOT(jgl_surface_width), // 0xd8
	JGL_VSLOT(jgl_surface_height), // 0xdc
	JGL_VSLOT(jgl_surface_pitch), // 0xe0
	JGL_VSLOT(jgl_surface_format), // 0xe4
	JGL_VSLOT(jgl_surface_palette), // 0xe8
	JGL_VSLOT(jgl_surface_set_palette) // 0xec
);

// 0x10068440 (41 slots)
JGL_VTABLE_DEF(sprite_vtable,
	JGL_VSLOT(sprite_object_delete), // 0x0
	JGL_VSLOT(sprite_object_create), // 0x4
	JGL_VSLOT(sprite_object_free), // 0x8
	JGL_VSLOT(sprite_object_copy), // 0xc
	JGL_VSLOT(sprite_object_set_palette), // 0x10
	JGL_VSLOT(sprite_object_palette), // 0x14
	JGL_VSLOT(sprite_object_set_key), // 0x18
	JGL_VDROPPED(0x10009740u, "unused_sprite_slots"), // 0x1c
	JGL_VSLOT(sprite_object_pixels), // 0x20
	JGL_VSLOT(ignored_1), // 0x24
	JGL_VSLOT(sprite_object_bits), // 0x28
	JGL_VSLOT(sprite_object_pitch), // 0x2c
	JGL_VSLOT(sprite_object_width), // 0x30
	JGL_VSLOT(sprite_object_height), // 0x34
	JGL_VDROPPED(0x10008030u, "unused_sprite_slots"), // 0x38
	JGL_VDROPPED(0x10008b10u, "unused_sprite_slots"), // 0x3c
	JGL_VDROPPED(0x100089d0u, "unused_sprite_slots"), // 0x40
	JGL_VSLOT(sprite_blit), // 0x44
	JGL_VDROPPED(0x10009950u, "unused_sprite_slots"), // 0x48
	JGL_VDROPPED(0x100099c0u, "unused_sprite_slots"), // 0x4c
	JGL_VSLOT(sprite_blit_alpha), // 0x50
	JGL_VDROPPED(0x10009a30u, "unused_sprite_slots"), // 0x54
	JGL_VSLOT(sprite_blit_masked), // 0x58
	JGL_VSLOT(sprite_blit_direct), // 0x5c
	JGL_VDROPPED(0x10008db0u, "unused_sprite_slots"), // 0x60
	JGL_VDROPPED(0x10008ca0u, "unused_sprite_slots"), // 0x64
	JGL_VDROPPED(0x10008be0u, "unused_sprite_slots"), // 0x68
	JGL_VDROPPED(0x10008860u, "unused_sprite_slots"), // 0x6c
	JGL_VDROPPED(0x10008750u, "unused_sprite_slots"), // 0x70
	JGL_VSLOT(sprite_blit_keyed), // 0x74
	JGL_VDROPPED(0x100098f0u, "unused_sprite_slots"), // 0x78
	JGL_VSLOT(sprite_blit_shaded), // 0x7c
	JGL_VDROPPED(0x10008e30u, "unused_sprite_slots"), // 0x80
	JGL_VSLOT(sprite_blit_filtered), // 0x84
	JGL_VSLOT(sprite_blit_blended_scaled), // 0x88
	JGL_VSLOT(sprite_blit_blended), // 0x8c
	JGL_VDROPPED(0x10009140u, "unused_sprite_slots"), // 0x90
	JGL_VSLOT(sprite_blit_translucent), // 0x94
	JGL_VDROPPED(0x10009750u, "unused_sprite_slots"), // 0x98
	JGL_VDROPPED(0x10008310u, "unused_sprite_slots"), // 0x9c
	JGL_VDROPPED(0x10008490u, "unused_sprite_slots") // 0xa0
);

// 0x100685f8 (86 slots)
JGL_VTABLE_DEF(graphsy_vtable,
	JGL_VSLOT(graphsy_delete), // 0x0
	JGL_VSLOT(graphsy_init), // 0x4
	JGL_VSLOT(graphsy_shutdown), // 0x8
	JGL_VSLOT(graphsy_release), // 0xc
	JGL_VSLOT(graphsy_show), // 0x10
	JGL_VDROPPED(0x1003beb0u, "unused_graphsy_slots"), // 0x14
	JGL_VDROPPED(0x1003bec0u, "unused_graphsy_slots"), // 0x18
	JGL_VDROPPED(0x1003bed0u, "unused_graphsy_slots"), // 0x1c
	JGL_VSLOT(graphsy_window), // 0x20
	JGL_VSLOT(graphsy_instance), // 0x24
	JGL_VSLOT(graphsy_place_window), // 0x28
	JGL_VSLOT(graphsy_pointer), // 0x2c
	JGL_VSLOT(graphsy_invalidate), // 0x30
	JGL_VDROPPED(0x1003bb90u, "unused_graphsy_slots"), // 0x34
	JGL_VSLOT(graphsy_window_rect), // 0x38
	JGL_VDROPPED(0x1003b7a0u, "unused_graphsy_slots"), // 0x3c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x40
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x44
	JGL_VSLOT(is_rgb565), // 0x48
	JGL_VDROPPED(0x1003c6b0u, "interface_vtables"), // 0x4c
	JGL_VDROPPED(0x1003b7b0u, "unused_graphsy_slots"), // 0x50
	JGL_VDROPPED(0x1003b9b0u, "unused_graphsy_slots"), // 0x54
	JGL_VSLOT(graphsy_set_mode), // 0x58
	JGL_VSLOT(graphsy_set_mode_refresh), // 0x5c
	JGL_VSLOT(graphsy_keep_mode), // 0x60
	JGL_VSLOT(graphsy_change_mode), // 0x64
	JGL_VSLOT(graphsy_modes), // 0x68
	JGL_VSLOT(graphsy_switch_mode), // 0x6c
	JGL_VSLOT(graphsy_restore_mode), // 0x70
	JGL_VSLOT(graphsy_new_font), // 0x74
	JGL_VSLOT(graphsy_new_palette), // 0x78
	JGL_VSLOT(graphsy_new_surface), // 0x7c
	JGL_VSLOT(graphsy_new_sprite), // 0x80
	JGL_VDROPPED(0x1003bde0u, "interface_vtables"), // 0x84
	JGL_VSLOT(graphsy_delete_object), // 0x88
	JGL_VSLOT(graphsy_delete_object), // 0x8c
	JGL_VSLOT(graphsy_delete_object), // 0x90
	JGL_VSLOT(graphsy_delete_object), // 0x94
	JGL_VSLOT(ignored_1), // 0x98
	JGL_VSLOT(sprite_scale_set), // 0x9c
	JGL_VSLOT(sprite_scale_get), // 0xa0
	JGL_VSLOT(graphsy_present), // 0xa4
	JGL_VSLOT(graphsy_width), // 0xa8
	JGL_VSLOT(graphsy_height), // 0xac
	JGL_VSLOT(graphsy_bits), // 0xb0
	JGL_VSLOT(is_rgb565), // 0xb4
	JGL_VSLOT(graphsy_fonts_begin), // 0xb8
	JGL_VSLOT(graphsy_fonts_end), // 0xbc
	JGL_VSLOT(graphsy_set_palette), // 0xc0
	JGL_VSLOT(graphsy_release_palette), // 0xc4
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
	JGL_VSLOT(unimplemented_4), // 0x104
	JGL_VDROPPED(0x1003be10u, "interface_vtables"), // 0x108
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x10c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x110
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x114
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x118
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x11c
	JGL_VDROPPED(0x1003d850u, "unused_graphsy_slots"), // 0x120
	JGL_VSLOT(graphsy_pump_frame), // 0x124
	JGL_VSLOT(graphsy_pump_message), // 0x128
	JGL_VSLOT(graphsy_pump_other), // 0x12c
	JGL_VSLOT(graphsy_pump_paint), // 0x130
	JGL_VSLOT(graphsy_pump_key), // 0x134
	JGL_VSLOT(graphsy_pump_char), // 0x138
	JGL_VSLOT(graphsy_pump_mouse), // 0x13c
	JGL_VDROPPED(0x1003d630u, "unused_graphsy_slots"), // 0x140
	JGL_VDROPPED(0x1003d680u, "unused_graphsy_slots"), // 0x144
	JGL_VSLOT(graphsy_discard_keys), // 0x148
	JGL_VSLOT(graphsy_discard_mouse), // 0x14c
	JGL_VSLOT(graphsy_pump_timers), // 0x150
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
	JGL_VSLOT(is_rgb565), // 0x20
	JGL_VSLOT(is_rgb565), // 0x24
	JGL_VDROPPED(0x1003bdd0u, "interface_vtables"), // 0x28
	JGL_VPURE(), // 0x2c
	JGL_VPURE(), // 0x30
	JGL_VPURE(), // 0x34
	JGL_VPURE(), // 0x38
	JGL_VPURE(), // 0x3c
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x40
	JGL_VDROPPED(0x1003be20u, "interface_vtables"), // 0x44
	JGL_VSLOT(is_rgb565), // 0x48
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
	JGL_VSLOT(ignored_1), // 0x98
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
	JGL_VSLOT(unimplemented_4), // 0x104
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
	JGL_VSLOT(ignored_1) // 0x154
);

// 0x100688ac (5 slots)
JGL_VTABLE_DEF(font_vtable,
	JGL_VSLOT(font_object_delete), // 0x0
	JGL_VSLOT(font_object_load), // 0x4
	JGL_VSLOT(font_object_create), // 0x8
	JGL_VSLOT(font_object_release), // 0xc
	JGL_VSLOT(font_object_text_width) // 0x10
);

// 0x100688c0 (1 slot)
JGL_VTABLE_DEF(font_object_vtable, JGL_VSLOT(font_object_delete_from_base));

// 0x100688c4 (5 slots)
JGL_VTABLE_DEF(font_base_vtable,
	JGL_VDROPPED(0x1003c6d0u, "interface_vtables"), // 0x0
	JGL_VSLOT(unimplemented_4), // 0x4
	JGL_VDROPPED(0x1003be00u, "interface_vtables"), // 0x8
	JGL_VDROPPED(0x1003c6b0u, "interface_vtables"), // 0xc
	JGL_VDROPPED(0x1003c6c0u, "interface_vtables") // 0x10
);

// 0x10068938 (9 slots)
JGL_VTABLE_DEF(palette_vtable,
	JGL_VSLOT(palette_object_delete), // 0x0
	JGL_VSLOT(palette_reset), // 0x4
	JGL_VSLOT(palette_invalidate), // 0x8
	JGL_VSLOT(palette_animate), // 0xc
	JGL_VSLOT(palette_get_entries), // 0x10
	JGL_VSLOT(palette_set_entries), // 0x14
	JGL_VSLOT(palette_rgb555_table), // 0x18
	JGL_VSLOT(palette_rgb565_table), // 0x1c
	JGL_VSLOT(palette_entry_rgb) // 0x20
);

} // namespace jgl::vtables
