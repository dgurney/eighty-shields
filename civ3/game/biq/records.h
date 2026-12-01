// What the code of the scenario's records shares: the
// readers' text copies and clamps, and the resizes of the sections' arrays.
#pragma once

#include <functional>
#include <new>
#include <type_traits>
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/clamp.h"
#include "civ3/exe_names.h"

namespace civ3::biq {

// What the constructors' clamps give: clamp_int(value, lo, hi).

// The resize of a section's array of records with a destructor (PRTO's,
// TERR's, RACE's and the map's sections' and LEAD's), the scenario's method
// with `this` the scenario: the records destroyed and the array freed, then
// `count` records made in an array with the count before it (none for 0 or
// less, or if the allocation fails), as new[] and delete[] make and end
// them with the records' constructor and destructor. The array pointer and count
// fields belong to the scenario. Returns what the original
// leaves in eax.
template <class V, class Count>
uint32_t resize_array(V*& array, Count&& count_field, int32_t count) {
	// operator delete's eax, 0 where no old array is freed.
	uint32_t result = 0;
	if (V* const old = array) result = crt::delete_array(old).integer();
	array = nullptr;
	if (count > 0) {
		// operator new's result, the null block where it fails, else the
		// constructor iterator's count.
		V* const records = crt::new_array<V>(static_cast<uint32_t>(count));
		result = records ? static_cast<uint32_t>(count) : 0;
		array = records;
	}
	count_field = count;
	return result;
}

// The resize of a section's array of records without a destructor (BLDG's,
// TECH's, CTZN's and GOOD's), as resize_array's: the array freed, then
// `count` records, each made by its constructor in a loop of the
// original's, in an array without its count (none for 0 or less, or if the
// allocation fails).
template <class V, class Count>
void resize_records(V*& array, Count&& count_field, int32_t count) {
	static_assert(std::is_trivially_destructible_v<V>, "the records are freed without destructors");
	if (array) crt::operator_delete(array);
	array = nullptr;
	if (count > 0) {
		// The original keeps the block in its argument's slot, for its unwind.
		uint8_t* const block = static_cast<uint8_t*>(crt::operator_new(static_cast<uint32_t>(count) * sizeof(V)));
		if (block) {
			for (int32_t k = 0; k < count; ++k) new (block + k * sizeof(V)) V;
			array = std::launder(reinterpret_cast<V*>(block));
		}
	}
	count_field = count;
}

} // namespace civ3::biq
