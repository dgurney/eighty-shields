#include "platform/heap.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

#if defined(__clang__)
#if __has_feature(memory_sanitizer)
#include <sanitizer/msan_interface.h>
#endif
#endif

namespace platform::heap {

namespace {
// Keep the allocation's extent outside its payload. The allocator's bounds
// are then also the bounds seen by a host memory checker.
std::mutex block_mutex;
std::map<const void*, size_t, std::less<>> sizes;

void mark_new_bytes([[maybe_unused]] void* block, [[maybe_unused]] size_t bytes) {
#if defined(__clang__)
#if __has_feature(memory_sanitizer)
	__msan_allocated_memory(block, bytes);
#endif
#endif
}
}

void* allocate(size_t bytes) {
	if (bytes > PTRDIFF_MAX) return nullptr;
	void* block = std::calloc(1, std::max<size_t>(bytes, 1));
	if (block) {
		mark_new_bytes(block, bytes);
		std::lock_guard lock(block_mutex);
		sizes.emplace(block, bytes);
	}
	return block;
}

void release(void* block) {
	if (!block) return;
	{
		std::lock_guard lock(block_mutex);
		sizes.erase(block);
	}
	std::free(block);
}

size_t size(const void* block) {
	std::lock_guard lock(block_mutex);
	return sizes.at(block);
}

void visit_blocks(const Visitor& visit) {
	std::lock_guard lock(block_mutex);
	for (const auto& [block, bytes] : sizes) visit(block, bytes);
}

Usage usage() {
	std::lock_guard lock(block_mutex);
	Usage result{sizes.size(), 0};
	for (const auto& block : sizes) result.bytes += block.second;
	return result;
}

size_t available(const void* pointer) {
	std::lock_guard lock(block_mutex);
	auto it = sizes.upper_bound(pointer);
	if (it == sizes.begin()) return 0;
	--it;
	const auto offset = reinterpret_cast<uintptr_t>(pointer) - reinterpret_cast<uintptr_t>(it->first);
	return offset < it->second ? it->second - offset : 0;
}

void* reallocate(void* block, size_t bytes) {
	if (!block) return allocate(bytes);
	if (!bytes) {
		release(block);
		return nullptr;
	}
	if (bytes > PTRDIFF_MAX) return nullptr;
	std::lock_guard lock(block_mutex);
	auto extent = sizes.extract(block);
	if (extent.empty()) return nullptr;
	const size_t old_size = extent.mapped();
	void* result = std::realloc(block, bytes);
	if (result) {
		if (bytes > old_size) {
			auto* tail = static_cast<uint8_t*>(result) + old_size;
			std::memset(tail, 0, bytes - old_size);
			mark_new_bytes(tail, bytes - old_size);
		}
		extent.key() = result;
		extent.mapped() = bytes;
	}
	sizes.insert(std::move(extent));
	return result;
}

} // namespace platform::heap
