// The interface's styles: the defaults that the windows, popups, lists,
// buttons, menus, list boxes, text fields and scroll bars take when they are
// made, which the start-up sets once its fonts are made (fonts_init), and
// game_start again before it shows the title; and the font table's lookup.
//
// A colour with bit 31 set is an RGB555 pixel value, as color_from_rgb makes
// them. The original asks jgl's IsRGB565 (slot 0xb4) before most of them,
// also where it does not use the answer, and picks RGB565's where it answers
// 1; it answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/window_defaults.h"
#include "civ3/ui/native/popup_defaults.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/window_state.h"

namespace {

CIV3_GLOBAL(ui_font_slots, fonts, civ3::gaddr<civ3::DrawingFont>[25]);
CIV3_GLOBAL_ELEMENT(default_tooltip_font, fonts, ui_font_slots, 3);
CIV3_GLOBAL_ELEMENT(file_field_font, fonts, ui_font_slots, 24);
CIV3_GLOBAL_INIT(menu_bar_defaults, menu_bar_defaults, uint32_t[7], {0xf7, 0xff, 7, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu});
CIV3_GLOBAL(menu_bar_colors, menu_bar_colors, uint32_t[2]);

CIV3_GLOBAL(popup_player_list, popup_player_list, uint32_t);

uint32_t rgb(uint32_t r, uint32_t g, uint32_t b) { return civ3::engine::color_from_rgb(r, g, b); }

civ3::DrawingFont font(uint32_t size, uint32_t style) {
	return civ3::engine::font_table_get(civ3::font_table(), static_cast<int32_t>(size), static_cast<int32_t>(style));
}

// The fonts' slots (globals::fonts) that the popups and lists take: the 16
// pixel ones that fonts_init makes, plain (24 and 22), bold (19 and 15),
// italic (20 and 16) and underlined (12).
civ3::gaddr<civ3::DrawingFont> slot(uint32_t k) { return ui_font_slots()[k].get(); }

constexpr uint32_t none = 0xffffffff;
constexpr uint32_t key = 0x80000000;  // the colour key's flag alone: black

} // namespace

// The font table's font of a size and a style (bits: 1 bold, 2 italic, 4
// underlined, of which jgl's font makes the LOGFONT's weight 700, italic and
// underline, 0x1003c2e1 to 0x1003c30e); its callers push a third argument,
// which it does not read.
civ3::DrawingFont civ3::ui::font_get(int32_t size, int32_t style) {
	return font(static_cast<uint32_t>(size), static_cast<uint32_t>(style));
}
void civ3::ui::ui_styles_init() {
	popup_player_list() = 0;
	popup_style() = 0;
	for (uint32_t k = 0; k < 4; ++k) popup_text_margins()[k] = 3;

	// The windows' frame and title.
	const WindowFrameDefaults frame = the_window_frame_defaults();
	const WindowResourceDefaults resources = the_window_resources();
	frame.background_color() = key;
	resources.title_color() = key;
	frame.title_colors()[0] = -1;
	frame.title_colors()[1] = 2;
	frame.title_colors()[2] = 1;
	frame.margin() = 0;
	frame.frame_light() = 0x80006f7b;
	resources.frame_dark() = 0x80002108;

	// The popups' and lists' fonts.
	civ3::ui::popup_set_default_fonts(civ3::DrawingFont(slot(24)), slot(19), slot(20), slot(12));
	civ3::ui::control_set_default_fonts(civ3::DrawingFont(slot(24)), slot(19), slot(20));
	civ3::ui::popup_set_heading_fonts(civ3::DrawingFont(slot(22)), slot(15), slot(16));
	popup_text_flags()[0] = 0xf;
	popup_text_flags()[1] = 4;
	popup_defaults().button_setting_5fc().value() = 0xd6;

	// The popups' button and text styles: (colour, shadow, dx, dy).
	civ3::ui::popup_set_button_style0(0, none, 1, 1);
	civ3::ui::popup_set_button_style1(0, none, 1, 1);
	civ3::ui::popup_set_button_style2(0, none, 1, 1);
	civ3::ui::popup_set_text_style0(key, none, 0, 1);
	civ3::ui::popup_set_text_style1(key, none, 0, 1);
	civ3::ui::popup_set_text_style2(key, none, 0, 1);

	// The list parts'.
	const ListPartImageDefaults image = list_image_defaults();
	const ListPartLiveDefaults live = list_live_defaults();
	image.background() = 0x80007fdb;
	civ3::ui::list_set_default_text_style(static_cast<int32_t>(key), static_cast<int32_t>(none), 0, 1, 0);
	live.frame_colors()[0] = 0x80006e31;
	live.unknown_b8() = 0;
	live.focus_color() = none;
	live.frame_colors()[1] = 0x80006e31;
	civ3::ui::popup_set_text_style3(0x8000001f, none, 1, 1);

	// More of the popups'.
	popup_defaults().unknown_1fdc()[2] = static_cast<int32_t>(key);
	popup_defaults().button_settings()[0] = static_cast<int32_t>(0x80006e31);
	popup_defaults().button_settings()[1] = static_cast<int32_t>(0x80006e31);
	popup_button_settings()[1] = static_cast<int32_t>(0x80003924);
	popup_button_settings()[0] = static_cast<int32_t>(key);

	// The menu bar's, which nothing reads.
	menu_bar_defaults()[0] = 0x80005ad6;
	menu_bar_colors()[0] = rgb(0x75, 0x4c, 0x24);
	menu_bar_colors()[1] = rgb(0, 0x31, 0x28);
	menu_bar_defaults()[5] = none;
	menu_bar_defaults()[1] = rgb(0, 0, 0);
	uint32_t light = rgb(0xfc, 0xfc, 0xfc);
	menu_bar_defaults()[2] = rgb(0x84, 0x84, 0x84);
	menu_bar_defaults()[6] = light;
	light = rgb(0xfc, 0xfc, 0xfc);
	menu_bar_defaults()[3] = rgb(0x84, 0x84, 0x84);
	menu_bar_defaults()[4] = light;

	// The windows' title height and borders.
	frame.title_height() = the_window_metrics().title_height().get();
	frame.bottom_border() = 3;
	frame.border() = 3;
	engine::window_system().tooltip_font().set(font(0xc, 0).ptr());

	// The controls' and buttons'.
	const ControlSettings settings = the_control_settings();
	const ControlSettingDefaults defaults = the_control_setting_defaults();
	settings.setting_608() = 2;
	settings.setting_600() = static_cast<int32_t>(rgb(0xd9, 0x8d, 0x8d));
	settings.setting_604() = static_cast<int32_t>(rgb(0xd9, 0x8d, 0x8d));
	const uint32_t red = civ3::engine::color_red_byte(static_cast<int32_t>(rgb(0, 0, 0))) & 0xff;
	civ3::ui::button_set_default_text_style(static_cast<int32_t>(red), static_cast<int32_t>(none), 1, 1);
	settings.setting_5fc() = static_cast<int32_t>(rgb(0xb4, 0xb4, 0xb4));
	defaults.setting_60c() = static_cast<int32_t>(rgb(0, 0, 0));
	civ3::ui::button_set_default_fonts(font(0xc, 0), nullptr, nullptr);
	defaults.setting_610() = static_cast<int32_t>(rgb(0xed, 0x1c, 0x24));
	region_tip_font().set(font(0xc, 0).ptr());

	// The context menus'.
	const ContextMenuColors menu = the_context_menu_colors();
	const ContextMenuSelectionColors selection = the_context_menu_selection_colors();
	menu.background() = static_cast<int32_t>(rgb(0xff, 0xf7, 0xde));
	selection.background() = static_cast<int32_t>(rgb(0xff, 0xbe, 0x6f));
	selection.text() = static_cast<int32_t>(rgb(0, 0, 0));
	menu.shadow() = static_cast<int32_t>(none);
	menu.chosen_text() = static_cast<int32_t>(rgb(0, 0, 0));
	menu.chosen_shadow() = static_cast<int32_t>(none);
	light = rgb(0xfc, 0xfc, 0xfc);
	menu.disabled_text() = static_cast<int32_t>(rgb(0x84, 0x84, 0x84));
	menu.disabled_shadow() = static_cast<int32_t>(light);
	const uint32_t edge = rgb(0xad, 0xae, 0x94);
	menu.frame_light() = static_cast<int32_t>(rgb(0xad, 0xae, 0x94));
	menu.frame_dark() = static_cast<int32_t>(edge);
	context_menu_border() = 1;
	context_menu_font().set(font(0xe, 0).ptr());

	// The list boxes'.
	const uint32_t pink = rgb(0xd9, 0x8d, 0x8d);
	const ListBoxLook list_look = the_list_box_look();
	const ListBoxSettings list_settings = the_list_box_settings();
	list_look.frame_light() = static_cast<int32_t>(rgb(0xd9, 0x8d, 0x8d));
	list_settings.frame_dark() = static_cast<int32_t>(pink);
	list_look.selected_fill() = rgb(0x75, 0x4c, 0x24);
	list_settings.selected_tint_percent() = 0;
	list_look.selected_text() = static_cast<int32_t>(rgb(0xed, 0x1c, 0x24));
	list_settings.hover_sound().set(civ3::source_literals::str_mouseoverleft.ptr());

	// The text fields'.
	const edit_field::EditFieldStyle field_style = edit_field::the_edit_field_style();
	const edit_field::EditFieldColors field_colors = edit_field::the_edit_field_colors();
	field_style.background() = static_cast<int32_t>(rgb(0xff, 0xf7, 0xde));
	field_style.selected_background() = static_cast<int32_t>(rgb(0xb5, 0xcf, 0xb5));
	field_style.selected_text() = static_cast<int32_t>(rgb(0, 0, 0));
	field_style.frame_width() = 1;
	field_colors.frame_dark() = static_cast<int32_t>(rgb(0xad, 0xae, 0x94));
	field_colors.frame_light() = static_cast<int32_t>(rgb(0xad, 0xae, 0x94));

	// The scroll bars'.
	const civ3::ScrollBarImageDefaults scroll = civ3::the_scroll_bar_image_defaults();
	scroll.border() = -1;
	scroll.settings()[0] = 0x37;
	scroll.initial_delay() = 0x37;
	scroll.repeat_delay() = 0x37;
	scroll.settings()[1] = 0;
	civ3::ui::scroll_bar_defaults_large();

	choice_grid_frame_color() = rgb(0x80, 0x80, 0);
	// The text fields' two again, the other way round.
	field_colors.frame_light() = static_cast<int32_t>(rgb(0xad, 0xae, 0x94));
	field_colors.frame_dark() = static_cast<int32_t>(rgb(0xad, 0xae, 0x94));
	return;
}
