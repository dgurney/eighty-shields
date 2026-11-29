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
#include "civ3/game/state.h"

namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::CrtFile;
using civ3::elem_size;
using civ3::gaddr;
using civ3::Field;
using civ3::Local;
using civ3::Ptr;
// The tags that no record's view has.
constexpr uint32_t version_tag = civ3::fourcc("VER#"), flavors_tag = civ3::fourcc("FLAV"),
                   continents_tag = civ3::fourcc("CONT"), tiles_tag = civ3::fourcc("TILE"),
                   world_characteristics_tag = civ3::fourcc("WCHR"), world_map_tag = civ3::fourcc("WMAP");

void put(gaddr<CrtFile> file, uint32_t value) {
	crt::fwrite(civ3::pointer_from_host<const uint32_t>(&value), 4u, 1u, file);
}

// Read the count and the array pointer again before each record, as the
// section writers do.
template <auto write, class V>
void records(gaddr<CrtFile> f, const Field<int32_t>& count, const Ptr<V>& array) {
	for (int32_t i = 0; i < count; ++i)
		write(array[static_cast<uint32_t>(i)], civ3::gaddr<civ3::CrtFile>(f));
}

template <auto write, class V>
void section(gaddr<CrtFile> f, uint32_t tag, const Field<int32_t>& count, const Ptr<V>& array) {
	put(f, tag);
	put(f, static_cast<uint32_t>(count.get()));
	records<write>(f, count, array);
}

template <auto write, class V>
void single(gaddr<CrtFile> f, uint32_t tag, V object) {
	put(f, tag);
	put(f, 1);
	write(object, civ3::gaddr<civ3::CrtFile>(f));
}

} // namespace

// ------------------------------------------------------------ the section writers

void civ3::biq::write_cities(Scenario s, gaddr<CrtFile> file) {
	section<city::write>(file, City::tag, s.city_count(), s.cities());
}

void civ3::biq::write_colonies(Scenario s, gaddr<CrtFile> file) {
	section<colony::write>(file, Colony::tag, s.colony_count(), s.colonies());
}

void civ3::biq::write_leaders(Scenario s, gaddr<CrtFile> file) {
	section<leader::write>(file, Leader::tag, s.leader_count(), s.leaders());
}

void civ3::biq::write_civilizations(Scenario s, gaddr<CrtFile> file) {
	section<civilization::write>(file, Civilization::tag, s.civilization_count(), s.civilizations());
}

void civ3::biq::write_start_locations(Scenario s, gaddr<CrtFile> file) {
	section<start_location::write>(file, StartLocation::tag, s.start_location_count(), s.start_locations());
}

void civ3::biq::write_techs(Scenario s, gaddr<CrtFile> file) {
	section<tech::write>(file, Tech::tag, s.tech_count(), s.techs());
}

void civ3::biq::write_terrains(Scenario s, gaddr<CrtFile> file) {
	section<terrain::write>(file, Terrain::tag, s.terrain_count(), s.terrains());
}

void civ3::biq::write_worker_jobs(Scenario s, gaddr<CrtFile> file) {
	section<worker_job::write>(file, WorkerJob::tag, s.worker_job_count(), s.worker_jobs());
}

void civ3::biq::write_units(Scenario s, gaddr<CrtFile> file) {
	section<unit::write>(file, Unit::tag, s.unit_count(), s.units());
}

void civ3::biq::write_world_sizes(Scenario s, gaddr<CrtFile> file) {
	section<world_size::write>(file, WorldSize::tag, s.world_size_count(), s.world_sizes());
}

void civ3::biq::write_game_setup(Scenario s, gaddr<CrtFile> file) {
	single<game_setup::write>(file, GameSetup::tag, s.game_setup());
}

void civ3::biq::write_world_characteristics(Scenario, gaddr<CrtFile> file) {
	single<world_characteristics::write>(file, world_characteristics_tag, the_map().world());
}

void civ3::biq::write_world_map(Scenario, gaddr<CrtFile> file) {
	single<world_map::write>(file, world_map_tag, the_map());
}

// The tiles by their index, as the map gives them (map::tile), as many as
// its tile_count, unsigned.
void civ3::biq::write_tiles(Scenario, gaddr<CrtFile> file) {
	const gaddr<CrtFile> f = file;
	const Map map = the_map();
	put(f, tiles_tag);
	put(f, map.tile_count());
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		tile::write(map::tile(map, i), file);
}

void civ3::biq::write_continents(Scenario, gaddr<CrtFile> file) {
	const gaddr<CrtFile> f = file;
	const Map map = the_map();
	put(f, continents_tag);
	put(f, static_cast<uint32_t>(continent_count(map)));
	for (int32_t i = 0; i < continent_count(map); ++i)
		continent::write(map.continents()[static_cast<uint32_t>(i)], file);
}

// ------------------------------------------------------------ VER#

// A record's shape (writer.h), its length in the file's slot.
int32_t civ3::biq::write_version(BiqVersion version, gaddr<CrtFile> file) {
	RecordWriter w(file);
	w.fields(version.unknown_4(), version.unknown_8(), version.major(), version.minor(), version.description(),
	         version.title());
	return w.finish();
}

// ------------------------------------------------------------ the writer

int32_t civ3::biq::write_file(Scenario s, gaddr<const char> path, gaddr<uint32_t> mask) {
	constexpr int32_t cannot_open = 6;
	const civ3::Array<civ3::Field<uint32_t>, 0> request = civ3::elements(mask);
	const auto wanted = [&](uint32_t word, uint32_t bits) {
		return (request[word].get() & bits) != 0;
	};
	// Without LEAD records or a human player, no LEAD section.
	if (s.leader_count() <= 0 || s.first_human_player() < 0)
		request[2] &= ~uint32_t{2};
	const civ3::gaddr<civ3::CrtFile> f = crt::fopen(path, ::civ3::source_literals::str_wb.ptr());
	if (!f) return cannot_open;
	put(f, Scenario::magic_bicq);
	put(f, version_tag);
	put(f, 1);
	const BiqVersion version = s.version();
	version.major() = 12;
	version.minor() = 8;
	write_version(version, gaddr<CrtFile>(f));
	// The sections the writer writes itself: the tag, the count and each
	// record.
	const auto inline_section = [&]<auto write, class V>(uint32_t word, uint32_t bits, uint32_t tag,
	                                                    const Field<int32_t>& count, const Ptr<V>& array) {
		if (!wanted(word, bits)) return;
		put(f, tag);
		put(f, static_cast<uint32_t>(count.get()));
		records<write>(f, count, array);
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
		put(f, flavors_tag);
		flavors::write(*s.flavors(), gaddr<CrtFile>(f));
	}
	inline_section.operator()<resource::write>(0, 0x80, Resource::tag, s.resource_count(), s.resources());
	inline_section.operator()<government::write>(0, 0x100, Government::tag, s.government_count(), s.governments());
	if (wanted(0, 0x200)) {
		put(f, Rules::tag);
		put(f, 1);
		rules::write(s.rules(), gaddr<CrtFile>(f));
	}
	inline_section.operator()<unit_type::write>(0, 0x400, UnitType::tag, s.unit_type_count(), s.unit_types());
	// The others by their writers, in this order.
	const gaddr<CrtFile> file(f);
	if (wanted(0, 0x800)) write_civilizations(s, file);
	if (wanted(0, 0x1000)) write_techs(s, file);
	if (wanted(0, 0x4000)) write_worker_jobs(s, file);
	if (wanted(0, 0x2000)) write_terrains(s, file);
	if (wanted(0, 0x8000)) write_world_sizes(s, file);
	if (wanted(1, 0x80)) write_world_characteristics(s, file);
	if (wanted(1, 0x10)) write_world_map(s, file);
	if (wanted(1, 0x40)) write_tiles(s, file);
	if (wanted(1, 0x20)) write_continents(s, file);
	if (wanted(1, 4)) write_start_locations(s, file);
	if (wanted(1, 1)) write_cities(s, file);
	if (wanted(1, 8)) write_units(s, file);
	if (wanted(1, 2)) write_colonies(s, file);
	if (wanted(2, 1)) write_game_setup(s, file);
	if (wanted(2, 2)) write_leaders(s, file);
	crt::fflush(file);
	s.biq_size() = static_cast<uint32_t>(crt::ftell(file));
	crt::fclose(file);
	return 0;
}

