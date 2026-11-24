// A scenario's BLDG record, a building type: its fields as in the BIQ file,
// which the record's reader and write (civ3/game/biq/building.cpp) take from
// the length on.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct BuildingLayout {
	uint32_t unread;                   // 0x000, the record's length, then what is left of it
	char description[64];              // 0x004
	char name[32];                     // 0x044
	char civilopedia[32];              // 0x064, the Civilopedia's key, BLDG_Palace
	int32_t doubles_happiness_of;      // 0x084, a building, or -1
	int32_t gain_in_every_city;        // 0x088, a building, or -1
	int32_t gain_on_continent;         // 0x08c, a building, or -1
	int32_t required_building;         // 0x090, or -1
	int32_t cost;                      // 0x094, in tens of shields
	int32_t culture;                   // 0x098
	int32_t bombard_defence;           // 0x09c
	int32_t naval_bombard_defence;     // 0x0a0
	int32_t defence_bonus;             // 0x0a4
	int32_t naval_defence_bonus;       // 0x0a8
	int32_t maintenance;               // 0x0ac
	int32_t happy_all_cities;          // 0x0b0
	int32_t happy;                     // 0x0b4
	int32_t unhappy_all_cities;        // 0x0b8
	int32_t unhappy;                   // 0x0bc
	int32_t required_building_count;   // 0x0c0, 1 to 25
	int32_t air_power;                 // 0x0c4
	int32_t naval_power;               // 0x0c8
	int32_t pollution;                 // 0x0cc
	int32_t production;                // 0x0d0
	int32_t required_government;       // 0x0d4, or -1
	int32_t spaceship_part;            // 0x0d8, or -1 (the section's reader makes anything below -1)
	int32_t required_tech;             // 0x0dc, or -1
	int32_t obsolete_by;               // 0x0e0, a tech, or -1
	int32_t required_resources[2];     // 0x0e4, GOOD records, or -1; read as one field
	uint32_t flags;                    // 0x0ec, Building::Flag
	uint32_t characteristics;          // 0x0f0, Building::Characteristic
	uint32_t small_wonder_flags;       // 0x0f4
	uint32_t wonder_flags;             // 0x0f8
	int32_t armies_required;           // 0x0fc
	uint32_t flavours;                 // 0x100, a bit per flavour
	int32_t format;                    // 0x104, the record's: Building::current_format once read
	int32_t unit_produced;             // 0x108, a PRTO record, or -1
	int32_t unit_frequency;            // 0x10c
};
static_assert(offsetof(BuildingLayout, description) == 0x004);
static_assert(offsetof(BuildingLayout, name) == 0x044);
static_assert(offsetof(BuildingLayout, civilopedia) == 0x064);
static_assert(offsetof(BuildingLayout, doubles_happiness_of) == 0x084);
static_assert(offsetof(BuildingLayout, gain_in_every_city) == 0x088);
static_assert(offsetof(BuildingLayout, gain_on_continent) == 0x08c);
static_assert(offsetof(BuildingLayout, required_building) == 0x090);
static_assert(offsetof(BuildingLayout, cost) == 0x094);
static_assert(offsetof(BuildingLayout, culture) == 0x098);
static_assert(offsetof(BuildingLayout, bombard_defence) == 0x09c);
static_assert(offsetof(BuildingLayout, naval_bombard_defence) == 0x0a0);
static_assert(offsetof(BuildingLayout, defence_bonus) == 0x0a4);
static_assert(offsetof(BuildingLayout, naval_defence_bonus) == 0x0a8);
static_assert(offsetof(BuildingLayout, maintenance) == 0x0ac);
static_assert(offsetof(BuildingLayout, happy_all_cities) == 0x0b0);
static_assert(offsetof(BuildingLayout, happy) == 0x0b4);
static_assert(offsetof(BuildingLayout, unhappy_all_cities) == 0x0b8);
static_assert(offsetof(BuildingLayout, unhappy) == 0x0bc);
static_assert(offsetof(BuildingLayout, required_building_count) == 0x0c0);
static_assert(offsetof(BuildingLayout, air_power) == 0x0c4);
static_assert(offsetof(BuildingLayout, naval_power) == 0x0c8);
static_assert(offsetof(BuildingLayout, pollution) == 0x0cc);
static_assert(offsetof(BuildingLayout, production) == 0x0d0);
static_assert(offsetof(BuildingLayout, required_government) == 0x0d4);
static_assert(offsetof(BuildingLayout, spaceship_part) == 0x0d8);
static_assert(offsetof(BuildingLayout, required_tech) == 0x0dc);
static_assert(offsetof(BuildingLayout, obsolete_by) == 0x0e0);
static_assert(offsetof(BuildingLayout, required_resources) == 0x0e4);
static_assert(offsetof(BuildingLayout, flags) == 0x0ec);
static_assert(offsetof(BuildingLayout, characteristics) == 0x0f0);
static_assert(offsetof(BuildingLayout, small_wonder_flags) == 0x0f4);
static_assert(offsetof(BuildingLayout, wonder_flags) == 0x0f8);
static_assert(offsetof(BuildingLayout, armies_required) == 0x0fc);
static_assert(offsetof(BuildingLayout, flavours) == 0x100);
static_assert(offsetof(BuildingLayout, format) == 0x104);
static_assert(offsetof(BuildingLayout, unit_produced) == 0x108);
static_assert(offsetof(BuildingLayout, unit_frequency) == 0x10c);
static_assert(sizeof(BuildingLayout) == 0x110);

struct Building : View<Building, BuildingLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("BLDG");
	CIV3_FIELDS(unread, description, name, civilopedia, doubles_happiness_of, gain_in_every_city, gain_on_continent,
	            required_building, cost, culture, bombard_defence, naval_bombard_defence, defence_bonus,
	            naval_defence_bonus, maintenance, happy_all_cities, happy, unhappy_all_cities, unhappy,
	            required_building_count, air_power, naval_power, pollution, production, required_government,
	            spaceship_part, required_tech, obsolete_by, required_resources, flags, characteristics,
	            small_wonder_flags, wonder_flags, armies_required, flavours, format, unit_produced, unit_frequency)

	// The format the reader leaves in `format`; it converts a record of an
	// older one (below 3, below 4, and 0).
	static constexpr int32_t current_format = 4;

	// The bits of `flags` that code here names.
	enum Flag : uint32_t {
		center_of_empire = 1u << 0, // the palace: the section's reader leaves it on the first building only
		veteran_land_units = 1u << 1, // the city's new land units are veterans (city_unit_experience)
		research_50 = 1u << 2, // half as much science again in the city
		luxury_50 = 1u << 3,
		tax_50 = 1u << 4,
		removes_population_pollution = 1u << 5, // mass transit [likely]
		reduces_buildings_pollution = 1u << 6,
		reduces_city_corruption = 1u << 8, // a courthouse
		doubles_city_growth = 1u << 9, // a granary [likely]: a city that changes level keeps some food
		increases_luxury_trade = 1u << 10, // a marketplace's luxuries make more faces happy
		allows_city_level_2 = 1u << 11, // a city grows past the town's size with it (an aqueduct)
		allows_city_level_3 = 1u << 12, // and past the city's (a hospital)
		replaces_other_buildings = 1u << 13, // the shields' bonus of the building it requires is its own
		must_be_near_water = 1u << 14, // a river or a lake within the city's 21 tiles
		must_be_near_river = 1u << 15,
		melts_down = 1u << 16, // a nuclear plant: in disorder, one in ten melts down (city_meltdown)
		veteran_sea_units = 1u << 17,
		veteran_air_units = 1u << 18,
		capitalization = 1u << 19, // it turns shields into gold
		allows_water_trade = 1u << 20,
		allows_air_trade = 1u << 21,
		reduces_war_weariness = 1u << 22, // a quarter of the city's size, each (city_add_war_weariness)
		// Its tiles in water yield more shields, food or commerce: the city's
		// tiles are summed again when it is added or removed.
		water_yields = 7u << 23,
		// A special bombard of the city's tile strikes the city only with it
		// (fighter_special_bombard); cleared in a scenario before 11.18.
		takes_special_bombard = 1u << 26,
		stops_stealth_attack = 1u << 27, // the stealth attack's target is not chosen in its city
		unit_telepad = 1u << 28,          // a unit type that lists it teleports from its city
		produces_unit = 1u << 30, // it makes its unit_produced every unit_frequency turns; a format before 3 had it in wonder_flags' bit 15
		// The resources it needs are on the city's tiles: a format before 4
		// had it in small_wonder_flags' bit 9.
		required_resources_in_radius = 1u << 31,
	};
	// The bits of `characteristics` that code here names: the players' wonder
	// queries look a great wonder's city up in the game's, a small wonder's in
	// the player's.
	enum Characteristic : uint32_t {
		coastal_installation = 1u << 0, // a city on a sea of more than 20 tiles builds it
		wonder = 1u << 2,
		small_wonder = 1u << 3,
		continental_mood_effects = 1u << 4, // its effect on all cities is on those of its continent
		commercial = 1u << 6,
	};
	// The bits of `wonder_flags` that code here names, by the editor's names
	// (C3X's): the unit types' move points add a move for one and two for the
	// other to a sea unit's, and the path search lets units that sink at sea
	// and trade by sea go to sea with the first.
	enum WonderFlag : uint32_t {
		safe_sea_travel = 1u << 0,
		plus_one_ship_movement = 1u << 3,
		trade_in_tiles = 1u << 5, // one more commerce in each tile that has some
		pays_trade_maintenance = 1u << 7, // of the commercial buildings
		two_free_advances = 1u << 10,
		doubles_city_defences = 1u << 12, // of the buildings with a bombard_defence
		plus_two_ship_movement = 1u << 14,
		draws_tourists = 1u << 17, // its city earns commerce of its age (city_tourism) [likely]
	};
	// The bits of `characteristics` that a format of 0 kept the flavours in
	// (bits 10 to 16, now flavours' 0 to 6).
	static constexpr uint32_t old_flavours = 0x1fc00;
	// The bits of small_wonder_flags that a scenario before 2.08 sets
	// `requires_victorious_army` for, and the one it gives armies_required 3 for.
	static constexpr uint32_t requires_victorious_army = 1u << 10;
	static constexpr uint32_t builds_larger_armies = 1u << 2;
	// The small wonders' flags of building armies without a leader and of
	// one a capital does not build (C3X's names).
	static constexpr uint32_t builds_armies_without_leader = 1u << 1;
	static constexpr uint32_t reduces_corruption = 1u << 5;
	// And of the intelligence agency's spy missions (C3X's allows_spy_missions).
	static constexpr uint32_t allows_spy_missions = 1u << 7;
	// And of the treasury's interest, 5% up to 50 gold a turn each (C3X's
	// treasury_earns_5_percent).
	static constexpr uint32_t treasury_interest = 1u << 3;
};

namespace building {

uint32_t civilopedia_kind(rc::Cpu& c, uint32_t index);

uint32_t init(rc::Cpu& c, Building b);
int32_t read(rc::Cpu& c, Building b, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Building b, gaddr<CrtFile> file);

} // namespace building

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::building::write, biq_building_write);
CIV3_NATIVE(thiscall, civ3::biq::building::init, biq_building_init);
CIV3_NATIVE(thiscall, civ3::biq::building::read, biq_building_read);
CIV3_NATIVE(cdecl, civ3::biq::building::civilopedia_kind, building_civilopedia_kind);
