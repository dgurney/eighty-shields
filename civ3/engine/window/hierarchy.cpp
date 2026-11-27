// Window child hierarchy, control list, notification hooks, focus, and modal loop.
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/ui/control_list.h"
#include "civ3/ui/control_node.h"
#include "civ3/ui/controls.h"
#include "platform/host/autotest.h"
#include "platform/input.h"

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

namespace {

CIV3_GLOBAL(the_window_hook_defaults, window_hook_defaults, WindowHookDefaults);
CIV3_GLOBAL(focus_lost, focus_lost, gaddr<Window>);

Window selected(civ3::ControlList list) {
	return list.first() ? *list.cursor()->control() : Window::none();
}

void resize_children(Window window, int32_t capacity) {
	const gaddr<gaddr<Window>> previous = window.descendants().get();
	window.descendant_capacity() = capacity;
	gaddr<gaddr<Window>> replacement = nullptr;
	if (capacity) {
		replacement = crt::malloc(static_cast<uint32_t>(capacity) * sizeof(gaddr<Window>)).as<gaddr<Window>>();
		const auto children = elements(replacement);
		for (int32_t i = 0; i < window.descendant_count(); ++i)
			children[static_cast<uint32_t>(i)] = window.descendants()[i].get();
	}
	if (previous) civ3::crt::free(previous);
	window.descendants().set(replacement);
}

int32_t find_child(civ3::Window window, Window address) {
	int32_t index = 0;
	while (index < window.descendant_count() && window.descendants()[index] != address) ++index;
	return index;
}

civ3::gaddr<void> allocate_control(civ3::ControlList list, uint32_t size) {
	return list.arena() ? civ3::engine::arena_alloc(civ3::Arena(list.arena()), static_cast<int32_t>(size))
	                    : civ3::crt::malloc(size);
}

} // namespace

// 0x0062bf30
void window_hooks_reset(WindowHooks hooks) {
	const WindowHookDefaults defaults = the_window_hook_defaults();
	hooks.hook4() = defaults.hook4();
	hooks.hook8() = defaults.hook8();
	hooks.opened_hook() = defaults.opened_hook();
	hooks.closed_hook() = defaults.closed_hook();
	for (uint32_t i = 0; i < 34; ++i) hooks.event_hooks()[i] = defaults.event_hooks()[i];
}

WindowHooks window_hooks_construct(WindowHooks hooks) {
	hooks.vtable() = CIV3_VTABLE(window_hooks_vtable);
	window_hooks_reset(hooks);
	return hooks;
}

void window_grow_children(Window window) {
	resize_children(window, window.descendant_capacity() + 10);
}

void window_shrink_children(Window window) {
	const int32_t capacity = window.descendant_capacity();
	if (capacity == 0 || capacity >= 10) resize_children(window, capacity - 10);
}

void window_add_child(Window window, Window child) {
	if (!child) return;
	if (window.descendant_capacity() < window.descendant_count() + 1)
		window_grow_children(window);
	int32_t index = window.descendant_count();
	if (!(child.flags() & 0x2000000)) {
		while (index > 0) {
			window.descendants()[index] = window.descendants()[index - 1];
			--index;
		}
	}
	window.descendants()[index] = child;
	window.descendant_count() += 1;
}

void window_remove_child(Window window, Window child) {
	if (!child) return;
	const int32_t index = find_child(window, child);
	if (index < window.descendant_count()) {
		window.descendant_count() -= 1;
		child.close();
		for (int32_t i = index; i < window.descendant_count(); ++i)
			window.descendants()[i] = window.descendants()[i + 1];
	}
	if (window.descendant_count() <= window.descendant_capacity() - 10)
		window_shrink_children(window);
}

uint32_t window_raise_child(Window window, Window child) {
	if (child && !(child.flags() & 0x2000000)) {
		int32_t index = find_child(window, child);
		if (index < window.descendant_count()) {
			for (; index > 0; --index) window.descendants()[index] = window.descendants()[index - 1];
			window.descendants()[0] = child;
		}
		windows_update();
	}
	return 0;
}

uint32_t window_register_control(const civ3::Window window, const civ3::Window parent) {
	if ((window.flags() & 0x200000) || (window.style() & 8)) return 0;
	if ((window.flags() & 0x1000) && !parent) return 0;
	const civ3::Window owner = parent;
	if (owner.flags() & 0x1000) return 0;
	const civ3::ControlList controls = owner.controls();
	bool inserted = false;
	if (!controls.count()) {
		const civ3::ControlNode address = ControlNode(allocate_control(controls, sizeof(ControlNodeLayout)).as<ControlNode>());
		controls.first() = address;
		if (address) {
			const civ3::ControlNode node = address;
			node.control() = window;
			node.next() = address;
			node.previous() = address;
			node.allocation() = allocate_control(controls, 4);
			if (node.allocation()) {
				controls.cursor() = address;
				inserted = true;
			}
		}
	} else {
		const civ3::ControlNode first(controls.first());
		const civ3::ControlNode tail(first.previous());
		const civ3::ControlNode address = ControlNode(allocate_control(controls, sizeof(ControlNodeLayout)).as<ControlNode>());
		// Allocation failure still overwrites the tail link in the original.
		tail.next() = address;
		if (address) {
			const civ3::ControlNode node = address;
			node.previous() = tail;
			node.next() = first;
			first.previous() = address;
			controls.cursor() = address;
			node.control() = window;
			node.allocation() = allocate_control(controls, 4);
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

// 0x00605400: push modal window onto stack (max 4), open it, and pump frames until closed or poll returns 0.
uint32_t window_run_modal(Window window, uint32_t flags, Code<uint32_t()> poll, Window other) {
	const platform::host::autotest::WaitSite wait_site(0x00605400u /* window_run_modal */);
	const WindowSystemState state = window_system();
	const int32_t count = state.modal_count();
	if (count >= 4) return 0;
	modal_windows()[count] = window;
	modal_companions()[count] = other;
	state.modal_window() = window;
	state.modal_count() = count + 1;
	state.hovered_window() = nullptr;
	state.secondary_hovered_window() = nullptr;
	if (const Window previous = *state.input_holder(); previous && previous != window) {
		previous.released();
		state.input_holder() = nullptr;
	}
	state.keyboard_focus() = nullptr;
	if (other) {
		state.modal_other() = other;
		other.open(0);
	}
	if (!(flags & 2)) window.open(0);
	game_prepare_screens();
	platform::input::set_cursor(platform::input::load_cursor(0, 0x7f00));
	if (flags & 2) return 0;
	while (*state.modal_window() == window && window.is_running_modal()) {
		if (poll && !poll()) {
			if (const Window current = *state.modal_window()) current.end_modal();
			return 1;
		}
		pump_frame();
	}
	return 0;
}

} // namespace civ3::engine
