// A window registered as a control of `parent`: appended to the parent's ring of
// controls (its node and the node's word from the ring's arena, or the heap),
// which then points at its first; a failed node allocation still overwrites
// the tail's link, as the original (docs/re/engine-windows.md, "Controls").
#include "civ3/ui/controls.h"
#include "civ3/ui/control_node.h"
#include "civ3/crt/runtime.h"

CIV3_HAND_WRITTEN(arena_alloc);

namespace {
uint32_t allocate(rc::Cpu& c, civ3::ControlList list, uint32_t size) {
	return list.arena() ? civ3::call_method(c, civ3_arena_alloc, list.arena(), {size})
	                    : civ3::direct<civ3::crt::malloc>(c, size).addr;
}
}

CIV3_THISCALL(window_register_control, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t parent = A(0);
	if ((window.flags() & 0x200000) || (window.style() & 8)) return 0;
	if ((window.flags() & 0x1000) && !parent) return 0;
	const civ3::Window owner(c, parent);
	if (owner.flags() & 0x1000) return 0;
	const civ3::ControlList controls = owner.controls();
	bool inserted = false;
	if (!controls.count()) {
		const uint32_t address = allocate(c, controls, 0x1c);
		controls.first() = address;
		if (address) {
			const civ3::ControlNode node(c, address);
			node.control() = window.addr;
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
		const uint32_t address = allocate(c, controls, 0x1c);
		// Allocation failure still overwrites the tail link in the original.
		tail.next() = address;
		if (address) {
			const civ3::ControlNode node(c, address);
			node.previous() = tail.addr;
			node.next() = first.addr;
			first.previous() = address;
			controls.cursor() = address;
			node.control() = window.addr;
			node.allocation() = allocate(c, controls, 4);
			inserted = node.allocation() != 0;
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
	window.parent() = parent;
	return 0;
}
