#pragma once

#include <cstddef>
#include <functional>

namespace platform::heap {

// The native C runtimes share this allocator. The caller supplies the
// requested size, including its runtime's rounding where that is observable.
void* allocate(size_t bytes);
void* reallocate(void* block, size_t bytes);
void release(void* block);
size_t size(const void* block);
struct Usage { size_t blocks, bytes; };
Usage usage();
size_t available(const void* pointer);
using Visitor = std::function<void(const void*, size_t)>;
void visit_blocks(const Visitor& visit);

} // namespace platform::heap
