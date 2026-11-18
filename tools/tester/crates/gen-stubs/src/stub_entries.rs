//! Game functions the engine's tests stub, by entry: long lists, apart from the tables' order.

use crate::why::Why::{self, *};

pub const ENGINE_WINDOW_PARTS: &[(i64, &str, Why)] = &[
    (0x006343d0, "engine_load_jgl", StartUp),
    (0x006069c0, "engine_ui_init", StartUp),
    (0x005fc140, "palette_manager_init", StartUp),
    (0x005fc000, "palette_make", Output),
    (0x005fc030, "palette_present", Output),
    (0x0062b920, "fonts_initialize", StartUp),
    (0x00620880, "timer_system_init", StartUp),
    (0x00620890, "timer_system_shutdown", StartUp),
    (0x0061f330, "engine_radio_sprites_shutdown", StartUp),
    (0x0061dcf0, "text_sprites_release", StartUp),
    (0x0062b970, "fonts_shutdown", StartUp),
    (0x00613990, "popup_defaults_release", StartUp),
    (0x00606a00, "engine_ui_shutdown", StartUp),
    (0x005fc160, "palette_manager_shutdown", StartUp),
    (0x00634390, "engine_release_jgl", StartUp),
    (0x00606b70, "window_cursor_update", Output),
    (0x00606780, "window_present_rectangle", Output),
    (0x00607030, "window_draw_frame", Output),
    (0x0060f4a0, "region_map_hover", Output),
    (0x0060f520, "region_map_hide_tip", Output),
    (0x0060af60, "control_reset", Output),
    (0x00604e80, "window_resize_base", Output),
    (0x0061ff50, "text_field_paint", Output),
    (0x0061f610, "text_field_make", Output),
    (0x00630780, "legacy_network_key_down", Unreached),
    (0x006307d0, "legacy_network_key_up", Unreached),
    (0x00630820, "legacy_network_key_other", Unreached),
];

// engine_surface_text.rs's.
pub const ADVISOR_TREE_TRADE: &[(i64, &str, Why)] = &[
    (0x0049dfc0, "advisor_click", Output),
    (0x0049e050, "advisor_mouse_move", Output),
    (0x0049e430, "advisors_hover_tabs", Output),
    (0x0049e0f0, "advisor_draw", Output),
    (0x0042b520, "advisor_say_key", Output),
    (0x005a8410, "tech_tree_draw_box", Output),
    (0x005a71a0, "tech_tree_sync_rows", Output),
    (0x005a72f0, "tech_tree_count_rows", Output),
    (0x005a91f0, "tech_tree_hit", Answer),
    // The static form's constructor: its one caller is its static's
    // initializer, which registers the destructor next (advisor_tree.cpp:1211).
    (0x005a9ef0, "tech_tree_construct", StartUp),
    (0x005aa0e0, "tech_tree_destruct", StartUp),
    (0x0047b490, "mp_message_send", Host),
    (0x005adb20, "trade_explain_received", Output),
    (0x005ae060, "trade_explain_spare", Output),
    (0x005ae460, "trade_explain_unused", Output),
    (0x005ae8a0, "trade_explain_city", Output),
    (0x005aeb80, "trade_explain_civ", Output),
    (0x005b0060, "trade_destruct", StartUp),
];

pub const ENGINE_SURFACE_TEXT: &[(i64, &str, Why)] = &[
    (0x005fe590, "surface_text_width_n", Answer),
    (0x005ff1f0, "surface_draw_text_in_rect", Output),
    (0x005ff610, "surface_draw_wrapped_text", Output),
    (0x005ff840, "surface_draw_text_fit", Output),
    (0x005ff8f0, "surface_draw_text_fit_in_rect", Output),
];
