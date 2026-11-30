// What the code of the scenario's records shares: the
// readers' text copies and clamps, and the resizes of the sections' arrays.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/override.h"

namespace civ3::biq {

// What the constructors' clamps give: clamp_int(value, lo, hi).

// The resize of a section's array of records with a destructor (PRTO's,
// TERR's, RACE's and the map's sections' and LEAD's), the scenario's method
// with `this` the scenario: the records destroyed and the array freed, then
// `count` records made in an array with the count before it (none for 0 or
// less, or if the allocation fails), by the C runtime's array iterators with
// the records' constructor and destructor. The array pointer and count
// fields belong to the scenario. Returns what the original
// leaves in eax.
template <class V, class Count>
uint32_t resize_array(V*& array, Count&& count_field, int32_t count, crt::ElementFunction construct, crt::ElementFunction destruct) {
	constexpr uint32_t size = sizeof(V);
	constexpr uint32_t header = std::max(alignof(V), sizeof(uint32_t));
	// The array's pointer, which is null where no old array is freed.
	uint32_t result = 0;
	if (const gaddr<uint8_t> old = reinterpret_cast<uint8_t*>(array)) {
		crt::eh_vector_destructor_iterator(old, size, deref((old - static_cast<int32_t>(header)).template as<uint32_t>()).get(), destruct);
		result = crt::operator_delete(old - static_cast<int32_t>(header)).integer();
	}
	array = nullptr;
	if (count > 0) {
		const gaddr<uint8_t> block =
			crt::operator_new(static_cast<uint32_t>(count) * size + header).template as<uint8_t>();
		// The original keeps the block in its argument's slot, for its unwind.
		// operator new's result, the null block where it fails.
		result = 0;
		if (block) {
			deref(block.template as<uint32_t>()) = static_cast<uint32_t>(count);
			result = crt::eh_vector_constructor_iterator(block + static_cast<int32_t>(header), size, count, construct, destruct);
			array = static_cast<V*>(block + static_cast<int32_t>(header));
		}
	}
	count_field = count;
	return result;
}

// The resize of a section's array of records without a destructor (BLDG's,
// TECH's and CTZN's), as resize_array's: the array freed, then `count`
// records, each set up by `init` (thiscall) in a loop of the original's, in
// an array without its count (none for 0 or less, or if the allocation
// fails).
template <auto init, class V, class Count>
void resize_records(V*& array, Count&& count_field, int32_t count) {
	if (array) crt::operator_delete(array);
	array = nullptr;
	if (count > 0) {
		V* const block = static_cast<V*>(crt::operator_new(static_cast<uint32_t>(count) * sizeof(V)));
		// The original keeps the block in its argument's slot, for its unwind.
		if (block)
			for (int32_t k = 0; k < count; ++k) init(block + k);
		array = block;
	}
	count_field = count;
}

} // namespace civ3::biq
