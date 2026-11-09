// The game object's GAME record (civ3/include/civ3/game/game.h): its block of
// fields from 0x1c to 0x36b, the arrays by continent and by the scenario's
// TECH, BLDG and PRTO records that the object holds pointers to, then the
// date's and the plague's records and two dwords. The game's DataIO slots
// (vtable 0x0066cb04, and the vtable at 0x0066cb20, which shares them) write
// and read it through serialize_game_data's calls of DataIO::serialize, and
// save_size asks its size.
//
// The read follows the save's format: before major 21 (0x15) the block ends
// with is_offline_mp (0x339) and the record version stays 0, so that neither
// the date nor the plague is read; before major 18 the block is cleared from
// the read's result on, the record's size with its header, so that the 8
// bytes after those it copied keep what the object held; and before major 17
// the arrays by PRTO record have as many elements as the scenario's base
// unit types where its BIQ is of version 3.0 or later. The loader takes any
// major from 14 (0xe) on (civ3/game/save.cpp, read_header), so each is a
// file's.
//
// Each array is copied only where its pointer is set; the size also asks
// for its count, the write does not, and the read where the original does.
// The read frees the arrays it reads and makes them anew, cleared before the
// copy over them; a failed allocation crashes it in the clears, as the
// original.

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_RECOMPILED(game_reset_building_arrays);

namespace {

using civ3::DataIO;
using civ3::Date;
using civ3::Field;
using civ3::Game;
using civ3::gaddr;
using rc::Cpu;

// The save formats whose GAME record is shorter (the module's comment).
constexpr int32_t first_major_with_version = 0x15, first_major_with_cleared_block = 0x12,
                  first_major_with_unit_types = 0x11;
// The BIQ version from which an old save's PRTO arrays are the base unit
// types', as the original compares it: major + minor / 100 in floats.
constexpr float biq_with_base_unit_types = 3.0f, biq_minor_scale = 0.01f;
// The record versions from which the date is read through its DataIO read
// (version 1 through its own), the plague's record follows and the two
// dwords after it.
constexpr int32_t version_with_date_read = 2, version_with_plague = 3, version_with_unknown_36c = 4,
                  version_with_unknown_4e8 = 5;
// The bits of the x87 status word's condition C0, which fcom sets for less.
constexpr uint16_t fpu_c0 = 0x100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t tech_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_tech_count); }
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
int32_t unit_type_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_unit_type_count); }

uint32_t allocate(Cpu& c, uint32_t size) { return civ3::direct<civ3::crt::operator_new>(c, size).addr; }

// The block's fields: the whole block, and the block of the records before
// major 21.
void set_block(Cpu& c, const Game& g) { g.io().set_block(c, g.save_nonce().addr, g.unknown_340()[10].addr, 4); }
void set_short_block(Cpu& c, const Game& g) { g.io().set_block(c, g.save_nonce().addr, g.is_offline_mp().addr, 1); }

// `n` bytes of an array to the record at `at`, and past them.
void put(Cpu& c, uint32_t bytes, uint32_t& at, uint32_t array, uint32_t n) {
	civ3::copy_forward(c, bytes + at, array, n);
	at += n;
}
void get(Cpu& c, uint32_t array, uint32_t bytes, uint32_t& at, uint32_t n) {
	civ3::copy_forward(c, array, bytes + at, n);
	at += n;
}

// The array a field points to freed, and the field cleared.
template <class P> void release(Cpu& c, P array) {
	if (!array) return;
	civ3::direct<civ3::crt::operator_delete>(c, gaddr<void>(array.get()));
	array = nullptr;
}

// The elements of the PRTO arrays in a save before major 17: the base unit
// types' where the scenario's BIQ is 3.0 or later, on the x87 as the original
// compares (a pop of the version it pushed, and C0 in the status word).
int32_t old_unit_type_count(Cpu& c) {
	const uint32_t minor = Field<uint32_t>(c.mem, civ3::globals::scenario_biq_minor);
	const int32_t major = Field<int32_t>(c.mem, civ3::globals::scenario_biq_major);
	rc::fpush(c, static_cast<double>(minor));
	rc::farith(c, 0, static_cast<double>(biq_minor_scale), '*', false);
	rc::farith(c, 0, static_cast<double>(major), '+', false);
	rc::fcom(c, FST(0), static_cast<double>(biq_with_base_unit_types));
	rc::fpop(c);
	if (c.fpu.sw & fpu_c0) return unit_type_count(c);
	return Field<int32_t>(c.mem, civ3::globals::scenario_base_unit_type_count);
}

} // namespace

namespace civ3::game {

void allocate_continents(Cpu& c, Game g, int32_t count) {
	g.continent_count() = count;
	if (count) g.per_continent().set(allocate(c, u32(count) << 2));
}

void allocate_tech_array(Cpu& c, Game g) {
	const int32_t n = tech_count(c);
	if (n) g.per_tech_1().set(allocate(c, u32(n) << 2));
}

void allocate_wonder_arrays(Cpu& c, Game g) {
	if (!building_count(c)) return;
	g.per_building_1().set(allocate(c, u32(building_count(c)) << 2));
	g.per_building_2().set(allocate(c, u32(building_count(c))));
}

// The version written is the current one. The block's write cannot fail:
// set_block has just given it 0x350 bytes from the object's 0x1c, and
// DataIO's write fails only without a block or with a size below 1, where
// the original would leave the arrays out and write the records after them
// from the record's start.
int32_t write(Cpu& c, Game g, gaddr<uint8_t> bytes) {
	g.record_version() = Game::current_record_version;
	set_block(c, g);
	uint32_t at = call_method(c, civ3_dataio_write, g.addr, {bytes.addr});
	const uint32_t techs = u32(tech_count(c)) * 4, units = u32(unit_type_count(c)) * 4;
	if (g.per_continent()) put(c, bytes.addr, at, g.per_continent().get(), u32(g.continent_count()) << 2);
	if (g.per_tech_1()) put(c, bytes.addr, at, g.per_tech_1().get(), techs);
	if (g.per_building_1()) put(c, bytes.addr, at, g.per_building_1().get(), u32(building_count(c)) * 4);
	if (g.per_building_2()) put(c, bytes.addr, at, g.per_building_2().get(), u32(building_count(c)));
	if (g.per_building_3()) put(c, bytes.addr, at, g.per_building_3().get(), u32(building_count(c)) * 4);
	if (g.per_building_4()) put(c, bytes.addr, at, g.per_building_4().get(), u32(building_count(c)) * 4);
	if (g.per_unit_type_1()) put(c, bytes.addr, at, g.per_unit_type_1().get(), units);
	if (g.per_unit_type_2()) put(c, bytes.addr, at, g.per_unit_type_2().get(), units);
	if (g.per_tech_2()) put(c, bytes.addr, at, g.per_tech_2().get(), techs);
	at += g.date().call_virtual(c, DataIO::write, {bytes.addr + at});
	at += g.plague().call_virtual(c, DataIO::write, {bytes.addr + at});
	Field<int32_t>(c.mem, bytes.addr + at) = g.unknown_36c();
	at += 4;
	Field<int32_t>(c.mem, bytes.addr + at) = g.unknown_4e8();
	return static_cast<int32_t>(at + 4);
}

// The airbases' and victory locations' counts it clears are the game
// global's, as are the wonders' arrays it clears after their allocation:
// the original's absolute addresses, where `g` is the global in the game.
// The block's read is not tested: a failure reads the arrays from the
// record's start.
int32_t read(Cpu& c, Game g, gaddr<const uint8_t> bytes) {
	const Game global = the_game(c);
	global.airbase_count() = 0;
	global.victory_location_count() = 0;
	g.record_version() = 0;
	const int32_t major = Field<int32_t>(c.mem, globals::save_major);
	uint32_t at;
	if (major < first_major_with_version) {
		set_short_block(c, g);
		at = call_method(c, civ3_dataio_read, g.addr, {bytes.addr});
		const uint32_t block = u32(g.io().size());
		if (major < first_major_with_cleared_block && at < block)
			std::memset(ptr(c, g.save_nonce().addr + at), 0, block - at);
	} else {
		set_block(c, g);
		at = call_method(c, civ3_dataio_read, g.addr, {bytes.addr});
	}

	const int32_t continents = g.continent_count();
	if (g.per_continent()) {
		direct<crt::operator_delete>(c, gaddr<void>(g.per_continent().get()));
		g.per_continent() = nullptr;
		g.continent_count() = 0;
	}
	direct<allocate_continents>(c, g, continents);
	for (int32_t i = 0; i < continents; ++i) g.per_continent()[u32(i)] = 0;
	if (g.continent_count() && g.per_continent())
		get(c, g.per_continent().get(), bytes.addr, at, u32(g.continent_count()) * 4);

	release(c, g.per_tech_1());
	direct<allocate_tech_array>(c, g);
	for (int32_t i = 0; i < tech_count(c); ++i) g.per_tech_1()[u32(i)] = 0;
	if (tech_count(c) && g.per_tech_1()) get(c, g.per_tech_1().get(), bytes.addr, at, u32(tech_count(c)) * 4);

	release(c, g.per_building_1());
	release(c, g.per_building_2());
	direct<allocate_wonder_arrays>(c, g);
	for (int32_t i = 0; i < building_count(c); ++i) {
		global.per_building_1()[u32(i)] = -1;
		global.per_building_2()[u32(i)] = 0;
	}
	if (building_count(c)) {
		if (g.per_building_1()) get(c, g.per_building_1().get(), bytes.addr, at, u32(building_count(c)) * 4);
		if (g.per_building_2()) get(c, g.per_building_2().get(), bytes.addr, at, u32(building_count(c)));
	}
	call_method(c, civ3_game_reset_building_arrays, g.addr);
	if (building_count(c)) {
		if (g.per_building_3()) get(c, g.per_building_3().get(), bytes.addr, at, u32(building_count(c)) * 4);
		if (g.per_building_4()) get(c, g.per_building_4().get(), bytes.addr, at, u32(building_count(c)) * 4);
	}

	const int32_t units = major < first_major_with_unit_types ? old_unit_type_count(c) : unit_type_count(c);
	if (units) {
		if (g.per_unit_type_1()) get(c, g.per_unit_type_1().get(), bytes.addr, at, u32(units) << 2);
		if (g.per_unit_type_2()) get(c, g.per_unit_type_2().get(), bytes.addr, at, u32(units) << 2);
	}
	if (tech_count(c) && g.per_tech_2()) get(c, g.per_tech_2().get(), bytes.addr, at, u32(tech_count(c)) * 4);

	const int32_t version = g.record_version();
	if (version == 1) at += g.date().call_virtual(c, Date::read_version_1, {bytes.addr + at});
	else if (version >= version_with_date_read) at += g.date().call_virtual(c, DataIO::read, {bytes.addr + at});
	if (g.record_version() >= version_with_plague) at += g.plague().call_virtual(c, DataIO::read, {bytes.addr + at});
	const int32_t last = g.record_version();
	if (last >= version_with_unknown_36c) {
		g.unknown_36c() = Field<int32_t>(c.mem, bytes.addr + at);
		at += 4;
	}
	if (last >= version_with_unknown_4e8) {
		g.unknown_4e8() = Field<int32_t>(c.mem, bytes.addr + at);
		at += 4;
	}
	return static_cast<int32_t>(at);
}

// The date's size is its DataIO's as its last block left it, which the
// original asks directly rather than through its vtable; the arrays count
// where both their pointer and their count are set.
int32_t record_size(Cpu& c, Game g) {
	set_block(c, g);
	uint32_t n = call_method(c, civ3_dataio_record_size, g.addr);
	const uint32_t techs = u32(tech_count(c)), buildings = u32(building_count(c)), units = u32(unit_type_count(c));
	if (g.continent_count() && g.per_continent()) n += u32(g.continent_count()) * 4;
	if (techs && g.per_tech_1()) n += techs * 4;
	if (buildings) {
		if (g.per_building_1()) n += buildings * 4;
		if (g.per_building_2()) n += buildings;
		if (g.per_building_3()) n += buildings * 4;
		if (g.per_building_4()) n += buildings * 4;
	}
	if (units) {
		if (g.per_unit_type_1()) n += units * 4;
		if (g.per_unit_type_2()) n += units * 4;
	}
	if (techs && g.per_tech_2()) n += techs * 4;
	n += call_method(c, civ3_dataio_record_size, g.date().addr);
	n += g.plague().call_virtual(c, DataIO::record_size);
	return static_cast<int32_t>(n + 8);
}

} // namespace civ3::game

CIV3_ADAPTER(game_write, civ3::game::write);
CIV3_ADAPTER(game_read, civ3::game::read);
CIV3_ADAPTER(game_record_size, civ3::game::record_size);
CIV3_ADAPTER(game_allocate_continents, civ3::game::allocate_continents);
CIV3_ADAPTER(game_allocate_tech_array, civ3::game::allocate_tech_array);
CIV3_ADAPTER(game_allocate_wonder_arrays, civ3::game::allocate_wonder_arrays);
