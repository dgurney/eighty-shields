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

CIV3_THISCALL(window_unregister_control, 0) {
	const civ3::Window window(c, c.ecx);
	const uint32_t parent = window.parent();
	if (!parent) return 0;
	const civ3::ControlList controls = civ3::Window(c, parent).controls();
	if (!controls.first()) return 0;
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
	return 0;
}

CIV3_THISCALL(control_list_destruct, 0) {
	const civ3::ControlList controls(c, c.ecx);
	controls.vtable() = civ3::globals::control_list_vtable;
	civ3::ui::clear_control_list(c, controls);
	return 0;
}

CIV3_THISCALL(control_list_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	const civ3::ControlList controls(c, self);
	controls.vtable() = civ3::globals::control_list_vtable;
	civ3::ui::clear_control_list(c, controls);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
