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
};
// Original DomesticAdvisor.first_city = domestic::top_at.
// Original DomesticAdvisor.city_ids = domestic::ids_at.

void domestic_advisor_init(Form* self);
int32_t domestic_advisor_key(Form* self, uint32_t character, int32_t key);
void domestic_advisor_paint(Form* self);
// 0x0051f280
void domestic_advisor_list_cities(Form* self);
// 0x00522080, 0x00522260
void domestic_advisor_set_science(Form* self, int32_t delta);
void domestic_advisor_set_luxury(Form* self, int32_t delta);
// 0x00522890
void domestic_advisor_arrange(Form* self);
// 0x00520c60
void domestic_advisor_draw_government(Form* self);
void domestic_advisor_draw_cities(Form* self);
void domestic_advisor_draw_income(Form* self);
void domestic_advisor_draw_title(Form* self);
void domestic_advisor_draw_icons(Form* self);
void domestic_advisor_draw_sliders(Form* self);
void domestic_advisor_left_up(Form* self, int32_t x, int32_t y);
void domestic_advisor_right_up(Form* self, int32_t x, int32_t y);
void domestic_advisor_mouse_move(Form* self, int32_t x, int32_t y);
int32_t domestic_advisor_column_tip(Form* self, int32_t x, int32_t y);
void domestic_advisor_press(Form* self, int32_t x, int32_t y);
void domestic_advisor_release_drag(Form* self, int32_t x, int32_t y);
void domestic_advisor_scrolled(Form* self, int32_t which, int32_t position);
void domestic_advisor_help_at(Form* self, int32_t x, int32_t y);
void domestic_advisor_header_click(Form* self, int32_t x, int32_t y, bool shift);
void domestic_advisor_sort(Form* self);
bool domestic_advisor_release(Form* self);
void domestic_advisor_wheel(Form* self, int32_t delta, int32_t x, int32_t y);
void domestic_advisor_command(Form* self, int32_t id);
void city_draw_order_icon(City* city, Surface* surface, int32_t x, int32_t y);
bool domestic_advisor_city_advice(Form* self);
bool domestic_advisor_happiness_advice(Form* self);
uint8_t domestic_advisor_keeps_art(Form* self);
Form* domestic_advisor_construct(Form* self);
void domestic_advisor_destruct(Form* self);
Form* domestic_advisor_delete(Form* self, int32_t flags);
Form* domestic_advisor_delete_from_surface(Surface* surface, int32_t flags);

} // namespace civ3::ui

