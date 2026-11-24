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

#include "civ3/source_literals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/map_records.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/biq/section_writers.h"
#include "civ3/game/biq/writer.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"

namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::elem_size;
using civ3::Field;
using civ3::Frame;
using civ3::Local;
using civ3::Ptr;
using rc::Cpu;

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

// The tags that no record's view has.
constexpr uint32_t version_tag = civ3::fourcc("VER#"), flavors_tag = civ3::fourcc("FLAV"),
                   continents_tag = civ3::fourcc("CONT"), tiles_tag = civ3::fourcc("TILE"),
                   world_characteristics_tag = civ3::fourcc("WCHR"), world_map_tag = civ3::fourcc("WMAP");

// `v` written from the local at `at`, `fwrite(&x, 4, 1, file)`, with the
// call `depth` below the entry.
void put(Cpu& c, uint32_t depth, uint32_t f, Local<uint32_t> slot, uint32_t value) {
	slot = value;
	civ3::direct_at<crt::fwrite>(c, depth, slot.ptr().as<const void>(), 4u, 1u, f);
}

// Read the count and the array pointer again before each record, as the
// section writers do.
template <auto write, class V>
void records(Cpu& c, uint32_t depth, uint32_t f, const Field<int32_t>& count, const Ptr<V>& array) {
	for (int32_t i = 0; i < count; ++i)
		civ3::direct_at<write>(c, depth, array[static_cast<uint32_t>(i)], civ3::gaddr<civ3::CrtFile>(f));
}

constexpr uint32_t section_depth = 4;
Local<uint32_t> tag_slot(const Cpu& c) { return Frame(c).local<uint32_t>(4); }
Local<uint32_t> count_slot(const Cpu& c) { return Frame(c).arg<uint32_t>(0); }

template <auto write, class V>
void section(Cpu& c, uint32_t f, uint32_t tag, const Field<int32_t>& count, const Ptr<V>& array) {
	put(c, section_depth, f, tag_slot(c), tag);
	put(c, section_depth, f, count_slot(c), static_cast<uint32_t>(count.get()));
	records<write>(c, section_depth, f, count, array);
}

template <auto write, class V>
void single(Cpu& c, uint32_t f, uint32_t tag, V object) {
	put(c, section_depth, f, tag_slot(c), tag);
	put(c, section_depth, f, count_slot(c), 1);
	civ3::direct_at<write>(c, section_depth, object, civ3::gaddr<civ3::CrtFile>(f));
}

} // namespace

// ------------------------------------------------------------ the section writers

void civ3::biq::write_cities(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<city::write>(c, file.addr, City::tag, s.city_count(), s.cities());
}

void civ3::biq::write_colonies(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<colony::write>(c, file.addr, Colony::tag, s.colony_count(), s.colonies());
}

void civ3::biq::write_leaders(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<leader::write>(c, file.addr, Leader::tag, s.leader_count(), s.leaders());
}

void civ3::biq::write_civilizations(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<civilization::write>(c, file.addr, Civilization::tag, s.civilization_count(), s.civilizations());
}

void civ3::biq::write_start_locations(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<start_location::write>(c, file.addr, StartLocation::tag, s.start_location_count(), s.start_locations());
}

void civ3::biq::write_techs(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<tech::write>(c, file.addr, Tech::tag, s.tech_count(), s.techs());
}

void civ3::biq::write_terrains(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<terrain::write>(c, file.addr, Terrain::tag, s.terrain_count(), s.terrains());
}

void civ3::biq::write_worker_jobs(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<worker_job::write>(c, file.addr, WorkerJob::tag, s.worker_job_count(), s.worker_jobs());
}

void civ3::biq::write_units(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<unit::write>(c, file.addr, Unit::tag, s.unit_count(), s.units());
}

void civ3::biq::write_world_sizes(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	section<world_size::write>(c, file.addr, WorldSize::tag, s.world_size_count(), s.world_sizes());
}

void civ3::biq::write_game_setup(Cpu& c, Scenario s, gaddr<CrtFile> file) {
	single<game_setup::write>(c, file.addr, GameSetup::tag, s.game_setup());
}

void civ3::biq::write_world_characteristics(Cpu& c, Scenario, gaddr<CrtFile> file) {
	single<world_characteristics::write>(c, file.addr, world_characteristics_tag, the_map(c).world());
}

void civ3::biq::write_world_map(Cpu& c, Scenario, gaddr<CrtFile> file) {
	single<world_map::write>(c, file.addr, world_map_tag, the_map(c));
}

// The tiles by their index, as the map gives them (map::tile), as many as
// its tile_count, unsigned.
void civ3::biq::write_tiles(Cpu& c, Scenario, gaddr<CrtFile> file) {
	const uint32_t f = file.addr;
	const Map map = the_map(c);
	put(c, section_depth, f, tag_slot(c), tiles_tag);
	put(c, section_depth, f, count_slot(c), map.tile_count());
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		direct_at<tile::write>(c, section_depth, direct_at<map::tile>(c, section_depth, map, i), file);
}

void civ3::biq::write_continents(Cpu& c, Scenario, gaddr<CrtFile> file) {
	const uint32_t f = file.addr;
	const Map map = the_map(c);
	put(c, section_depth, f, tag_slot(c), continents_tag);
	put(c, section_depth, f, count_slot(c), static_cast<uint32_t>(continent_count(map)));
	for (int32_t i = 0; i < continent_count(map); ++i)
		direct_at<continent::write>(c, section_depth, map.continents()[static_cast<uint32_t>(i)], file);
}

// ------------------------------------------------------------ VER#

// A record's shape (writer.h), its length in the file's slot.
int32_t civ3::biq::write_version(Cpu& c, BiqVersion version, gaddr<CrtFile> file) {
	RecordWriter w(c, file);
	w.fields(version.unknown_4(), version.unknown_8(), version.major(), version.minor(), version.description(),
	         version.title());
	return w.finish();
}

// ------------------------------------------------------------ the writer

int32_t civ3::biq::write_file(Cpu& c, Scenario s, gaddr<const char> path, gaddr<uint32_t> mask) {
	// The magic goes to the path's slot; VER#'s tag and count, then each
	// section's count and tag, to the two dwords of the frame below the
	// entry, and the calls below those.
	constexpr uint32_t depth = 8;
	constexpr int32_t cannot_open = 6;
	const Frame frame(c);
	const Local<uint32_t> magic = frame.arg<uint32_t>(0);
	const Local<uint32_t> low = frame.local<uint32_t>(8), high = frame.local<uint32_t>(4);
	const Bytes request(c, mask);
	const auto wanted = [&](uint32_t word, uint32_t bits) {
		return (request.at<uint32_t>(4 * word).get() & bits) != 0;
	};
	// Without LEAD records or a human player, no LEAD section.
	if (s.leader_count() <= 0 || s.first_human_player() < 0)
		request.at<uint32_t>(8) &= ~uint32_t{2};
	const uint32_t f = direct_at<crt::fopen>(c, depth, path, ::civ3::source_literals::str_wb.ptr().addr).addr;
	if (!f) return cannot_open;
	put(c, depth, f, magic, Scenario::magic_bicq);
	put(c, depth, f, low, version_tag);
	put(c, depth, f, high, 1);
	const BiqVersion version = s.version();
	version.major() = 12;
	version.minor() = 8;
	direct_at<write_version>(c, depth, version, gaddr<CrtFile>(f));
	// The sections the writer writes itself: the tag, the count and each
	// record.
	const auto inline_section = [&]<auto write, class V>(uint32_t word, uint32_t bits, uint32_t tag,
	                                                    const Field<int32_t>& count, const Ptr<V>& array) {
		if (!wanted(word, bits)) return;
		put(c, depth, f, high, tag);
		put(c, depth, f, low, static_cast<uint32_t>(count.get()));
		records<write>(c, depth, f, count, array);
	};
	inline_section.operator()<building::write>(0, 1, Building::tag, s.building_count(), s.buildings());
	inline_section.operator()<citizen::write>(0, 2, Citizen::tag, s.citizen_count(), s.citizens());
	inline_section.operator()<culture::write>(0, 4, Culture::tag, s.culture_count(), s.cultures());
	inline_section.operator()<difficulty::write>(0, 8, Difficulty::tag, s.difficulty_count(), s.difficulties());
	inline_section.operator()<era::write>(0, 0x10, Era::tag, s.era_count(), s.eras());
	inline_section.operator()<espionage::write>(0, 0x20, Espionage::tag, s.espionage_count(), s.espionage());
	inline_section.operator()<experience::write>(0, 0x40, Experience::tag, s.experience_count(), s.experience());
	if (wanted(0, 0x10000)) {
		// FLAV's object writes its count and records itself.
		put(c, depth, f, high, flavors_tag);
		direct_at<flavors::write>(c, depth, *s.flavors(), gaddr<CrtFile>(f));
	}
	inline_section.operator()<resource::write>(0, 0x80, Resource::tag, s.resource_count(), s.resources());
	inline_section.operator()<government::write>(0, 0x100, Government::tag, s.government_count(), s.governments());
	if (wanted(0, 0x200)) {
		put(c, depth, f, high, Rules::tag);
		put(c, depth, f, low, 1);
		direct_at<rules::write>(c, depth, s.rules(), gaddr<CrtFile>(f));
	}
	inline_section.operator()<unit_type::write>(0, 0x400, UnitType::tag, s.unit_type_count(), s.unit_types());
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
