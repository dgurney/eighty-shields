// The serialisation base class (docs/re/saves.md, "Records"; #52): the game
// calls it DataIO in its error messages. Every object that a saved game or a
// scenario's record holds derives from it: the game, the scenario, the
// dates, units and cities. Its vtable writes and reads the object's fields
// between block_begin and block_end as one record, `fourcc, size, bytes`.
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct DataIOLayout {
	uint32_t vtable;                   // 0x00
	int32_t last_error;                // 0x04, DataIO::Error
	uint32_t fourcc;                   // 0x08, the record's
	int32_t size;                      // 0x0c, the record's bytes, without fourcc and size
	uint8_t pad0[0x14 - 0x10];
	gaddr<uint8_t> block_begin;        // 0x14, the first field the record holds
	gaddr<uint8_t> block_end;          // 0x18, the last one (not past it)
};
static_assert(offsetof(DataIOLayout, last_error) == 0x04);
static_assert(offsetof(DataIOLayout, fourcc) == 0x08);
static_assert(offsetof(DataIOLayout, size) == 0x0c);
static_assert(offsetof(DataIOLayout, block_begin) == 0x14);
static_assert(offsetof(DataIOLayout, block_end) == 0x18);
static_assert(sizeof(DataIOLayout) == 0x1c);

struct DataIO : View<DataIO, DataIOLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(last_error) CIV3_FIELD(fourcc) CIV3_FIELD(size) CIV3_FIELD(block_begin)
	CIV3_FIELD(block_end)

	// What last_error says went wrong, before the "DataIO Error" message box.
	enum Error : int32_t { past_end = 2, out_of_sync = 3, system = 4 };

	// The vtable's slots. Each method returns the bytes it wrote or read, and
	// 0 if it failed.
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x00,
		serialize = 0x04, // (write, bytes): write ? write(bytes) : read(bytes)
		write = 0x08,     // (bytes)
		read = 0x0c,      // (bytes)
		record_size = 0x10,
	};

	// Writes the object's record at `bytes`, or reads it from there.
	uint32_t serialize_at(rc::Cpu& c, bool to_bytes, uint32_t bytes, uint32_t ret = rc::return_to_host) const {
		return call_virtual(c, serialize, {to_bytes ? 1u : 0u, bytes}, ret);
	}
};

} // namespace civ3
