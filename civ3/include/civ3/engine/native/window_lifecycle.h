#pragma once

#include "civ3/engine/window_hooks.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

civ3::Window window_construct(rc::Cpu& c, civ3::Window window);
uint32_t window_reset(rc::Cpu& c, civ3::Window window);
uint32_t window_destruct(rc::Cpu& c, civ3::Window window);
uint32_t window_hooks_destruct(rc::Cpu& c, civ3::WindowHooks hooks);

civ3::Window window_delete(rc::Cpu& c, civ3::Window window, uint32_t flags);
civ3::WindowHooks window_hooks_delete(rc::Cpu& c, civ3::WindowHooks hooks, uint32_t flags);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_construct, window_construct);
CIV3_NATIVE(thiscall, civ3::engine::window_reset, window_reset);
CIV3_NATIVE(thiscall, civ3::engine::window_destruct, window_destruct);
CIV3_NATIVE(thiscall, civ3::engine::window_hooks_destruct, window_hooks_destruct);
CIV3_NATIVE(thiscall, civ3::engine::window_delete, window_delete);
CIV3_NATIVE(thiscall, civ3::engine::window_hooks_delete, window_hooks_delete);
