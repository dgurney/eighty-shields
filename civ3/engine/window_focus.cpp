#include "civ3/engine/native/window_focus.h"
#include "civ3/ui/control_node.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(focus_lost, focus_lost, gaddr<Window>);

Window selected(civ3::ControlList list) {
	return list.first() ? *list.cursor()->control() : Window::none();
}
} // namespace

void window_focus_next(Window window) {
	if (!window.parent()) return;
	const civ3::ControlList controls = window.parent()->as<civ3::Window>().controls();
	if (controls.count() <= 1) return;
	civ3::ui::set_focus_lost(selected(controls));
	for (int32_t i = 0; i < controls.count(); ++i) {
		if (controls.first()) {
			controls.cursor() = civ3::ControlNode(controls.cursor()).next();
			controls.index() += 1;
			if (controls.index() == controls.count()) controls.index() = 0;
		}
		if (window_shown(selected(controls))) break;
	}
	if (selected(controls) != focus_lost()) {
		window.set_focus(0);
		const civ3::ControlList after = window.parent()->as<civ3::Window>().controls();
		const Window focused = selected(after);
		if (after.first() && focused) focused.set_focus(1);
	}
}

} // namespace civ3::engine

