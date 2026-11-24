// Owned windows keep their drawing order in an array grown ten at a time.
#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"

CIV3_HAND_WRITTEN(window_grow_children);
CIV3_HAND_WRITTEN(window_shrink_children);

namespace {

void resize(rc::Cpu& c, civ3::Window window, int32_t capacity) {
	const uint32_t previous = window.descendants().get();
	window.descendant_capacity() = capacity;
	uint32_t replacement = 0;
	if (capacity) {
		replacement = civ3::direct<civ3::crt::malloc>(c, static_cast<uint32_t>(capacity) * 4).addr;
		for (int32_t i = 0; i < window.descendant_count(); ++i)
			rc::wr32(c.mem, replacement + static_cast<uint32_t>(i) * 4, window.descendants()[i]);
	}
	if (previous) civ3::direct<civ3::crt::free>(c, previous);
	window.descendants().set(replacement);
}

int32_t find(civ3::Window window, uint32_t address) {
	int32_t index = 0;
	while (index < window.descendant_count() && window.descendants()[index] != address) ++index;
	return index;
}

} // namespace

CIV3_THISCALL(window_grow_children, 0) {
	const civ3::Window window(c, c.ecx);
	resize(c, window, window.descendant_capacity() + 10);
	return 0;
}

CIV3_THISCALL(window_shrink_children, 0) {
	const civ3::Window window(c, c.ecx);
	const int32_t capacity = window.descendant_capacity();
	if (capacity == 0 || capacity >= 10) resize(c, window, capacity - 10);
	return 0;
}

CIV3_THISCALL(window_add_child, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t child = A(0);
	if (!child) return 0;
	if (window.descendant_capacity() < window.descendant_count() + 1)
		civ3::call_method(c, civ3_window_grow_children, window.addr);
	int32_t index = window.descendant_count();
	if (!(civ3::Window(c, child).flags() & 0x2000000)) {
		while (index > 0) {
			window.descendants()[index] = window.descendants()[index - 1];
			--index;
		}
	}
	window.descendants()[index] = child;
	window.descendant_count() += 1;
	return 0;
}

CIV3_THISCALL(window_remove_child, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t child = A(0);
	if (!child) return 0;
	const int32_t index = find(window, child);
	if (index < window.descendant_count()) {
		window.descendant_count() -= 1;
		civ3::call_virtual(c, child, civ3::Window::close_slot);
		for (int32_t i = index; i < window.descendant_count(); ++i)
			window.descendants()[i] = window.descendants()[i + 1];
		// The slot past the count keeps the last child, which may have been
		// on the stack. Every reader of the array stops at the count, and an
		// add writes the slot before the count reaches it.
		civ3::frame_pointer_left(c, window.descendants().get() + 4 * static_cast<uint32_t>(window.descendant_count()));
	}
	if (window.descendant_count() <= window.descendant_capacity() - 10)
		civ3::call_method(c, civ3_window_shrink_children, window.addr);
	return 0;
}
