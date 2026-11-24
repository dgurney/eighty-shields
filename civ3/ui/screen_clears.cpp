// The advisors' states cleared (civ3/include/civ3/ui/screen_clears.h).

#include "civ3/ui/screen_clears.h"

#include "civ3/game/unit_state.h"

namespace civ3::ui {

void domestic_advisor_reset_for_game(rc::Cpu&, DomesticAdvisor self) {
	self.first_city() = 0;
	self.city_count() = 0;
	for (uint32_t i = 0; i < decltype(self.city_ids())::count; ++i) self.city_ids()[i] = -1;
}

void trade_advisor_reset_for_game(rc::Cpu&, TradeAdvisor self) {
	self.offset_unconnected() = 0;
	self.offset_connected() = 0;
	self.offset_civs() = 0;
	self.unknown_22e0() = 0;
	for (uint32_t i = 0; i < decltype(self.civ_ids())::count; ++i) self.civ_ids()[i] = -1;
}

void military_advisor_reset_for_game(rc::Cpu&, MilitaryAdvisor self) {
	self.hovered_unit() = 0;
	self.sounded_unit() = 0;
	self.hovered_city() = 0;
	self.sounded_city() = 0;
	self.shown_player() = -1;
	for (uint32_t side = 0; side < 2; ++side) {
		self.first_type_row()[side] = 0;
		self.type_row_count()[side] = 0;
		self.first_city_row()[side] = 0;
		self.city_row_count()[side] = 0;
		for (uint32_t column = 0; column < 6; ++column) {
			self.row_columns()[side][column] = 0;
			self.row_columns()[side + 2][column] = 0;
			self.row_ranges()[side][column] = 0;
		}
		for (uint32_t list = 0; list < 2; ++list) {
			self.panel_columns()[2 * side + list] = 0;
			self.capture_ranges()[2 * side + list] = 0;
		}
	}
	for (uint32_t i = 0; i < decltype(self.panel_row_limits())::count; ++i) self.panel_row_limits()[i] = 0;
}

void foreign_advisor_reset_for_game(rc::Cpu& c, ForeignAdvisor self) {
	const ForeignRecord record = self.record();
	record.mode() = 0;
	for (uint32_t i = 0; i < decltype(self.best_unit())::count; ++i) self.best_unit()[i] = -1;
	if (loading_game(c)) return;
	for (uint32_t i = 0; i < decltype(record.mode_0_boxes())::count; ++i) record.mode_0_boxes()[i] = i < 2;
	for (uint32_t i = 0; i < decltype(record.mode_1_boxes())::count; ++i) record.mode_1_boxes()[i] = i < 2;
}

void culture_advisor_reset_for_game(rc::Cpu&, CultureAdvisor self) {
	self.first_city() = 0;
	self.city_count() = 0;
	self.selected_row() = 0;
	self.building_count() = 0;
	self.first_building() = 0;
	self.previous_first_city() = 0;
	self.previous_first_building() = 0;
	for (uint32_t i = 0; i < decltype(self.city_ids())::count; ++i) self.city_ids()[i] = -1;
	for (uint32_t i = 0; i < decltype(self.shown_buildings())::count; ++i) self.shown_buildings()[i] = -1;
}

} // namespace civ3::ui

CIV3_ADAPTER(domestic_advisor_reset_for_game, civ3::ui::domestic_advisor_reset_for_game);
CIV3_ADAPTER(trade_advisor_reset_for_game, civ3::ui::trade_advisor_reset_for_game);
CIV3_ADAPTER(military_advisor_reset_for_game, civ3::ui::military_advisor_reset_for_game);
CIV3_ADAPTER(foreign_advisor_reset_for_game, civ3::ui::foreign_advisor_reset_for_game);
CIV3_ADAPTER(culture_advisor_reset_for_game, civ3::ui::culture_advisor_reset_for_game);
