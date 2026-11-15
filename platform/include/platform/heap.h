#pragma once

#include <cstdint>

namespace rc { struct Cpu; }

namespace platform::heap {

// Heaps backed by TLSF in guest address space. The HLE and native callers
// share the same blocks, including blocks allocated by recompiled code.
uint32_t create();
uint32_t allocate(rc::Cpu& c, uint32_t heap, uint32_t size, bool zero = false);
uint32_t reallocate(rc::Cpu& c, uint32_t heap, uint32_t block, uint32_t size, uint32_t flags = 0);
bool release(uint32_t heap, uint32_t block);

} // namespace platform::heap
