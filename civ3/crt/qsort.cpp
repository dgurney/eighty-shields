// Equal elements must follow MSVC 6's sort order: map_compare_continents
// compares only land/water and tile count, and map_sort_continents uses the
// sorted indices to renumber every tile (civ3/game/map_continents.cpp).
// std::qsort and std::sort do not specify that order. Keep the partition
// and selection order, without the original's frames or argument writes.

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Bytes;
using civ3::crt::SortCompare;

constexpr uint32_t cutoff = 8;

int32_t compare(rc::Cpu& c, const Bytes& array, SortCompare comp, uint32_t a, uint32_t b) {
	return comp(c, (array + a).ptr<const void>(), (array + b).ptr<const void>());
}

void shortsort(rc::Cpu& c, const Bytes& array, uint32_t lo, uint32_t hi, uint32_t width, SortCompare comp) {
	for (; hi > lo; hi -= width) {
		uint32_t largest = lo;
		for (uint32_t p = lo + width; p <= hi; p += width)
			if (compare(c, array, comp, p, largest) > 0) largest = p;
		(array + largest).swap(array + hi, width);
	}
}

} // namespace

void civ3::crt::qsort(rc::Cpu& c, gaddr<void> base, uint32_t num, uint32_t width, SortCompare comp) {
	const Bytes array(c, base);
	if (num < 2 || !width) return;
	uint32_t lows[30], highs[30];
	int32_t top = 0;
	uint32_t lo = 0, hi = (num - 1) * width;
	for (;;) {
		const uint32_t size = (hi - lo) / width + 1;
		bool done = true;
		if (size <= cutoff) {
			shortsort(c, array, lo, hi, width, comp);
		} else {
			(array + (lo + (size >> 1) * width)).swap(array + lo, width);
			uint32_t loguy = lo, higuy = hi + width;
			for (;;) {
				for (;;) {
					loguy += width;
					if (loguy > hi) break;
					const int32_t order = compare(c, array, comp, loguy, lo);
					if (order > 0) break;
				}
				for (;;) {
					higuy -= width;
					if (higuy <= lo) break;
					if (compare(c, array, comp, higuy, lo) < 0) break;
				}
				if (higuy < loguy) break;
				(array + loguy).swap(array + higuy, width);
			}
			(array + lo).swap(array + higuy, width);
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

CIV3_ADAPTER(qsort, civ3::crt::qsort);
