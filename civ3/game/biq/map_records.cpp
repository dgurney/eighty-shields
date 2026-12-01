// The writes of the map's records, WCHR, WMAP, TILE and CONT, which the map's
// section writers call on the game's map: the record's length, its fields in
// their reader's order and sizes and the length again at its place
// (writer.h). No caller in the game writes the map's sections: the save's and
// the network transfer's masks leave them out. And the readers of the first
// three (reader.h), which the scenario's section readers call; CONT's is
// continent_read (civ3/game/continents.cpp).

#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/by_value.h"
#include "civ3/game/biq/reader.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/state.h"
#include "civ3/exe_names.h"
#include "civ3/raw.h"

#include <cstring>

int32_t civ3::WorldCharacteristics::write_biq(CrtFile* file) {
	WorldCharacteristics* w = this;
	biq::RecordWriter r(file);
	r.fields(w->aridity, w->final_aridity, w->chosen_barbarian_activity, w->barbarian_activity, w->landmass,
	         w->final_landmass, w->ocean_coverage, w->final_ocean_coverage, w->temperature,
	         w->final_temperature, w->age, w->final_age, w->world_size);
	return r.finish();
}

// The count comes from the map's virtual lookup (Map::scenario_record_slot), as
// the original asks it: the map's method hands it to the game's scenario's
// accessor, which for GOOD and an index of -1 gives resource_count. The
// counts are written where the count is not 0 and the map has them,
// count * 4 bytes (wrapping) whatever their block holds; the reader
// allocates them for the count it reads.
int32_t civ3::Map::write_biq(civ3::GameState& rules_state, CrtFile* file) {
	Map* map = this;
	// The count is in the frame's dword below the entry, which fwrite reads,
	// and the calls below it.

	uint32_t count{};
	biq::RecordWriter w(file);
	count = map->scenario_record(rules_state, biq::Resource::tag, -1, static_cast<void**>(nullptr));
	w.field(reinterpret_cast<int32_t*>(&count), 4);
	if (const uint32_t n = count; n && map->resource_counts)
		w.field(map->resource_counts, n * 4);
	w.fields(map->largest_sea, map->height, map->civ_distance, map->civ_count, map->unknown_160,
	         map->unknown_164, map->width, map->start_locations, map->seed, map->wrap_flags);
	return w.finish();
}

// Its city, building and territory too, which the TILE section's reader
// clears after reading the record; not its unit (0x0c), unknown_06 or
// unknown_21, which the record does not hold.
int32_t civ3::Tile::write_biq(CrtFile* file) {
	Tile* t = this;
	t->version = Tile::current_version;
	biq::RecordWriter w(file);
	w.fields(t->rivers, t->territory, t->resource, t->art, t->old_flags, t->barbarian_tribe, t->city,
	         t->building, t->landmass, t->version, t->victory_location, t->unknown_24, t->flags, t->unknown_34);
	return w.finish();
}

int32_t civ3::Continent::write_biq(CrtFile* file) {
	Continent* l = this;
	biq::RecordWriter w(file);
	w.fields(l->is_land, l->tile_count);
	return w.finish();
}

// The length in the argument's slot, and the calls below the two saved
// registers.
int32_t civ3::WorldCharacteristics::read_biq(CrtFile* file) {
	WorldCharacteristics* w = this;
	biq::RecordReader r(file);
	r.read_length();
	r.fields(w->aridity, w->final_aridity, w->chosen_barbarian_activity, w->barbarian_activity,
	         w->landmass, w->final_landmass, w->ocean_coverage, w->final_ocean_coverage, w->temperature,
	         w->final_temperature, w->age, w->final_age, w->world_size);
	return static_cast<int32_t>(r.finish());
}

void civ3::Map::reset_biq() {
	Map* map = this;
	map->width = 100;
	map->height = 100;
	map->civ_distance = 1;
	map->civ_count = 8;
	map->wrap_flags = 5;
	map->unknown_164 = 0;
	map->seed = 0;
	for (uint32_t i = 0; i < 32; ++i) map->start_locations[i] = -1;
}

// The length is in the argument's slot and the count in the frame's dword
// below the entry, which the original's push of ecx sets to the map's
// address (0x005f41b0): where the file ends inside the count, its bytes the
// file lacks are the address's. The calls are below five saved dwords.
int32_t civ3::Map::read_biq(CrtFile* file) {
	Map* map = this;
	uint32_t count = civ3::globals::map;

	biq::RecordReader r(file);
	r.read_length();
	if (r.field(&count, 4)) {
		const uint32_t n = count;
		if (int32_t* const old = map->resource_counts) {
			crt::operator_delete(old);
			map->resource_counts = nullptr;
		}
		if (n) {
			int32_t* const counts = static_cast<int32_t*>(crt::operator_new(n * 4));
			map->resource_counts = counts;
			std::memset(raw_bytes(counts), 0, n * 4);
		}
	}
	const uint32_t n = count;
	int32_t* const counts = map->resource_counts;
	if (n && counts && r.left() >= n * 4) r.read(counts, n * 4);
	r.fields(map->largest_sea, map->height, map->civ_distance, map->civ_count,
	         map->unknown_160, map->unknown_164, map->width);
	r.field(map->start_locations);
	r.fields(map->seed, map->wrap_flags);
	return static_cast<int32_t>(r.finish());
}

// The length in the file argument's slot, the calls below three saved
// registers.
int32_t civ3::Tile::read_biq(civ3::GameState& rules_state, CrtFile* file, int32_t old_format, bool old_version) {
	Tile* t = this;
	// The reset's type: ocean.
	constexpr uint32_t ocean = 0xd;
	biq::RecordReader r(file);
	r.read_length();
	t->reset(rules_state, ocean);
	const uint32_t reset_terrain = t->flags[Tile::terrain];
	r.fields(t->rivers, t->territory);
	r.fields(t->resource, t->art, t->old_flags);
	r.fields(t->barbarian_tribe, t->city, t->building, t->landmass);
	if (!r.field(t->version) || old_version) t->version = 2;
	r.field(t->victory_location);
	r.field(t->unknown_24);
	r.field(t->flags);
	r.field(t->unknown_34);
	t->upgrade(rules_state, old_format != 0);
	// A map-only BIQ can load its tiles before it inherits the default TERR records.
	const int32_t terrain_count = rules_state.scenario.terrain_count;
	if (!t->has_valid_terrain(terrain_count == 0 ? int32_t{Tile::any} : terrain_count)) {
		t->flags[Tile::terrain] = reset_terrain;
		return -1;
	}
	t->version = int8_t{Tile::current_version};
	return static_cast<int32_t>(r.finish());
}

