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

#include "civ3/engine/saved_fields.h"
#include "civ3/game/game.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/save.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

#include <cstring>

namespace {

using civ3::DataIO;
using civ3::Date;
using civ3::Game;
using civ3::gaddr;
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

int32_t unit_type_count() { return civ3::the_scenario().unit_type_count(); }

// The block's fields: the whole block, and the block of the records before
// major 21.
constexpr auto game_block = CIV3_SAVED(Game, save_nonce, unknown_340[10]);
constexpr auto short_game_block = CIV3_SAVED(Game, save_nonce, is_offline_mp);

// `n` bytes of an array to the record at `at`, and past them.
void put(gaddr<uint8_t> bytes, uint32_t& at, gaddr<const void> array, uint32_t n) {
	civ3::copy_forward(civ3::raw_bytes(bytes + at), civ3::raw_bytes(array), n);
	at += n;
}
void get(gaddr<void> array, gaddr<const uint8_t> bytes, uint32_t& at, uint32_t n) {
	civ3::copy_forward(civ3::raw_bytes(array), civ3::raw_bytes(bytes + at), n);
	at += n;
}

// The array a field points to freed, and the field cleared.
template <class P> void release(P array) {
	if (!array) return;
	civ3::crt::operator_delete(array.get());
	array = nullptr;
}

// The elements of the PRTO arrays in a save before major 17: the base unit
// types' where the scenario's BIQ is 3.0 or later.
int32_t old_unit_type_count() {
	const uint32_t minor = civ3::the_scenario().version().minor();
	const int32_t major = static_cast<int32_t>(civ3::the_scenario().version().major().get());
	const double version = static_cast<double>(minor) * static_cast<double>(biq_minor_scale) + static_cast<double>(major);
	if (version < static_cast<double>(biq_with_base_unit_types)) return unit_type_count();
	return civ3::the_scenario().base_unit_type_count();
}

} // namespace

namespace civ3::game {

void allocate_continents(Game g, int32_t count) {
	g.continent_count() = count;
	if (count) g.per_continent().set(civ3::crt::operator_new(static_cast<uint32_t>(count) << 2).as<int32_t>());
}

void allocate_tech_array(Game g) {
	const int32_t n = civ3::the_scenario().tech_count().get();
	if (n) g.per_tech_1().set(civ3::crt::operator_new(static_cast<uint32_t>(n) << 2).as<int32_t>());
}

void allocate_wonder_arrays(Game g) {
	if (!civ3::the_scenario().building_count().get()) return;
	g.wonder_cities().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().building_count().get()) << 2).as<int32_t>());
	g.wonders_built().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().building_count().get())).as<uint8_t>());
}

// Each array freed where set, then made for its count where that is not 0,
// and cleared: the tech array to none, the wonders' to no city and not
// built, through the global game's arrays (as the read does), whatever game
// the call is on.
void reset_tech_array(Game g) {
	release(g.per_tech_1());
	if (civ3::the_scenario().tech_count().get()) g.per_tech_1().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().tech_count().get()) << 2).as<int32_t>());
	for (int32_t i = 0; i < civ3::the_scenario().tech_count().get(); ++i) g.per_tech_1()[i] = 0;
}

void reset_wonder_arrays(Game g) {
	release(g.wonder_cities());
	release(g.wonders_built());
	if (civ3::the_scenario().building_count().get()) {
		g.wonder_cities().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().building_count().get()) << 2).as<int32_t>());
		g.wonders_built().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().building_count().get())).as<uint8_t>());
	}
	const Game global = civ3::the_game();
	for (int32_t i = 0; i < civ3::the_scenario().building_count().get(); ++i) {
		global.wonder_cities()[i] = -1;
		global.wonders_built()[i] = 0;
	}
}

// The arrays of the kinds of builds, allocated (two by building, two by
// unit type, one by tech) where their counts are not 0, and freed.
void allocate_kind_arrays(Game g) {
	if (civ3::the_scenario().building_count().get()) {
		g.building_kinds().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().building_count().get()) << 2).as<int32_t>());
		g.building_kinds_often().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().building_count().get()) << 2).as<int32_t>());
	}
	if (unit_type_count()) {
		g.unit_type_kinds().set(civ3::crt::operator_new(static_cast<uint32_t>(unit_type_count()) << 2).as<int32_t>());
		g.unit_type_kinds_often().set(civ3::crt::operator_new(static_cast<uint32_t>(unit_type_count()) << 2).as<int32_t>());
	}
	if (civ3::the_scenario().tech_count().get()) g.tech_kinds().set(civ3::crt::operator_new(static_cast<uint32_t>(civ3::the_scenario().tech_count().get()) << 2).as<int32_t>());
}

void free_kind_arrays(Game g) {
	release(g.building_kinds());
	release(g.building_kinds_often());
	release(g.unit_type_kinds());
	release(g.unit_type_kinds_often());
	release(g.tech_kinds());
}

// The kinds made anew, each record's kinds and its often's or'ed into its
// cleared element, as the global game's kinds give them.
void reset_building_arrays(Game g) {
	free_kind_arrays(g);
	allocate_kind_arrays(g);
	const Game global = civ3::the_game();
	for (int32_t i = 0; i < civ3::the_scenario().building_count().get(); ++i) {
		g.building_kinds()[i] = 0;
		g.building_kinds_often()[i] = 0;
		const int32_t kinds = building_kinds(global, i, false);
		g.building_kinds()[i] |= kinds;
		const int32_t often = building_kinds(global, i, true);
		g.building_kinds_often()[i] |= often;
	}
	for (int32_t i = 0; i < unit_type_count(); ++i) {
		g.unit_type_kinds()[i] = 0;
		g.unit_type_kinds_often()[i] = 0;
		const int32_t kinds = unit_type_kinds(global, i, false);
		g.unit_type_kinds()[i] |= kinds;
		const int32_t often = unit_type_kinds(global, i, true);
		g.unit_type_kinds_often()[i] |= often;
	}
	for (int32_t i = 0; i < civ3::the_scenario().tech_count().get(); ++i) {
		g.tech_kinds()[i] = 0;
		const int32_t kinds = tech_kinds(global, i);
		g.tech_kinds()[i] |= kinds;
	}
}

// The version written is the current one. The block's write cannot fail:
// set_block has just given it 0x350 bytes from the object's 0x1c, and
// DataIO's write fails only without a block or with a size below 1, where
// the original would leave the arrays out and write the records after them
// from the record's start.
int32_t write(Game g, gaddr<uint8_t> bytes) {
	g.record_version() = Game::current_record_version;
	uint32_t at = write_saved_record(g.io(), g, game_block, civ3::raw_bytes(bytes));
	const uint32_t techs = static_cast<uint32_t>(civ3::the_scenario().tech_count().get()) * 4, units = static_cast<uint32_t>(unit_type_count()) * 4;
	if (g.per_continent()) put(bytes, at, g.per_continent().get(), static_cast<uint32_t>(g.continent_count()) << 2);
	if (g.per_tech_1()) put(bytes, at, g.per_tech_1().get(), techs);
	if (g.wonder_cities()) put(bytes, at, g.wonder_cities().get(), static_cast<uint32_t>(civ3::the_scenario().building_count().get()) * 4);
	if (g.wonders_built()) put(bytes, at, g.wonders_built().get(), static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
	if (g.building_kinds()) put(bytes, at, g.building_kinds().get(), static_cast<uint32_t>(civ3::the_scenario().building_count().get()) * 4);
	if (g.building_kinds_often()) put(bytes, at, g.building_kinds_often().get(), static_cast<uint32_t>(civ3::the_scenario().building_count().get()) * 4);
	if (g.unit_type_kinds()) put(bytes, at, g.unit_type_kinds().get(), units);
	if (g.unit_type_kinds_often()) put(bytes, at, g.unit_type_kinds_often().get(), units);
	if (g.tech_kinds()) put(bytes, at, g.tech_kinds().get(), techs);
	at += g.date().as<::civ3::DataIO>().write(bytes + at);
	at += g.plague().as<::civ3::DataIO>().write(bytes + at);
	civ3::store(civ3::raw_bytes(bytes) + at, static_cast<int32_t>(g.gold_for_capture()));
	at += 4;
	civ3::store(civ3::raw_bytes(bytes) + at, static_cast<int32_t>(g.aggression()));
	return static_cast<int32_t>(at + 4);
}

// The airbases' and victory locations' counts it clears are the game
// global's, as are the wonders' arrays it clears after their allocation:
// the original's absolute addresses, where `g` is the global in the game.
// The block's read is not tested: a failure reads the arrays from the
// record's start.
int32_t read(Game g, gaddr<const uint8_t> bytes) {
	const Game global = the_game();
	global.airbase_count() = 0;
	global.victory_location_count() = 0;
	g.record_version() = 0;
	const int32_t major = civ3::save_major().get();
	uint32_t at;
	if (major < first_major_with_version) {
		at = read_saved_record(g.io(), g, short_game_block, civ3::raw_bytes(bytes));
		const uint32_t block = static_cast<uint32_t>(g.io().size());
		if (major < first_major_with_cleared_block && at < block)
			std::memset(civ3::raw_bytes(g.save_nonce().ptr()) + at, 0, block - at);
	} else {
		at = read_saved_record(g.io(), g, game_block, civ3::raw_bytes(bytes));
	}

	const int32_t continents = g.continent_count();
	if (g.per_continent()) {
		crt::operator_delete(g.per_continent().get());
		g.per_continent() = nullptr;
		g.continent_count() = 0;
	}
	allocate_continents(g, continents);
	for (int32_t i = 0; i < continents; ++i) g.per_continent()[i] = 0;
	if (g.continent_count() && g.per_continent())
		get(g.per_continent().get(), bytes, at, static_cast<uint32_t>(g.continent_count()) * 4);

	release(g.per_tech_1());
	allocate_tech_array(g);
	for (int32_t i = 0; i < civ3::the_scenario().tech_count().get(); ++i) g.per_tech_1()[i] = 0;
	if (civ3::the_scenario().tech_count().get() && g.per_tech_1()) get(g.per_tech_1().get(), bytes, at, static_cast<uint32_t>(civ3::the_scenario().tech_count().get()) * 4);

	release(g.wonder_cities());
	release(g.wonders_built());
	allocate_wonder_arrays(g);
	for (int32_t i = 0; i < civ3::the_scenario().building_count().get(); ++i) {
		global.wonder_cities()[i] = -1;
		global.wonders_built()[i] = 0;
	}
	if (civ3::the_scenario().building_count().get()) {
		if (g.wonder_cities()) get(g.wonder_cities().get(), bytes, at, static_cast<uint32_t>(civ3::the_scenario().building_count().get()) * 4);
		if (g.wonders_built()) get(g.wonders_built().get(), bytes, at, static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
	}
	reset_building_arrays(g);
	if (civ3::the_scenario().building_count().get()) {
		if (g.building_kinds()) get(g.building_kinds().get(), bytes, at, static_cast<uint32_t>(civ3::the_scenario().building_count().get()) * 4);
		if (g.building_kinds_often()) get(g.building_kinds_often().get(), bytes, at, static_cast<uint32_t>(civ3::the_scenario().building_count().get()) * 4);
	}

	const int32_t units = major < first_major_with_unit_types ? old_unit_type_count() : unit_type_count();
	if (units) {
		if (g.unit_type_kinds()) get(g.unit_type_kinds().get(), bytes, at, static_cast<uint32_t>(units) << 2);
		if (g.unit_type_kinds_often()) get(g.unit_type_kinds_often().get(), bytes, at, static_cast<uint32_t>(units) << 2);
	}
	if (civ3::the_scenario().tech_count().get() && g.tech_kinds()) get(g.tech_kinds().get(), bytes, at, static_cast<uint32_t>(civ3::the_scenario().tech_count().get()) * 4);

	const int32_t version = g.record_version();
	if (version == 1) at += g.date().read_old_record(bytes + at);
	else if (version >= version_with_date_read) at += g.date().as<::civ3::DataIO>().read((bytes + at).as<void>());
	if (g.record_version() >= version_with_plague) at += g.plague().as<::civ3::DataIO>().read((bytes + at).as<void>());
	const int32_t last = g.record_version();
	if (last >= version_with_gold_for_capture) {
		g.gold_for_capture() = civ3::load<int32_t>(civ3::raw_bytes(bytes) + at);
		at += 4;
	}
	if (last >= version_with_aggression) {
		g.aggression() = civ3::load<int32_t>(civ3::raw_bytes(bytes) + at);
		at += 4;
	}
	return static_cast<int32_t>(at);
}

// The date's size is its DataIO's as its last block left it, which the
// original asks directly rather than through its vtable; the arrays count
// where both their pointer and their count are set.
int32_t record_size(Game g) {
	g.io().set_block(g, game_block);
	uint32_t n = civ3::engine::dataio_record_size(g.as<civ3::DataIO>());
	const uint32_t techs = static_cast<uint32_t>(civ3::the_scenario().tech_count().get()), buildings = static_cast<uint32_t>(civ3::the_scenario().building_count().get()), units = static_cast<uint32_t>(unit_type_count());
	if (g.continent_count() && g.per_continent()) n += static_cast<uint32_t>(g.continent_count()) * 4;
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
	n += civ3::engine::dataio_record_size(g.date().as<civ3::DataIO>());
	n += g.plague().as<::civ3::DataIO>().record_size();
	return static_cast<int32_t>(n + 8);
}

} // namespace civ3::game

// The plague's record (game.h's Plague, PLGI, vtable plague_vtable): its
// two blocks, of the dword at 0x1c and of the two from 0x20, then its two
// dates' records, which the write and the read reach through their
// vtables and the size directly. Each returns the record's bytes.
namespace {

using civ3::Plague;

constexpr auto plague_version = CIV3_SAVED(Plague, unknown_1c, unknown_1c);
constexpr auto plague_fields = CIV3_SAVED(Plague, occurrences, unknown_24);

template <class Move, class MoveDate>
uint32_t plague_move(Plague p, gaddr<void> bytes, Move move, MoveDate move_date) {
	uint32_t n = move(p.io(), p, plague_version, civ3::raw_bytes(bytes));
	n += move(p.io(), p, plague_fields, civ3::raw_bytes(bytes + n));
	n += move_date(p.start().io(), bytes + n);
	return n + move_date(p.checked().io(), bytes + n);
}

} // namespace

uint32_t civ3::game::plague_read(Plague p, gaddr<void> bytes) {
	return plague_move(p, bytes, read_saved_record<Plague>, [](DataIO date, gaddr<void> buffer) { return date.read(buffer); });
}
uint32_t civ3::game::plague_write(Plague p, gaddr<void> bytes) {
	return plague_move(p, bytes, write_saved_record<Plague>, [](DataIO date, gaddr<void> buffer) { return date.write(buffer); });
}
uint32_t civ3::game::plague_record_size(const civ3::Plague p) {
	p.io().set_block(p, plague_version);
	uint32_t n = civ3::engine::dataio_record_size(p.as<civ3::DataIO>());
	p.io().set_block(p, plague_fields);
	n += civ3::engine::dataio_record_size(p.as<civ3::DataIO>());
	n += civ3::engine::dataio_record_size(p.start().as<civ3::DataIO>());
	return n + civ3::engine::dataio_record_size(p.checked().as<civ3::DataIO>());
}
// Its destructor: its dates' DataIOs', then its own; and its deleting
// destructor (slot 0).
void civ3::game::plague_destruct(Plague p) {
	civ3::engine::dataio_destruct(p.checked().as<civ3::DataIO>());
	civ3::engine::dataio_destruct(p.start().as<civ3::DataIO>());
	civ3::engine::dataio_destruct(p.io());
}
civ3::Plague civ3::game::plague_delete(Plague p, uint32_t flags) {
	plague_destruct(p);
	if (flags & 1) civ3::crt::operator_delete(p.ptr());
	return p;
}
