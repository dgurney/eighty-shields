// What the code of the scenario's records shares (docs/re/bic.md): the
// readers' text copies and clamps, and the resizes of the sections' arrays.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/reader.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(clamp_int);

namespace civ3::biq {

// What the constructors' clamps give: clamp_int(value, lo, hi).
inline int32_t clamped(rc::Cpu& c, int32_t value, int32_t lo, int32_t hi) {
	return static_cast<int32_t>(
		call(c, civ3_clamp_int, {static_cast<uint32_t>(value), static_cast<uint32_t>(lo), static_cast<uint32_t>(hi)}));
}

// The resize of a section's array of records with a destructor (PRTO's,
// TERR's, RACE's and the map's sections' and LEAD's), the scenario's method
// with `this` the scenario: the records destroyed and the array freed, then
// `count` records made in an array with the count before it (none for 0 or
// less, or if the allocation fails), by the C runtime's array iterators with
// the records' constructor and destructor. The pointer at `array` and the
// count at `count_at` are the scenario's fields. Returns what the original
// leaves in eax.
inline uint32_t resize_array(rc::Cpu& c, uint32_t array, uint32_t count_at, int32_t count, uint32_t size,
                             uint32_t construct, uint32_t destruct) {
	uint32_t result = rc::rd32(c.mem, array);
	if (const uint32_t old = rc::rd32(c.mem, array)) {
		direct<crt::eh_vector_destructor_iterator>(c, old, size, rc::rd32(c.mem, old - 4), destruct);
		direct<crt::operator_delete>(c, old - 4);
		result = c.eax;
	}
	rc::wr32(c.mem, array, 0);
	if (count > 0) {
		const uint32_t block = direct<crt::operator_new>(c, static_cast<uint32_t>(count) * size + 4).addr;
		// The original keeps the block in its argument's slot, for its unwind.
		rc::wr32(c.mem, c.esp + 4, block);
		result = block;
		if (block) {
			rc::wr32(c.mem, block, static_cast<uint32_t>(count));
			result = direct<crt::eh_vector_constructor_iterator>(c, block + 4, size, static_cast<uint32_t>(count),
			                                                     construct, destruct);
			rc::wr32(c.mem, array, block + 4);
		}
	}
	rc::wr32(c.mem, count_at, static_cast<uint32_t>(count));
	return result;
}

// The resize of a section's array of records without a destructor (BLDG's,
// TECH's and CTZN's), as resize_array's: the array freed, then `count`
// records, each set up by `init` (thiscall) in a loop of the original's, in
// an array without its count (none for 0 or less, or if the allocation
// fails). Returns the last init's result, or what the original's path leaves
// in eax.
inline uint32_t resize_records(rc::Cpu& c, uint32_t array, uint32_t count_at, int32_t count, uint32_t size,
                               rc::HostFn init) {
	uint32_t result = rc::rd32(c.mem, array);
	if (result) {
		direct<crt::operator_delete>(c, result);
		result = c.eax;
	}
	rc::wr32(c.mem, array, 0);
	if (count > 0) {
		const uint32_t block = direct<crt::operator_new>(c, static_cast<uint32_t>(count) * size).addr;
		// The original keeps the block in its argument's slot, for its unwind.
		rc::wr32(c.mem, c.esp + 4, block);
		result = block;
		if (block)
			for (int32_t k = 0; k < count; ++k) result = call_method(c, init, block + static_cast<uint32_t>(k) * size);
		rc::wr32(c.mem, array, block);
	}
	rc::wr32(c.mem, count_at, static_cast<uint32_t>(count));
	return result;
}

} // namespace civ3::biq
