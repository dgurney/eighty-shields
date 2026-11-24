// The button's reset (0x0060a030), which its destructors and its re-making
// run: its hover timer reset, the control's reset, and its pictures and
// colours back to the buttons' defaults
// (button_colors).
#include "civ3/engine/native/button_reset.h"
#include "civ3/engine/native/timer.h"
#include "civ3/ui/native/button_input.h"

namespace {
CIV3_GLOBAL(button_colors, button_colors, int32_t[10][3]);
}

void civ3::engine::button_destruct_members(rc::Cpu& c, const civ3::Button button) {
	button.unknown_630() = 1000;
	civ3::direct<civ3::engine::timer_reset>(c, button.control().hover_timer());
	button.control().unknown_578() = 0;
	button.control().unknown_574() = 0;
	button.unknown_634() = -1;
	civ3::direct<civ3::ui::control_reset>(c, button.control());
	const civ3::Array<civ3::Array<civ3::Field<int32_t>, 3>, 10> defaults = button_colors(c);
	for (uint32_t i = 0; i < 3; ++i) {
		button.unknown_63c()[i] = -1;
		button.colors0()[i] = defaults[0][i];
		for (uint32_t kind = 0; kind < 9; ++kind)
			button.colors()[kind][i] = defaults[kind + 1][i];
		button.images()[i] = 0;
	}
}
CIV3_ADAPTER(button_destruct_members, civ3::engine::button_destruct_members);
