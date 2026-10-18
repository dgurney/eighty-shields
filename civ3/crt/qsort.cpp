// The C runtime's qsort (MSVC 6) and its helpers: a quicksort with the
// middle element as pivot, a selection sort for partitions below 8
// elements, and an explicit stack of partitions instead of recursion.
//
// It is not stable: equal elements end up in an order that depends on the
// exact sequence of comparisons and swaps, which the game's comparators see
// too. So this is the original's algorithm step for step, with the same
// calls of the comparator (a guest function) in the same order.
//
// None of the three returns anything, but each leaves a value in eax that
// a caller could see, and the helpers here return it so that the functions
// leave what the originals leave.

#include "civ3/override.h"

namespace {

// Swaps `width` bytes a byte at a time, forwards, as the original does, so
// that overlapping elements come out the same. The original leaves its
// pointer to the first element in eax, past it after a swap.
uint32_t swap(rc::Cpu& c, uint32_t a, uint32_t b, uint32_t width) {
	if (a == b) return a;
	for (uint32_t k = 0; k < width; ++k) {
		const uint8_t x = rc::rd8(c.mem, b + k), y = rc::rd8(c.mem, a + k);
		rc::wr8(c.mem, a + k, x);
		rc::wr8(c.mem, b + k, y);
	}
	return a + width;
}

int32_t compare(rc::Cpu& c, uint32_t comp, uint32_t a, uint32_t b) {
	return static_cast<int32_t>(civ3::call_indirect(c, comp, {a, b}));
}

// Sorts the elements from `lo` to `hi` (the last one, not one past it) by
// moving the largest to the end, then the largest of the rest, and so on;
// of equal ones the first is the largest. Leaves what the last swap leaves,
// or `lo` if there is nothing to sort.
uint32_t shortsort(rc::Cpu& c, uint32_t lo, uint32_t hi, uint32_t width, uint32_t comp) {
	uint32_t eax = lo;
	for (; hi > lo; hi -= width) {
		uint32_t max = lo;
		for (uint32_t p = lo + width; p <= hi; p += width)
			if (compare(c, comp, p, max) > 0) max = p;
		eax = swap(c, max, hi, width);
	}
	return eax;
}

// Partitions of up to this many elements go to shortsort.
constexpr uint32_t cutoff = 8;
// The partitions waiting to be sorted. The larger part of each partition
// waits and the smaller is sorted first, so the stack holds at most log2
// of the number of elements; the original's has room for 30.
constexpr int stack_size = 30;

} // namespace

// The original keeps its stack pointers (of the lows and of the highs) in
// the argument slots of `num` and `base`, which the caller sees: once the
// stack is empty they point one entry below the stacks in its frame.
CIV3_CDECL(qsort) {
	const uint32_t num = A(1), width = A(2), comp = A(3);
	if (num < 2 || width == 0) return c.eax;
	uint32_t lo = A(0), hi = A(0) + width * (num - 1);
	uint32_t lostk[stack_size], histk[stack_size];
	int stkptr = 0;
	uint32_t eax;
	for (;;) {
		const uint32_t size = (hi - lo) / width + 1;
		if (size <= cutoff) {
			eax = shortsort(c, lo, hi, width, comp);
		} else {
			// The middle element is the pivot, swapped to the front.
			swap(c, lo + size / 2 * width, lo, width);
			uint32_t loguy = lo, higuy = hi + width;
			for (;;) {
				do loguy += width;
				while (loguy <= hi && compare(c, comp, loguy, lo) <= 0);
				do higuy -= width;
				while (higuy > lo && compare(c, comp, higuy, lo) >= 0);
				if (higuy < loguy) break;
				swap(c, loguy, higuy, width);
			}
			swap(c, lo, higuy, width);
			// The sizes of the parts as the original compares them, as
			// signed differences.
			if (static_cast<int32_t>(higuy - 1 - lo) >= static_cast<int32_t>(hi - loguy)) {
				if (lo + width < higuy) {
					lostk[stkptr] = lo;
					histk[stkptr] = higuy - width;
					++stkptr;
				}
				eax = loguy;
				if (loguy < hi) {
					lo = loguy;
					continue;
				}
			} else {
				if (loguy < hi) {
					lostk[stkptr] = loguy;
					histk[stkptr] = hi;
					++stkptr;
				}
				eax = lo + width;
				if (lo + width < higuy) {
					hi = higuy - width;
					continue;
				}
			}
		}
		if (--stkptr < 0) break;
		lo = lostk[stkptr];
		hi = histk[stkptr];
	}
	// The original's frame pointer is 4 below the esp of its entry, with the
	// stack of highs at -0x80 from it and that of the lows at -0xF8.
	const uint32_t ebp = c.esp - 4;
	rc::wr32(c.mem, c.esp + 4, ebp - 0x80 - 4);
	rc::wr32(c.mem, c.esp + 8, ebp - 0xF8 - 4);
	return eax;
}

// The original keeps its first pointer (lo + width) in the argument slot of
// `hi` when there is anything to sort, which the caller sees.
CIV3_CDECL(shortsort) {
	const uint32_t lo = A(0), hi = A(1), width = A(2);
	if (hi > lo) rc::wr32(c.mem, c.esp + 8, lo + width);
	return shortsort(c, lo, hi, width, A(3));
}

CIV3_CDECL(swap) { return swap(c, A(0), A(1), A(2)); }
