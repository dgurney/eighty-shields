// Recursive locks are identified by the address their owner passes to other game code.
#pragma once
#include <cstdint>
namespace rc { struct Cpu; }
namespace platform::sync {
void initialize(const void* section);
void destroy(const void* section);
void enter(const void* section);
void leave(const void* section);
bool signal_event(rc::Cpu& c, uint32_t handle, bool set);
} // namespace platform::sync
