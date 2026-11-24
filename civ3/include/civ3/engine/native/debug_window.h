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
static_assert(offsetof(DebugWindowLayout, font) == 0x574);
static_assert(offsetof(DebugWindowLayout, pending) == 0x594);
static_assert(offsetof(DebugWindowLayout, timer) == 0x598);
static_assert(sizeof(DebugWindowLayout) == 0x5c8);

struct DebugWindow : View<DebugWindow, DebugWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, font, pending, timer)
};

DebugWindow debug_window_construct(rc::Cpu&, DebugWindow);
void debug_window_destruct(rc::Cpu&, DebugWindow);
void debug_window_reset(rc::Cpu&, DebugWindow);
DebugWindow debug_window_delete(rc::Cpu&, DebugWindow, uint32_t flags);
DebugWindow debug_window_surface_delete(rc::Cpu&, Surface, uint32_t flags);
uint32_t debug_window_initialize(rc::Cpu&);
DebugWindow debug_window_construct_static(rc::Cpu&);
uint32_t debug_window_register(rc::Cpu&);
void debug_window_destroy(rc::Cpu&);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::debug_window_construct, debug_window_construct);
CIV3_NATIVE(thiscall, civ3::engine::debug_window_destruct, debug_window_destruct);
CIV3_NATIVE(thiscall, civ3::engine::debug_window_reset, debug_window_reset);
CIV3_NATIVE(thiscall, civ3::engine::debug_window_delete, debug_window_delete);
CIV3_NATIVE(thiscall, civ3::engine::debug_window_surface_delete, debug_window_surface_delete);
CIV3_NATIVE(cdecl, civ3::engine::debug_window_initialize, debug_window_initialize);
CIV3_NATIVE(cdecl, civ3::engine::debug_window_construct_static, debug_window_construct_static);
CIV3_NATIVE(cdecl, civ3::engine::debug_window_register, debug_window_register);
CIV3_NATIVE(cdecl, civ3::engine::debug_window_destroy, debug_window_destroy);
