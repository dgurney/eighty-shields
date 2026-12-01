// The scenario file written (civ3/include/civ3/game/biq/scenario_file.h,
// section_writers.h).
//
// The writer opens the file with fopen's "wb" and writes "BICQ", VER# and
// the sections that its request mask has, in a fixed order: BLDG to WSIZ
// (the rules, FLAV among them), the map's WCHR, WMAP, TILE and CONT, then
// SLOC, CITY, UNIT and CLNY, then GAME and LEAD. A section is its tag and
// its count, `fwrite(&x, 4, 1, file)` each, then each record by the
// record's write (writer.h), called directly, with the count and the array
// read again before each record. The writer writes the sections of BLDG to
// PRTO, FLAV and RULE itself, as the original inlines them, and has the
// section writers write the others; then it flushes the file, takes its
// length for biq_size and closes it.
//
// The tags and counts go to the locals whose addresses fwrite gets, where
// the originals' frames have them: the writer's magic in its path's slot,
// VER#'s length in its file's slot, and a section writer's count in its
// file's slot. The calls go below them. The original's debug output (the version
// saved, a file it cannot open) is to the empty logger (0x005f9920),
// which is not called.

#include <functional>
#include "civ3/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/biq/section_writers.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/map.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::CrtFile;
// The tags that no record's view has.
constexpr uint32_t version_tag = civ3::fourcc("VER#"), flavors_tag = civ3::fourcc("FLAV"),
                   continents_tag = civ3::fourcc("CONT"), tiles_tag = civ3::fourcc("TILE"),
                   world_characteristics_tag = civ3::fourcc("WCHR"), world_map_tag = civ3::fourcc("WMAP");

void put(CrtFile* file, uint32_t value) {
	crt::fwrite(civ3::pointer_from_host<const uint32_t>(&value), 4u, 1u, file);
}

// Read the count and the array pointer again before each record, as the
// section writers do.
template <auto write, class V>
void records(CrtFile* f, const int32_t& count, V* const& array) {
	for (int32_t i = 0; i < count; ++i)
		std::invoke(write, &array[i], static_cast<civ3::CrtFile*>(f));
}

template <auto write, class V>
void section(CrtFile* f, uint32_t tag, int32_t& count, V* const& array) {
	put(f, tag);
	put(f, static_cast<uint32_t>(count));
	records<write>(f, count, array);
}

template <auto write, class V, class... Args>
void single(CrtFile* f, uint32_t tag, V* object, Args&... args) {
	put(f, tag);
	put(f, 1);
	std::invoke(write, object, args..., static_cast<civ3::CrtFile*>(f));
}

} // namespace

// ------------------------------------------------------------ the section writers

void civ3::Scenario::write_cities(CrtFile* file) {
	Scenario* s = this;
	section<&biq::City::write>(file, biq::City::tag, s->city_count, s->cities);
}

void civ3::Scenario::write_colonies(CrtFile* file) {
	Scenario* s = this;
	section<&biq::Colony::write>(file, biq::Colony::tag, s->colony_count, s->colonies);
}

void civ3::Scenario::write_leaders(CrtFile* file) {
	Scenario* s = this;
	section<&biq::Leader::write>(file, biq::Leader::tag, s->leader_count, s->leaders);
}

void civ3::Scenario::write_civilizations(CrtFile* file) {
	Scenario* s = this;
	section<&biq::Civilization::write>(file, biq::Civilization::tag, s->civilization_count, s->civilizations);
}

void civ3::Scenario::write_start_locations(CrtFile* file) {
	Scenario* s = this;
	section<&biq::StartLocation::write>(file, biq::StartLocation::tag, s->start_location_count, s->start_locations);
}

void civ3::Scenario::write_techs(CrtFile* file) {
	Scenario* s = this;
	section<&biq::Tech::write>(file, biq::Tech::tag, s->tech_count, s->techs);
}

void civ3::Scenario::write_terrains(CrtFile* file) {
	Scenario* s = this;
	section<&biq::Terrain::write>(file, biq::Terrain::tag, s->terrain_count, s->terrains);
}

void civ3::Scenario::write_worker_jobs(CrtFile* file) {
	Scenario* s = this;
	section<&biq::WorkerJob::write>(file, biq::WorkerJob::tag, s->worker_job_count, s->worker_jobs);
}

void civ3::Scenario::write_units(CrtFile* file) {
	Scenario* s = this;
	section<&biq::Unit::write>(file, biq::Unit::tag, s->unit_count, s->units);
}

void civ3::Scenario::write_world_sizes(CrtFile* file) {
	Scenario* s = this;
	section<&biq::WorldSize::write>(file, biq::WorldSize::tag, s->world_size_count, s->world_sizes);
}

void civ3::Scenario::write_game_setup(CrtFile* file) {
	Scenario* s = this;
	single<&biq::GameSetup::write>(file, biq::GameSetup::tag, &s->game_setup);
}

void civ3::Scenario::write_world_characteristics(civ3::GameState& rules_state, CrtFile* file) {
	single<&WorldCharacteristics::write_biq>(file, world_characteristics_tag, &rules_state.scenario.map.world);
}

void civ3::Scenario::write_world_map(civ3::GameState& rules_state, CrtFile* file) {
	single<&Map::write_biq>(file, world_map_tag, &rules_state.scenario.map, rules_state);
}

// The tiles by their index, as the map gives them (map::tile), as many as
// its tile_count, unsigned.
void civ3::Scenario::write_tiles(civ3::GameState& rules_state, CrtFile* file) {
	CrtFile* const f = file;
	Map* map = &rules_state.scenario.map;
	put(f, tiles_tag);
	put(f, map->tile_count);
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i)
		map->tile(rules_state, i)->write_biq(file);
}

void civ3::Scenario::write_continents(civ3::GameState& rules_state, CrtFile* file) {
	CrtFile* const f = file;
	Map* map = &rules_state.scenario.map;
	put(f, continents_tag);
	put(f, static_cast<uint32_t>(map->continent_count()));
	for (int32_t i = 0; i < map->continent_count(); ++i)
		map->continents[i].write_biq(file);
}

// ------------------------------------------------------------ VER#

// A record's shape (writer.h), its length in the file's slot.
int32_t civ3::BiqVersion::write(CrtFile* file) {
	BiqVersion* version = this;
	biq::RecordWriter w(file);
	w.fields(version->unknown_4, version->unknown_8, version->major, version->minor, version->description,
	         version->title);
	return w.finish();
}

// ------------------------------------------------------------ the writer

int32_t civ3::Scenario::write_file(civ3::GameState& rules_state, const char* path, uint32_t* mask) {
	Scenario* s = this;
	constexpr int32_t cannot_open = 6;
	auto&& request = mask;
	const auto wanted = [&](uint32_t word, uint32_t bits) {
		return (request[static_cast<int32_t>(word)] & bits) != 0;
	};
	// Without LEAD records or a human player, no LEAD section.
	if (s->leader_count <= 0 || s->first_human_player < 0)
		request[2] &= ~uint32_t{2};
	civ3::CrtFile* const f = crt::fopen(path, ::civ3::source_literals::str_wb.ptr());
	if (!f) return cannot_open;
	put(f, Scenario::magic_bicq);
	put(f, version_tag);
	put(f, 1);
	BiqVersion* version = &s->version;
	version->major = 12;
	version->minor = 8;
	version->BiqVersion::write(static_cast<CrtFile*>(f));
	// The sections the writer writes itself: the tag, the count and each
	// record.
	const auto inline_section = [&]<auto write, class V>(uint32_t word, uint32_t bits, uint32_t tag,
	                                                    const int32_t& count, V* const& array) {
		if (!wanted(word, bits)) return;
		put(f, tag);
		put(f, static_cast<uint32_t>(count));
		records<write>(f, count, array);
	};
	inline_section.operator()<&biq::Building::write>(0, 1, biq::Building::tag, s->building_count, s->buildings);
	inline_section.operator()<&biq::Citizen::write>(0, 2, biq::Citizen::tag, s->citizen_count, s->citizens);
	inline_section.operator()<&biq::Culture::write>(0, 4, biq::Culture::tag, s->culture_count, s->cultures);
	inline_section.operator()<&biq::Difficulty::write>(0, 8, biq::Difficulty::tag, s->difficulty_count, s->difficulties);
	inline_section.operator()<&biq::Era::write>(0, 0x10, biq::Era::tag, s->era_count, s->eras);
	inline_section.operator()<&biq::Espionage::write>(0, 0x20, biq::Espionage::tag, s->espionage_count, s->espionage);
	inline_section.operator()<&biq::Experience::write>(0, 0x40, biq::Experience::tag, s->experience_count, s->experience);
	if (wanted(0, 0x10000)) {
		// FLAV's object writes its count and records itself.
		put(f, flavors_tag);
		s->flavors->write(static_cast<CrtFile*>(f));
	}
	inline_section.operator()<&biq::Resource::write>(0, 0x80, biq::Resource::tag, s->resource_count, s->resources);
	inline_section.operator()<&biq::Government::write>(0, 0x100, biq::Government::tag, s->government_count, s->governments);
	if (wanted(0, 0x200)) {
		put(f, biq::Rules::tag);
		put(f, 1);
		s->rules.write(static_cast<CrtFile*>(f));
	}
	inline_section.operator()<&biq::UnitType::write>(0, 0x400, biq::UnitType::tag, s->unit_type_count, s->unit_types);
	// The others by their writers, in this order.
	CrtFile* const file(f);
	if (wanted(0, 0x800)) s->write_civilizations(file);
	if (wanted(0, 0x1000)) s->write_techs(file);
	if (wanted(0, 0x4000)) s->write_worker_jobs(file);
	if (wanted(0, 0x2000)) s->write_terrains(file);
	if (wanted(0, 0x8000)) s->write_world_sizes(file);
	if (wanted(1, 0x80)) s->write_world_characteristics(rules_state, file);
	if (wanted(1, 0x10)) s->write_world_map(rules_state, file);
	if (wanted(1, 0x40)) s->write_tiles(rules_state, file);
	if (wanted(1, 0x20)) s->write_continents(rules_state, file);
	if (wanted(1, 4)) s->write_start_locations(file);
	if (wanted(1, 1)) s->write_cities(file);
	if (wanted(1, 8)) s->write_units(file);
	if (wanted(1, 2)) s->write_colonies(file);
	if (wanted(2, 1)) s->write_game_setup(file);
	if (wanted(2, 2)) s->write_leaders(file);
	crt::fflush(file);
	s->biq_size = static_cast<uint32_t>(crt::ftell(file));
	crt::fclose(file);
	return 0;
}

