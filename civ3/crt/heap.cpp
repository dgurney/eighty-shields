#include "civ3/crt/runtime.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "platform/heap.h"

namespace {

uint32_t rounded(uint32_t size) {
	// _heap_alloc at 0x0064a0be rounds the request to 16 bytes.
	return size > 0xffffffe0u ? size : ((size ? size : 1) + 15) & ~15u;
}

} // namespace

civ3::gaddr<void> civ3::crt::malloc(uint32_t size) {
	if (size > 0xffffffe0u) return nullptr;
	return pointer_from_host<void>(platform::heap::allocate(rounded(size)));
}

civ3::gaddr<void> civ3::crt::operator_new(uint32_t size) {
	// _callnewh (0x0064f6d5) reads _pnhHeap (0x00ccf484), but no instruction of the
	// executable writes it or takes its address: its image value is null.
	// A failed allocation therefore has no handler to call or retry.
	return malloc(size);
}

// What the original leaves in eax: the heap's release result, or for a null
// block the exception chain's head, which its path last loaded.
civ3::Word civ3::crt::free(gaddr<void> block) {
	if (block) {
		platform::heap::release(host_buffer(block));
		return 1;
	}
	return 0xffffffffu;
}

civ3::Word civ3::crt::operator_delete(gaddr<void> block) { return free(block); }

civ3::gaddr<void> civ3::crt::realloc(gaddr<void> block, uint32_t size) {
	if (!block) return malloc(size);
	if (!size) {
		free(block);
		return nullptr;
	}
	if (size > 0xffffffe0u) return nullptr;
	return pointer_from_host<void>(platform::heap::reallocate(host_buffer(block), rounded(size)));
}

