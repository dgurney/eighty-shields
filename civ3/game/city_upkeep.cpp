// A city's turn (civ3/include/civ3/game/city.h): the parts of its upkeep
// that city_do_upkeep takes in turn, and the experience of the units it
// makes.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::biq::Building;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
// The units that quell resistance (count_units_at's filter 4), and the
// pause of the map's messages.
constexpr uint32_t quelling_units = 4, pause = 1;
constexpr uint32_t none = 0xFFFFFFFFu;
// The experience levels of a new unit: regular and veteran, of the EXPR
// records 0 to 3.
constexpr int32_t regular = 1, veteran = 2, most_experienced = 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t player, uint32_t offset = 0) {
	return {c.mem, global + u32(player) * player_size + offset};
}
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
bool on_screen(const Cpu& c, const City& city) {
	return int32_t{city.owner()} == Field<int32_t>(c.mem, civ3::globals::screen_player);
}
// Whether the city has a building, not obsolete for its owner, of the flag.
bool has_with(Cpu& c, const City& city, uint32_t flag) {
	bool found = false;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!civ3::direct<civ3::cities::has_improvement>(c, city, b, true)) continue;
		if (!(building(c, b).flags() & flag)) continue;
		const int32_t tech = building(c, b).obsolete_by();
		if (tech < 0 || !civ3::direct<civ3::players::has_tech>(c, civ3::player(c, city.owner()), tech)) found = true;
	}
	return found;
}

} // namespace

namespace civ3::cities {

// A veteran of a building for its class, a regular else; a type of no class
// of the three is regular.
int32_t unit_experience(rc::Cpu& c, City city, gaddr<UnitType> type) {
	uint32_t flag;
	switch (UnitType(c, type.addr).unit_class()) {
	case 0: flag = Building::veteran_land_units; break;
	case 1: flag = Building::veteran_sea_units; break;
	case 2: flag = Building::veteran_air_units; break;
	default: return regular;
	}
	return has_with(c, city, flag) ? veteran : regular;
}

// Its units that quell resistance, each as many times as its owner's
// difficulty's quelled citizens, ask the first resisting citizen again
// whether it resists; the screen's player hears how many stopped where some
// still resist.
void quell_resistance(rc::Cpu& c, City city) {
	const IdList zs = city.citizens();
	int32_t resisting = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(c, zs.object(i));
		if (z && z.status()) ++resisting;
	}
	const int32_t per_unit = Ptr<biq::Difficulty>(c.mem, globals::scenario_difficulties)[u32(
		of<int32_t>(c, globals::players_difficulty, city.owner()))].quelled_citizens();
	const int32_t units = direct<map::count_units_at>(c, int32_t{city.x()}, int32_t{city.y()}, quelling_units, -1, 0, -1);
	const auto tries = static_cast<int32_t>(u32(units) * u32(per_unit));
	int32_t ended = 0;
	for (int32_t k = 0; k < tries; ++k) {
		if (resisting <= 0) return;
		for (int32_t i = 0; i <= zs.last(); ++i) {
			const Citizen z(c, zs.object(i));
			if (!z || !z.status()) continue;
			if (!direct<citizens::update_resistance>(c, z, false)) {
				--resisting;
				++ended;
			}
			break;
		}
	}
	if (resisting <= 0 || ended <= 0 || !on_screen(c, city)) return;
	call(c, civ3_text_param_int, {0, u32(ended)});
	call_method(c, civ3_main_screen_map_message, globals::main_screen,
	            {u32(city.x()), u32(city.y()), globals::str_resistancequelled, pause});
}

// Each building it has, not obsolete, that makes a unit counts its timer up
// to its frequency, then makes the unit where the city has the building's
// resources, of the experience of the city's buildings, which the screen's
// player hears of.
void produce_units(rc::Cpu& c, City city) {
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true)) continue;
		const int32_t tech = building(c, b).obsolete_by();
		if (tech >= 0 && direct<players::has_tech>(c, player(c, city.owner()), tech)) continue;
		const Building bldg = building(c, b);
		if (!(bldg.flags() & Building::produces_unit)) continue;
		Field<int32_t> timer = city.timers()[u32(b)];
		if (timer < bldg.unit_frequency() - 1) {
			timer += 1;
			continue;
		}
		const int32_t type = bldg.unit_produced();
		if (type == -1) continue;
		bool has = true;
		for (uint32_t k = 0; k < 2 && has; ++k) {
			const int32_t r = bldg.required_resources()[k];
			if (r != -1 && !direct<has_resource>(c, city, r)) has = false;
		}
		if (!has) continue;
		timer = 0;
		const Unit u(c, call_method(c, civ3_player_spawn_unit, player(c, city.owner()).addr,
		                            {u32(type), u32(city.x()), u32(city.y()), none, none, 0, 0, none}));
		if (!u) continue;
		const auto record = Ptr<UnitType>(c.mem, globals::scenario_unit_types)[u32(type)];
		const int32_t level = direct<unit_experience>(c, city, gaddr<UnitType>(record.addr));
		u.experience() = level < 0 ? 0 : level > most_experienced ? most_experienced : level;
		if (!on_screen(c, city)) continue;
		call(c, civ3_text_param_string, {0, bldg.name().addr, none, none});
		call(c, civ3_text_param_string, {1, city.name().addr, none, none});
		call(c, civ3_text_param_string, {2, record.name().addr, none, none});
		call_method(c, civ3_main_screen_map_message, globals::main_screen,
		            {u32(city.x()), u32(city.y()), globals::str_bldg_prods_unit, pause});
	}
}

} // namespace civ3::cities

CIV3_ADAPTER(city_unit_experience, civ3::cities::unit_experience);
CIV3_ADAPTER(city_quell_resistance, civ3::cities::quell_resistance);
CIV3_ADAPTER(city_produce_units, civ3::cities::produce_units);
