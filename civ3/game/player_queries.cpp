// The players' queries of techs, wonders and sight
// (civ3/include/civ3/game/player.h). The original inlines the test of
// a known tech and the city list's lookup in each.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/engine/audio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

CIV3_GLOBAL(the_colony_list, colony_list, IdList);
CIV3_GLOBAL(the_airbase_list, airbase_list, IdList);
CIV3_GLOBAL(the_radar_tower_list, radar_tower_list, IdList);

CIV3_GLOBAL(interface_sounds, interface_sounds, civ3::embed<civ3::SoundProxy>[63]);

// The player's bit in the masks by player, as `shl` takes the count: modulo 32.
uint32_t bit(const Player& p) { return 1u << (static_cast<uint32_t>(p.id().get()) & 31); }

// Its bit in the game's mask of the players that know the tech, which nothing
// checks the index of.
bool knows(const Cpu& c, uint32_t mask, int32_t tech) {
	return static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[static_cast<uint32_t>(tech)].get()) & mask;
}

// A great wonder is obsolete for a player that knows its obsolete_by tech,
// which the tech count is never.
bool obsolete(const Cpu& c, const Player& p, const civ3::biq::Building& b) {
	const int32_t tech = b.obsolete_by();
	return tech != -1 && tech != civ3::the_scenario(c).tech_count() && knows(c, bit(p), tech);
}

// The building's government is any, or the player's.
bool allowed(const Player& p, const civ3::biq::Building& b) {
	const int32_t required = b.required_government();
	return required == -1 || required == p.government();
}

City great_wonder_city(Cpu& c, int32_t building) {
	return civ3::find_city(civ3::the_city_list(c), civ3::direct<civ3::game::wonder_city>(c, civ3::the_game(c), building));
}

City small_wonder_city(const Cpu& c, const Player& p, int32_t building) {
	return civ3::find_city(civ3::the_city_list(c), p.small_wonder_cities()[static_cast<uint32_t>(building)]);
}

// Whether a wonder's city counts: the player's (its owner's byte against the
// whole id), and `only` unless that is none.
bool counts(const Player& p, const City& city, const City& only) {
	return city && (!only || city == only) && static_cast<uint32_t>(city.owner().get()) == static_cast<uint32_t>(p.id().get());
}

// The landmass of (x, y), whose tile the original finds by tile_at's index,
// inlined, from coordinates that are words.
int16_t landmass_at(Cpu& c, int32_t x, int32_t y) {
	const civ3::Map map = civ3::the_map(c);
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                        ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const civ3::Tile t = civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
	return t.get_landmass(c);
}

// The player's colonies, airbases or radar towers on a landmass: their
// list's objects of its own (the owner's byte against the whole id).
int32_t buildings_on(Cpu& c, const Player& p, const IdList& buildings, int32_t landmass) {
	int32_t n = 0;
	for (int32_t i = 0; i <= buildings.last(); ++i) {
		const civ3::MapBuilding b(c, buildings.object(i).as<civ3::MapBuilding>());
		if (!b || static_cast<uint32_t>(b.owner().get()) != static_cast<uint32_t>(p.id().get())) continue;
		if (landmass_at(c, b.x(), b.y()) == landmass) ++n;
	}
	return n;
}

} // namespace

namespace civ3::players {

// The unit list's last slot is read once, before the loop.
int32_t units_in_state_at(Cpu& c, Player p, int32_t state, int32_t x, int32_t y) {
	const IdList units = the_unit_list(c);
	const int32_t last = units.last();
	int32_t n = 0;
	for (int32_t i = 0; i <= last; ++i) {
		const Unit u(c, units.object(i).as<Unit>());
		if (u && u.owner() == p.id() && u.x() == x && u.y() == y && u.state() == state) ++n;
	}
	return n;
}

int32_t units_in_state_on(Cpu& c, Player p, int32_t state, int32_t landmass) {
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u(c, units.object(i).as<Unit>());
		if (!u || u.owner() != p.id()) continue;
		if (landmass_at(c, u.x(), u.y()) == landmass && u.state() == state) ++n;
	}
	return n;
}

int32_t capital_landmass(Cpu& c, Player p) {
	const City capital = find_city(the_city_list(c), p.capital());
	if (!capital) return -1;
	return landmass_at(c, capital.x(), capital.y());
}

// Its own index stands for it, not its id.
int32_t rivals_on_landmass(Cpu& c, Player p, int32_t landmass) {
	const uint32_t in_game = the_game(c).player_bits();
	int32_t n = 0;
	for (uint32_t q = 1; q < Player::count; ++q) {
		const Player other = player(c, q);
		if (!(in_game & (1u << (static_cast<uint32_t>(other.id().get()) & 31)))) continue;
		if (static_cast<int32_t>(q) == p.id()) continue;
		if (other.cities_on_landmass()[static_cast<uint32_t>(landmass)] > 0) ++n;
	}
	return n;
}

// Of the other players' cities, those city_on_sea says are on the sea (the
// owner's byte against the whole id).
int32_t foreign_cities_on(Cpu& c, Player p, int32_t sea) {
	const IdList cities = the_city_list(c);
	int32_t n = 0;
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || static_cast<uint32_t>(city.owner().get()) == static_cast<uint32_t>(p.id().get())) continue;
		if (direct<cities::on_sea>(c, city, sea)) ++n;
	}
	return n;
}

// The owner as it sees it, as units::owner_seen_by gives it, which the
// original inlines twice, asking the ability each time.
bool is_hostile_unit(Cpu& c, Player p, Unit u) {
	const auto seen_owner = [&] {
		const int32_t id = p.id();
		return direct<units::has_ability>(c, u, biq::UnitType::hidden_nationality) && id != -1 && id != 0 && id != u.owner() ? 0 : u.owner();
	};
	if (p.at_war()[static_cast<uint32_t>(seen_owner())]) return true;
	return (p.contact()[static_cast<uint32_t>(seen_owner())] & Player::war_plotted) != 0;
}

int32_t colonies_on_landmass(Cpu& c, Player p, int32_t landmass) {
	return buildings_on(c, p, the_colony_list(c), landmass);
}
int32_t airbases_on_landmass(Cpu& c, Player p, int32_t landmass) {
	return buildings_on(c, p, the_airbase_list(c), landmass);
}
int32_t radar_towers_on_landmass(Cpu& c, Player p, int32_t landmass) {
	return buildings_on(c, p, the_radar_tower_list(c), landmass);
}

static bool has_tech_for_mask(Cpu& c, int32_t tech, auto mask) {
	if (tech == -1) return true;
	if (tech == the_scenario(c).tech_count()) return false;
	return knows(c, mask(), tech);
}

bool has_tech(Cpu& c, Player p, int32_t tech) {
	return has_tech_for_mask(c, tech, [&] { return bit(p); });
}

bool viewer_has_tech(Cpu& c, int32_t viewer, int32_t tech) {
	if (viewer != -1) return direct<has_tech>(c, player(c, static_cast<uint32_t>(viewer)), tech);
	// ai_airdrop_value (0x0044b870) asks resource_visible_to for the holder
	// of an empty tile. For player -1, has_tech (0x00561440) gets its bit
	// from 0xa52e98 - 0x20e4 + 0x1c, interface_sounds[26] + 0x20.
	return has_tech_for_mask(c, tech, [&] { return 1u << (interface_sounds(c)[26].properties()[5] & 31); });
}

// The tech count and the arrays are read once, before the loop.
bool knows_tech_with_flags(Cpu& c, Player p, uint32_t flags) {
	const Scenario scenario = the_scenario(c);
	const int32_t n = scenario.tech_count();
	const Ptr<biq::Tech> all = scenario.techs();
	for (int32_t i = 0; i < n; ++i) {
		if ((all[static_cast<uint32_t>(i)].flags() & flags) == flags && knows(c, bit(p), i)) return true;
	}
	return false;
}

// A building that is a great wonder takes the first branch, whatever its
// small wonder bit, and only there do obsolete wonders not count; the
// original tests the government a second time there, against the same value.
int32_t count_wonders_with_flag(Cpu& c, Player p, uint32_t flags, City city) {
	int32_t count = 0;
	for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
		const biq::Building bldg = the_scenario(c).buildings()[static_cast<uint32_t>(b)];
		if (!allowed(p, bldg) || !(bldg.wonder_flags() & flags)) continue;
		City at{c, 0};
		if (bldg.characteristics() & biq::Building::wonder) {
			if (obsolete(c, p, bldg)) continue;
			at = great_wonder_city(c, b);
		} else if (bldg.characteristics() & biq::Building::small_wonder) {
			at = small_wonder_city(c, p, b);
		} else {
			continue;
		}
		if (counts(p, at, city)) ++count;
	}
	return count;
}

// Here a small wonder's bit takes the first branch, and obsolete great
// wonders count too.
int32_t count_wonders_with_small_flag(Cpu& c, Player p, uint32_t flags, City city) {
	int32_t count = 0;
	for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
		const biq::Building bldg = the_scenario(c).buildings()[static_cast<uint32_t>(b)];
		if (!allowed(p, bldg) || !(bldg.small_wonder_flags() & flags)) continue;
		City at{c, 0};
		if (bldg.characteristics() & biq::Building::small_wonder) {
			at = small_wonder_city(c, p, b);
		} else if (bldg.characteristics() & biq::Building::wonder) {
			at = great_wonder_city(c, b);
		} else {
			continue;
		}
		if (counts(p, at, city)) ++count;
	}
	return count;
}

bool has_wonder_doubling_happiness_of(Cpu& c, Player p, int32_t building) {
	for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
		const biq::Building bldg = the_scenario(c).buildings()[static_cast<uint32_t>(b)];
		if (!(bldg.characteristics() & biq::Building::wonder) || bldg.doubles_happiness_of() != building ||
		    !allowed(p, bldg) || obsolete(c, p, bldg))
			continue;
		if (counts(p, great_wonder_city(c, b), City{c, 0})) return true;
	}
	return false;
}

// Whether one of its cities has the great wonder: the game's city of it,
// owned by it.
bool has_wonder(Cpu& c, Player p, int32_t building) {
	const City city = great_wonder_city(c, building);
	return city && int32_t{city.owner()} == p.id();
}

// The original inlines tile_at's index, unchecked, and looks the tile up once
// for each of the four masks, the same tile each time.
bool sees_tile(Cpu& c, Player p, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                        ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile t = direct<map::tile>(c, map, static_cast<int32_t>(index));
	const uint32_t seen = t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon();
	return (seen & bit(p)) != 0;
}

// Neither the barbarians count it nor are counted, nor a player itself.
// The original reads the other's relations from the first player's.
void count_aggression(rc::Cpu& c, Player p, int32_t other, int32_t n) {
	if (p.id() == 0) return;
	const Player o = player(c, static_cast<uint32_t>(other));
	if (o.id() == 0 || other == p.id()) return;
	o.relations()[static_cast<uint32_t>(p.id().get())][Player::aggression] += n;
	o.relations()[static_cast<uint32_t>(p.id().get())][Player::aggression_now] += n;
}

// Its count of each of the first twenty strategies that the type has, less
// n and not below 0.
void unit_type_lost(rc::Cpu& c, Player p, int32_t type, int32_t n) {
	constexpr uint32_t strategies = 20;
	for (uint32_t k = 0; k < strategies; ++k) {
		const biq::UnitType t = the_scenario(c).unit_types()[static_cast<uint32_t>(type)];
		if (!(t.ai_strategies() & 1u << k)) continue;
		const auto v = static_cast<int32_t>(static_cast<uint32_t>(p.units_by_strategy()[k].get()) - static_cast<uint32_t>(n));
		p.units_by_strategy()[k] = static_cast<int16_t>(v < 0 ? 0 : v);
	}
}

int32_t happiness(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0;
	int32_t total = 0;
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = find_city(the_city_list(c), i);
		if (!city || int32_t{city.owner()} != p.id()) continue;
		total -= direct_at<cities::citizens_in_mood>(c, depth, city, Citizen::resisting);
		total -= direct_at<cities::citizens_in_mood>(c, depth, city, Citizen::unhappy);
		total += direct_at<cities::citizens_in_mood>(c, depth, city, Citizen::happy);
	}
	return total;
}

} // namespace civ3::players

CIV3_ADAPTER(player_happiness, civ3::players::happiness);
CIV3_ADAPTER(player_has_tech, civ3::players::has_tech);
CIV3_ADAPTER(player_count_aggression, civ3::players::count_aggression);
CIV3_ADAPTER(player_unit_type_lost, civ3::players::unit_type_lost);
CIV3_ADAPTER(player_knows_tech_with_flags, civ3::players::knows_tech_with_flags);
CIV3_ADAPTER(player_count_wonders_with_flag, civ3::players::count_wonders_with_flag);
CIV3_ADAPTER(player_count_wonders_with_small_flag, civ3::players::count_wonders_with_small_flag);
CIV3_ADAPTER(player_has_wonder_doubling_happiness_of, civ3::players::has_wonder_doubling_happiness_of);
CIV3_ADAPTER(player_sees_tile, civ3::players::sees_tile);
CIV3_ADAPTER(player_has_wonder, civ3::players::has_wonder);
CIV3_ADAPTER(player_units_in_state_at, civ3::players::units_in_state_at);
CIV3_ADAPTER(player_is_hostile_unit, civ3::players::is_hostile_unit);
CIV3_ADAPTER(player_units_in_state_on, civ3::players::units_in_state_on);
CIV3_ADAPTER(player_capital_landmass, civ3::players::capital_landmass);
CIV3_ADAPTER(player_rivals_on_landmass, civ3::players::rivals_on_landmass);
CIV3_ADAPTER(player_foreign_cities_on, civ3::players::foreign_cities_on);
CIV3_ADAPTER(player_colonies_on_landmass, civ3::players::colonies_on_landmass);
CIV3_ADAPTER(player_airbases_on_landmass, civ3::players::airbases_on_landmass);
CIV3_ADAPTER(player_radar_towers_on_landmass, civ3::players::radar_towers_on_landmass);
