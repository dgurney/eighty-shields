// What the code of the scenario's records shares (docs/re/bic.md): the
// readers' text copies and clamps, and the resizes of the sections' arrays.
#pragma once

#include "civ3/game/biq/reader.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(eh_vector_constructor_iterator);
CIV3_HAND_WRITTEN(eh_vector_destructor_iterator);

namespace civ3::biq {

// The original's strncpy(field, src, n) at `depth`, of `n` bytes, which is a
// field's size less one: the caller stores its NUL.
inline uint32_t copy_text(rc::Cpu& c, uint32_t depth, uint32_t field, uint32_t src, uint32_t n) {
	return civ3::call_at(c, depth, civ3_strncpy, {field, src, n});
}

// What the constructors' clamps give: clamp_int(value, lo, hi) called as the
// original calls it, `depth` bytes below the entry esp, which counts the
// arguments of the calls before that are still on the stack.
inline int32_t clamped(rc::Cpu& c, uint32_t depth, int32_t value, int32_t lo, int32_t hi) {
	return static_cast<int32_t>(call_at(
		c, depth, civ3_clamp_int,
		{static_cast<uint32_t>(value), static_cast<uint32_t>(lo), static_cast<uint32_t>(hi)}));
}

// The resize of a section's array of records with a destructor (PRTO's,
// TERR's, RACE's and the map's sections' and LEAD's), the scenario's method
// with `this` the scenario: the records destroyed and the array freed, then
// `count` records made in an array with the count before it (none for 0 or
// less, or if the allocation fails), by the C runtime's array iterators with
// the records' constructor and destructor. The pointer at `array` and the
// count at `count_at` are the scenario's fields; `handler` is the original's
// exception handler. Returns what the original leaves in eax.
inline uint32_t resize_array(rc::Cpu& c, uint32_t scenario, uint32_t array, uint32_t count_at, int32_t count,
                             uint32_t size, uint32_t construct, uint32_t destruct, uint32_t handler) {
	constexpr uint32_t depth = 0x18;
	const Registration registration(c, c.esp - 0xc, handler);
	const Holding ebx(c, &rc::Cpu::ebx, scenario), edi(c, &rc::Cpu::edi, 0);
	uint32_t result = rc::rd32(c.mem, array);
	if (const uint32_t old = rc::rd32(c.mem, array)) {
		const Holding esi(c, &rc::Cpu::esi, old - 4);
		call_at(c, depth, civ3_eh_vector_destructor_iterator, {old, size, rc::rd32(c.mem, old - 4), destruct});
		result = call_at(c, depth, civ3_operator_delete, {old - 4});
	}
	rc::wr32(c.mem, array, 0);
	const Holding esi(c, &rc::Cpu::esi, static_cast<uint32_t>(count));
	if (count > 0) {
		const uint32_t block = call_at(c, depth, civ3_operator_new, {static_cast<uint32_t>(count) * size + 4});
		// The original keeps the block in its argument's slot, for its unwind.
		rc::wr32(c.mem, c.esp + 4, block);
		registration.state(0);
		result = block;
		if (block) {
			rc::wr32(c.mem, block, static_cast<uint32_t>(count));
			const Holding edi_records(c, &rc::Cpu::edi, block + 4);
			result = call_at(c, depth, civ3_eh_vector_constructor_iterator,
			                 {block + 4, size, static_cast<uint32_t>(count), construct, destruct});
			rc::wr32(c.mem, array, block + 4);
		}
	}
	rc::wr32(c.mem, count_at, static_cast<uint32_t>(count));
	// What the original's unlinking of its registration leaves in ecx.
	c.ecx = rc::rd32(c.mem, c.esp - 0xc);
	return result;
}

// The resize of a section's array of records without a destructor (BLDG's,
// TECH's and CTZN's), as resize_array's: the array freed, then `count`
// records, each set up by `init` (thiscall) in a loop of the original's, in
// an array without its count (none for 0 or less, or if the allocation
// fails). Returns the last init's result, or what the original's path leaves
// in eax.
inline uint32_t resize_records(rc::Cpu& c, uint32_t scenario, uint32_t array, uint32_t count_at, int32_t count,
                               uint32_t size, rc::HostFn init, uint32_t handler) {
	const Registration registration(c, c.esp - 0xc, handler);
	const Holding ebp(c, &rc::Cpu::ebp, scenario), esi(c, &rc::Cpu::esi, 0);
	uint32_t result = rc::rd32(c.mem, array);
	if (result) result = call_at(c, 0x1c, civ3_operator_delete, {result});
	rc::wr32(c.mem, array, 0);
	const Holding edi(c, &rc::Cpu::edi, static_cast<uint32_t>(count));
	if (count > 0) {
		const uint32_t block = call_at(c, 0x20, civ3_operator_new, {static_cast<uint32_t>(count) * size});
		// The original keeps the block in its argument's slot, for its unwind.
		rc::wr32(c.mem, c.esp + 4, block);
		registration.state(0);
		result = block;
		if (block) {
			const Holding ebx(c, &rc::Cpu::ebx, block);
			for (int32_t k = 0; k < count; ++k) {
				c.esi = block + static_cast<uint32_t>(k) * size;
				c.ebp = static_cast<uint32_t>(count - k);
				result = method_at(c, 0x20, init, c.esi);
			}
		}
		rc::wr32(c.mem, array, block);
	}
	rc::wr32(c.mem, count_at, static_cast<uint32_t>(count));
	// What the original's unlinking of its registration leaves in ecx.
	c.ecx = rc::rd32(c.mem, c.esp - 0xc);
	return result;
}

} // namespace civ3::biq
