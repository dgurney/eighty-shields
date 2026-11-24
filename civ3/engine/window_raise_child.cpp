#include "civ3/engine/native/window_raise_child.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(windows_update);

uint32_t civ3::engine::window_raise_child(rc::Cpu& c, const civ3::Window window, const uint32_t child) {
	if (child && !(civ3::Window(c, child).flags() & 0x2000000)) {
		int32_t index = 0;
		while (index < window.descendant_count() && window.descendants()[index] != child) ++index;
		if (index < window.descendant_count()) {
			for (; index > 0; --index) window.descendants()[index] = window.descendants()[index - 1];
			window.descendants()[0] = child;
		}
		civ3::direct<civ3::engine::windows_update>(c);
	}
	return 0;
}
CIV3_ADAPTER(window_raise_child, civ3::engine::window_raise_child);
