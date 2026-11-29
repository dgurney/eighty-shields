#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"

#include <cstring>

namespace civ3::engine {

// At 0x00605290, a shown window redraws its top frame after replacing the title.
void window_set_title(Window window, gaddr<const char> text) {
	if (const gaddr<char> previous = window.title().get()) {
		crt::free(gaddr<void>(previous));
		window.title().set(nullptr);
	}
	if (text) {
		const char* const source = civ3::chars(text);
		const auto size = static_cast<uint32_t>(std::strlen(source)) + 1;
		const gaddr<char> allocation = crt::malloc(size).as<char>();
		window.title().set(allocation);
		if (!allocation) return;
		std::memmove(civ3::chars(allocation), source, size);
	}
	if (window_shown(window)) {
		window.draw_frame_surfaces(0);
		window.paint_frame(UiRect::none(), 0);
	}
}

} // namespace civ3::engine

