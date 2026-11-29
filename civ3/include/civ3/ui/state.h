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

// One object, zero-filled before the game starts; each member is named after
// its original symbol and registered under its address.
struct InterfaceState {
	storage_t<CampaignScreen> campaign_screen;
	storage_t<NameList> conquests_scenario_list;
	embed<SurfaceFrame> control_styles[3];
	storage_t<Credits> credits;
	storage_t<Sprite> file_browser_file_icon;
	storage_t<Sprite> file_browser_folder_icon;
	storage_t<Sprite> file_browser_up_icon;
	gaddr<DrawingFont> fonts[25];
	storage_t<HallOfFame> hall_of_fame;
	storage_t<HistoryBook> history_book;
	storage_t<MenuUnitItems> menu_unit_items;
	storage_t<Sprite> scenario_background;
	storage_t<Sprite> scenario_icon_bic;
	storage_t<Sprite> scenario_icon_bix;
	storage_t<Sprite> scenario_icon_file;
	storage_t<Sprite> scenario_pane_bottom;
	storage_t<Sprite> scenario_pane_bottom_left;
	storage_t<Sprite> scenario_pane_bottom_right;
	storage_t<Sprite> scenario_pane_left;
	storage_t<Sprite> scenario_pane_right;
	storage_t<Sprite> scenario_pane_top;
	storage_t<Sprite> scenario_pane_top_left;
	storage_t<Sprite> scenario_pane_top_right;
	storage_t<GamePopup> unused_game_popup_a;
	storage_t<GamePopup> unused_game_popup_b;
	storage_t<ui::DomesticAdvisor> domestic_advisor;
	storage_t<ui::EspionageState> espionage_screen;
	storage_t<NoticePopup> notice_popup;
	storage_t<GamePopup> popup_form;
	uint32_t popup_player_list;
	gaddr<Popup> mp_popup;
	gaddr<Popup> popup_running;
	storage_t<AudioPreferences> preferences_screen;
	storage_t<ui::RightClickMenu> right_click_menu;
	storage_t<Surface> scenario_pane_middle;
	int32_t spaceship_colors[2][3];
	storage_t<ui::Spaceship> spaceship_screen;
	storage_t<ui::TechTree> tech_tree;
	storage_t<ui::TileInfo> tile_info;
	storage_t<ui::WondersScreen> wonders_screen;
	storage_t<ui::CultureAdvisor> culture_advisor;
	storage_t<ui::ForeignAdvisor> foreign_advisor;
	storage_t<ui::MilitaryAdvisor> military_advisor;
	int32_t button_text_colors[3];
	int32_t button_shadow_colors[3];
	int32_t button_shadow_dx[3];
	int32_t button_shadow_dy[3];
	gaddr<DrawingFont> button_fonts[3];
	storage_t<ui::GameMenu> game_menu;
	int32_t popup_choices_top;
	int32_t popup_choices_left;
	uint32_t popup_style;
	uint8_t popup_choices_hidden[0x118];
	storage_t<ButtonArt> popup_button_art;
	int32_t popup_text_margins[4];
	uint32_t popup_text_flags[2];
	gaddr<Surface> popup_13dc[3];
	int32_t popup_button_settings[2];
	gaddr<Window> popup_parent;
	gaddr<Sprite> popup_button_images[2][3];
	storage_t<TradeAdvisor> trade_advisor;
	storage_t<AdvisorWords> advisor_words;
	storage_t<AdvisorsForm> advisors;
	storage_t<AerialView> aerial_view;
	gaddr<Sprite> check_box_images[3];
	uint32_t choice_grid_frame_color;
	storage_t<CityForm> city_form;
	uint8_t city_form_shift_held;
	uint8_t city_form_kept_log;
	uint8_t city_form_kept_zoom;
	uint8_t city_form_kept_domestic_advisor;
	uint8_t city_form_kept_military_advisor;
	storage_t<LuxuryList> luxury_list;
	storage_t<Civilopedia> civilopedia;
	embed<Sprite> civilopedia_covers[8];
	storage_t<ContextMenuColors> menu_look;
	storage_t<ContextMenuSelectionColors> menu_colors;
	storage_t<ContextMenuMarkedColors> menu_item_colors;
	int32_t menu_border;
	int32_t menu_margin;
	gaddr<DrawingFont> font_14;
	storage_t<ContextMenuDrawHooks> menu_hooks;
	storage_t<DiplomacyForm> diplomacy_form;
	storage_t<EraSplash> era_splash;
	storage_t<FileBrowserSettings> file_browser_settings;
	gaddr<FileWindow> file_window_open;
	int32_t main_menu_choice;
	uint8_t main_menu_shown;
	FixedString<0x100> version_line;
	storage_t<Sprite> title_background_sprite;
	embed<Sprite> ok_button_sprites[3];
	embed<Sprite> close_button_sprites[3];
	embed<Sprite> check_box_sprites[3];
	embed<Sprite> round_button_sprites[9];
	embed<Sprite> advisor_close_sprites[3];
	storage_t<DrawingFontTable> font_table;
	storage_t<SurfaceFrame> popup_frame;
	storage_t<GamespyConnecting> gamespy_connecting;
	storage_t<GamespyStaging> gamespy_staging;
	gaddr<Sprite> unit_icons;
	gaddr<ImprovementArt> improvement_art;
	gaddr<ListBox> list_box_drawing;
	int32_t list_box_shown_row;
	storage_t<ListBoxLook> list_box_look;
	storage_t<ListBoxSettings> list_box_settings;
	uint32_t list_box_notice;
	storage_t<ListPartImageDefaults> list_part_image_defaults;
	storage_t<ListPartLiveDefaults> list_part_live_defaults;
	embed<Sprite> menu_scroll_arrows[2];
	uint8_t keys_off;
	int32_t zoom_city;
	embed<Sprite> cursor_sprites[23];
	int32_t cursor_hot_x[23];
	int32_t cursor_hot_y[23];
	storage_t<MainScreen> main_screen;
	storage_t<MpFilters> mp_filters;
	storage_t<MpJoining> mp_connecting;
	uint32_t gamespy_peer;
	uint8_t mp_hotseat_chosen;
	uint8_t mp_email_chosen;
	storage_t<MpLobby> mp_lobby;
	storage_t<MpWaiting> mp_wait_dialog;
	int32_t player_setup_leader_era;
	int32_t player_setup_leader_mood;
	// script_set_path (0x00613760) accepts fewer than 0x50 characters.
	FixedString<0x50> script_path;
	gaddr<DrawingFont> popup_button_fonts[3];
	gaddr<DrawingFont> popup_fonts[4];
	uint32_t popup_depth_reset;
	uint32_t popup_owner_size[2];
	storage_t<PopupOwner> popup_owner;
	gaddr<int8_t> popup_cancel_label;
	gaddr<int8_t> popup_ok_label;
	storage_t<PopupDefaults> popup_defaults;
	gaddr<DrawingFont> region_tip_font;
	storage_t<ReplayScreen> replay_screen;
	storage_t<CitizenArt> citizen_art;
	storage_t<ScrollBarImageDefaults> scroll_bar_image_defaults;
	uint32_t scroll_bar_keyed;
	storage_t<ScrollBarLiveDefaults> scroll_bar_live_defaults;
	embed<Sprite> scroll_arrow_sprites[12];
	embed<Sprite> small_scroll_arrow_sprites[12];
	storage_t<Sprite> scroll_thumb_sprite;
	storage_t<Sprite> small_scroll_thumb_sprite;
	storage_t<Sprite> scroll_track_sprite;
	storage_t<Sprite> small_scroll_track_sprite;
	uint8_t victory_status_scrolls;
	storage_t<WindowMetrics> control_metrics;
	storage_t<ControlSettings> control_settings;
	storage_t<ControlSettingDefaults> control_setting_defaults;
	storage_t<WonderSplash> wonder_movie;
	int32_t aerial_view_lots[0xa5c / 4];
	int32_t aerial_view_lot_layers[13 * 17];
	int32_t aerial_view_corner_x[14 * 18];
	int32_t aerial_view_corner_y[14 * 18];
	int32_t aerial_view_art_shapes[0x13c / 4];
	storage_t<Surface> popup_background_surface;
	storage_t<Sprite> foreign_deals_sprite;
	storage_t<Sprite> exit_box_sprite;
	storage_t<Sprite> harbour_icon;
	storage_t<Sprite> airport_icon;
	storage_t<Sprite> barracks_icon;
	storage_t<Sprite> unit_oval_sprite;
	storage_t<Sprite> unit_oval_zoomed_out_sprite;
	storage_t<Sprite> domestic_gold_icon;
	storage_t<Sprite> slider_track_sprite;
	storage_t<Sprite> list_bar_sprite;
	storage_t<Sprite> worked_elsewhere_sprite;
	storage_t<Sprite> foreign_trade_tab_sprite;
	storage_t<Sprite> foreign_tab_sprite;
	embed<Sprite> advisor_button_sprites[3];
	embed<Sprite> destroyed_city_sprites[3];
	embed<Sprite> exit_x_sprites[3];
	embed<Sprite> city_icon_sprites[3];
	embed<Sprite> plane_sprites[6];
	embed<Sprite> small_plane_sprites[6];
	embed<Sprite> movement_led_sprites[3];
	// The initializer at 0x005495a0 covers all three buttons and the adjacent alpha sprite.
	embed<Sprite> title_button_sprites[4];
	// The initializer at 0x00549730 covers cities followed by their walls.
	embed<Sprite> city_sprites[80];
	embed<Sprite> leader_pictures[384];
	storage_t<edit_field::EditFieldStyle> ui_colors_a;
	storage_t<edit_field::EditFieldColors> ui_colors_b;
	// The engine's frame sprites for a new window, kept here because its initial
	// value points at the popup borders, which are the interface's.
	gaddr<Sprite> window_frame_initial[11];
	storage_t<Sprite> popup_border_bottom;
	storage_t<Sprite> popup_border_bottom_left;
	storage_t<Sprite> popup_border_bottom_right;
	storage_t<Sprite> popup_border_left;
	storage_t<Sprite> popup_border_right;
	storage_t<Sprite> popup_border_top;
	storage_t<Sprite> popup_border_top_left;
	storage_t<Sprite> popup_border_top_right;
	storage_t<Surface> popup_border_centre_surface;
	storage_t<Surface> progress_frame_background;
	embed<Surface> control_style_backgrounds[3];
	storage_t<Sprite> progress_border_bottom;
	storage_t<Sprite> progress_border_bottom_left;
	storage_t<Sprite> progress_border_bottom_right;
	storage_t<Sprite> progress_border_top;
	storage_t<Sprite> progress_border_left;
	storage_t<Sprite> progress_border_right;
	storage_t<Sprite> progress_border_top_left;
	storage_t<Sprite> progress_border_top_right;
	embed<Sprite> control_border_bottoms[3];
	embed<Sprite> control_border_bottom_lefts[3];
	embed<Sprite> control_border_bottom_rights[3];
	embed<Sprite> control_border_lefts[3];
	embed<Sprite> control_border_rights[3];
	embed<Sprite> control_border_tops[3];
	embed<Sprite> control_border_top_lefts[3];
	embed<Sprite> control_border_top_rights[3];
	storage_t<GamePopup> stealth_target_popup;
	storage_t<GamePopup> telepad_popup;
	storage_t<GamePopup> popup;
	storage_t<Demographics> demographics;
	storage_t<Governor> governor;
	storage_t<VictoryStatus> victory_status;
	storage_t<PalaceView> palace_view;
		storage_t<TutorialScreen> tutorial_screen;
	storage_t<MpSession> mp_session;
	// The three lists (scenario_lists_fill's), for what reads them by name.
	storage_t<NameList> scenario_list_biq;
	storage_t<NameList> scenario_list_bix;
	storage_t<NameList> scenario_list_bic;
};
inline InterfaceState interface_state;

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
CIV3_SHARED(advisor_button_sprites, interface_state, advisor_button_sprites, embed<Sprite>[3]);
CIV3_SHARED(destroyed_city_sprites, interface_state, destroyed_city_sprites, embed<Sprite>[3]);
CIV3_SHARED(exit_x_sprites, interface_state, exit_x_sprites, embed<Sprite>[3]);
CIV3_SHARED(city_icon_sprites, interface_state, city_icon_sprites, embed<Sprite>[3]);
CIV3_GLOBAL_PART(embassy_picture, embassy_picture, Sprite, ::civ3::detail::Backing::pointer(city_icon_sprites()[2]));
CIV3_SHARED(plane_sprites, interface_state, plane_sprites, embed<Sprite>[6]);
CIV3_SHARED(small_plane_sprites, interface_state, small_plane_sprites, embed<Sprite>[6]);
CIV3_SHARED(movement_led_sprites, interface_state, movement_led_sprites, embed<Sprite>[3]);
CIV3_SHARED(title_button_sprites, interface_state, title_button_sprites, embed<Sprite>[4]);
CIV3_GLOBAL_PART(title_alpha_sprite, title_alpha_sprite, Sprite, ::civ3::detail::Backing::pointer(title_button_sprites()[3]));
CIV3_SHARED(city_sprites, interface_state, city_sprites, embed<Sprite>[80]);
CIV3_GLOBAL_PART(city_wall_sprites, city_wall_sprites, embed<Sprite>[20], ::civ3::detail::Backing::pointer(city_sprites()[60]));
CIV3_SHARED(leader_pictures, interface_state, leader_pictures, embed<Sprite>[384]);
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
CIV3_SHARED(control_style_backgrounds, interface_state, control_style_backgrounds, embed<Surface>[3]);
CIV3_SHARED(progress_border_bottom, interface_state, progress_border_bottom, Sprite);
CIV3_SHARED(progress_border_bottom_left, interface_state, progress_border_bottom_left, Sprite);
CIV3_SHARED(progress_border_bottom_right, interface_state, progress_border_bottom_right, Sprite);
CIV3_SHARED(progress_border_top, interface_state, progress_border_top, Sprite);
CIV3_SHARED(progress_border_left, interface_state, progress_border_left, Sprite);
CIV3_SHARED(progress_border_right, interface_state, progress_border_right, Sprite);
CIV3_SHARED(progress_border_top_left, interface_state, progress_border_top_left, Sprite);
CIV3_SHARED(progress_border_top_right, interface_state, progress_border_top_right, Sprite);
CIV3_SHARED(control_border_bottoms, interface_state, control_border_bottoms, embed<Sprite>[3]);
CIV3_SHARED(control_border_bottom_lefts, interface_state, control_border_bottom_lefts, embed<Sprite>[3]);
CIV3_SHARED(control_border_bottom_rights, interface_state, control_border_bottom_rights, embed<Sprite>[3]);
CIV3_SHARED(control_border_lefts, interface_state, control_border_lefts, embed<Sprite>[3]);
CIV3_SHARED(control_border_rights, interface_state, control_border_rights, embed<Sprite>[3]);
CIV3_SHARED(control_border_tops, interface_state, control_border_tops, embed<Sprite>[3]);
CIV3_SHARED(control_border_top_lefts, interface_state, control_border_top_lefts, embed<Sprite>[3]);
CIV3_SHARED(control_border_top_rights, interface_state, control_border_top_rights, embed<Sprite>[3]);

} // namespace civ3::art_assets

namespace civ3::edit_field {

CIV3_SHARED_INIT(the_edit_field_style, interface_state, ui_colors_a, EditFieldStyle, {255, 1, 4, -1, 1, 1, -1, -1});
CIV3_SHARED(the_edit_field_colors, interface_state, ui_colors_b, EditFieldColors);

} // namespace civ3::edit_field

namespace civ3 {

CIV3_SHARED(the_campaign_screen, interface_state, campaign_screen, CampaignScreen);
CIV3_SHARED(the_conquests_scenario_list, interface_state, conquests_scenario_list, NameList);
CIV3_SHARED(control_styles, interface_state, control_styles, embed<SurfaceFrame>[3]);
CIV3_SHARED(the_credits, interface_state, credits, Credits);
CIV3_SHARED(file_browser_file_icon, interface_state, file_browser_file_icon, Sprite);
CIV3_SHARED(file_browser_folder_icon, interface_state, file_browser_folder_icon, Sprite);
CIV3_SHARED(file_browser_up_icon, interface_state, file_browser_up_icon, Sprite);
CIV3_SHARED(the_fonts, interface_state, fonts, gaddr<DrawingFont>[25]);
CIV3_GLOBAL_PART(file_field_font, file_field_font, gaddr<civ3::DrawingFont>, ::civ3::detail::Backing::pointer(civ3::the_fonts()[24]));
CIV3_GLOBAL_PART(default_tooltip_font, default_tooltip_font, gaddr<DrawingFont>, ::civ3::detail::Backing::pointer(civ3::the_fonts()[3]));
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
CIV3_GLOBAL_PART(mp_espionage_pending, mp_espionage_pending, uint8_t, &(civ3::the_espionage_screen().native().open));
CIV3_SHARED(the_notice_popup, interface_state, notice_popup, NoticePopup);
CIV3_SHARED(the_popup_form, interface_state, popup_form, GamePopup);
CIV3_SHARED(popup_player_list, interface_state, popup_player_list, uint32_t);
CIV3_SHARED(mp_popup, interface_state, mp_popup, gaddr<Popup>);
CIV3_SHARED(popup_running, interface_state, popup_running, gaddr<Popup>);
CIV3_SHARED(the_audio_preferences, interface_state, preferences_screen, AudioPreferences);
CIV3_SHARED(the_right_click_menu, interface_state, right_click_menu, ui::RightClickMenu);
CIV3_GLOBAL_PART(right_click_scroll, right_click_menu_scroll, RightClickScroll, &(civ3::the_right_click_menu().native().first_visible));
CIV3_SHARED(scenario_pane_middle, interface_state, scenario_pane_middle, Surface);
CIV3_SHARED(spaceship_colors, interface_state, spaceship_colors, int32_t[2][3]);
CIV3_SHARED(the_spaceship_screen, interface_state, spaceship_screen, ui::Spaceship);
CIV3_SHARED(the_tech_tree, interface_state, tech_tree, ui::TechTree);
CIV3_GLOBAL_PART(tech_icons, tech_icons, gaddr<Sprite>, &(the_tech_tree().native().icons));
CIV3_GLOBAL_PART(science_advisor_page, science_advisor_page, uint32_t, &(the_tech_tree().native().era));
CIV3_GLOBAL_PART(technology_thief, advisor_spy, int32_t, &(the_tech_tree().native().thief));
CIV3_GLOBAL_PART(technology_victim, advisor_victim, int32_t, &(the_tech_tree().native().shown_player));
CIV3_SHARED(the_tile_info, interface_state, tile_info, ui::TileInfo);
CIV3_SHARED(the_wonders_screen, interface_state, wonders_screen, ui::WondersScreen);
CIV3_SHARED(the_trade_advisor, interface_state, trade_advisor, TradeAdvisor);
CIV3_SHARED(the_advisor_words, interface_state, advisor_words, AdvisorWords);
CIV3_SHARED(the_advisors, interface_state, advisors, AdvisorsForm);
CIV3_GLOBAL_PART(advisor_sprites, advisor_sprites, embed<Sprite>[96], &((the_advisors)().native().advisor_pictures));
CIV3_GLOBAL_PART(the_advisor_map_view, advisor_map_view, MapView, &((the_advisors)().native().advisor_map));
CIV3_GLOBAL_PART(advice_value, advice_value, int32_t, &((the_advisors)().native().mood));
CIV3_GLOBAL_PART(advisor_background, advisor_background, Surface, &(the_advisors().form().surface().native()));
CIV3_SHARED(the_aerial_view, interface_state, aerial_view, AerialView);
CIV3_SHARED(choice_grid_frame_color, interface_state, choice_grid_frame_color, uint32_t);
CIV3_SHARED(the_city_form, interface_state, city_form, CityForm);
CIV3_GLOBAL_PART(wonder_splash_eye_sprite, wonder_splash_eye_sprite, civ3::Sprite, &((the_city_form)().native().city_view_pictures));
CIV3_GLOBAL_PART(city_form_open, city_form_open, uint8_t, &((the_city_form)().native().open));
CIV3_GLOBAL_PART(building_icons, building_icons, gaddr<Sprite>, &((the_city_form)().native().improvement_icons_small));
CIV3_GLOBAL_PART(domestic_icons, domestic_icons, civ3::embed<Sprite>[21], &(the_city_form().native().icons[1]));
CIV3_GLOBAL_PART(happy_icon, happy_icon, Sprite, ::civ3::detail::Backing::pointer(domestic_icons()[18]));
CIV3_GLOBAL_PART(culture_icon, culture_icon, Sprite, ::civ3::detail::Backing::pointer(domestic_icons()[17]));
CIV3_GLOBAL_PART(maintenance_icon, maintenance_icon, Sprite, ::civ3::detail::Backing::pointer(domestic_icons()[16]));
CIV3_GLOBAL_PART(tourism_icon, tourism_icon, Sprite, ::civ3::detail::Backing::pointer(domestic_icons()[13]));
CIV3_SHARED(city_form_shift_held, interface_state, city_form_shift_held, uint8_t);
CIV3_SHARED(city_form_kept_log, interface_state, city_form_kept_log, uint8_t);
CIV3_SHARED(city_form_kept_zoom, interface_state, city_form_kept_zoom, uint8_t);
CIV3_SHARED(city_form_kept_domestic_advisor, interface_state, city_form_kept_domestic_advisor, uint8_t);
CIV3_SHARED(city_form_kept_military_advisor, interface_state, city_form_kept_military_advisor, uint8_t);
CIV3_SHARED(the_luxury_list, interface_state, luxury_list, LuxuryList);
CIV3_SHARED(the_civilopedia, interface_state, civilopedia, Civilopedia);
CIV3_GLOBAL_PART(civilopedia_row_scroll, civilopedia_row_scroll, ScrollBar, &(the_civilopedia().native().row_scroll));
CIV3_GLOBAL_PART(civilopedia_column_scroll, civilopedia_column_scroll, ScrollBar, &(the_civilopedia().native().column_scroll));
CIV3_SHARED(civilopedia_covers, interface_state, civilopedia_covers, embed<Sprite>[8]);
CIV3_SHARED_INIT(the_context_menu_colors, interface_state, menu_look, ContextMenuColors, {247, 255, 7, -1, -1, -1, 7, 248});
CIV3_SHARED(the_context_menu_selection_colors, interface_state, menu_colors, ContextMenuSelectionColors);
CIV3_SHARED_INIT(the_context_menu_marked_colors, interface_state, menu_item_colors, ContextMenuMarkedColors, {249, 248});
CIV3_SHARED_INIT(context_menu_border, interface_state, menu_border, int32_t, 2);
CIV3_SHARED_INIT(context_menu_margin, interface_state, menu_margin, int32_t, 10);
CIV3_SHARED(context_menu_font, interface_state, font_14, gaddr<DrawingFont>);
CIV3_SHARED(context_menu_draw_hooks, interface_state, menu_hooks, ContextMenuDrawHooks);
CIV3_SHARED(the_diplomacy_form, interface_state, diplomacy_form, DiplomacyForm);
CIV3_GLOBAL_PART(diplomacy_form_is_open, diplomacy_form_is_open, uint8_t, &((the_diplomacy_form)().native().open));
CIV3_SHARED(the_era_splash, interface_state, era_splash, EraSplash);
CIV3_SHARED(the_file_browser_settings, interface_state, file_browser_settings, FileBrowserSettings);
CIV3_SHARED(open_file_window, interface_state, file_window_open, gaddr<FileWindow>);
CIV3_SHARED_INIT(main_menu_choice, interface_state, main_menu_choice, int32_t, -1);
CIV3_SHARED(main_menu_shown, interface_state, main_menu_shown, uint8_t);
CIV3_SHARED(version_line, interface_state, version_line, FixedString<0x100>);
CIV3_SHARED(title_background_sprite, interface_state, title_background_sprite, Sprite);
CIV3_SHARED(ok_button_sprites, interface_state, ok_button_sprites, embed<Sprite>[3]);
CIV3_SHARED(close_button_sprites, interface_state, close_button_sprites, embed<Sprite>[3]);
CIV3_SHARED(check_box_sprites, interface_state, check_box_sprites, embed<Sprite>[3]);
CIV3_SHARED(round_button_sprites, interface_state, round_button_sprites, embed<Sprite>[9]);
CIV3_GLOBAL_PART(radio_button_sprites, radio_button_sprites, embed<Sprite>[3], ::civ3::detail::Backing::pointer(round_button_sprites()[6]));
CIV3_SHARED(advisor_close_sprites, interface_state, advisor_close_sprites, embed<Sprite>[3]);
CIV3_SHARED(font_table, interface_state, font_table, DrawingFontTable);
CIV3_SHARED(the_gamespy_connecting, interface_state, gamespy_connecting, GamespyConnecting);
CIV3_SHARED(the_gamespy_staging, interface_state, gamespy_staging, GamespyStaging);
CIV3_SHARED(the_unit_icons, interface_state, unit_icons, gaddr<Sprite>);
CIV3_SHARED(the_improvement_art, interface_state, improvement_art, gaddr<ImprovementArt>);
CIV3_SHARED(list_box_drawing, interface_state, list_box_drawing, gaddr<ListBox>);
CIV3_SHARED(list_box_shown_row, interface_state, list_box_shown_row, int32_t);
CIV3_SHARED_INIT(the_list_box_look, interface_state, list_box_look, ListBoxLook, {247, 2, -1, 0xffffffffu});
CIV3_SHARED(the_list_box_settings, interface_state, list_box_settings, ListBoxSettings);
CIV3_SHARED(list_box_notice, interface_state, list_box_notice, uint32_t);
CIV3_SHARED_INIT(list_image_defaults, interface_state, list_part_image_defaults, ListPartImageDefaults, {320, 6, 1, 18, 255, {0, -1, -1}, {-1, -1, -1}, {1, 1, 1}, {1, 1, 1}, 3});
CIV3_GLOBAL_PART(list_color_defaults, list_color_defaults, int32_t[13], &(list_image_defaults().native().colors));
CIV3_GLOBAL_PART(unknown_0074cf90, unknown_0074cf90, uint32_t, &(list_image_defaults().native().flags));
CIV3_SHARED(list_live_defaults, interface_state, list_part_live_defaults, ListPartLiveDefaults);
CIV3_GLOBAL_PART(list_font_defaults, list_font_defaults, gaddr<DrawingFont>[3], &(list_live_defaults().native().fonts));
CIV3_SHARED(menu_scroll_arrows, interface_state, menu_scroll_arrows, embed<Sprite>[2]);
CIV3_SHARED_INIT(main_screen_input_disabled, interface_state, keys_off, uint8_t, 1);
CIV3_SHARED_INIT(last_zoom_city, interface_state, zoom_city, int32_t, -1);
CIV3_SHARED(screen_cursor_sprites, interface_state, cursor_sprites, embed<Sprite>[23]);
CIV3_GLOBAL_PART(editor_cursor_images, cursor_images, embed<Sprite>[10], ::civ3::detail::Backing::pointer(screen_cursor_sprites()[12]));
CIV3_GLOBAL_PART(the_city_cursor, city_cursor, Sprite, ::civ3::detail::Backing::pointer(screen_cursor_sprites()[13]));
CIV3_SHARED(cursor_hot_x, interface_state, cursor_hot_x, int32_t[23]);
CIV3_GLOBAL_PART(cursor_images_hot_x, cursor_images_hot_x, int32_t, ::civ3::detail::Backing::pointer(cursor_hot_x()[12]));
CIV3_GLOBAL_PART(city_cursor_x, city_cursor_x, int32_t, ::civ3::detail::Backing::pointer(cursor_hot_x()[13]));
CIV3_SHARED(cursor_hot_y, interface_state, cursor_hot_y, int32_t[23]);
CIV3_GLOBAL_PART(cursor_images_hot_y, cursor_images_hot_y, int32_t, ::civ3::detail::Backing::pointer(cursor_hot_y()[12]));
CIV3_GLOBAL_PART(city_cursor_y, city_cursor_y, int32_t, ::civ3::detail::Backing::pointer(cursor_hot_y()[13]));
CIV3_SHARED(the_main_screen, interface_state, main_screen, MainScreen);
CIV3_GLOBAL_PART(screen_player, screen_player, int32_t, &(the_main_screen().native().screen_player));
CIV3_GLOBAL_PART(scroll_speed, scroll_speed, int32_t, &(the_main_screen().native().scroll_speed));
CIV3_GLOBAL_PART(turn_waiting, turn_waiting, uint8_t, &(the_main_screen().native().turn_waiting));
CIV3_GLOBAL_PART(the_turn_window, turn_window, Window, &(the_main_screen().native().turn_window));
CIV3_GLOBAL_PART(the_main_gui, main_gui, MainGui, &(the_main_screen().native().main_gui.value));
CIV3_GLOBAL_PART(map_view, map_view, MapView, &(the_main_gui().native().navigator.value));
CIV3_GLOBAL_PART(turn_panel_3, turn_panel_3, Form, &(the_main_gui().native().advisors_button));
CIV3_GLOBAL_PART(turn_panel_2, turn_panel_2, Form, &(the_main_gui().native().menu_button));
CIV3_GLOBAL_PART(turn_panel_1, turn_panel_1, Form, &(the_main_gui().native().civilopedia_button));
CIV3_GLOBAL_PART(the_animator, animator, Animator, &(the_main_screen().native().animator.value));
CIV3_GLOBAL_PART(map_redraw, map_redraw, uint8_t, &(the_animator().native().map_redraw));
CIV3_GLOBAL_PART(keep_cursor, keep_cursor, uint8_t, &(the_animator().native().keep_cursor));
CIV3_GLOBAL_PART(animating, animating, uint8_t, &(the_animator().native().animating));
CIV3_GLOBAL_PART(console_record, cnsl, DataIO, &(the_main_screen().native().cnsl));
CIV3_GLOBAL_PART(loading_game, loading, uint8_t, &(the_main_screen().native().loading));
CIV3_SHARED(the_mp_filters, interface_state, mp_filters, MpFilters);
CIV3_SHARED(the_mp_joining, interface_state, mp_connecting, MpJoining);
CIV3_SHARED(gamespy_peer, interface_state, gamespy_peer, uint32_t);
CIV3_SHARED(mp_hotseat_chosen, interface_state, mp_hotseat_chosen, uint8_t);
CIV3_SHARED(mp_email_chosen, interface_state, mp_email_chosen, uint8_t);
CIV3_SHARED(the_mp_lobby, interface_state, mp_lobby, MpLobby);
CIV3_GLOBAL_PART(gamespy_peer_flag, gamespy_peer_flag, uint8_t, &(the_mp_lobby().native().gamespy_tried));
CIV3_GLOBAL_PART(mp_filter_ping, mp_filter_ping, int32_t, &(the_mp_lobby().native().ping_filter));
CIV3_GLOBAL_PART(mp_filter_players, mp_filter_players, uint32_t, &(the_mp_lobby().native().player_filters));
CIV3_GLOBAL_PART(mp_filter_rules, mp_filter_rules, uint32_t, &(the_mp_lobby().native().rules_filters));
CIV3_GLOBAL_PART(mp_filter_states, mp_filter_states, uint32_t, &(the_mp_lobby().native().state_filters));
CIV3_GLOBAL_PART(mp_filter_types, mp_filter_types, uint32_t, &(the_mp_lobby().native().type_filters));
CIV3_SHARED(the_mp_waiting, interface_state, mp_wait_dialog, MpWaiting);
CIV3_SHARED_INIT(player_setup_leader_era, interface_state, player_setup_leader_era, int32_t, -1);
CIV3_SHARED_INIT(player_setup_leader_mood, interface_state, player_setup_leader_mood, int32_t, 90);
CIV3_SHARED(script_path, interface_state, script_path, FixedString<0x50>);
CIV3_SHARED(popup_button_fonts, interface_state, popup_button_fonts, gaddr<DrawingFont>[3]);
CIV3_SHARED(popup_fonts, interface_state, popup_fonts, gaddr<DrawingFont>[4]);
CIV3_SHARED(popup_depth_reset, interface_state, popup_depth_reset, uint32_t);
CIV3_SHARED_INIT(popup_owner_size, interface_state, popup_owner_size, uint32_t[2], {100, 100});
CIV3_SHARED(popup_owner, interface_state, popup_owner, PopupOwner);
CIV3_SHARED(popup_cancel_label, interface_state, popup_cancel_label, gaddr<int8_t>);
CIV3_SHARED(popup_ok_label, interface_state, popup_ok_label, gaddr<int8_t>);
CIV3_SHARED_INIT(popup_defaults, interface_state, popup_defaults, PopupDefaults, {{1, 1, 255},
                  {0, -1, -1, -1},
                  {-1, -1, -1, -1},
                  {1, 1, 1, 1},
                  {1, 1, 1, 1},
                  {{{0, {0, 0, 0}}}, {{0xff, {0xff, 0xff, 0xff}}}, {{0xff, {0xff, 0xff, 0xff}}}},
                  {-1, -1, -1},
                  {1, 1, 1},
                  {1, 1, 1},
                  {{0xf7, {0, 0, 0}}},
                  {7, 248, 2}});
CIV3_SHARED(region_tip_font, interface_state, region_tip_font, gaddr<DrawingFont>);
CIV3_SHARED(the_replay_screen, interface_state, replay_screen, ReplayScreen);
CIV3_SHARED(the_citizen_art, interface_state, citizen_art, CitizenArt);
CIV3_GLOBAL_PART(unhappiness_cause_names, unhappiness_cause_names, FixedString<0x104>[City::unhappy_causes], &(the_citizen_art().native().unhappiness_reasons));
CIV3_SHARED_INIT(the_scroll_bar_image_defaults, interface_state, scroll_bar_image_defaults, ScrollBarImageDefaults, {2, 0xffffffffu, 250, -1, 100, 247, 247, {7, 2, 255, 248}});
CIV3_SHARED(scroll_bar_keyed, interface_state, scroll_bar_keyed, uint32_t);
CIV3_SHARED(the_scroll_bar_live_defaults, interface_state, scroll_bar_live_defaults, ScrollBarLiveDefaults);
CIV3_SHARED(scroll_arrow_sprites, interface_state, scroll_arrow_sprites, embed<Sprite>[12]);
CIV3_SHARED(small_scroll_arrow_sprites, interface_state, small_scroll_arrow_sprites, embed<Sprite>[12]);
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
CIV3_GLOBAL_PART(the_map_renderer, map_renderer, MapRenderer, &(the_scenario().native().map.value.renderer.value));
CIV3_GLOBAL_PART(clean_map_bits, clean_map_bits, uint32_t, &(the_map_renderer().native().flags));
CIV3_GLOBAL_PART(map_city_shown, map_city_shown, gaddr<City>, &(the_map_renderer().native().city));
CIV3_GLOBAL_PART(grid_shown, map_grid_shown, int32_t, &(the_map_renderer().native().grid));
CIV3_GLOBAL_PART(map_range, map_range, int32_t, &(the_map_renderer().native().range));
CIV3_GLOBAL_PART(map_range_shown, map_range_shown, int32_t, &(the_map_renderer().native().range_shown));
CIV3_GLOBAL_PART(map_range_x, map_range_x, int32_t, &(the_map_renderer().native().range_x));
CIV3_GLOBAL_PART(map_range_y, map_range_y, int32_t, &(the_map_renderer().native().range_y));
CIV3_GLOBAL_PART(screen_map_rect, map_screen_rect, UiRect, &(the_map_renderer().native().area_left));
// Initial values that point at other globals.
CIV3_SHARED(stealth_target_popup, interface_state, stealth_target_popup, GamePopup);
CIV3_SHARED(telepad_popup, interface_state, telepad_popup, GamePopup);
CIV3_SHARED(unit_selection_popup, interface_state, popup, GamePopup);
CIV3_SHARED(the_demographics, interface_state, demographics, Demographics);
CIV3_SHARED(the_governor, interface_state, governor, Governor);
CIV3_GLOBAL_PART(governor_city, governor_city, int32_t, &(the_governor().native().city));
CIV3_SHARED(the_victory_status, interface_state, victory_status, VictoryStatus);
CIV3_SHARED(the_palace_view, interface_state, palace_view, PalaceView);

} // namespace civ3

namespace civ3::ui {

CIV3_SHARED(the_culture_advisor, interface_state, culture_advisor, CultureAdvisor);
CIV3_SHARED(the_foreign_advisor, interface_state, foreign_advisor, ForeignAdvisor);
CIV3_GLOBAL_PART(faxx_record, faxx, DataIO, &(ui::the_foreign_advisor().native().record));
CIV3_SHARED(the_military_advisor, interface_state, military_advisor, MilitaryAdvisor);
CIV3_SHARED_INIT(button_text_colors, interface_state, button_text_colors, int32_t[3], {0, -1, -1});
CIV3_SHARED_INIT(button_shadow_colors, interface_state, button_shadow_colors, int32_t[3], {-1, -1, -1});
CIV3_SHARED_INIT(button_shadow_dx, interface_state, button_shadow_dx, int32_t[3], {1, 1, 1});
CIV3_SHARED_INIT(button_shadow_dy, interface_state, button_shadow_dy, int32_t[3], {1, 1, 1});
CIV3_SHARED(button_fonts, interface_state, button_fonts, gaddr<DrawingFont>[3]);
CIV3_SHARED(the_game_menu, interface_state, game_menu, GameMenu);
CIV3_SHARED(popup_choices_top, interface_state, popup_choices_top, int32_t);
CIV3_SHARED(popup_choices_left, interface_state, popup_choices_left, int32_t);
CIV3_SHARED(popup_style, interface_state, popup_style, uint32_t);
CIV3_SHARED(popup_choices_hidden, interface_state, popup_choices_hidden, uint8_t[0x118]);
CIV3_SHARED(popup_button_art, interface_state, popup_button_art, ButtonArt);
CIV3_SHARED(popup_text_margins, interface_state, popup_text_margins, int32_t[4]);
CIV3_SHARED_INIT(popup_text_flags, interface_state, popup_text_flags, uint32_t[2], {10, 4});
CIV3_SHARED(popup_13dc, interface_state, popup_13dc, gaddr<Surface>[3]);
CIV3_SHARED(popup_button_settings, interface_state, popup_button_settings, int32_t[2]);
CIV3_SHARED(popup_parent, interface_state, popup_parent, gaddr<Window>);
CIV3_SHARED(popup_button_images, interface_state, popup_button_images, gaddr<Sprite>[2][3]);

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
	constexpr int32_t count = decltype(lot_table())::count;
	// The last layout's neighbours continue through the zero word at
	// 0x00683bac into the art shapes. The layers precede the first layout.
	if (i >= count) return i == count ? 0 : art_shapes()[i - count - 1].get();
	if (i < 0) return i == -1 ? 0 : lot_layers()[decltype(lot_layers())::count + i + 1].get();
	return lot_table()[i].get();
}
inline int32_t lot(AerialView self, int32_t row, int32_t column) {
	return lot(self.layout(), row, column);
}

// The pass (0 to 2) that draws a lot, by row and column of every layout.
inline int32_t lot_layer(int32_t row, int32_t column) {
	return lot_layers()[row * AerialView::columns + column].get();
}

// A corner's place on the screen, by row and column of the roads' grid
// (14 rows of 18), which is a lot's too: a lot is drawn at its top left
// corner's place.
inline int32_t corner_x(int32_t row, int32_t column) {
	return grid_x()[row * 18 + column].get();
}

inline int32_t corner_y(int32_t row, int32_t column) {
	return grid_y()[row * 18 + column].get();
}

// The shape of a building's art (aerial_view_art_of's: -0xb to 0x4e, the
// table's first entries lying before it, in the layouts'): the lots it
// takes from its own, 0 the lot alone, 1 and 2 one and two more across, 3
// one more down, 4 two by two, 5 two more down.
inline int32_t shape_of_art(int32_t art) {
	// Art -11 through -2 selects one of the final ten lots.
	if (art < 0) return art == -1 ? 0 : lot_table()[decltype(lot_table())::count + art + 1].get();
	return art_shapes()[art].get();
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
CIV3_GLOBAL_PART(mp_session_joining, mp_session_joining, uint8_t, &(the_mp_session().native().session_joining));
CIV3_GLOBAL_PART(mp_session_name, mp_session_name, FixedString<0x104>, &(the_mp_session().native().session_name));
CIV3_GLOBAL_PART(mp_session_name_flag, mp_session_name_flag, uint32_t, &(the_mp_session().native().session_name_flag));

} // namespace civ3

namespace civ3::ui {


} // namespace civ3::ui

namespace civ3 {

// Initial values that point at other globals.
CIV3_SHARED_INIT(check_box_marks, interface_state, check_box_images, gaddr<Sprite>[3], {global_ptr<&engine::engine_check_box_sprites>(),
                  global_ptr<&engine::engine_check_box_sprites>().plus(1),
                  global_ptr<&engine::engine_check_box_sprites>().plus(2)});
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
CIV3_SHARED_INIT(window_frame_initial, interface_state, window_frame_initial, gaddr<Sprite>[11], {global_ptr<&art_assets::popup_border_top_left>(), global_ptr<&art_assets::popup_border_top_right>(),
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
