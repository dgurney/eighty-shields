#include "civ3/ui/control_list.h"
#include "civ3/ui/control_node.h"
#include "civ3/crt/runtime.h"

namespace civ3::ui {

void clear_control_list(rc::Cpu& c, ControlList list) {
	if (list.first()) {
		if (!list.arena()) {
			for (int32_t i = 0; i < list.count(); ++i) {
				const ControlNode node(c, list.first());
				list.cursor() = node.next();
				if (const uint32_t allocation = node.allocation()) civ3::direct<civ3::crt::free>(c, allocation);
				node.allocation() = 0;
				civ3::direct<civ3::crt::free>(c, node.addr);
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

void window_unregister_control(rc::Cpu& c, Window window) {
	const uint32_t parent = window.parent();
	if (!parent) return;
	const civ3::ControlList controls = civ3::Window(c, parent).controls();
	if (!controls.first()) return;
	for (int32_t i = 0; i < controls.count(); ++i) {
		const civ3::ControlNode node(c, controls.cursor());
		if (node.control() == window.addr) {
			civ3::ControlNode(c, node.next()).previous() = node.previous();
			civ3::ControlNode(c, node.previous()).next() = node.next();
			if (node.addr == controls.first()) controls.first() = node.next();
			controls.cursor() = node.next();
			if (!controls.arena()) {
				if (const uint32_t allocation = node.allocation()) civ3::direct<civ3::crt::free>(c, allocation);
				node.allocation() = 0;
				civ3::direct<civ3::crt::free>(c, node.addr);
			}
			controls.count() -= 1;
			break;
		}
		controls.cursor() = node.next();
	}
	if (!controls.count()) controls.first() = 0;
	controls.index() = controls.count() - 1;
}

void control_list_destruct(rc::Cpu& c, ControlList controls) {
	controls.vtable() = CIV3_VTABLE(control_list_vtable);
	ui::clear_control_list(c, controls);
}

ControlList control_list_delete(rc::Cpu& c, ControlList controls, uint32_t flags) {
	control_list_destruct(c, controls);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(controls.addr));
	return controls;
}

} // namespace civ3::engine

CIV3_ADAPTER(window_unregister_control, civ3::engine::window_unregister_control);
CIV3_NATIVE(thiscall, civ3::engine::control_list_destruct, control_list_destruct);
CIV3_ADAPTER(control_list_destruct, civ3::engine::control_list_destruct);
CIV3_NATIVE(thiscall, civ3::engine::control_list_delete, control_list_delete);
CIV3_ADAPTER(control_list_delete, civ3::engine::control_list_delete);
