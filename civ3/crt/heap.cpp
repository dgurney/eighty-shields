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

civ3::gaddr<void> civ3::crt::malloc(rc::Cpu& c, uint32_t size) {
	if (size > 0xffffffe0u) return nullptr;
	return pointer_from_host<void>(c, platform::heap::allocate(rounded(size)));
}

civ3::gaddr<void> civ3::crt::operator_new(rc::Cpu& c, uint32_t size) {
	// _callnewh (0x0064f6d5) reads _pnhHeap (0x00ccf484), but no instruction of the
	// executable writes it or takes its address: its image value is null.
	// A failed allocation therefore has no handler to call or retry.
	return malloc(c, size);
}

// What the original leaves in eax: the heap's release result, or for a null
// block the exception chain's head, which its path last loaded.
civ3::Word civ3::crt::free(rc::Cpu& c, gaddr<void> block) {
	if (block) {
		platform::heap::release(host_buffer(c, block));
		return 1;
	}
	return 0xffffffffu;
}

civ3::Word civ3::crt::operator_delete(rc::Cpu& c, gaddr<void> block) { return free(c, block); }

civ3::gaddr<void> civ3::crt::realloc(rc::Cpu& c, gaddr<void> block, uint32_t size) {
	if (!block) return malloc(c, size);
	if (!size) {
		free(c, block);
		return nullptr;
	}
	if (size > 0xffffffe0u) return nullptr;
	return pointer_from_host<void>(c, platform::heap::reallocate(host_buffer(c, block), rounded(size)));
}

CIV3_ADAPTER(malloc, civ3::crt::malloc);
CIV3_ADAPTER(operator_new, civ3::crt::operator_new);
CIV3_ADAPTER(free, civ3::crt::free);
CIV3_ADAPTER(operator_delete, civ3::crt::operator_delete);
CIV3_ADAPTER(realloc, civ3::crt::realloc);
