// Owned windows keep their drawing order in an array grown ten at a time.
#include "civ3/ui/controls.h"
#include "civ3/guest/bytes.h"
#include "civ3/crt/runtime.h"

namespace civ3::engine {
void window_grow_children(rc::Cpu& c, Window window);
void window_shrink_children(rc::Cpu& c, Window window);
}
CIV3_NATIVE(thiscall, civ3::engine::window_grow_children, window_grow_children);
CIV3_NATIVE(thiscall, civ3::engine::window_shrink_children, window_shrink_children);

namespace civ3::engine {
namespace {

void resize(rc::Cpu& c, Window window, int32_t capacity) {
	const gaddr<gaddr<Window>> previous = window.descendants().get();
	window.descendant_capacity() = capacity;
	gaddr<gaddr<Window>> replacement = nullptr;
	if (capacity) {
		replacement = direct<crt::malloc>(c, static_cast<uint32_t>(capacity) * sizeof(uint32_t)).as<gaddr<Window>>();
		const auto children = elements(c, replacement);
		for (int32_t i = 0; i < window.descendant_count(); ++i)
			children[static_cast<uint32_t>(i)] = window.descendants()[i].get();
	}
	if (previous) civ3::direct<civ3::crt::free>(c, previous);
	window.descendants().set(replacement);
}

int32_t find(civ3::Window window, Window address) {
	int32_t index = 0;
	while (index < window.descendant_count() && window.descendants()[index] != address) ++index;
	return index;
}

} // namespace

void window_grow_children(rc::Cpu& c, Window window) {
	resize(c, window, window.descendant_capacity() + 10);
}

void window_shrink_children(rc::Cpu& c, Window window) {
	const int32_t capacity = window.descendant_capacity();
	if (capacity == 0 || capacity >= 10) resize(c, window, capacity - 10);
}

void window_add_child(rc::Cpu& c, Window window, Window child) {
	if (!child) return;
	if (window.descendant_capacity() < window.descendant_count() + 1)
		direct<window_grow_children>(c, window);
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

void window_remove_child(rc::Cpu& c, Window window, Window child) {
	if (!child) return;
	const int32_t index = find(window, child);
	if (index < window.descendant_count()) {
		window.descendant_count() -= 1;
		child.close(c);
		for (int32_t i = index; i < window.descendant_count(); ++i)
			window.descendants()[i] = window.descendants()[i + 1];
		// The slot past the count keeps the last child, which may have been
		// on the stack. Every reader of the array stops at the count, and an
		// add writes the slot before the count reaches it.
		civ3::frame_pointer_left(c, window.descendants()[window.descendant_count()].ptr());
	}
	if (window.descendant_count() <= window.descendant_capacity() - 10)
		direct<window_shrink_children>(c, window);
}

} // namespace civ3::engine

CIV3_ADAPTER(window_grow_children, civ3::engine::window_grow_children);
CIV3_ADAPTER(window_shrink_children, civ3::engine::window_shrink_children);
CIV3_ADAPTER(window_add_child, civ3::engine::window_add_child);
CIV3_ADAPTER(window_remove_child, civ3::engine::window_remove_child);
