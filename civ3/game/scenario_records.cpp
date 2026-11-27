// The scenario's look-up of a section's record by its tag and index, which
// the map's slot scenario_record hands on to the game's scenario; and its
// addition of a start location (SLOC).

#include "civ3/crt/runtime.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/game/biq/native/map_objects.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_life.h"
#include "civ3/guest/override.h"


namespace {

using civ3::Bytes;
using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

constexpr uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t fourcc(const char (&s)[5]) {
	return u32(static_cast<uint8_t>(s[0])) | u32(static_cast<uint8_t>(s[1])) << 8 | u32(static_cast<uint8_t>(s[2])) << 16 | u32(static_cast<uint8_t>(s[3])) << 24;
}

// A record array is selected by its BIQ tag. Both accessors follow the
// Scenario fields, so record counts and their stride stay with the layout.
struct Section {
	uint32_t tag;
	int32_t (*count)(Scenario);
	gaddr<void> (*record)(Scenario, uint32_t index);
};

template <auto Count, auto Records>
constexpr Section section(uint32_t tag) {
	return {tag,
		[](Scenario scenario) { return static_cast<int32_t>((scenario.*Count)().get()); },
		[](Scenario scenario, uint32_t index) -> gaddr<void> { return (scenario.*Records)()[index].ptr(); }};
}

constexpr Section sections[] = {
	section<&Scenario::building_count, &Scenario::buildings>(fourcc("BLDG")),
	section<&Scenario::city_count, &Scenario::cities>(fourcc("CITY")),
	section<&Scenario::colony_count, &Scenario::colonies>(fourcc("CLNY")),
	section<&Scenario::citizen_count, &Scenario::citizens>(fourcc("CTZN")),
	section<&Scenario::culture_count, &Scenario::cultures>(fourcc("CULT")),
	section<&Scenario::difficulty_count, &Scenario::difficulties>(fourcc("DIFF")),
	section<&Scenario::era_count, &Scenario::eras>(fourcc("ERAS")),
	section<&Scenario::espionage_count, &Scenario::espionage>(fourcc("ESPN")),
	section<&Scenario::experience_count, &Scenario::experience>(fourcc("EXPR")),
	section<&Scenario::resource_count, &Scenario::resources>(fourcc("GOOD")),
	section<&Scenario::government_count, &Scenario::governments>(fourcc("GOVT")),
	section<&Scenario::leader_count, &Scenario::leaders>(fourcc("LEAD")),
	section<&Scenario::unit_type_count, &Scenario::unit_types>(fourcc("PRTO")),
	section<&Scenario::civilization_count, &Scenario::civilizations>(fourcc("RACE")),
	section<&Scenario::start_location_count, &Scenario::start_locations>(fourcc("SLOC")),
	section<&Scenario::tech_count, &Scenario::techs>(fourcc("TECH")),
	section<&Scenario::worker_job_count, &Scenario::worker_jobs>(fourcc("TFRM")),
	section<&Scenario::terrain_count, &Scenario::terrains>(fourcc("TERR")),
	section<&Scenario::unit_count, &Scenario::units>(fourcc("UNIT")),
	section<&Scenario::world_size_count, &Scenario::world_sizes>(fourcc("WSIZ")),
};

// The one record of the sections of one: VER#, GAME and RULE in the
// scenario, WCHR and WMAP the map's.
struct Single {
	uint32_t tag;
	gaddr<void> (*record)(Scenario);
};
constexpr Single singles[] = {
	{fourcc("VER#"), [](Scenario scenario) -> gaddr<void> { return scenario.version().ptr(); }},
	{fourcc("GAME"), [](Scenario scenario) -> gaddr<void> { return scenario.game_setup().ptr(); }},
	{fourcc("RULE"), [](Scenario scenario) -> gaddr<void> { return scenario.rules().ptr(); }},
};


} // namespace

namespace civ3::scenario {

// The record's address goes to `out` where it is not null: none for an
// index past the count, and none for any index below 0 (a count's ask), the
// single records' too. TILE's are the map's tiles (their pointers), CONT's
// its landmasses, of the map's count of them; an unknown tag's count is -1.
int32_t record(Cpu& c, Scenario s, uint32_t tag, int32_t index, gaddr<gaddr<void>> out) {
	int32_t count = -1;
	gaddr<void> found = nullptr;
	const Map map = the_map(c);
	const auto pick = [&](int32_t n, auto at) {
		count = n;
		if (index <= -1 || !out) return;
		found = index >= n ? nullptr : at();
	};
	for (const Section& sec : sections)
		if (tag == sec.tag)
			pick(sec.count(s), [&] { return sec.record(s, u32(index)); });
	for (const Single& one : singles)
		if (tag == one.tag) {
			count = 1;
			found = one.record(s);
		}
	if (tag == fourcc("WCHR") || tag == fourcc("WMAP")) {
		count = 1;
		found = map.ptr();
	}
	if (tag == fourcc("TILE"))
		pick(int32_t{map.tile_count()}, [&]() -> gaddr<void> { return map.tiles()[u32(index)].get(); });
	if (tag == fourcc("CONT"))
		pick(continent_count(map), [&]() -> gaddr<void> { return map.continents()[u32(index)].ptr(); });
	if (out) civ3::deref(c, out) = index <= -1 ? gaddr<void>(nullptr) : found;
	return count;
}

// The array made anew of one more record (new[], each constructed), the old
// records copied into it and the old array destroyed and deleted, then
// `from` copied last.
void add_start_location(Cpu& c, Scenario s, gaddr<biq::StartLocation> from) {
	constexpr uint32_t header = std::max(alignof(biq::StartLocationLayout), sizeof(uint32_t));
	constexpr uint32_t size = sizeof(biq::StartLocationLayout);
	const int32_t n = s.start_location_count() + 1;
	// The array follows its count, the dword its block begins with.
	gaddr<uint8_t> array = nullptr;
	if (const gaddr<void> block = direct<crt::operator_new>(c, u32(n) * size + header)) {
		Bytes(c, block).at<int32_t>(0) = n;
		array = block.as<uint8_t>() + header;
		direct<crt::eh_vector_constructor_iterator>(c, array, size, n, code_of<&game::biq_start_location_construct>(),
		                                            code_of<&engine::biq_record_destruct>().as<void(gaddr<void>), Convention::thiscall>());
	}
	for (int32_t i = 0; i < s.start_location_count(); ++i)
		for (uint32_t b = 0; b < size; b += 4)
			(Bytes(c, array) + u32(i) * size).at<uint32_t>(b) = civ3::bytes_of(s.start_locations()[u32(i)]).at<uint32_t>(b).get();
	if (const gaddr<biq::StartLocation> old = s.start_locations().get()) {
		const gaddr<uint8_t> old_block = old.as<uint8_t>() - header;
		direct<crt::eh_vector_destructor_iterator>(c, old, size, Bytes(c, old_block).at<int32_t>(0).get(),
		                                           code_of<&engine::biq_record_destruct>().as<void(gaddr<void>), Convention::thiscall>());
		direct<crt::operator_delete>(c, old_block);
		s.start_locations().set(nullptr);
	}
	const Bytes last = Bytes(c, array) + u32(s.start_location_count()) * size;
	for (uint32_t b = 0; b < size; b += 4) last.at<uint32_t>(b) = Bytes(c, from).at<uint32_t>(b).get();
	s.start_locations().set(array.as<biq::StartLocation>());
	s.start_location_count() += 1;
}

} // namespace civ3::scenario

CIV3_ADAPTER(scenario_record, civ3::scenario::record);
CIV3_ADAPTER(scenario_add_start_location, civ3::scenario::add_start_location);
