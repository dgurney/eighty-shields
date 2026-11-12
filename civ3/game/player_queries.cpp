// The players' queries of techs, wonders and sight
// (civ3/include/civ3/game/player.h). The original inlines the test of
// a known tech and the city list's lookup in each.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

namespace {

using civ3::City;
using civ3::Player;
using rc::Cpu;

int32_t tech_count(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_tech_count); }
int32_t building_count(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
civ3::Ptr<civ3::biq::Tech> techs(const Cpu& c) { return {c.mem, civ3::globals::scenario_techs}; }
civ3::Ptr<civ3::biq::Building> buildings(const Cpu& c) { return {c.mem, civ3::globals::scenario_buildings}; }

// The player's bit in the masks by player, as `shl` takes the count: modulo 32.
uint32_t bit(const Player& p) { return 1u << (static_cast<uint32_t>(p.id().get()) & 31); }

// Its bit in the game's mask of the players that know the tech, which nothing
// checks the index of.
bool knows(const Cpu& c, const Player& p, int32_t tech) {
	return static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[static_cast<uint32_t>(tech)].get()) & bit(p);
}

// A great wonder is obsolete for a player that knows its obsolete_by tech,
// which the tech count is never.
bool obsolete(const Cpu& c, const Player& p, const civ3::biq::Building& b) {
	const int32_t tech = b.obsolete_by();
	return tech != -1 && tech != tech_count(c) && knows(c, p, tech);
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

} // namespace

namespace civ3::players {

bool has_tech(Cpu& c, Player p, int32_t tech) {
	if (tech == -1) return true;
	if (tech == tech_count(c)) return false;
	return knows(c, p, tech);
}

// The tech count and the arrays are read once, before the loop.
bool knows_tech_with_flags(Cpu& c, Player p, uint32_t flags) {
	const int32_t n = tech_count(c);
	const auto all = techs(c);
	for (int32_t i = 0; i < n; ++i) {
		if ((all[static_cast<uint32_t>(i)].flags() & flags) == flags && knows(c, p, i)) return true;
	}
	return false;
}

// A building that is a great wonder takes the first branch, whatever its
// small wonder bit, and only there do obsolete wonders not count; the
// original tests the government a second time there, against the same value.
int32_t count_wonders_with_flag(Cpu& c, Player p, uint32_t flags, City city) {
	int32_t count = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		const biq::Building bldg = buildings(c)[static_cast<uint32_t>(b)];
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
	for (int32_t b = 0; b < building_count(c); ++b) {
		const biq::Building bldg = buildings(c)[static_cast<uint32_t>(b)];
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
	for (int32_t b = 0; b < building_count(c); ++b) {
		const biq::Building bldg = buildings(c)[static_cast<uint32_t>(b)];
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
		const auto t = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[static_cast<uint32_t>(type)];
		if (!(t.ai_strategies() & 1u << k)) continue;
		const auto v = static_cast<int32_t>(static_cast<uint32_t>(p.units_by_strategy()[k].get()) - static_cast<uint32_t>(n));
		p.units_by_strategy()[k] = static_cast<int16_t>(v < 0 ? 0 : v);
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_has_tech, civ3::players::has_tech);
CIV3_ADAPTER(player_count_aggression, civ3::players::count_aggression);
CIV3_ADAPTER(player_unit_type_lost, civ3::players::unit_type_lost);
CIV3_ADAPTER(player_knows_tech_with_flags, civ3::players::knows_tech_with_flags);
CIV3_ADAPTER(player_count_wonders_with_flag, civ3::players::count_wonders_with_flag);
CIV3_ADAPTER(player_count_wonders_with_small_flag, civ3::players::count_wonders_with_small_flag);
CIV3_ADAPTER(player_has_wonder_doubling_happiness_of, civ3::players::has_wonder_doubling_happiness_of);
CIV3_ADAPTER(player_sees_tile, civ3::players::sees_tile);
CIV3_ADAPTER(player_has_wonder, civ3::players::has_wonder);
