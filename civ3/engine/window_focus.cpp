#include "civ3/engine/native/window_focus.h"
#include "civ3/ui/control_node.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(focus_lost, focus_lost, gaddr<Window>);

Window selected(rc::Cpu& c, civ3::ControlList list) {
	return list.first() ? *list.cursor()->control() : Window::none(c);
}
} // namespace

void window_focus_next(rc::Cpu& c, Window window) {
	if (!window.parent()) return;
	const civ3::ControlList controls = window.parent()->as<civ3::Window>().controls();
	if (controls.count() <= 1) return;
	civ3::ui::set_focus_lost(c, selected(c, controls));
	for (int32_t i = 0; i < controls.count(); ++i) {
		if (controls.first()) {
			controls.cursor() = civ3::ControlNode(c, controls.cursor()).next();
			controls.index() += 1;
			if (controls.index() == controls.count()) controls.index() = 0;
		}
		if (direct<window_shown>(c, selected(c, controls))) break;
	}
	if (selected(c, controls) != focus_lost(c)) {
		window.set_focus(c, 0);
		const civ3::ControlList after = window.parent()->as<civ3::Window>().controls();
		const Window focused = selected(c, after);
		if (after.first() && focused) focused.set_focus(c, 1);
	}
}

} // namespace civ3::engine

CIV3_ADAPTER(window_focus_next, civ3::engine::window_focus_next);
