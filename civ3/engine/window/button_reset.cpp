// The button's reset (0x0060a030), which its destructors and its re-making
// run: its hover timer reset, the control's reset, and its pictures and
// colours back to the buttons' defaults
// (button_art).
#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/controls.h"

void civ3::engine::button_destruct_members(const civ3::Button button) {
	button.unknown_630() = 1000;
	civ3::engine::timer_reset(button.control().hover_timer());
	button.control().unknown_578() = 0;
	button.control().unknown_574() = 0;
	button.unknown_634() = -1;
	civ3::ui::control_reset(button.control());
	const civ3::ButtonArt defaults = civ3::button_art();
	for (uint32_t i = 0; i < 3; ++i) {
		button.unknown_63c()[i] = -1;
		button.state_fills()[i] = defaults.state_fills()[i].get();
		for (uint32_t kind = 0; kind < 9; ++kind)
			button.piece_sprites()[kind][i] = defaults.piece_sprites()[kind][i].get();
		button.images()[i] = 0;
	}
}
