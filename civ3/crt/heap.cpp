// The C runtime's heap (docs/re/crt.md, "The heap"): operator new and delete,
// malloc, calloc, realloc, free and _msize, the retries through the new
// handler, and the heap's set-up.
//
// The releases link different builds of MSVC 6's runtime. Steam's has one
// small-block heap (civ3/include/civ3/crt/heap.h) for blocks of up to
// __sbh_threshold bytes, and takes larger ones from the process heap. GOG's
// chooses at startup between the small-block heap, MSVC 5's older one and the
// process heap alone, by the Windows version and __MSVCRT_HEAP_SELECT
// (__heap_select). It asks the version first, and Windows 2000 and later get
// the process heap: the HLE reports Windows XP, so GOG's runtime never
// reaches its small-block heaps, and these functions keep only the process
// heap's paths. _heap_init traps if the choice is ever another.
//
// Everything the game allocates comes from here, and the golden master hashes
// guest memory, so the heap keeps the original's algorithms and keeps its
// bookkeeping in guest memory, where blocks land where they land in the
// original. The functions keep the original's frames too (civ3::push): their
// callers' frames and later game code see what they leave on the stack. Steam's
// functions are register-for-register ports, the paths' registers being
// what game code may read after a call.

#include "civ3/crt/heap.h"
#include "civ3/override.h"
#include "civ3/view.h"

CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_nh_malloc);
CIV3_HAND_WRITTEN(_heap_alloc);
CIV3_HAND_WRITTEN(_callnewh);
CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);

namespace {

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The heap's lock (_HEAP_LOCK).
constexpr uint32_t heap_lock = 9;
// The largest size malloc tries (_HEAP_MAXREQ): sizes are rounded up to 16
// bytes and must not wrap.
constexpr uint32_t max_request = 0xFFFFFFE0u;
// HeapAlloc's flag that zeroes the block.
constexpr uint32_t heap_zero_memory = 8;
// HeapCreate's initial size.
constexpr uint32_t heap_initial = 0x1000;

// A size as the process heap gets it: at least 1, rounded up to 16 bytes.
// The original makes 0 into 1 with `push 1; pop reg`.
uint32_t round_up(rc::Cpu& c, uint32_t size) {
	if (!size) {
		civ3::push(c, 1);
		size = civ3::pop(c);
	}
	return (size + 0xf) & ~0xfu;
}

} // namespace

// The parts both releases have the same code for, at other addresses.

// operator new(size): _nh_malloc(size, 1), so a failure goes to the new
// handler.
CIV3_CDECL(operator_new) {
	c.eax = civ3::call(c, civ3__nh_malloc, {A(0), 1}, civ3::entries::operator_new + 0xb);
	civ3::pop_ecx(c);
	return c.eax;
}

// operator delete(block): free's.
CIV3_CDECL(operator_delete) {
	c.eax = civ3::call(c, civ3_free, {A(0)}, civ3::entries::operator_delete + 9);
	civ3::pop_ecx(c);
	return c.eax;
}

// malloc(size): _nh_malloc(size, _newmode).
CIV3_CDECL(malloc) {
	c.eax = civ3::call(c, civ3__nh_malloc, {A(0), rd(c, civ3::globals::_newmode)}, civ3::entries::malloc + 0xf);
	civ3::pop_ecx(c);
	return c.eax;
}

// _nh_malloc(size, new_handler): a block of the heap, or 0. With
// new_handler set, a failure calls the new handler (_callnewh) and tries
// again for as long as it says it freed something. Sizes above
// max_request fail at once.
CIV3_CDECL(_nh_malloc) {
	constexpr uint32_t self = civ3::entries::_nh_malloc;
	if (A(0) > max_request) return 0;
	for (;;) {
		c.eax = civ3::call(c, civ3__heap_alloc, {A(0)}, self + 0x10);
		civ3::pop_ecx(c);
		if (c.eax) return c.eax;
		if (A(1) == c.eax) return c.eax;
		c.eax = civ3::call(c, civ3__callnewh, {A(0)}, self + 0x24);
		civ3::pop_ecx(c);
		if (!c.eax) return 0;
	}
}

// _callnewh(size): 1 if there is a new handler (_pnhHeap) and it returns
// nonzero, else 0. Nothing in the game sets one.
CIV3_CDECL(_callnewh) {
	c.eax = rd(c, civ3::globals::_pnhHeap);
	if (!c.eax) return 0;
	c.eax = civ3::call_indirect(c, c.eax, {A(0)}, civ3::entries::_callnewh + 0xf);
	civ3::pop_ecx(c);
	if (!c.eax) return 0;
	civ3::push(c, 1);
	return civ3::pop(c);
}

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(memcpy);
CIV3_HAND_WRITTEN(memmove);
CIV3_HAND_WRITTEN(memset);
CIV3_HAND_WRITTEN(__sbh_heap_init);
CIV3_HAND_WRITTEN(__sbh_find_block);
CIV3_HAND_WRITTEN(__sbh_free_block);
CIV3_HAND_WRITTEN(__sbh_alloc_block);
CIV3_HAND_WRITTEN(__sbh_alloc_new_region);
CIV3_HAND_WRITTEN(__sbh_alloc_new_group);
CIV3_HAND_WRITTEN(__sbh_resize_block);

namespace {

using civ3::SbhEntry;
using civ3::SbhGroup;
using civ3::SbhHeader;
using civ3::SbhRegion;
namespace sbh = civ3::sbh;
namespace g = civ3::globals;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
// `dec byte ptr [a]`: the new value.
uint8_t dec8(rc::Cpu& c, uint32_t a) {
	const uint8_t v = static_cast<uint8_t>(rd8(c, a) - 1);
	wr8(c, a, v);
	return v;
}
// cl as the original sets it: the low byte of ecx alone.
void set_cl(rc::Cpu& c, uint8_t v) { c.ecx = (c.ecx & ~0xFFu) | v; }
uint8_t cl(const rc::Cpu& c) { return static_cast<uint8_t>(c.ecx); }

// `sar r, 4`.
uint32_t sar4(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(v) >> 4); }
// The bit of a free list in a bit vector, 0x80000000 >> n, with the count
// masked to 5 bits as the CPU masks cl.
uint32_t list_bit(uint32_t n) { return 0x80000000u >> (n & 31); }

// The free list a block of `size` bytes goes to: size / 16 - 1, at most
// the last. The original clamps it with `push 3Fh; pop r`, which leaves
// 0x3f below esp, so this does too.
uint32_t list_of(rc::Cpu& c, uint32_t size) {
	uint32_t i = sar4(size) - 1;
	if (i > sbh::last_list) {
		civ3::push(c, sbh::last_list);
		i = civ3::pop(c);
	}
	return i;
}

// The epilogue of the functions that civ3::enter_frame opens: `pop edi;
// pop esi; pop ebx; leave`.
void leave(rc::Cpu& c) {
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::leave_frame(c);
}

} // namespace

// free(block): a block of the small-block heap goes back to it, any other
// to the process heap; null does nothing (and leaves eax as it was).
CIV3_CDECL(free) {
	constexpr uint32_t self = civ3::entries::free;
	civ3::push(c, c.esi);
	c.esi = rd(c, c.esp + 8);
	if (c.esi) {
		civ3::push(c, heap_lock);
		civ3::call(c, civ3__lock, {}, self + 0x10);
		civ3::push(c, c.esi);
		c.eax = civ3::call(c, civ3___sbh_find_block, {}, self + 0x16);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		if (c.eax) {
			civ3::push(c, c.esi);
			civ3::push(c, c.eax);
			civ3::call(c, civ3___sbh_free_block, {}, self + 0x23);
			civ3::push(c, heap_lock);
			c.eax = civ3::call(c, civ3__unlock, {}, self + 0x2a);
			c.esp += 0xc;
		} else {
			civ3::push(c, heap_lock);
			civ3::call(c, civ3__unlock, {}, self + 0x36);
			c.ecx = civ3::pop(c);
			c.eax = civ3::call_import(c, civ3::imports::HeapFree, {rd(c, g::_crtheap), 0, c.esi}, self + 0x46);
		}
	}
	c.esi = civ3::pop(c);
	return c.eax;
}

// _heap_alloc(size): from the small-block heap up to its threshold, and
// from the process heap when that is larger or the small-block heap has no
// room, rounded up to 16 bytes.
CIV3_CDECL(_heap_alloc) {
	constexpr uint32_t self = civ3::entries::_heap_alloc;
	civ3::push(c, c.esi);
	c.esi = rd(c, c.esp + 8);
	civ3::push(c, c.edi);
	if (c.esi <= rd(c, g::__sbh_threshold)) {
		civ3::push(c, heap_lock);
		civ3::call(c, civ3__lock, {}, self + 0x15);
		civ3::push(c, c.esi);
		c.eax = civ3::call(c, civ3___sbh_alloc_block, {}, self + 0x1b);
		civ3::push(c, heap_lock);
		c.edi = c.eax;
		civ3::call(c, civ3__unlock, {}, self + 0x24);
		c.esp += 0xc;
		if (c.edi) {
			c.eax = c.edi;
			c.edi = civ3::pop(c);
			c.esi = civ3::pop(c);
			return c.eax;
		}
	}
	c.esi = round_up(c, c.esi);
	c.eax = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, c.esi}, self + 0x4b);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return c.eax;
}

// _heap_init(mtflag): the process heap, serialised unless mtflag, and the
// small-block heap's headers. 1, or 0 if either fails.
CIV3_CDECL(_heap_init) {
	constexpr uint32_t self = civ3::entries::_heap_init;
	c.eax = A(0) == 0;
	c.eax = civ3::call_import(c, civ3::imports::HeapCreate, {c.eax, heap_initial, 0}, self + 0x17);
	wr(c, g::_crtheap, c.eax);
	if (!c.eax) return 0;
	c.eax = civ3::call(c, civ3___sbh_heap_init, {}, self + 0x25);
	if (!c.eax) {
		civ3::call_import(c, civ3::imports::HeapDestroy, {rd(c, g::_crtheap)}, self + 0x35);
		return 0;
	}
	civ3::push(c, 1);
	return civ3::pop(c);
}

// The small-block heap's set-up: the array of region headers, for 16 of
// them at first, empty. 1, or 0 if the process heap has no room.
CIV3_CDECL(__sbh_heap_init) {
	constexpr uint32_t headers_bytes = sbh::headers_growth * sizeof(civ3::SbhHeaderLayout);
	c.eax = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, headers_bytes},
	                          civ3::entries::__sbh_heap_init + 0x13);
	wr(c, g::__sbh_pHeaderList, c.eax);
	if (!c.eax) return 0;
	wr(c, g::__sbh_pHeaderDefer, 0);
	wr(c, g::__sbh_cntHeaderList, 0);
	wr(c, g::__sbh_pHeaderScan, c.eax);
	wr(c, g::__sbh_sizeHeaderList, sbh::headers_growth);
	civ3::push(c, 1);
	return civ3::pop(c);
}

// The header of the region a block is in, or 0 if no region holds it.
CIV3_CDECL(__sbh_find_block) {
	const uint32_t block = A(0);
	c.ecx = rd(c, g::__sbh_cntHeaderList) * 5;
	c.eax = rd(c, g::__sbh_pHeaderList);
	c.ecx = c.eax + c.ecx * 4;
	for (; c.eax < c.ecx; c.eax += sizeof(civ3::SbhHeaderLayout)) {
		c.edx = block - SbhHeader(c, c.eax).data().get();
		if (c.edx < sbh::region_bytes) return c.eax;
	}
	return 0;
}

namespace {

// Whether the bits at `hi` and `lo` (a header's or a group's) have a free
// list that the masks let through: esi's for the high word, the one at
// `lo_mask` for the low. ecx and edi are left as the original leaves them.
bool has_list(rc::Cpu& c, uint32_t hi, uint32_t lo, uint32_t lo_mask) {
	c.ecx = rd(c, lo) & rd(c, lo_mask);
	c.edi = rd(c, hi) & c.esi;
	c.ecx |= c.edi;
	return c.ecx != 0;
}

} // namespace

// __sbh_alloc_block(size): a block of the small-block heap for `size`
// bytes, or 0. With its header, rounded up to 16 bytes, it comes from the
// smallest free list large enough: in the first region that has one, from
// the region used last (__sbh_pHeaderScan) on and then from the start; or
// failing that, in a group newly committed in the first region that has an
// uncommitted one, in the same order, or in a new region. In the region it
// takes the group used last if that has such a list, else the first that
// has. The block is the end of the list's first entry, whose rest stays
// free, in the list of its new size.
CIV3_CDECL(__sbh_alloc_block) {
	constexpr uint32_t self = civ3::entries::__sbh_alloc_block;
	civ3::enter_frame(c, 0x14);
	// The argument's slot keeps the header looked at. The locals: the end of
	// the headers, then the group's index; the masks of the lists large
	// enough (the high one is in esi too, and its local then holds the
	// group); the block's size; and a list's bit, inverted.
	const uint32_t header_slot = c.ebp + 8, size = c.ebp - 0x10, mask = c.ebp - 0x14;
	const uint32_t headers_end = c.ebp - 4, group_index = c.ebp - 4;
	const uint32_t lo_mask = c.ebp - 8, left = c.ebp - 8;
	const uint32_t hi_mask = c.ebp - 0xc, group = c.ebp - 0xc;
	c.eax = rd(c, g::__sbh_cntHeaderList) * 5;
	c.edx = rd(c, g::__sbh_pHeaderList);
	c.edi = c.edx + c.eax * 4;
	c.eax = rd(c, header_slot);
	wr(c, headers_end, c.edi);
	c.ecx = (c.eax + 0x17) & ~0xfu;
	wr(c, size, c.ecx);
	c.ecx = sar4(c.ecx) - 1;
	if (static_cast<int32_t>(c.ecx) < 0x20) {
		c.esi = 0xFFFFFFFFu >> (c.ecx & 31);
		wr(c, lo_mask, 0xFFFFFFFFu);
		wr(c, hi_mask, c.esi);
	} else {
		c.ecx -= 0x20;
		c.eax = 0xFFFFFFFFu >> (c.ecx & 31);
		c.esi = 0;
		wr(c, hi_mask, c.esi);
		wr(c, lo_mask, c.eax);
	}

	// A region with a free block large enough, from the scan to the end and
	// from the start to the scan.
	c.eax = rd(c, g::__sbh_pHeaderScan);
	c.ebx = c.eax;
	wr(c, header_slot, c.ebx);
	if (c.ebx < c.edi) {
		while (!has_list(c, c.ebx, c.ebx + 4, lo_mask)) {
			c.ebx += sizeof(civ3::SbhHeaderLayout);
			wr(c, header_slot, c.ebx);
			if (c.ebx >= rd(c, headers_end)) break;
		}
	}
	bool found = c.ebx != rd(c, headers_end);
	if (!found) {
		c.ebx = c.edx;
		for (;;) {
			wr(c, header_slot, c.ebx);
			if (c.ebx >= c.eax || has_list(c, c.ebx, c.ebx + 4, lo_mask)) break;
			c.ebx += sizeof(civ3::SbhHeaderLayout);
		}
		found = c.ebx != c.eax;
	}
	if (!found) {
		// A region with a group to commit, in the same order, or a new one.
		while (c.ebx < rd(c, headers_end) && !SbhHeader(c, c.ebx).uncommitted().get()) {
			c.ebx += sizeof(civ3::SbhHeaderLayout);
			wr(c, header_slot, c.ebx);
		}
		if (c.ebx == rd(c, headers_end)) {
			c.ebx = c.edx;
			for (;;) {
				wr(c, header_slot, c.ebx);
				if (c.ebx >= c.eax || SbhHeader(c, c.ebx).uncommitted().get()) break;
				c.ebx += sizeof(civ3::SbhHeaderLayout);
			}
			if (c.ebx == c.eax) {
				c.eax = civ3::call(c, civ3___sbh_alloc_new_region, {}, self + 0xd1);
				c.ebx = c.eax;
				wr(c, header_slot, c.ebx);
				if (!c.ebx) {
					leave(c);
					return 0;
				}
			}
		}
		civ3::push(c, c.ebx);
		c.eax = civ3::call(c, civ3___sbh_alloc_new_group, {}, self + 0xe0);
		c.ecx = civ3::pop(c);
		c.ecx = SbhHeader(c, c.ebx).region().get();
		wr(c, c.ecx, c.eax);
		c.eax = SbhHeader(c, c.ebx).region().get();
		if (rd(c, c.eax) == 0xFFFFFFFFu) {
			leave(c);
			return 0;
		}
	}

	// The group: the one used last if it has a list large enough, else the
	// first that has.
	wr(c, g::__sbh_pHeaderScan, c.ebx);
	const SbhRegion region(c, SbhHeader(c, c.ebx).region().get());
	c.eax = region.addr;
	c.edx = static_cast<uint32_t>(region.group_in_use().get());
	wr(c, group_index, c.edx);
	if (c.edx == 0xFFFFFFFFu ||
	    !has_list(c, region.group_hi()[c.edx].addr, region.group_lo()[c.edx].addr, lo_mask)) {
		c.edx = region.group_lo()[0] & rd(c, lo_mask);
		c.esi = region.group_hi()[0] & rd(c, hi_mask);
		wr(c, group_index, 0);
		c.ecx = region.group_hi()[0].addr;
		c.edx |= c.esi;
		c.esi = rd(c, hi_mask);
		// ecx walks the high words; the next group's low word is 0x84 on.
		while (!c.edx) {
			c.edx = rd(c, c.ecx + 0x84);
			wr(c, group_index, rd(c, group_index) + 1);
			c.edx &= rd(c, lo_mask);
			c.ecx += 4;
			c.edi = c.esi & rd(c, c.ecx);
			c.edx |= c.edi;
		}
		c.edx = rd(c, group_index);
	}

	// The smallest list large enough, by the group's bits.
	wr(c, group, region.groups()[c.edx].addr);
	c.edi = 0;
	c.ecx = region.group_hi()[c.edx] & c.esi;
	if (!c.ecx) {
		c.ecx = region.group_lo()[c.edx];
		civ3::push(c, 0x20);
		c.ecx &= rd(c, lo_mask);
		c.edi = civ3::pop(c);
	}
	while (static_cast<int32_t>(c.ecx) >= 0) {
		c.ecx <<= 1;
		++c.edi;
	}

	// Its first entry, and the list of what is left of it.
	const SbhGroup grp(c, rd(c, group));
	const SbhEntry entry = *grp.head(c.edi).next();
	c.edx = entry.addr;
	c.ecx = static_cast<uint32_t>(entry.size_front().get()) - rd(c, size);
	c.esi = c.ecx;
	wr(c, left, c.ecx);
	c.esi = sar4(c.esi) - 1;
	if (static_cast<int32_t>(c.esi) > static_cast<int32_t>(sbh::last_list)) {
		civ3::push(c, sbh::last_list);
		c.esi = civ3::pop(c);
	}
	if (c.esi != c.edi) {
		// Out of its list, whose bits are cleared when it was the last entry
		// (and the header's when no group has the list any more).
		c.ecx = entry.next().get();
		if (c.ecx == entry.prev().get()) {
			if (static_cast<int32_t>(c.edi) < 0x20) {
				c.ecx = c.edi;
				c.ebx = ~list_bit(c.ecx);
				c.ecx = rd(c, group_index);
				c.edi = region.size_counts()[c.edi].addr;
				wr(c, mask, c.ebx);
				c.ebx &= region.group_hi()[c.ecx];
				region.group_hi()[c.ecx] = c.ebx;
				const uint8_t n = dec8(c, c.edi);
				c.ebx = rd(c, header_slot);
				if (!n) {
					c.ecx = rd(c, mask);
					SbhHeader(c, c.ebx).entry_hi() &= c.ecx;
				}
			} else {
				c.ecx = c.edi - 0x20;
				c.ebx = ~list_bit(c.ecx);
				c.ecx = rd(c, group_index);
				c.edi = region.size_counts()[c.edi].addr;
				c.ecx = region.group_lo()[c.ecx].addr;
				wr(c, c.ecx, rd(c, c.ecx) & c.ebx);
				const uint8_t n = dec8(c, c.edi);
				wr(c, mask, c.ebx);
				c.ebx = rd(c, header_slot);
				if (!n) {
					c.ecx = rd(c, mask);
					SbhHeader(c, c.ebx).entry_lo() &= c.ecx;
				}
			}
		}
		c.ecx = entry.prev().get();
		c.edi = entry.next().get();
		SbhEntry(c, c.ecx).next().set(c.edi);
		c.ecx = entry.next().get();
		c.edi = entry.prev().get();
		SbhEntry(c, c.ecx).prev().set(c.edi);
		if (rd(c, left)) {
			// Into the list of its new size, first, whose bits are set when
			// it was empty. The region's count of groups with the list is a
			// byte, which the original keeps in the top byte of the header's
			// argument slot.
			const SbhEntry head = grp.head(c.esi);
			c.edi = head.next().get();
			c.ecx = head.addr;
			entry.next().set(c.edi);
			entry.prev().set(c.ecx);
			head.next().set(c.edx);
			c.ecx = entry.next().get();
			SbhEntry(c, c.ecx).prev().set(c.edx);
			c.ecx = entry.next().get();
			if (c.ecx == entry.prev().get()) {
				set_cl(c, region.size_counts()[c.esi]);
				const uint8_t was = cl(c);
				wr8(c, header_slot + 3, was);
				set_cl(c, static_cast<uint8_t>(was + 1));
				region.size_counts()[c.esi] = cl(c);
				if (static_cast<int32_t>(c.esi) < 0x20) {
					if (!rd8(c, header_slot + 3)) {
						c.ecx = c.esi;
						c.edi = list_bit(c.ecx);
						SbhHeader(c, c.ebx).entry_hi() |= c.edi;
					}
					c.ecx = c.esi;
					c.edi = list_bit(c.ecx);
					c.ecx = rd(c, group_index);
					region.group_hi()[c.ecx] |= c.edi;
				} else {
					if (!rd8(c, header_slot + 3)) {
						c.ecx = c.esi - 0x20;
						c.edi = list_bit(c.ecx);
						SbhHeader(c, c.ebx).entry_lo() |= c.edi;
					}
					c.ecx = rd(c, group_index);
					c.edi = region.group_lo()[c.ecx].addr;
					c.ecx = c.esi - 0x20;
					c.esi = list_bit(c.ecx);
					wr(c, c.edi, rd(c, c.edi) | c.esi);
				}
			}
		}
		c.ecx = rd(c, left);
	}
	// What is left stays free before the block, which is at the entry's end.
	if (c.ecx) {
		entry.size_front() = static_cast<int32_t>(c.ecx);
		entry.size_back(c.ecx) = static_cast<int32_t>(c.ecx);
	}
	c.esi = rd(c, size);
	c.edx += c.ecx;
	c.ecx = c.esi + 1;
	const SbhEntry block(c, c.edx);
	block.size_front() = static_cast<int32_t>(c.ecx);
	block.size_back(c.esi) = static_cast<int32_t>(c.ecx);
	c.esi = grp.addr;
	c.ecx = static_cast<uint32_t>(grp.entries().get());
	c.edi = c.ecx + 1;
	grp.entries() = static_cast<int32_t>(c.edi);
	// A group that was empty is no longer the one to decommit.
	if (!c.ecx && c.ebx == rd(c, g::__sbh_pHeaderDefer)) {
		c.ecx = rd(c, group_index);
		if (c.ecx == rd(c, g::__sbh_indGroupDefer)) wr(c, g::__sbh_pHeaderDefer, 0);
	}
	c.ecx = rd(c, group_index);
	region.group_in_use() = static_cast<int32_t>(c.ecx);
	c.eax = c.edx + 4;
	leave(c);
	return c.eax;
}

namespace {

// Takes free list `list` of the group `group_index` out of the bits of the
// region in eax, when the list's last entry leaves it, and out of the
// header's (in the argument slot `header_slot`) when no group of the region
// has the list any more. The original builds the inverted bit in `mask`
// and the address of the region's count of groups with the list in
// `count`, and leaves the header in ecx when it gets there.
void clear_list_bits(rc::Cpu& c, uint32_t& mask, uint32_t& count, uint32_t list, uint32_t group_index,
                     uint32_t header_slot) {
	const SbhRegion region(c, c.eax);
	const bool high = list < 0x20;
	mask = ~list_bit(high ? list : list - 0x20);
	count = region.size_counts()[list].addr;
	if (high) region.group_hi()[group_index] &= mask;
	else region.group_lo()[group_index] &= mask;
	if (!dec8(c, count)) {
		c.ecx = rd(c, header_slot);
		const SbhHeader header(c, c.ecx);
		if (high) header.entry_hi() &= mask;
		else header.entry_lo() &= mask;
	}
}

// Puts free list `list` of the group in edx into the bits of the region in
// eax, when its first entry joins it, and into the header's (in the
// argument slot `header_slot`) when it is the region's first group with the
// list. The count's old byte goes to `count_byte`, the top byte of an
// argument slot. The original builds the header's bit in `reg`, and leaves
// the region's bits in eax and the bit in edx and ecx.
void set_list_bits(rc::Cpu& c, uint32_t& reg, uint32_t list, uint32_t count_byte, uint32_t header_slot) {
	const SbhRegion region(c, c.eax);
	set_cl(c, region.size_counts()[list]);
	const uint8_t was = cl(c);
	wr8(c, count_byte, was);
	set_cl(c, static_cast<uint8_t>(was + 1));
	region.size_counts()[list] = cl(c);
	if (list < 0x20) {
		if (!rd8(c, count_byte)) {
			c.ecx = list;
			reg = list_bit(c.ecx);
			c.ecx = rd(c, header_slot);
			SbhHeader(c, c.ecx).entry_hi() |= reg;
		}
		c.eax = region.group_hi()[c.edx].addr;
		c.edx = 0x80000000u;
		c.ecx = list;
	} else {
		if (!rd8(c, count_byte)) {
			c.ecx = list - 0x20;
			reg = list_bit(c.ecx);
			c.ecx = rd(c, header_slot);
			SbhHeader(c, c.ecx).entry_lo() |= reg;
		}
		c.eax = region.group_lo()[c.edx].addr;
		c.ecx = list - 0x20;
		c.edx = 0x80000000u;
	}
	c.edx >>= c.ecx & 31;
	wr(c, c.eax, rd(c, c.eax) | c.edx);
}

} // namespace

// __sbh_free_block(header, block): the block back to its group, merged
// with the free blocks before and after it, into the list of its new size.
// A group that ends up empty is decommitted, but only when another one does
// (__sbh_pHeaderDefer and __sbh_indGroupDefer remember it till then, unless
// it is used again), and a region whose groups are all decommitted then is
// released, its header taken out of the array.
CIV3_CDECL(__sbh_free_block) {
	constexpr uint32_t self = civ3::entries::__sbh_free_block;
	civ3::enter_frame(c, 0x14);
	// The block's argument slot gets the list of the free block it merges
	// with; the locals are the sizes of the block before (with its in-use
	// bit) and after it (then the one before it), the merged size, the
	// group, and whether the one before is in use.
	const uint32_t header_slot = c.ebp + 8, list_slot = c.ebp + 0xc;
	const uint32_t prev_size = c.ebp - 4, next_size = c.ebp - 8, prev_entry = c.ebp - 8;
	const uint32_t merged = c.ebp - 0xc, group = c.ebp - 0x10, prev_used = c.ebp - 0x14;
	c.edx = rd(c, list_slot);
	c.ecx = rd(c, header_slot);
	const SbhHeader header(c, c.ecx);
	c.eax = header.region().get();
	c.esi = c.edx - header.data().get();
	c.ebx = rd(c, c.edx - 4);
	c.edx -= 4;
	c.esi >>= 15;
	c.edi = rd(c, c.edx - 4);
	--c.ebx;
	wr(c, prev_size, c.edi);
	c.ecx = SbhRegion(c, c.eax).groups()[c.esi].addr;
	wr(c, merged, c.ebx);
	wr(c, group, c.ecx);
	c.ecx = rd(c, c.ebx + c.edx);
	wr(c, next_size, c.ecx);
	if (!(c.ecx & 1)) {
		// The free block after it, out of its list.
		c.ecx = sar4(c.ecx);
		civ3::push(c, sbh::last_list);
		--c.ecx;
		c.edi = civ3::pop(c);
		wr(c, list_slot, c.ecx);
		if (c.ecx > c.edi) wr(c, list_slot, c.edi);
		const SbhEntry next(c, c.ebx + c.edx);
		c.ecx = next.next().get();
		if (c.ecx == next.prev().get()) {
			c.ecx = rd(c, list_slot);
			clear_list_bits(c, c.edi, c.ecx, c.ecx, c.esi, header_slot);
		}
		c.ecx = next.prev().get();
		c.edi = next.next().get();
		SbhEntry(c, c.ecx).next().set(c.edi);
		c.ecx = next.next().get();
		c.edi = next.prev().get();
		c.ebx += rd(c, next_size);
		SbhEntry(c, c.ecx).prev().set(c.edi);
		wr(c, merged, c.ebx);
	}
	c.edi = list_of(c, c.ebx);
	c.ecx = rd(c, prev_size) & 1;
	wr(c, prev_used, c.ecx);
	if (!c.ecx) {
		// The free block before it, which it merges into, out of its list
		// unless that is the list of the merged size.
		c.edx -= rd(c, prev_size);
		c.ecx = sar4(rd(c, prev_size));
		civ3::push(c, sbh::last_list);
		wr(c, prev_entry, c.edx);
		--c.ecx;
		c.edx = civ3::pop(c);
		wr(c, list_slot, c.ecx);
		if (c.ecx > c.edx) {
			wr(c, list_slot, c.edx);
			c.ecx = c.edx;
		}
		c.ebx += rd(c, prev_size);
		c.edi = c.ebx;
		wr(c, merged, c.ebx);
		c.edi = sar4(c.edi) - 1;
		if (c.edi > c.edx) c.edi = c.edx;
		if (c.ecx != c.edi) {
			const SbhEntry prev(c, rd(c, prev_entry));
			c.ecx = prev.addr;
			c.edx = prev.next().get();
			if (c.edx == prev.prev().get()) {
				c.ecx = rd(c, list_slot);
				clear_list_bits(c, c.edx, c.ecx, c.ecx, c.esi, header_slot);
			}
			c.ecx = prev.addr;
			c.edx = prev.prev().get();
			c.ecx = prev.next().get();
			SbhEntry(c, c.edx).next().set(c.ecx);
			c.ecx = prev.addr;
			c.edx = prev.next().get();
			c.ecx = prev.prev().get();
			SbhEntry(c, c.edx).prev().set(c.ecx);
		}
		c.edx = rd(c, prev_entry);
	}
	if (rd(c, prev_used) || rd(c, list_slot) != c.edi) {
		// Into the list of the merged size, first.
		const SbhEntry entry(c, c.edx);
		const SbhEntry head = SbhGroup(c, rd(c, group)).head(c.edi);
		c.ecx = head.next().get();
		entry.next().set(c.ecx);
		c.ecx = head.addr;
		entry.prev().set(c.ecx);
		head.next().set(c.edx);
		c.ecx = entry.next().get();
		SbhEntry(c, c.ecx).prev().set(c.edx);
		c.ecx = entry.next().get();
		if (c.ecx == entry.prev().get()) {
			const uint32_t count_byte = list_slot + 3;
			set_cl(c, rd8(c, c.edi + c.eax + 4));
			const uint8_t was = cl(c);
			wr8(c, count_byte, was);
			set_cl(c, static_cast<uint8_t>(was + 1));
			wr8(c, c.edi + c.eax + 4, cl(c));
			const SbhRegion region(c, c.eax);
			if (c.edi < 0x20) {
				if (!rd8(c, count_byte)) {
					c.ecx = c.edi;
					c.ebx = list_bit(c.ecx);
					c.ecx = rd(c, header_slot);
					SbhHeader(c, c.ecx).entry_hi() |= c.ebx;
				}
				c.ecx = c.edi;
				c.ebx = list_bit(c.ecx);
				c.eax = region.group_hi()[c.esi].addr;
				wr(c, c.eax, rd(c, c.eax) | c.ebx);
			} else {
				if (!rd8(c, count_byte)) {
					c.ecx = c.edi - 0x20;
					c.ebx = list_bit(c.ecx);
					c.ecx = rd(c, header_slot);
					SbhHeader(c, c.ecx).entry_lo() |= c.ebx;
				}
				c.ecx = c.edi - 0x20;
				c.edi = list_bit(c.ecx);
				c.eax = region.group_lo()[c.esi].addr;
				wr(c, c.eax, rd(c, c.eax) | c.edi);
			}
			c.ebx = rd(c, merged);
		}
	}
	c.eax = rd(c, group);
	const SbhEntry entry(c, c.edx);
	entry.size_front() = static_cast<int32_t>(c.ebx);
	entry.size_back(c.ebx) = static_cast<int32_t>(c.ebx);
	const SbhGroup grp(c, c.eax);
	if (--grp.entries() == 0) {
		// The group is empty: the one remembered before is decommitted now,
		// and this one remembered instead.
		c.eax = rd(c, g::__sbh_pHeaderDefer);
		if (c.eax) {
			// ebx holds a group's bytes for the decommit, which are
			// MEM_RELEASE's value too, and the release passes it again.
			constexpr uint32_t mem_decommit = 0x4000, mem_release = 0x8000;
			static_assert(mem_release == sbh::group_bytes);
			c.ecx = rd(c, g::__sbh_indGroupDefer);
			c.edi = rd(c, civ3::imports::VirtualFree);
			c.ecx <<= 15;
			c.ecx += SbhHeader(c, c.eax).data().get();
			c.ebx = sbh::group_bytes;
			civ3::call_indirect(c, c.edi, {c.ecx, c.ebx, mem_decommit}, self + 0x259);
			c.ecx = rd(c, g::__sbh_indGroupDefer);
			SbhHeader deferred(c, rd(c, g::__sbh_pHeaderDefer));
			c.edx = list_bit(c.ecx);
			deferred.uncommitted() |= c.edx;
			deferred = SbhHeader(c, rd(c, g::__sbh_pHeaderDefer));
			c.ecx = rd(c, g::__sbh_indGroupDefer);
			const SbhRegion region(c, deferred.region().get());
			c.eax = region.addr;
			region.group_lo()[c.ecx] = 0;
			--region.size_counts()[sbh::last_list];
			c.eax = deferred.addr;
			c.ecx = region.addr;
			if (!region.size_counts()[sbh::last_list]) {
				deferred.entry_lo() &= 0xFFFFFFFEu;
				c.eax = rd(c, g::__sbh_pHeaderDefer);
			}
			if (SbhHeader(c, c.eax).uncommitted() == 0xFFFFFFFFu) {
				// Every group of the region is decommitted: the region goes.
				civ3::call_indirect(c, c.edi, {SbhHeader(c, c.eax).data().get(), 0, c.ebx}, self + 0x2b4);
				c.eax = rd(c, g::__sbh_pHeaderDefer);
				civ3::call_import(c, civ3::imports::HeapFree,
				                  {rd(c, g::_crtheap), 0, SbhHeader(c, c.eax).region().get()}, self + 0x2ca);
				c.eax = rd(c, g::__sbh_cntHeaderList) * 5;
				c.edx = rd(c, g::__sbh_pHeaderList);
				c.eax <<= 2;
				c.ecx = c.eax;
				c.eax = rd(c, g::__sbh_pHeaderDefer);
				c.ecx -= c.eax;
				c.ecx = c.ecx + c.edx - sizeof(civ3::SbhHeaderLayout);
				civ3::push(c, c.ecx);
				c.ecx = c.eax + sizeof(civ3::SbhHeaderLayout);
				civ3::push(c, c.ecx);
				civ3::push(c, c.eax);
				civ3::call(c, civ3_memmove, {}, self + 0x2f3);
				c.eax = rd(c, header_slot);
				c.esp += 0xc;
				wr(c, g::__sbh_cntHeaderList, rd(c, g::__sbh_cntHeaderList) - 1);
				if (c.eax > rd(c, g::__sbh_pHeaderDefer)) c.eax -= sizeof(civ3::SbhHeaderLayout);
				c.ecx = rd(c, g::__sbh_pHeaderList);
				wr(c, g::__sbh_pHeaderScan, c.ecx);
			} else {
				c.eax = rd(c, header_slot);
			}
		} else {
			c.eax = rd(c, header_slot);
		}
		wr(c, g::__sbh_pHeaderDefer, c.eax);
		wr(c, g::__sbh_indGroupDefer, c.esi);
	}
	leave(c);
	return c.eax;
}

// __sbh_resize_block(header, block, size): the block grown in place into
// the free block after it, or shrunk with what it gives up freed (merged
// with a free block after it). 1, or 0 when it cannot grow.
CIV3_CDECL(__sbh_resize_block) {
	civ3::enter_frame(c, 0xc);
	// The size's slot gets the block's old size, then when it grows the head
	// of a list and when it shrinks the size it frees; the block's slot gets
	// the block it frees. The locals are the next block's size (then what is
	// left of it), its list and the group.
	const uint32_t header_slot = c.ebp + 8, block_slot = c.ebp + 0xc, size_slot = c.ebp + 0x10;
	const uint32_t next_size = c.ebp - 4, next_list = c.ebp - 8, group = c.ebp - 0xc;
	c.ecx = rd(c, header_slot);
	c.eax = rd(c, size_slot);
	c.edi = rd(c, block_slot);
	c.edx = c.edi;
	c.esi = c.eax + 0x17;
	const SbhHeader header(c, c.ecx);
	c.edx -= header.data().get();
	c.eax = header.region().get();
	c.esi &= ~0xfu;
	c.edx >>= 15;
	const SbhRegion region(c, c.eax);
	c.ecx = region.groups()[c.edx].addr;
	wr(c, group, c.ecx);
	c.ecx = rd(c, c.edi - 4) - 1;
	wr(c, size_slot, c.ecx);
	c.ebx = rd(c, c.ecx + c.edi - 4);
	c.edi = c.ecx + c.edi - 4;
	wr(c, next_size, c.ebx);
	if (static_cast<int32_t>(c.esi) > static_cast<int32_t>(c.ecx)) {
		// It grows into the next block, which must be free and large enough.
		if (c.ebx & 1) {
			leave(c);
			return 0;
		}
		c.ebx += c.ecx;
		if (static_cast<int32_t>(c.esi) > static_cast<int32_t>(c.ebx)) {
			leave(c);
			return 0;
		}
		c.ecx = sar4(rd(c, next_size)) - 1;
		wr(c, next_list, c.ecx);
		if (c.ecx > sbh::last_list) {
			civ3::push(c, sbh::last_list);
			c.ecx = civ3::pop(c);
			wr(c, next_list, c.ecx);
		}
		const SbhEntry next(c, c.edi);
		c.ebx = next.next().get();
		if (c.ebx == next.prev().get()) clear_list_bits(c, c.ebx, c.ecx, c.ecx, c.edx, header_slot);
		c.ecx = next.prev().get();
		c.ebx = next.next().get();
		SbhEntry(c, c.ecx).next().set(c.ebx);
		c.ecx = next.next().get();
		c.edi = next.prev().get();
		SbhEntry(c, c.ecx).prev().set(c.edi);
		c.ecx = rd(c, size_slot) - c.esi;
		wr(c, next_size, rd(c, next_size) + c.ecx);
		if (static_cast<int32_t>(rd(c, next_size)) > 0) {
			// What is left of it stays free after the block, first in the
			// list of its size.
			c.ecx = rd(c, block_slot) + c.esi - 4;
			c.edi = list_of(c, rd(c, next_size));
			const SbhEntry rest(c, c.ecx);
			c.ebx = SbhGroup(c, rd(c, group)).head(c.edi).addr;
			wr(c, size_slot, c.ebx);
			c.ebx = SbhEntry(c, c.ebx).next().get();
			rest.next().set(c.ebx);
			c.ebx = rd(c, size_slot);
			rest.prev().set(c.ebx);
			SbhEntry(c, c.ebx).next().set(c.ecx);
			c.ebx = rest.next().get();
			SbhEntry(c, c.ebx).prev().set(c.ecx);
			c.ebx = rest.next().get();
			if (c.ebx == rest.prev().get()) set_list_bits(c, c.ebx, c.edi, size_slot + 3, header_slot);
			c.edx = rd(c, block_slot);
			c.ecx = rd(c, next_size);
			c.eax = c.edx + c.esi - 4;
			SbhEntry(c, c.eax).size_front() = static_cast<int32_t>(c.ecx);
			SbhEntry(c, c.eax).size_back(c.ecx) = static_cast<int32_t>(c.ecx);
		} else {
			c.edx = rd(c, block_slot);
		}
		c.eax = c.esi + 1;
		wr(c, c.edx - 4, c.eax);
		wr(c, c.edx + c.esi - 8, c.eax);
	} else if (c.esi != c.ecx) {
		// It shrinks: what it gives up is freed, merged with the next block
		// if that is free.
		c.ebx = rd(c, block_slot);
		wr(c, size_slot, rd(c, size_slot) - c.esi);
		c.ecx = c.esi + 1;
		wr(c, c.ebx - 4, c.ecx);
		c.ebx = c.ebx + c.esi - 4;
		wr(c, block_slot, c.ebx);
		wr(c, c.ebx - 4, c.ecx);
		c.esi = list_of(c, rd(c, size_slot));
		if (!(rd8(c, next_size) & 1)) {
			c.esi = list_of(c, rd(c, next_size));
			const SbhEntry next(c, c.edi);
			c.ecx = next.next().get();
			if (c.ecx == next.prev().get()) {
				if (c.esi < 0x20) {
					c.ecx = c.esi;
					clear_list_bits(c, c.ebx, c.esi, c.esi, c.edx, header_slot);
				} else {
					clear_list_bits(c, c.ebx, c.ecx, c.esi, c.edx, header_slot);
				}
				c.ebx = rd(c, block_slot);
			}
			c.ecx = next.prev().get();
			c.esi = next.next().get();
			SbhEntry(c, c.ecx).next().set(c.esi);
			c.ecx = next.next().get();
			c.esi = next.prev().get();
			SbhEntry(c, c.ecx).prev().set(c.esi);
			c.esi = rd(c, size_slot) + rd(c, next_size);
			wr(c, size_slot, c.esi);
			c.esi = list_of(c, c.esi);
		}
		const SbhEntry freed(c, c.ebx);
		const SbhEntry head = SbhGroup(c, rd(c, group)).head(c.esi);
		c.edi = head.next().get();
		c.ecx = head.addr;
		freed.next().set(c.edi);
		freed.prev().set(c.ecx);
		head.next().set(c.ebx);
		c.ecx = freed.next().get();
		SbhEntry(c, c.ecx).prev().set(c.ebx);
		c.ecx = freed.next().get();
		if (c.ecx == freed.prev().get()) set_list_bits(c, c.edi, c.esi, block_slot + 3, header_slot);
		c.eax = rd(c, size_slot);
		freed.size_front() = static_cast<int32_t>(c.eax);
		freed.size_back(c.eax) = static_cast<int32_t>(c.eax);
	}
	civ3::push(c, 1);
	c.eax = civ3::pop(c);
	leave(c);
	return c.eax;
}

// __sbh_alloc_new_region(): a new region's header, at the end of the array
// (which grows by 16 headers when it is full), with the region's
// bookkeeping from the process heap and its 1 MiB of address space
// reserved, none of it committed. 0 if any of that fails.
CIV3_CDECL(__sbh_alloc_new_region) {
	constexpr uint32_t self = civ3::entries::__sbh_alloc_new_region;
	constexpr uint32_t mem_reserve = 0x2000, page_readwrite = 4;
	c.eax = rd(c, g::__sbh_cntHeaderList);
	c.ecx = rd(c, g::__sbh_sizeHeaderList);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = 0;
	auto fail = [&c] {
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		return 0u;
	};
	if (c.eax == c.ecx) {
		c.eax = (c.ecx + sbh::headers_growth) * sizeof(civ3::SbhHeaderLayout);
		c.eax = civ3::call_import(c, civ3::imports::HeapReAlloc,
		                          {rd(c, g::_crtheap), c.edi, rd(c, g::__sbh_pHeaderList), c.eax}, self + 0x2e);
		if (c.eax == c.edi) return fail();
		wr(c, g::__sbh_sizeHeaderList, rd(c, g::__sbh_sizeHeaderList) + sbh::headers_growth);
		wr(c, g::__sbh_pHeaderList, c.eax);
		c.eax = rd(c, g::__sbh_cntHeaderList);
	}
	c.ecx = rd(c, g::__sbh_pHeaderList);
	c.eax *= 5;
	c.esi = c.ecx + c.eax * 4;
	const SbhHeader header(c, c.esi);
	c.eax = civ3::call_import(c, civ3::imports::HeapAlloc,
	                          {rd(c, g::_crtheap), heap_zero_memory, sizeof(civ3::SbhRegionLayout)}, self + 0x62);
	header.region().set(c.eax);
	if (c.eax == c.edi) return fail();
	c.eax = civ3::call_import(c, civ3::imports::VirtualAlloc, {c.edi, sbh::region_bytes, mem_reserve, page_readwrite},
	                          self + 0x7c);
	header.data().set(c.eax);
	if (c.eax == c.edi) {
		civ3::call_import(c, civ3::imports::HeapFree, {rd(c, g::_crtheap), c.edi, header.region().get()},
		                  self + 0x93);
		return fail();
	}
	header.uncommitted() = 0xFFFFFFFFu;
	header.entry_hi() = c.edi;
	header.entry_lo() = 0;
	wr(c, g::__sbh_cntHeaderList, rd(c, g::__sbh_cntHeaderList) + 1);
	c.eax = header.region().get();
	SbhRegion(c, c.eax).group_in_use() = -1;
	c.eax = header.addr;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return c.eax;
}

// __sbh_alloc_new_group(header): commits the region's first uncommitted
// group, empties its free lists and makes each of its 8 pages one free
// block in the last list, linked page to page. The group's index, or -1 if
// it cannot be committed.
CIV3_CDECL(__sbh_alloc_new_group) {
	constexpr uint32_t self = civ3::entries::__sbh_alloc_new_group;
	constexpr uint32_t mem_commit = 0x1000, page_readwrite = 4;
	// A page's block: 0xff0 bytes from 0xc into the page, between dwords of
	// -1 at 8 and at 0xffc, which look like the ends of blocks in use, so
	// that no block merges across pages.
	constexpr uint32_t page_block = sbh::page_bytes - 0x10;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	const uint32_t group = c.ebp - 4;
	c.ecx = rd(c, c.ebp + 8);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	const SbhHeader header(c, c.ecx);
	const SbhRegion region(c, header.region().get());
	c.esi = region.addr;
	c.eax = header.uncommitted().get();
	c.ebx = 0;
	while (static_cast<int32_t>(c.eax) >= 0) {
		c.eax <<= 1;
		++c.ebx;
	}
	c.eax = c.ebx;
	civ3::push(c, sbh::last_list);
	c.edx = civ3::pop(c);
	c.eax = region.groups()[c.eax].addr;
	wr(c, group, c.eax);
	do {
		SbhEntry(c, c.eax).prev().set(c.eax);
		SbhEntry(c, c.eax).next().set(c.eax);
		c.eax += 8;
	} while (--c.edx);
	c.edi = (c.ebx << 15) + header.data().get();
	c.eax = civ3::call_import(c, civ3::imports::VirtualAlloc, {c.edi, sbh::group_bytes, mem_commit, page_readwrite},
	                          self + 0x57);
	if (!c.eax) {
		c.eax = 0xFFFFFFFFu;
	} else {
		c.edx = c.edi + sbh::group_bytes - sbh::page_bytes;
		if (c.edi <= c.edx) {
			c.eax = c.edi + 0x10;
			do {
				// eax is the page's block's links, after its size at 0xc.
				wr(c, c.eax - 8, 0xFFFFFFFFu);
				wr(c, c.eax + 0xfec, 0xFFFFFFFFu);
				c.ecx = c.eax + 0xffc;
				wr(c, c.eax - 4, page_block);
				wr(c, c.eax, c.ecx);
				c.ecx = c.eax - 0x1004;
				wr(c, c.eax + 4, c.ecx);
				wr(c, c.eax + 0xfe8, page_block);
				c.eax += sbh::page_bytes;
				c.ecx = c.eax - 0x10;
			} while (c.ecx <= c.edx);
		}
		// The last list runs from the first page's block to the last's.
		const SbhEntry head = SbhGroup(c, rd(c, group)).head(sbh::last_list);
		c.eax = head.addr;
		c.ecx = c.edi + 0xc;
		civ3::push(c, 1);
		c.edi = civ3::pop(c);
		head.next().set(c.ecx);
		SbhEntry(c, c.ecx).prev().set(c.eax);
		c.ecx = c.edx + 0xc;
		head.prev().set(c.ecx);
		SbhEntry(c, c.ecx).next().set(c.eax);
		region.group_hi()[c.ebx] = 0;
		region.group_lo()[c.ebx] = c.edi;
		const uint8_t was = region.size_counts()[sbh::last_list];
		set_cl(c, static_cast<uint8_t>(was + 1));
		c.eax = header.addr;
		region.size_counts()[sbh::last_list] = cl(c);
		if (!was) header.entry_lo() |= c.edi;
		c.ecx = c.ebx;
		c.edx = ~list_bit(c.ecx);
		header.uncommitted() &= c.edx;
		c.eax = c.ebx;
	}
	leave(c);
	return c.eax;
}

namespace {

// realloc's move of a block of the small-block heap to the new block in
// edi: as many bytes as its size word with the in-use bit taken off says,
// but at most the new size, then the old block freed.
void move_block(rc::Cpu& c, uint32_t header_slot, uint32_t copy_ret, uint32_t free_ret) {
	c.eax = rd(c, c.ebx - 4) - 1;
	if (c.eax >= c.esi) c.eax = c.esi;
	civ3::push(c, c.eax);
	civ3::push(c, c.ebx);
	civ3::push(c, c.edi);
	civ3::call(c, civ3_memcpy, {}, copy_ret);
	civ3::push(c, c.ebx);
	civ3::push(c, rd(c, header_slot));
	civ3::call(c, civ3___sbh_free_block, {}, free_ret);
	c.esp += 0x14;
}

// realloc's work, block in ebx, between its prologue and epilogue: returns
// eax.
uint32_t resize(rc::Cpu& c, uint32_t size_slot) {
	constexpr uint32_t self = civ3::entries::realloc;
	if (!c.ebx) {
		c.eax = civ3::call(c, civ3_malloc, {rd(c, size_slot)}, self + 0x15);
		civ3::pop_ecx(c);
		return c.eax;
	}
	c.esi = rd(c, size_slot);
	if (!c.esi) {
		civ3::call(c, civ3_free, {c.ebx}, self + 0x28);
		civ3::pop_ecx(c);
		return 0;
	}
	for (;;) {
		c.edi = 0;
		if (c.esi <= max_request) {
			civ3::push(c, heap_lock);
			civ3::call(c, civ3__lock, {}, self + 0x42);
			civ3::push(c, c.ebx);
			c.eax = civ3::call(c, civ3___sbh_find_block, {}, self + 0x48);
			c.ecx = civ3::pop(c);
			// The size's slot keeps the header.
			wr(c, size_slot, c.eax);
			c.ecx = civ3::pop(c);
			if (c.eax) {
				// A block of the small-block heap: resized in place, or moved
				// to another one, or to the process heap.
				if (c.esi <= rd(c, g::__sbh_threshold)) {
					civ3::push(c, c.esi);
					civ3::push(c, c.ebx);
					civ3::push(c, c.eax);
					c.eax = civ3::call(c, civ3___sbh_resize_block, {}, self + 0x65);
					c.esp += 0xc;
					if (c.eax) {
						c.edi = c.ebx;
					} else {
						civ3::push(c, c.esi);
						c.eax = civ3::call(c, civ3___sbh_alloc_block, {}, self + 0x76);
						c.edi = c.eax;
						c.ecx = civ3::pop(c);
						if (c.edi) move_block(c, size_slot, self + 0x8f, self + 0x98);
					}
				}
				if (!c.edi) {
					c.esi = round_up(c, c.esi);
					c.eax = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, c.esi},
					                          self + 0xbb);
					c.edi = c.eax;
					if (c.edi) move_block(c, size_slot, self + 0xd3, self + 0xdc);
				}
				civ3::push(c, heap_lock);
				civ3::call(c, civ3__unlock, {}, self + 0xe6);
				c.ecx = civ3::pop(c);
			} else {
				civ3::push(c, heap_lock);
				civ3::call(c, civ3__unlock, {}, self + 0xf0);
				c.ecx = civ3::pop(c);
				c.esi = round_up(c, c.esi);
				c.eax = civ3::call_import(c, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, c.ebx, c.esi},
				                          self + 0x10e);
				c.edi = c.eax;
			}
			if (c.edi) return c.edi;
		}
		if (!rd(c, g::_newmode)) return c.edi;
		c.eax = civ3::call(c, civ3__callnewh, {c.esi}, self + 0x123);
		civ3::pop_ecx(c);
		if (!c.eax) return 0;
	}
}

} // namespace

// realloc(block, size): malloc's for a null block, free's (and 0) for a
// size of 0. A block of the small-block heap is resized in place if the
// size is up to the threshold and it can be, else moved to a new block of
// the small-block heap or the process heap; another block is
// HeapReAlloc's. A failure goes to the new handler if _newmode says so.
CIV3_CDECL(realloc) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ebx);
	c.ebx = rd(c, c.ebp + 8);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.eax = resize(c, c.ebp + 0xc);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// calloc(count, size): a zeroed block of count * size bytes (the product
// modulo 2^32), from the small-block heap up to its threshold (cleared with
// memset) or the process heap, or 0. A failure goes to the new handler if
// _newmode says so.
CIV3_CDECL(calloc) {
	constexpr uint32_t self = civ3::entries::calloc;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rd(c, c.esp + 0xc);
	civ3::push(c, c.edi);
	c.esi *= rd(c, c.esp + 0x14);
	c.ebx = c.esi;
	if (c.esi <= max_request) c.esi = round_up(c, c.esi);
	for (;;) {
		c.edi = 0;
		if (c.esi <= max_request) {
			if (c.ebx <= rd(c, g::__sbh_threshold)) {
				civ3::push(c, heap_lock);
				civ3::call(c, civ3__lock, {}, self + 0x36);
				civ3::push(c, c.ebx);
				c.eax = civ3::call(c, civ3___sbh_alloc_block, {}, self + 0x3c);
				civ3::push(c, heap_lock);
				c.edi = c.eax;
				civ3::call(c, civ3__unlock, {}, self + 0x45);
				c.esp += 0xc;
				if (c.edi) {
					civ3::call(c, civ3_memset, {c.edi, 0, c.ebx}, self + 0x80);
					c.eax = c.edi;
					break;
				}
			}
			c.eax = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), heap_zero_memory, c.esi},
			                          self + 0x5b);
			c.edi = c.eax;
			if (c.edi) break;
		}
		c.eax = c.edi;
		if (!rd(c, g::_newmode)) break;
		c.eax = civ3::call(c, civ3__callnewh, {c.esi}, self + 0x70);
		civ3::pop_ecx(c);
		if (!c.eax) break;
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return c.eax;
}

// _msize(block): the size of a block, as its caller asked for it: for one
// of the small-block heap its size less the header, the trailer and the
// in-use bit (so up to 15 bytes more than asked), for another HeapSize's.
CIV3_CDECL(_msize) {
	constexpr uint32_t self = civ3::entries::_msize;
	civ3::push(c, c.esi);
	civ3::push(c, heap_lock);
	civ3::call(c, civ3__lock, {}, self + 8);
	c.esi = rd(c, c.esp + 0xc);
	civ3::push(c, c.esi);
	c.eax = civ3::call(c, civ3___sbh_find_block, {}, self + 0x12);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	if (c.eax) {
		c.esi = rd(c, c.esi - 4);
		civ3::push(c, heap_lock);
		c.esi -= 9;
		civ3::call(c, civ3__unlock, {}, self + 0x25);
		c.ecx = civ3::pop(c);
	} else {
		civ3::push(c, heap_lock);
		civ3::call(c, civ3__unlock, {}, self + 0x2f);
		c.ecx = civ3::pop(c);
		c.eax = civ3::call_import(c, civ3::imports::HeapSize, {rd(c, g::_crtheap), 0, c.esi}, self + 0x3f);
		c.esi = c.eax;
	}
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	return c.eax;
}

#else // GOG's

CIV3_RECOMPILED(__heap_select);

namespace {

namespace g = civ3::globals;

// The functions read __active_heap into eax to choose the heap, which the
// imports they call next see (and may push).

// The frame of the functions with a __try (MSVC's _except_handler3 frame):
// ebp, the registration (the try level, -1 outside the __try, the scope
// table, the handler and the previous registration) linked into fs:[0],
// `locals` bytes and the saved ebx, esi and edi. Their __try blocks are on
// the small-block heaps' paths alone, which the game never takes.
void enter_seh(rc::Cpu& c, uint32_t scopetable, uint32_t locals) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, 0xFFFFFFFFu);
	civ3::push(c, scopetable);
	civ3::push(c, civ3::entries::_except_handler3);
	c.eax = rd(c, c.fs_base);
	civ3::push(c, c.eax);
	wr(c, c.fs_base, c.esp);
	c.esp -= locals;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
}

// Its epilogue: the registration unlinked through ecx, the frame left.
uint32_t leave_seh(rc::Cpu& c, uint32_t r) {
	c.ecx = rd(c, c.ebp - 0x10);
	wr(c, c.fs_base, c.ecx);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::leave_frame(c);
	return r;
}

} // namespace

// free(block): HeapFree's, for any block but null, which does nothing (and
// leaves in eax what the frame's set-up leaves there).
CIV3_CDECL(free) {
	enter_seh(c, g::free_scopetable, 0x18);
	c.esi = rd(c, c.ebp + 8);
	if (c.esi) {
		c.eax = rd(c, g::__active_heap);
		c.eax = civ3::call_import(c, civ3::imports::HeapFree, {rd(c, g::_crtheap), 0, c.esi},
		                          civ3::entries::free + 0xda);
	}
	return leave_seh(c, c.eax);
}

// _heap_alloc(size): HeapAlloc's block of size bytes, at least 1, rounded
// up to 16.
CIV3_CDECL(_heap_alloc) {
	enter_seh(c, g::heap_alloc_scopetable, 0xc);
	c.eax = round_up(c, rd(c, c.ebp + 8));
	c.eax = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, c.eax},
	                          civ3::entries::_heap_alloc + 0xed);
	return leave_seh(c, c.eax);
}

// _heap_init(mtflag): the process heap, serialised unless mtflag, and the
// heap __heap_select chooses (__active_heap). 1, or 0 if HeapCreate fails.
CIV3_CDECL(_heap_init) {
	constexpr uint32_t self = civ3::entries::_heap_init;
	constexpr uint32_t system_heap = 1;
	c.eax = A(0) == 0;
	c.eax = civ3::call_import(c, civ3::imports::HeapCreate, {c.eax, heap_initial, 0}, self + 0x17);
	wr(c, g::_crtheap, c.eax);
	if (!c.eax) return 0;
	c.eax = civ3::call(c, civ3___heap_select, {}, self + 0x25);
	wr(c, g::__active_heap, c.eax);
	// The small-block heaps' set-up, and every path of theirs, is left out:
	// __heap_select chooses the process heap on Windows 2000 and later,
	// and the HLE reports Windows XP.
	if (c.eax != system_heap) rc::trap(c, self + 0x25, "__heap_select chose a small-block heap");
	civ3::push(c, 1);
	return civ3::pop(c);
}

// realloc(block, size): malloc's for a null block, free's (and 0) for a
// size of 0, else HeapReAlloc's with the size at least 1 and rounded up to
// 16. A failure goes to the new handler if _newmode says so.
CIV3_CDECL(realloc) {
	constexpr uint32_t self = civ3::entries::realloc;
	enter_seh(c, g::realloc_scopetable, 0x28);
	c.ebx = rd(c, c.ebp + 8);
	c.edi = 0;
	if (c.ebx == c.edi) {
		c.eax = civ3::call(c, civ3_malloc, {rd(c, c.ebp + 0xc)}, self + 0x34);
		civ3::pop_ecx(c);
		return leave_seh(c, c.eax);
	}
	c.esi = rd(c, c.ebp + 0xc);
	if (c.esi == c.edi) {
		civ3::call(c, civ3_free, {c.ebx}, self + 0x47);
		civ3::pop_ecx(c);
		return leave_seh(c, 0);
	}
	for (;;) {
		c.eax = 0;
		if (c.esi <= max_request) {
			c.esi = round_up(c, c.esi);
			c.eax = civ3::call_import(c, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), c.edi, c.ebx, c.esi},
			                          self + 0x307);
		}
		if (c.eax != c.edi || rd(c, g::_newmode) == c.edi) return leave_seh(c, c.eax);
		c.eax = civ3::call(c, civ3__callnewh, {c.esi}, self + 0x319);
		civ3::pop_ecx(c);
		if (!c.eax) return leave_seh(c, 0);
	}
}

// calloc(count, size): HeapAlloc's zeroed block of count * size bytes (the
// product modulo 2^32), at least 1 and rounded up to 16, or 0. A failure
// goes to the new handler if _newmode says so.
CIV3_CDECL(calloc) {
	constexpr uint32_t self = civ3::entries::calloc;
	enter_seh(c, g::calloc_scopetable, 0x18);
	// The size's slot and the local at ebp-0x1c keep the product, the slot
	// then the rounded size; the block is the local at ebp-0x20.
	const uint32_t size_slot = c.ebp + 0xc, block = c.ebp - 0x20;
	c.esi = rd(c, c.ebp + 8) * rd(c, size_slot);
	wr(c, size_slot, c.esi);
	wr(c, c.ebp - 0x1c, c.esi);
	c.ebx = 0;
	if (c.esi <= max_request) {
		c.esi = round_up(c, c.esi);
		wr(c, size_slot, c.esi);
	}
	for (;;) {
		wr(c, block, c.ebx);
		if (c.esi <= max_request) {
			c.eax = rd(c, g::__active_heap);
			c.eax = civ3::call_import(c, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), heap_zero_memory, c.esi},
			                          self + 0xfc);
			wr(c, block, c.eax);
		}
		if (rd(c, block) != c.ebx || rd(c, g::_newmode) == c.ebx) return leave_seh(c, rd(c, block));
		c.eax = civ3::call(c, civ3__callnewh, {c.esi}, self + 0x112);
		civ3::pop_ecx(c);
		if (!c.eax) return leave_seh(c, c.eax);
	}
}

// _msize(block): HeapSize's.
CIV3_CDECL(_msize) {
	enter_seh(c, g::msize_scopetable, 0x1c);
	c.eax = rd(c, g::__active_heap);
	c.eax = civ3::call_import(c, civ3::imports::HeapSize, {rd(c, g::_crtheap), 0, rd(c, c.ebp + 8)},
	                          civ3::entries::_msize + 0xcf);
	c.esi = c.eax;
	return leave_seh(c, c.eax);
}

#endif
