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
// original. Of the originals' frames the functions keep only what later code
// reads (tools/recomp/data/kept.json), and they call at the originals'
// depths, as later code reads their callees' frames where the originals'
// calls leave them. Their callees save the registers they are called with
// below the stack, where later code reads some of them, so the functions keep
// in ebx, esi, edi and ebp what the originals keep there at their calls.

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

// An import's call from `depth` bytes below the entry esp, through its IAT
// slot.
uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args,
                   uint32_t ret = rc::return_to_host) {
	return civ3::call_indirect_at(c, depth, rd(c, slot), args, ret);
}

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
uint32_t round_up(uint32_t size) { return ((size ? size : 1) + 0xf) & ~0xfu; }

} // namespace

// The parts both releases have the same code for, at other addresses.

// operator new(size): _nh_malloc(size, 1), so a failure goes to the new
// handler. Later code reads the top byte of the call's return address.
CIV3_CDECL(operator_new) {
	return civ3::call(c, civ3__nh_malloc, {A(0), 1}, civ3::entries::operator_new + 0xb);
}

// operator delete(block): free's. Later code reads the top bytes of the
// call's return address.
CIV3_CDECL(operator_delete) { return civ3::call(c, civ3_free, {A(0)}, civ3::entries::operator_delete + 9); }

// malloc(size): _nh_malloc(size, _newmode).
CIV3_CDECL(malloc) { return civ3::call(c, civ3__nh_malloc, {A(0), rd(c, civ3::globals::_newmode)}); }

// _nh_malloc(size, new_handler): a block of the heap, or 0. With
// new_handler set, a failure calls the new handler (_callnewh) and tries
// again for as long as it says it freed something. Sizes above
// max_request fail at once. Later code reads the return address of the last
// call.
CIV3_CDECL(_nh_malloc) {
	constexpr uint32_t self = civ3::entries::_nh_malloc;
	const uint32_t size = A(0);
	if (size > max_request) return 0;
	for (;;) {
		if (const uint32_t block = civ3::call(c, civ3__heap_alloc, {size}, self + 0x10)) return block;
		if (!A(1) || !civ3::call(c, civ3__callnewh, {size}, self + 0x24)) return 0;
	}
}

// _callnewh(size): 1 if there is a new handler (_pnhHeap) and it returns
// nonzero, else 0. Nothing in the game sets one.
CIV3_CDECL(_callnewh) {
	const uint32_t handler = rd(c, civ3::globals::_pnhHeap);
	return handler && civ3::call_indirect(c, handler, {A(0)}) ? 1 : 0;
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

constexpr uint32_t header_bytes = sizeof(civ3::SbhHeaderLayout);

// `sar r, 4`.
uint32_t sar4(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(v) >> 4); }
// The bit of a free list in a bit vector, 0x80000000 >> n, with the count
// masked to 5 bits as the CPU masks cl.
uint32_t list_bit(uint32_t n) { return 0x80000000u >> (n & 31); }

// The free list a block of `size` bytes goes to: size / 16 - 1, at most
// the last.
uint32_t list_of(uint32_t size) {
	const uint32_t i = sar4(size) - 1;
	return i > sbh::last_list ? sbh::last_list : i;
}

// Whether the bits at `hi` and `lo` (a header's or a group's) have a free
// list that the masks let through.
bool has_list(rc::Cpu& c, uint32_t hi, uint32_t lo, uint32_t hi_mask, uint32_t lo_mask) {
	return ((rd(c, lo) & lo_mask) | (rd(c, hi) & hi_mask)) != 0;
}

// Takes free list `list` of group `index` out of the region's bits, when the
// list's last entry leaves it, and out of the header's when no group of the
// region has the list any more. Returns the inverted bit.
uint32_t clear_list_bits(const SbhHeader& header, const SbhRegion& region, uint32_t list, uint32_t index) {
	const bool high = list < 0x20;
	const uint32_t mask = ~list_bit(high ? list : list - 0x20);
	if (high) region.group_hi()[index] &= mask;
	else region.group_lo()[index] &= mask;
	if (!--region.size_counts()[list]) {
		if (high) header.entry_hi() &= mask;
		else header.entry_lo() &= mask;
	}
	return mask;
}

// Puts free list `list` of group `index` into the region's bits, when its
// first entry joins it, and into the header's when it is the region's first
// group with the list. Returns the region's count of groups with the list
// before.
uint8_t set_list_bits(const SbhHeader& header, const SbhRegion& region, uint32_t list, uint32_t index) {
	const uint8_t was = region.size_counts()[list];
	region.size_counts()[list] = static_cast<uint8_t>(was + 1);
	if (list < 0x20) {
		if (!was) header.entry_hi() |= list_bit(list);
		region.group_hi()[index] |= list_bit(list);
	} else {
		if (!was) header.entry_lo() |= list_bit(list - 0x20);
		region.group_lo()[index] |= list_bit(list - 0x20);
	}
	return was;
}

// Puts `entry` first in the free list `head`; whether the list was empty.
bool push_entry(rc::Cpu& c, const SbhEntry& entry, const SbhEntry& head) {
	entry.next().set(head.next().get());
	entry.prev().set(head.addr);
	head.next().set(entry.addr);
	SbhEntry(c, entry.next().get()).prev().set(entry.addr);
	return entry.next().get() == entry.prev().get();
}

// Takes `entry` out of its free list.
void unlink_entry(rc::Cpu& c, const SbhEntry& entry) {
	SbhEntry(c, entry.prev().get()).next().set(entry.next().get());
	SbhEntry(c, entry.next().get()).prev().set(entry.prev().get());
}

// Whether `entry` is the only one of its free list.
bool alone(const SbhEntry& entry) { return entry.next().get() == entry.prev().get(); }

} // namespace

// free(block): a block of the small-block heap goes back to it, any other
// to the process heap; null does nothing (and leaves eax as it was). Later
// code reads the top bytes of the esi the original saves and of the
// arguments of its calls, which are at the original's depths; the original
// keeps the block in esi, which __sbh_free_block saves.
CIV3_CDECL(free) {
	const uint32_t block = A(0);
	civ3::leave(c, -4, c.esi);
	if (!block) return c.eax;
	const civ3::Holding esi(c, &rc::Cpu::esi, block);
	civ3::call_at(c, 4, civ3__lock, {heap_lock});
	if (const uint32_t header = civ3::call_at(c, 8, civ3___sbh_find_block, {block})) {
		civ3::call_at(c, 4, civ3___sbh_free_block, {header, block});
		return civ3::call_at(c, 12, civ3__unlock, {heap_lock});
	}
	civ3::call_at(c, 4, civ3__unlock, {heap_lock});
	return import_at(c, 4, civ3::imports::HeapFree, {rd(c, g::_crtheap), 0, block});
}

// _heap_alloc(size): from the small-block heap up to its threshold, and
// from the process heap when that is larger or the small-block heap has no
// room, rounded up to 16 bytes. Later code reads the edi the original saves,
// the return addresses of its last calls and bytes of their arguments.
CIV3_CDECL(_heap_alloc) {
	constexpr uint32_t self = civ3::entries::_heap_alloc;
	const uint32_t size = A(0);
	civ3::leave(c, -8, c.edi);
	if (size <= rd(c, g::__sbh_threshold)) {
		civ3::call_at(c, 8, civ3__lock, {heap_lock});
		const uint32_t block = civ3::call_at(c, 12, civ3___sbh_alloc_block, {size});
		civ3::call_at(c, 16, civ3__unlock, {heap_lock}, self + 0x24);
		if (block) return block;
	}
	return import_at(c, 8, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, round_up(size)}, self + 0x4b);
}

// _heap_init(mtflag): the process heap, serialised unless mtflag, and the
// small-block heap's headers. 1, or 0 if either fails.
CIV3_CDECL(_heap_init) {
	const uint32_t heap = import_at(c, 0, civ3::imports::HeapCreate, {A(0) == 0 ? 1u : 0u, heap_initial, 0});
	wr(c, g::_crtheap, heap);
	if (!heap) return 0;
	if (!civ3::call(c, civ3___sbh_heap_init)) {
		import_at(c, 0, civ3::imports::HeapDestroy, {rd(c, g::_crtheap)});
		return 0;
	}
	return 1;
}

// The small-block heap's set-up: the array of region headers, for 16 of
// them at first, empty. 1, or 0 if the process heap has no room.
CIV3_CDECL(__sbh_heap_init) {
	const uint32_t headers =
		import_at(c, 0, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, sbh::headers_growth * header_bytes});
	wr(c, g::__sbh_pHeaderList, headers);
	if (!headers) return 0;
	wr(c, g::__sbh_pHeaderDefer, 0);
	wr(c, g::__sbh_cntHeaderList, 0);
	wr(c, g::__sbh_pHeaderScan, headers);
	wr(c, g::__sbh_sizeHeaderList, sbh::headers_growth);
	return 1;
}

// The header of the region a block is in, or 0 if no region holds it.
CIV3_CDECL(__sbh_find_block) {
	const uint32_t block = A(0);
	const uint32_t first = rd(c, g::__sbh_pHeaderList);
	const uint32_t end = first + rd(c, g::__sbh_cntHeaderList) * header_bytes;
	for (uint32_t header = first; header < end; header += header_bytes)
		if (block - SbhHeader(c, header).data().get() < sbh::region_bytes) return header;
	return 0;
}

// __sbh_alloc_block(size): a block of the small-block heap for `size`
// bytes, or 0. With its header, rounded up to 16 bytes, it comes from the
// smallest free list large enough: in the first region that has one, from
// the region used last (__sbh_pHeaderScan) on and then from the start; or
// failing that, in a group newly committed in the first region that has an
// uncommitted one, in the same order, or in a new region. In the region it
// takes the group used last if that has such a list, else the first that
// has. The block is the end of the list's first entry, whose rest stays
// free, in the list of its new size.
//
// Later code reads the ebx and the top bytes of the edi the original saves,
// its locals of the size and of a list's inverted bit, the argument's slot,
// which it keeps the header in, and 40 bytes down the last of: the return
// address of its call of __sbh_alloc_new_region, the argument of
// __sbh_alloc_new_group, and the constants it loads with a push and a pop.
CIV3_CDECL(__sbh_alloc_block) {
	constexpr uint32_t self = civ3::entries::__sbh_alloc_block;
	// Where the original pushes its last calls' arguments and its constants.
	constexpr int32_t below = -40;
	civ3::leave(c, -28, c.ebx);
	civ3::leave(c, -36, c.edi);
	const uint32_t size = (A(0) + 0x17) & ~0xfu;
	civ3::leave(c, -20, size);
	// The masks of the lists large enough: bit 31 of the high word is list 0.
	const uint32_t first_list = sar4(size) - 1;
	uint32_t hi_mask = 0, lo_mask;
	if (static_cast<int32_t>(first_list) < 0x20) {
		hi_mask = 0xFFFFFFFFu >> (first_list & 31);
		lo_mask = 0xFFFFFFFFu;
	} else {
		lo_mask = 0xFFFFFFFFu >> ((first_list - 0x20) & 31);
	}
	auto fits = [&](uint32_t header) { return has_list(c, header, header + 4, hi_mask, lo_mask); };
	auto uncommitted = [&](uint32_t header) { return SbhHeader(c, header).uncommitted().get() != 0; };

	// A region with a free block large enough, from the scan to the end and
	// from the start to the scan.
	const uint32_t first = rd(c, g::__sbh_pHeaderList);
	const uint32_t end = first + rd(c, g::__sbh_cntHeaderList) * header_bytes;
	const uint32_t scan = rd(c, g::__sbh_pHeaderScan);
	uint32_t header = scan;
	if (header < end)
		while (!fits(header) && (header += header_bytes) < end) {}
	bool found = header != end;
	if (!found) {
		for (header = first; header < scan && !fits(header); header += header_bytes) {}
		found = header != scan;
	}
	if (!found) {
		// A region with a group to commit, in the same order, or a new one.
		while (header < end && !uncommitted(header)) header += header_bytes;
		if (header == end) {
			for (header = first; header < scan && !uncommitted(header); header += header_bytes) {}
			if (header == scan) {
				header = civ3::call_at(c, 36, civ3___sbh_alloc_new_region, {}, self + 0xd1);
				if (!header) {
					rc::wr32(c.mem, c.esp + 4, 0);
					return 0;
				}
			}
		}
		// __sbh_alloc_new_group saves esi, which holds the high mask.
		const civ3::Holding esi(c, &rc::Cpu::esi, hi_mask);
		const uint32_t committed = civ3::call_at(c, 36, civ3___sbh_alloc_new_group, {header});
		SbhRegion(c, SbhHeader(c, header).region().get()).group_in_use() = static_cast<int32_t>(committed);
		if (SbhRegion(c, SbhHeader(c, header).region().get()).group_in_use() == -1) {
			rc::wr32(c.mem, c.esp + 4, header);
			return 0;
		}
	}
	rc::wr32(c.mem, c.esp + 4, header);
	const SbhHeader hdr(c, header);

	// The group: the one used last if it has a list large enough, else the
	// first that has.
	wr(c, g::__sbh_pHeaderScan, header);
	const SbhRegion region(c, hdr.region().get());
	auto group_fits = [&](uint32_t i) {
		return has_list(c, region.group_hi()[i].addr, region.group_lo()[i].addr, hi_mask, lo_mask);
	};
	uint32_t index = static_cast<uint32_t>(region.group_in_use().get());
	if (index == 0xFFFFFFFFu || !group_fits(index))
		for (index = 0; !group_fits(index); ++index) {}

	// The smallest list large enough, by the group's bits.
	const SbhGroup group = region.groups()[index];
	uint32_t list = 0, bits = region.group_hi()[index] & hi_mask;
	if (!bits) {
		bits = region.group_lo()[index] & lo_mask;
		civ3::leave(c, below, 0x20);
		list = 0x20;
	}
	for (; static_cast<int32_t>(bits) >= 0; bits <<= 1) ++list;

	// Its first entry, and the list of what is left of it.
	const SbhEntry entry(c, group.head(list).next().get());
	const uint32_t left = static_cast<uint32_t>(entry.size_front().get()) - size;
	uint32_t left_list = sar4(left) - 1;
	if (static_cast<int32_t>(left_list) > static_cast<int32_t>(sbh::last_list)) {
		civ3::leave(c, below, sbh::last_list);
		left_list = sbh::last_list;
	}
	if (left_list != list) {
		// Out of its list, whose bits are cleared when it was the last entry
		// (and the header's when no group has the list any more).
		if (alone(entry)) civ3::leave(c, -24, clear_list_bits(hdr, region, list, index));
		unlink_entry(c, entry);
		// Into the list of its new size, first, whose bits are set when it was
		// empty. The original tells the high word's lists by a signed
		// comparison here, which a size left over that is negative reaches,
		// and keeps the region's count of groups with the list in the top
		// byte of the header's slot.
		if (left && push_entry(c, entry, group.head(left_list))) {
			const uint8_t was = region.size_counts()[left_list];
			rc::wr8(c.mem, c.esp + 7, was);
			region.size_counts()[left_list] = static_cast<uint8_t>(was + 1);
			if (static_cast<int32_t>(left_list) < 0x20) {
				if (!was) hdr.entry_hi() |= list_bit(left_list);
				region.group_hi()[index] |= list_bit(left_list);
			} else {
				if (!was) hdr.entry_lo() |= list_bit(left_list - 0x20);
				region.group_lo()[index] |= list_bit(left_list - 0x20);
			}
		}
	}
	// What is left stays free before the block, which is at the entry's end.
	if (left) {
		entry.size_front() = static_cast<int32_t>(left);
		entry.size_back(left) = static_cast<int32_t>(left);
	}
	const SbhEntry block(c, entry.addr + left);
	block.size_front() = static_cast<int32_t>(size + 1);
	block.size_back(size) = static_cast<int32_t>(size + 1);
	// A group that was empty is no longer the one to decommit.
	if (!group.entries()++ && header == rd(c, g::__sbh_pHeaderDefer) && index == rd(c, g::__sbh_indGroupDefer))
		wr(c, g::__sbh_pHeaderDefer, 0);
	region.group_in_use() = static_cast<int32_t>(index);
	return block.addr + 4;
}

// __sbh_free_block(header, block): the block back to its group, merged
// with the free blocks before and after it, into the list of its new size.
// A group that ends up empty is decommitted, but only when another one does
// (__sbh_pHeaderDefer and __sbh_indGroupDefer remember it till then, unless
// it is used again), and a region whose groups are all decommitted then is
// released, its header taken out of the array. Returns what the original
// leaves in eax: the group, or the header it defers.
//
// Later code reads the esi and edi the original saves, its locals of the
// group and of whether the block before is in use, and the block's
// argument slot, which it keeps the list of a free block it merges with in
// (the block until then), and whose top byte gets the region's count of
// groups with the merged block's list.
CIV3_CDECL(__sbh_free_block) {
	const SbhHeader header(c, A(0));
	const uint32_t list_slot = c.esp + 8;
	civ3::leave(c, -32, c.esi);
	civ3::leave(c, -36, c.edi);
	const SbhRegion region(c, header.region().get());
	const uint32_t index = (A(1) - header.data().get()) >> 15;
	SbhEntry entry(c, A(1) - 4);
	uint32_t size = rd(c, entry.addr) - 1;
	const uint32_t prev_size = rd(c, entry.addr - 4);
	const SbhGroup group = region.groups()[index];
	civ3::leave(c, -20, group.addr);
	const uint32_t next_size = rd(c, entry.addr + size);
	if (!(next_size & 1)) {
		// The free block after it, out of its list.
		const uint32_t next_list = list_of(next_size);
		wr(c, list_slot, next_list);
		const SbhEntry next(c, entry.addr + size);
		if (alone(next)) clear_list_bits(header, region, next_list, index);
		unlink_entry(c, next);
		size += next_size;
	}
	uint32_t list = list_of(size);
	const uint32_t prev_used = prev_size & 1;
	civ3::leave(c, -24, prev_used);
	if (!prev_used) {
		// The free block before it, which it merges into, out of its list
		// unless that is the list of the merged size.
		const SbhEntry prev(c, entry.addr - prev_size);
		const uint32_t prev_list = list_of(prev_size);
		wr(c, list_slot, prev_list);
		size += prev_size;
		list = list_of(size);
		if (prev_list != list) {
			if (alone(prev)) clear_list_bits(header, region, prev_list, index);
			unlink_entry(c, prev);
		}
		entry = prev;
	}
	// Into the list of the merged size, first.
	if ((prev_used || rd(c, list_slot) != list) && push_entry(c, entry, group.head(list)))
		rc::wr8(c.mem, list_slot + 3, set_list_bits(header, region, list, index));
	entry.size_front() = static_cast<int32_t>(size);
	entry.size_back(size) = static_cast<int32_t>(size);
	if (--group.entries() != 0) return group.addr;

	// The group is empty: the one remembered before is decommitted now, and
	// this one remembered instead.
	uint32_t deferred = header.addr;
	if (const uint32_t defer = rd(c, g::__sbh_pHeaderDefer)) {
		// The release passes the decommit's size again, which is MEM_RELEASE.
		constexpr uint32_t mem_decommit = 0x4000, mem_release = 0x8000;
		static_assert(mem_release == sbh::group_bytes);
		const SbhHeader other(c, defer);
		const uint32_t other_index = rd(c, g::__sbh_indGroupDefer);
		const uint32_t virtual_free = rd(c, civ3::imports::VirtualFree);
		civ3::call_indirect_at(c, 36, virtual_free,
		                       {(other_index << 15) + other.data().get(), sbh::group_bytes, mem_decommit});
		other.uncommitted() |= list_bit(other_index);
		const SbhRegion other_region(c, other.region().get());
		other_region.group_lo()[other_index] = 0;
		if (!--other_region.size_counts()[sbh::last_list]) other.entry_lo() &= 0xFFFFFFFEu;
		if (other.uncommitted() == 0xFFFFFFFFu) {
			// Every group of its region is decommitted: the region goes, and its
			// header comes out of the array.
			civ3::call_indirect_at(c, 36, virtual_free, {other.data().get(), 0, mem_release});
			import_at(c, 36, civ3::imports::HeapFree, {rd(c, g::_crtheap), 0, other.region().get()});
			const uint32_t list_end = rd(c, g::__sbh_cntHeaderList) * header_bytes + rd(c, g::__sbh_pHeaderList);
			civ3::call_at(c, 36, civ3_memmove, {defer, defer + header_bytes, list_end - defer - header_bytes});
			wr(c, g::__sbh_cntHeaderList, rd(c, g::__sbh_cntHeaderList) - 1);
			if (deferred > defer) deferred -= header_bytes;
			wr(c, g::__sbh_pHeaderScan, rd(c, g::__sbh_pHeaderList));
		}
	}
	wr(c, g::__sbh_pHeaderDefer, deferred);
	wr(c, g::__sbh_indGroupDefer, index);
	return deferred;
}

// __sbh_resize_block(header, block, size): the block grown in place into
// the free block after it, or shrunk with what it gives up freed (merged
// with a free block after it). 1, or 0 when it cannot grow. Later code reads
// the ebp the original saves. The original keeps the block's old size in
// the size's slot, then when it grows the head of a list and when it shrinks
// the size it frees, and the block it frees in the block's slot; the top
// byte of the slot of the list's head or of the freed block gets the
// region's count of groups with the list.
CIV3_CDECL(__sbh_resize_block) {
	const uint32_t block_slot = c.esp + 8, size_slot = c.esp + 0xc;
	civ3::leave(c, -4, c.ebp);
	const SbhHeader header(c, A(0));
	const uint32_t block = A(1);
	const uint32_t size = (A(2) + 0x17) & ~0xfu;
	const uint32_t index = (block - header.data().get()) >> 15;
	const SbhRegion region(c, header.region().get());
	const SbhGroup group = region.groups()[index];
	const uint32_t old_size = rd(c, block - 4) - 1;
	wr(c, size_slot, old_size);
	const SbhEntry next(c, old_size + block - 4);
	const uint32_t next_size = static_cast<uint32_t>(next.size_front().get());
	if (static_cast<int32_t>(size) > static_cast<int32_t>(old_size)) {
		// It grows into the next block, which must be free and large enough.
		if (next_size & 1) return 0;
		if (static_cast<int32_t>(size) > static_cast<int32_t>(next_size + old_size)) return 0;
		const uint32_t next_list = list_of(next_size);
		if (alone(next)) clear_list_bits(header, region, next_list, index);
		unlink_entry(c, next);
		const uint32_t left = next_size + (old_size - size);
		if (static_cast<int32_t>(left) > 0) {
			// What is left of it stays free after the block, first in the list
			// of its size.
			const SbhEntry rest(c, block + size - 4);
			const uint32_t list = list_of(left);
			const SbhEntry head = group.head(list);
			wr(c, size_slot, head.addr);
			if (push_entry(c, rest, head)) rc::wr8(c.mem, size_slot + 3, set_list_bits(header, region, list, index));
			rest.size_front() = static_cast<int32_t>(left);
			rest.size_back(left) = static_cast<int32_t>(left);
		}
		wr(c, block - 4, size + 1);
		wr(c, block + size - 8, size + 1);
	} else if (size != old_size) {
		// It shrinks: what it gives up is freed, merged with the next block
		// if that is free.
		uint32_t freed_size = old_size - size;
		wr(c, size_slot, freed_size);
		wr(c, block - 4, size + 1);
		const SbhEntry freed(c, block + size - 4);
		wr(c, block_slot, freed.addr);
		wr(c, freed.addr - 4, size + 1);
		uint32_t list = list_of(freed_size);
		if (!(next_size & 1)) {
			if (alone(next)) clear_list_bits(header, region, list_of(next_size), index);
			unlink_entry(c, next);
			freed_size += next_size;
			wr(c, size_slot, freed_size);
			list = list_of(freed_size);
		}
		if (push_entry(c, freed, group.head(list)))
			rc::wr8(c.mem, block_slot + 3, set_list_bits(header, region, list, index));
		freed.size_front() = static_cast<int32_t>(freed_size);
		freed.size_back(freed_size) = static_cast<int32_t>(freed_size);
	}
	return 1;
}

// __sbh_alloc_new_region(): a new region's header, at the end of the array
// (which grows by 16 headers when it is full), with the region's
// bookkeeping from the process heap and its 1 MiB of address space
// reserved, none of it committed. 0 if any of that fails.
CIV3_CDECL(__sbh_alloc_new_region) {
	constexpr uint32_t mem_reserve = 0x2000, page_readwrite = 4;
	uint32_t count = rd(c, g::__sbh_cntHeaderList);
	const uint32_t room = rd(c, g::__sbh_sizeHeaderList);
	if (count == room) {
		const uint32_t headers = import_at(c, 8, civ3::imports::HeapReAlloc,
		                                   {rd(c, g::_crtheap), 0, rd(c, g::__sbh_pHeaderList),
		                                    (room + sbh::headers_growth) * header_bytes});
		if (!headers) return 0;
		wr(c, g::__sbh_sizeHeaderList, rd(c, g::__sbh_sizeHeaderList) + sbh::headers_growth);
		wr(c, g::__sbh_pHeaderList, headers);
		count = rd(c, g::__sbh_cntHeaderList);
	}
	const SbhHeader header(c, rd(c, g::__sbh_pHeaderList) + count * header_bytes);
	const uint32_t region = import_at(c, 8, civ3::imports::HeapAlloc,
	                                  {rd(c, g::_crtheap), heap_zero_memory, sizeof(civ3::SbhRegionLayout)});
	header.region().set(region);
	if (!region) return 0;
	const uint32_t data =
		import_at(c, 8, civ3::imports::VirtualAlloc, {0, sbh::region_bytes, mem_reserve, page_readwrite});
	header.data().set(data);
	if (!data) {
		import_at(c, 8, civ3::imports::HeapFree, {rd(c, g::_crtheap), 0, header.region().get()});
		return 0;
	}
	header.uncommitted() = 0xFFFFFFFFu;
	header.entry_hi() = 0;
	header.entry_lo() = 0;
	wr(c, g::__sbh_cntHeaderList, rd(c, g::__sbh_cntHeaderList) + 1);
	SbhRegion(c, header.region().get()).group_in_use() = -1;
	return header.addr;
}

// __sbh_alloc_new_group(header): commits the region's first uncommitted
// group, empties its free lists and makes each of its 8 pages one free
// block in the last list, linked page to page. The group's index, or -1 if
// it cannot be committed. Later code reads the top bytes of the esi the
// original saves and its local of the group.
CIV3_CDECL(__sbh_alloc_new_group) {
	constexpr uint32_t mem_commit = 0x1000, page_readwrite = 4;
	// A page's block: 0xff0 bytes from 0xc into the page, between dwords of
	// -1 at 8 and at 0xffc, which look like the ends of blocks in use, so
	// that no block merges across pages.
	constexpr uint32_t page_block = sbh::page_bytes - 0x10;
	civ3::leave(c, -16, c.esi);
	const SbhHeader header(c, A(0));
	const SbhRegion region(c, header.region().get());
	uint32_t index = 0;
	for (uint32_t bits = header.uncommitted(); static_cast<int32_t>(bits) >= 0; bits <<= 1) ++index;
	const SbhGroup group = region.groups()[index];
	civ3::leave(c, -8, group.addr);
	// Every list but the last empty, its head linked to itself.
	for (uint32_t i = 0; i < sbh::last_list; ++i) {
		group.head(i).prev().set(group.head(i).addr);
		group.head(i).next().set(group.head(i).addr);
	}
	const uint32_t base = (index << 15) + header.data().get();
	if (!import_at(c, 20, civ3::imports::VirtualAlloc, {base, sbh::group_bytes, mem_commit, page_readwrite}))
		return 0xFFFFFFFFu;
	const uint32_t last_page = base + sbh::group_bytes - sbh::page_bytes;
	if (base <= last_page) {
		uint32_t page = base;
		do {
			const SbhEntry free_block(c, page + 0xc);
			wr(c, page + 8, 0xFFFFFFFFu);
			wr(c, page + 0xffc, 0xFFFFFFFFu);
			free_block.size_front() = static_cast<int32_t>(page_block);
			free_block.next().set(free_block.addr + sbh::page_bytes);
			free_block.prev().set(free_block.addr - sbh::page_bytes);
			free_block.size_back(page_block) = static_cast<int32_t>(page_block);
			page += sbh::page_bytes;
		} while (page <= last_page);
	}
	// The last list runs from the first page's block to the last's.
	const SbhEntry head = group.head(sbh::last_list);
	head.next().set(base + 0xc);
	SbhEntry(c, base + 0xc).prev().set(head.addr);
	head.prev().set(last_page + 0xc);
	SbhEntry(c, last_page + 0xc).next().set(head.addr);
	region.group_hi()[index] = 0;
	region.group_lo()[index] = 1;
	const uint8_t was = region.size_counts()[sbh::last_list];
	region.size_counts()[sbh::last_list] = static_cast<uint8_t>(was + 1);
	if (!was) header.entry_lo() |= 1;
	header.uncommitted() &= ~list_bit(index);
	return index;
}

namespace {

// realloc's move of the block to `moved`, a new block: as many bytes as the
// block's size word with the in-use bit taken off says, but at most the new
// size, then the block freed. The callees save the size and the new block,
// which the original keeps in esi and edi.
void move_block(rc::Cpu& c, uint32_t header, uint32_t block, uint32_t size, uint32_t moved) {
	const civ3::Holding esi(c, &rc::Cpu::esi, size), edi(c, &rc::Cpu::edi, moved);
	const uint32_t old_size = rd(c, block - 4) - 1;
	civ3::call_at(c, 16, civ3_memcpy, {moved, block, old_size < size ? old_size : size});
	civ3::call_at(c, 28, civ3___sbh_free_block, {header, block});
}

} // namespace

// realloc(block, size): malloc's for a null block, free's (and 0) for a
// size of 0. A block of the small-block heap is resized in place if the
// size is up to the threshold and it can be, else moved to a new block of
// the small-block heap or the process heap; another block is
// HeapReAlloc's. A failure goes to the new handler if _newmode says so.
// Later code reads nothing of the original's frame, but its callees save
// the registers it keeps its frame pointer, the block, the size and the new
// block in. It keeps the header in the size's slot.
CIV3_CDECL(realloc) {
	const uint32_t block = A(0);
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), ebx(c, &rc::Cpu::ebx, block);
	if (!block) return civ3::call_at(c, 16, civ3_malloc, {A(1)});
	uint32_t size = A(1), moved = 0;
	if (!size) {
		const civ3::Holding esi(c, &rc::Cpu::esi, size);
		civ3::call_at(c, 16, civ3_free, {block});
		return 0;
	}
	const auto call = [&](uint32_t depth, rc::HostFn fn, std::initializer_list<uint32_t> args) {
		const civ3::Holding esi(c, &rc::Cpu::esi, size), edi(c, &rc::Cpu::edi, moved);
		return civ3::call_at(c, depth, fn, args);
	};
	for (;;) {
		moved = 0;
		if (size <= max_request) {
			call(16, civ3__lock, {heap_lock});
			const uint32_t header = call(20, civ3___sbh_find_block, {block});
			wr(c, c.esp + 8, header);
			if (header) {
				// A block of the small-block heap: resized in place, or moved to
				// another one, or to the process heap.
				if (size <= rd(c, g::__sbh_threshold)) {
					if (call(16, civ3___sbh_resize_block, {header, block, size})) {
						moved = block;
					} else {
						moved = call(16, civ3___sbh_alloc_block, {size});
						if (moved) move_block(c, header, block, size, moved);
					}
				}
				if (!moved) {
					size = round_up(size);
					moved = import_at(c, 16, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), 0, size});
					if (moved) move_block(c, header, block, size, moved);
				}
				call(16, civ3__unlock, {heap_lock});
			} else {
				call(16, civ3__unlock, {heap_lock});
				size = round_up(size);
				moved = import_at(c, 16, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, size});
			}
			if (moved) return moved;
		}
		if (!rd(c, g::_newmode) || !call(16, civ3__callnewh, {size})) return 0;
	}
}

// calloc(count, size): a zeroed block of count * size bytes (the product
// modulo 2^32), from the small-block heap up to its threshold (cleared with
// memset) or the process heap, or 0. A failure goes to the new handler if
// _newmode says so. Later code reads the top byte of the last call's first
// argument; the callees save the registers the original keeps the product,
// the rounded size and the block in.
CIV3_CDECL(calloc) {
	const uint32_t product = A(0) * A(1);
	const uint32_t size = product <= max_request ? round_up(product) : product;
	const civ3::Holding ebx(c, &rc::Cpu::ebx, product), esi(c, &rc::Cpu::esi, size);
	uint32_t block = 0;
	const auto call = [&](uint32_t depth, rc::HostFn fn, std::initializer_list<uint32_t> args) {
		const civ3::Holding edi(c, &rc::Cpu::edi, block);
		return civ3::call_at(c, depth, fn, args);
	};
	for (;;) {
		block = 0;
		if (size <= max_request) {
			if (product <= rd(c, g::__sbh_threshold)) {
				call(12, civ3__lock, {heap_lock});
				block = call(16, civ3___sbh_alloc_block, {product});
				call(20, civ3__unlock, {heap_lock});
				if (block) {
					call(12, civ3_memset, {block, 0, product});
					return block;
				}
			}
			block = import_at(c, 12, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), heap_zero_memory, size});
			if (block) return block;
		}
		if (!rd(c, g::_newmode) || !call(12, civ3__callnewh, {size})) return 0;
	}
}

// _msize(block): the size of a block, as its caller asked for it: for one
// of the small-block heap its size less the header, the trailer and the
// in-use bit (so up to 15 bytes more than asked), for another HeapSize's.
CIV3_CDECL(_msize) {
	const uint32_t block = A(0);
	civ3::call_at(c, 4, civ3__lock, {heap_lock});
	if (civ3::call_at(c, 8, civ3___sbh_find_block, {block})) {
		const uint32_t size = rd(c, block - 4) - 9;
		civ3::call_at(c, 4, civ3__unlock, {heap_lock});
		return size;
	}
	civ3::call_at(c, 4, civ3__unlock, {heap_lock});
	return import_at(c, 4, civ3::imports::HeapSize, {rd(c, g::_crtheap), 0, block});
}

#else // GOG's

CIV3_RECOMPILED(__heap_select);

namespace {

namespace g = civ3::globals;

// The registration of the functions' __try frames (MSVC's _except_handler3):
// ebp, the try level (-1, outside the __try), the scope table, the handler
// and the previous registration, from the entry esp down, linked into fs:[0]
// while the function runs. Their __try blocks are on the small-block heaps'
// paths alone, which the game never takes, but later code reads bytes of the
// registration below the stack. Returns the previous registration, which
// the original leaves in eax.
constexpr uint32_t registration = 20;
uint32_t link_seh(rc::Cpu& c, uint32_t scopetable) {
	const uint32_t previous = rd(c, c.fs_base);
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, 0xFFFFFFFFu);
	civ3::leave(c, -12, scopetable);
	civ3::leave(c, -16, civ3::entries::_except_handler3);
	civ3::leave(c, -20, previous);
	wr(c, c.fs_base, c.esp - registration);
	return previous;
}

// The registration unlinked, from its place below the stack.
uint32_t unlink_seh(rc::Cpu& c, uint32_t r) {
	wr(c, c.fs_base, rd(c, c.esp - registration));
	return r;
}

// The registers the original saves below the registration and `locals`
// bytes of locals, which later code reads.
void leave_saved(rc::Cpu& c, uint32_t locals) {
	const auto at = -static_cast<int32_t>(registration + locals);
	civ3::leave(c, at - 4, c.ebx);
	civ3::leave(c, at - 8, c.esi);
	civ3::leave(c, at - 12, c.edi);
}

} // namespace

// free(block): HeapFree's, for any block but null, which does nothing (and
// leaves in eax what the frame's set-up leaves there). Later code reads the
// registers the original saves and the return address and the arguments of
// its call.
CIV3_CDECL(free) {
	constexpr uint32_t locals = 0x18;
	const uint32_t r = link_seh(c, g::free_scopetable);
	leave_saved(c, locals);
	const uint32_t block = A(0);
	if (!block) return unlink_seh(c, r);
	return unlink_seh(c, import_at(c, registration + locals + 12, civ3::imports::HeapFree,
	                               {rd(c, g::_crtheap), 0, block}, civ3::entries::free + 0xda));
}

// _heap_alloc(size): HeapAlloc's block of size bytes, at least 1, rounded
// up to 16. Later code reads the ebx and the edi the original saves and the
// return address and the arguments of its call.
CIV3_CDECL(_heap_alloc) {
	constexpr uint32_t locals = 0xc;
	link_seh(c, g::heap_alloc_scopetable);
	leave_saved(c, locals);
	return unlink_seh(c, import_at(c, registration + locals + 12, civ3::imports::HeapAlloc,
	                               {rd(c, g::_crtheap), 0, round_up(A(0))}, civ3::entries::_heap_alloc + 0xed));
}

// _heap_init(mtflag): the process heap, serialised unless mtflag, and the
// heap __heap_select chooses (__active_heap). 1, or 0 if HeapCreate fails.
CIV3_CDECL(_heap_init) {
	constexpr uint32_t self = civ3::entries::_heap_init;
	constexpr uint32_t system_heap = 1;
	const uint32_t heap = import_at(c, 0, civ3::imports::HeapCreate, {A(0) == 0 ? 1u : 0u, heap_initial, 0});
	wr(c, g::_crtheap, heap);
	if (!heap) return 0;
	const uint32_t chosen = civ3::call(c, civ3___heap_select);
	wr(c, g::__active_heap, chosen);
	// The small-block heaps' set-up, and every path of theirs, is left out:
	// __heap_select chooses the process heap on Windows 2000 and later,
	// and the HLE reports Windows XP.
	if (chosen != system_heap) rc::trap(c, self + 0x25, "__heap_select chose a small-block heap");
	return 1;
}

// realloc(block, size): malloc's for a null block, free's (and 0) for a
// size of 0, else HeapReAlloc's with the size at least 1 and rounded up to
// 16. A failure goes to the new handler if _newmode says so. Later code
// reads nothing of the original's frame, but its callees save the registers
// it keeps its frame pointer, the block, the size and 0 in.
CIV3_CDECL(realloc) {
	constexpr uint32_t depth = registration + 0x28 + 12;
	link_seh(c, g::realloc_scopetable);
	const uint32_t block = A(0);
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), ebx(c, &rc::Cpu::ebx, block), edi(c, &rc::Cpu::edi, 0);
	uint32_t r = 0;
	if (!block) {
		r = civ3::call_at(c, depth, civ3_malloc, {A(1)});
	} else if (uint32_t size = A(1); size) {
		for (;;) {
			r = 0;
			if (size <= max_request) {
				size = round_up(size);
				r = import_at(c, depth, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, size});
			}
			if (r || !rd(c, g::_newmode)) break;
			const civ3::Holding esi(c, &rc::Cpu::esi, size);
			if (!civ3::call_at(c, depth, civ3__callnewh, {size})) break;
		}
	} else {
		const civ3::Holding esi(c, &rc::Cpu::esi, size);
		civ3::call_at(c, depth, civ3_free, {block});
	}
	return unlink_seh(c, r);
}

// calloc(count, size): HeapAlloc's zeroed block of count * size bytes (the
// product modulo 2^32), at least 1 and rounded up to 16, or 0. A failure
// goes to the new handler if _newmode says so. Later code reads the top
// byte of the registration's handler; the new handler sees in ebp, esi and
// ebx the original's frame pointer, size and 0. The original keeps the
// product, then the rounded size, in the size's slot.
CIV3_CDECL(calloc) {
	constexpr uint32_t depth = registration + 0x18 + 12;
	link_seh(c, g::calloc_scopetable);
	const uint32_t size_slot = c.esp + 8;
	uint32_t size = A(0) * A(1);
	wr(c, size_slot, size);
	if (size <= max_request) {
		size = round_up(size);
		wr(c, size_slot, size);
	}
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), esi(c, &rc::Cpu::esi, size), ebx(c, &rc::Cpu::ebx, 0);
	uint32_t block = 0;
	for (;;) {
		block = 0;
		if (size <= max_request)
			block = import_at(c, depth, civ3::imports::HeapAlloc, {rd(c, g::_crtheap), heap_zero_memory, size});
		if (block || !rd(c, g::_newmode) || !civ3::call_at(c, depth, civ3__callnewh, {size})) break;
	}
	return unlink_seh(c, block);
}

// _msize(block): HeapSize's.
CIV3_CDECL(_msize) {
	link_seh(c, g::msize_scopetable);
	return unlink_seh(c, import_at(c, registration + 0x1c + 12, civ3::imports::HeapSize,
	                               {rd(c, g::_crtheap), 0, A(0)}));
}

#endif
