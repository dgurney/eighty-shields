// Equal elements must follow MSVC 6's sort order: map_compare_continents
// compares only land/water and tile count, and map_sort_continents uses the
// sorted indices to renumber every tile (civ3/game/map_continents.cpp).
// std::qsort and std::sort do not specify that order. Keep the partition
// and selection order, without the original's frames or argument writes.

#include "civ3/guest/code.h"
#include "civ3/guest/override.h"

#include <algorithm>

namespace {

constexpr uint32_t cutoff = 8;

// The caller's comparison, as civ3::map::compare_continents is one.
using Compare = civ3::Code<int32_t(civ3::gaddr<const void>, civ3::gaddr<const void>)>;

int32_t compare(rc::Cpu& c, Compare comp, uint32_t a, uint32_t b) { return comp(c, a, b); }

void swap(rc::Cpu& c, uint32_t a, uint32_t b, uint32_t width) {
	if (a == b) return;
	std::swap_ranges(c.mem + a, c.mem + a + width, c.mem + b);
	RC_AUDIT_WRITE(a, width);
	RC_AUDIT_WRITE(b, width);
}

void shortsort(rc::Cpu& c, uint32_t lo, uint32_t hi, uint32_t width, Compare comp) {
	for (; hi > lo; hi -= width) {
		uint32_t largest = lo;
		for (uint32_t p = lo + width; p <= hi; p += width)
			if (compare(c, comp, p, largest) > 0) largest = p;
		swap(c, largest, hi, width);
	}
}

} // namespace

CIV3_REGISTERS(qsort) {
	const uint32_t base = A(0), num = A(1), width = A(2);
	const Compare comp(A(3));
	if (num < 2 || !width) return;
	uint32_t lows[30], highs[30];
	int32_t top = 0;
	uint32_t lo = base, hi = base + (num - 1) * width;
	for (;;) {
		const uint32_t size = (hi - lo) / width + 1;
		bool done = true;
		if (size <= cutoff) {
			shortsort(c, lo, hi, width, comp);
		} else {
			swap(c, lo + (size >> 1) * width, lo, width);
			uint32_t loguy = lo, higuy = hi + width;
			for (;;) {
				for (;;) {
					loguy += width;
					if (loguy > hi) break;
					const int32_t order = compare(c, comp, loguy, lo);
					if (order > 0) break;
				}
				for (;;) {
					higuy -= width;
					if (higuy <= lo) break;
					if (compare(c, comp, higuy, lo) < 0) break;
				}
				if (higuy < loguy) break;
				swap(c, loguy, higuy, width);
			}
			swap(c, lo, higuy, width);
			if (static_cast<int32_t>(higuy - lo - 1) >= static_cast<int32_t>(hi - loguy)) {
				if (lo + width < higuy) {
					lows[top] = lo;
					highs[top++] = higuy - width;
				}
				if (loguy < hi) {
					lo = loguy;
					done = false;
				}
			} else {
				if (loguy < hi) {
					lows[top] = loguy;
					highs[top++] = hi;
				}
				if (lo + width < higuy) {
					hi = higuy - width;
					done = false;
				}
			}
		}
		if (!done) continue;
		if (--top < 0) break;
		lo = lows[top];
		hi = highs[top];
	}
}
