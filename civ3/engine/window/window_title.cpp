#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"

#include <cstring>

namespace civ3::engine {

// At 0x00605290, a shown window redraws its top frame after replacing the title.
void window_set_title(Window* window, const char* text) {
	if (char* const previous = window->title) {
		crt::free(static_cast<void*>(previous));
		window->title = nullptr;
	}
	if (text) {
		const char* const source = text;
		const auto size = static_cast<uint32_t>(std::strlen(source)) + 1;
		char* const allocation = static_cast<char*>(crt::malloc(size));
		window->title = allocation;
		if (!allocation) return;
		std::memmove(allocation, source, size);
	}
	if (window_shown(window)) {
		window->draw_frame_surfaces(0);
		window->paint_frame(nullptr, 0);
	}
}

} // namespace civ3::engine

