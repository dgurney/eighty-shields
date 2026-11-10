// The unit's constructors and its UNIT record's write, read and size.

#include "civ3/game/save.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_size);
CIV3_RECOMPILED(unit_escorters_reset);
CIV3_RECOMPILED(unit_set_escortee);
CIV3_RECOMPILED(unit_add_escorter);
CIV3_RECOMPILED(animation_construct);
CIV3_RECOMPILED(id_list_grow);

namespace {

using civ3::DataIO;
using civ3::Unit;
using civ3::UnitEscorters;
using rc::Cpu;

// The save formats of the UNIT record's layouts: from 0x18 the record of
// today, before it shorter ones, and before 0x12 one of the first fields
// with the rest copied without a header after it (from 0x10, with a path of
// 0x80 bytes before).
constexpr int32_t first_major_with_escorters = 0x18;
constexpr int32_t first_major_with_unknown_1ed = 0x13;
constexpr int32_t first_major_as_one_record = 0x12;
constexpr int32_t first_major_with_long_path = 0x10;

uint32_t field(const Unit& u, uint32_t offset) { return u.addr + offset; }

using Block = DataIO::Block;
// The record of today, and the shorter ones of older saves.
constexpr Block record = {offsetof(Unit::Layout, id), offsetof(Unit::Layout, leader_kind), 4};
constexpr Block record_to_unknown_1ed = {offsetof(Unit::Layout, id), offsetof(Unit::Layout, unknown_1ed), 1};
constexpr Block record_to_captive_race = {offsetof(Unit::Layout, id), offsetof(Unit::Layout, captive_race), 1};
// The first fields of the oldest records (the name's first 0x20 bytes), and
// what is copied after them.
constexpr Block oldest_record = {offsetof(Unit::Layout, id), offsetof(Unit::Layout, name), 0x20};
constexpr Block oldest_goto_and_short_path = {offsetof(Unit::Layout, goto_x), offsetof(Unit::Layout, path), 0x80};
constexpr Block oldest_goto_to(uint32_t last) { return {offsetof(Unit::Layout, goto_x), last, 1}; }
constexpr Block oldest_path_length_to(uint32_t last) { return {offsetof(Unit::Layout, path_length), last, 1}; }

void set_block(Cpu& c, const Unit& u, const Block& b) { u.io().set_block(c, u.addr, b); }

// The last field of what the oldest records copy at the end: a save of
// minor 0 lacks the fields from 0x1dd on.
uint32_t oldest_last(const Cpu& c) {
	return civ3::save_minor(c) ? offsetof(Unit::Layout, captive_race) : offsetof(Unit::Layout, unknown_1dc);
}

} // namespace

// The base's constructor: the DataIO, the list item, the escorters (reset to
// ten free slots), the animation, then the vtables, the FOURCC "UNIT" and the
// fields of the base's own. The game's fields keep what the memory held.
CIV3_THISCALL(unit_base_construct, 0) {
	const Unit u(c, c.ecx);
	const UnitEscorters e = u.escorters();
	// The vector's allocator, an empty class, is the top byte of a local of
	// the frame that nothing writes: what the stack holds there on entry.
	const uint8_t allocator = rc::rd8(c.mem, c.esp - 0x15);
	civ3::call_method(c, civ3_dataio_construct, u.addr);
	u.item_vtable() = civ3::globals::list_item_vtable;
	civ3::call_method(c, civ3_dataio_construct, e.addr);
	e.first().set(0);
	e.allocator() = allocator;
	civ3::dead_stack_copied(c, e.allocator().addr, 1);
	e.last().set(0);
	e.end().set(0);
	e.io().vtable() = civ3::globals::unit_escorters_vtable;
	e.io().fourcc() =
		civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_idls, DataIO::mmio_toupper});
	civ3::call_method(c, civ3_unit_escorters_reset, e.addr);
	e.unknown_1c() = 1;
	u.unknown_22c() = 0;
	u.unknown_240() = 0;
	u.unknown_230() = -1;
	u.unknown_23c() = 0;
	u.unknown_248() = -1;
	u.unknown_234() = 0;
	u.unknown_238() = 0;
	u.unknown_244() = 0;
	civ3::call_method(c, civ3_animation_construct, u.animation().addr);
	u.io().vtable() = civ3::globals::unit_base_vtable;
	u.item_vtable() = civ3::globals::unit_base_item_vtable;
	u.io().fourcc() =
		civ3::call_import(c, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_unit, DataIO::mmio_toupper});
	// The block of the records of the save formats 0x13 to 0x17, which write
	// and read set again.
	set_block(c, u, record_to_unknown_1ed);
	u.unknown_1ed() = 0;
	u.unknown_24c() = 0;
	u.unknown_24d() = 0;
	u.unknown_24e() = 0;
	u.unknown_24f() = 0;
	u.unknown_250() = 0;
	u.group_move() = 0;
	u.captive_type() = -1;
	u.captive_race() = -1;
	u.unknown_254() = -1;
	u.bombard_x() = -1;
	u.bombard_y() = -1;
	u.unknown_258() = 1;
	u.record_version() = Unit::current_record_version;
	u.unknown_259() = 0;
	return u.addr;
}

// The unit's constructor: the base's, then the unit's vtables. The base is
// called where the original calls it, below the esi it saves: the base
// copies a byte of its frame that nothing writes into the escorters'
// allocator, which only don't-care reads read, but the tester compares.
CIV3_THISCALL(unit_construct, 0) {
	const Unit u(c, c.ecx);
	civ3::method_at(c, 4, civ3_unit_base_construct, u.addr);
	u.io().vtable() = civ3::globals::unit_vtable;
	u.item_vtable() = civ3::globals::unit_item_vtable;
	return u.addr;
}

// The record's size: the UNIT record's, and the escorters', through their
// vtable.
CIV3_THISCALL(unit_record_size, 0) {
	const Unit u(c, c.ecx);
	set_block(c, u, record);
	const uint32_t n = civ3::call_method(c, civ3_dataio_record_size, u.addr);
	return n + civ3::call_virtual(c, u.escorters().addr, DataIO::record_size);
}

// write(bytes): the UNIT record, of today's version, then the escorters'
// after it, even after a failed write. Returns the bytes written.
CIV3_THISCALL(unit_write, 1) {
	const Unit u(c, c.ecx);
	const uint32_t bytes = A(0);
	u.record_version() = Unit::current_record_version;
	set_block(c, u, record);
	const uint32_t n = civ3::call_method(c, civ3_dataio_write, u.addr, {bytes});
	return n + civ3::call_virtual(c, u.escorters().addr, DataIO::write, {bytes + n});
}

// read(bytes): the units it was escorted by are let go and its escorters
// reset, then the record of the save's format. Today's has the escorters
// after it from the record's version 2 on, and a record of version 1
// escorts nothing. The older ones' escorter, old_escorter, is added again.
// Returns the bytes read; for the oldest records, their first record's size
// and the bytes copied after it, whatever the record's read gives.
CIV3_THISCALL(unit_read, 1) {
	const Unit u(c, c.ecx);
	const UnitEscorters e = u.escorters();
	const uint32_t bytes = A(0);
	const civ3::IdList units = civ3::the_unit_list(c);
	uint32_t i = 0;
	for (;;) {
		const uint32_t first = e.first().get();
		if (!first) break;
		// The size as the original takes it, which a vector whose last is
		// below its first makes huge.
		const uint32_t size = static_cast<uint32_t>(static_cast<int32_t>(e.last().get() - first) >> 2);
		if (i >= size) break;
		const int32_t id = static_cast<int32_t>(rc::rd32(c.mem, first + 4 * i));
		if (id != -1)
			if (const Unit escorter = civ3::find_unit(units, id))
				civ3::call_method(c, civ3_unit_set_escortee, escorter.addr, {0xFFFFFFFFu});
		++i;
	}
	civ3::call_method(c, civ3_unit_escorters_reset, e.addr);
	const int32_t major = civ3::save_major(c);
	if (major >= first_major_with_escorters) {
		set_block(c, u, record);
		const uint32_t n = civ3::call_method(c, civ3_dataio_read, u.addr, {bytes});
		if (u.record_version() < Unit::current_record_version) {
			u.old_escorter() = -1;
			u.escortee() = -1;
			return n;
		}
		return n + civ3::call_virtual(c, e.addr, DataIO::read, {bytes + n});
	}
	if (major >= first_major_as_one_record) {
		set_block(c, u, major >= first_major_with_unknown_1ed ? record_to_unknown_1ed : record_to_captive_race);
		const uint32_t n = civ3::call_method(c, civ3_dataio_read, u.addr, {bytes});
		if (major < first_major_with_unknown_1ed) u.unknown_1ed() = 0;
		civ3::call_method(c, civ3_unit_add_escorter, u.addr, {static_cast<uint32_t>(u.old_escorter().get())});
		return n;
	}
	// The oldest: a record of the first fields, then the rest copied as it
	// is, its size the block's.
	set_block(c, u, oldest_record);
	civ3::call_method(c, civ3_dataio_read, u.addr, {bytes});
	uint32_t n = civ3::call_method(c, civ3_dataio_record_size, u.addr);
	// Copies the block from bytes + n, and adds its size to n.
	const auto copy = [&](const Block& b) {
		set_block(c, u, b);
		civ3::copy_forward(c, field(u, b.first), bytes + n, civ3::call_method(c, civ3_dataio_size, u.addr));
		n += civ3::call_method(c, civ3_dataio_size, u.addr);
	};
	if (major >= first_major_with_long_path) {
		copy(oldest_goto_to(oldest_last(c)));
	} else {
		copy(oldest_goto_and_short_path);
		copy(oldest_path_length_to(oldest_last(c)));
	}
	civ3::call_method(c, civ3_unit_add_escorter, u.addr, {static_cast<uint32_t>(u.old_escorter().get())});
	return n;
}

namespace civ3::tile_units {

// The walks of a tile's units call it for the tile's `unit` and go on
// through `next` with copies of it inlined, until a unit of -1: no_unit's.
int32_t get(rc::Cpu& c, TileUnits list, int32_t slot, gaddr<int32_t> next) {
	if (list.slots().get() && slot >= 0 && slot <= list.last()) {
		const TileUnitSlot s = list.slots()[static_cast<uint32_t>(slot)];
		if (next.addr) rc::wr32(c.mem, next.addr, static_cast<uint32_t>(s.next().get()));
		return s.unit();
	}
	if (next.addr) rc::wr32(c.mem, next.addr, 0xFFFFFFFFu);
	return list.no_unit();
}

void enter(rc::Cpu& c, Unit u, Tile t) {
	const auto u32 = [](int32_t v) { return static_cast<uint32_t>(v); };
	const TileUnits list = the_tile_units(c);
	const int32_t id = u.id();
	const auto first = static_cast<int32_t>(t.call_virtual(c, Tile::get_unit));
	if (!list.slots().get()) {
		t.unit() = -1;
		return;
	}
	if (list.last() == static_cast<int32_t>(u32(list.capacity()) - 1) && list.free_count() == 0)
		call_method(c, civ3_id_list_grow, list.addr);
	int32_t slot;
	if (list.free_count() > 0) {
		slot = list.free_head();
		list.free_head() = list.slots()[u32(slot)].next();
		list.free_count() -= 1;
	} else {
		slot = list.last() == -1 ? 0 : static_cast<int32_t>(u32(list.last()) + 1);
		list.last() = slot;
	}
	list.slots()[u32(slot)].next() = first;
	list.slots()[u32(slot)].unit() = id;
	t.unit() = slot;
}

} // namespace civ3::tile_units

CIV3_ADAPTER(tile_units_get, civ3::tile_units::get);
