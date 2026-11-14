// The interface's styles: the defaults that the windows, popups, lists,
// buttons, menus, list boxes, text fields and scroll bars take when they are
// made, which the start-up sets once its fonts are made (fonts_init), and
// game_start again before it shows the title; and the font table's lookup.
//
// Many colours depend on the screen's pixel format, which jgl's slot 0xb4
// gives (1 for RGB565, else RGB555): a colour with bit 31 set is a pixel
// value of that format, as color_from_rgb makes them. The original asks jgl
// again before most of them, also where it does not use the answer, and so
// does this.
#include "civ3/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/window_defaults.h"

CIV3_RECOMPILED(color_from_rgb);
CIV3_HAND_WRITTEN(color_red_byte);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(font_table_get);
CIV3_HAND_WRITTEN(popup_set_default_fonts);
CIV3_HAND_WRITTEN(popup_set_heading_fonts);
CIV3_HAND_WRITTEN(popup_set_text_style0);
CIV3_HAND_WRITTEN(popup_set_text_style1);
CIV3_HAND_WRITTEN(popup_set_text_style2);
CIV3_HAND_WRITTEN(popup_set_text_style3);
CIV3_HAND_WRITTEN(popup_set_button_style0);
CIV3_HAND_WRITTEN(popup_set_button_style1);
CIV3_HAND_WRITTEN(popup_set_button_style2);
CIV3_HAND_WRITTEN(button_set_default_text_style);
CIV3_HAND_WRITTEN(button_set_default_fonts);
CIV3_HAND_WRITTEN(control_set_default_fonts);
CIV3_HAND_WRITTEN(list_set_default_text_style);

namespace {

namespace globals = civ3::globals;

void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// jgl's pixel format, asked: whether it is RGB565.
bool rgb565(rc::Cpu& c) { return civ3::call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; }

// A pixel value of either format, as the original picks it: `if565` where
// jgl answers RGB565, else `if555`.
uint32_t pick(rc::Cpu& c, uint32_t if565, uint32_t if555) { return rgb565(c) ? if565 : if555; }

uint32_t rgb(rc::Cpu& c, uint32_t r, uint32_t g, uint32_t b) { return civ3::call(c, civ3_color_from_rgb, {r, g, b}); }

uint32_t font(rc::Cpu& c, uint32_t size, uint32_t style) {
	return civ3::call_method(c, civ3_font_table_get, globals::font_table, {size, style});
}

// The fonts' slots (globals::fonts) that the popups and lists take: the 16
// pixel ones that fonts_init makes, plain (24 and 22), bold (19 and 15),
// italic (20 and 16) and underlined (12).
uint32_t slot(const rc::Cpu& c, uint32_t k) { return rc::rd32(c.mem, globals::fonts + 4 * k); }

constexpr uint32_t none = 0xffffffff;
constexpr uint32_t key = 0x80000000;  // the colour key's flag alone: black

// Offsets of the defaults' words that their readers name: the popups'
// (popup_construct, by popup_defaults' offset), the controls', the context
// menus' look (context_menu_input.cpp's `look`), the list boxes', the text
// fields' and the scroll bars' (scroll_bar_input.cpp's set_defaults).
namespace popup {
constexpr uint32_t unknown_1fdc_2 = 0x08, button_setting_5fc = 0x7c, button_settings_0 = 0x80, button_settings_1 = 0x84;
}
namespace control {
constexpr uint32_t setting_5fc = 0x0, setting_600 = 0x4, setting_604 = 0x8, setting_608 = 0xc;
constexpr uint32_t setting_60c = 0x0, setting_610 = 0x4;  // control_setting_defaults'
}
namespace look {
constexpr uint32_t background = 0x00, chosen_text = 0x04, disabled_text = 0x08, shadow = 0x0c, chosen_shadow = 0x10,
                   disabled_shadow = 0x14, light = 0x18, dark = 0x1c;
}
namespace scroll {
constexpr uint32_t border = 0xc, initial_delay = 0x14, repeat_delay = 0x18, fill = 0x1c, frames = 0x20;
}

} // namespace

// The font table's font of a size and a style (bits: 1 bold, 2 italic, 4
// underlined, of which jgl's font makes the LOGFONT's weight 700, italic and
// underline, 0x1003c2e1 to 0x1003c30e); its callers push a third argument,
// which it does not read.
CIV3_CDECL(font_get) { return civ3::call_method(c, civ3_font_table_get, globals::font_table, {A(0), A(1)}); }

CIV3_CDECL(ui_styles_init) {
	wr32(c, globals::popup_player_list, 0);
	wr32(c, globals::popup_style, 0);
	for (uint32_t k = 0; k < 4; ++k) wr32(c, globals::popup_text_margins + 4 * k, 3);

	// The windows' frame and title.
	const civ3::WindowFrameDefaults frame(c, globals::window_frame_settings);
	const civ3::WindowResourceDefaults resources(c, globals::window_resource_defaults);
	rgb565(c);
	frame.background_color() = key;
	rgb565(c);
	resources.title_color() = key;
	frame.title_colors()[0] = -1;
	frame.title_colors()[1] = 2;
	frame.title_colors()[2] = 1;
	frame.margin() = 0;
	const bool dark565 = rgb565(c);
	frame.frame_light() = pick(c, 0x8000defb, 0x80006f7b);
	resources.frame_dark() = dark565 ? 0x80004208 : 0x80002108;

	// The popups' and lists' fonts.
	civ3::call(c, civ3_popup_set_default_fonts, {slot(c, 24), slot(c, 19), slot(c, 20), slot(c, 12)});
	civ3::call(c, civ3_control_set_default_fonts, {slot(c, 24), slot(c, 19), slot(c, 20)});
	civ3::call(c, civ3_popup_set_heading_fonts, {slot(c, 22), slot(c, 15), slot(c, 16)});
	wr32(c, globals::popup_text_flags, 0xf);
	wr32(c, globals::popup_text_flags + 4, 4);
	rc::wr8(c.mem, globals::popup_defaults + popup::button_setting_5fc, pick(c, 0xb6, 0xd6));

	// The popups' button and text styles: (colour, shadow, dx, dy).
	rgb565(c);
	rgb565(c);
	civ3::call(c, civ3_popup_set_button_style0, {0, none, 1, 1});
	rgb565(c);
	rgb565(c);
	civ3::call(c, civ3_popup_set_button_style1, {0, none, 1, 1});
	rgb565(c);
	rgb565(c);
	civ3::call(c, civ3_popup_set_button_style2, {0, none, 1, 1});
	rgb565(c);
	civ3::call(c, civ3_popup_set_text_style0, {key, none, 0, 1});
	rgb565(c);
	civ3::call(c, civ3_popup_set_text_style1, {key, none, 0, 1});
	rgb565(c);
	civ3::call(c, civ3_popup_set_text_style2, {key, none, 0, 1});

	// The list parts'.
	const civ3::ListPartImageDefaults image(c, globals::list_part_image_defaults);
	const civ3::ListPartLiveDefaults live(c, globals::list_part_live_defaults);
	image.unknown_70() = pick(c, 0x8000ffbb, 0x80007fdb);
	rgb565(c);
	civ3::call(c, civ3_list_set_default_text_style, {key, none, 0, 1, 0});
	live.unknown_b0() = pick(c, 0x8000dc71, 0x80006e31);
	const bool live565 = rgb565(c);
	live.unknown_b8() = 0;
	live.unknown_bc() = none;
	live.unknown_b4() = live565 ? 0x8000dc71 : 0x80006e31;
	rgb565(c);
	civ3::call(c, civ3_popup_set_text_style3, {0x8000001f, none, 1, 1});

	// More of the popups'.
	rgb565(c);
	wr32(c, globals::popup_defaults + popup::unknown_1fdc_2, key);
	wr32(c, globals::popup_defaults + popup::button_settings_0, pick(c, 0x8000dc71, 0x80006e31));
	wr32(c, globals::popup_defaults + popup::button_settings_1, pick(c, 0x8000dc71, 0x80006e31));
	wr32(c, globals::popup_button_settings + 4, pick(c, 0x80007264, 0x80003924));
	rgb565(c);
	wr32(c, globals::popup_button_settings, key);

	// The menu bar's, which nothing reads.
	const uint32_t bar = globals::menu_bar_defaults;
	wr32(c, bar, pick(c, 0x8000b5b6, 0x80005ad6));
	wr32(c, globals::menu_bar_colors, rgb(c, 0x75, 0x4c, 0x24));
	wr32(c, globals::menu_bar_colors + 4, rgb(c, 0, 0x31, 0x28));
	wr32(c, bar + 0x14, none);
	wr32(c, bar + 4, rgb(c, 0, 0, 0));
	uint32_t light = rgb(c, 0xfc, 0xfc, 0xfc);
	wr32(c, bar + 8, rgb(c, 0x84, 0x84, 0x84));
	wr32(c, bar + 0x18, light);
	light = rgb(c, 0xfc, 0xfc, 0xfc);
	wr32(c, bar + 0xc, rgb(c, 0x84, 0x84, 0x84));
	wr32(c, bar + 0x10, light);

	// The windows' title height and borders.
	frame.title_height() = static_cast<int32_t>(rc::rd32(c.mem, globals::control_metrics + 0xc));
	frame.bottom_border() = 3;
	frame.border() = 3;
	wr32(c, globals::ui_defaults, font(c, 0xc, 0));

	// The controls' and buttons'.
	wr32(c, globals::control_settings + control::setting_608, 2);
	wr32(c, globals::control_settings + control::setting_600, rgb(c, 0xd9, 0x8d, 0x8d));
	wr32(c, globals::control_settings + control::setting_604, rgb(c, 0xd9, 0x8d, 0x8d));
	const uint32_t red = civ3::call(c, civ3_color_red_byte, {rgb(c, 0, 0, 0)}) & 0xff;
	civ3::call(c, civ3_button_set_default_text_style, {red, none, 1, 1});
	wr32(c, globals::control_settings + control::setting_5fc, rgb(c, 0xb4, 0xb4, 0xb4));
	wr32(c, globals::control_setting_defaults + control::setting_60c, rgb(c, 0, 0, 0));
	civ3::call(c, civ3_button_set_default_fonts, {font(c, 0xc, 0), 0, 0});
	wr32(c, globals::control_setting_defaults + control::setting_610, rgb(c, 0xed, 0x1c, 0x24));
	wr32(c, globals::region_tip_font, font(c, 0xc, 0));

	// The context menus'.
	wr32(c, globals::menu_look + look::background, rgb(c, 0xff, 0xf7, 0xde));
	wr32(c, globals::menu_colors, rgb(c, 0xff, 0xbe, 0x6f));
	wr32(c, globals::menu_colors + 4, rgb(c, 0, 0, 0));
	wr32(c, globals::menu_look + look::shadow, none);
	wr32(c, globals::menu_look + look::chosen_text, rgb(c, 0, 0, 0));
	wr32(c, globals::menu_look + look::chosen_shadow, none);
	light = rgb(c, 0xfc, 0xfc, 0xfc);
	wr32(c, globals::menu_look + look::disabled_text, rgb(c, 0x84, 0x84, 0x84));
	wr32(c, globals::menu_look + look::disabled_shadow, light);
	const uint32_t edge = rgb(c, 0xad, 0xae, 0x94);
	wr32(c, globals::menu_look + look::light, rgb(c, 0xad, 0xae, 0x94));
	wr32(c, globals::menu_look + look::dark, edge);
	wr32(c, globals::menu_border, 1);
	wr32(c, globals::font_14, font(c, 0xe, 0));

	// The list boxes'.
	const uint32_t pink = rgb(c, 0xd9, 0x8d, 0x8d);
	wr32(c, globals::list_box_look, rgb(c, 0xd9, 0x8d, 0x8d));
	wr32(c, globals::list_box_settings, pink);
	wr32(c, globals::list_box_look + 0xc, rgb(c, 0x75, 0x4c, 0x24));
	wr32(c, globals::list_box_settings + 4, 0);
	wr32(c, globals::list_box_look + 8, rgb(c, 0xed, 0x1c, 0x24));
	wr32(c, globals::list_box_settings + 8, globals::str_mouseoverleft);

	// The text fields'.
	wr32(c, globals::ui_colors_a, rgb(c, 0xff, 0xf7, 0xde));
	wr32(c, globals::ui_colors_a + 0x18, rgb(c, 0xb5, 0xcf, 0xb5));
	wr32(c, globals::ui_colors_a + 0x1c, rgb(c, 0, 0, 0));
	wr32(c, globals::ui_colors_a + 4, 1);
	wr32(c, globals::ui_colors_b + 4, rgb(c, 0xad, 0xae, 0x94));
	wr32(c, globals::ui_colors_b, rgb(c, 0xad, 0xae, 0x94));

	// The scroll bars'.
	const uint32_t s = globals::scroll_bar_image_defaults;
	wr32(c, s + scroll::border, none);
	wr32(c, s + scroll::fill, 0x37);
	wr32(c, s + scroll::initial_delay, 0x37);
	wr32(c, s + scroll::repeat_delay, 0x37);
	wr32(c, s + scroll::frames, 0);
	civ3::call(c, civ3_scroll_bar_defaults_large);

	wr32(c, globals::choice_grid_frame_color, rgb(c, 0x80, 0x80, 0));
	// The text fields' two again, the other way round.
	wr32(c, globals::ui_colors_b, rgb(c, 0xad, 0xae, 0x94));
	wr32(c, globals::ui_colors_b + 4, rgb(c, 0xad, 0xae, 0x94));
	return c.eax;
}
