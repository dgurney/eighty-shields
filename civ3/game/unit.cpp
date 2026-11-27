// The unit's constructors and its UNIT record's write, read and size.

#include "civ3/engine/saved_fields.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/id_list.h"
#include "civ3/guest/view.h"
#include "civ3/game/save.h"
#include "civ3/game/unit.h"

namespace {
namespace source_literals {

CIV3_STRING(str_idls, "idls");
CIV3_STRING(str_unit, "unit");

} // namespace source_literals
} // namespace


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

using Range = civ3::SavedRange<Unit>;
// The record of today, and the shorter ones of older saves.
constexpr Range record = CIV3_SAVED(Unit, id, leader_kind);
constexpr Range record_to_unknown_1ed = CIV3_SAVED(Unit, id, unknown_1ed);
constexpr Range record_to_captive_race = CIV3_SAVED(Unit, id, captive_race);
// The first fields of the oldest records (the name's first 0x20 bytes), and
// what is copied after them: the go-to and the path's first 0x80 bytes
// before the save format 0x10, then the path's length on, or from 0x10 the
// go-to on, either to captive_race, or in a save of minor 0, which lacks the
// fields from 0x1dd on, to unknown_1dc.
constexpr Range oldest_record = CIV3_SAVED_TO(Unit, id, name, 0x20);
constexpr Range oldest_goto_and_short_path = CIV3_SAVED_TO(Unit, goto_x, path, 0x80);
constexpr Range oldest_goto[2] = {CIV3_SAVED(Unit, goto_x, unknown_1dc), CIV3_SAVED(Unit, goto_x, captive_race)};
constexpr Range oldest_path_length[2] = {CIV3_SAVED(Unit, path_length, unknown_1dc),
                                         CIV3_SAVED(Unit, path_length, captive_race)};

void set_block(Cpu& c, const Unit& u, const Range& r) { u.io().set_block(c, u, r); }

// Which of the oldest records' ends a save has.
uint32_t oldest_end(const Cpu& c) { return civ3::save_minor(c) ? 1 : 0; }

} // namespace

// The base's constructor: the DataIO, the list item, the escorters (reset to
// ten free slots), the animation, then the vtables, the FOURCC "UNIT" and the
// fields of the base's own. The game's fields keep what the memory held.
civ3::Unit civ3::units::construct_base(rc::Cpu& c, Unit u) {
	const UnitEscorters e = u.escorters();
	civ3::direct<civ3::engine::dataio_construct>(c, u.as<civ3::DataIO>());
	u.item_vtable() = CIV3_VTABLE(list_item_vtable);
	civ3::direct<civ3::engine::dataio_construct>(c, e.as<civ3::DataIO>());
	e.first().set(0);
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies the top byte of a local of its frame that
	// nothing writes).
	e.allocator() = 0;

	e.last().set(0);
	e.end().set(0);
	e.io().vtable() = CIV3_VTABLE(unit_escorters_vtable);
	e.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_idls.get()), true);
	direct<escorters_reset>(c, e);
	e.unknown_1c() = 1;
	u.unknown_22c() = 0;
	u.unknown_240() = 0;
	u.attack_direction() = -1;
	u.unknown_23c() = 0;
	u.opponent() = -1;
	u.attack_target_x() = 0;
	u.attack_target_y() = 0;
	u.unknown_244() = 0;
	civ3::direct<civ3::engine::animation_construct>(c, u.animation());
	u.io().vtable() = CIV3_VTABLE(unit_base_vtable);
	u.item_vtable() = CIV3_VTABLE(unit_base_item_vtable);
	u.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_unit.get()), true);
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
	u.attack_target_holder() = -1;
	u.bombard_x() = -1;
	u.bombard_y() = -1;
	u.network_ready() = 1;
	u.record_version() = Unit::current_record_version;
	u.spent() = 0;
	return u;
}

CIV3_ADAPTER(unit_base_construct, civ3::units::construct_base);

// The unit's constructor: the base's, below the esi the original saves,
// then the unit's vtables. The base writes 0 for the escorters'
// allocator, which nothing reads, where the original copies a byte of its
// frame that nothing writes.
civ3::Unit civ3::units::construct(rc::Cpu& c, Unit u) {
	direct_at<construct_base>(c, 4, u);
	u.io().vtable() = CIV3_VTABLE(unit_vtable);
	u.item_vtable() = CIV3_VTABLE(unit_item_vtable);
	return u;
}

CIV3_ADAPTER(unit_construct, civ3::units::construct);

// The record's size: the UNIT record's, and the escorters', through their
// vtable.
uint32_t civ3::units::record_size(rc::Cpu& c, Unit u) {
	set_block(c, u, record);
	const uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, u.as<civ3::DataIO>());
	return n + u.escorters().io().record_size(c);
}

CIV3_ADAPTER(unit_record_size, civ3::units::record_size);

// write(bytes): the UNIT record, of today's version, then the escorters'
// after it, even after a failed write. Returns the bytes written.
uint32_t civ3::units::write(rc::Cpu& c, Unit u, gaddr<void> output) {
	const Bytes bytes(c, output);
	u.record_version() = Unit::current_record_version;
	const uint32_t n = civ3::write_saved_record(c, u.io(), u, record, bytes);
	return n + u.escorters().io().write(c, (bytes + n).ptr());
}

CIV3_ADAPTER(unit_write, civ3::units::write);

// read(bytes): the units it was escorted by are let go and its escorters
// reset, then the record of the save's format. Today's has the escorters
// after it from the record's version 2 on, and a record of version 1
// escorts nothing. The older ones' escorter, old_escorter, is added again.
// Returns the bytes read; for the oldest records, their first record's size
// and the bytes copied after it, whatever the record's read gives.
uint32_t civ3::units::read(rc::Cpu& c, Unit u, gaddr<const void> input) {
	const UnitEscorters e = u.escorters();
	const Bytes bytes(c, input);
	const civ3::IdList units = civ3::the_unit_list(c);
	uint32_t i = 0;
	for (;;) {
		const gaddr<int32_t> first = e.first().get();
		if (!first) break;
		// The size as the original takes it, which a vector whose last is
		// below its first makes huge.
		const uint32_t size = static_cast<uint32_t>(static_cast<int32_t>(e.last().get().as<uint8_t>() - first.as<uint8_t>()) >> 2);
		if (i >= size) break;
		const int32_t id = e.first()[i];
		if (id != -1)
			if (const Unit escorter = civ3::find_unit(units, id))
				civ3::direct<civ3::units::set_escortee>(c, escorter,
					static_cast<int32_t>(0xFFFFFFFFu));
		++i;
	}
	direct<escorters_reset>(c, e);
	const int32_t major = civ3::save_major(c);
	if (major >= first_major_with_escorters) {
		const uint32_t n = civ3::read_saved_record(c, u.io(), u, record, bytes);
		if (u.record_version() < Unit::current_record_version) {
			u.old_escorter() = -1;
			u.escortee() = -1;
			return n;
		}
		return n + e.io().read(c, (bytes + n).ptr());
	}
	if (major >= first_major_as_one_record) {
		const uint32_t n = civ3::read_saved_record(c, u.io(), u, major >= first_major_with_unknown_1ed ? record_to_unknown_1ed : record_to_captive_race, bytes);
		if (major < first_major_with_unknown_1ed) u.unknown_1ed() = 0;
		civ3::direct<civ3::units::add_escorter>(c, u, u.old_escorter().get());
		return n;
	}
	// The oldest: a record of the first fields, then the rest copied as it
	// is, its size the block's.
	civ3::read_saved_record(c, u.io(), u, oldest_record, bytes);
	uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, u.as<civ3::DataIO>());
	// Copies the range from bytes + n, by the block's size, and adds that
	// size to n.
	const auto copy = [&](const Range& r) {
		set_block(c, u, r);
		civ3::copy_saved(c, u, r, (bytes + n).ptr(), civ3::direct<civ3::engine::dataio_size>(c,
			u.as<civ3::DataIO>()));
		n += civ3::direct<civ3::engine::dataio_size>(c, u.as<civ3::DataIO>());
	};
	if (major >= first_major_with_long_path) {
		copy(oldest_goto[oldest_end(c)]);
	} else {
		copy(oldest_goto_and_short_path);
		copy(oldest_path_length[oldest_end(c)]);
	}
	civ3::direct<civ3::units::add_escorter>(c, u, u.old_escorter().get());
	return n;
}

CIV3_ADAPTER(unit_read, civ3::units::read);

namespace civ3::tile_units {

// The walks of a tile's units call it for the tile's `unit` and go on
// through `next` with copies of it inlined, until a unit of -1: no_unit's.
int32_t get(rc::Cpu& c, TileUnits list, int32_t slot, gaddr<int32_t> next) {
	if (list.slots().get() && slot >= 0 && slot <= list.last()) {
		const TileUnitSlot s = list.slots()[static_cast<uint32_t>(slot)];
		if (next) deref(c, next) = s.next();
		return s.unit();
	}
	if (next) deref(c, next) = -1;
	return list.no_unit();
}

void enter(rc::Cpu& c, Unit u, Tile t) {
	const auto u32 = [](int32_t v) { return static_cast<uint32_t>(v); };
	const TileUnits list = the_tile_units(c);
	const int32_t id = u.id();
	const auto first = static_cast<int32_t>(t.get_unit(c));
	if (!list.slots().get()) {
		t.unit() = -1;
		return;
	}
	if (list.last() == static_cast<int32_t>(u32(list.capacity()) - 1) && list.free_count() == 0) {
		const int32_t old = list.capacity();
		list.capacity() = old * 2;
		const auto slots = direct<crt::operator_new>(c, u32(list.capacity()) * sizeof(TileUnitSlotLayout)).as<TileUnitSlot>();
		Bytes(c, slots).copy(Bytes(c, list.slots().get()), u32(old) * sizeof(TileUnitSlotLayout));
		direct<crt::operator_delete>(c, list.slots().get());
		list.slots() = slots;
		for (int32_t i = old; i < list.capacity(); ++i) {
			list.slots()[u32(i)].next() = -1;
			// Unused tail slots past last() are never read by the game, but
			// value_hash walks all capacity() slots.
			list.slots()[u32(i)].unit() = 0;
		}
	}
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
