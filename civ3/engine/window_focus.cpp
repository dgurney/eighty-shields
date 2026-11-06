#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"

CIV3_HAND_WRITTEN(window_shown);

namespace {
uint32_t selected(rc::Cpu& c, civ3::ControlList list) {
	return list.first() ? civ3::ControlNode(c, list.cursor()).control().get() : 0;
}
} // namespace

CIV3_THISCALL(window_focus_next, 0) {
	const civ3::Window window(c, c.ecx);
	if (!window.parent()) return 0;
	const civ3::ControlList controls = civ3::Window(c, window.parent()).controls();
	if (controls.count() <= 1) return 0;
	rc::wr32(c.mem, civ3::globals::focus_lost, selected(c, controls));
	for (int32_t i = 0; i < controls.count(); ++i) {
		if (controls.first()) {
			controls.cursor() = civ3::ControlNode(c, controls.cursor()).next();
			controls.index() += 1;
			if (controls.index() == controls.count()) controls.index() = 0;
		}
		if (civ3::call_method(c, civ3_window_shown, selected(c, controls))) break;
	}
	if (selected(c, controls) != rc::rd32(c.mem, civ3::globals::focus_lost)) {
		civ3::call_virtual(c, window.addr, civ3::Window::set_focus, {0});
		const civ3::ControlList after = civ3::Window(c, window.parent()).controls();
		const uint32_t focused = selected(c, after);
		if (after.first() && focused) civ3::call_virtual(c, focused, civ3::Window::set_focus, {1});
	}
	return 0;
}
