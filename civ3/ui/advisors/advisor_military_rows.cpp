// The military advisor's unit rows (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/ui/advisor_military.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/scenario.h"

#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace civ3::ui {

void unit_rows_reset(UnitRows* self) {
	self->row_count = 0;
	self->player = -1;
	self->rows.assign(static_cast<uint32_t>(the_scenario().unit_type_count), UnitRow{});
	self->listed = 0;
}

UnitRow* unit_rows_at(UnitRows* self, uint32_t i) {
	if (self->rows.size() <= i) civ3::game::unit_rows_out_of_range(self);
	return &self->rows[i];
}

} // namespace civ3::ui
