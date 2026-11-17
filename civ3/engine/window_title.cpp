#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"

#include <cstring>

CIV3_HAND_WRITTEN(window_shown);

CIV3_THISCALL(window_set_title, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t text = A(0), previous = window.title().get();
	if (previous) {
		civ3::direct<civ3::crt::free>(c, previous);
		window.title().set(0);
	}
	if (text) {
		const char* source = reinterpret_cast<const char*>(c.mem + text);
		const size_t size = std::strlen(source) + 1;
		const uint32_t copy = civ3::direct<civ3::crt::malloc>(c, static_cast<uint32_t>(size)).addr;
		window.title().set(copy);
		if (!copy) return 0;
		civ3::guest_copy(c.mem, copy, source, size);
	}
	if (civ3::call_method(c, civ3_window_shown, window.addr)) {
		civ3::call_virtual(c, window.addr, 0x138, {0});
		civ3::call_virtual(c, window.addr, 0x140, {0, 0});
	}
	return 0;
}
