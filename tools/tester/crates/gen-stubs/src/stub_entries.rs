//! Game functions the engine's tests stub, by entry: long lists, apart from the tables' order.

pub const ENGINE_WINDOW_PARTS: &[(i64, &str)] = &[
    (0x006343d0, "engine_load_jgl"),
    (0x006069c0, "engine_ui_init"),
    (0x005fc140, "palette_manager_init"),
    (0x005fc000, "palette_make"),
    (0x005fc030, "palette_present"),
    (0x0062b920, "fonts_initialize"),
    (0x00620880, "timer_system_init"),
    (0x00620890, "timer_system_shutdown"),
    (0x0061f330, "engine_radio_sprites_shutdown"),
    (0x0061dcf0, "text_sprites_release"),
    (0x0062b970, "fonts_shutdown"),
    (0x00613990, "popup_defaults_release"),
    (0x00606a00, "engine_ui_shutdown"),
    (0x005fc160, "palette_manager_shutdown"),
    (0x0060f640, "string_pool_clear"),
    (0x00634390, "engine_release_jgl"),
    (0x00606b70, "window_cursor_update"),
    (0x00606780, "window_present_rectangle"),
    (0x00607030, "window_draw_frame"),
    (0x0060f4a0, "region_map_hover"),
    (0x0060f520, "region_map_hide_tip"),
    (0x0060af60, "control_reset"),
    (0x00604e80, "window_resize_base"),
    (0x0061ff50, "text_field_paint"),
    (0x0061f610, "text_field_make"),
    (0x00630780, "legacy_network_key_down"),
    (0x006307d0, "legacy_network_key_up"),
    (0x00630820, "legacy_network_key_other"),
];

// ui.engine_surface_text.STUB_ENTRIES.
pub const ENGINE_SURFACE_TEXT: &[(i64, &str)] = &[
    (0x005fe590, "surface_text_width_n"),
    (0x005ff1f0, "surface_draw_text_in_rect"),
    (0x005ff610, "surface_draw_wrapped_text"),
    (0x005ff840, "surface_draw_text_fit"),
    (0x005ff8f0, "surface_draw_text_fit_in_rect"),
];
