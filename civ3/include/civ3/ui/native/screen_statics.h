#pragma once

#include "civ3/ui/wonder_splash.h"

#include "civ3/ui/game_popup.h"
#include "civ3/game/tutorial.h"

#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"
#include "civ3/ui/credits.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/replay_screen.h"

#include "civ3/ui/context_menu.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/victory_status.h"

namespace civ3::ui {

struct RightClickMenuLayout {
	embed<ContextMenu> menu;
	int32_t first_visible;
	int32_t direction;
	uint8_t split;
	uint8_t pad0[3];
	int32_t last;
	int32_t first;
	int32_t page_size;
	uint8_t arrow_shown;
};
// Original RightClickMenuLayout.first_visible = 0x21b4.
// Original RightClickMenuLayout.split = 0x21bc.
// Original RightClickMenuLayout.page_size = 0x21c8.
struct RightClickMenu : View<RightClickMenu, RightClickMenuLayout> {
	using View::View;
	CIV3_FIELDS(menu, first_visible, direction, split, last, first, page_size, arrow_shown)
};

struct UnusedFormLayout {
	embed<Form> form;
	uint8_t pad0[0xc];
	embed<Sprite> sprite;
};
// Original UnusedFormLayout.sprite = 0x580.
struct UnusedForm : View<UnusedForm, UnusedFormLayout> {
	using View::View;
	CIV3_FIELDS(form, sprite)
};

struct TileInfoLayout {
	embed<Form> form;
	embed<Sprite> sprite;
	embed<Button> button;
};
// Original TileInfoLayout.sprite = 0x574.
// Original TileInfoLayout.button = 0x5a0.
struct TileInfo : View<TileInfo, TileInfoLayout> {
	using View::View;
	CIV3_FIELDS(form, sprite, button)
};

using WonderMovie = civ3::WonderSplash;

uint32_t civilopedia_initialize(rc::Cpu& c);
void civilopedia_destroy(rc::Cpu& c);
uint32_t civilopedia_covers_initialize(rc::Cpu& c);
uint32_t civilopedia_covers_destroy(rc::Cpu& c);
uint32_t advisors_initialize(rc::Cpu& c);
void advisors_destroy(rc::Cpu& c);
uint32_t campaign_screen_initialize(rc::Cpu& c);
uint32_t main_screen_initialize(rc::Cpu& c);
uint32_t menu_unit_items_initialize(rc::Cpu& c);
uint32_t credits_initialize(rc::Cpu& c);
uint32_t culture_advisor_initialize(rc::Cpu& c);
uint32_t demographics_initialize(rc::Cpu& c);
uint32_t domestic_advisor_initialize(rc::Cpu& c);
uint32_t era_splash_initialize(rc::Cpu& c);
uint32_t espionage_screen_initialize(rc::Cpu& c);
uint32_t unused_form_initialize(rc::Cpu& c);
uint32_t foreign_advisor_initialize(rc::Cpu& c);
uint32_t game_menu_initialize(rc::Cpu& c);
uint32_t military_advisor_initialize(rc::Cpu& c);
uint32_t palace_view_initialize(rc::Cpu& c);
uint32_t replay_screen_initialize(rc::Cpu& c);
uint32_t science_advisor_initialize(rc::Cpu& c);
uint32_t spaceship_screen_initialize(rc::Cpu& c);
uint32_t tile_info_initialize(rc::Cpu& c);
uint32_t trade_advisor_initialize(rc::Cpu& c);
uint32_t tutorial_initialize(rc::Cpu& c);
uint32_t wonder_movie_initialize(rc::Cpu& c);
uint32_t wonders_screen_initialize(rc::Cpu& c);
civ3::Credits credits_construct(rc::Cpu& c, civ3::Credits credits);
civ3::ReplayScreen replay_screen_construct(rc::Cpu& c, civ3::ReplayScreen screen);
VictoryStatusPicker victory_status_picker_construct(rc::Cpu& c, VictoryStatusPicker self);
VictoryStatus victory_status_construct(rc::Cpu& c, VictoryStatus self);
uint32_t campaign_screen_destroy(rc::Cpu& c);
uint32_t credits_destroy(rc::Cpu& c);
uint32_t espionage_screen_destroy(rc::Cpu& c);
uint32_t game_menu_destroy(rc::Cpu& c);
uint32_t replay_screen_destroy(rc::Cpu& c);
uint32_t popup_form_destroy(rc::Cpu& c);
uint32_t notice_popup_destroy(rc::Cpu& c);
uint32_t culture_advisor_destroy(rc::Cpu& c);
uint32_t demographics_destroy(rc::Cpu& c);
uint32_t domestic_advisor_destroy(rc::Cpu& c);
uint32_t era_splash_destroy(rc::Cpu& c);
uint32_t unused_form_destroy(rc::Cpu& c);
uint32_t foreign_advisor_destroy(rc::Cpu& c);
uint32_t military_advisor_destroy(rc::Cpu& c);
uint32_t science_advisor_destroy(rc::Cpu& c);
uint32_t spaceship_screen_destroy(rc::Cpu& c);
uint32_t tech_tree_static_destruct(rc::Cpu& c);
uint32_t tile_info_destroy(rc::Cpu& c);
uint32_t trade_advisor_destroy(rc::Cpu& c);
uint32_t tutorial_destroy(rc::Cpu& c);
uint32_t wonder_movie_destroy(rc::Cpu& c);
uint32_t wonders_screen_destroy(rc::Cpu& c);
uint32_t popup_form_initialize(rc::Cpu& c);
uint32_t unused_game_popup_a_initialize(rc::Cpu& c);
uint32_t unused_game_popup_b_initialize(rc::Cpu& c);
uint32_t stealth_target_popup_initialize(rc::Cpu& c);
uint32_t telepad_popup_initialize(rc::Cpu& c);
uint32_t popup_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_21_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_20_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_19_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_18_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_17_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_16_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_15_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_14_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_13_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_12_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_11_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_10_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_9_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_8_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_7_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_6_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_5_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_4_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_3_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_2_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_1_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_0_initialize(rc::Cpu& c);
uint32_t unused_popup_sprite_0_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_1_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_2_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_3_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_4_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_5_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_6_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_7_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_8_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_9_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_10_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_11_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_12_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_13_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_14_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_15_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_16_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_17_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_18_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_19_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_20_destroy(rc::Cpu& c);
uint32_t unused_popup_sprite_21_destroy(rc::Cpu& c);
uint32_t scenario_pane_middle_initialize(rc::Cpu& c);
uint32_t scenario_pane_middle_destroy(rc::Cpu& c);
uint32_t scenario_background_initialize(rc::Cpu& c);
uint32_t scenario_background_destroy(rc::Cpu& c);
uint32_t scenario_pane_bottom_initialize(rc::Cpu& c);
uint32_t scenario_pane_bottom_destroy(rc::Cpu& c);
uint32_t scenario_pane_bottom_left_initialize(rc::Cpu& c);
uint32_t scenario_pane_bottom_left_destroy(rc::Cpu& c);
uint32_t scenario_pane_bottom_right_initialize(rc::Cpu& c);
uint32_t scenario_pane_bottom_right_destroy(rc::Cpu& c);
uint32_t scenario_pane_left_initialize(rc::Cpu& c);
uint32_t scenario_pane_left_destroy(rc::Cpu& c);
uint32_t scenario_pane_right_initialize(rc::Cpu& c);
uint32_t scenario_pane_right_destroy(rc::Cpu& c);
uint32_t scenario_pane_top_initialize(rc::Cpu& c);
uint32_t scenario_pane_top_destroy(rc::Cpu& c);
uint32_t scenario_pane_top_left_initialize(rc::Cpu& c);
uint32_t scenario_pane_top_left_destroy(rc::Cpu& c);
uint32_t scenario_pane_top_right_initialize(rc::Cpu& c);
uint32_t scenario_pane_top_right_destroy(rc::Cpu& c);
uint32_t scenario_icon_bic_initialize(rc::Cpu& c);
uint32_t scenario_icon_bic_destroy(rc::Cpu& c);
uint32_t scenario_icon_bix_initialize(rc::Cpu& c);
uint32_t scenario_icon_bix_destroy(rc::Cpu& c);
uint32_t scenario_icon_file_initialize(rc::Cpu& c);
uint32_t scenario_icon_file_destroy(rc::Cpu& c);
uint32_t scenario_list_bic_initialize(rc::Cpu& c);
Word scenario_list_bic_destroy(rc::Cpu& c);
uint32_t scenario_list_bix_initialize(rc::Cpu& c);
Word scenario_list_bix_destroy(rc::Cpu& c);
uint32_t scenario_list_biq_initialize(rc::Cpu& c);
Word scenario_list_biq_destroy(rc::Cpu& c);
uint32_t right_click_menu_initialize(rc::Cpu& c);
uint32_t right_click_menu_destroy(rc::Cpu& c);
civ3::NoticePopup notice_popup_construct(rc::Cpu& c, civ3::NoticePopup popup);
uint32_t notice_popup_initialize(rc::Cpu& c);
civ3::HistoryBook history_book_construct(rc::Cpu& c, civ3::HistoryBook book);
void history_book_entry_destruct(rc::Cpu& c, civ3::HistoryBookEntry entry);
void history_book_destruct(rc::Cpu& c, civ3::HistoryBook book);
uint32_t history_book_initialize(rc::Cpu& c);
uint32_t history_book_destroy(rc::Cpu& c);
civ3::HallOfFame hall_of_fame_construct(rc::Cpu& c, civ3::HallOfFame hof);
uint32_t hall_of_fame_destruct(rc::Cpu& c, civ3::HallOfFame hof);
uint32_t hall_of_fame_initialize(rc::Cpu& c);
uint32_t hall_of_fame_destroy(rc::Cpu& c);
uint32_t diplomacy_form_initialize(rc::Cpu& c);
uint32_t diplomacy_form_destroy(rc::Cpu& c);
UnusedForm unused_form_construct(rc::Cpu& c, UnusedForm self);
uint32_t unused_form_draw(rc::Cpu& c, UnusedForm self);
uint32_t unused_form_destruct(rc::Cpu& c, UnusedForm self);
TileInfo tile_info_construct(rc::Cpu& c, TileInfo self);
uint32_t tile_info_destruct(rc::Cpu& c, TileInfo self);
WonderMovie wonder_movie_construct(rc::Cpu& c, WonderMovie self);
uint32_t wonder_movie_destruct(rc::Cpu& c, WonderMovie self);
civ3::Tutorial tutorial_construct(rc::Cpu& c, civ3::Tutorial self);
uint32_t tutorial_destruct(rc::Cpu& c, civ3::Tutorial self);
RightClickMenu right_click_menu_construct(rc::Cpu& c, RightClickMenu menu);
uint32_t tutorial_popup_destruct(rc::Cpu& c, civ3::GamePopup self);

UnusedForm unused_form_delete(rc::Cpu& c, UnusedForm self, uint32_t flags);
UnusedForm unused_form_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags);
TileInfo tile_info_delete(rc::Cpu& c, TileInfo self, uint32_t flags);
TileInfo tile_info_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags);
WonderMovie wonder_movie_delete(rc::Cpu& c, WonderMovie self, uint32_t flags);
WonderMovie wonder_movie_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags);
HistoryBook history_book_delete(rc::Cpu& c, HistoryBook self, uint32_t flags);
HistoryBook history_book_surface_delete(rc::Cpu& c, civ3::Surface surface, uint32_t flags);
HallOfFame hall_of_fame_delete(rc::Cpu& c, HallOfFame self, uint32_t flags);
HallOfFame hall_of_fame_delete_from_surface(rc::Cpu& c, civ3::Surface surface, uint32_t flags);
HistoryBookEntry history_book_entry_construct(rc::Cpu&, HistoryBookEntry entry);
void right_click_menu_destruct(rc::Cpu& c, civ3::ContextMenu menu);
void tile_info_click(rc::Cpu& c, TileInfo self, int32_t, int32_t);
uint32_t tile_info_command(rc::Cpu& c, TileInfo self, int32_t command);
uint32_t tile_info_key_down(rc::Cpu& c, TileInfo self, uint32_t, uint32_t key);
civ3::Tutorial tutorial_delete(rc::Cpu& c, Tutorial self, uint32_t flags);
civ3::GamePopup tutorial_popup_delete(rc::Cpu& c, GamePopup self, uint32_t flags);
} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::civilopedia_initialize, civilopedia_initialize);
CIV3_NATIVE(cdecl, civ3::ui::civilopedia_destroy, civilopedia_destroy);
CIV3_NATIVE(cdecl, civ3::ui::civilopedia_covers_initialize, civilopedia_covers_initialize);
CIV3_NATIVE(cdecl, civ3::ui::civilopedia_covers_destroy, civilopedia_covers_destroy);
CIV3_NATIVE(cdecl, civ3::ui::advisors_initialize, advisors_initialize);
CIV3_NATIVE(cdecl, civ3::ui::advisors_destroy, advisors_destroy);
CIV3_NATIVE(cdecl, civ3::ui::campaign_screen_initialize, campaign_screen_initialize);
CIV3_NATIVE(cdecl, civ3::ui::main_screen_initialize, main_screen_initialize);
CIV3_NATIVE(cdecl, civ3::ui::menu_unit_items_initialize, menu_unit_items_initialize);
CIV3_NATIVE(cdecl, civ3::ui::credits_initialize, credits_initialize);
CIV3_NATIVE(cdecl, civ3::ui::culture_advisor_initialize, culture_advisor_initialize);
CIV3_NATIVE(cdecl, civ3::ui::demographics_initialize, demographics_initialize);
CIV3_NATIVE(cdecl, civ3::ui::domestic_advisor_initialize, domestic_advisor_initialize);
CIV3_NATIVE(cdecl, civ3::ui::era_splash_initialize, era_splash_initialize);
CIV3_NATIVE(cdecl, civ3::ui::espionage_screen_initialize, espionage_screen_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_form_initialize, unused_form_initialize);
CIV3_NATIVE(cdecl, civ3::ui::foreign_advisor_initialize, foreign_advisor_initialize);
CIV3_NATIVE(cdecl, civ3::ui::game_menu_initialize, game_menu_initialize);
CIV3_NATIVE(cdecl, civ3::ui::military_advisor_initialize, military_advisor_initialize);
CIV3_NATIVE(cdecl, civ3::ui::palace_view_initialize, palace_view_initialize);
CIV3_NATIVE(cdecl, civ3::ui::replay_screen_initialize, replay_screen_initialize);
CIV3_NATIVE(cdecl, civ3::ui::science_advisor_initialize, science_advisor_initialize);
CIV3_NATIVE(cdecl, civ3::ui::spaceship_screen_initialize, spaceship_screen_initialize);
CIV3_NATIVE(cdecl, civ3::ui::tile_info_initialize, tile_info_initialize);
CIV3_NATIVE(cdecl, civ3::ui::trade_advisor_initialize, trade_advisor_initialize);
CIV3_NATIVE(cdecl, civ3::ui::tutorial_initialize, tutorial_initialize);
CIV3_NATIVE(cdecl, civ3::ui::wonder_movie_initialize, wonder_movie_initialize);
CIV3_NATIVE(cdecl, civ3::ui::wonders_screen_initialize, wonders_screen_initialize);
CIV3_NATIVE(thiscall, civ3::ui::credits_construct, credits_construct);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_construct, replay_screen_construct);
CIV3_NATIVE(thiscall, civ3::ui::victory_status_picker_construct, victory_status_picker_construct);
CIV3_NATIVE(thiscall, civ3::ui::victory_status_construct, victory_status_construct);
CIV3_NATIVE(cdecl, civ3::ui::campaign_screen_destroy, campaign_screen_destroy);
CIV3_NATIVE(cdecl, civ3::ui::credits_destroy, credits_destroy);
CIV3_NATIVE(cdecl, civ3::ui::espionage_screen_destroy, espionage_screen_destroy);
CIV3_NATIVE(cdecl, civ3::ui::game_menu_destroy, game_menu_destroy);
CIV3_NATIVE(cdecl, civ3::ui::replay_screen_destroy, replay_screen_destroy);
CIV3_NATIVE(cdecl, civ3::ui::popup_form_destroy, popup_form_destroy);
CIV3_NATIVE(cdecl, civ3::ui::notice_popup_destroy, notice_popup_destroy);
CIV3_NATIVE(cdecl, civ3::ui::culture_advisor_destroy, culture_advisor_destroy);
CIV3_NATIVE(cdecl, civ3::ui::demographics_destroy, demographics_destroy);
CIV3_NATIVE(cdecl, civ3::ui::domestic_advisor_destroy, domestic_advisor_destroy);
CIV3_NATIVE(cdecl, civ3::ui::era_splash_destroy, era_splash_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_form_destroy, unused_form_destroy);
CIV3_NATIVE(cdecl, civ3::ui::foreign_advisor_destroy, foreign_advisor_destroy);
CIV3_NATIVE(cdecl, civ3::ui::military_advisor_destroy, military_advisor_destroy);
CIV3_NATIVE(cdecl, civ3::ui::science_advisor_destroy, science_advisor_destroy);
CIV3_NATIVE(cdecl, civ3::ui::spaceship_screen_destroy, spaceship_screen_destroy);
CIV3_NATIVE(cdecl, civ3::ui::tech_tree_static_destruct, tech_tree_static_destruct);
CIV3_NATIVE(cdecl, civ3::ui::tile_info_destroy, tile_info_destroy);
CIV3_NATIVE(cdecl, civ3::ui::trade_advisor_destroy, trade_advisor_destroy);
CIV3_NATIVE(cdecl, civ3::ui::tutorial_destroy, tutorial_destroy);
CIV3_NATIVE(cdecl, civ3::ui::wonder_movie_destroy, wonder_movie_destroy);
CIV3_NATIVE(cdecl, civ3::ui::wonders_screen_destroy, wonders_screen_destroy);
CIV3_NATIVE(cdecl, civ3::ui::popup_form_initialize, popup_form_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_game_popup_a_initialize, unused_game_popup_a_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_game_popup_b_initialize, unused_game_popup_b_initialize);
CIV3_NATIVE(cdecl, civ3::ui::stealth_target_popup_initialize, stealth_target_popup_initialize);
CIV3_NATIVE(cdecl, civ3::ui::telepad_popup_initialize, telepad_popup_initialize);
CIV3_NATIVE(cdecl, civ3::ui::popup_initialize, popup_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_21_initialize, unused_popup_sprite_21_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_20_initialize, unused_popup_sprite_20_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_19_initialize, unused_popup_sprite_19_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_18_initialize, unused_popup_sprite_18_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_17_initialize, unused_popup_sprite_17_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_16_initialize, unused_popup_sprite_16_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_15_initialize, unused_popup_sprite_15_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_14_initialize, unused_popup_sprite_14_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_13_initialize, unused_popup_sprite_13_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_12_initialize, unused_popup_sprite_12_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_11_initialize, unused_popup_sprite_11_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_10_initialize, unused_popup_sprite_10_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_9_initialize, unused_popup_sprite_9_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_8_initialize, unused_popup_sprite_8_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_7_initialize, unused_popup_sprite_7_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_6_initialize, unused_popup_sprite_6_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_5_initialize, unused_popup_sprite_5_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_4_initialize, unused_popup_sprite_4_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_3_initialize, unused_popup_sprite_3_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_2_initialize, unused_popup_sprite_2_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_1_initialize, unused_popup_sprite_1_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_0_initialize, unused_popup_sprite_0_initialize);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_0_destroy, unused_popup_sprite_0_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_1_destroy, unused_popup_sprite_1_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_2_destroy, unused_popup_sprite_2_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_3_destroy, unused_popup_sprite_3_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_4_destroy, unused_popup_sprite_4_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_5_destroy, unused_popup_sprite_5_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_6_destroy, unused_popup_sprite_6_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_7_destroy, unused_popup_sprite_7_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_8_destroy, unused_popup_sprite_8_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_9_destroy, unused_popup_sprite_9_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_10_destroy, unused_popup_sprite_10_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_11_destroy, unused_popup_sprite_11_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_12_destroy, unused_popup_sprite_12_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_13_destroy, unused_popup_sprite_13_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_14_destroy, unused_popup_sprite_14_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_15_destroy, unused_popup_sprite_15_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_16_destroy, unused_popup_sprite_16_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_17_destroy, unused_popup_sprite_17_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_18_destroy, unused_popup_sprite_18_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_19_destroy, unused_popup_sprite_19_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_20_destroy, unused_popup_sprite_20_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_popup_sprite_21_destroy, unused_popup_sprite_21_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_middle_initialize, scenario_pane_middle_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_middle_destroy, scenario_pane_middle_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_background_initialize, scenario_background_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_background_destroy, scenario_background_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_bottom_initialize, scenario_pane_bottom_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_bottom_destroy, scenario_pane_bottom_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_bottom_left_initialize, scenario_pane_bottom_left_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_bottom_left_destroy, scenario_pane_bottom_left_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_bottom_right_initialize, scenario_pane_bottom_right_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_bottom_right_destroy, scenario_pane_bottom_right_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_left_initialize, scenario_pane_left_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_left_destroy, scenario_pane_left_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_right_initialize, scenario_pane_right_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_right_destroy, scenario_pane_right_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_top_initialize, scenario_pane_top_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_top_destroy, scenario_pane_top_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_top_left_initialize, scenario_pane_top_left_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_top_left_destroy, scenario_pane_top_left_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_top_right_initialize, scenario_pane_top_right_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_pane_top_right_destroy, scenario_pane_top_right_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_icon_bic_initialize, scenario_icon_bic_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_icon_bic_destroy, scenario_icon_bic_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_icon_bix_initialize, scenario_icon_bix_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_icon_bix_destroy, scenario_icon_bix_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_icon_file_initialize, scenario_icon_file_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_icon_file_destroy, scenario_icon_file_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_list_bic_initialize, scenario_list_bic_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_list_bic_destroy, scenario_list_bic_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_list_bix_initialize, scenario_list_bix_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_list_bix_destroy, scenario_list_bix_destroy);
CIV3_NATIVE(cdecl, civ3::ui::scenario_list_biq_initialize, scenario_list_biq_initialize);
CIV3_NATIVE(cdecl, civ3::ui::scenario_list_biq_destroy, scenario_list_biq_destroy);
CIV3_NATIVE(cdecl, civ3::ui::right_click_menu_initialize, right_click_menu_initialize);
CIV3_NATIVE(cdecl, civ3::ui::right_click_menu_destroy, right_click_menu_destroy);
CIV3_NATIVE(thiscall, civ3::ui::notice_popup_construct, notice_popup_construct);
CIV3_NATIVE(cdecl, civ3::ui::notice_popup_initialize, notice_popup_initialize);
CIV3_NATIVE(thiscall, civ3::ui::history_book_construct, history_book_construct);
CIV3_NATIVE(thiscall, civ3::ui::history_book_entry_destruct, history_book_entry_destruct);
CIV3_NATIVE(thiscall, civ3::ui::history_book_destruct, history_book_destruct);
CIV3_NATIVE(cdecl, civ3::ui::history_book_initialize, history_book_initialize);
CIV3_NATIVE(cdecl, civ3::ui::history_book_destroy, history_book_destroy);
CIV3_NATIVE(thiscall, civ3::ui::hall_of_fame_construct, hall_of_fame_construct);
CIV3_NATIVE(thiscall, civ3::ui::hall_of_fame_destruct, hall_of_fame_destruct);
CIV3_NATIVE(cdecl, civ3::ui::hall_of_fame_initialize, hall_of_fame_initialize);
CIV3_NATIVE(cdecl, civ3::ui::hall_of_fame_destroy, hall_of_fame_destroy);
CIV3_NATIVE(cdecl, civ3::ui::diplomacy_form_initialize, diplomacy_form_initialize);
CIV3_NATIVE(cdecl, civ3::ui::diplomacy_form_destroy, diplomacy_form_destroy);
CIV3_NATIVE(thiscall, civ3::ui::unused_form_construct, unused_form_construct);
CIV3_NATIVE(thiscall, civ3::ui::unused_form_draw, unused_form_draw);
CIV3_NATIVE(thiscall, civ3::ui::unused_form_destruct, unused_form_destruct);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_construct, tile_info_construct);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_destruct, tile_info_destruct);
CIV3_NATIVE(thiscall, civ3::ui::wonder_movie_construct, wonder_movie_construct);
CIV3_NATIVE(thiscall, civ3::ui::wonder_movie_destruct, wonder_movie_destruct);
CIV3_NATIVE(thiscall, civ3::ui::tutorial_construct, tutorial_construct);
CIV3_NATIVE(thiscall, civ3::ui::tutorial_destruct, tutorial_destruct);
CIV3_NATIVE(thiscall, civ3::ui::right_click_menu_construct, right_click_menu_construct);
CIV3_NATIVE(thiscall, civ3::ui::tutorial_popup_destruct, tutorial_popup_destruct);
CIV3_NATIVE(thiscall, civ3::ui::unused_form_delete, unused_form_delete);
CIV3_NATIVE(thiscall, civ3::ui::unused_form_delete_from_surface, unused_form_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_delete, tile_info_delete);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_delete_from_surface, tile_info_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::wonder_movie_delete, wonder_movie_delete);
CIV3_NATIVE(thiscall, civ3::ui::wonder_movie_delete_from_surface, wonder_movie_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::history_book_delete, history_book_delete);
CIV3_NATIVE(thiscall, civ3::ui::history_book_surface_delete, history_book_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::hall_of_fame_delete, hall_of_fame_delete);
CIV3_NATIVE(thiscall, civ3::ui::hall_of_fame_delete_from_surface, hall_of_fame_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::history_book_entry_construct, history_book_entry_construct);
CIV3_NATIVE(thiscall, civ3::ui::right_click_menu_destruct, right_click_menu_destruct);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_click, tile_info_click);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_command, tile_info_command);
CIV3_NATIVE(thiscall, civ3::ui::tile_info_key_down, tile_info_key_down);
CIV3_NATIVE(thiscall, civ3::ui::tutorial_delete, tutorial_delete);
CIV3_NATIVE(thiscall, civ3::ui::tutorial_popup_delete, tutorial_popup_delete);
