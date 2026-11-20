// Recursive locks are identified by the address their owner passes to other game code.
#pragma once
#include <cstdint>
namespace rc { struct Cpu; }
namespace platform::sync {
void initialize(rc::Cpu& c, uint32_t section);
void destroy(rc::Cpu& c, uint32_t section);
void enter(rc::Cpu& c, uint32_t section);
void leave(rc::Cpu& c, uint32_t section);
bool signal_event(rc::Cpu& c, uint32_t handle, bool set);
uint32_t wait_handles(rc::Cpu& c, uint32_t count, uint32_t handles, bool all, uint32_t timeout);
} // namespace platform::sync
