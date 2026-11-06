// The modal loop (a window's slot 0x110, at 0x00605400): the window pushed on
// the modal windows' stack of four with its companion window, both opened,
// the input that another window held let go and the arrow cursor shown;
// then, unless it only opens (flag 2), the frames pumped while it stays
// the top and its slot 0x118 says it runs, until the poll callback, where
// there is one, ends it (1) (docs/re/engine-windows.md, "The modal loop").
#include "civ3/ui/controls.h"
#include "platform/input.h"

CIV3_HAND_WRITTEN(game_prepare_screens);
CIV3_HAND_WRITTEN(pump_frame);

namespace {
uint32_t state(rc::Cpu& c, uint32_t offset) {
	return rc::rd32(c.mem, civ3::globals::ui_defaults + offset);
}
void set_state(rc::Cpu& c, uint32_t offset, uint32_t value) {
	rc::wr32(c.mem, civ3::globals::ui_defaults + offset, value);
}
} // namespace

CIV3_THISCALL(window_run_modal, 3) {
	using namespace civ3::ui::window_state;
	const uint32_t self = c.ecx, flags = A(0), poll = A(1), other = A(2);
	const int32_t count = static_cast<int32_t>(state(c, modal_count));
	if (count >= 4) return 0;
	rc::wr32(c.mem, civ3::globals::modal_windows + uint32_t(count) * 4, self);
	rc::wr32(c.mem, civ3::globals::modal_others + uint32_t(count) * 4, other);
	set_state(c, modal_window, self);
	set_state(c, modal_count, uint32_t(count) + 1);
	set_state(c, hovered, 0);
	set_state(c, hovered2, 0);
	if (const uint32_t previous = state(c, input); previous && previous != self) {
		civ3::call_virtual(c, previous, civ3::Window::released);
		set_state(c, input, 0);
	}
	set_state(c, 0x70, 0);
	if (other) {
		set_state(c, modal_other, other);
		civ3::call_virtual(c, other, civ3::Window::open, {0});
	}
	if (!(flags & 2)) civ3::call_virtual(c, self, civ3::Window::open, {0});
	civ3::call(c, civ3_game_prepare_screens);
	platform::input::set_cursor(c, platform::input::load_cursor(c, 0, 0x7f00));
	if (flags & 2) return 0;
	while (state(c, modal_window) == self && civ3::call_virtual(c, self, 0x118)) {
		if (poll && !civ3::call_indirect(c, poll)) {
			if (const uint32_t current = state(c, modal_window))
				civ3::call_virtual(c, current, civ3::Window::end_modal);
			return 1;
		}
		civ3::call(c, civ3_pump_frame);
	}
	return 0;
}
