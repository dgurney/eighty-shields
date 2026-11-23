// The scenario's look-up of a section's record by its tag and index, which
// the map's slot scenario_record hands on to the game's scenario; and its
// addition of a start location (SLOC).

#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_life.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(biq_start_location_construct);
CIV3_HAND_WRITTEN(biq_record_destruct);

namespace {

using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

constexpr uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t fourcc(const char (&s)[5]) {
	return u32(static_cast<uint8_t>(s[0])) | u32(static_cast<uint8_t>(s[1])) << 8 | u32(static_cast<uint8_t>(s[2])) << 16 | u32(static_cast<uint8_t>(s[3])) << 24;
}

#define AT(f) static_cast<uint32_t>(offsetof(civ3::Scenario::Layout, f))

// A section of an array of records: its tag, the field of its count and of
// its array, and the size of its records.
struct Section {
	uint32_t tag, count, array, size;
};
constexpr Section sections[] = {
	{fourcc("BLDG"), AT(building_count), AT(buildings), 0x110},
	{fourcc("CITY"), AT(city_count), AT(cities), 0x48},
	{fourcc("CLNY"), AT(colony_count), AT(colonies), 0x14},
	{fourcc("CTZN"), AT(citizen_count), AT(citizens), 0x80},
	{fourcc("CULT"), AT(culture_count), AT(cultures), 0x5c},
	{fourcc("DIFF"), AT(difficulty_count), AT(difficulties), 0x7c},
	{fourcc("ERAS"), AT(era_count), AT(eras), 0x10c},
	{fourcc("ESPN"), AT(espionage_count), AT(espionage), 0xec},
	{fourcc("EXPR"), AT(experience_count), AT(experience), 0x2c},
	{fourcc("GOOD"), AT(resource_count), AT(resources), 0x5c},
	{fourcc("GOVT"), AT(government_count), AT(governments), 0x1e8},
	{fourcc("LEAD"), AT(leader_count), AT(leaders), 0x6c},
	{fourcc("PRTO"), AT(unit_type_count), AT(unit_types), 0x138},
	{fourcc("RACE"), AT(civilization_count), AT(civilizations), 0x974},
	{fourcc("SLOC"), AT(start_location_count), AT(start_locations), 0x10},
	{fourcc("TECH"), AT(tech_count), AT(techs), 0x74},
	{fourcc("TFRM"), AT(worker_job_count), AT(worker_jobs), 0x74},
	{fourcc("TERR"), AT(terrain_count), AT(terrains), 0xf0},
	{fourcc("UNIT"), AT(unit_count), AT(units), 0x7c},
	{fourcc("WSIZ"), AT(world_size_count), AT(world_sizes), 0x54},
};

// The one record of the sections of one: VER#, GAME and RULE in the
// scenario, WCHR and WMAP the map's.
struct Single {
	uint32_t tag, at;
};
constexpr Single singles[] = {
	{fourcc("VER#"), AT(version)},
	{fourcc("GAME"), AT(game_setup)},
	{fourcc("RULE"), AT(rules)},
};

#undef AT

} // namespace

namespace civ3::scenario {

// The record's address goes to `out` where it is not null: none for an
// index past the count, and none for any index below 0 (a count's ask), the
// single records' too. TILE's are the map's tiles (their pointers), CONT's
// its landmasses, of the map's count of them; an unknown tag's count is -1.
int32_t record(Cpu& c, Scenario s, uint32_t tag, int32_t index, gaddr<uint32_t> out) {
	int32_t count = -1;
	uint32_t found = 0;
	const Map map = the_map(c);
	const auto pick = [&](int32_t n, auto at) {
		count = n;
		if (index <= -1 || !out.addr) return;
		found = index >= n ? 0 : at();
	};
	for (const Section& sec : sections)
		if (tag == sec.tag)
			pick(static_cast<int32_t>(rc::rd32(c.mem, s.addr + sec.count)),
			     [&] { return rc::rd32(c.mem, s.addr + sec.array) + u32(index) * sec.size; });
	for (const Single& one : singles)
		if (tag == one.tag) {
			count = 1;
			found = s.addr + one.at;
		}
	if (tag == fourcc("WCHR") || tag == fourcc("WMAP")) {
		count = 1;
		found = globals::map;
	}
	if (tag == fourcc("TILE"))
		pick(int32_t{map.tile_count()}, [&] { return map.tiles()[u32(index)].get(); });
	if (tag == fourcc("CONT"))
		pick(continent_count(map), [&] { return map.continents().get() + u32(index) * sizeof(Continent::Layout); });
	if (out.addr) rc::wr32(c.mem, out.addr, index <= -1 ? 0 : found);
	return count;
}

// The array made anew of one more record (new[], each constructed), the old
// records copied into it and the old array destroyed and deleted, then
// `from` copied last.
void add_start_location(Cpu& c, Scenario s, gaddr<biq::StartLocation> from) {
	constexpr uint32_t size = 0x10;
	const int32_t n = s.start_location_count() + 1;
	uint32_t array = 0;
	if (const uint32_t block = direct<crt::operator_new>(c, u32(n) * size + 4).addr) {
		rc::wr32(c.mem, block, u32(n));
		array = block + 4;
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(array), size, n, entries::biq_start_location_construct,
		                                            entries::biq_record_destruct);
	}
	for (int32_t i = 0; i < s.start_location_count(); ++i)
		for (uint32_t b = 0; b < size; b += 4)
			rc::wr32(c.mem, array + u32(i) * size + b, rc::rd32(c.mem, s.start_locations().get() + u32(i) * size + b));
	if (const uint32_t old = s.start_locations().get()) {
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(old), size, static_cast<int32_t>(rc::rd32(c.mem, old - 4)),
		                                           entries::biq_record_destruct);
		direct<crt::operator_delete>(c, gaddr<void>(old - 4));
		s.start_locations().set(0);
	}
	const uint32_t last = array + u32(s.start_location_count()) * size;
	for (uint32_t b = 0; b < size; b += 4) rc::wr32(c.mem, last + b, rc::rd32(c.mem, from.addr + b));
	s.start_locations().set(array);
	s.start_location_count() += 1;
}

} // namespace civ3::scenario

CIV3_ADAPTER(scenario_record, civ3::scenario::record);
CIV3_ADAPTER(scenario_add_start_location, civ3::scenario::add_start_location);
