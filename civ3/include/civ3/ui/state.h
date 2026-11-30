// The interface's shared state: the globals that several files of the interface, and the
// game and engine code that drives it, read and write.
#pragma once

#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/frame.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/state.h"
#include "civ3/engine/timer.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/state.h"
#include "civ3/guest/global.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_domestic.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_trade.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_waiting.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"
#include "civ3/ui/window_defaults.h"
#include "civ3/ui/wonder_splash.h"
#include "civ3/ui/tutorial_popup.h"
#include "civ3/ui/preferences_screen.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/scenario_list.h"

namespace civ3 {

// One object, zero-filled before the game starts and never constructed as a
// whole (the start-up constructs its members where the original does);
// each member is named after its original symbol and registered under its
// address.
struct InterfaceState {
	CampaignScreen campaign_screen;
	NameList conquests_scenario_list;
	SurfaceFrame control_styles[3];
	Credits credits;
	Sprite file_browser_file_icon;
	Sprite file_browser_folder_icon;
	Sprite file_browser_up_icon;
	DrawingFont* fonts[25];
	HallOfFame hall_of_fame;
	HistoryBook history_book;
	MenuUnitItems menu_unit_items;
	Sprite scenario_background;
	Sprite scenario_icon_bic;
	Sprite scenario_icon_bix;
	Sprite scenario_icon_file;
	Sprite scenario_pane_bottom;
	Sprite scenario_pane_bottom_left;
	Sprite scenario_pane_bottom_right;
	Sprite scenario_pane_left;
	Sprite scenario_pane_right;
	Sprite scenario_pane_top;
	Sprite scenario_pane_top_left;
	Sprite scenario_pane_top_right;
	GamePopup unused_game_popup_a;
	GamePopup unused_game_popup_b;
	ui::DomesticAdvisor domestic_advisor;
	ui::EspionageState espionage_screen;
	NoticePopup notice_popup;
	GamePopup popup_form;
	uint32_t popup_player_list;
	Popup* mp_popup;
	Popup* popup_running;
	AudioPreferences preferences_screen;
	ui::RightClickMenu right_click_menu;
	Surface scenario_pane_middle;
	int32_t spaceship_colors[2][3];
	ui::Spaceship spaceship_screen;
	ui::TechTree tech_tree;
	ui::TileInfo tile_info;
	ui::WondersScreen wonders_screen;
	ui::CultureAdvisor culture_advisor;
	ui::ForeignAdvisor foreign_advisor;
	ui::MilitaryAdvisor military_advisor;
	int32_t button_text_colors[3];
	int32_t button_shadow_colors[3];
	int32_t button_shadow_dx[3];
	int32_t button_shadow_dy[3];
	DrawingFont* button_fonts[3];
	ui::GameMenu game_menu;
	int32_t popup_choices_top;
	int32_t popup_choices_left;
	uint32_t popup_style;
	uint8_t popup_choices_hidden[0x118];
	ButtonArt popup_button_art;
	int32_t popup_text_margins[4];
	uint32_t popup_text_flags[2];
	Surface* popup_13dc[3];
	int32_t popup_button_settings[2];
	Window* popup_parent;
	Sprite* popup_button_images[2][3];
	TradeAdvisor trade_advisor;
	AdvisorWords advisor_words;
	AdvisorsForm advisors;
	AerialView aerial_view;
	Sprite* check_box_images[3];
	uint32_t choice_grid_frame_color;
	CityForm city_form;
	uint8_t city_form_shift_held;
	uint8_t city_form_kept_log;
	uint8_t city_form_kept_zoom;
	uint8_t city_form_kept_domestic_advisor;
	uint8_t city_form_kept_military_advisor;
	LuxuryList luxury_list;
	Civilopedia civilopedia;
	Sprite civilopedia_covers[8];
	ContextMenuColors menu_look;
	ContextMenuSelectionColors menu_colors;
	ContextMenuMarkedColors menu_item_colors;
	int32_t menu_border;
	int32_t menu_margin;
	DrawingFont* font_14;
	ContextMenuDrawHooks menu_hooks;
	DiplomacyForm diplomacy_form;
	EraSplash era_splash;
	FileBrowserSettings file_browser_settings;
	FileWindow* file_window_open;
	int32_t main_menu_choice;
	uint8_t main_menu_shown;
	FixedString<0x100> version_line;
	Sprite title_background_sprite;
	Sprite ok_button_sprites[3];
	Sprite close_button_sprites[3];
	Sprite check_box_sprites[3];
	Sprite round_button_sprites[9];
	Sprite advisor_close_sprites[3];
	DrawingFontTable font_table;
	SurfaceFrame popup_frame;
	GamespyConnecting gamespy_connecting;
	GamespyStaging gamespy_staging;
	Sprite* unit_icons;
	ImprovementArt* improvement_art;
	ListBox* list_box_drawing;
	int32_t list_box_shown_row;
	ListBoxLook list_box_look;
	ListBoxSettings list_box_settings;
	uint32_t list_box_notice;
	ListPartImageDefaults list_part_image_defaults;
	ListPartLiveDefaults list_part_live_defaults;
	Sprite menu_scroll_arrows[2];
	uint8_t keys_off;
	int32_t zoom_city;
	Sprite cursor_sprites[23];
	int32_t cursor_hot_x[23];
	int32_t cursor_hot_y[23];
	MainScreen main_screen;
	MpFilters mp_filters;
	MpJoining mp_connecting;
	uint32_t gamespy_peer;
	uint8_t mp_hotseat_chosen;
	uint8_t mp_email_chosen;
	MpLobby mp_lobby;
	MpWaiting mp_wait_dialog;
	int32_t player_setup_leader_era;
	int32_t player_setup_leader_mood;
	// script_set_path (0x00613760) accepts fewer than 0x50 characters.
	FixedString<0x50> script_path;
	DrawingFont* popup_button_fonts[3];
	DrawingFont* popup_fonts[4];
	uint32_t popup_depth_reset;
	uint32_t popup_owner_size[2];
	PopupOwner popup_owner;
	int8_t* popup_cancel_label;
	int8_t* popup_ok_label;
	PopupDefaults popup_defaults;
	DrawingFont* region_tip_font;
	ReplayScreen replay_screen;
	CitizenArt citizen_art;
	ScrollBarImageDefaults scroll_bar_image_defaults;
	uint32_t scroll_bar_keyed;
	ScrollBarLiveDefaults scroll_bar_live_defaults;
	Sprite scroll_arrow_sprites[12];
	Sprite small_scroll_arrow_sprites[12];
	Sprite scroll_thumb_sprite;
	Sprite small_scroll_thumb_sprite;
	Sprite scroll_track_sprite;
	Sprite small_scroll_track_sprite;
	uint8_t victory_status_scrolls;
	WindowMetrics control_metrics;
	ControlSettings control_settings;
	ControlSettingDefaults control_setting_defaults;
	WonderSplash wonder_movie;
	int32_t aerial_view_lots[0xa5c / 4];
	int32_t aerial_view_lot_layers[13 * 17];
	int32_t aerial_view_corner_x[14 * 18];
	int32_t aerial_view_corner_y[14 * 18];
	int32_t aerial_view_art_shapes[0x13c / 4];
	Surface popup_background_surface;
	Sprite foreign_deals_sprite;
	Sprite exit_box_sprite;
	Sprite harbour_icon;
	Sprite airport_icon;
	Sprite barracks_icon;
	Sprite unit_oval_sprite;
	Sprite unit_oval_zoomed_out_sprite;
	Sprite domestic_gold_icon;
	Sprite slider_track_sprite;
	Sprite list_bar_sprite;
	Sprite worked_elsewhere_sprite;
	Sprite foreign_trade_tab_sprite;
	Sprite foreign_tab_sprite;
	Sprite advisor_button_sprites[3];
	Sprite destroyed_city_sprites[3];
	Sprite exit_x_sprites[3];
	Sprite city_icon_sprites[3];
	Sprite plane_sprites[6];
	Sprite small_plane_sprites[6];
	Sprite movement_led_sprites[3];
	// The initializer at 0x005495a0 covers all three buttons and the adjacent alpha sprite.
	Sprite title_button_sprites[4];
	// The initializer at 0x00549730 covers cities followed by their walls.
	Sprite city_sprites[80];
	Sprite leader_pictures[384];
	edit_field::EditFieldStyle ui_colors_a;
	edit_field::EditFieldColors ui_colors_b;
	// The engine's frame sprites for a new window, kept here because its initial
	// value points at the popup borders, which are the interface's.
	Sprite* window_frame_initial[11];
	Sprite popup_border_bottom;
	Sprite popup_border_bottom_left;
	Sprite popup_border_bottom_right;
	Sprite popup_border_left;
	Sprite popup_border_right;
	Sprite popup_border_top;
	Sprite popup_border_top_left;
	Sprite popup_border_top_right;
	Surface popup_border_centre_surface;
	Surface progress_frame_background;
	Surface control_style_backgrounds[3];
	Sprite progress_border_bottom;
	Sprite progress_border_bottom_left;
	Sprite progress_border_bottom_right;
	Sprite progress_border_top;
	Sprite progress_border_left;
	Sprite progress_border_right;
	Sprite progress_border_top_left;
	Sprite progress_border_top_right;
	Sprite control_border_bottoms[3];
	Sprite control_border_bottom_lefts[3];
	Sprite control_border_bottom_rights[3];
	Sprite control_border_lefts[3];
	Sprite control_border_rights[3];
	Sprite control_border_tops[3];
	Sprite control_border_top_lefts[3];
	Sprite control_border_top_rights[3];
	GamePopup stealth_target_popup;
	GamePopup telepad_popup;
	GamePopup popup;
	Demographics demographics;
	Governor governor;
	VictoryStatus victory_status;
	PalaceView palace_view;
		TutorialScreen tutorial_screen;
	MpSession mp_session;
	// The three lists (scenario_lists_fill's), for what reads them by name.
	NameList scenario_list_biq;
	NameList scenario_list_bix;
	NameList scenario_list_bic;
};
inline detail::Unconstructed<InterfaceState> interface_state_storage;
inline InterfaceState& interface_state = interface_state_storage.value;

} // namespace civ3

namespace civ3::art_assets {

CIV3_SHARED(popup_background_surface, interface_state, popup_background_surface, Surface);
CIV3_SHARED(foreign_deals_sprite, interface_state, foreign_deals_sprite, Sprite);
CIV3_SHARED(exit_box_sprite, interface_state, exit_box_sprite, Sprite);
CIV3_SHARED(harbour_icon, interface_state, harbour_icon, Sprite);
CIV3_SHARED(airport_icon, interface_state, airport_icon, Sprite);
CIV3_SHARED(barracks_icon, interface_state, barracks_icon, Sprite);
CIV3_SHARED(unit_oval_sprite, interface_state, unit_oval_sprite, Sprite);
CIV3_SHARED(unit_oval_zoomed_out_sprite, interface_state, unit_oval_zoomed_out_sprite, Sprite);
CIV3_SHARED(domestic_gold_icon, interface_state, domestic_gold_icon, Sprite);
CIV3_SHARED(slider_track_sprite, interface_state, slider_track_sprite, Sprite);
CIV3_SHARED(list_bar_sprite, interface_state, list_bar_sprite, Sprite);
CIV3_SHARED(worked_elsewhere_sprite, interface_state, worked_elsewhere_sprite, Sprite);
CIV3_SHARED(foreign_trade_tab_sprite, interface_state, foreign_trade_tab_sprite, Sprite);
CIV3_SHARED(foreign_tab_sprite, interface_state, foreign_tab_sprite, Sprite);
CIV3_SHARED(advisor_button_sprites, interface_state, advisor_button_sprites, Sprite[3]);
CIV3_SHARED(destroyed_city_sprites, interface_state, destroyed_city_sprites, Sprite[3]);
CIV3_SHARED(exit_x_sprites, interface_state, exit_x_sprites, Sprite[3]);
CIV3_SHARED(city_icon_sprites, interface_state, city_icon_sprites, Sprite[3]);
CIV3_GLOBAL_PART(embassy_picture, embassy_picture, Sprite, &city_icon_sprites()[2]);
CIV3_SHARED(plane_sprites, interface_state, plane_sprites, Sprite[6]);
CIV3_SHARED(small_plane_sprites, interface_state, small_plane_sprites, Sprite[6]);
CIV3_SHARED(movement_led_sprites, interface_state, movement_led_sprites, Sprite[3]);
CIV3_SHARED(title_button_sprites, interface_state, title_button_sprites, Sprite[4]);
CIV3_GLOBAL_PART(title_alpha_sprite, title_alpha_sprite, Sprite, &title_button_sprites()[3]);
CIV3_SHARED(city_sprites, interface_state, city_sprites, Sprite[80]);
CIV3_GLOBAL_PART(city_wall_sprites, city_wall_sprites, Sprite[20], &city_sprites()[60]);
CIV3_SHARED(leader_pictures, interface_state, leader_pictures, Sprite[384]);
CIV3_SHARED(popup_border_bottom, interface_state, popup_border_bottom, Sprite);
CIV3_SHARED(popup_border_bottom_left, interface_state, popup_border_bottom_left, Sprite);
CIV3_SHARED(popup_border_bottom_right, interface_state, popup_border_bottom_right, Sprite);
CIV3_SHARED(popup_border_left, interface_state, popup_border_left, Sprite);
CIV3_SHARED(popup_border_right, interface_state, popup_border_right, Sprite);
CIV3_SHARED(popup_border_top, interface_state, popup_border_top, Sprite);
CIV3_SHARED(popup_border_top_left, interface_state, popup_border_top_left, Sprite);
CIV3_SHARED(popup_border_top_right, interface_state, popup_border_top_right, Sprite);
CIV3_SHARED(popup_border_centre_surface, interface_state, popup_border_centre_surface, Surface);
CIV3_SHARED(progress_frame_background, interface_state, progress_frame_background, Surface);
CIV3_SHARED(control_style_backgrounds, interface_state, control_style_backgrounds, Surface[3]);
CIV3_SHARED(progress_border_bottom, interface_state, progress_border_bottom, Sprite);
CIV3_SHARED(progress_border_bottom_left, interface_state, progress_border_bottom_left, Sprite);
CIV3_SHARED(progress_border_bottom_right, interface_state, progress_border_bottom_right, Sprite);
CIV3_SHARED(progress_border_top, interface_state, progress_border_top, Sprite);
CIV3_SHARED(progress_border_left, interface_state, progress_border_left, Sprite);
CIV3_SHARED(progress_border_right, interface_state, progress_border_right, Sprite);
CIV3_SHARED(progress_border_top_left, interface_state, progress_border_top_left, Sprite);
CIV3_SHARED(progress_border_top_right, interface_state, progress_border_top_right, Sprite);
CIV3_SHARED(control_border_bottoms, interface_state, control_border_bottoms, Sprite[3]);
CIV3_SHARED(control_border_bottom_lefts, interface_state, control_border_bottom_lefts, Sprite[3]);
CIV3_SHARED(control_border_bottom_rights, interface_state, control_border_bottom_rights, Sprite[3]);
CIV3_SHARED(control_border_lefts, interface_state, control_border_lefts, Sprite[3]);
CIV3_SHARED(control_border_rights, interface_state, control_border_rights, Sprite[3]);
CIV3_SHARED(control_border_tops, interface_state, control_border_tops, Sprite[3]);
CIV3_SHARED(control_border_top_lefts, interface_state, control_border_top_lefts, Sprite[3]);
CIV3_SHARED(control_border_top_rights, interface_state, control_border_top_rights, Sprite[3]);

} // namespace civ3::art_assets

namespace civ3::edit_field {

CIV3_SHARED_INIT(the_edit_field_style, interface_state, ui_colors_a, EditFieldStyle, {255, 1, 4, -1, 1, 1, -1, -1});
CIV3_SHARED(the_edit_field_colors, interface_state, ui_colors_b, EditFieldColors);

} // namespace civ3::edit_field

namespace civ3 {

CIV3_SHARED(the_campaign_screen, interface_state, campaign_screen, CampaignScreen);
CIV3_SHARED(the_conquests_scenario_list, interface_state, conquests_scenario_list, NameList);
CIV3_SHARED(control_styles, interface_state, control_styles, SurfaceFrame[3]);
CIV3_SHARED(the_credits, interface_state, credits, Credits);
CIV3_SHARED(file_browser_file_icon, interface_state, file_browser_file_icon, Sprite);
CIV3_SHARED(file_browser_folder_icon, interface_state, file_browser_folder_icon, Sprite);
CIV3_SHARED(file_browser_up_icon, interface_state, file_browser_up_icon, Sprite);
CIV3_SHARED(the_fonts, interface_state, fonts, DrawingFont*[25]);
CIV3_GLOBAL_PART(file_field_font, file_field_font, civ3::DrawingFont*, &civ3::the_fonts()[24]);
CIV3_GLOBAL_PART(default_tooltip_font, default_tooltip_font, DrawingFont*, &civ3::the_fonts()[3]);
CIV3_SHARED(the_hall_of_fame, interface_state, hall_of_fame, HallOfFame);
CIV3_SHARED(the_history_book, interface_state, history_book, HistoryBook);
CIV3_SHARED(the_menu_unit_items, interface_state, menu_unit_items, MenuUnitItems);
CIV3_SHARED(scenario_background, interface_state, scenario_background, Sprite);
CIV3_SHARED(scenario_icon_bic, interface_state, scenario_icon_bic, Sprite);
CIV3_SHARED(scenario_icon_bix, interface_state, scenario_icon_bix, Sprite);
CIV3_SHARED(scenario_icon_file, interface_state, scenario_icon_file, Sprite);
CIV3_SHARED(scenario_pane_bottom, interface_state, scenario_pane_bottom, Sprite);
CIV3_SHARED(scenario_pane_bottom_left, interface_state, scenario_pane_bottom_left, Sprite);
CIV3_SHARED(scenario_pane_bottom_right, interface_state, scenario_pane_bottom_right, Sprite);
CIV3_SHARED(scenario_pane_left, interface_state, scenario_pane_left, Sprite);
CIV3_SHARED(scenario_pane_right, interface_state, scenario_pane_right, Sprite);
CIV3_SHARED(scenario_pane_top, interface_state, scenario_pane_top, Sprite);
CIV3_SHARED(scenario_pane_top_left, interface_state, scenario_pane_top_left, Sprite);
CIV3_SHARED(scenario_pane_top_right, interface_state, scenario_pane_top_right, Sprite);
CIV3_SHARED(unused_game_popup_a, interface_state, unused_game_popup_a, GamePopup);
CIV3_SHARED(unused_game_popup_b, interface_state, unused_game_popup_b, GamePopup);
CIV3_SHARED(the_domestic_advisor, interface_state, domestic_advisor, ui::DomesticAdvisor);
CIV3_SHARED(the_espionage_screen, interface_state, espionage_screen, ui::EspionageState);
CIV3_GLOBAL_PART(mp_espionage_pending, mp_espionage_pending, uint8_t, &(civ3::the_espionage_screen().open));
CIV3_SHARED(the_notice_popup, interface_state, notice_popup, NoticePopup);
CIV3_SHARED(the_popup_form, interface_state, popup_form, GamePopup);
CIV3_SHARED(popup_player_list, interface_state, popup_player_list, uint32_t);
CIV3_SHARED(mp_popup, interface_state, mp_popup, Popup*);
CIV3_SHARED(popup_running, interface_state, popup_running, Popup*);
CIV3_SHARED(the_audio_preferences, interface_state, preferences_screen, AudioPreferences);
CIV3_SHARED(the_right_click_menu, interface_state, right_click_menu, ui::RightClickMenu);
CIV3_GLOBAL_PART(right_click_scroll, right_click_menu_scroll, RightClickScroll, &(civ3::the_right_click_menu().first_visible));
CIV3_SHARED(scenario_pane_middle, interface_state, scenario_pane_middle, Surface);
CIV3_SHARED(spaceship_colors, interface_state, spaceship_colors, int32_t[2][3]);
CIV3_SHARED(the_spaceship_screen, interface_state, spaceship_screen, ui::Spaceship);
CIV3_SHARED(the_tech_tree, interface_state, tech_tree, ui::TechTree);
CIV3_GLOBAL_PART(tech_icons, tech_icons, Sprite*, &(the_tech_tree().icons));
CIV3_GLOBAL_PART(science_advisor_page, science_advisor_page, uint32_t, &(the_tech_tree().era));
CIV3_GLOBAL_PART(technology_thief, advisor_spy, int32_t, &(the_tech_tree().thief));
CIV3_GLOBAL_PART(technology_victim, advisor_victim, int32_t, &(the_tech_tree().shown_player));
CIV3_SHARED(the_tile_info, interface_state, tile_info, ui::TileInfo);
CIV3_SHARED(the_wonders_screen, interface_state, wonders_screen, ui::WondersScreen);
CIV3_SHARED(the_trade_advisor, interface_state, trade_advisor, TradeAdvisor);
CIV3_SHARED(the_advisor_words, interface_state, advisor_words, AdvisorWords);
CIV3_SHARED(the_advisors, interface_state, advisors, AdvisorsForm);
CIV3_GLOBAL_PART(advisor_sprites, advisor_sprites, Sprite[96], &((the_advisors)().advisor_pictures));
CIV3_GLOBAL_PART(the_advisor_map_view, advisor_map_view, MapView, &((the_advisors)().advisor_map));
CIV3_GLOBAL_PART(advice_value, advice_value, int32_t, &((the_advisors)().mood));
CIV3_GLOBAL_PART(advisor_background, advisor_background, Surface, static_cast<Surface*>(&the_advisors()));
CIV3_SHARED(the_aerial_view, interface_state, aerial_view, AerialView);
CIV3_SHARED(choice_grid_frame_color, interface_state, choice_grid_frame_color, uint32_t);
CIV3_SHARED(the_city_form, interface_state, city_form, CityForm);
CIV3_GLOBAL_PART(wonder_splash_eye_sprite, wonder_splash_eye_sprite, civ3::Sprite, &((the_city_form)().city_view_pictures));
CIV3_GLOBAL_PART(city_form_open, city_form_open, uint8_t, &((the_city_form)().is_open));
CIV3_GLOBAL_PART(building_icons, building_icons, Sprite*, &((the_city_form)().improvement_icons_small));
CIV3_GLOBAL_PART(domestic_icons, domestic_icons, civ3::Sprite[21], &(the_city_form().icons[1]));
CIV3_GLOBAL_PART(happy_icon, happy_icon, Sprite, &domestic_icons()[18]);
CIV3_GLOBAL_PART(culture_icon, culture_icon, Sprite, &domestic_icons()[17]);
CIV3_GLOBAL_PART(maintenance_icon, maintenance_icon, Sprite, &domestic_icons()[16]);
CIV3_GLOBAL_PART(tourism_icon, tourism_icon, Sprite, &domestic_icons()[13]);
CIV3_SHARED(city_form_shift_held, interface_state, city_form_shift_held, uint8_t);
CIV3_SHARED(city_form_kept_log, interface_state, city_form_kept_log, uint8_t);
CIV3_SHARED(city_form_kept_zoom, interface_state, city_form_kept_zoom, uint8_t);
CIV3_SHARED(city_form_kept_domestic_advisor, interface_state, city_form_kept_domestic_advisor, uint8_t);
CIV3_SHARED(city_form_kept_military_advisor, interface_state, city_form_kept_military_advisor, uint8_t);
CIV3_SHARED(the_luxury_list, interface_state, luxury_list, LuxuryList);
CIV3_SHARED(the_civilopedia, interface_state, civilopedia, Civilopedia);
CIV3_GLOBAL_PART(civilopedia_row_scroll, civilopedia_row_scroll, ScrollBar, &(the_civilopedia().row_scroll));
CIV3_GLOBAL_PART(civilopedia_column_scroll, civilopedia_column_scroll, ScrollBar, &(the_civilopedia().column_scroll));
CIV3_SHARED(civilopedia_covers, interface_state, civilopedia_covers, Sprite[8]);
CIV3_SHARED_INIT(the_context_menu_colors, interface_state, menu_look, ContextMenuColors, {247, 255, 7, -1, -1, -1, 7, 248});
CIV3_SHARED(the_context_menu_selection_colors, interface_state, menu_colors, ContextMenuSelectionColors);
CIV3_SHARED_INIT(the_context_menu_marked_colors, interface_state, menu_item_colors, ContextMenuMarkedColors, {249, 248});
CIV3_SHARED_INIT(context_menu_border, interface_state, menu_border, int32_t, 2);
CIV3_SHARED_INIT(context_menu_margin, interface_state, menu_margin, int32_t, 10);
CIV3_SHARED(context_menu_font, interface_state, font_14, DrawingFont*);
CIV3_SHARED(context_menu_draw_hooks, interface_state, menu_hooks, ContextMenuDrawHooks);
CIV3_SHARED(the_diplomacy_form, interface_state, diplomacy_form, DiplomacyForm);
CIV3_GLOBAL_PART(diplomacy_form_is_open, diplomacy_form_is_open, uint8_t, &((the_diplomacy_form)().is_open));
CIV3_SHARED(the_era_splash, interface_state, era_splash, EraSplash);
CIV3_SHARED(the_file_browser_settings, interface_state, file_browser_settings, FileBrowserSettings);
CIV3_SHARED(open_file_window, interface_state, file_window_open, FileWindow*);
CIV3_SHARED_INIT(main_menu_choice, interface_state, main_menu_choice, int32_t, -1);
CIV3_SHARED(main_menu_shown, interface_state, main_menu_shown, uint8_t);
CIV3_SHARED(version_line, interface_state, version_line, FixedString<0x100>);
CIV3_SHARED(title_background_sprite, interface_state, title_background_sprite, Sprite);
CIV3_SHARED(ok_button_sprites, interface_state, ok_button_sprites, Sprite[3]);
CIV3_SHARED(close_button_sprites, interface_state, close_button_sprites, Sprite[3]);
CIV3_SHARED(check_box_sprites, interface_state, check_box_sprites, Sprite[3]);
CIV3_SHARED(round_button_sprites, interface_state, round_button_sprites, Sprite[9]);
CIV3_GLOBAL_PART(radio_button_sprites, radio_button_sprites, Sprite[3], &round_button_sprites()[6]);
CIV3_SHARED(advisor_close_sprites, interface_state, advisor_close_sprites, Sprite[3]);
CIV3_SHARED(font_table, interface_state, font_table, DrawingFontTable);
CIV3_SHARED(the_gamespy_connecting, interface_state, gamespy_connecting, GamespyConnecting);
CIV3_SHARED(the_gamespy_staging, interface_state, gamespy_staging, GamespyStaging);
CIV3_SHARED(the_unit_icons, interface_state, unit_icons, Sprite*);
CIV3_SHARED(the_improvement_art, interface_state, improvement_art, ImprovementArt*);
CIV3_SHARED(list_box_drawing, interface_state, list_box_drawing, ListBox*);
CIV3_SHARED(list_box_shown_row, interface_state, list_box_shown_row, int32_t);
CIV3_SHARED_INIT(the_list_box_look, interface_state, list_box_look, ListBoxLook, {247, 2, -1, 0xffffffffu});
CIV3_SHARED(the_list_box_settings, interface_state, list_box_settings, ListBoxSettings);
CIV3_SHARED(list_box_notice, interface_state, list_box_notice, uint32_t);
CIV3_SHARED_INIT(list_image_defaults, interface_state, list_part_image_defaults, ListPartImageDefaults, {320, 6, 1, 18, 255, {0, -1, -1}, {-1, -1, -1}, {1, 1, 1}, {1, 1, 1}, 3});
CIV3_GLOBAL_PART(list_color_defaults, list_color_defaults, int32_t[13], &list_image_defaults().colors);
CIV3_GLOBAL_PART(unknown_0074cf90, unknown_0074cf90, uint32_t, &list_image_defaults().flags);
CIV3_SHARED(list_live_defaults, interface_state, list_part_live_defaults, ListPartLiveDefaults);
CIV3_GLOBAL_PART(list_font_defaults, list_font_defaults, DrawingFont*[3], &list_live_defaults().fonts);
CIV3_SHARED(menu_scroll_arrows, interface_state, menu_scroll_arrows, Sprite[2]);
CIV3_SHARED_INIT(main_screen_input_disabled, interface_state, keys_off, uint8_t, 1);
CIV3_SHARED_INIT(last_zoom_city, interface_state, zoom_city, int32_t, -1);
CIV3_SHARED(screen_cursor_sprites, interface_state, cursor_sprites, Sprite[23]);
CIV3_GLOBAL_PART(editor_cursor_images, cursor_images, Sprite[10], &screen_cursor_sprites()[12]);
CIV3_GLOBAL_PART(the_city_cursor, city_cursor, Sprite, &screen_cursor_sprites()[13]);
CIV3_SHARED(cursor_hot_x, interface_state, cursor_hot_x, int32_t[23]);
CIV3_GLOBAL_PART(cursor_images_hot_x, cursor_images_hot_x, int32_t, &cursor_hot_x()[12]);
CIV3_GLOBAL_PART(city_cursor_x, city_cursor_x, int32_t, &cursor_hot_x()[13]);
CIV3_SHARED(cursor_hot_y, interface_state, cursor_hot_y, int32_t[23]);
CIV3_GLOBAL_PART(cursor_images_hot_y, cursor_images_hot_y, int32_t, &cursor_hot_y()[12]);
CIV3_GLOBAL_PART(city_cursor_y, city_cursor_y, int32_t, &cursor_hot_y()[13]);
CIV3_SHARED(the_main_screen, interface_state, main_screen, MainScreen);
CIV3_GLOBAL_PART(screen_player, screen_player, int32_t, &(the_main_screen().screen_player));
CIV3_GLOBAL_PART(scroll_speed, scroll_speed, int32_t, &(the_main_screen().scroll_speed));
CIV3_GLOBAL_PART(turn_waiting, turn_waiting, uint8_t, &(the_main_screen().turn_waiting));
CIV3_GLOBAL_PART(the_turn_window, turn_window, Window, &(the_main_screen().turn_window));
CIV3_GLOBAL_PART(the_main_gui, main_gui, MainGui, &(the_main_screen().main_gui));
CIV3_GLOBAL_PART(map_view, map_view, MapView, &(the_main_gui().navigator));
CIV3_GLOBAL_PART(turn_panel_3, turn_panel_3, Form, &(the_main_gui().advisors_button));
CIV3_GLOBAL_PART(turn_panel_2, turn_panel_2, Form, &(the_main_gui().menu_button));
CIV3_GLOBAL_PART(turn_panel_1, turn_panel_1, Form, &(the_main_gui().civilopedia_button));
CIV3_GLOBAL_PART(the_animator, animator, Animator, &(the_main_screen().animator));
CIV3_GLOBAL_PART(map_redraw, map_redraw, uint8_t, &(the_animator().map_redraw));
CIV3_GLOBAL_PART(keep_cursor, keep_cursor, uint8_t, &(the_animator().keep_cursor));
CIV3_GLOBAL_PART(animating, animating, uint8_t, &(the_animator().animating));
CIV3_GLOBAL_PART(console_record, cnsl, DataIO, static_cast<ConsoleRecord*>(&the_main_screen()));
CIV3_GLOBAL_PART(loading_game, loading, uint8_t, &(the_main_screen().loading));
CIV3_SHARED(the_mp_filters, interface_state, mp_filters, MpFilters);
CIV3_SHARED(the_mp_joining, interface_state, mp_connecting, MpJoining);
CIV3_SHARED(gamespy_peer, interface_state, gamespy_peer, uint32_t);
CIV3_SHARED(mp_hotseat_chosen, interface_state, mp_hotseat_chosen, uint8_t);
CIV3_SHARED(mp_email_chosen, interface_state, mp_email_chosen, uint8_t);
CIV3_SHARED(the_mp_lobby, interface_state, mp_lobby, MpLobby);
CIV3_GLOBAL_PART(gamespy_peer_flag, gamespy_peer_flag, uint8_t, &(the_mp_lobby().gamespy_tried));
CIV3_GLOBAL_PART(mp_filter_ping, mp_filter_ping, int32_t, &(the_mp_lobby().ping_filter));
CIV3_GLOBAL_PART(mp_filter_players, mp_filter_players, uint32_t, &(the_mp_lobby().player_filters));
CIV3_GLOBAL_PART(mp_filter_rules, mp_filter_rules, uint32_t, &(the_mp_lobby().rules_filters));
CIV3_GLOBAL_PART(mp_filter_states, mp_filter_states, uint32_t, &(the_mp_lobby().state_filters));
CIV3_GLOBAL_PART(mp_filter_types, mp_filter_types, uint32_t, &(the_mp_lobby().type_filters));
CIV3_SHARED(the_mp_waiting, interface_state, mp_wait_dialog, MpWaiting);
CIV3_SHARED_INIT(player_setup_leader_era, interface_state, player_setup_leader_era, int32_t, -1);
CIV3_SHARED_INIT(player_setup_leader_mood, interface_state, player_setup_leader_mood, int32_t, 90);
CIV3_SHARED(script_path, interface_state, script_path, FixedString<0x50>);
CIV3_SHARED(popup_button_fonts, interface_state, popup_button_fonts, DrawingFont*[3]);
CIV3_SHARED(popup_fonts, interface_state, popup_fonts, DrawingFont*[4]);
CIV3_SHARED(popup_depth_reset, interface_state, popup_depth_reset, uint32_t);
CIV3_SHARED_INIT(popup_owner_size, interface_state, popup_owner_size, uint32_t[2], {100, 100});
CIV3_SHARED(popup_owner, interface_state, popup_owner, PopupOwner);
CIV3_SHARED(popup_cancel_label, interface_state, popup_cancel_label, int8_t*);
CIV3_SHARED(popup_ok_label, interface_state, popup_ok_label, int8_t*);
CIV3_SHARED_INIT(popup_defaults, interface_state, popup_defaults, PopupDefaults, {{1, 1, 255},
                  {0, -1, -1, -1},
                  {-1, -1, -1, -1},
                  {1, 1, 1, 1},
                  {1, 1, 1, 1},
                  {{0, {0, 0, 0}}, {0xff, {0xff, 0xff, 0xff}}, {0xff, {0xff, 0xff, 0xff}}},
                  {-1, -1, -1},
                  {1, 1, 1},
                  {1, 1, 1},
                  {0xf7, {0, 0, 0}},
                  {7, 248, 2}});
CIV3_SHARED(region_tip_font, interface_state, region_tip_font, DrawingFont*);
CIV3_SHARED(the_replay_screen, interface_state, replay_screen, ReplayScreen);
CIV3_SHARED(the_citizen_art, interface_state, citizen_art, CitizenArt);
CIV3_GLOBAL_PART(unhappiness_cause_names, unhappiness_cause_names, FixedString<0x104>[City::unhappy_causes], &(the_citizen_art().unhappiness_reasons));
CIV3_SHARED_INIT(the_scroll_bar_image_defaults, interface_state, scroll_bar_image_defaults, ScrollBarImageDefaults, {2, 0xffffffffu, 250, -1, 100, 247, 247, {7, 2, 255, 248}});
CIV3_SHARED(scroll_bar_keyed, interface_state, scroll_bar_keyed, uint32_t);
CIV3_SHARED(the_scroll_bar_live_defaults, interface_state, scroll_bar_live_defaults, ScrollBarLiveDefaults);
CIV3_SHARED(scroll_arrow_sprites, interface_state, scroll_arrow_sprites, Sprite[12]);
CIV3_SHARED(small_scroll_arrow_sprites, interface_state, small_scroll_arrow_sprites, Sprite[12]);
CIV3_SHARED(scroll_thumb_sprite, interface_state, scroll_thumb_sprite, Sprite);
CIV3_SHARED(small_scroll_thumb_sprite, interface_state, small_scroll_thumb_sprite, Sprite);
CIV3_SHARED(scroll_track_sprite, interface_state, scroll_track_sprite, Sprite);
CIV3_SHARED(small_scroll_track_sprite, interface_state, small_scroll_track_sprite, Sprite);
CIV3_SHARED(victory_status_scrolls, interface_state, victory_status_scrolls, uint8_t);
CIV3_SHARED(the_window_metrics, interface_state, control_metrics, WindowMetrics);
CIV3_SHARED_INIT(the_control_settings, interface_state, control_settings, ControlSettings, {247, 7, 248, 2, 125});
CIV3_SHARED(the_control_setting_defaults, interface_state, control_setting_defaults, ControlSettingDefaults);
CIV3_SHARED(the_wonder_splash, interface_state, wonder_movie, WonderSplash);
// The map's renderer: the scenario's map seen as the interface draws it.
CIV3_GLOBAL_PART(the_map_renderer, map_renderer, MapRenderer, &(the_scenario().map.renderer));
CIV3_GLOBAL_PART(clean_map_bits, clean_map_bits, uint32_t, &(the_map_renderer().flags));
CIV3_GLOBAL_PART(map_city_shown, map_city_shown, City*, &(the_map_renderer().city));
CIV3_GLOBAL_PART(grid_shown, map_grid_shown, int32_t, &(the_map_renderer().grid));
CIV3_GLOBAL_PART(map_range, map_range, int32_t, &(the_map_renderer().range));
CIV3_GLOBAL_PART(map_range_shown, map_range_shown, int32_t, &(the_map_renderer().range_shown));
CIV3_GLOBAL_PART(map_range_x, map_range_x, int32_t, &(the_map_renderer().range_x));
CIV3_GLOBAL_PART(map_range_y, map_range_y, int32_t, &(the_map_renderer().range_y));
CIV3_GLOBAL_PART(screen_map_rect, map_screen_rect, UiRect, &(the_map_renderer().area_left));
// Initial values that point at other globals.
CIV3_SHARED(stealth_target_popup, interface_state, stealth_target_popup, GamePopup);
CIV3_SHARED(telepad_popup, interface_state, telepad_popup, GamePopup);
CIV3_SHARED(unit_selection_popup, interface_state, popup, GamePopup);
CIV3_SHARED(the_demographics, interface_state, demographics, Demographics);
CIV3_SHARED(the_governor, interface_state, governor, Governor);
CIV3_GLOBAL_PART(governor_city, governor_city, int32_t, &(the_governor().city));
CIV3_SHARED(the_victory_status, interface_state, victory_status, VictoryStatus);
CIV3_SHARED(the_palace_view, interface_state, palace_view, PalaceView);

} // namespace civ3

namespace civ3::ui {

CIV3_SHARED(the_culture_advisor, interface_state, culture_advisor, CultureAdvisor);
CIV3_SHARED(the_foreign_advisor, interface_state, foreign_advisor, ForeignAdvisor);
CIV3_GLOBAL_PART(faxx_record, faxx, DataIO, static_cast<ForeignRecord*>(&ui::the_foreign_advisor()));
CIV3_SHARED(the_military_advisor, interface_state, military_advisor, MilitaryAdvisor);
CIV3_SHARED_INIT(button_text_colors, interface_state, button_text_colors, int32_t[3], {0, -1, -1});
CIV3_SHARED_INIT(button_shadow_colors, interface_state, button_shadow_colors, int32_t[3], {-1, -1, -1});
CIV3_SHARED_INIT(button_shadow_dx, interface_state, button_shadow_dx, int32_t[3], {1, 1, 1});
CIV3_SHARED_INIT(button_shadow_dy, interface_state, button_shadow_dy, int32_t[3], {1, 1, 1});
CIV3_SHARED(button_fonts, interface_state, button_fonts, DrawingFont*[3]);
CIV3_SHARED(the_game_menu, interface_state, game_menu, GameMenu);
CIV3_SHARED(popup_choices_top, interface_state, popup_choices_top, int32_t);
CIV3_SHARED(popup_choices_left, interface_state, popup_choices_left, int32_t);
CIV3_SHARED(popup_style, interface_state, popup_style, uint32_t);
CIV3_SHARED(popup_choices_hidden, interface_state, popup_choices_hidden, uint8_t[0x118]);
CIV3_SHARED(popup_button_art, interface_state, popup_button_art, ButtonArt);
CIV3_SHARED(popup_text_margins, interface_state, popup_text_margins, int32_t[4]);
CIV3_SHARED_INIT(popup_text_flags, interface_state, popup_text_flags, uint32_t[2], {10, 4});
CIV3_SHARED(popup_13dc, interface_state, popup_13dc, Surface*[3]);
CIV3_SHARED(popup_button_settings, interface_state, popup_button_settings, int32_t[2]);
CIV3_SHARED(popup_parent, interface_state, popup_parent, Window*);
CIV3_SHARED(popup_button_images, interface_state, popup_button_images, Sprite*[2][3]);

} // namespace civ3::ui

namespace civ3::ui::aerial {

CIV3_SHARED_INIT(lot_table, interface_state, aerial_view_lots, int32_t[0xa5c / 4], {
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, 56, -7, 3, 74, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, 12, -7, -7, -7, -6, 2, -6, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -8, -8, -8, -8,
	-8, -8, -8, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -8, -8, -8,
	-8, -8, -8, -7, -7, 76, -6, -4, 43, -7, -6, -7, 21, -6, -8, -8, -8,
	-8, -8, -8, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -8, -8, -8,
	-8, -8, -8, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8,
	-8, -8, -8, -6, -6, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, 44, -7, 75, -7, 28, -6, -8, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -7, -7, -7, -7, -6, 57, -7, -8, -8, -8, -8, -8,
	-8, -8, -6, -6, -8, -8, 56, -7, 3, 74, -8, -8, 42, -7, -8, -8, -8,
	-8, -8, 10, -8, 12, -7, -7, -7, -6, 2, -6, -8, -7, -7, -8, -8, -8,
	-8, -8, -6, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -6, -8, -8, -8,
	-8, 11, -7, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -6, -8, -8,
	-8, -7, -7, -7, -7, 76, -6, -4, 43, -7, -6, -7, 21, -6, -10, -8, -8,
	-8, -8, -6, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -9, -8, -8,
	-8, -8, -8, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8,
	-8, -8, -8, -6, -6, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -8, -8, -6, 66, 21, -6, 19, -6, -8, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, 51, -6, -6, -6, -6, -6, 63, -6, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, 44, -7, 75, -7, 28, -6, 22, 65, 62, -7, -8, -8,
	-8, -6, -6, -6, -6, -7, -7, -7, -7, -6, 57, -7, 46, -6, 20, -6, -8,
	70, 15, -6, -6, -8, -8, 56, -7, 3, 74, -8, -8, 42, -7, -6, -6, -8,
	-6, -6, 10, -8, 12, -7, -7, -7, -6, 2, 67, -8, -7, -7, 16, 64, -8,
	-8, -6, -6, 8, -7, -7, 0, -7, -7, -6, 1, -7, -8, -6, 14, 13, -8,
	69, 11, -7, 41, -7, 48, -6, 78, 37, 50, -6, 55, -6, -8, -6, -10, -8,
	21, -7, -7, -7, -7, 76, -6, -4, 43, -7, 68, -7, 21, -6, -10, -9, -9,
	-6, -6, 72, -6, 5, 38, -7, -5, -7, -7, 25, 39, 59, -10, -9, -10, -10,
	-8, -8, 73, 4, -7, -6, 34, -5, 6, -6, -8, -8, -7, -9, -8, -8, -8,
	-8, -8, -8, -6, 71, 54, -7, -5, 9, -6, -8, 49, -10, -8, -8, -8, -8,
	-8, -8, -8, -8, -6, -6, -7, -3, -6, -6, -8, -7, -8, -8, -8, -8, -8
});
CIV3_SHARED_INIT(lot_layers, interface_state, aerial_view_lot_layers, int32_t[13 * 17], {
	2, 2, 2, 2, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 0, 3, 3, 1, 1, 1, 1, 3, 0, 0, 0, 0, 0, 0,
	2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0, 0, 0,
	2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 3, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
	2, 2, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
});
CIV3_SHARED_INIT(grid_x, interface_state, aerial_view_corner_x, int32_t[14 * 18], {
	-141, -102, -63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522,
	-102, -63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561,
	-63, -24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600,
	-24, 15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639,
	15, 54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678,
	54, 93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717,
	93, 132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756,
	132, 171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795,
	171, 210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834,
	210, 249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873,
	249, 288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912,
	288, 327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912, 951,
	327, 366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912, 951, 990,
	366, 405, 444, 483, 522, 561, 600, 639, 678, 717, 756, 795, 834, 873, 912, 951, 990, 1029
});
CIV3_SHARED_INIT(grid_y, interface_state, aerial_view_corner_y, int32_t[14 * 18], {
	366, 351, 336, 321, 306, 291, 276, 261, 246, 231, 216, 201, 186, 171, 156, 141, 126, 111,
	382, 367, 352, 337, 322, 307, 292, 277, 262, 247, 232, 217, 202, 187, 172, 157, 142, 127,
	398, 383, 368, 353, 338, 323, 308, 293, 278, 263, 248, 233, 218, 203, 188, 173, 158, 143,
	414, 399, 384, 369, 354, 339, 324, 309, 294, 279, 264, 249, 234, 219, 204, 189, 174, 159,
	430, 415, 400, 385, 370, 355, 340, 325, 310, 295, 280, 265, 250, 235, 220, 205, 190, 175,
	446, 431, 416, 401, 386, 371, 356, 341, 326, 311, 296, 281, 266, 251, 236, 221, 206, 191,
	462, 447, 432, 417, 402, 387, 372, 357, 342, 327, 312, 297, 282, 267, 252, 237, 222, 207,
	478, 463, 448, 433, 418, 403, 388, 373, 358, 343, 328, 313, 298, 283, 268, 253, 238, 223,
	494, 479, 464, 449, 434, 419, 404, 389, 374, 359, 344, 329, 314, 299, 284, 269, 254, 239,
	510, 495, 480, 465, 450, 435, 420, 405, 390, 375, 360, 345, 330, 315, 300, 285, 270, 255,
	526, 511, 496, 481, 466, 451, 436, 421, 406, 391, 376, 361, 346, 331, 316, 301, 286, 271,
	542, 527, 512, 497, 482, 467, 452, 437, 422, 407, 392, 377, 362, 347, 332, 317, 302, 287,
	558, 543, 528, 513, 498, 483, 468, 453, 438, 423, 408, 393, 378, 363, 348, 333, 318, 303,
	574, 559, 544, 529, 514, 499, 484, 469, 454, 439, 424, 409, 394, 439, 364, 349, 334, 319
});
CIV3_SHARED_INIT(art_shapes, interface_state, aerial_view_art_shapes, int32_t[0x13c / 4], {
	2, 1, 0, 0, 1, 0, 0, -1, -1, 0, 0, 4, 4, 0, 0, 0,
	0, -1, -1, 0, 0, 0, 0, -1, -1, -1, -1, -1, 0, -1, -1, -1,
	-1, -1, 5, -1, -1, 0, 1, 0, 0, 4, 4, 4, 4, -1, 0, -1,
	0, 3, 0, 0, 0, 3, 0, 3, 4, 1, -1, 3, -1, 0, 1, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 4, 0
});

} // namespace civ3::ui::aerial

namespace civ3::engine {

// The frame sprites a window starts with: the popup borders'.

} // namespace civ3::engine

namespace civ3::ui::aerial {

// The layouts' table: by layout, row and column, what stands on a lot (a
// building's index or an AerialView::Lot). Indices past a row's end run on
// into the next row, as the original's do (a lot's right neighbour of the
// last column is the next row's first).
inline int32_t lot(int32_t layout, int32_t row, int32_t column) {
	const int32_t i = (layout * AerialView::rows + row) * AerialView::columns + column;
	constexpr int32_t count = std::extent_v<std::remove_reference_t<decltype(lot_table())>>;
	// The last layout's neighbours continue through the zero word at
	// 0x00683bac into the art shapes. The layers precede the first layout.
	if (i >= count) return i == count ? 0 : art_shapes()[i - count - 1];
	if (i < 0) return i == -1 ? 0 : lot_layers()[std::size(lot_layers()) + i + 1];
	return lot_table()[i];
}
inline int32_t lot(AerialView* self, int32_t row, int32_t column) {
	return lot(self->layout, row, column);
}

// The pass (0 to 2) that draws a lot, by row and column of every layout.
inline int32_t lot_layer(int32_t row, int32_t column) {
	return lot_layers()[row * AerialView::columns + column];
}

// A corner's place on the screen, by row and column of the roads' grid
// (14 rows of 18), which is a lot's too: a lot is drawn at its top left
// corner's place.
inline int32_t corner_x(int32_t row, int32_t column) {
	return grid_x()[row * 18 + column];
}

inline int32_t corner_y(int32_t row, int32_t column) {
	return grid_y()[row * 18 + column];
}

// The shape of a building's art (AerialView::building_art's: -0xb to 0x4e, the
// table's first entries lying before it, in the layouts'): the lots it
// takes from its own, 0 the lot alone, 1 and 2 one and two more across, 3
// one more down, 4 two by two, 5 two more down.
inline int32_t shape_of_art(int32_t art) {
	// Art -11 through -2 selects one of the final ten lots.
	if (art < 0) return art == -1 ? 0 : lot_table()[std::size(lot_table()) + art + 1];
	return art_shapes()[art];
}

} // namespace civ3::ui::aerial

namespace civ3 {

CIV3_SHARED(the_tutorial_screen, interface_state, tutorial_screen, TutorialScreen);

} // namespace civ3

namespace civ3 {

// Initial values that point at other globals.

} // namespace civ3

namespace civ3::engine {

// Initial values that point at other globals.

} // namespace civ3::engine

namespace civ3::ui {


} // namespace civ3::ui

namespace civ3 {

// Initial values that point at other globals.

} // namespace civ3

namespace civ3::engine {

// Initial values that point at other globals.

} // namespace civ3::engine

namespace civ3 {

CIV3_SHARED(the_mp_session, interface_state, mp_session, MpSession);
CIV3_GLOBAL_PART(mp_session_joining, mp_session_joining, uint8_t, &(the_mp_session().session_joining));
CIV3_GLOBAL_PART(mp_session_name, mp_session_name, FixedString<0x104>, &(the_mp_session().session_name));
CIV3_GLOBAL_PART(mp_session_name_flag, mp_session_name_flag, uint32_t, &(the_mp_session().session_name_flag));

} // namespace civ3

namespace civ3::ui {


} // namespace civ3::ui

namespace civ3 {

// Initial values that point at other globals.
CIV3_SHARED_INIT(check_box_marks, interface_state, check_box_images, Sprite*[3], {global_ptr<&engine::engine_check_box_sprites>(),
                  global_ptr<&engine::engine_check_box_sprites>() + 1,
                  global_ptr<&engine::engine_check_box_sprites>() + 2});
CIV3_SHARED_INIT(the_popup_frame, interface_state, popup_frame, SurfaceFrame, {{global_ptr<&art_assets::popup_border_top_left>(), global_ptr<&art_assets::popup_border_top_right>(),
                   global_ptr<&art_assets::popup_border_bottom_left>(),
                   global_ptr<&art_assets::popup_border_bottom_right>()},
                  {global_ptr<&art_assets::popup_border_top>(), global_ptr<&art_assets::popup_border_bottom>()},
                  {global_ptr<&art_assets::popup_border_left>(), global_ptr<&art_assets::popup_border_right>()},
                  global_ptr<&art_assets::popup_background_surface>(),
                  7});

} // namespace civ3

namespace civ3::engine {

// Initial values that point at other globals.
CIV3_SHARED_INIT(window_frame_initial, interface_state, window_frame_initial, Sprite*[11], {global_ptr<&art_assets::popup_border_top_left>(), global_ptr<&art_assets::popup_border_top_right>(),
                  global_ptr<&art_assets::popup_border_bottom_left>(),
                  global_ptr<&art_assets::popup_border_bottom_right>(), global_ptr<&art_assets::popup_border_top>(),
                  global_ptr<&art_assets::popup_border_left>(), global_ptr<&art_assets::popup_border_right>(),
                  global_ptr<&art_assets::popup_border_bottom>(), global_ptr<&art_assets::popup_border_top>(),
                  global_ptr<&art_assets::popup_border_top_left>(),
                  global_ptr<&art_assets::popup_border_top_right>()});

} // namespace civ3::engine

namespace civ3 {
CIV3_SHARED(scenario_biq_files, interface_state, scenario_list_biq, NameList);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(scenario_bix_files, interface_state, scenario_list_bix, NameList);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(scenario_bic_files, interface_state, scenario_list_bic, NameList);
} // namespace civ3
