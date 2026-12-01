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
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"

#include <cstring>

namespace {

using civ3::DataIO;
using civ3::Date;
using civ3::Game;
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

int32_t unit_type_count(civ3::GameState& rules_state) { return rules_state.scenario.unit_type_count; }

// The block's fields: the whole block, and the block of the records before
// major 21.
constexpr auto game_block = CIV3_SAVED(Game, save_nonce, unknown_340[10]);
constexpr auto short_game_block = CIV3_SAVED(Game, save_nonce, is_offline_mp);

// `n` bytes of an array to the record at `at`, and past them.
void put(uint8_t* bytes, uint32_t& at, const void* array, uint32_t n) {
	civ3::copy_forward(civ3::raw_bytes(bytes + static_cast<int32_t>(at)), civ3::raw_bytes(array), n);
	at += n;
}
void get(void* array, const uint8_t* bytes, uint32_t& at, uint32_t n) {
	civ3::copy_forward(civ3::raw_bytes(array), civ3::raw_bytes(bytes + static_cast<int32_t>(at)), n);
	at += n;
}

// The array a field points to freed, and the field cleared.
template <class P> void release(P& array) {
	if (!array) return;
	civ3::crt::operator_delete(array);
	array = nullptr;
}

// The elements of the PRTO arrays in a save before major 17: the base unit
// types' where the scenario's BIQ is 3.0 or later.
int32_t old_unit_type_count(civ3::GameState& rules_state) {
	const uint32_t minor = rules_state.scenario.version.minor;
	const int32_t major = static_cast<int32_t>(rules_state.scenario.version.major);
	const double version = static_cast<double>(minor) * static_cast<double>(biq_minor_scale) + static_cast<double>(major);
	if (version < static_cast<double>(biq_with_base_unit_types)) return unit_type_count(rules_state);
	return rules_state.scenario.base_unit_type_count;
}

} // namespace

void civ3::Game::allocate_continents(int32_t count) {
	Game* g = this;
	g->continent_count = count;
	if (count) g->per_continent = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(count) << 2));
}

void civ3::Game::allocate_tech_array(civ3::GameState& rules_state) {
	Game* g = this;
	const int32_t n = rules_state.scenario.tech_count;
	if (n) g->per_tech_1 = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(n) << 2));
}

void civ3::Game::allocate_wonder_arrays(civ3::GameState& rules_state) {
	Game* g = this;
	if (!rules_state.scenario.building_count) return;
	g->wonder_cities = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.building_count) << 2));
	g->wonders_built = static_cast<uint8_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.building_count)));
}

// Each array freed where set, then made for its count where that is not 0,
// and cleared: the tech array to none, the wonders' to no city and not
// built, through the global game's arrays (as the read does), whatever game
// the call is on.
void civ3::Game::reset_tech_array(civ3::GameState& rules_state) {
	Game* g = this;
	release(g->per_tech_1);
	if (rules_state.scenario.tech_count) g->per_tech_1 = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.tech_count) << 2));
	for (int32_t i = 0; i < rules_state.scenario.tech_count; ++i) g->per_tech_1[i] = 0;
}

void civ3::Game::reset_wonder_arrays(civ3::GameState& rules_state) {
	Game* g = this;
	release(g->wonder_cities);
	release(g->wonders_built);
	if (rules_state.scenario.building_count) {
		g->wonder_cities = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.building_count) << 2));
		g->wonders_built = static_cast<uint8_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.building_count)));
	}
	Game* global = &rules_state.game;
	for (int32_t i = 0; i < rules_state.scenario.building_count; ++i) {
		global->wonder_cities[i] = -1;
		global->wonders_built[i] = 0;
	}
}

// The arrays of the kinds of builds, allocated (two by building, two by
// unit type, one by tech) where their counts are not 0, and freed.
void civ3::Game::allocate_kind_arrays(civ3::GameState& rules_state) {
	Game* g = this;
	if (rules_state.scenario.building_count) {
		g->building_kinds = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.building_count) << 2));
		g->building_kinds_often = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.building_count) << 2));
	}
	if (unit_type_count(rules_state)) {
		g->unit_type_kinds = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(unit_type_count(rules_state)) << 2));
		g->unit_type_kinds_often = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(unit_type_count(rules_state)) << 2));
	}
	if (rules_state.scenario.tech_count) g->tech_kinds = static_cast<int32_t*>(civ3::crt::operator_new(static_cast<uint32_t>(rules_state.scenario.tech_count) << 2));
}

void civ3::GameBase::free_kind_arrays() {
	GameBase* g = this;
	release(g->building_kinds);
	release(g->building_kinds_often);
	release(g->unit_type_kinds);
	release(g->unit_type_kinds_often);
	release(g->tech_kinds);
}

// The kinds made anew, each record's kinds and its often's or'ed into its
// cleared element, as the global game's kinds give them.
void civ3::Game::reset_building_arrays(civ3::GameState& rules_state) {
	Game* g = this;
	g->free_kind_arrays();
	g->allocate_kind_arrays(rules_state);
	Game* global = &rules_state.game;
	for (int32_t i = 0; i < rules_state.scenario.building_count; ++i) {
		g->building_kinds[i] = 0;
		g->building_kinds_often[i] = 0;
		const int32_t kinds = global->kinds_of_building(rules_state, i, false);
		g->building_kinds[i] |= kinds;
		const int32_t often = global->kinds_of_building(rules_state, i, true);
		g->building_kinds_often[i] |= often;
	}
	for (int32_t i = 0; i < unit_type_count(rules_state); ++i) {
		g->unit_type_kinds[i] = 0;
		g->unit_type_kinds_often[i] = 0;
		const int32_t kinds = global->kinds_of_unit_type(rules_state, i, false);
		g->unit_type_kinds[i] |= kinds;
		const int32_t often = global->kinds_of_unit_type(rules_state, i, true);
		g->unit_type_kinds_often[i] |= often;
	}
	for (int32_t i = 0; i < rules_state.scenario.tech_count; ++i) {
		g->tech_kinds[i] = 0;
		const int32_t kinds = global->kinds_of_tech(rules_state, i);
		g->tech_kinds[i] |= kinds;
	}
}

// The version written is the current one. The block's write cannot fail:
// set_block has just given it 0x350 bytes from the object's 0x1c, and
// DataIO's write fails only without a block or with a size below 1, where
// the original would leave the arrays out and write the records after them
// from the record's start.
uint32_t civ3::GameBase::write(civ3::GameState& rules_state, void* a0) {
	Game* g = static_cast<civ3::Game*>(this);
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	g->record_version = Game::current_record_version;
	uint32_t at = write_saved_record(g, g, game_block, civ3::raw_bytes(bytes));
	const uint32_t techs = static_cast<uint32_t>(rules_state.scenario.tech_count) * 4, units = static_cast<uint32_t>(unit_type_count(rules_state)) * 4;
	if (g->per_continent) put(bytes, at, g->per_continent, static_cast<uint32_t>(g->continent_count) << 2);
	if (g->per_tech_1) put(bytes, at, g->per_tech_1, techs);
	if (g->wonder_cities) put(bytes, at, g->wonder_cities, static_cast<uint32_t>(rules_state.scenario.building_count) * 4);
	if (g->wonders_built) put(bytes, at, g->wonders_built, static_cast<uint32_t>(rules_state.scenario.building_count));
	if (g->building_kinds) put(bytes, at, g->building_kinds, static_cast<uint32_t>(rules_state.scenario.building_count) * 4);
	if (g->building_kinds_often) put(bytes, at, g->building_kinds_often, static_cast<uint32_t>(rules_state.scenario.building_count) * 4);
	if (g->unit_type_kinds) put(bytes, at, g->unit_type_kinds, units);
	if (g->unit_type_kinds_often) put(bytes, at, g->unit_type_kinds_often, units);
	if (g->tech_kinds) put(bytes, at, g->tech_kinds, techs);
	at += static_cast<::civ3::DataIO*>(&g->date)->write(rules_state, bytes + static_cast<int32_t>(at));
	at += static_cast<::civ3::DataIO*>(&g->plague)->write(rules_state, bytes + static_cast<int32_t>(at));
	civ3::store(civ3::raw_bytes(bytes) + at, static_cast<int32_t>(g->gold_for_capture));
	at += 4;
	civ3::store(civ3::raw_bytes(bytes) + at, static_cast<int32_t>(g->aggression));
	return at + 4;
}

// The airbases' and victory locations' counts it clears are the game
// global's, as are the wonders' arrays it clears after their allocation:
// the original's absolute addresses, where `g` is the global in the game.
// The block's read is not tested: a failure reads the arrays from the
// record's start.
uint32_t civ3::GameBase::read(civ3::GameState& rules_state, void* a0) {
	Game* g = static_cast<civ3::Game*>(this);
	const uint8_t* bytes = static_cast<const uint8_t*>(a0);
	Game* global = &rules_state.game;
	global->airbase_count = 0;
	global->victory_location_count = 0;
	g->record_version = 0;
	const int32_t major = rules_state.save_major;
	uint32_t at;
	if (major < first_major_with_version) {
		at = read_saved_record(g, g, short_game_block, civ3::raw_bytes(bytes));
		const uint32_t block = static_cast<uint32_t>(g->size);
		if (major < first_major_with_cleared_block && at < block)
			std::memset(civ3::raw_bytes(&g->save_nonce) + at, 0, block - at);
	} else {
		at = read_saved_record(g, g, game_block, civ3::raw_bytes(bytes));
	}

	const int32_t continents = g->continent_count;
	if (g->per_continent) {
		crt::operator_delete(g->per_continent);
		g->per_continent = nullptr;
		g->continent_count = 0;
	}
	g->allocate_continents(continents);
	for (int32_t i = 0; i < continents; ++i) g->per_continent[i] = 0;
	if (g->continent_count && g->per_continent)
		get(g->per_continent, bytes, at, static_cast<uint32_t>(g->continent_count) * 4);

	release(g->per_tech_1);
	g->allocate_tech_array(rules_state);
	for (int32_t i = 0; i < rules_state.scenario.tech_count; ++i) g->per_tech_1[i] = 0;
	if (rules_state.scenario.tech_count && g->per_tech_1) get(g->per_tech_1, bytes, at, static_cast<uint32_t>(rules_state.scenario.tech_count) * 4);

	release(g->wonder_cities);
	release(g->wonders_built);
	g->allocate_wonder_arrays(rules_state);
	for (int32_t i = 0; i < rules_state.scenario.building_count; ++i) {
		global->wonder_cities[i] = -1;
		global->wonders_built[i] = 0;
	}
	if (rules_state.scenario.building_count) {
		if (g->wonder_cities) get(g->wonder_cities, bytes, at, static_cast<uint32_t>(rules_state.scenario.building_count) * 4);
		if (g->wonders_built) get(g->wonders_built, bytes, at, static_cast<uint32_t>(rules_state.scenario.building_count));
	}
	g->reset_building_arrays(rules_state);
	if (rules_state.scenario.building_count) {
		if (g->building_kinds) get(g->building_kinds, bytes, at, static_cast<uint32_t>(rules_state.scenario.building_count) * 4);
		if (g->building_kinds_often) get(g->building_kinds_often, bytes, at, static_cast<uint32_t>(rules_state.scenario.building_count) * 4);
	}

	const int32_t units = major < first_major_with_unit_types ? old_unit_type_count(rules_state) : unit_type_count(rules_state);
	if (units) {
		if (g->unit_type_kinds) get(g->unit_type_kinds, bytes, at, static_cast<uint32_t>(units) << 2);
		if (g->unit_type_kinds_often) get(g->unit_type_kinds_often, bytes, at, static_cast<uint32_t>(units) << 2);
	}
	if (rules_state.scenario.tech_count && g->tech_kinds) get(g->tech_kinds, bytes, at, static_cast<uint32_t>(rules_state.scenario.tech_count) * 4);

	const int32_t version = g->record_version;
	if (version == 1) at += g->date.read_old_record(bytes + static_cast<int32_t>(at));
	else if (version >= version_with_date_read) at += static_cast<::civ3::DataIO*>(&g->date)->read(rules_state, reinterpret_cast<void*>(const_cast<uint8_t*>((bytes + static_cast<int32_t>(at)))));
	if (g->record_version >= version_with_plague) at += static_cast<::civ3::DataIO*>(&g->plague)->read(rules_state, reinterpret_cast<void*>(const_cast<uint8_t*>((bytes + static_cast<int32_t>(at)))));
	const int32_t last = g->record_version;
	if (last >= version_with_gold_for_capture) {
		g->gold_for_capture = civ3::load<int32_t>(civ3::raw_bytes(bytes) + at);
		at += 4;
	}
	if (last >= version_with_aggression) {
		g->aggression = civ3::load<int32_t>(civ3::raw_bytes(bytes) + at);
		at += 4;
	}
	return at;
}

// The date's size is its DataIO's as its last block left it, which the
// original asks directly rather than through its vtable; the arrays count
// where both their pointer and their count are set.
uint32_t civ3::GameBase::record_size(civ3::GameState& rules_state) {
	Game* g = static_cast<civ3::Game*>(this);
	g->set_block(g, game_block);
	uint32_t n = static_cast<civ3::DataIO*>(g)->DataIO::block_record_size();
	const uint32_t techs = static_cast<uint32_t>(rules_state.scenario.tech_count), buildings = static_cast<uint32_t>(rules_state.scenario.building_count), units = static_cast<uint32_t>(unit_type_count(rules_state));
	if (g->continent_count && g->per_continent) n += static_cast<uint32_t>(g->continent_count) * 4;
	if (techs && g->per_tech_1) n += techs * 4;
	if (buildings) {
		if (g->wonder_cities) n += buildings * 4;
		if (g->wonders_built) n += buildings;
		if (g->building_kinds) n += buildings * 4;
		if (g->building_kinds_often) n += buildings * 4;
	}
	if (units) {
		if (g->unit_type_kinds) n += units * 4;
		if (g->unit_type_kinds_often) n += units * 4;
	}
	if (techs && g->tech_kinds) n += techs * 4;
	n += static_cast<civ3::DataIO*>(&g->date)->DataIO::block_record_size();
	n += static_cast<::civ3::DataIO*>(&g->plague)->record_size(rules_state);
	return static_cast<int32_t>(n + 8);
}

// The plague's record (game.h's Plague, PLGI, vtable plague_vtable): its
// two blocks, of the dword at 0x1c and of the two from 0x20, then its two
// dates' records, which the write and the read reach through their
// vtables and the size directly. Each returns the record's bytes.
namespace {

using civ3::Plague;

constexpr auto plague_version = CIV3_SAVED(Plague, unknown_1c, unknown_1c);
constexpr auto plague_fields = CIV3_SAVED(Plague, occurrences, unknown_24);

template <class Move, class MoveDate>
uint32_t plague_move(Plague* p, void* bytes, Move move, MoveDate move_date) {
	uint32_t n = move(p, p, plague_version, civ3::raw_bytes(bytes));
	n += move(p, p, plague_fields, civ3::raw_bytes(static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n)));
	n += move_date(&p->start, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
	return n + move_date(&p->checked, static_cast<uint8_t*>(bytes) + static_cast<int32_t>(n));
}

} // namespace

uint32_t civ3::Plague::read(civ3::GameState& rules_state, void* bytes) {
	Plague* p = this;
	return plague_move(p, bytes, read_saved_record<Plague>, [&rules_state](DataIO* date, void* buffer) { return date->read(rules_state, buffer); });
}
uint32_t civ3::Plague::write(civ3::GameState& rules_state, void* bytes) {
	Plague* p = this;
	return plague_move(p, bytes, write_saved_record<Plague>, [&rules_state](DataIO* date, void* buffer) { return date->write(rules_state, buffer); });
}
uint32_t civ3::Plague::record_size(civ3::GameState&) {
	civ3::Plague* p = this;
	p->set_block(p, plague_version);
	uint32_t n = static_cast<civ3::DataIO*>(p)->DataIO::block_record_size();
	p->set_block(p, plague_fields);
	n += static_cast<civ3::DataIO*>(p)->DataIO::block_record_size();
	n += static_cast<civ3::DataIO*>(&p->start)->DataIO::block_record_size();
	return n + static_cast<civ3::DataIO*>(&p->checked)->DataIO::block_record_size();
}
// Its destructor is its dates' DataIOs', then its own; its deleting
// destructor (slot 0).
civ3::DataIO* civ3::Plague::delete_this(uint32_t flags) { return delete_object(flags); }
