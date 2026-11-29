// MSVC 6 qsort: preserves equal-element ordering (used by map_sort_continents).

#include "civ3/crt/runtime.h"
#include "civ3/raw.h"

#include <algorithm>
#include "civ3/guest/override.h"

namespace {

using civ3::gaddr;
using civ3::crt::SortCompare;

constexpr uint32_t cutoff = 8;

int32_t compare(gaddr<uint8_t> array, SortCompare comp, uint32_t a, uint32_t b) {
	return comp(array + static_cast<int32_t>(a), array + static_cast<int32_t>(b));
}

void swap(gaddr<uint8_t> array, uint32_t a, uint32_t b, uint32_t width) {
	uint8_t* const p = civ3::raw_bytes(array);
	if (a != b) std::swap_ranges(p + a, p + a + width, p + b);
}

void shortsort(gaddr<uint8_t> array, uint32_t lo, uint32_t hi, uint32_t width, SortCompare comp) {
	for (; hi > lo; hi -= width) {
		uint32_t largest = lo;
		for (uint32_t p = lo + width; p <= hi; p += width)
			if (compare(array, comp, p, largest) > 0) largest = p;
		swap(array, largest, hi, width);
	}
}

} // namespace

void civ3::crt::qsort(gaddr<void> base, uint32_t num, uint32_t width, SortCompare comp) {
	const gaddr<uint8_t> array = base.as<uint8_t>();
	if (num < 2 || !width) return;
	uint32_t lows[30], highs[30];
	int32_t top = 0;
	uint32_t lo = 0, hi = (num - 1) * width;
	for (;;) {
		const uint32_t size = (hi - lo) / width + 1;
		bool done = true;
		if (size <= cutoff) {
			shortsort(array, lo, hi, width, comp);
		} else {
			swap(array, lo + (size >> 1) * width, lo, width);
			uint32_t loguy = lo, higuy = hi + width;
			for (;;) {
				for (;;) {
					loguy += width;
					if (loguy > hi) break;
					const int32_t order = compare(array, comp, loguy, lo);
					if (order > 0) break;
				}
				for (;;) {
					higuy -= width;
					if (higuy <= lo) break;
					if (compare(array, comp, higuy, lo) < 0) break;
				}
				if (higuy < loguy) break;
				swap(array, loguy, higuy, width);
			}
			swap(array, lo, higuy, width);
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

