// The constructors, resets, destructors, readers and writes of the
// scenario's CITY, CLNY, SLOC and UNIT records, which the sections' resize
// functions construct in arrays, and the city's setter of its buildings.
//
// The readers (civ3/include/civ3/game/biq/reader.h) keep what is left of the
// length in their argument's slot, which the length is read into. The writes
// (writer.h) write the fields in the readers' order and sizes, the
// coordinates as one, whatever the readers would skip of an older file.

#include "civ3/game/biq/map_objects.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/clamp.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/writer.h"
#include "civ3/guest/override.h"

namespace {

// The largest city reset's size takes.
constexpr uint32_t max_city_size = 0xff;

} // namespace

// reset(): no walls, palace, name or buildings, the owner and the
// coordinates cleared, size 1. Returns -1, what the original leaves.
uint32_t civ3::biq::City::reset() {
	civ3::biq::City* r = this;
	r->has_palace = 0;
	r->has_walls = 0;
	r->name.assign_padded("");
	r->owner_type = 2;
	r->owner = 0;
	if (int32_t* const buildings = r->buildings) civ3::crt::operator_delete(buildings);
	r->buildings = nullptr;
	r->building_count = 0;
	r->culture = 0;
	r->size = civ3::clamp_int(1, 1, static_cast<int32_t>(max_city_size));
	r->city_level = 0;
	r->x = -1;
	r->y = -1;
	r->border_level = 1;
	r->use_auto_name = 0;
	return 0xFFFFFFFFu;
}
namespace {

// The buildings' array of `n` allocated, each -1 (no check that the
// allocation worked, as in the original), as `rep stosd` of the count's
// bytes fills it.
void allocate_buildings(civ3::biq::City* r, uint32_t n) {
	int32_t* const buildings = static_cast<int32_t*>(civ3::crt::operator_new(n << 2));
	r->buildings = buildings;
	for (uint32_t k = 0; k < ((n << 2) >> 2); ++k) buildings[k] = -1;
}

} // namespace

// set_building_count(n): the buildings freed, and n of them allocated.
// Returns what the original leaves: -1 if it allocates, else 0.
uint32_t civ3::biq::City::set_building_count(const uint32_t n) {
	civ3::biq::City* r = this;
	if (int32_t* const buildings = r->buildings) civ3::crt::operator_delete(buildings);
	r->buildings = nullptr;
	r->building_count = static_cast<int32_t>(n);
	if (!n) return n;
	allocate_buildings(r, n);
	return 0xFFFFFFFFu;
}
civ3::biq::City* civ3::game::biq_city_construct(civ3::biq::City* r) {
	r->buildings = nullptr;
	r->reset();
	return r;
}
// The destructor, which the arrays' destructor iterator calls: the buildings
// freed. Returns what that leaves.
uint32_t civ3::game::biq_city_destruct(civ3::biq::City* r) {
	return r->set_building_count(0u);
}
// reset(): a civilization's (owner_type 2) without coordinates. Returns -1,
// what the original leaves.
uint32_t civ3::biq::Colony::reset() {
	civ3::biq::Colony* r = this;
	r->owner_type = 2;
	r->owner = 0;
	r->x = -1;
	r->y = -1;
	r->improvement = 0;
	return 0xFFFFFFFFu;
}
civ3::biq::Colony* civ3::game::biq_colony_construct(civ3::biq::Colony* r) {
	r->reset();
	return r;
}
// reset(): no owner and no coordinates. Returns -1, what the original leaves.
uint32_t civ3::biq::StartLocation::reset() {
	civ3::biq::StartLocation* r = this;
	r->owner_type = 0;
	r->owner = 0;
	r->x = -1;
	r->y = -1;
	return 0xFFFFFFFFu;
}
civ3::biq::StartLocation* civ3::game::biq_start_location_construct(civ3::biq::StartLocation* r) {
	r->reset();
	return r;
}
// reset(): no names, a barbarian (owner_type 1) of the default owner, regular
// (1), without coordinates. Returns the custom name's address, as strncpy
// leaves it.
char* civ3::biq::Unit::reset() {
	civ3::biq::Unit* r = this;
	r->name.assign_padded("");
	r->owner_type = 1;
	r->experience = 1;
	r->ai_strategy = -1;
	r->x = -1;
	r->y = -1;
	r->owner = civ3::biq::Unit::default_owner;
	r->unit_type = 0;
	r->custom_name.assign_padded("");
	r->use_civ_king = 0;
	return r->custom_name.ptr();
}
civ3::biq::Unit* civ3::game::biq_unit_construct(civ3::biq::Unit* r) {
	r->reset();
	return r;
}
// The readers. Return fseek's result.

int32_t civ3::biq::City::read(CrtFile* file) {
	biq::City* r = this;
	biq::RecordReader in(file);
	in.read_length();
	in.group({{&r->has_walls, 1}, {&r->has_palace, 1}});
	in.field(r->name.ptr(), 0x18);
	if (in.field(&r->owner_type, 4) && in.left() >= 4) {
		in.field(&r->building_count, 4);
		const uint32_t n = static_cast<uint32_t>(r->building_count);
		if (int32_t* const old = r->buildings) civ3::crt::operator_delete(old);
		r->buildings = nullptr;
		if (n) allocate_buildings(r, n);
	}
	if (const uint32_t n = static_cast<uint32_t>(r->building_count); n && r->buildings)
		in.field(r->buildings, n << 2);
	in.group({{&r->culture, 4}, {&r->owner, 4}, {&r->size, 4}});
	in.field(&r->x, 8);
	in.group({{&r->city_level, 4}, {&r->border_level, 4}, {&r->use_auto_name, 4}});
	return in.finish();
}

int32_t civ3::biq::Colony::read(CrtFile* file) {
	biq::Colony* r = this;
	biq::RecordReader in(file);
	in.read_length();
	in.group({{&r->owner_type, 4}, {&r->owner, 4}});
	in.field(&r->x, 8);
	if (in.left() >= 4) in.field(&r->improvement, 4);
	return in.finish();
}

int32_t civ3::biq::StartLocation::read(CrtFile* file) {
	biq::StartLocation* r = this;
	biq::RecordReader in(file);
	in.read_length();
	in.group({{&r->owner_type, 4}, {&r->owner, 4}});
	if (in.left() >= 8) in.field(&r->x, 8);
	return in.finish();
}

int32_t civ3::biq::Unit::read(CrtFile* file) {
	biq::Unit* r = this;
	biq::RecordReader in(file);
	in.read_length();
	in.field(r->name.ptr(), 0x20);
	in.group({{&r->owner_type, 4}, {&r->experience, 4}, {&r->owner, 4}, {&r->unit_type, 4},
	          {&r->ai_strategy, 4}});
	in.field(&r->x, 8);
	in.field(r->custom_name.ptr(), 0x39);
	if (in.left() >= 4) in.field(&r->use_civ_king, 4);
	return in.finish();
}

bool civ3::biq::City::has_building(int32_t building) {
	biq::City* r = this;
	for (int32_t i = 0; i < r->building_count; ++i)
		if (r->buildings[i] == building) return true;
	return false;
}

// The writes.

// The building count is read after it is written; the buildings are
// written where it is not 0 and the city has them, whatever the reader
// would allocate for it.
int32_t civ3::biq::City::write(CrtFile* file) {
	biq::City* r = this;
	biq::RecordWriter w(file);
	w.fields(r->has_walls, r->has_palace, r->name, r->owner_type, r->building_count);
	if (const uint32_t n = static_cast<uint32_t>(r->building_count); n && r->buildings)
		w.field(r->buildings, n * 4);
	w.fields(r->culture, r->owner, r->size);
	w.field(&r->x, 8);
	w.fields(r->city_level, r->border_level, r->use_auto_name);
	return w.finish();
}

int32_t civ3::biq::Colony::write(CrtFile* file) {
	biq::Colony* r = this;
	biq::RecordWriter w(file);
	w.fields(r->owner_type, r->owner);
	w.field(&r->x, 8);
	w.fields(r->improvement);
	return w.finish();
}

int32_t civ3::biq::StartLocation::write(CrtFile* file) {
	biq::StartLocation* r = this;
	biq::RecordWriter w(file);
	w.fields(r->owner_type, r->owner);
	w.field(&r->x, 8);
	return w.finish();
}

int32_t civ3::biq::Unit::write(CrtFile* file) {
	biq::Unit* r = this;
	biq::RecordWriter w(file);
	w.fields(r->name, r->owner_type, r->experience, r->owner, r->unit_type, r->ai_strategy);
	w.field(&r->x, 8);
	w.fields(r->custom_name, r->use_civ_king);
	return w.finish();
}

