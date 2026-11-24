// Guest-pointer adapters on the platform's TLSF heap, whose handle is
// _crtheap (src/game_start.cpp makes it). A request is rounded up to 16
// bytes, as the original's _heap_alloc rounds it for the process heap
// (0x0064a0be). There is no MSVC allocator here.

#include "civ3/crt/runtime.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "platform/heap.h"

namespace {

CIV3_GLOBAL(heap, _crtheap, uint32_t);

uint32_t rounded(uint32_t size) {
	// Larger requests cannot fit the platform's guest address space. Avoid
	// wrapping them to a small successful allocation.
	return size > 0xffffffe0u ? size : ((size ? size : 1) + 15) & ~15u;
}

} // namespace

civ3::gaddr<void> civ3::crt::malloc(rc::Cpu& c, uint32_t size) {
	return platform::heap::allocate(c, heap(c), rounded(size));
}

civ3::gaddr<void> civ3::crt::operator_new(rc::Cpu& c, uint32_t size) {
	// _callnewh (0x0064f6d5) reads _pnhHeap (0x00ccf484), but no instruction of the
	// executable writes it or takes its address: its image value is null.
	// A failed allocation therefore has no handler to call or retry.
	return malloc(c, size);
}

uint32_t civ3::crt::free(rc::Cpu& c, gaddr<void> block) {
	return block.addr ? platform::heap::release(heap(c), block.addr) : exception_chain_head(c).get();
}

uint32_t civ3::crt::operator_delete(rc::Cpu& c, gaddr<void> block) { return free(c, block); }

civ3::gaddr<void> civ3::crt::realloc(rc::Cpu& c, gaddr<void> block, uint32_t size) {
	if (!block.addr) return malloc(c, size);
	if (!size) {
		free(c, block);
		return 0;
	}
	return platform::heap::reallocate(c, heap(c), block.addr, rounded(size));
}

CIV3_ADAPTER(malloc, civ3::crt::malloc);
CIV3_ADAPTER(operator_new, civ3::crt::operator_new);
CIV3_ADAPTER(free, civ3::crt::free);
CIV3_ADAPTER(operator_delete, civ3::crt::operator_delete);
CIV3_ADAPTER(realloc, civ3::crt::realloc);
