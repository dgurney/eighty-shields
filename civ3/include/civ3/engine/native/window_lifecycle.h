#pragma once

#include "civ3/engine/window_hooks.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

civ3::Window window_construct(civ3::Window window);
uint32_t window_reset(civ3::Window window);
uint32_t window_destruct(civ3::Window window);
uint32_t window_hooks_destruct(civ3::WindowHooks hooks);

civ3::Window window_delete(civ3::Window window, uint32_t flags);
civ3::WindowHooks window_hooks_delete(civ3::WindowHooks hooks, uint32_t flags);

} // namespace civ3::engine

