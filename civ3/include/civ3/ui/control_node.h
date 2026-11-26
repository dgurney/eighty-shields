// The circular list nodes owned by Window::controls.
#pragma once
#include "civ3/guest/view.h"

namespace civ3 {
struct ControlNodeLayout {
	uint8_t pad0[4];
	gaddr<Window> control;
	gaddr<void> allocation;
	gaddr<struct ControlNode> next;
	gaddr<struct ControlNode> previous;
	uint8_t pad1[8];
};
static_assert(offsetof(ControlNodeLayout, control) == 4);
static_assert(offsetof(ControlNodeLayout, allocation) == 8);
static_assert(offsetof(ControlNodeLayout, next) == 12);
static_assert(offsetof(ControlNodeLayout, previous) == 16);
static_assert(sizeof(ControlNodeLayout) == 0x1c);
struct ControlNode : View<ControlNode, ControlNodeLayout> {
	using View::View;
	CIV3_FIELDS(control, allocation, next, previous)
};
} // namespace civ3
