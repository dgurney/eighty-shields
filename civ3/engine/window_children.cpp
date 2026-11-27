// Owned windows keep their drawing order in an array grown ten at a time.
#include "civ3/ui/controls.h"
#include "civ3/guest/bytes.h"
#include "civ3/crt/runtime.h"

namespace civ3::engine {
void window_grow_children(Window window);
void window_shrink_children(Window window);
}
namespace civ3::engine {
namespace {

void resize(Window window, int32_t capacity) {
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

int32_t find(civ3::Window window, Window address) {
	int32_t index = 0;
	while (index < window.descendant_count() && window.descendants()[index] != address) ++index;
	return index;
}

} // namespace

void window_grow_children(Window window) {
	resize(window, window.descendant_capacity() + 10);
}

void window_shrink_children(Window window) {
	const int32_t capacity = window.descendant_capacity();
	if (capacity == 0 || capacity >= 10) resize(window, capacity - 10);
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
	const int32_t index = find(window, child);
	if (index < window.descendant_count()) {
		window.descendant_count() -= 1;
		child.close();
		for (int32_t i = index; i < window.descendant_count(); ++i)
			window.descendants()[i] = window.descendants()[i + 1];
		// The slot past the count keeps the last child, which may have been
		// on the stack. Every reader of the array stops at the count, and an
		// add writes the slot before the count reaches it.

	}
	if (window.descendant_count() <= window.descendant_capacity() - 10)
		window_shrink_children(window);
}

} // namespace civ3::engine

