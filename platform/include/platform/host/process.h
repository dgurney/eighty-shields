#pragma once

#include <cstdint>

namespace platform::host {

// Window ownership, message queues and named mutexes share these IDs.
// A host worker outside the game's thread lifecycle has ID zero.
uint32_t attach_thread_id();
uint32_t current_thread_id();
void detach_thread_id();

// Process services run their cleanup in registration order even when the
// game quits without running C++ static destructors.
void at_process_exit(void (*cleanup)());
[[noreturn]] void process_exit(uint32_t code);

#ifdef CIV3_SHADOW
bool in_shadow_copy();
void enter_shadow_copy(void (*ended)(uint32_t code));
#endif

} // namespace platform::host
