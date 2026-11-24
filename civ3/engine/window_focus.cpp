#include "civ3/engine/native/window_focus.h"
#include "civ3/ui/control_node.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(focus_lost, focus_lost, uint32_t);

uint32_t selected(rc::Cpu& c, civ3::ControlList list) {
	return list.first() ? civ3::ControlNode(c, list.cursor()).control().get() : 0;
}
} // namespace

void window_focus_next(rc::Cpu& c, Window window) {
	if (!window.parent()) return;
	const civ3::ControlList controls = civ3::Window(c, window.parent()).controls();
	if (controls.count() <= 1) return;
	civ3::ui::set_focus_lost(c, selected(c, controls));
	for (int32_t i = 0; i < controls.count(); ++i) {
		if (controls.first()) {
			controls.cursor() = civ3::ControlNode(c, controls.cursor()).next();
			controls.index() += 1;
			if (controls.index() == controls.count()) controls.index() = 0;
		}
		if (direct<window_shown>(c, Window(c, selected(c, controls)))) break;
	}
	if (selected(c, controls) != focus_lost(c)) {
		window.set_focus(c, 0);
		const civ3::ControlList after = civ3::Window(c, window.parent()).controls();
		const uint32_t focused = selected(c, after);
		if (after.first() && focused) Window(c, focused).set_focus(c, 1);
	}
}

} // namespace civ3::engine

CIV3_ADAPTER(window_focus_next, civ3::engine::window_focus_next);
