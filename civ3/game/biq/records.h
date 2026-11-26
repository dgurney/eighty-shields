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
                      crt::ElementFunction construct, crt::ElementFunction destruct) {
	constexpr uint32_t size = elem_size<V>;
	// The array's pointer, which is null where no old array is freed.
	uint32_t result = 0;
	if (const gaddr<uint8_t> old = array.get().template as<uint8_t>()) {
		direct<crt::eh_vector_destructor_iterator>(c, old, size, deref(c, (old - 4).template as<uint32_t>()).get(), destruct);
		direct<crt::operator_delete>(c, old - 4);
		result = previous_result(c);
	}
	array = nullptr;
	if (count > 0) {
		const gaddr<uint8_t> block =
			direct<crt::operator_new>(c, static_cast<uint32_t>(count) * size + 4).template as<uint8_t>();
		// The original keeps the block in its argument's slot, for its unwind.
		Frame(c).arg<gaddr<void>>(0) = block;
		// operator new's result, the null block where it fails.
		result = previous_result(c);
		if (block) {
			deref(c, block.template as<uint32_t>()) = static_cast<uint32_t>(count);
			result = direct<crt::eh_vector_constructor_iterator>(c, block + 4, size, count, construct, destruct);
			array.set((block + 4).template as<layout_t<V>>());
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
	// The array's pointer, which is null where none is freed.
	uint32_t result = 0;
	if (array) {
		direct<crt::operator_delete>(c, array.get());
		result = previous_result(c);
	}
	array = nullptr;
	if (count > 0) {
		const gaddr<layout_t<V>> block = direct<crt::operator_new>(c, static_cast<uint32_t>(count) * elem_size<V>)
		                                     .template as<layout_t<V>>();
		// The original keeps the block in its argument's slot, for its unwind.
		Frame(c).arg<gaddr<void>>(0) = block;
		if (block)
			for (int32_t k = 0; k < count; ++k) direct<init>(c, V(c, block.plus(k)));
		array.set(block);
		// What the last call left in eax: the last init's result, or
		// operator new's null block.
		result = previous_result(c);
	}
	count_field = count;
	return result;
}

} // namespace civ3::biq
