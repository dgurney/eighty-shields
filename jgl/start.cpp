// jgl.dll startup (0x10050260): initialize display-mode list growth factors.

#include "jgl/graphsy.h"
#include "civ3/guest/jgl_override.h"

#include <mutex>

namespace jgl::startup {
uint32_t attach(uint32_t, uint32_t, uint32_t);
}

void jgl::initialize_display_lists() {
	static std::once_flag initialized;
	std::call_once(initialized, [&] {
		the_display_modes().growth() = 1;
		the_display_mode_records().growth() = 1;
	});
}

uint32_t jgl::startup::attach(uint32_t, uint32_t, uint32_t) {
	initialize_display_lists();
	return 1;
}

