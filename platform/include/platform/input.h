// Host input services shared by rewritten engine code and Win32 adapters.
#pragma once

#include <cstdint>

namespace platform::input {
uint32_t asynchronous_key_state(uint32_t key);
uint32_t virtual_key(uint32_t code, uint32_t type);
uint32_t metric(uint32_t index);
uint32_t foreground_window();
uint32_t confine_cursor(bool confined);
int32_t show_cursor(bool visible);
// A cursor of `module` (0 for the system's, `name` an IDC_ id), and the one
// shown, which gives the previous one back.
uint32_t load_cursor(uint32_t module, uint32_t name);
uint32_t set_cursor(uint32_t cursor);
uint32_t key_state(uint32_t key);
uint32_t cursor();
bool release_capture();
} // namespace platform::input
