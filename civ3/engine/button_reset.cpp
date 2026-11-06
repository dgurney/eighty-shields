// The button's reset (0x0060a030), which its destructors and its re-making
// run: its repeat timer reset (the timer's stop, main_screen_timer_poll in
// civ3/engine/timer.cpp), its repeat interval back to 1000, the control's
// reset, and its pictures and colours back to the buttons' defaults
// (button_colors).
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(main_screen_timer_poll);
CIV3_RECOMPILED(control_reset);

CIV3_THISCALL(button_destruct_members, 0) {
	const civ3::Button button(c, c.ecx);
	button.unknown_630() = 1000;
	civ3::call_method(c, civ3_main_screen_timer_poll, button.addr + 0x57c);
	button.control().unknown_578() = 0;
	button.control().unknown_574() = 0;
	button.unknown_634() = -1;
	civ3::call_method(c, civ3_control_reset, button.addr);
	const uint32_t defaults = civ3::globals::button_colors;
	for (uint32_t i = 0; i < 3; ++i) {
		button.unknown_63c()[i] = -1;
		button.colors0()[i] = static_cast<int32_t>(rc::rd32(c.mem, defaults + 4 * i));
		for (uint32_t kind = 0; kind < 9; ++kind)
			rc::wr32(c.mem, button.colors().addr + 0xc * kind + 4 * i, rc::rd32(c.mem, defaults + 0xc * (kind + 1) + 4 * i));
		button.images()[i] = 0;
	}
	return c.eax;
}
