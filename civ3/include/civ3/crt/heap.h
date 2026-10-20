// The C runtime's small-block heap (docs/re/crt.md, "The heap"): MSVC 6's
// sbheap.c, which Steam's release allocates every block of up to 0x3f8 bytes
// from. It reserves regions of 1 MiB with VirtualAlloc, each of 32 groups of
// 32 KiB that it commits as it needs them, and carves blocks out of a group's
// pages. A header for each region, in an array from the process heap, says
// which groups have free blocks of which sizes and which are committed; the
// region's bookkeeping, from the process heap too, keeps a free list for each
// of 64 sizes in each group.
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct SbhEntry;

// A block, free or in use, as it starts: its size in bytes (a multiple of 16,
// with the header and the trailer), plus 1 while it is in use, which its last
// dword repeats (`size_back`). A free one has its links in its free list
// after the size; the data of a block in use follows it.
struct SbhEntryLayout {
	int32_t size_front;     // 0x0
	gaddr<SbhEntry> next;   // 0x4, in its free list
	gaddr<SbhEntry> prev;   // 0x8
};
static_assert(offsetof(SbhEntryLayout, next) == 0x4);
static_assert(offsetof(SbhEntryLayout, prev) == 0x8);
static_assert(sizeof(SbhEntryLayout) == 0xc);

struct SbhEntry : View<SbhEntry, SbhEntryLayout> {
	using View::View;
	CIV3_FIELD(size_front) CIV3_FIELD(next) CIV3_FIELD(prev)

	// The size again in the free block's last dword, `size` bytes on.
	Field<int32_t> size_back(uint32_t size) const { return {mem, addr + size - 4}; }
};

// A free list's head: the first and the last free entry of one size. The
// code takes it for an entry 4 bytes before it (SbhGroup::head), whose
// links it is, so that the list is a ring through its head.
struct SbhListLayout {
	gaddr<SbhEntry> next;   // 0x0
	gaddr<SbhEntry> prev;   // 0x4
};
static_assert(sizeof(SbhListLayout) == 0x8);

struct SbhList : View<SbhList, SbhListLayout> {
	using View::View;
	CIV3_FIELD(next) CIV3_FIELD(prev)
};

// A group: the number of its blocks in use, and a free list per size
// (sizes of 16 * (i + 1) bytes, the last for 0x400 bytes and more).
struct SbhGroupLayout {
	int32_t entries;            // 0x000
	embed<SbhList> lists[64];   // 0x004
};
static_assert(offsetof(SbhGroupLayout, lists) == 0x004);
static_assert(sizeof(SbhGroupLayout) == 0x204);

struct SbhGroup : View<SbhGroup, SbhGroupLayout> {
	using View::View;
	CIV3_FIELD(entries) CIV3_FIELD(lists)

	// List i's head as the entry whose links it holds.
	SbhEntry head(uint32_t i) const { return {mem, addr + 8 * i}; }
};

// A region's bookkeeping: the group to allocate from first (-1 for none
// yet), the number of groups with a free block of each size, and for each
// group the sizes it has free blocks of, a bit each (bit 31 of `group_hi`
// for size 0, bit 0 of `group_lo` for size 63).
struct SbhRegionLayout {
	int32_t group_in_use;        // 0x0000
	uint8_t size_counts[64];     // 0x0004
	uint32_t group_hi[32];       // 0x0044
	uint32_t group_lo[32];       // 0x00c4
	embed<SbhGroup> groups[32];  // 0x0144
};
static_assert(offsetof(SbhRegionLayout, size_counts) == 0x0004);
static_assert(offsetof(SbhRegionLayout, group_hi) == 0x0044);
static_assert(offsetof(SbhRegionLayout, group_lo) == 0x00c4);
static_assert(offsetof(SbhRegionLayout, groups) == 0x0144);
static_assert(sizeof(SbhRegionLayout) == 0x41c4);

struct SbhRegion : View<SbhRegion, SbhRegionLayout> {
	using View::View;
	CIV3_FIELD(group_in_use) CIV3_FIELD(size_counts) CIV3_FIELD(group_hi) CIV3_FIELD(group_lo) CIV3_FIELD(groups)
};

// A region's header: the sizes any of its groups has free blocks of (as
// the region's bits, or-ed over the groups), its uncommitted groups (bit 31
// for group 0), its 1 MiB of address space and its bookkeeping.
struct SbhHeaderLayout {
	uint32_t entry_hi;           // 0x00
	uint32_t entry_lo;           // 0x04
	uint32_t uncommitted;        // 0x08
	gaddr<uint8_t> data;         // 0x0c
	gaddr<SbhRegion> region;     // 0x10
};
static_assert(offsetof(SbhHeaderLayout, entry_lo) == 0x04);
static_assert(offsetof(SbhHeaderLayout, uncommitted) == 0x08);
static_assert(offsetof(SbhHeaderLayout, data) == 0x0c);
static_assert(offsetof(SbhHeaderLayout, region) == 0x10);
static_assert(sizeof(SbhHeaderLayout) == 0x14);

struct SbhHeader : View<SbhHeader, SbhHeaderLayout> {
	using View::View;
	CIV3_FIELD(entry_hi) CIV3_FIELD(entry_lo) CIV3_FIELD(uncommitted) CIV3_FIELD(data) CIV3_FIELD(region)
};

namespace sbh {
// A region's address space, a group's and a page's.
inline constexpr uint32_t region_bytes = 0x100000, group_bytes = 0x8000, page_bytes = 0x1000;
inline constexpr uint32_t groups = 32, lists = 64;
// The sizes of free lists: list i holds blocks of 16 * (i + 1) bytes, the
// last those of 0x400 and more.
inline constexpr uint32_t last_list = lists - 1;
// The headers that the array grows by.
inline constexpr uint32_t headers_growth = 16;
} // namespace sbh

} // namespace civ3
