// The kinds of builds of the governor's Production tab that each of the
// scenario's records is (civ3/include/civ3/game/game.h's building_kinds and
// the arrays after it, which the game's reset of them fills and the AI's
// choice of production reads against a city's never and often bits): a bit
// each of the fifteen kinds, as civ3/include/civ3/ui/governor.h's rows have
// them. A building's and a unit type's are those of their flags, and with
// `often` those that an often of the governor counts them for too; a tech's
// are its flags', its worker jobs', resources', governments' and citizens',
// and the often kinds of the units and buildings it allows.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Game;
using rc::Cpu;

// A flag's kinds, and those it adds with `often`.
struct Kinds {
	uint32_t flag;
	int32_t kinds, often = 0;
};

int32_t of(uint32_t flags, bool often, std::initializer_list<Kinds> table) {
	int32_t k = 0;
	for (const Kinds& e : table)
		if (flags & e.flag) k |= e.kinds | (often ? e.often : 0);
	return k;
}

// The BLDG record's flags, wonder flags and small wonder flags.
constexpr std::initializer_list<Kinds> building_flags = {
	{0x2, 0x3}, {0x4, 0x400}, {0x8, 0x200}, {0x10, 0x800}, {0x20, 0x80}, {0x40, 0xd80}, {0x80, 0x2},
	{0x100, 0xd00}, {0x200, 0x80, 0x18}, {0x400, 0x1200}, {0x800, 0x80}, {0x1000, 0x80}, {0x20000, 0x20},
	{0x40000, 0x40}, {0x80000, 0x800}, {0x100000, 0x1000}, {0x200000, 0x1000}, {0x400000, 0x200},
	{0x800000, 0x100}, {0x1000000, 0x80}, {0x2000000, 0xe00},
};
constexpr std::initializer_list<Kinds> wonder_flags = {
	{0x1, 0x3020}, {0x2, 0x400}, {0x4, 0x3}, {0x8, 0x2020}, {0x4000, 0x2020}, {0x10, 0x400}, {0x20, 0xc00},
	{0x40, 0x67}, {0x80, 0x1800}, {0x100, 0x4}, {0x200, 0x80, 0x18}, {0x400, 0x400}, {0x800, 0x200},
	{0x1000, 0x2}, {0x2000, 0, 0x1000},
};
constexpr std::initializer_list<Kinds> small_wonder_flags = {
	{0x1, 0x1}, {0x2, 0x1}, {0x4, 0x1}, {0x8, 0x800}, {0x10, 0x2000}, {0x20, 0xd00}, {0x40, 0x2}, {0x80, 0, 0x3},
	{0x100, 0x23},
};
// The PRTO record's AI strategies.
constexpr std::initializer_list<Kinds> unit_strategies = {
	{0x1, 0x1, 0x2000}, {0x2, 0x2, 0x2000}, {0x4, 0x4}, {0x8, 0x2000}, {0x10, 0x1}, {0x20, 0x4}, {0x40, 0x40},
	{0x80, 0x40}, {0x100, 0x20, 0x2000}, {0x200, 0x40}, {0x400, 0x20, 0x2000}, {0x800, 0x20, 0x40},
	{0x1000, 0x10, 0x1d80}, {0x2000, 0x8, 0x80}, {0x8000, 0x4}, {0x10000, 0x4}, {0x20000, 0x20, 0x4},
};
// The TECH record's flags, and the map's worker jobs' terrain bits of the
// jobs the tech allows.
constexpr std::initializer_list<Kinds> tech_flags = {
	{0x1, 0x3}, {0x2, 0x80}, {0x4, 0x2}, {0x8, 0x80}, {0x10, 0x2}, {0x20, 0x101}, {0x40, 0x100}, {0x80, 0x40},
	{0x100, 0x2}, {0x200, 0x2001}, {0x400, 0x1}, {0x800, 0x1000}, {0x1000, 0x800}, {0x2000, 0x1000},
	{0x4000, 0x1000}, {0x8000, 0x2000}, {0x10000, 0x1000}, {0x40000, 0x1d90},
};
constexpr std::initializer_list<Kinds> job_adds = {{0x4, 0x100}, {0x8, 0x80}, {0x10, 0x2}, {0x1, 0x1e02}, {0x2, 0x182}};

// The worker jobs that the map's table has, which the tech's kinds go
// through whatever the scenario's count of TFRM records.
constexpr uint32_t map_jobs = 13;

bool happy(const civ3::biq::Building& b) { return b.happy() > 0 || b.happy_all_cities() > 0; }

} // namespace

namespace civ3::game {

// The buildings it gives in every city and on its continent add their own
// kinds, as far as they chain. The original reads the records without
// checking the indices.
int32_t building_kinds(Cpu& c, Game g, int32_t building, bool often) {
	const Scenario s = the_scenario(c);
	const biq::Building b = s.buildings()[static_cast<uint32_t>(building)];
	int32_t k = 0;
	if (b.gain_in_every_city() != -1) k = direct<building_kinds>(c, g, b.gain_in_every_city().get(), often);
	if (b.gain_on_continent() != -1) k |= direct<building_kinds>(c, g, b.gain_on_continent().get(), often);
	k |= of(b.flags(), often, building_flags);
	k |= of(b.wonder_flags(), often, wonder_flags);
	k |= of(b.small_wonder_flags(), often, small_wonder_flags);
	if (b.spaceship_part() != -1 && often) k |= 0x2480;
	if (b.bombard_defence() > 0 || b.defence_bonus() > 0) k |= 0x2;
	if (b.naval_bombard_defence() > 0 || b.naval_power() > 0) k |= 0x22;
	if (b.air_power() > 0) k |= 0x42;
	if (b.culture() > 0) k |= 0x4000;
	if (b.production() > 0) k |= 0x100;
	if (happy(b)) k |= 0x200;
	if (b.doubles_happiness_of() != -1 && happy(s.buildings()[static_cast<uint32_t>(b.doubles_happiness_of().get())]))
		k |= 0x200;
	return k;
}

int32_t unit_type_kinds(Cpu& c, Game, int32_t type, bool often) {
	return of(the_scenario(c).unit_types()[static_cast<uint32_t>(type)].ai_strategies(), often, unit_strategies);
}

int32_t tech_kinds(Cpu& c, Game g, int32_t tech) {
	const Scenario s = the_scenario(c);
	int32_t k = of(s.techs()[static_cast<uint32_t>(tech)].flags(), false, tech_flags);
	const Map map = the_map(c);
	for (uint32_t j = 0; j < map_jobs; ++j)
		if (s.worker_jobs()[j].required_tech() == tech) k |= of(map.jobs()[j].adds(), false, job_adds);
	for (int32_t i = 0; i < s.resource_count(); ++i) {
		const biq::Resource r = s.resources()[static_cast<uint32_t>(i)];
		if (r.required_tech() != tech) continue;
		if (direct<biq::resource::is_tradable>(c, r)) k |= 0x1000;
		if (direct<biq::resource::is_strategic>(c, r)) k |= 0x100;
		if (direct<biq::resource::is_luxury>(c, r)) k |= 0x200;
	}
	const int32_t types = s.unit_type_count();
	for (int32_t i = 0; i < types; ++i)
		if (s.unit_types()[static_cast<uint32_t>(i)].required_tech() == tech) k |= direct<unit_type_kinds>(c, g, i, true);
	const int32_t governments = s.government_count();
	for (int32_t i = 0; i < governments; ++i) {
		const biq::Government gov = s.governments()[static_cast<uint32_t>(i)];
		if (gov.required_tech() != tech) continue;
		if (gov.tile_penalty() == 0) k |= 0xf80;
		if (gov.trade_bonus() != 0) k |= 0xe00;
	}
	const int32_t buildings = s.building_count();
	for (int32_t i = 0; i < buildings; ++i)
		if (s.buildings()[static_cast<uint32_t>(i)].required_tech() == tech) k |= direct<building_kinds>(c, g, i, true);
	const int32_t citizens = s.citizen_count();
	for (int32_t i = 0; i < citizens; ++i) {
		const biq::Citizen z = s.citizens()[static_cast<uint32_t>(i)];
		if (z.required_tech() != tech) continue;
		if (z.luxury() != 0) k |= 0x200;
		if (z.research() != 0) k |= 0x400;
		if (z.tax() != 0) k |= 0x800;
	}
	return k;
}

} // namespace civ3::game

CIV3_ADAPTER(game_building_kinds, civ3::game::building_kinds);
CIV3_ADAPTER(game_unit_type_kinds, civ3::game::unit_type_kinds);
CIV3_ADAPTER(game_tech_kinds, civ3::game::tech_kinds);
