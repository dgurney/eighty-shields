// The constructors, resets, destructors, readers and writes of the
// scenario's CITY, CLNY, SLOC and UNIT records, which the sections' resize
// functions construct in arrays, and the city's setter of its buildings.
//
// The readers (civ3/include/civ3/game/biq/reader.h) keep what is left of the
// length in their argument's slot, which the length is read into. The writes
// (writer.h) write the fields in the readers' order and sizes, the
// coordinates as one, whatever the readers would skip of an older file.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(biq_city_reset);
CIV3_HAND_WRITTEN(biq_city_set_building_count);
CIV3_HAND_WRITTEN(biq_colony_reset);
CIV3_HAND_WRITTEN(biq_start_location_reset);
CIV3_HAND_WRITTEN(biq_unit_reset);

namespace {

// The largest city reset's size takes.
constexpr uint32_t max_city_size = 0xff;

} // namespace

// reset(): no walls, palace, name or buildings, the owner and the
// coordinates cleared, size 1. Returns -1, what the original leaves.
CIV3_THISCALL(biq_city_reset, 0) {
	const civ3::biq::City r(c, c.ecx);
	r.has_palace() = 0;
	r.has_walls() = 0;
	r.name() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.owner_type() = 2;
	r.owner() = 0;
	if (const uint32_t buildings = r.buildings().get()) civ3::direct<civ3::crt::operator_delete>(c, buildings);
	r.buildings() = nullptr;
	r.building_count() = 0;
	r.culture() = 0;
	r.size() = static_cast<int32_t>(civ3::call(c, civ3_clamp_int, {1, 1, max_city_size}));
	r.city_level() = 0;
	r.x() = -1;
	r.y() = -1;
	r.border_level() = 1;
	r.use_auto_name() = 0;
	return 0xFFFFFFFFu;
}

namespace {

// The buildings' array of `n` allocated, each -1 (no check that the
// allocation worked, as in the original), as `rep stosd` of the count's
// bytes fills it.
void allocate_buildings(rc::Cpu& c, const civ3::biq::City& r, uint32_t n) {
	const uint32_t buildings = civ3::direct<civ3::crt::operator_new>(c, n << 2).addr;
	r.buildings().set(buildings);
	for (uint32_t k = 0; k < ((n << 2) >> 2); ++k) rc::wr32(c.mem, buildings + 4 * k, 0xFFFFFFFFu);
}

} // namespace

// set_building_count(n): the buildings freed, and n of them allocated.
// Returns what the original leaves: -1 if it allocates, else 0.
CIV3_THISCALL(biq_city_set_building_count, 1) {
	const civ3::biq::City r(c, c.ecx);
	const uint32_t n = A(0);
	if (const uint32_t buildings = r.buildings().get()) civ3::direct<civ3::crt::operator_delete>(c, buildings);
	r.buildings() = nullptr;
	r.building_count() = static_cast<int32_t>(n);
	if (!n) return n;
	allocate_buildings(c, r, n);
	return 0xFFFFFFFFu;
}

CIV3_THISCALL(biq_city_construct, 0) {
	const civ3::biq::City r(c, c.ecx);
	r.buildings() = nullptr;
	civ3::call_method(c, civ3_biq_city_reset, r.addr);
	return r.addr;
}

// The destructor, which the arrays' destructor iterator calls: the buildings
// freed. Returns what that leaves.
CIV3_THISCALL(biq_city_destruct, 0) {
	return civ3::call_method(c, civ3_biq_city_set_building_count, c.ecx, {0});
}

// reset(): a civilization's (owner_type 2) without coordinates. Returns -1,
// what the original leaves.
CIV3_THISCALL(biq_colony_reset, 0) {
	const civ3::biq::Colony r(c, c.ecx);
	r.owner_type() = 2;
	r.owner() = 0;
	r.x() = -1;
	r.y() = -1;
	r.improvement() = 0;
	return 0xFFFFFFFFu;
}

CIV3_THISCALL(biq_colony_construct, 0) {
	const uint32_t r = c.ecx;
	civ3::call_method(c, civ3_biq_colony_reset, r);
	return r;
}

// reset(): no owner and no coordinates. Returns -1, what the original leaves.
CIV3_THISCALL(biq_start_location_reset, 0) {
	const civ3::biq::StartLocation r(c, c.ecx);
	r.owner_type() = 0;
	r.owner() = 0;
	r.x() = -1;
	r.y() = -1;
	return 0xFFFFFFFFu;
}

CIV3_THISCALL(biq_start_location_construct, 0) {
	const uint32_t r = c.ecx;
	civ3::call_method(c, civ3_biq_start_location_reset, r);
	return r;
}

// reset(): no names, a barbarian (owner_type 1) of the default owner, regular
// (1), without coordinates. Returns the custom name's address, as strncpy
// leaves it.
CIV3_THISCALL(biq_unit_reset, 0) {
	const civ3::biq::Unit r(c, c.ecx);
	r.name() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.owner_type() = 1;
	r.experience() = 1;
	r.ai_strategy() = -1;
	r.x() = -1;
	r.y() = -1;
	r.owner() = civ3::biq::Unit::default_owner;
	r.unit_type() = 0;
	r.custom_name() = civ3::ptr(c, civ3::globals::ansi_empty);
	r.use_civ_king() = 0;
	return r.custom_name().addr;
}

CIV3_THISCALL(biq_unit_construct, 0) {
	const uint32_t r = c.ecx;
	civ3::call_method(c, civ3_biq_unit_reset, r);
	return r;
}

// The readers. Return fseek's result.

CIV3_THISCALL(biq_city_read, 1) {
	const civ3::biq::City r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f);
	in.read_length(c.esp + 4);
	in.group({{r.has_walls().addr, 1}, {r.has_palace().addr, 1}});
	in.field(r.name().addr, 0x18);
	if (in.field(r.owner_type().addr, 4) && in.left() >= 4) {
		in.field(r.building_count().addr, 4);
		const uint32_t n = static_cast<uint32_t>(r.building_count().get());
		if (const uint32_t old = r.buildings().get()) civ3::direct<civ3::crt::operator_delete>(c, old);
		r.buildings() = nullptr;
		if (n) allocate_buildings(c, r, n);
	}
	if (const uint32_t n = static_cast<uint32_t>(r.building_count().get()); n && r.buildings())
		in.field(r.buildings().get(), n << 2);
	in.group({{r.culture().addr, 4}, {r.owner().addr, 4}, {r.size().addr, 4}});
	in.field(r.x().addr, 8);
	in.group({{r.city_level().addr, 4}, {r.border_level().addr, 4}, {r.use_auto_name().addr, 4}});
	return in.finish();
}

CIV3_THISCALL(biq_colony_read, 1) {
	const civ3::biq::Colony r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f);
	in.read_length(c.esp + 4);
	in.group({{r.owner_type().addr, 4}, {r.owner().addr, 4}});
	in.field(r.x().addr, 8);
	if (in.left() >= 4) in.field(r.improvement().addr, 4);
	return in.finish();
}

CIV3_THISCALL(biq_start_location_read, 1) {
	const civ3::biq::StartLocation r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f);
	in.read_length(c.esp + 4);
	in.group({{r.owner_type().addr, 4}, {r.owner().addr, 4}});
	if (in.left() >= 8) in.field(r.x().addr, 8);
	return in.finish();
}

CIV3_THISCALL(biq_unit_read, 1) {
	const civ3::biq::Unit r(c, c.ecx);
	const uint32_t f = A(0);
	civ3::biq::RecordReader in(c, f);
	in.read_length(c.esp + 4);
	in.field(r.name().addr, 0x20);
	in.group({{r.owner_type().addr, 4}, {r.experience().addr, 4}, {r.owner().addr, 4}, {r.unit_type().addr, 4},
	          {r.ai_strategy().addr, 4}});
	in.field(r.x().addr, 8);
	in.field(r.custom_name().addr, 0x39);
	if (in.left() >= 4) in.field(r.use_civ_king().addr, 4);
	return in.finish();
}

bool civ3::biq::city::has_building(rc::Cpu&, City r, int32_t building) {
	for (int32_t i = 0; i < r.building_count(); ++i)
		if (r.buildings()[static_cast<uint32_t>(i)] == building) return true;
	return false;
}

// The writes.

// The building count is read after it is written; the buildings are
// written where it is not 0 and the city has them, whatever the reader
// would allocate for it.
int32_t civ3::biq::city::write(rc::Cpu& c, City r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.has_walls(), r.has_palace(), r.name(), r.owner_type(), r.building_count());
	if (const uint32_t n = static_cast<uint32_t>(r.building_count().get()); n && r.buildings())
		w.field(r.buildings().get(), n * 4);
	w.fields(r.culture(), r.owner(), r.size());
	w.field(r.x().addr, 8);
	w.fields(r.city_level(), r.border_level(), r.use_auto_name());
	return w.finish();
}

int32_t civ3::biq::colony::write(rc::Cpu& c, Colony r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.owner_type(), r.owner());
	w.field(r.x().addr, 8);
	w.fields(r.improvement());
	return w.finish();
}

int32_t civ3::biq::start_location::write(rc::Cpu& c, StartLocation r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.owner_type(), r.owner());
	w.field(r.x().addr, 8);
	return w.finish();
}

int32_t civ3::biq::unit::write(rc::Cpu& c, Unit r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.owner_type(), r.experience(), r.owner(), r.unit_type(), r.ai_strategy());
	w.field(r.x().addr, 8);
	w.fields(r.custom_name(), r.use_civ_king());
	return w.finish();
}

CIV3_ADAPTER(biq_city_write, civ3::biq::city::write);
CIV3_ADAPTER(biq_city_has_building, civ3::biq::city::has_building);
CIV3_ADAPTER(biq_colony_write, civ3::biq::colony::write);
CIV3_ADAPTER(biq_start_location_write, civ3::biq::start_location::write);
CIV3_ADAPTER(biq_unit_write, civ3::biq::unit::write);
