// Allocation adapters use the platform's heap in the game. The differential
// tester substitutes the original entry points, as for platform streams.
#include "platform/heap.h"

#include <cstdlib>

namespace platform::heap {

uint32_t create() { std::abort(); }
uint32_t allocate(rc::Cpu&, uint32_t, uint32_t, bool) { std::abort(); }
uint32_t reallocate(rc::Cpu&, uint32_t, uint32_t, uint32_t, uint32_t) { std::abort(); }
bool release(uint32_t, uint32_t) { std::abort(); }

} // namespace platform::heap
