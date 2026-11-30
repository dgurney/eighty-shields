// Domestic advisor screen (F1).
#pragma once

#include "civ3/ui/advisor_base.h"
#include "civ3/engine/state.h"

#include "civ3/engine/drawing.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/game/player.h"

namespace civ3::game {

int32_t player_small_wonder_income(Player* player);
int32_t player_tribute_income(Player* player);
int32_t player_cities_luxury_upkeep(Player* player);
int32_t player_total_costs(Player* player);

} // namespace civ3::game

namespace civ3::ui {

namespace domestic {
inline constexpr uint32_t top_at = 0x401c, count_at = 0x401e, ids_at = 0x4080;
} // namespace domestic

struct DomesticAdvisor : Advisor {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	uint32_t left_released(int32_t, int32_t) override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t kind() override;
	uint8_t may_close() override;
	uint8_t show_self() override;
	FixedString<0x104> labels[55];
	UiRect row_boxes[9];
	UiRect order_boxes[9];
	DrawingFont* row_font;
	DrawingFont fonts[2];
	int32_t tip_row;
	UiRect tip_box;
	int32_t tip_citizen;
	uint8_t unknown_3f10;
	uint8_t before_city_list[0x401c - 0x3f11];
	int16_t first_city;
	int16_t city_count;
	RegionMap regions;
	int16_t city_ids[512];
	UiRect science_box;
	UiRect luxury_box;
	UiRect government_box;
	UiRect mobilize_box;
	uint8_t before_dragging[0x44d8 - 0x44c0];
	uint8_t dragging[2];
	uint8_t tips_shown[8];
	uint8_t before_sort[2];
	int32_t ascending[15];
	int32_t sorted_ascending[15];
	int32_t column;
	int32_t sorted_column;
	uint8_t cursor_set;
	uint8_t unknown_4565[3];
	int32_t hovered_column;
	int32_t hovered_order;
	Sprite panel_sprite;
	Sprite* button_art[3];
	ScrollBar scroll_bar;
	UiRect arrow_boxes[4];
	UiRect science_track;
	UiRect luxury_track;
	Sprite* minus_art;
	Sprite* plus_art;
	Button arrows[4];
	Button close_button;
	uint8_t panel_highlighted[2];
	uint8_t unknown_7bf6[2];
	int32_t hovered_panel;
	int32_t hovered_row;
	int32_t sounded_row;
	uint8_t keeps_art;
	Form* form() { return this; }
	CIV3_FIELDS(labels, row_boxes, order_boxes, row_font, fonts, tip_row, tip_box, tip_citizen, unknown_3f10, first_city, city_count, regions,
	            city_ids, science_box, luxury_box, government_box, mobilize_box, dragging, tips_shown, ascending, sorted_ascending,
	            column, sorted_column, cursor_set, hovered_column, hovered_order, panel_sprite, button_art, scroll_bar, arrow_boxes,
	            science_track, luxury_track, minus_art, plus_art, arrows, close_button,
	            panel_highlighted, hovered_panel, hovered_row,
	            sounded_row, keeps_art)

	void init();
	// 0x0051f280
	void list_cities();
	// 0x00522080, 0x00522260
	void set_science(int32_t delta);
	void set_luxury(int32_t delta);
	// 0x00522890
	void arrange();
	// 0x00520c60
	void draw_government();
	void draw_cities();
	void draw_income();
	void draw_title();
	void draw_icons();
	void draw_sliders();
	void left_up(int32_t x, int32_t y);
	int32_t column_tip(int32_t x, int32_t y);
	void press(int32_t x, int32_t y);
	void release_drag(int32_t x, int32_t y);
	void scrolled(int32_t which, int32_t position);
	void help_at(int32_t x, int32_t y);
	void header_click(int32_t x, int32_t y, bool shift);
	void sort();
	void wheel(int32_t delta, int32_t x, int32_t y);
	void command(int32_t id);
	bool city_advice();
	bool happiness_advice();
	void destruct();
	// The screen made ready for a new game.
	void reset_for_game();
};
// Original DomesticAdvisor.first_city = domestic::top_at.
// Original DomesticAdvisor.city_ids = domestic::ids_at.

void city_draw_order_icon(City* city, Surface* surface, int32_t x, int32_t y);
Form* domestic_advisor_construct(Form* self);

} // namespace civ3::ui

