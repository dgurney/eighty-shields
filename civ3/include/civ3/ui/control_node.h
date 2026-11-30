// The circular list nodes owned by Window::controls.
#pragma once
#include "civ3/guest/view.h"

namespace civ3 {
struct ControlNode {
	uint8_t pad0[4];
	Window* control;
	gaddr<void> allocation;
	struct ControlNode* next;
	struct ControlNode* previous;
	uint8_t pad1[8];
	CIV3_FIELDS(control, allocation, next, previous)
};

} // namespace civ3
