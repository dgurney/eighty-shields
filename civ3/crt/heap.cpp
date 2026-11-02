// The C runtime's heap (docs/re/crt.md, "The heap"): operator new and delete,
// malloc, calloc, realloc, free and _msize, the retries through the new
// handler, and the heap's set-up.
//
// MSVC 6's runtime chooses at startup between the small-block heap, MSVC 5's
// older one and the process heap alone, by the Windows version and
// __MSVCRT_HEAP_SELECT (__heap_select). It asks the version first, and
// Windows 2000 and later get the process heap: the HLE reports Windows XP, so
// the runtime never reaches its small-block heaps, and these functions keep
// only the process heap's paths. _heap_init traps if the choice is ever
// another.
//
// Everything the game allocates comes from here, and the golden master hashes
// guest memory, so the heap keeps the original's algorithms and keeps its
// bookkeeping in guest memory, where blocks land where they land in the
// original.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/view.h"

CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_nh_malloc);
CIV3_HAND_WRITTEN(_heap_alloc);
CIV3_RECOMPILED(_callnewh);
CIV3_RECOMPILED(__heap_select);

namespace {

namespace g = civ3::globals;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The largest size malloc tries (_HEAP_MAXREQ): sizes are rounded up to 16
// bytes and must not wrap.
constexpr uint32_t max_request = 0xFFFFFFE0u;
// HeapAlloc's flag that zeroes the block.
constexpr uint32_t heap_zero_memory = 8;
// HeapCreate's initial size.
constexpr uint32_t heap_initial = 0x1000;

// A size as the process heap gets it: at least 1, rounded up to 16 bytes.
uint32_t round_up(uint32_t size) { return ((size ? size : 1) + 0xf) & ~0xfu; }

} // namespace

// operator new(size): _nh_malloc(size, 1), so a failure goes to the new
// handler.
civ3::gaddr<void> civ3::crt::operator_new(rc::Cpu& c, uint32_t size) {
	return call(c, civ3__nh_malloc, {size, 1});
}

// operator delete(block): free's.
void civ3::crt::operator_delete(rc::Cpu& c, gaddr<void> block) {
	civ3::direct<free>(c, block);
}

// malloc(size): _nh_malloc(size, _newmode).
civ3::gaddr<void> civ3::crt::malloc(rc::Cpu& c, uint32_t size) {
	return call(c, civ3__nh_malloc, {size, rd(c, globals::_newmode)});
}

CIV3_ADAPTER(operator_new, civ3::crt::operator_new);
CIV3_ADAPTER(operator_delete, civ3::crt::operator_delete);
CIV3_ADAPTER(malloc, civ3::crt::malloc);
CIV3_ADAPTER(free, civ3::crt::free);
CIV3_ADAPTER(realloc, civ3::crt::realloc);

// _nh_malloc(size, new_handler): a block of the heap, or 0. With
// new_handler set, a failure calls the new handler (_callnewh) and tries
// again for as long as it says it freed something. Sizes above
// max_request fail at once.
CIV3_CDECL(_nh_malloc) {
	const uint32_t size = A(0);
	if (size > max_request) return 0;
	for (;;) {
		if (const uint32_t block = civ3::call(c, civ3__heap_alloc, {size})) return block;
		if (!A(1) || !civ3::call(c, civ3__callnewh, {size})) return 0;
	}
}

// free(block): HeapFree's, for any block but null, which does nothing (and
// leaves in eax fs:[0], which the original's set-up of its __try loads).
void civ3::crt::free(rc::Cpu& c, gaddr<void> block) {
	c.eax = block.addr ? civ3::call_import(c, imports::HeapFree, {rd(c, g::_crtheap), 0, block.addr})
	                   : rd(c, c.fs_base);
}

// _heap_alloc(size): HeapAlloc's block of size bytes, at least 1, rounded
// up to 16.
CIV3_CDECL(_heap_alloc) {
	return civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, round_up(A(0))});
}

// _heap_init(mtflag): the process heap, serialised unless mtflag, and the
// heap __heap_select chooses (__active_heap). 1, or 0 if HeapCreate fails.
CIV3_CDECL(_heap_init) {
	constexpr uint32_t system_heap = 1;
	const uint32_t heap = civ3::call_import(c, civ3::imports::HeapCreate, {A(0) == 0 ? 1u : 0u, heap_initial, 0});
	wr(c, g::_crtheap, heap);
	if (!heap) return 0;
	const uint32_t chosen = civ3::call(c, civ3___heap_select);
	wr(c, g::__active_heap, chosen);
	// The small-block heaps' set-up, and every path of theirs, is left out:
	// __heap_select chooses the process heap on Windows 2000 and later,
	// and the HLE reports Windows XP.
	if (chosen != system_heap) rc::trap(c, civ3::entries::_heap_init + 0x25, "__heap_select chose a small-block heap");
	return 1;
}

// realloc(block, size): malloc's for a null block, free's (and 0) for a
// size of 0, else HeapReAlloc's with the size at least 1 and rounded up to
// 16. A failure goes to the new handler if _newmode says so.
civ3::gaddr<void> civ3::crt::realloc(rc::Cpu& c, gaddr<void> block_, uint32_t size) {
	const uint32_t block = block_.addr;
	uint32_t r = 0;
	if (!block) {
		r = civ3::direct<malloc>(c, size).addr;
	} else if (size) {
		for (;;) {
			r = 0;
			if (size <= max_request) {
				size = round_up(size);
				r = civ3::call_import(c, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, size});
			}
			if (r || !rd(c, g::_newmode)) break;
			if (!civ3::call(c, civ3__callnewh, {size})) break;
		}
	} else {
		civ3::direct<free>(c, block);
	}
	return r;
}

// calloc(count, size): HeapAlloc's zeroed block of count * size bytes (the
// product modulo 2^32), at least 1 and rounded up to 16, or 0. A failure
// goes to the new handler if _newmode says so. The original keeps the
// product, then the rounded size, in the size's slot.
CIV3_CDECL(calloc) {
	const uint32_t size_slot = c.esp + 8;
	uint32_t size = A(0) * A(1);
	wr(c, size_slot, size);
	if (size <= max_request) {
		size = round_up(size);
		wr(c, size_slot, size);
	}
	uint32_t block = 0;
	for (;;) {
		block = 0;
		if (size <= max_request)
			block = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), heap_zero_memory, size});
		if (block || !rd(c, g::_newmode) || !civ3::call(c, civ3__callnewh, {size})) break;
	}
	return block;
}

// _msize(block): HeapSize's.
CIV3_CDECL(_msize) {
	return civ3::call_import(c, civ3::imports::HeapSize, {rd(c, g::_crtheap), 0, A(0)});
}

