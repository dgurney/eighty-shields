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

#include "civ3/game/native/game_record.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/save.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

#include <cstring>


namespace {

using civ3::DataIO;
using civ3::Date;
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
constexpr int32_t version_with_date_read = 2, version_with_plague = 3, version_with_gold_for_capture = 4,
                  version_with_aggression = 5;
// The bits of the x87 status word's condition C0, which fcom sets for less.

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t tech_count(const Cpu& c) { return civ3::the_scenario(c).tech_count(); }
int32_t building_count(const Cpu& c) { return civ3::the_scenario(c).building_count(); }
int32_t unit_type_count(const Cpu& c) { return civ3::the_scenario(c).unit_type_count(); }

civ3::gaddr<void> allocate(Cpu& c, uint32_t size) { return civ3::direct<civ3::crt::operator_new>(c, size); }

// The block's fields: the whole block, and the block of the records before
// major 21.
void set_block(Cpu& c, const Game& g) { g.io().set_block(c, g, CIV3_SAVED(Game, save_nonce, unknown_340[10])); }
void set_short_block(Cpu& c, const Game& g) { g.io().set_block(c, g, CIV3_SAVED(Game, save_nonce, is_offline_mp)); }

// `n` bytes of an array to the record at `at`, and past them.
void put(Cpu& c, gaddr<uint8_t> bytes, uint32_t& at, gaddr<const void> array, uint32_t n) {
	civ3::Bytes(c, bytes + at).copy_forward(c, civ3::Bytes(c, array), n);
	at += n;
}
void get(Cpu& c, gaddr<void> array, gaddr<const uint8_t> bytes, uint32_t& at, uint32_t n) {
	civ3::Bytes(c, array).copy_forward(c, civ3::Bytes(c, bytes + at), n);
	at += n;
}

// The array a field points to freed, and the field cleared.
template <class P> void release(Cpu& c, P array) {
	if (!array) return;
	civ3::direct<civ3::crt::operator_delete>(c, array.get());
	array = nullptr;
}

// The elements of the PRTO arrays in a save before major 17: the base unit
// types' where the scenario's BIQ is 3.0 or later.
int32_t old_unit_type_count(Cpu& c) {
	const uint32_t minor = civ3::the_scenario(c).version().minor();
	const int32_t major = static_cast<int32_t>(civ3::the_scenario(c).version().major().get());
	const double version = static_cast<double>(minor) * static_cast<double>(biq_minor_scale) + static_cast<double>(major);
	if (version < static_cast<double>(biq_with_base_unit_types)) return unit_type_count(c);
	return civ3::the_scenario(c).base_unit_type_count();
}

} // namespace

namespace civ3::game {

void allocate_continents(Cpu& c, Game g, int32_t count) {
	g.continent_count() = count;
	if (count) g.per_continent().set(allocate(c, u32(count) << 2).as<int32_t>());
}

void allocate_tech_array(Cpu& c, Game g) {
	const int32_t n = tech_count(c);
	if (n) g.per_tech_1().set(allocate(c, u32(n) << 2).as<int32_t>());
}

void allocate_wonder_arrays(Cpu& c, Game g) {
	if (!building_count(c)) return;
	g.wonder_cities().set(allocate(c, u32(building_count(c)) << 2).as<int32_t>());
	g.wonders_built().set(allocate(c, u32(building_count(c))).as<uint8_t>());
}

// Each array freed where set, then made for its count where that is not 0,
// and cleared: the tech array to none, the wonders' to no city and not
// built, through the global game's arrays (as the read does), whatever game
// the call is on.
void reset_tech_array(Cpu& c, Game g) {
	release(c, g.per_tech_1());
	if (tech_count(c)) g.per_tech_1().set(allocate(c, u32(tech_count(c)) << 2).as<int32_t>());
	for (int32_t i = 0; i < tech_count(c); ++i) g.per_tech_1()[u32(i)] = 0;
}

void reset_wonder_arrays(Cpu& c, Game g) {
	release(c, g.wonder_cities());
	release(c, g.wonders_built());
	if (building_count(c)) {
		g.wonder_cities().set(allocate(c, u32(building_count(c)) << 2).as<int32_t>());
		g.wonders_built().set(allocate(c, u32(building_count(c))).as<uint8_t>());
	}
	const Game global = civ3::the_game(c);
	for (int32_t i = 0; i < building_count(c); ++i) {
		global.wonder_cities()[u32(i)] = -1;
		global.wonders_built()[u32(i)] = 0;
	}
}

// The arrays of the kinds of builds, allocated (two by building, two by
// unit type, one by tech) where their counts are not 0, and freed.
void allocate_kind_arrays(Cpu& c, Game g) {
	if (building_count(c)) {
		g.building_kinds().set(allocate(c, u32(building_count(c)) << 2).as<int32_t>());
		g.building_kinds_often().set(allocate(c, u32(building_count(c)) << 2).as<int32_t>());
	}
	if (unit_type_count(c)) {
		g.unit_type_kinds().set(allocate(c, u32(unit_type_count(c)) << 2).as<int32_t>());
		g.unit_type_kinds_often().set(allocate(c, u32(unit_type_count(c)) << 2).as<int32_t>());
	}
	if (tech_count(c)) g.tech_kinds().set(allocate(c, u32(tech_count(c)) << 2).as<int32_t>());
}

void free_kind_arrays(Cpu& c, Game g) {
	release(c, g.building_kinds());
	release(c, g.building_kinds_often());
	release(c, g.unit_type_kinds());
	release(c, g.unit_type_kinds_often());
	release(c, g.tech_kinds());
}

// The kinds made anew, each record's kinds and its often's or'ed into its
// cleared element, as the global game's kinds give them.
void reset_building_arrays(Cpu& c, Game g) {
	direct<free_kind_arrays>(c, g);
	direct<allocate_kind_arrays>(c, g);
	const Game global = civ3::the_game(c);
	for (int32_t i = 0; i < building_count(c); ++i) {
		g.building_kinds()[u32(i)] = 0;
		g.building_kinds_often()[u32(i)] = 0;
		const int32_t kinds = direct<building_kinds>(c, global, i, false);
		g.building_kinds()[u32(i)] |= kinds;
		const int32_t often = direct<building_kinds>(c, global, i, true);
		g.building_kinds_often()[u32(i)] |= often;
	}
	for (int32_t i = 0; i < unit_type_count(c); ++i) {
		g.unit_type_kinds()[u32(i)] = 0;
		g.unit_type_kinds_often()[u32(i)] = 0;
		const int32_t kinds = direct<unit_type_kinds>(c, global, i, false);
		g.unit_type_kinds()[u32(i)] |= kinds;
		const int32_t often = direct<unit_type_kinds>(c, global, i, true);
		g.unit_type_kinds_often()[u32(i)] |= often;
	}
	for (int32_t i = 0; i < tech_count(c); ++i) {
		g.tech_kinds()[u32(i)] = 0;
		const int32_t kinds = direct<tech_kinds>(c, global, i);
		g.tech_kinds()[u32(i)] |= kinds;
	}
}

// The version written is the current one. The block's write cannot fail:
// set_block has just given it 0x350 bytes from the object's 0x1c, and
// DataIO's write fails only without a block or with a size below 1, where
// the original would leave the arrays out and write the records after them
// from the record's start.
int32_t write(Cpu& c, Game g, gaddr<uint8_t> bytes) {
	g.record_version() = Game::current_record_version;
	set_block(c, g);
	uint32_t at = civ3::direct<civ3::engine::dataio_write>(c, g.as<civ3::DataIO>(), bytes);
	const uint32_t techs = u32(tech_count(c)) * 4, units = u32(unit_type_count(c)) * 4;
	if (g.per_continent()) put(c, bytes, at, g.per_continent().get(), u32(g.continent_count()) << 2);
	if (g.per_tech_1()) put(c, bytes, at, g.per_tech_1().get(), techs);
	if (g.wonder_cities()) put(c, bytes, at, g.wonder_cities().get(), u32(building_count(c)) * 4);
	if (g.wonders_built()) put(c, bytes, at, g.wonders_built().get(), u32(building_count(c)));
	if (g.building_kinds()) put(c, bytes, at, g.building_kinds().get(), u32(building_count(c)) * 4);
	if (g.building_kinds_often()) put(c, bytes, at, g.building_kinds_often().get(), u32(building_count(c)) * 4);
	if (g.unit_type_kinds()) put(c, bytes, at, g.unit_type_kinds().get(), units);
	if (g.unit_type_kinds_often()) put(c, bytes, at, g.unit_type_kinds_often().get(), units);
	if (g.tech_kinds()) put(c, bytes, at, g.tech_kinds().get(), techs);
	at += g.date().as<::civ3::DataIO>().write(c, bytes + at);
	at += g.plague().as<::civ3::DataIO>().write(c, bytes + at);
	civ3::Bytes(c, bytes).at<int32_t>(at) = g.gold_for_capture();
	at += 4;
	civ3::Bytes(c, bytes).at<int32_t>(at) = g.aggression();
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
	const int32_t major = civ3::save_major(c).get();
	uint32_t at;
	if (major < first_major_with_version) {
		set_short_block(c, g);
		at = civ3::direct<civ3::engine::dataio_read>(c, g.as<civ3::DataIO>(), bytes.as<void>());
		const uint32_t block = u32(g.io().size());
		if (major < first_major_with_cleared_block && at < block)
			(civ3::bytes_of(g.save_nonce()) + at).fill(0, block - at);
	} else {
		set_block(c, g);
		at = civ3::direct<civ3::engine::dataio_read>(c, g.as<civ3::DataIO>(), bytes.as<void>());
	}

	const int32_t continents = g.continent_count();
	if (g.per_continent()) {
		direct<crt::operator_delete>(c, g.per_continent().get());
		g.per_continent() = nullptr;
		g.continent_count() = 0;
	}
	direct<allocate_continents>(c, g, continents);
	for (int32_t i = 0; i < continents; ++i) g.per_continent()[u32(i)] = 0;
	if (g.continent_count() && g.per_continent())
		get(c, g.per_continent().get(), bytes, at, u32(g.continent_count()) * 4);

	release(c, g.per_tech_1());
	direct<allocate_tech_array>(c, g);
	for (int32_t i = 0; i < tech_count(c); ++i) g.per_tech_1()[u32(i)] = 0;
	if (tech_count(c) && g.per_tech_1()) get(c, g.per_tech_1().get(), bytes, at, u32(tech_count(c)) * 4);

	release(c, g.wonder_cities());
	release(c, g.wonders_built());
	direct<allocate_wonder_arrays>(c, g);
	for (int32_t i = 0; i < building_count(c); ++i) {
		global.wonder_cities()[u32(i)] = -1;
		global.wonders_built()[u32(i)] = 0;
	}
	if (building_count(c)) {
		if (g.wonder_cities()) get(c, g.wonder_cities().get(), bytes, at, u32(building_count(c)) * 4);
		if (g.wonders_built()) get(c, g.wonders_built().get(), bytes, at, u32(building_count(c)));
	}
	direct<reset_building_arrays>(c, g);
	if (building_count(c)) {
		if (g.building_kinds()) get(c, g.building_kinds().get(), bytes, at, u32(building_count(c)) * 4);
		if (g.building_kinds_often()) get(c, g.building_kinds_often().get(), bytes, at, u32(building_count(c)) * 4);
	}

	const int32_t units = major < first_major_with_unit_types ? old_unit_type_count(c) : unit_type_count(c);
	if (units) {
		if (g.unit_type_kinds()) get(c, g.unit_type_kinds().get(), bytes, at, u32(units) << 2);
		if (g.unit_type_kinds_often()) get(c, g.unit_type_kinds_often().get(), bytes, at, u32(units) << 2);
	}
	if (tech_count(c) && g.tech_kinds()) get(c, g.tech_kinds().get(), bytes, at, u32(tech_count(c)) * 4);

	const int32_t version = g.record_version();
	if (version == 1) at += g.date().read_old_record(c, bytes + at);
	else if (version >= version_with_date_read) at += g.date().as<::civ3::DataIO>().read(c, (bytes + at).as<void>());
	if (g.record_version() >= version_with_plague) at += g.plague().as<::civ3::DataIO>().read(c, (bytes + at).as<void>());
	const int32_t last = g.record_version();
	if (last >= version_with_gold_for_capture) {
		g.gold_for_capture() = civ3::Bytes(c, bytes).at<int32_t>(at);
		at += 4;
	}
	if (last >= version_with_aggression) {
		g.aggression() = civ3::Bytes(c, bytes).at<int32_t>(at);
		at += 4;
	}
	return static_cast<int32_t>(at);
}

// The date's size is its DataIO's as its last block left it, which the
// original asks directly rather than through its vtable; the arrays count
// where both their pointer and their count are set.
int32_t record_size(Cpu& c, Game g) {
	set_block(c, g);
	uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, g.as<civ3::DataIO>());
	const uint32_t techs = u32(tech_count(c)), buildings = u32(building_count(c)), units = u32(unit_type_count(c));
	if (g.continent_count() && g.per_continent()) n += u32(g.continent_count()) * 4;
	if (techs && g.per_tech_1()) n += techs * 4;
	if (buildings) {
		if (g.wonder_cities()) n += buildings * 4;
		if (g.wonders_built()) n += buildings;
		if (g.building_kinds()) n += buildings * 4;
		if (g.building_kinds_often()) n += buildings * 4;
	}
	if (units) {
		if (g.unit_type_kinds()) n += units * 4;
		if (g.unit_type_kinds_often()) n += units * 4;
	}
	if (techs && g.tech_kinds()) n += techs * 4;
	n += civ3::direct<civ3::engine::dataio_record_size>(c, g.date().as<civ3::DataIO>());
	n += g.plague().as<::civ3::DataIO>().record_size(c);
	return static_cast<int32_t>(n + 8);
}

} // namespace civ3::game

// The plague's record (game.h's Plague, PLGI, vtable plague_vtable): its
// two blocks, of the dword at 0x1c and of the two from 0x20, then its two
// dates' records, which the write and the read reach through their
// vtables and the size directly. Each returns the record's bytes.
namespace {

using civ3::Plague;

void first_block(Cpu& c, const Plague& p) { p.io().set_block(c, p, CIV3_SAVED(Plague, unknown_1c, unknown_1c)); }
void second_block(Cpu& c, const Plague& p) { p.io().set_block(c, p, CIV3_SAVED(Plague, occurrences, unknown_24)); }

template <auto Move, class MoveDate>
uint32_t plague_move(Cpu& c, Plague p, gaddr<void> bytes, MoveDate move_date) {
	first_block(c, p);
	uint32_t n = civ3::direct<Move>(c, p.io(), bytes);
	second_block(c, p);
	n += civ3::direct<Move>(c, p.io(), bytes + n);
	n += move_date(p.start().io(), c, bytes + n);
	return n + move_date(p.checked().io(), c, bytes + n);
}

} // namespace

uint32_t civ3::game::plague_read(rc::Cpu& c, Plague p, gaddr<void> bytes) {
	return plague_move<civ3::engine::dataio_read>(c, p, bytes,
		[](DataIO date, Cpu& cpu, gaddr<void> buffer) { return date.read(cpu, buffer); });
}
CIV3_ADAPTER(plague_read, civ3::game::plague_read);

uint32_t civ3::game::plague_write(rc::Cpu& c, Plague p, gaddr<void> bytes) {
	return plague_move<civ3::engine::dataio_write>(c, p, bytes,
		[](DataIO date, Cpu& cpu, gaddr<void> buffer) { return date.write(cpu, buffer); });
}
CIV3_ADAPTER(plague_write, civ3::game::plague_write);

uint32_t civ3::game::plague_record_size(rc::Cpu& c, const civ3::Plague p) {
	first_block(c, p);
	uint32_t n = civ3::direct<civ3::engine::dataio_record_size>(c, p.as<civ3::DataIO>());
	second_block(c, p);
	n += civ3::direct<civ3::engine::dataio_record_size>(c, p.as<civ3::DataIO>());
	n += civ3::direct<civ3::engine::dataio_record_size>(c, p.start().as<civ3::DataIO>());
	return n + civ3::direct<civ3::engine::dataio_record_size>(c, p.checked().as<civ3::DataIO>());
}
CIV3_ADAPTER(plague_record_size, civ3::game::plague_record_size);

// Its destructor: its dates' DataIOs', then its own; and its deleting
// destructor (slot 0).
void civ3::game::plague_destruct(rc::Cpu& c, Plague p) {
	civ3::direct<civ3::engine::dataio_destruct>(c, p.checked().as<civ3::DataIO>());
	civ3::direct<civ3::engine::dataio_destruct>(c, p.start().as<civ3::DataIO>());
	civ3::direct<civ3::engine::dataio_destruct>(c, p.io());
}
CIV3_ADAPTER(plague_destruct, civ3::game::plague_destruct);
civ3::Plague civ3::game::plague_delete(rc::Cpu& c, Plague p, uint32_t flags) {
	civ3::direct<plague_destruct>(c, p);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, p.ptr());
	return p;
}
CIV3_ADAPTER(plague_delete, civ3::game::plague_delete);

CIV3_ADAPTER(game_write, civ3::game::write);
CIV3_ADAPTER(game_read, civ3::game::read);
CIV3_ADAPTER(game_record_size, civ3::game::record_size);
CIV3_ADAPTER(game_allocate_continents, civ3::game::allocate_continents);
CIV3_ADAPTER(game_allocate_tech_array, civ3::game::allocate_tech_array);
CIV3_ADAPTER(game_allocate_wonder_arrays, civ3::game::allocate_wonder_arrays);
CIV3_ADAPTER(game_reset_tech_array, civ3::game::reset_tech_array);
CIV3_ADAPTER(game_reset_wonder_arrays, civ3::game::reset_wonder_arrays);
CIV3_ADAPTER(game_reset_building_arrays, civ3::game::reset_building_arrays);
CIV3_ADAPTER(game_allocate_kind_arrays, civ3::game::allocate_kind_arrays);
CIV3_ADAPTER(game_free_kind_arrays, civ3::game::free_kind_arrays);
