// The unit's constructors and its UNIT record's write, read and size
// (docs/re/units.md). The record functions and the unit's own constructor
// are the same code in both releases, the base's constructor and the read
// but for scheduling and registers.
//
// They call at the original's depths with the callee-saved registers the
// original holds there, which the callees save.

#include "civ3/game/save.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_size);
CIV3_RECOMPILED(unit_escorters_reset);
CIV3_RECOMPILED(unit_set_escortee);
CIV3_RECOMPILED(unit_add_escorter);
CIV3_RECOMPILED(animation_construct);

namespace {

using civ3::Holding;
using civ3::Unit;
using civ3::UnitEscorters;
using rc::Cpu;

// MMIO_TOUPPER, which the FOURCCs are made with.
constexpr uint32_t mmio_toupper = 0x10;
// The save formats of the UNIT record's layouts: from 0x18 the record of
// today, before it shorter ones, and before 0x12 one of the first fields
// with the rest copied without a header after it (from 0x10, with a path of
// 0x80 bytes before).
constexpr int32_t first_major_with_escorters = 0x18;
constexpr int32_t first_major_with_unknown_1ed = 0x13;
constexpr int32_t first_major_as_one_record = 0x12;
constexpr int32_t first_major_with_long_path = 0x10;
// What the constructor's exception state is as each of the unit's parts is
// made: its DataIO, the escorters' DataIO, the escorters, their reset, the
// animation.
constexpr uint32_t made_io = 0, made_escorters_io = 1, made_escorters = 3, made_escorters_reset = 4,
                   made_animation = 5;

uint32_t field(const Unit& u, uint32_t offset) { return u.addr + offset; }

// A block as set_block takes it: the first field and the last, and the
// last's size.
struct Block {
	uint32_t first, last, last_size;
};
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

void set_block(Cpu& c, uint32_t depth, const Unit& u, const Block& b) {
	civ3::method_at(c, depth, civ3_dataio_set_block, u.addr,
	                {field(u, b.first), field(u, b.last), b.last_size});
}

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
	constexpr uint32_t depth = 0x28;
	const Unit u(c, c.ecx);
	const UnitEscorters e = u.escorters();
	const civ3::Registration registration(c, c.esp - 0xc, civ3::entries::unit_base_construct_unwind);
	const Holding esi(c, &Cpu::esi, u.addr);
	civ3::method_at(c, depth, civ3_dataio_construct, u.addr);
	const Holding ebx(c, &Cpu::ebx, 0);
	u.item_vtable() = civ3::globals::list_item_vtable;
	registration.state(made_io);
	registration.state(made_escorters_io);
	{
		const Holding edi(c, &Cpu::edi, e.addr);
		civ3::method_at(c, depth, civ3_dataio_construct, e.addr);
		e.first().set(0);
		// The vector's allocator, an empty class, is the top byte of a local
		// of the frame that nothing writes: what the stack holds there.
		e.allocator() = rc::rd8(c.mem, c.esp - 0x15);
		e.last().set(0);
		e.end().set(0);
		registration.state(made_escorters);
		e.io().vtable() = civ3::globals::unit_escorters_vtable;
		e.io().fourcc() =
			civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_idls, mmio_toupper});
		civ3::method_at(c, depth, civ3_unit_escorters_reset, e.addr);
		e.unknown_1c() = 1;
		const Holding ebp(c, &Cpu::ebp, 0xFFFFFFFFu);
		registration.state(made_escorters_reset);
		u.unknown_22c() = 0;
		u.unknown_240() = 0;
		u.unknown_230() = -1;
		u.unknown_23c() = 0;
		u.unknown_248() = -1;
		u.unknown_234() = 0;
		u.unknown_238() = 0;
		u.unknown_244() = 0;
		civ3::method_at(c, depth, civ3_animation_construct, u.animation().addr);
		registration.state(made_animation);
		u.io().vtable() = civ3::globals::unit_base_vtable;
		u.item_vtable() = civ3::globals::unit_base_item_vtable;
		u.io().fourcc() =
			civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {civ3::globals::str_unit, mmio_toupper});
	}
	{
		// The block of the records of the save formats 0x13 to 0x17, which
		// write and read set again.
		const Holding edi(c, &Cpu::edi, field(u, offsetof(Unit::Layout, unknown_1ed))),
			ebp(c, &Cpu::ebp, 0xFFFFFFFFu);
		set_block(c, depth, u, record_to_unknown_1ed);
	}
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

// The unit's constructor: the base's, then the unit's vtables.
CIV3_THISCALL(unit_construct, 0) {
	const Unit u(c, c.ecx);
	const Holding esi(c, &Cpu::esi, u.addr);
	civ3::method_at(c, 4, civ3_unit_base_construct, u.addr);
	u.io().vtable() = civ3::globals::unit_vtable;
	u.item_vtable() = civ3::globals::unit_item_vtable;
	return u.addr;
}

// The record's size: the UNIT record's, and the escorters', through their
// vtable.
CIV3_THISCALL(unit_record_size, 0) {
	constexpr uint32_t depth = 8;
	const Unit u(c, c.ecx);
	const Holding esi(c, &Cpu::esi, u.addr);
	set_block(c, depth, u, record);
	const uint32_t n = civ3::method_at(c, depth, civ3_dataio_record_size, u.addr);
	const Holding edi(c, &Cpu::edi, n);
	return n + civ3::virtual_at(c, depth, u.escorters().addr, civ3::DataIO::record_size);
}

// write(bytes): the UNIT record, of today's version, then the escorters'
// after it, even after a failed write. Returns the bytes written.
CIV3_THISCALL(unit_write, 1) {
	constexpr uint32_t depth = 0xc;
	const Unit u(c, c.ecx);
	const uint32_t bytes = A(0);
	const Holding esi(c, &Cpu::esi, u.addr);
	u.record_version() = Unit::current_record_version;
	set_block(c, depth, u, record);
	const Holding ebx(c, &Cpu::ebx, bytes);
	const uint32_t n = civ3::method_at(c, depth, civ3_dataio_write, u.addr, {bytes});
	const Holding edi(c, &Cpu::edi, n);
	return n + civ3::virtual_at(c, depth, u.escorters().addr, civ3::DataIO::write, {bytes + n});
}

// read(bytes): the units it was escorted by are let go and its escorters
// reset, then the record of the save's format. Today's has the escorters
// after it from the record's version 2 on, and a record of version 1
// escorts nothing. The older ones' escorter, old_escorter, is added again.
// Returns the bytes read, the oldest records' whatever their read gives.
CIV3_THISCALL(unit_read, 1) {
	constexpr uint32_t depth = 0x10;
	const Unit u(c, c.ecx);
	const UnitEscorters e = u.escorters();
	const uint32_t bytes = A(0);
	const civ3::IdList units = civ3::the_unit_list(c);
	const Holding ebx(c, &Cpu::ebx, u.addr);
	// esi counts the escorters, then holds what is read.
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
			if (const Unit escorter = civ3::find_unit(units, id)) {
				const Holding esi(c, &Cpu::esi, i);
				civ3::method_at(c, depth, civ3_unit_set_escortee, escorter.addr, {0xFFFFFFFFu});
			}
		++i;
	}
	const Holding edi(c, &Cpu::edi, e.addr);
	{
		const Holding esi(c, &Cpu::esi, i);
		civ3::method_at(c, depth, civ3_unit_escorters_reset, e.addr);
	}
	const int32_t major = civ3::save_major(c);
	if (major >= first_major_with_escorters) {
		{
			const Holding esi(c, &Cpu::esi, i);
			set_block(c, depth, u, record);
		}
		const Holding ebp(c, &Cpu::ebp, bytes);
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_read, u.addr, {bytes});
		if (u.record_version() < Unit::current_record_version) {
			u.old_escorter() = -1;
			u.escortee() = -1;
			return n;
		}
		const Holding esi(c, &Cpu::esi, n);
		return n + civ3::virtual_at(c, depth, e.addr, civ3::DataIO::read, {bytes + n});
	}
	if (major >= first_major_as_one_record) {
		{
			const Holding esi(c, &Cpu::esi, i);
			set_block(c, depth, u, major >= first_major_with_unknown_1ed ? record_to_unknown_1ed : record_to_captive_race);
		}
		const uint32_t n = civ3::method_at(c, depth, civ3_dataio_read, u.addr, {bytes});
		if (major < first_major_with_unknown_1ed) u.unknown_1ed() = 0;
		const Holding esi(c, &Cpu::esi, n);
		civ3::method_at(c, depth, civ3_unit_add_escorter, u.addr, {static_cast<uint32_t>(u.old_escorter().get())});
		return n;
	}
	// The oldest: a record of the first fields, then the rest copied as it
	// is, its size the block's.
	const Holding esi(c, &Cpu::esi, bytes);
	set_block(c, depth, u, oldest_record);
	civ3::method_at(c, depth, civ3_dataio_read, u.addr, {bytes});
	uint32_t n = civ3::method_at(c, depth, civ3_dataio_record_size, u.addr);
	const Holding ebp(c, &Cpu::ebp, n);
	// Copies the block from bytes + n, with esi and edi where the copy
	// leaves them, and adds its size to n.
	const auto copy = [&](const Block& b) {
		c.edi = field(u, b.first);
		set_block(c, depth, u, b);
		const uint32_t size = civ3::method_at(c, depth, civ3_dataio_size, u.addr);
		c.esi = bytes + n;
		civ3::copy_forward(c, c.edi, c.esi, size);
		c.esi += size;
		c.edi += size;
		c.ebp = n += civ3::method_at(c, depth, civ3_dataio_size, u.addr);
	};
	if (major >= first_major_with_long_path) {
		copy(oldest_goto_to(oldest_last(c)));
	} else {
		copy(oldest_goto_and_short_path);
		copy(oldest_path_length_to(oldest_last(c)));
	}
	civ3::method_at(c, depth, civ3_unit_add_escorter, u.addr, {static_cast<uint32_t>(u.old_escorter().get())});
	return n;
}
