// What the scenario's records share (docs/re/bic.md, "PRTO, TERR and
// GOOD"): their readers, and the resize of the arrays whose records have
// destructors.
#pragma once

#include "civ3/override.h"

#include <utility>

CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(fread);
CIV3_HAND_WRITTEN(fseek);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(eh_vector_constructor_iterator);
CIV3_HAND_WRITTEN(eh_vector_destructor_iterator);

namespace civ3::biq {

// A record in the file is its length and then its fields. A reader reads
// the length into the record, then each field only while what is left of
// the length holds it, taking off what fread returns; it seeks past the rest
// at the end, and leaves what is left in the record.
class RecordReader {
public:
	// A reader of `stream` that makes its calls `depth` bytes below the
	// entry esp and keeps the bytes left at `unread`.
	RecordReader(rc::Cpu& c, uint32_t depth, uint32_t stream, uint32_t unread)
		: c_(c), depth_(depth), stream_(stream), unread_(unread) {}

	uint32_t left() const { return rc::rd32(c_.mem, unread_); }
	bool fits(uint32_t n) const { return left() >= n; }

	// fread(&unread, 4, 1, stream): the record's length, which counts what
	// follows it.
	void length() const { civ3::call_at(c_, depth_, civ3_fread, {unread_, 4, 1, stream_}); }

	// fread(field, 1, n, stream) if n bytes are left; whether it was read.
	bool read(uint32_t field, uint32_t n) const {
		if (!fits(n)) return false;
		const uint32_t got = civ3::call_at(c_, depth_, civ3_fread, {field, 1, n, stream_});
		rc::wr32(c_.mem, unread_, left() - got);
		return true;
	}

	// Fields that follow one another in the file, each read only if the one
	// before it was; whether all were.
	bool run(std::initializer_list<std::pair<uint32_t, uint32_t>> fields) const {
		for (const auto& [field, n] : fields)
			if (!read(field, n)) return false;
		return true;
	}

	// fseek(stream, unread, SEEK_CUR), past what is not read; its result.
	uint32_t skip() const { return civ3::call_at(c_, depth_, civ3_fseek, {stream_, left(), seek_cur}); }

	uint32_t stream() const { return stream_; }

private:
	static constexpr uint32_t seek_cur = 1;
	rc::Cpu& c_;
	uint32_t depth_, stream_, unread_;
};

// What the constructors' clamps give: clamp_int(value, lo, hi) called as the
// original calls it, `depth` bytes below the entry esp, which counts the
// arguments of the calls before that are still on the stack.
inline int32_t clamped(rc::Cpu& c, uint32_t depth, int32_t value, int32_t lo, int32_t hi) {
	return static_cast<int32_t>(call_at(
		c, depth, civ3_clamp_int,
		{static_cast<uint32_t>(value), static_cast<uint32_t>(lo), static_cast<uint32_t>(hi)}));
}

// The resize of a section's array whose records have a destructor (PRTO's
// and TERR's), the scenario's method with `this` the scenario: the records
// destroyed and the array freed, then `count` records made in an array with
// the count before it (none for 0 or less, or if the allocation fails), by
// the C runtime's array iterators with the records' constructor and
// destructor. The pointer at `array` and the count at `count_at` are the
// scenario's fields; `handler` is the original's exception handler. Returns
// what the original leaves in eax.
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
		// The original keeps the block in its argument's slot.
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
	return result;
}

} // namespace civ3::biq
