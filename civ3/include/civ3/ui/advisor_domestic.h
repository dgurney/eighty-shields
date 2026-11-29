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

int32_t player_small_wonder_income(Player player);
int32_t player_tribute_income(Player player);
int32_t player_cities_luxury_upkeep(Player player);
int32_t player_total_costs(Player player);

} // namespace civ3::game

namespace civ3::ui {

namespace domestic {
inline constexpr uint32_t top_at = 0x401c, count_at = 0x401e, ids_at = 0x4080;
} // namespace domestic

struct DomesticAdvisorLayout {
	embed<Advisor> advisor;
	FixedString<0x104> labels[55];
	embed<UiRect> row_boxes[9];
	embed<UiRect> order_boxes[9];
	gaddr<DrawingFont> row_font;
	embed<DrawingFont> fonts[2];
	int32_t tip_row;
	embed<UiRect> tip_box;
	int32_t tip_citizen;
	uint8_t unknown_3f10;
	uint8_t before_city_list[0x401c - 0x3f11];
	int16_t first_city;
	int16_t city_count;
	embed<RegionMap> regions;
	int16_t city_ids[512];
	embed<UiRect> science_box;
	embed<UiRect> luxury_box;
	embed<UiRect> government_box;
	embed<UiRect> mobilize_box;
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
	embed<Sprite> panel_sprite;
	gaddr<Sprite> button_art[3];
	embed<ScrollBar> scroll_bar;
	embed<UiRect> arrow_boxes[4];
	embed<UiRect> science_track;
	embed<UiRect> luxury_track;
	gaddr<Sprite> minus_art;
	gaddr<Sprite> plus_art;
	embed<Button> arrows[4];
	embed<Button> close_button;
	uint8_t panel_highlighted[2];
	uint8_t unknown_7bf6[2];
	int32_t hovered_panel;
	int32_t hovered_row;
	int32_t sounded_row;
	uint8_t keeps_art;
};
// Original DomesticAdvisorLayout.first_city = domestic::top_at.
// Original DomesticAdvisorLayout.city_ids = domestic::ids_at.
struct DomesticAdvisor : View<DomesticAdvisor, DomesticAdvisorLayout> {
	using View::View;
	Form form() const { return advisor().form(); }
	CIV3_FIELDS(advisor, labels, row_boxes, order_boxes, row_font, fonts, tip_row, tip_box, tip_citizen, unknown_3f10, first_city, city_count, regions,
	            city_ids, science_box, luxury_box, government_box, mobilize_box, dragging, tips_shown, ascending, sorted_ascending,
	            column, sorted_column, cursor_set, hovered_column, hovered_order, panel_sprite, button_art, scroll_bar, arrow_boxes,
	            science_track, luxury_track, minus_art, plus_art, arrows, close_button,
	            panel_highlighted, hovered_panel, hovered_row,
	            sounded_row, keeps_art)
};

void domestic_advisor_init(Form self);
int32_t domestic_advisor_key(Form self, uint32_t character, int32_t key);
void domestic_advisor_paint(Form self);
// 0x0051f280
void domestic_advisor_list_cities(Form self);
// 0x00522080, 0x00522260
void domestic_advisor_set_science(Form self, int32_t delta);
void domestic_advisor_set_luxury(Form self, int32_t delta);
// 0x00522890
void domestic_advisor_arrange(Form self);
// 0x00520c60
void domestic_advisor_draw_government(Form self);
void domestic_advisor_draw_cities(Form self);
void domestic_advisor_draw_income(Form self);
void domestic_advisor_draw_title(Form self);
void domestic_advisor_draw_icons(Form self);
void domestic_advisor_draw_sliders(Form self);
void domestic_advisor_left_up(Form self, int32_t x, int32_t y);
void domestic_advisor_right_up(Form self, int32_t x, int32_t y);
void domestic_advisor_mouse_move(Form self, int32_t x, int32_t y);
int32_t domestic_advisor_column_tip(Form self, int32_t x, int32_t y);
void domestic_advisor_press(Form self, int32_t x, int32_t y);
void domestic_advisor_release_drag(Form self, int32_t x, int32_t y);
void domestic_advisor_scrolled(Form self, int32_t which, int32_t position);
void domestic_advisor_help_at(Form self, int32_t x, int32_t y);
void domestic_advisor_header_click(Form self, int32_t x, int32_t y, bool shift);
void domestic_advisor_sort(Form self);
bool domestic_advisor_release(Form self);
void domestic_advisor_wheel(Form self, int32_t delta, int32_t x, int32_t y);
void domestic_advisor_command(Form self, int32_t id);
void city_draw_order_icon(City city, Surface surface, int32_t x, int32_t y);
bool domestic_advisor_city_advice(Form self);
bool domestic_advisor_happiness_advice(Form self);
uint8_t domestic_advisor_keeps_art(Form self);
Form domestic_advisor_construct(Form self);
void domestic_advisor_destruct(Form self);
Form domestic_advisor_delete(Form self, int32_t flags);
Form domestic_advisor_delete_from_surface(Surface surface, int32_t flags);

} // namespace civ3::ui

