// The advisors' form (the global advisors): the window that holds the six
// advisors' screens and the tabs that choose among them.
#pragma once

#include "civ3/native.h"
#include "civ3/ui/controls.h"

namespace civ3::ui {

// The screens it holds (0x574, by index) and the one shown (0x2510).
struct AdvisorsFormFields {
	static constexpr uint32_t screens = 0x574, current = 0x2510;
	// A screen's slots: whether it may close, and whether it shows itself
	// when chosen.
	static constexpr uint32_t can_close = 0x178, shows_itself = 0x17c, poll = 0x118;
};

// The screen shown refreshed, and shown if it asks to be; the science
// advisor's (5) refreshed once more through its own slot.
void advisors_refresh(rc::Cpu& c, Form self);

// Whether the screen shown agrees to close; it is closed if so, and the
// map told to redraw (the global advisors_redraw).
bool advisors_can_close(rc::Cpu& c, Form self);

// A poll of the window (slot 0x118): the network's, then the screen's,
// but for screen 6, which has none.
int32_t advisors_poll(rc::Cpu& c, Form self);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::advisors_refresh, advisors_refresh);
CIV3_NATIVE(thiscall, civ3::ui::advisors_can_close, advisors_can_close);
CIV3_NATIVE(thiscall, civ3::ui::advisors_poll, advisors_poll);
