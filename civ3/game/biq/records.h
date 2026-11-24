// What the code of the scenario's records shares: the
// readers' text copies and clamps, and the resizes of the sections' arrays.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/override.h"

namespace civ3::biq {

// What the constructors' clamps give: clamp_int(value, lo, hi).
inline int32_t clamped(rc::Cpu& c, int32_t value, int32_t lo, int32_t hi) {
	return direct<clamp_int>(c, value, lo, hi);
}

// The resize of a section's array of records with a destructor (PRTO's,
// TERR's, RACE's and the map's sections' and LEAD's), the scenario's method
// with `this` the scenario: the records destroyed and the array freed, then
// `count` records made in an array with the count before it (none for 0 or
// less, or if the allocation fails), by the C runtime's array iterators with
// the records' constructor and destructor. The array pointer and count
// fields belong to the scenario. Returns what the original
// leaves in eax.
template <class V>
uint32_t resize_array(rc::Cpu& c, Ptr<V> array, Field<int32_t> count_field, int32_t count,
                      uint32_t construct, uint32_t destruct) {
	constexpr uint32_t size = elem_size<V>;
	uint32_t result = array.get();
	if (const uint32_t old = array.get()) {
		direct<crt::eh_vector_destructor_iterator>(c, old, size, Bytes(c, old - 4).at<uint32_t>(0).get(), destruct);
		direct<crt::operator_delete>(c, old - 4);
		result = previous_result(c);
	}
	array = nullptr;
	if (count > 0) {
		const uint32_t block = direct<crt::operator_new>(c, static_cast<uint32_t>(count) * size + 4).addr;
		// The original keeps the block in its argument's slot, for its unwind.
		Frame(c).arg<uint32_t>(0) = block;
		result = block;
		if (block) {
			Bytes(c, block).at<uint32_t>(0) = static_cast<uint32_t>(count);
			result = direct<crt::eh_vector_constructor_iterator>(c, block + 4, size, static_cast<uint32_t>(count),
			                                                     construct, destruct);
			array.set(block + 4);
		}
	}
	count_field = count;
	return result;
}

// The resize of a section's array of records without a destructor (BLDG's,
// TECH's and CTZN's), as resize_array's: the array freed, then `count`
// records, each set up by `init` (thiscall) in a loop of the original's, in
// an array without its count (none for 0 or less, or if the allocation
// fails). Returns the last init's result, or what the original's path leaves
// in eax.
template <auto init, class V>
uint32_t resize_records(rc::Cpu& c, Ptr<V> array, Field<int32_t> count_field, int32_t count) {
	constexpr uint32_t size = elem_size<V>;
	uint32_t result = array.get();
	if (result) {
		direct<crt::operator_delete>(c, result);
		result = previous_result(c);
	}
	array = nullptr;
	if (count > 0) {
		const uint32_t block = direct<crt::operator_new>(c, static_cast<uint32_t>(count) * size).addr;
		// The original keeps the block in its argument's slot, for its unwind.
		Frame(c).arg<uint32_t>(0) = block;
		result = block;
		if (block)
			for (int32_t k = 0; k < count; ++k) result = direct<init>(c, V(c, block + static_cast<uint32_t>(k) * size));
		array.set(block);
	}
	count_field = count;
	return result;
}

} // namespace civ3::biq
