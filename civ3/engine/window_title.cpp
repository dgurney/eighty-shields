#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"

namespace civ3::engine {

// At 0x00605290, a shown window redraws its top frame after replacing the title.
void window_set_title(rc::Cpu& c, Window window, gaddr<const char> text) {
	if (const gaddr<int8_t> previous = window.title().get()) {
		direct<crt::free>(c, gaddr<void>(previous));
		window.title().set(nullptr);
	}
	if (text) {
		const Bytes source(c, text);
		const uint32_t size = static_cast<uint32_t>(source.str().size()) + 1;
		const gaddr<void> allocation = direct<crt::malloc>(c, size);
		window.title().set(allocation.as<int8_t>());
		if (!allocation) return;
		Bytes(c, allocation).copy(source, size);
	}
	if (direct<window_shown>(c, window)) {
		window.draw_frame_surfaces(c, 0);
		window.paint_frame(c, UiRect::none(c), 0);
	}
}

} // namespace civ3::engine

CIV3_ADAPTER(window_set_title, civ3::engine::window_set_title);
