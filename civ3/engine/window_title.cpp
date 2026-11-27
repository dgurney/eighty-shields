#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"

namespace civ3::engine {

// At 0x00605290, a shown window redraws its top frame after replacing the title.
void window_set_title(Window window, gaddr<const char> text) {
	if (const gaddr<int8_t> previous = window.title().get()) {
		crt::free(gaddr<void>(previous));
		window.title().set(nullptr);
	}
	if (text) {
		const Bytes source(text);
		const uint32_t size = static_cast<uint32_t>(source.str().size()) + 1;
		const gaddr<void> allocation = crt::malloc(size);
		window.title().set(allocation.as<int8_t>());
		if (!allocation) return;
		Bytes(allocation).copy(source, size);
	}
	if (window_shown(window)) {
		window.draw_frame_surfaces(0);
		window.paint_frame(UiRect::none(), 0);
	}
}

} // namespace civ3::engine

