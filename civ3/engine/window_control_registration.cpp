// A window registered as a control of `parent`: appended to the parent's ring of
// controls (its node and the node's word from the ring's arena, or the heap),
// which then points at its first; a failed node allocation still overwrites
// the tail's link, as the original.
#include "civ3/engine/native/window_control_registration.h"
#include "civ3/engine/arena.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"
#include "civ3/crt/runtime.h"

namespace {
civ3::gaddr<void> allocate(rc::Cpu& c, civ3::ControlList list, uint32_t size) {
	return list.arena() ? civ3::direct<civ3::engine::arena_alloc>(c, civ3::Arena(c, list.arena()), static_cast<int32_t>(size))
	                    : civ3::direct<civ3::crt::malloc>(c, size);
}
}

uint32_t civ3::engine::window_register_control(rc::Cpu& c, const civ3::Window window, const civ3::Window parent) {
	if ((window.flags() & 0x200000) || (window.style() & 8)) return 0;
	if ((window.flags() & 0x1000) && !parent) return 0;
	const civ3::Window owner = parent;
	if (owner.flags() & 0x1000) return 0;
	const civ3::ControlList controls = owner.controls();
	bool inserted = false;
	if (!controls.count()) {
		const civ3::ControlNode address = ControlNode(c, allocate(c, controls, sizeof(ControlNodeLayout)).as<ControlNode>());
		controls.first() = address;
		if (address) {
			const civ3::ControlNode node = address;
			node.control() = window;
			node.next() = address;
			node.previous() = address;
			node.allocation() = allocate(c, controls, 4);
			if (node.allocation()) {
				controls.cursor() = address;
				inserted = true;
			}
		}
	} else {
		const civ3::ControlNode first(c, controls.first());
		const civ3::ControlNode tail(c, first.previous());
		const civ3::ControlNode address = ControlNode(c, allocate(c, controls, sizeof(ControlNodeLayout)).as<ControlNode>());
		// Allocation failure still overwrites the tail link in the original.
		tail.next() = address;
		if (address) {
			const civ3::ControlNode node = address;
			node.previous() = tail;
			node.next() = first;
			first.previous() = address;
			controls.cursor() = address;
			node.control() = window;
			node.allocation() = allocate(c, controls, 4);
			inserted = static_cast<bool>(node.allocation());
		}
	}
	if (inserted) {
		controls.index() = controls.count();
		controls.count() += 1;
	}
	if (static_cast<int32_t>(static_cast<uint32_t>(controls.count().get()) - 1) >= 0) {
		controls.index() = 0;
		controls.cursor() = controls.first();
	}
	window.parent() = parent.as<Form>();
	return 0;
}
CIV3_ADAPTER(window_register_control, civ3::engine::window_register_control);
