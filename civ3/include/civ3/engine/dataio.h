// The serialisation base class (docs/re/saves.md, "Records"): the game calls
// it DataIO in its error messages. Every object that a saved game or a
// scenario's record holds derives from it: the game, the scenario, the
// dates, units and cities. It works on one block of the object's fields at a
// time, which set_block picks: its vtable writes the block as one record,
// `fourcc, size, bytes`, and reads it back.
#pragma once

#include "civ3/view.h"

CIV3_HAND_WRITTEN(dataio_set_block);

namespace civ3 {

struct DataIOLayout {
	uint32_t vtable;                   // 0x00
	int32_t last_error;                // 0x04, DataIO::Error; the constructor leaves it
	uint32_t fourcc;                   // 0x08, the record's
	int32_t size;                      // 0x0c, the block's bytes, without fourcc and size
	int32_t reserved;                  // 0x10, zeroed by the constructor; no function of the base uses it
	gaddr<uint8_t> block_begin;        // 0x14, the block's first field
	gaddr<uint8_t> block_end;          // 0x18, its last field (not past it)
};
static_assert(offsetof(DataIOLayout, last_error) == 0x04);
static_assert(offsetof(DataIOLayout, fourcc) == 0x08);
static_assert(offsetof(DataIOLayout, size) == 0x0c);
static_assert(offsetof(DataIOLayout, reserved) == 0x10);
static_assert(offsetof(DataIOLayout, block_begin) == 0x14);
static_assert(offsetof(DataIOLayout, block_end) == 0x18);
static_assert(sizeof(DataIOLayout) == 0x1c);

struct DataIO : View<DataIO, DataIOLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(last_error) CIV3_FIELD(fourcc) CIV3_FIELD(size) CIV3_FIELD(reserved)
	CIV3_FIELD(block_begin) CIV3_FIELD(block_end)

	// What last_error says went wrong, as the "DataIO Error" message box
	// names it.
	enum Error : int32_t { past_end = 2, out_of_sync = 3, system = 4 };

	// The vtable's slots. The methods return the bytes they wrote or read,
	// and 0 if they failed.
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x00,
		serialize = 0x04, // (write, bytes): write ? write(bytes) : read(bytes)
		write = 0x08,     // (bytes)
		read = 0x0c,      // (bytes)
		record_size = 0x10,
	};

	// The bytes of a record's FOURCC and size, before its block's.
	static constexpr int32_t header = 8;
	// MMIO_TOUPPER, which the FOURCCs are made with.
	static constexpr uint32_t mmio_toupper = 0x10;

	// A block as set_block takes it, by its fields' offsets in the object
	// that the DataIO is part of: the first field, the last and the last's
	// size.
	struct Block {
		uint32_t first, last, last_size;
	};
	// set_block(first, last, last_size), called at `depth` of the caller's
	// frame: the block of the fields from `first` to `last`, and of
	// `object`'s fields of `b`.
	void set_block(rc::Cpu& c, uint32_t depth, uint32_t first, uint32_t last, uint32_t last_size) const {
		method_at(c, depth, civ3_dataio_set_block, addr, {first, last, last_size});
	}
	void set_block(rc::Cpu& c, uint32_t depth, uint32_t object, const Block& b) const {
		set_block(c, depth, object + b.first, object + b.last, b.last_size);
	}

	// Writes the object's record at `bytes`, or reads it from there.
	uint32_t serialize_at(rc::Cpu& c, bool to_bytes, uint32_t bytes, uint32_t ret = rc::return_to_host) const {
		return call_virtual(c, serialize, {to_bytes ? 1u : 0u, bytes}, ret);
	}
};

} // namespace civ3
