//! The interface's styles: the defaults that the windows, popups, lists,
//! buttons, menus, list boxes, text fields and scroll bars take when they
//! are made, which the start-up sets once its fonts are made
//! (`fonts_init`), and game_start again before it shows the title; and the
//! font table's lookup.
//!
//! A colour with bit 31 set is an RGB555 pixel value, as color_from_rgb
//! makes them. The original asks `JGLSys::screen_mask` (slot 0xb4) before most of
//! them, also where it does not use the answer, and picks RGB565's where it
//! answers 1; it answers 0 (jgl's BufferFormat).

use civ3_base::literals::source::STR_MOUSEOVERLEFT;
use civ3_engine::drawing::FontRef;
use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::graphics::pixel_bytes::color_red_byte;

use crate::controls::button_input::{button_set_default_fonts, button_set_default_text_color};
use crate::controls::list_box::{control_set_default_fonts, list_set_default_text_style};
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::popup::popup_setters::{
	popup_set_button_style0, popup_set_button_style1, popup_set_button_style2,
	popup_set_default_fonts, popup_set_heading_fonts, popup_set_text_style0, popup_set_text_style1,
	popup_set_text_style2, popup_set_text_style3,
};
use crate::state::UiCx;

fn rgb(r: u32, g: u32, b: u32) -> u32 {
	color_from_rgb(r, g, b)
}

fn font(cx: &UiCx<'_>, size: u32, style: u32) -> Option<FontRef> {
	cx.ui.font_table.get(size as i32, style as i32)
}

/// The fonts' slots (the interface's `fonts`) that the popups and lists
/// take: the 16 pixel ones that fonts_init makes, plain (24 and 22), bold
/// (19 and 15), italic (20 and 16) and underlined (12).
fn slot(cx: &UiCx<'_>, k: usize) -> Option<FontRef> {
	cx.ui.fonts[k]
}

const NONE: u32 = 0xffffffff;
/// The colour key's flag alone: black.
const KEY: u32 = 0x80000000;

/// The font table's font of a size and a style (bits: 1 bold, 2 italic, 4
/// underlined, of which jgl's font makes the LOGFONT's weight 700, italic
/// and underline, 0x1003c2e1 to 0x1003c30e); its callers push a third
/// argument, which it does not read.
pub fn font_get(cx: &UiCx<'_>, size: i32, style: i32) -> Option<FontRef> {
	font(cx, size as u32, style as u32)
}

pub fn ui_styles_init(cx: &mut UiCx<'_>) {
	cx.ui.popup_player_list = 0;
	cx.ui.popup_window_style = 0;
	for k in 0..4 {
		cx.ui.popup_edge_padding[k] = 3;
	}

	// The windows' frame and title.
	let frame = &mut cx.ui.window_frame_settings;
	let resources = &mut cx.ui.window_resource_defaults;
	frame.background_color = KEY;
	resources.title_color = KEY;
	frame.title_colors[0] = -1;
	frame.title_colors[1] = 2;
	frame.title_colors[2] = 1;
	frame.margin = 0;
	frame.frame_light = 0x80006f7b;
	resources.frame_dark = 0x80002108;

	// The popups' and lists' fonts.
	let (a, b, c, d) = (slot(cx, 24), slot(cx, 19), slot(cx, 20), slot(cx, 12));
	popup_set_default_fonts(cx, a, b, c, d);
	control_set_default_fonts(cx, a, b, c);
	let (a, b, c) = (slot(cx, 22), slot(cx, 15), slot(cx, 16));
	popup_set_heading_fonts(cx, a, b, c);
	cx.ui.popup_margin_padding = 0xf;
	cx.ui.popup_object_padding = 4;
	cx.ui.popup_defaults.button_back_color.value = 0xd6;

	// The popups' button and text styles: (colour, shadow, dx, dy).
	popup_set_button_style0(cx, 0, NONE, 1, 1);
	popup_set_button_style1(cx, 0, NONE, 1, 1);
	popup_set_button_style2(cx, 0, NONE, 1, 1);
	popup_set_text_style0(cx, KEY, NONE, 0, 1);
	popup_set_text_style1(cx, KEY, NONE, 0, 1);
	popup_set_text_style2(cx, KEY, NONE, 0, 1);

	// The list parts'.
	cx.ui.list_part_image_defaults.background = 0x80007fdb;
	list_set_default_text_style(cx, KEY as i32, NONE as i32, 0, 1, 0);
	let live = &mut cx.ui.list_part_live_defaults;
	live.frame_colors[0] = 0x80006e31;
	live.frame_width = 0;
	live.focus_color = NONE as i32;
	live.frame_colors[1] = 0x80006e31;
	popup_set_text_style3(cx, 0x8000001f, NONE, 1, 1);

	// More of the popups'.
	let popup = &mut cx.ui.popup_defaults;
	popup.background_color = KEY as i32;
	popup.button_upper_bevel_color = 0x80006e31_u32 as i32;
	popup.button_lower_bevel_color = 0x80006e31_u32 as i32;
	cx.ui.popup_button_focus_box_color = 0x80003924_u32 as i32;
	cx.ui.popup_button_border_color = KEY as i32;

	// The menu bar's, which nothing reads.
	cx.ui.menu_bar_defaults[0] = 0x80005ad6;
	cx.ui.menu_bar_colors[0] = rgb(0x75, 0x4c, 0x24);
	cx.ui.menu_bar_colors[1] = rgb(0, 0x31, 0x28);
	cx.ui.menu_bar_defaults[5] = NONE;
	cx.ui.menu_bar_defaults[1] = rgb(0, 0, 0);
	let mut light = rgb(0xfc, 0xfc, 0xfc);
	cx.ui.menu_bar_defaults[2] = rgb(0x84, 0x84, 0x84);
	cx.ui.menu_bar_defaults[6] = light;
	light = rgb(0xfc, 0xfc, 0xfc);
	cx.ui.menu_bar_defaults[3] = rgb(0x84, 0x84, 0x84);
	cx.ui.menu_bar_defaults[4] = light;

	// The windows' title height and borders.
	let title_height = cx.ui.control_metrics.title_height;
	let frame = &mut cx.ui.window_frame_settings;
	frame.title_height = title_height;
	frame.bottom_border = 3;
	frame.border = 3;
	cx.ui.window_system.tooltip_font = font(cx, 0xc, 0);

	// The controls' and buttons'.
	let settings = &mut cx.ui.control_settings;
	settings.bevel_thickness = 2;
	settings.upper_bevel_color = rgb(0xd9, 0x8d, 0x8d) as i32;
	settings.lower_bevel_color = rgb(0xd9, 0x8d, 0x8d) as i32;
	let red = color_red_byte(rgb(0, 0, 0) as i32) & 0xff;
	button_set_default_text_color(cx, red as i32, NONE as i32, 1, 1);
	cx.ui.control_settings.back_color = rgb(0xb4, 0xb4, 0xb4) as i32;
	cx.ui.control_setting_defaults.border_color = rgb(0, 0, 0) as i32;
	let small = font(cx, 0xc, 0);
	button_set_default_fonts(cx, small, None, None);
	cx.ui.control_setting_defaults.focus_box_color = rgb(0xed, 0x1c, 0x24) as i32;
	cx.ui.spot_default_font = font(cx, 0xc, 0);

	// The context menus'.
	let menu = &mut cx.ui.menu_look;
	menu.background = rgb(0xff, 0xf7, 0xde) as i32;
	let selection = &mut cx.ui.menu_colors;
	selection.background = rgb(0xff, 0xbe, 0x6f) as i32;
	selection.text = rgb(0, 0, 0) as i32;
	let menu = &mut cx.ui.menu_look;
	menu.shadow = NONE as i32;
	menu.chosen_text = rgb(0, 0, 0) as i32;
	menu.chosen_shadow = NONE as i32;
	light = rgb(0xfc, 0xfc, 0xfc);
	menu.disabled_text = rgb(0x84, 0x84, 0x84) as i32;
	menu.disabled_shadow = light as i32;
	let edge = rgb(0xad, 0xae, 0x94);
	menu.frame_light = rgb(0xad, 0xae, 0x94) as i32;
	menu.frame_dark = edge as i32;
	cx.ui.menu_border = 1;
	cx.ui.font_14 = font(cx, 0xe, 0);

	// The list boxes'.
	let pink = rgb(0xd9, 0x8d, 0x8d);
	cx.ui.list_box_look.frame_light = rgb(0xd9, 0x8d, 0x8d) as i32;
	cx.ui.list_box_settings.frame_dark = pink as i32;
	cx.ui.list_box_look.selected_fill = rgb(0x75, 0x4c, 0x24);
	cx.ui.list_box_settings.selected_tint_percent = 0;
	cx.ui.list_box_look.selected_text = rgb(0xed, 0x1c, 0x24) as i32;
	cx.ui.list_box_settings.hover_sound = Some(STR_MOUSEOVERLEFT);

	// The text fields'.
	let field_style = &mut cx.ui.ui_colors_a;
	field_style.background = rgb(0xff, 0xf7, 0xde) as i32;
	field_style.selected_background = rgb(0xb5, 0xcf, 0xb5) as i32;
	field_style.selected_text = rgb(0, 0, 0) as i32;
	field_style.frame_width = 1;
	let field_colors = &mut cx.ui.ui_colors_b;
	field_colors.frame_dark = rgb(0xad, 0xae, 0x94) as i32;
	field_colors.frame_light = rgb(0xad, 0xae, 0x94) as i32;

	// The scroll bars'.
	let scroll = &mut cx.ui.scroll_bar_image_defaults;
	scroll.border = -1;
	scroll.settings[0] = 0x37;
	scroll.initial_delay = 0x37;
	scroll.repeat_delay = 0x37;
	scroll.settings[1] = 0;
	scroll_bar_defaults_large(cx);

	cx.ui.choice_grid_frame_color = rgb(0x80, 0x80, 0);
	// The text fields' two again, the other way round.
	let field_colors = &mut cx.ui.ui_colors_b;
	field_colors.frame_light = rgb(0xad, 0xae, 0x94) as i32;
	field_colors.frame_dark = rgb(0xad, 0xae, 0x94) as i32;
}
