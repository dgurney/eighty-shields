// Host input services shared by rewritten engine code and Win32 adapters.
#pragma once

#include <cstdint>

namespace rc { struct Cpu; }

namespace platform::input {
uint32_t asynchronous_key_state(rc::Cpu& c, uint32_t key);
uint32_t virtual_key(rc::Cpu& c, uint32_t code, uint32_t type);
uint32_t metric(rc::Cpu& c, uint32_t index);
uint32_t foreground_window(rc::Cpu& c);
bool confine_cursor(rc::Cpu& c, uint32_t rectangle);
int32_t show_cursor(rc::Cpu& c, bool visible);
} // namespace platform::input
