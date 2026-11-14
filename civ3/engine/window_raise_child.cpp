#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(windows_update);

CIV3_THISCALL(window_raise_child, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t child = A(0);
	if (child && !(civ3::Window(c, child).flags() & 0x2000000)) {
		int32_t index = 0;
		while (index < window.descendant_count() && window.descendants()[index] != child) ++index;
		if (index < window.descendant_count()) {
			for (; index > 0; --index) window.descendants()[index] = window.descendants()[index - 1];
			window.descendants()[0] = child;
		}
		civ3::call(c, civ3_windows_update);
	}
	return 0;
}
