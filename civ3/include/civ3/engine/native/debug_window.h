#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/timer.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

struct DebugWindowLayout {
	embed<Form> form;
	embed<DrawingFont> font;
	uint32_t pending;
	embed<EngineTimer> timer;
};
// Original DebugWindowLayout.font = 0x574.
// Original DebugWindowLayout.pending = 0x594.
// Original DebugWindowLayout.timer = 0x598.
// Original DebugWindowLayout size = 0x5c8.
struct DebugWindow : View<DebugWindow, DebugWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, font, pending, timer)
};

DebugWindow debug_window_construct(DebugWindow);
void debug_window_destruct(DebugWindow);
void debug_window_reset(DebugWindow);
DebugWindow debug_window_delete(DebugWindow, uint32_t flags);
DebugWindow debug_window_surface_delete(Surface, uint32_t flags);
uint32_t debug_window_initialize();
DebugWindow debug_window_construct_static();
uint32_t debug_window_register();
void debug_window_destroy();

} // namespace civ3::engine

