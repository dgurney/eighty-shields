// Window child hierarchy, control list, notification hooks, focus, and modal loop.
#include "civ3/crt/runtime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/ui/control_list.h"
#include "civ3/ui/control_node.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/state.h"
#include "platform/host/autotest.h"
#include "platform/input.h"

namespace civ3::ui {

void clear_control_list(ControlList* list) {
	if (list->first) {
		if (!list->arena) {
			for (int32_t i = 0; i < list->count; ++i) {
				ControlNode* node(list->first);
				list->cursor = node->next;
				if (void* const allocation = node->allocation) civ3::crt::free(allocation);
				node->allocation = nullptr;
				civ3::crt::free(node);
				list->first = list->cursor;
			}
		}
		list->first = 0;
		list->count = 0;
	}
	list->index = 0;
}

} // namespace civ3::ui

namespace civ3::engine {

namespace {

Window* selected(civ3::ControlList* list) {
	return list->first ? list->cursor->control : nullptr;
}

void resize_children(Window* window, int32_t capacity) {
	Window** const previous = window->descendants;
	window->descendant_capacity = capacity;
	Window** replacement = nullptr;
	if (capacity) {
		replacement = static_cast<Window**>(crt::malloc(static_cast<uint32_t>(capacity) * sizeof(Window*)));
		const auto children = replacement;
		for (int32_t i = 0; i < window->descendant_count; ++i)
			children[i] = window->descendants[i];
	}
	if (previous) civ3::crt::free(previous);
	window->descendants = replacement;
}

int32_t find_child(civ3::Window* window, Window* address) {
	int32_t index = 0;
	while (index < window->descendant_count && window->descendants[index] != address) ++index;
	return index;
}

void* allocate_control(civ3::ControlList* list, uint32_t size) {
	return list->arena ? static_cast<civ3::Arena*>(list->arena)->Arena::alloc(static_cast<int32_t>(size))
	                    : civ3::crt::malloc(size);
}

} // namespace

} // namespace civ3::engine

civ3::WindowHooks::WindowHooks() { WindowHooks::reset_hooks(); }
civ3::WindowHooks::~WindowHooks() { WindowHooks::reset_hooks(); }

// The list as the window's constructor leaves it: empty, with no arena.
civ3::ControlList::ControlList() {
	first = 0;
	cursor = 0;
	count = 0;
	index = 0;
	arena = 0;
}
civ3::ControlList::~ControlList() { ui::clear_control_list(this); }

// 0x0062bf30
void civ3::WindowHooks::reset_hooks() {
	WindowHooks* hooks = this;
	WindowHookDefaults* defaults = &window_hook_defaults();
	hooks->hook4 = defaults->hook4;
	hooks->hook8 = defaults->hook8;
	hooks->opened_hook = defaults->opened_hook;
	hooks->closed_hook = defaults->closed_hook;
	for (uint32_t i = 0; i < 34; ++i) hooks->event_hooks[i] = defaults->event_hooks[i];
}

namespace civ3::engine {

void window_grow_children(Window* window) {
	resize_children(window, window->descendant_capacity + 10);
}

void window_shrink_children(Window* window) {
	const int32_t capacity = window->descendant_capacity;
	if (capacity == 0 || capacity >= 10) resize_children(window, capacity - 10);
}

} // namespace civ3::engine

void civ3::Window::add_child(Window* child) {
	Window* window = this;
	if (!child) return;
	if (window->descendant_capacity < window->descendant_count + 1)
		engine::window_grow_children(window);
	int32_t index = window->descendant_count;
	if (!(child->flags & 0x2000000)) {
		while (index > 0) {
			window->descendants[index] = window->descendants[index - 1];
			--index;
		}
	}
	window->descendants[index] = child;
	window->descendant_count += 1;
}

void civ3::Window::remove_child(Window* child) {
	Window* window = this;
	if (!child) return;
	const int32_t index = engine::find_child(window, child);
	if (index < window->descendant_count) {
		window->descendant_count -= 1;
		child->close();
		for (int32_t i = index; i < window->descendant_count; ++i)
			window->descendants[i] = window->descendants[i + 1];
	}
	if (window->descendant_count <= window->descendant_capacity - 10)
		engine::window_shrink_children(window);
}

uint32_t civ3::Window::raise_child(Window* child) {
	Window* window = this;
	if (child && !(child->flags & 0x2000000)) {
		int32_t index = engine::find_child(window, child);
		if (index < window->descendant_count) {
			for (; index > 0; --index) window->descendants[index] = window->descendants[index - 1];
			window->descendants[0] = child;
		}
		engine::windows_update();
	}
	return 0;
}

uint32_t civ3::Window::register_control(civ3::Window* parent) {
	Window* window = this;
	if ((window->flags & 0x200000) || (window->style & 8)) return 0;
	if ((window->flags & 0x1000) && !parent) return 0;
	civ3::Window* owner = parent;
	if (owner->flags & 0x1000) return 0;
	civ3::ControlList* controls = &owner->controls;
	bool inserted = false;
	if (!controls->count) {
		civ3::ControlNode* address = static_cast<ControlNode*>(engine::allocate_control(controls, sizeof(ControlNode)));
		controls->first = address;
		if (address) {
			civ3::ControlNode* node = address;
			node->control = window;
			node->next = address;
			node->previous = address;
			node->allocation = engine::allocate_control(controls, 4);
			if (node->allocation) {
				controls->cursor = address;
				inserted = true;
			}
		}
	} else {
		civ3::ControlNode* first(controls->first);
		civ3::ControlNode* tail(first->previous);
		civ3::ControlNode* address = static_cast<ControlNode*>(engine::allocate_control(controls, sizeof(ControlNode)));
		// Allocation failure still overwrites the tail link in the original.
		tail->next = address;
		if (address) {
			civ3::ControlNode* node = address;
			node->previous = tail;
			node->next = first;
			first->previous = address;
			controls->cursor = address;
			node->control = window;
			node->allocation = engine::allocate_control(controls, 4);
			inserted = static_cast<bool>(node->allocation);
		}
	}
	if (inserted) {
		controls->index = controls->count;
		controls->count += 1;
	}
	if (static_cast<int32_t>(static_cast<uint32_t>(controls->count) - 1) >= 0) {
		controls->index = 0;
		controls->cursor = controls->first;
	}
	window->parent = static_cast<Form*>(parent);
	return 0;
}

void civ3::Window::unregister_control() {
	Window* window = this;
	Window* parent = static_cast<Window*>(window->parent);
	if (!parent) return;
	civ3::ControlList* controls = &parent->controls;
	if (!controls->first) return;
	for (int32_t i = 0; i < controls->count; ++i) {
		civ3::ControlNode* node(controls->cursor);
		if (node->control == window) {
			static_cast<civ3::ControlNode*>(node->next)->previous = node->previous;
			static_cast<civ3::ControlNode*>(node->previous)->next = node->next;
			if (node == controls->first) controls->first = node->next;
			controls->cursor = node->next;
			if (!controls->arena) {
				if (void* const allocation = node->allocation) civ3::crt::free(allocation);
				node->allocation = nullptr;
				civ3::crt::free(node);
			}
			controls->count -= 1;
			break;
		}
		controls->cursor = node->next;
	}
	if (!controls->count) controls->first = 0;
	controls->index = controls->count - 1;
}

namespace civ3::engine {

ControlList* control_list_delete(ControlList* controls, uint32_t flags) {
	controls->~ControlList();
	if (flags & 1) crt::operator_delete(controls);
	return controls;
}

} // namespace civ3::engine

void civ3::Window::advance_focus() {
	Window* window = this;
	if (!window->parent) return;
	civ3::ControlList* controls = &static_cast<civ3::Window*>(window->parent)->controls;
	if (controls->count <= 1) return;
	civ3::ui::set_focus_lost(engine::selected(controls));
	for (int32_t i = 0; i < controls->count; ++i) {
		if (controls->first) {
			controls->cursor = static_cast<civ3::ControlNode*>(controls->cursor)->next;
			controls->index += 1;
			if (controls->index == controls->count) controls->index = 0;
		}
		if (engine::selected(controls)->Window::shown()) break;
	}
	if (engine::selected(controls) != focus_lost()) {
		window->set_focus(0);
		civ3::ControlList* after = &static_cast<civ3::Window*>(window->parent)->controls;
		Window* focused = engine::selected(after);
		if (after->first && focused) focused->set_focus(1);
	}
}

// 0x00605400: push modal window onto stack (max 4), open it, and pump frames until closed or poll returns 0.
uint32_t civ3::Window::run_modal(uint32_t flags, uint32_t (*poll)(), Window* other) {
	Window* window = this;
	const platform::host::autotest::WaitSite wait_site(0x00605400u /* window_run_modal */);
	engine::WindowSystemState* state = &engine::window_system();
	const int32_t count = state->modal_count;
	if (count >= 4) return 0;
	engine::modal_windows()[count] = window;
	engine::modal_others()[count] = other;
	state->modal_window = window;
	state->modal_count = count + 1;
	state->hovered_window = nullptr;
	state->secondary_hovered_window = nullptr;
	if (Window* previous = state->input_holder; previous && previous != window) {
		previous->released();
		state->input_holder = nullptr;
	}
	state->keyboard_focus = nullptr;
	if (other) {
		state->modal_other = other;
		other->open(0);
	}
	if (!(flags & 2)) window->open(0);
	engine::game_prepare_screens();
	platform::input::set_cursor(platform::input::SystemCursor::arrow);
	if (flags & 2) return 0;
	while (state->modal_window == window && window->is_running_modal()) {
		if (poll && !poll()) {
			if (Window* current = state->modal_window) current->end_modal();
			return 1;
		}
		engine::pump_frame();
	}
	return 0;
}

