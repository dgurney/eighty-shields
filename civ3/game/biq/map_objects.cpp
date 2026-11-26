// The constructors, resets, destructors, readers and writes of the
// scenario's CITY, CLNY, SLOC and UNIT records, which the sections' resize
// functions construct in arrays, and the city's setter of its buildings.
//
// The readers (civ3/include/civ3/game/biq/reader.h) keep what is left of the
// length in their argument's slot, which the length is read into. The writes
// (writer.h) write the fields in the readers' order and sizes, the
// coordinates as one, whatever the readers would skip of an older file.

#include "civ3/game/biq/native/map_objects.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/clamp.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"


namespace {

// The largest city reset's size takes.
constexpr uint32_t max_city_size = 0xff;

} // namespace

// reset(): no walls, palace, name or buildings, the owner and the
// coordinates cleared, size 1. Returns -1, what the original leaves.
uint32_t civ3::game::biq_city_reset(rc::Cpu& c, const civ3::biq::City r) {
	r.has_palace() = 0;
	r.has_walls() = 0;
	r.name() = "";
	r.owner_type() = 2;
	r.owner() = 0;
	if (const gaddr<int32_t> buildings = r.buildings().get()) civ3::direct<civ3::crt::operator_delete>(c, buildings);
	r.buildings() = nullptr;
	r.building_count() = 0;
	r.culture() = 0;
	r.size() = civ3::direct<civ3::clamp_int>(c, 1, 1, static_cast<int32_t>(max_city_size));
	r.city_level() = 0;
	r.x() = -1;
	r.y() = -1;
	r.border_level() = 1;
	r.use_auto_name() = 0;
	return 0xFFFFFFFFu;
}
CIV3_ADAPTER(biq_city_reset, civ3::game::biq_city_reset);

namespace {

// The buildings' array of `n` allocated, each -1 (no check that the
// allocation worked, as in the original), as `rep stosd` of the count's
// bytes fills it.
void allocate_buildings(rc::Cpu& c, const civ3::biq::City& r, uint32_t n) {
	const civ3::gaddr<void> buildings = civ3::direct<civ3::crt::operator_new>(c, n << 2);
	r.buildings().set(buildings.as<int32_t>());
	for (uint32_t k = 0; k < ((n << 2) >> 2); ++k) civ3::Bytes(c, buildings).at<int32_t>(4 * k) = -1;
}

} // namespace

// set_building_count(n): the buildings freed, and n of them allocated.
// Returns what the original leaves: -1 if it allocates, else 0.
uint32_t civ3::game::biq_city_set_building_count(rc::Cpu& c, const civ3::biq::City r, const uint32_t n) {
	if (const gaddr<int32_t> buildings = r.buildings().get()) civ3::direct<civ3::crt::operator_delete>(c, buildings);
	r.buildings() = nullptr;
	r.building_count() = static_cast<int32_t>(n);
	if (!n) return n;
	allocate_buildings(c, r, n);
	return 0xFFFFFFFFu;
}
CIV3_ADAPTER(biq_city_set_building_count, civ3::game::biq_city_set_building_count);

civ3::biq::City civ3::game::biq_city_construct(rc::Cpu& c, const civ3::biq::City r) {
	r.buildings() = nullptr;
	civ3::direct<civ3::game::biq_city_reset>(c, r);
	return r;
}
CIV3_ADAPTER(biq_city_construct, civ3::game::biq_city_construct);

// The destructor, which the arrays' destructor iterator calls: the buildings
// freed. Returns what that leaves.
uint32_t civ3::game::biq_city_destruct(rc::Cpu& c, civ3::biq::City r) {
	return civ3::direct<biq_city_set_building_count>(c, r, 0u);
}
CIV3_ADAPTER(biq_city_destruct, civ3::game::biq_city_destruct);

// reset(): a civilization's (owner_type 2) without coordinates. Returns -1,
// what the original leaves.
uint32_t civ3::game::biq_colony_reset(rc::Cpu&, const civ3::biq::Colony r) {
	r.owner_type() = 2;
	r.owner() = 0;
	r.x() = -1;
	r.y() = -1;
	r.improvement() = 0;
	return 0xFFFFFFFFu;
}
CIV3_ADAPTER(biq_colony_reset, civ3::game::biq_colony_reset);

civ3::biq::Colony civ3::game::biq_colony_construct(rc::Cpu& c, const civ3::biq::Colony r) {
	civ3::direct<biq_colony_reset>(c, r);
	return r;
}
CIV3_ADAPTER(biq_colony_construct, civ3::game::biq_colony_construct);

// reset(): no owner and no coordinates. Returns -1, what the original leaves.
uint32_t civ3::game::biq_start_location_reset(rc::Cpu&, const civ3::biq::StartLocation r) {
	r.owner_type() = 0;
	r.owner() = 0;
	r.x() = -1;
	r.y() = -1;
	return 0xFFFFFFFFu;
}
CIV3_ADAPTER(biq_start_location_reset, civ3::game::biq_start_location_reset);

civ3::biq::StartLocation civ3::game::biq_start_location_construct(rc::Cpu& c, const civ3::biq::StartLocation r) {
	civ3::direct<biq_start_location_reset>(c, r);
	return r;
}
CIV3_ADAPTER(biq_start_location_construct, civ3::game::biq_start_location_construct);

// reset(): no names, a barbarian (owner_type 1) of the default owner, regular
// (1), without coordinates. Returns the custom name's address, as strncpy
// leaves it.
civ3::gaddr<char> civ3::game::biq_unit_reset(rc::Cpu&, const civ3::biq::Unit r) {
	r.name() = "";
	r.owner_type() = 1;
	r.experience() = 1;
	r.ai_strategy() = -1;
	r.x() = -1;
	r.y() = -1;
	r.owner() = civ3::biq::Unit::default_owner;
	r.unit_type() = 0;
	r.custom_name() = "";
	r.use_civ_king() = 0;
	return r.custom_name().ptr();
}
CIV3_ADAPTER(biq_unit_reset, civ3::game::biq_unit_reset);

civ3::biq::Unit civ3::game::biq_unit_construct(rc::Cpu& c, const civ3::biq::Unit r) {
	civ3::direct<biq_unit_reset>(c, r);
	return r;
}
CIV3_ADAPTER(biq_unit_construct, civ3::game::biq_unit_construct);

// The readers. Return fseek's result.

int32_t civ3::biq::city::read(rc::Cpu& c, City r, gaddr<CrtFile> file) {
	RecordReader in(c, file);
	in.read_length(Frame(c).arg<uint32_t>(0).ptr());
	in.group({{r.has_walls().ptr(), 1}, {r.has_palace().ptr(), 1}});
	in.field(r.name().ptr(), 0x18);
	if (in.field(r.owner_type().ptr(), 4) && in.left() >= 4) {
		in.field(r.building_count().ptr(), 4);
		const uint32_t n = static_cast<uint32_t>(r.building_count().get());
		if (const gaddr<int32_t> old = r.buildings().get()) civ3::direct<civ3::crt::operator_delete>(c, old);
		r.buildings() = nullptr;
		if (n) allocate_buildings(c, r, n);
	}
	if (const uint32_t n = static_cast<uint32_t>(r.building_count().get()); n && r.buildings())
		in.field(r.buildings().get(), n << 2);
	in.group({{r.culture().ptr(), 4}, {r.owner().ptr(), 4}, {r.size().ptr(), 4}});
	in.field(r.x().ptr(), 8);
	in.group({{r.city_level().ptr(), 4}, {r.border_level().ptr(), 4}, {r.use_auto_name().ptr(), 4}});
	return in.finish();
}

int32_t civ3::biq::colony::read(rc::Cpu& c, Colony r, gaddr<CrtFile> file) {
	RecordReader in(c, file);
	in.read_length(Frame(c).arg<uint32_t>(0).ptr());
	in.group({{r.owner_type().ptr(), 4}, {r.owner().ptr(), 4}});
	in.field(r.x().ptr(), 8);
	if (in.left() >= 4) in.field(r.improvement().ptr(), 4);
	return in.finish();
}

int32_t civ3::biq::start_location::read(rc::Cpu& c, StartLocation r, gaddr<CrtFile> file) {
	RecordReader in(c, file);
	in.read_length(Frame(c).arg<uint32_t>(0).ptr());
	in.group({{r.owner_type().ptr(), 4}, {r.owner().ptr(), 4}});
	if (in.left() >= 8) in.field(r.x().ptr(), 8);
	return in.finish();
}

int32_t civ3::biq::unit::read(rc::Cpu& c, Unit r, gaddr<CrtFile> file) {
	RecordReader in(c, file);
	in.read_length(Frame(c).arg<uint32_t>(0).ptr());
	in.field(r.name().ptr(), 0x20);
	in.group({{r.owner_type().ptr(), 4}, {r.experience().ptr(), 4}, {r.owner().ptr(), 4}, {r.unit_type().ptr(), 4},
	          {r.ai_strategy().ptr(), 4}});
	in.field(r.x().ptr(), 8);
	in.field(r.custom_name().ptr(), 0x39);
	if (in.left() >= 4) in.field(r.use_civ_king().ptr(), 4);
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
	w.field(r.x().ptr(), 8);
	w.fields(r.city_level(), r.border_level(), r.use_auto_name());
	return w.finish();
}

int32_t civ3::biq::colony::write(rc::Cpu& c, Colony r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.owner_type(), r.owner());
	w.field(r.x().ptr(), 8);
	w.fields(r.improvement());
	return w.finish();
}

int32_t civ3::biq::start_location::write(rc::Cpu& c, StartLocation r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.owner_type(), r.owner());
	w.field(r.x().ptr(), 8);
	return w.finish();
}

int32_t civ3::biq::unit::write(rc::Cpu& c, Unit r, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(r.name(), r.owner_type(), r.experience(), r.owner(), r.unit_type(), r.ai_strategy());
	w.field(r.x().ptr(), 8);
	w.fields(r.custom_name(), r.use_civ_king());
	return w.finish();
}

CIV3_ADAPTER(biq_city_write, civ3::biq::city::write);
CIV3_ADAPTER(biq_city_has_building, civ3::biq::city::has_building);
CIV3_ADAPTER(biq_colony_write, civ3::biq::colony::write);
CIV3_ADAPTER(biq_start_location_write, civ3::biq::start_location::write);
CIV3_ADAPTER(biq_unit_write, civ3::biq::unit::write);

CIV3_ADAPTER(biq_city_read, civ3::biq::city::read);
CIV3_ADAPTER(biq_colony_read, civ3::biq::colony::read);
CIV3_ADAPTER(biq_start_location_read, civ3::biq::start_location::read);
CIV3_ADAPTER(biq_unit_read, civ3::biq::unit::read);
