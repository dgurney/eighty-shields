// The readers of the map's sections, WCHR, WMAP, TILE and CONT
// (civ3/include/civ3/game/biq/section_readers.h), which the loader calls for
// a scenario with a map. They read into the game's map, whatever scenario the
// loader reads into, as the originals do, and give each record to its reader,
// which is the map's, a tile's or a landmass's.
//
// Each reads the tag and the count with `fread(&x, 4, 1, file)` into the
// original's frame or its argument's slot, and calls below them.

#include "civ3/globals.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/map_slots.h"
#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/map.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <limits>

namespace {

using civ3::Continent;
using civ3::Map;
using civ3::Scenario;
using civ3::Tile;
// The tag and the count, the second into `count_at`, from `depth` below the
// entry.
void read_header(civ3::CrtFile* file, uint32_t& tag, uint32_t& count) {
	civ3::crt::fread(&tag, 4u, 1u, file);
	civ3::crt::fread(&count, 4u, 1u, file);
}

// The version before which a tile's record is of the older format, which
// its reader is told.
constexpr float tile_format_below = 12.0f;

} // namespace

// WCHR: the world's settings reset to 1 and its size to 2 (a standard world
// [guess]), then the record read into them.
void civ3::Scenario::read_world_characteristics(civ3::GameState& rules_state, CrtFile* file) {
	uint32_t result_storage{};
	uint32_t result_value{};
	// The tag goes to the argument's slot, the count to the frame.

	read_header(file, result_storage, result_value);
	WorldCharacteristics* w = &rules_state.scenario.map.world;
	for (int32_t* f : {&w->aridity, &w->final_aridity, &w->chosen_barbarian_activity,
	                   &w->barbarian_activity, &w->landmass, &w->final_landmass, &w->ocean_coverage,
	                   &w->final_ocean_coverage, &w->temperature, &w->final_temperature, &w->age,
	                   &w->final_age})
		*f = 1;
	w->world_size = 2;
	w->read_biq(file);
}

// WMAP: the map's size, wrapping and the rest of the record reset, then read.
void civ3::Scenario::read_world_map(civ3::GameState& rules_state, CrtFile* file) {
	uint32_t result_storage{};
	uint32_t result_value{};
	// As WCHR's.

	read_header(file, result_storage, result_value);
	Map* map = &rules_state.scenario.map;
	map->reset_biq();
	map->read_biq(file);
}

// TILE: the map's tiles allocated for the count, then each of the map's tiles
// (as many as the allocation leaves) reset to stage 0 and its record read,
// with the scenario's old format and whether its version is below 12.00, and
// then emptied of a city, a building, a unit and a territory, which the
// scenario's other sections give it.
bool civ3::Scenario::read_tiles(civ3::GameState& rules_state, CrtFile* file, bool check_dimensions) {
	Scenario* s = this;
	uint32_t count_storage{};
	uint32_t result_storage{};
	// The tag goes to the frame, the count to the argument's slot.

	uint32_t& count = count_storage;
	read_header(file, result_storage, count);
	Map* map = &rules_state.scenario.map;
	// Allocation keeps only the low 16 bits of the section count.
	if (!count || count > std::numeric_limits<uint16_t>::max()) return false;
	if (check_dimensions && count != map->tile_count_for_dimensions()) return false;
	if (!map->allocate_tiles(rules_state, count)) return false;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		Tile* t = map->tile(rules_state, i);
		t->set_stage(0);
		const bool old_version = biq::Version(s).unrounded_below(tile_format_below);
		if (t->read_biq(rules_state, file, s->old_format, old_version) != 0) return false;
		t->set_city(-1);
		t->set_building(-1);
		t->set_unit(-1);
		t->set_territory(0);
	}
	return true;
}

// CONT: the map's landmasses cleared (but its largest_sea, which the clear
// sets to -1, kept), then each record reset, read into a local
// landmass and added to the map, and the map told that they are all there.
// The local one is destroyed at the end.
void civ3::Scenario::read_continents(civ3::GameState& rules_state, CrtFile* file) {
	uint32_t result_storage{};
	// The local landmass, the tag and the count are in the frame, and the
	// calls below them.
	ZeroFilled<Continent> local_storage;
	Continent* local = local_storage.get();
	uint32_t count{};
	read_header(file, result_storage, count);
	Map* map = &rules_state.scenario.map;
	const int32_t kept = map->largest_sea;
	map->clear_continents();
	map->largest_sea = kept;
	for (int32_t i = 0; i < static_cast<int32_t>(count); ++i) {
		local->reset(0);
		local->read_biq(file);
		map->add_continent(rules_state, local);
	}
	map->finish_continents(rules_state);
}

