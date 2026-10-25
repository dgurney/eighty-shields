// The scenario file written (civ3/include/civ3/game/biq/scenario_file.h,
// section_writers.h, docs/re/bic.md, "Loading and writing").
//
// The writer opens the file with fopen's "wb" and writes "BICQ", VER# and
// the sections that its request mask has, in a fixed order: BLDG to WSIZ
// (the rules, FLAV among them), the map's WCHR, WMAP, TILE and CONT, then
// SLOC, CITY, UNIT and CLNY, then GAME and LEAD. A section is its tag and
// its count, `fwrite(&x, 4, 1, file)` each, then each record by the
// record's write, which stays recompiled (#162's), with the count and the
// array read again before each record. The writer writes the sections of
// BLDG to PRTO, FLAV and RULE itself, as the original inlines them, and has
// the section writers write the others; then it flushes the file, takes its
// length for biq_size and closes it.
//
// The tags and counts go to the locals whose addresses fwrite gets, where
// the originals' frames have them: the writer's magic in its path's slot,
// VER#'s length in its file's slot, and a section writer's count in its
// file's slot. The calls go below them. The code is the same in both
// releases but for scheduling. The original's debug output (the version
// saved, a file it cannot open) is to the empty logger (0x00403a40 /
// 0x005f9920), which is not called.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/biq/section_writers.h"
#include "civ3/game/map.h"
#include "civ3/override.h"

#include <utility>

CIV3_RECOMPILED(biq_building_write);
CIV3_RECOMPILED(biq_citizen_write);
CIV3_RECOMPILED(biq_culture_write);
CIV3_RECOMPILED(biq_difficulty_write);
CIV3_RECOMPILED(biq_era_write);
CIV3_RECOMPILED(biq_espionage_write);
CIV3_RECOMPILED(biq_experience_write);
CIV3_RECOMPILED(flavors_write);
CIV3_RECOMPILED(resource_write);
CIV3_RECOMPILED(biq_government_write);
CIV3_RECOMPILED(biq_rules_write);
CIV3_RECOMPILED(unit_type_write);
CIV3_RECOMPILED(biq_city_write);
CIV3_RECOMPILED(biq_colony_write);
CIV3_RECOMPILED(biq_leader_write);
CIV3_RECOMPILED(biq_civilization_write);
CIV3_RECOMPILED(biq_start_location_write);
CIV3_RECOMPILED(biq_tech_write);
CIV3_RECOMPILED(terrain_write);
CIV3_RECOMPILED(biq_worker_job_write);
CIV3_RECOMPILED(biq_unit_write);
CIV3_RECOMPILED(biq_world_size_write);
CIV3_RECOMPILED(biq_game_setup_write);
CIV3_RECOMPILED(world_characteristics_write);
CIV3_RECOMPILED(world_map_write);
CIV3_RECOMPILED(tile_write_biq);
CIV3_RECOMPILED(continent_write);

namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::elem_size;
using civ3::Field;
using rc::Cpu;

void wr32(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The records' sizes, as the originals step through the arrays.
static_assert(elem_size<biq::Building> == 0x110 && elem_size<biq::Citizen> == 0x80 &&
              elem_size<biq::Culture> == 0x5c && elem_size<biq::Difficulty> == 0x7c && elem_size<biq::Era> == 0x10c &&
              elem_size<biq::Espionage> == 0xec && elem_size<biq::Experience> == 0x2c &&
              elem_size<biq::Resource> == 0x5c && elem_size<biq::Government> == 0x1e8 &&
              elem_size<biq::UnitType> == 0x138);
static_assert(elem_size<biq::City> == 0x48 && elem_size<biq::Colony> == 0x14 && elem_size<biq::Leader> == 0x6c &&
              elem_size<biq::Civilization> == 0x974 && elem_size<biq::StartLocation> == 0x10 &&
              elem_size<biq::Tech> == 0x74 && elem_size<biq::Terrain> == 0xf0 && elem_size<biq::WorkerJob> == 0x74 &&
              elem_size<biq::Unit> == 0x7c && elem_size<biq::WorldSize> == 0x54 &&
              elem_size<civ3::Continent> == 0x28);

constexpr int32_t seek_set = 0;

// The tags that no record's view has.
constexpr uint32_t version_tag = civ3::fourcc("VER#"), flavors_tag = civ3::fourcc("FLAV"),
                   continents_tag = civ3::fourcc("CONT"), tiles_tag = civ3::fourcc("TILE"),
                   world_characteristics_tag = civ3::fourcc("WCHR"), world_map_tag = civ3::fourcc("WMAP");

// `v` written from the local at `at`, `fwrite(&x, 4, 1, file)`, with the
// call `depth` below the entry.
void put(Cpu& c, uint32_t depth, uint32_t f, uint32_t at, uint32_t v) {
	wr32(c, at, v);
	civ3::direct_at<crt::fwrite>(c, depth, at, 4u, 1u, f);
}

// The records of a section, each by `write` (thiscall (file)), `count` of
// `size` bytes from the array whose pointer is at `array`, both read again
// before each.
void records(Cpu& c, uint32_t depth, uint32_t f, const Field<int32_t>& count, uint32_t array, uint32_t size,
             rc::HostFn write) {
	for (int32_t i = 0; i < count; ++i)
		civ3::method_at(c, depth, write, rc::rd32(c.mem, array) + static_cast<uint32_t>(i) * size, {f});
}

// A section writer's tag goes to its frame and its count to the file's
// slot, which the original no longer reads; the calls go below the tag.
constexpr uint32_t section_depth = 4;
uint32_t tag_at(const Cpu& c) { return c.esp - 4; }
uint32_t count_at(const Cpu& c) { return c.esp + 4; }

// A section of the scenario's records.
void section(Cpu& c, uint32_t f, uint32_t tag, const Field<int32_t>& count, uint32_t array, uint32_t size,
             rc::HostFn write) {
	put(c, section_depth, f, tag_at(c), tag);
	put(c, section_depth, f, count_at(c), static_cast<uint32_t>(count.get()));
	records(c, section_depth, f, count, array, size, write);
}

// A section of one record, `write` on `object`.
void single(Cpu& c, uint32_t f, uint32_t tag, uint32_t object, rc::HostFn write) {
	put(c, section_depth, f, tag_at(c), tag);
	put(c, section_depth, f, count_at(c), 1);
	civ3::method_at(c, section_depth, write, object, {f});
}

} // namespace

// ------------------------------------------------------------ the section writers

void civ3::biq::write_cities(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, City::tag, s.city_count(), s.cities().addr, elem_size<City>, civ3_biq_city_write);
}

void civ3::biq::write_colonies(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, Colony::tag, s.colony_count(), s.colonies().addr, elem_size<Colony>, civ3_biq_colony_write);
}

void civ3::biq::write_leaders(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, Leader::tag, s.leader_count(), s.leaders().addr, elem_size<Leader>, civ3_biq_leader_write);
}

void civ3::biq::write_civilizations(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, Civilization::tag, s.civilization_count(), s.civilizations().addr,
	        elem_size<Civilization>, civ3_biq_civilization_write);
}

void civ3::biq::write_start_locations(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, StartLocation::tag, s.start_location_count(), s.start_locations().addr,
	        elem_size<StartLocation>, civ3_biq_start_location_write);
}

void civ3::biq::write_techs(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, Tech::tag, s.tech_count(), s.techs().addr, elem_size<Tech>, civ3_biq_tech_write);
}

void civ3::biq::write_terrains(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, Terrain::tag, s.terrain_count(), s.terrains().addr, elem_size<Terrain>, civ3_terrain_write);
}

void civ3::biq::write_worker_jobs(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, WorkerJob::tag, s.worker_job_count(), s.worker_jobs().addr, elem_size<WorkerJob>,
	        civ3_biq_worker_job_write);
}

void civ3::biq::write_units(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, Unit::tag, s.unit_count(), s.units().addr, elem_size<Unit>, civ3_biq_unit_write);
}

void civ3::biq::write_world_sizes(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section(c, file.addr, WorldSize::tag, s.world_size_count(), s.world_sizes().addr, elem_size<WorldSize>,
	        civ3_biq_world_size_write);
}

void civ3::biq::write_game_setup(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	single(c, file.addr, GameSetup::tag, s.game_setup().addr, civ3_biq_game_setup_write);
}

void civ3::biq::write_world_characteristics(Cpu& c, Scenario, gaddr<CrtFile> file) {
	single(c, file.addr, world_characteristics_tag, the_map(c).aridity().addr, civ3_world_characteristics_write);
}

void civ3::biq::write_world_map(Cpu& c, Scenario, gaddr<CrtFile> file) {
	single(c, file.addr, world_map_tag, the_map(c).addr, civ3_world_map_write);
}

// The tiles by their index, as the map gives them (map::tile), as many as
// its tile_count, unsigned.
void civ3::biq::write_tiles(Cpu& c, Scenario, gaddr<CrtFile> file) {
	const uint32_t f = file.addr;
	const Map map = the_map(c);
	put(c, section_depth, f, tag_at(c), tiles_tag);
	put(c, section_depth, f, count_at(c), map.tile_count());
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		method_at(c, section_depth, civ3_tile_write_biq, direct_at<map::tile>(c, section_depth, map, i).addr, {f});
}

void civ3::biq::write_continents(Cpu& c, Scenario, gaddr<CrtFile> file) {
	const uint32_t f = file.addr;
	const Map map = the_map(c);
	put(c, section_depth, f, tag_at(c), continents_tag);
	put(c, section_depth, f, count_at(c), static_cast<uint32_t>(continent_count(map)));
	for (int32_t i = 0; i < continent_count(map); ++i)
		method_at(c, section_depth, civ3_continent_write, map.continents()[static_cast<uint32_t>(i)].addr, {f});
}

// ------------------------------------------------------------ VER#

void civ3::biq::write_version(Cpu& c, BiqVersion version, gaddr<CrtFile> file) {
	// The length goes to the file's slot, first as 0 and then, back at its
	// place, as the bytes written after it.
	const uint32_t length = c.esp + 4;
	const int32_t start = direct<crt::ftell>(c, file);
	wr32(c, length, 0);
	direct<crt::fwrite>(c, length, 4u, 1u, file);
	uint32_t written = 0;
	for (const auto& [field, size] : {std::pair{version.unknown_4().addr, 4u}, {version.unknown_8().addr, 4u},
	                                  {version.major().addr, 4u}, {version.minor().addr, 4u},
	                                  {version.description().addr, uint32_t{sizeof(BiqVersionLayout::description)}},
	                                  {version.title().addr, uint32_t{sizeof(BiqVersionLayout::title)}}})
		written += direct<crt::fwrite>(c, field, 1u, size, file);
	const int32_t end = direct<crt::ftell>(c, file);
	direct<crt::fseek>(c, file, start, seek_set);
	wr32(c, length, written);
	direct<crt::fwrite>(c, length, 4u, 1u, file);
	direct<crt::fseek>(c, file, end, seek_set);
}

// ------------------------------------------------------------ the writer

int32_t civ3::biq::write_file(Cpu& c, Scenario s, gaddr<const char> path, gaddr<uint32_t> mask) {
	// The magic goes to the path's slot; VER#'s tag and count, then each
	// section's count and tag, to the two dwords of the frame below the
	// entry, and the calls below those.
	constexpr uint32_t depth = 8;
	constexpr int32_t cannot_open = 6;
	const uint32_t magic_at = c.esp + 4, low = c.esp - 8, high = c.esp - 4;
	const auto wanted = [&](uint32_t word, uint32_t bits) {
		return (rc::rd32(c.mem, mask.addr + 4 * word) & bits) != 0;
	};
	// Without LEAD records or a human player, no LEAD section.
	if (s.leader_count() <= 0 || s.first_human_player() < 0)
		wr32(c, mask.addr + 8, rc::rd32(c.mem, mask.addr + 8) & ~uint32_t{2});
	const uint32_t f = direct_at<crt::fopen>(c, depth, path, globals::str_wb).addr;
	if (!f) return cannot_open;
	put(c, depth, f, magic_at, Scenario::magic_bicq);
	put(c, depth, f, low, version_tag);
	put(c, depth, f, high, 1);
	const BiqVersion version = s.version();
	version.major() = 12;
	version.minor() = 8;
	direct_at<write_version>(c, depth, version, gaddr<CrtFile>(f));
	// The sections the writer writes itself: the tag, the count and each
	// record.
	const auto inline_section = [&](uint32_t word, uint32_t bits, uint32_t tag, const Field<int32_t>& count,
	                                uint32_t array, uint32_t size, rc::HostFn write) {
		if (!wanted(word, bits)) return;
		put(c, depth, f, high, tag);
		put(c, depth, f, low, static_cast<uint32_t>(count.get()));
		records(c, depth, f, count, array, size, write);
	};
	inline_section(0, 1, Building::tag, s.building_count(), s.buildings().addr, elem_size<Building>,
	               civ3_biq_building_write);
	inline_section(0, 2, Citizen::tag, s.citizen_count(), s.citizens().addr, elem_size<Citizen>,
	               civ3_biq_citizen_write);
	inline_section(0, 4, Culture::tag, s.culture_count(), s.cultures().addr, elem_size<Culture>,
	               civ3_biq_culture_write);
	inline_section(0, 8, Difficulty::tag, s.difficulty_count(), s.difficulties().addr, elem_size<Difficulty>,
	               civ3_biq_difficulty_write);
	inline_section(0, 0x10, Era::tag, s.era_count(), s.eras().addr, elem_size<Era>, civ3_biq_era_write);
	inline_section(0, 0x20, Espionage::tag, s.espionage_count(), s.espionage().addr, elem_size<Espionage>,
	               civ3_biq_espionage_write);
	inline_section(0, 0x40, Experience::tag, s.experience_count(), s.experience().addr, elem_size<Experience>,
	               civ3_biq_experience_write);
	if (wanted(0, 0x10000)) {
		// FLAV's object writes its count and records itself.
		put(c, depth, f, high, flavors_tag);
		method_at(c, depth, civ3_flavors_write, s.flavors(), {f});
	}
	inline_section(0, 0x80, Resource::tag, s.resource_count(), s.resources().addr, elem_size<Resource>,
	               civ3_resource_write);
	inline_section(0, 0x100, Government::tag, s.government_count(), s.governments().addr, elem_size<Government>,
	               civ3_biq_government_write);
	if (wanted(0, 0x200)) {
		put(c, depth, f, high, Rules::tag);
		put(c, depth, f, low, 1);
		method_at(c, depth, civ3_biq_rules_write, s.rules().addr, {f});
	}
	inline_section(0, 0x400, UnitType::tag, s.unit_type_count(), s.unit_types().addr, elem_size<UnitType>,
	               civ3_unit_type_write);
	// The others by their writers, in this order.
	const gaddr<CrtFile> file(f);
	if (wanted(0, 0x800)) direct_at<write_civilizations>(c, depth, s, file);
	if (wanted(0, 0x1000)) direct_at<write_techs>(c, depth, s, file);
	if (wanted(0, 0x4000)) direct_at<write_worker_jobs>(c, depth, s, file);
	if (wanted(0, 0x2000)) direct_at<write_terrains>(c, depth, s, file);
	if (wanted(0, 0x8000)) direct_at<write_world_sizes>(c, depth, s, file);
	if (wanted(1, 0x80)) direct_at<write_world_characteristics>(c, depth, s, file);
	if (wanted(1, 0x10)) direct_at<write_world_map>(c, depth, s, file);
	if (wanted(1, 0x40)) direct_at<write_tiles>(c, depth, s, file);
	if (wanted(1, 0x20)) direct_at<write_continents>(c, depth, s, file);
	if (wanted(1, 4)) direct_at<write_start_locations>(c, depth, s, file);
	if (wanted(1, 1)) direct_at<write_cities>(c, depth, s, file);
	if (wanted(1, 8)) direct_at<write_units>(c, depth, s, file);
	if (wanted(1, 2)) direct_at<write_colonies>(c, depth, s, file);
	if (wanted(2, 1)) direct_at<write_game_setup>(c, depth, s, file);
	if (wanted(2, 2)) direct_at<write_leaders>(c, depth, s, file);
	direct_at<crt::fflush>(c, depth, file);
	s.biq_size() = static_cast<uint32_t>(direct_at<crt::ftell>(c, depth, file));
	direct_at<crt::fclose>(c, depth, file);
	return 0;
}

CIV3_ADAPTER(scenario_write_file, civ3::biq::write_file);
CIV3_ADAPTER(biq_version_write, civ3::biq::write_version);
CIV3_ADAPTER(scenario_write_cities, civ3::biq::write_cities);
CIV3_ADAPTER(scenario_write_colonies, civ3::biq::write_colonies);
CIV3_ADAPTER(scenario_write_leaders, civ3::biq::write_leaders);
CIV3_ADAPTER(scenario_write_civilizations, civ3::biq::write_civilizations);
CIV3_ADAPTER(scenario_write_start_locations, civ3::biq::write_start_locations);
CIV3_ADAPTER(scenario_write_techs, civ3::biq::write_techs);
CIV3_ADAPTER(scenario_write_terrains, civ3::biq::write_terrains);
CIV3_ADAPTER(scenario_write_worker_jobs, civ3::biq::write_worker_jobs);
CIV3_ADAPTER(scenario_write_units, civ3::biq::write_units);
CIV3_ADAPTER(scenario_write_world_sizes, civ3::biq::write_world_sizes);
CIV3_ADAPTER(scenario_write_game_setup, civ3::biq::write_game_setup);
CIV3_ADAPTER(scenario_write_world_characteristics, civ3::biq::write_world_characteristics);
CIV3_ADAPTER(scenario_write_world_map, civ3::biq::write_world_map);
CIV3_ADAPTER(scenario_write_tiles, civ3::biq::write_tiles);
CIV3_ADAPTER(scenario_write_continents, civ3::biq::write_continents);
