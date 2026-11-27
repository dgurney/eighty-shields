#include "civ3/ui/control_list.h"
#include "civ3/ui/control_node.h"
#include "civ3/crt/runtime.h"

namespace civ3::ui {

void clear_control_list(ControlList list) {
	if (list.first()) {
		if (!list.arena()) {
			for (int32_t i = 0; i < list.count(); ++i) {
				const ControlNode node(list.first());
				list.cursor() = node.next();
				if (const civ3::gaddr<void> allocation = node.allocation()) civ3::crt::free(allocation);
				node.allocation() = nullptr;
				civ3::crt::free(node.ptr());
				list.first() = list.cursor();
			}
		}
		list.first() = 0;
		list.count() = 0;
	}
	list.index() = 0;
}

} // namespace civ3::ui

namespace civ3::engine {

void window_unregister_control(Window window) {
	const Window parent = window.parent()->as<Window>();
	if (!parent) return;
	const civ3::ControlList controls = parent.controls();
	if (!controls.first()) return;
	for (int32_t i = 0; i < controls.count(); ++i) {
		const civ3::ControlNode node(controls.cursor());
		if (node.control() == window) {
			civ3::ControlNode(node.next()).previous() = node.previous();
			civ3::ControlNode(node.previous()).next() = node.next();
			if (node == controls.first()) controls.first() = node.next();
			controls.cursor() = node.next();
			if (!controls.arena()) {
				if (const civ3::gaddr<void> allocation = node.allocation()) civ3::crt::free(allocation);
				node.allocation() = nullptr;
				civ3::crt::free(node.ptr());
			}
			controls.count() -= 1;
			break;
		}
		controls.cursor() = node.next();
	}
	if (!controls.count()) controls.first() = 0;
	controls.index() = controls.count() - 1;
}

void control_list_destruct(ControlList controls) {
	controls.vtable() = CIV3_VTABLE(control_list_vtable);
	ui::clear_control_list(controls);
}

ControlList control_list_delete(ControlList controls, uint32_t flags) {
	control_list_destruct(controls);
	if (flags & 1) crt::operator_delete(controls.ptr());
	return controls;
}

} // namespace civ3::engine

