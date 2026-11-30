#pragma once

#include "civ3/ui/wonder_splash.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/hall_of_fame_screen.h"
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

struct RightClickMenu : ContextMenu {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	void delete_owned(uint32_t) override;
	int32_t first_visible;
	int32_t direction;
	uint8_t split;
	uint8_t pad0[3];
	int32_t last;
	int32_t first;
	int32_t page_size;
	uint8_t arrow_shown;
	CIV3_FIELDS(first_visible, direction, split, last, first, page_size, arrow_shown)
};

struct UnusedForm : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	void menu_to_screen(int32_t*, int32_t*) override;
	void advisor_screen_made() override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	void delete_owned(uint32_t) override;
	uint8_t pad0[0xc];
	Sprite sprite;
	CIV3_FIELDS(sprite)
};

struct TileInfo : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void right_down(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	Sprite background;
	Button close_button;
	CIV3_FIELDS(background, close_button)
};

using WonderMovie = civ3::WonderSplash;

uint32_t civilopedia_initialize();
void civilopedia_destroy();
uint32_t civilopedia_covers_initialize();
uint32_t civilopedia_covers_destroy();
uint32_t advisors_initialize();
void advisors_destroy();
uint32_t campaign_screen_initialize();
uint32_t main_screen_initialize();
uint32_t menu_unit_items_initialize();
uint32_t credits_initialize();
uint32_t culture_advisor_initialize();
uint32_t demographics_initialize();
uint32_t domestic_advisor_initialize();
uint32_t era_splash_initialize();
uint32_t espionage_screen_initialize();
uint32_t unused_form_initialize();
uint32_t foreign_advisor_initialize();
uint32_t game_menu_initialize();
uint32_t military_advisor_initialize();
uint32_t palace_view_initialize();
uint32_t replay_screen_initialize();
uint32_t science_advisor_initialize();
uint32_t spaceship_screen_initialize();
uint32_t tile_info_initialize();
uint32_t trade_advisor_initialize();
uint32_t tutorial_initialize();
uint32_t wonder_movie_initialize();
uint32_t wonders_screen_initialize();
civ3::Credits* credits_construct(civ3::Credits* credits);
civ3::ReplayScreen* replay_screen_construct(civ3::ReplayScreen* screen);
VictoryStatusPicker* victory_status_picker_construct(VictoryStatusPicker* self);
VictoryStatus* victory_status_construct(VictoryStatus* self);
uint32_t campaign_screen_destroy();
uint32_t credits_destroy();
uint32_t espionage_screen_destroy();
uint32_t game_menu_destroy();
uint32_t replay_screen_destroy();
uint32_t popup_form_destroy();
uint32_t notice_popup_destroy();
uint32_t culture_advisor_destroy();
uint32_t demographics_destroy();
uint32_t domestic_advisor_destroy();
uint32_t era_splash_destroy();
uint32_t unused_form_destroy();
uint32_t foreign_advisor_destroy();
uint32_t military_advisor_destroy();
uint32_t science_advisor_destroy();
uint32_t spaceship_screen_destroy();
uint32_t tech_tree_static_destruct();
uint32_t tile_info_destroy();
uint32_t trade_advisor_destroy();
uint32_t tutorial_destroy();
uint32_t wonder_movie_destroy();
uint32_t wonders_screen_destroy();
uint32_t popup_form_initialize();
uint32_t unused_game_popup_a_initialize();
uint32_t unused_game_popup_b_initialize();
uint32_t stealth_target_popup_initialize();
uint32_t telepad_popup_initialize();
uint32_t unit_selection_popup_initialize();
void stealth_target_popup_destroy();
void telepad_popup_destroy();
void unit_selection_popup_destroy();
uint32_t unused_popup_sprite_21_initialize();
uint32_t unused_popup_sprite_20_initialize();
uint32_t unused_popup_sprite_19_initialize();
uint32_t unused_popup_sprite_18_initialize();
uint32_t unused_popup_sprite_17_initialize();
uint32_t unused_popup_sprite_16_initialize();
uint32_t unused_popup_sprite_15_initialize();
uint32_t unused_popup_sprite_14_initialize();
uint32_t unused_popup_sprite_13_initialize();
uint32_t unused_popup_sprite_12_initialize();
uint32_t unused_popup_sprite_11_initialize();
uint32_t unused_popup_sprite_10_initialize();
uint32_t unused_popup_sprite_9_initialize();
uint32_t unused_popup_sprite_8_initialize();
uint32_t unused_popup_sprite_7_initialize();
uint32_t unused_popup_sprite_6_initialize();
uint32_t unused_popup_sprite_5_initialize();
uint32_t unused_popup_sprite_4_initialize();
uint32_t unused_popup_sprite_3_initialize();
uint32_t unused_popup_sprite_2_initialize();
uint32_t unused_popup_sprite_1_initialize();
uint32_t unused_popup_sprite_0_initialize();
uint32_t unused_popup_sprite_0_destroy();
uint32_t unused_popup_sprite_1_destroy();
uint32_t unused_popup_sprite_2_destroy();
uint32_t unused_popup_sprite_3_destroy();
uint32_t unused_popup_sprite_4_destroy();
uint32_t unused_popup_sprite_5_destroy();
uint32_t unused_popup_sprite_6_destroy();
uint32_t unused_popup_sprite_7_destroy();
uint32_t unused_popup_sprite_8_destroy();
uint32_t unused_popup_sprite_9_destroy();
uint32_t unused_popup_sprite_10_destroy();
uint32_t unused_popup_sprite_11_destroy();
uint32_t unused_popup_sprite_12_destroy();
uint32_t unused_popup_sprite_13_destroy();
uint32_t unused_popup_sprite_14_destroy();
uint32_t unused_popup_sprite_15_destroy();
uint32_t unused_popup_sprite_16_destroy();
uint32_t unused_popup_sprite_17_destroy();
uint32_t unused_popup_sprite_18_destroy();
uint32_t unused_popup_sprite_19_destroy();
uint32_t unused_popup_sprite_20_destroy();
uint32_t unused_popup_sprite_21_destroy();
uint32_t scenario_pane_middle_initialize();
uint32_t scenario_pane_middle_destroy();
uint32_t scenario_background_initialize();
uint32_t scenario_background_destroy();
uint32_t scenario_pane_bottom_initialize();
uint32_t scenario_pane_bottom_destroy();
uint32_t scenario_pane_bottom_left_initialize();
uint32_t scenario_pane_bottom_left_destroy();
uint32_t scenario_pane_bottom_right_initialize();
uint32_t scenario_pane_bottom_right_destroy();
uint32_t scenario_pane_left_initialize();
uint32_t scenario_pane_left_destroy();
uint32_t scenario_pane_right_initialize();
uint32_t scenario_pane_right_destroy();
uint32_t scenario_pane_top_initialize();
uint32_t scenario_pane_top_destroy();
uint32_t scenario_pane_top_left_initialize();
uint32_t scenario_pane_top_left_destroy();
uint32_t scenario_pane_top_right_initialize();
uint32_t scenario_pane_top_right_destroy();
uint32_t scenario_icon_bic_initialize();
uint32_t scenario_icon_bic_destroy();
uint32_t scenario_icon_bix_initialize();
uint32_t scenario_icon_bix_destroy();
uint32_t scenario_icon_file_initialize();
uint32_t scenario_icon_file_destroy();
uint32_t scenario_list_bic_initialize();
Word scenario_list_bic_destroy();
uint32_t scenario_list_bix_initialize();
Word scenario_list_bix_destroy();
uint32_t scenario_list_biq_initialize();
Word scenario_list_biq_destroy();
uint32_t right_click_menu_initialize();
uint32_t right_click_menu_destroy();
civ3::NoticePopup* notice_popup_construct(civ3::NoticePopup* popup);
uint32_t notice_popup_initialize();
civ3::HistoryBook* history_book_construct(civ3::HistoryBook* book);
void history_book_entry_destruct(civ3::HistoryBookEntry* entry);
void history_book_destruct(civ3::HistoryBook* book);
uint32_t history_book_initialize();
uint32_t history_book_destroy();
civ3::HallOfFame* hall_of_fame_construct(civ3::HallOfFame* hof);
uint32_t hall_of_fame_destruct(civ3::HallOfFame* hof);
uint32_t hall_of_fame_initialize();
uint32_t hall_of_fame_destroy();
uint32_t diplomacy_form_initialize();
uint32_t diplomacy_form_destroy();
UnusedForm* unused_form_construct(UnusedForm* self);
uint32_t unused_form_draw(UnusedForm* self);
uint32_t unused_form_destruct(UnusedForm* self);
TileInfo* tile_info_construct(TileInfo* self);
uint32_t tile_info_destruct(TileInfo* self);
WonderMovie* wonder_movie_construct(WonderMovie* self);
uint32_t wonder_movie_destruct(WonderMovie* self);
civ3::Tutorial* tutorial_construct(civ3::Tutorial* self);
uint32_t tutorial_destruct(civ3::Tutorial* self);
RightClickMenu* right_click_menu_construct(RightClickMenu* menu);
uint32_t tutorial_popup_destruct(civ3::GamePopup* self);

UnusedForm* unused_form_delete(UnusedForm* self, uint32_t flags);
UnusedForm* unused_form_delete_from_surface(civ3::Surface* surface, uint32_t flags);
TileInfo* tile_info_delete(TileInfo* self, uint32_t flags);
TileInfo* tile_info_delete_from_surface(civ3::Surface* surface, uint32_t flags);
WonderMovie* wonder_movie_delete(WonderMovie* self, uint32_t flags);
WonderMovie* wonder_movie_delete_from_surface(civ3::Surface* surface, uint32_t flags);
HistoryBook* history_book_delete(HistoryBook* self, uint32_t flags);
HistoryBook* history_book_surface_delete(civ3::Surface* surface, uint32_t flags);
HallOfFame* hall_of_fame_delete(HallOfFame* self, uint32_t flags);
HallOfFame* hall_of_fame_delete_from_surface(civ3::Surface* surface, uint32_t flags);
HistoryBookEntry* history_book_entry_construct(HistoryBookEntry* entry);
void right_click_menu_destruct(civ3::ContextMenu* menu);
void tile_info_click(TileInfo* self, int32_t, int32_t);
uint32_t tile_info_command(TileInfo* self, int32_t command);
uint32_t tile_info_key_down(TileInfo* self, uint32_t, uint32_t key);
civ3::Tutorial* tutorial_delete(Tutorial* self, uint32_t flags);
civ3::GamePopup* tutorial_popup_delete(GamePopup* self, uint32_t flags);
} // namespace civ3::ui
