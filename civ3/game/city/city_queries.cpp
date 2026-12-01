// The cities' queries (civ3/include/civ3/game/city.h): the improvements a
// city has and can build, its resources, trade, maintenance, commerce and
// growth, the tiles it controls, the unit types it can build, and the defence
// bonus of its buildings and of the buildings at a place.
//
// The original reads the owner's fields at addresses of their own (the
// players_ globals), which the tester keeps apart from `players`, and
// inlines the look-ups of the owner's improvements without building them,
// of the city list and of the tiles around a city. Where the original passes
// the address of a local or of an argument slot (neighbor_offset's offsets,
// the walk's next slot), it stays where the original has it, and the calls
// are below it; what else it keeps in its frame and its argument slots,
// which its `ret` pops, nothing reads.

#include "civ3/game/interface.h"
#include "civ3/raw.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/city.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/constants.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include <algorithm>
#include <climits>
#include <cstring>
#include <utility>

#include <bit>

namespace {

using civ3::Bitmap;
using civ3::City;
using civ3::Espionage;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::PlayerHash;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::UnitType;
// The tiles a city works, neighbor_offset's first 21, and the sizes of a
// sea that is no lake.
constexpr int32_t city_tiles = 21, lake_size = 20;
// The commercial buildings' maintenance that a wonder pays: the flag that
// count_wonders_with_flag looks for.
constexpr uint32_t pays_trade_maintenance = Building::pays_trade_maintenance;
// The status bit of a city whose shields the strict rules keep for its
// order [what: not known].
constexpr uint32_t status_10 = 0x10;
// The bonus a tile that one of the player's radar towers covers adds.
constexpr int32_t radar_bonus = 25;

int32_t city_level_max_size(civ3::GameState& rules_state, uint32_t level) {
	return rules_state.scenario.rules.city_level_max_size[level];
}

PlayerHash* owner_hash(civ3::GameState& rules_state, City* city) {
	return &civ3::player(rules_state, city->owner)->hash;
}

// The tile's index as the original inlines tile_at's, unchecked, of 16-bit
// coordinates.

// Whether the owner's table of improvements without building them has
// `key`: from the bucket key_index gives, each in turn round to it, for a
// table with buckets.
bool owner_auto_has(civ3::GameState& rules_state, City* city, int32_t key) {
	PlayerHash* h = owner_hash(rules_state, city);
	if (!h->buckets) return false;
	const uint32_t start = h->bucket_for(key);
	const auto key_at = [&](uint32_t i) { return h->buckets[static_cast<int32_t>(i)].key; };
	if (key_at(start) == key) return true;
	const int32_t count = h->bucket_count;
	for (int32_t i = static_cast<int32_t>(start);;) {
		i = i + 1 < count ? i + 1 : 0;
		if (static_cast<uint32_t>(i) == start) return false;
		if (key_at(static_cast<uint32_t>(i)) == key) return true;
	}
}

// The key of a building on the landmass of the city's tile.
int32_t landmass_key(civ3::GameState& rules_state, City* city, int32_t b) {
	const int32_t landmass = civ3::map::tile_at(rules_state, city->x, city->y)->landmass_of();
	return static_cast<int32_t>((static_cast<uint32_t>(landmass) + 1) * static_cast<uint32_t>(rules_state.scenario.building_count) + static_cast<uint32_t>(b));
}

// Whether the owner knows the tech that makes a building obsolete, which
// none below 0 does.
bool obsolete(civ3::GameState& rules_state, City* city, int32_t b) {
	const int32_t tech = civ3::scenario::building(rules_state, b)->obsolete_by;
	return tech >= 0 && civ3::player(rules_state, city->owner)->has_tech(rules_state, tech);
}

// How many of the buildings it has, of those that are not obsolete, have a
// flag; the building count is read again after each.
int32_t count_with(civ3::GameState& rules_state, City* city, uint32_t flag) {
	int32_t count = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true) || obsolete(rules_state, city, b)) continue;
		if (civ3::scenario::building(rules_state, b)->flags & flag) ++count;
	}
	return count;
}

// The first building with a flag, or -1.
int32_t first_with(civ3::GameState& rules_state, uint32_t flag) {
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (civ3::scenario::building(rules_state, b)->flags & flag) return b;
	return -1;
}

// Whether the sea a city is on has more than 20 tiles: `sea` is the
// landmass, or -1 for none.
bool on_large_sea(civ3::GameState& rules_state, int32_t sea) {
	return sea != -1 && rules_state.scenario.map.continents[sea].tile_count > lake_size;
}

// Whether the city is a town: no larger than both the town's and the
// city's largest size, which the original compares in that order.
bool larger_than_town(civ3::GameState& rules_state, City* city) {
	const int32_t size = city->population.size;
	return size > city_level_max_size(rules_state, 1) || size > city_level_max_size(rules_state, 0);
}

// A coordinate plus an offset, wrapped once around a size as the original
// inlines it where the map wraps that way.

// What an improvement costs the city's owner.
int32_t improvement_cost(civ3::GameState& rules_state, City* city, int32_t b) {
	return civ3::player(rules_state, city->owner)->improvement_cost(rules_state, b, false);
}
// The tech flags of a sale's shields toward an order and of the halved
// cost of wealth [what: not known].
constexpr uint32_t sale_into_order = 0x40, halves_wealth_cost = 0x1000;
// Whether a bombardment can destroy a building: no wonder, small wonder,
// palace, aqueduct or hospital.
bool destructible(civ3::GameState& rules_state, int32_t b) {
	Building* bldg = civ3::scenario::building(rules_state, b);
	if (bldg->characteristics & (Building::wonder | Building::small_wonder)) return false;
	return !(bldg->flags & (Building::center_of_empire | Building::allows_city_level_2 | Building::allows_city_level_3));
}
// The n-th tile around the city, through neighbor_offset into `dx` and
// `dy`, wrapped as the original inlines it.
std::pair<int32_t, int32_t> around(civ3::GameState& rules_state, int32_t& dx, int32_t& dy, int32_t n, City* city) {
	civ3::map::neighbor_offset(n, &dx, &dy);
	Map* map = &rules_state.scenario.map;
	const int32_t x = civ3::map::wrap_coord(city->x + dx, map->width, map->wrap_flags & Map::wraps_x);
	const int32_t y = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
	return {x, y};
}
// One of its kinds of commerce, of the yields from `first`; with
// `science_age`, kind 1's a quarter more, truncated, while its owner's
// science age lasts.
int32_t aged_commerce(civ3::GameState& rules_state, City* city, int32_t kind, bool science_age, uint32_t first) {
	const int32_t v = city->yields[static_cast<int32_t>(first + static_cast<uint32_t>(kind))];
	if (kind != 1 || !science_age || !civ3::player(rules_state, city->owner)->in_science_age(rules_state)) return v;
	return civ3::ftol(static_cast<double>(v) * static_cast<double>(civ3::float_1_25.get()));
}

} // namespace

bool civ3::Bitmap::contains(int32_t i) {
	Bitmap* bits = this;
	return (bits->bits[i >> 3] & 1u << (i & 7)) != 0;
}

void civ3::Bitmap::set(int32_t i, bool on) {
	Bitmap* bits = this;
	const uint32_t at = static_cast<uint32_t>(i >> 3);
	const auto mask = static_cast<uint8_t>(1u << (i & 7));
	bits->bits[static_cast<int32_t>(at)] = static_cast<uint8_t>(on ? bits->bits[static_cast<int32_t>(at)] | mask : bits->bits[static_cast<int32_t>(at)] & ~mask);
}

void civ3::Bitmap::init(int32_t count, bool clear) {
	Bitmap* bits = this;
	bits->bit_count = count;
	bits->byte_count = static_cast<int32_t>(static_cast<uint32_t>(count) + 7) / 8;
	if (clear) std::memset(civ3::raw_bytes(&bits->bits), 0, sizeof(Bitmap::bits));
}

bool civ3::City::has_improvement(civ3::GameState& rules_state, int32_t b, bool include_auto) {
	City* city = this;
	if (b == -1) return true;
	const int32_t required = civ3::scenario::building(rules_state, b)->required_government;
	if (required != -1 && required != civ3::player(rules_state, city->owner)->government) return false;
	if (include_auto && (owner_auto_has(rules_state, city, b) || owner_auto_has(rules_state, city, landmass_key(rules_state, city, b))))
		return true;
	return city->improvements.contains(b);
}

bool civ3::City::improvement_obsolete(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	return obsolete(rules_state, city, b);
}

// More production (none once obsolete), then less maintenance, then less
// pollution.
bool civ3::City::improvement_beats(civ3::GameState& rules_state, int32_t b, int32_t production, int32_t maintenance, int32_t pollution) {
	City* city = this;
	Building* r = civ3::scenario::building(rules_state, b);
	const int32_t own = city->improvement_obsolete(rules_state, b) ? 0 : r->production;
	if (own != production) return own > production;
	if (r->maintenance != maintenance) return r->maintenance < maintenance;
	return r->pollution < pollution;
}

// The capital is the city list's, inlined; without a route to it, a city's
// own resources count. The count of the offers is called, and not used.
bool civ3::City::has_resource(civ3::GameState& rules_state, int32_t r) {
	City* city = this;
	if (r == -1 || r >= rules_state.scenario.resource_count) return false;
	const auto own = [&] { return (city->resources & 1u << (r & 31)) != 0; };
	const int32_t capital = civ3::player(rules_state, city->owner)->capital;
	if (capital == -1) return own();
	City* at = find_city(&rules_state.city_list, capital);
	if (!rules_state.trade_net.connected(city, at, static_cast<int32_t>(city->owner)))
		return own();
	if (civ3::player(rules_state, city->owner)->imports_resource(rules_state, r)) return true;
	const int32_t id = civ3::player(rules_state, city->owner)->id;
	if (!(rules_state.game.player_bits & 1u << (id & 31)) || !own()) return false;
	civ3::player(rules_state, city->owner)->count_resource_offers(rules_state, r);
	return false;
}

bool civ3::City::can_trade_via_air(civ3::GameState& rules_state) {
	City* city = this;
	return count_with(rules_state, city, Building::allows_air_trade) > 0;
}

bool civ3::City::can_trade_via_water(civ3::GameState& rules_state) {
	City* city = this;
	return count_with(rules_state, city, Building::allows_water_trade) > 0;
}

int32_t civ3::City::improvement_maintenance(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	if (owner_hash(rules_state, city)->look_up(b, static_cast<int32_t*>(nullptr))) return 0;
	if (owner_auto_has(rules_state, city, landmass_key(rules_state, city, b))) return 0;
	if (civ3::player(rules_state, city->owner)->count_wonders_with_flag(rules_state, pays_trade_maintenance, nullptr) > 0 &&
	    (civ3::scenario::building(rules_state, b)->characteristics & Building::commercial))
		return 0;
	return civ3::scenario::building(rules_state, b)->maintenance;
}

// The original indexes the yields unchecked.
int32_t civ3::City::net_commerce(civ3::GameState& rules_state, int32_t kind, bool science_age) {
	City* city = this;
	const int32_t sum = city->yields[static_cast<int32_t>(static_cast<uint32_t>(kind) + 6)] + city->yields[static_cast<int32_t>(static_cast<uint32_t>(kind) + 9)];
	if (kind != 1 || !science_age || !civ3::player(rules_state, city->owner)->in_science_age(rules_state)) return sum;
	return civ3::ftol(static_cast<double>(sum) * static_cast<double>(civ3::float_1_25.get()));
}

// The offsets are locals 0xc and 8 below the entry esp (the original's 0x10
// and 0xc), the walk's next slot n's argument slot.
bool civ3::City::controls_tile(civ3::GameState& rules_state, int32_t n, bool consider_enemies) {
	City* city = this;
	int32_t n_slot_storage = n;
	if (n == 0) return true;
	if (n >= city_tiles) return false;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	map::neighbor_offset(n, &dx, &dy);
	Map* map = &rules_state.scenario.map;
	const int32_t x = map->wrap_x(city->x + dx);
	const int32_t y = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return false;
	if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->get_territory()) != city->owner)
		return false;
	if (!consider_enemies || !map->in_bounds(x, y)) return true;
	const units::Stack s{&n_slot_storage};
	for (int32_t slot = s.first(rules_state, civ3::map::tile_at(rules_state, x, y)); slot != -1; slot = s.after(rules_state)) {
		IdList* units = &rules_state.unit_list;
		Unit* u = find_unit(units, slot);
		if (!u) continue;
		if (u->attack_strength(rules_state) <= 0 && u->defence_strength(rules_state) <= 0)
			continue;
		if (civ3::player(rules_state, city->owner)->is_enemy_unit(rules_state, u) &&
		    u->is_visible_to(rules_state, -1, 1u))
			return false;
	}
	return true;
}

int32_t civ3::City::requires_improvement_to_grow(civ3::GameState& rules_state) {
	City* city = this;
	if (city->population.size >= city_level_max_size(rules_state, 0) && count_with(rules_state, city, Building::allows_city_level_2) == 0 &&
	    !rules_state.scenario.map.has_fresh_water(city->x, city->y)) {
		const int32_t b = first_with(rules_state, Building::allows_city_level_2);
		if (b != -1) return b;
	}
	if (city->population.size >= city_level_max_size(rules_state, 1) && count_with(rules_state, city, Building::allows_city_level_3) == 0)
		return first_with(rules_state, Building::allows_city_level_3);
	return -1;
}

// The recursion over the upgrades passes `exclude_upgradable` as 0.
bool civ3::City::can_build_unit(civ3::GameState& rules_state, int32_t type, bool exclude_upgradable, int32_t passed_on, uint32_t allow_kings) {
	City* city = this;
	if (!civ3::player(rules_state, city->owner)->can_build_unit(rules_state, type, passed_on, allow_kings != 0)) return false;
	if (exclude_upgradable &&
	    !(civ3::scenario::unit_type(rules_state, type)->has_ability(int32_t{UnitType::starts_golden_age}) &&
	      civ3::player(rules_state, city->owner)->golden_age_end == -1)) {
		for (int32_t up = civ3::scenario::unit_type(rules_state, type)->upgrade_to; up != -1; up = civ3::scenario::unit_type(rules_state, up)->upgrade_to)
			if (city->can_build_unit(rules_state, up, false, passed_on, allow_kings)) return false;
	}
	if (civ3::scenario::unit_type(rules_state, type)->unit_class == UnitType::sea &&
	    !on_large_sea(rules_state, rules_state.scenario.map.largest_adjacent_sea(city->x, city->y)))
		return false;
	for (uint32_t i = 0; i < 3; ++i) {
		const int32_t r = civ3::scenario::unit_type(rules_state, type)->required_resources[i];
		if (r != -1 && !city->has_resource(rules_state, r)) return false;
	}
	return !civ3::scenario::unit_type(rules_state, type)->has_ability(int32_t{UnitType::army}) ||
	       civ3::player(rules_state, city->owner)->count_wonders_with_small_flag(rules_state, Building::builds_armies_without_leader, city) != 0;
}

// The radius's offsets are locals 0x10 and 0xc below the entry esp.
bool civ3::City::can_build_improvement(civ3::GameState& rules_state, int32_t b, uint32_t strict) {
	City* city = this;
	Map* map = &rules_state.scenario.map;
	if (!civ3::player(rules_state, city->owner)->can_build_improvement(rules_state, b, static_cast<uint8_t>(strict) != 0)) return false;
	if (city->has_improvement(rules_state, b, true) || obsolete(rules_state, city, b)) return false;
	Building* bldg = civ3::scenario::building(rules_state, b);
	for (uint32_t i = 0; i < 2; ++i) {
		const int32_t r = bldg->required_resources[i];
		if (r != -1 && !city->has_resource(rules_state, r)) return false;
	}
	if ((bldg->characteristics & Building::coastal_installation) &&
	    !on_large_sea(rules_state, city->largest_adjacent_sea(rules_state)))
		return false;
	const int32_t required = bldg->required_building;
	if (required > -1 && bldg->required_building_count == 1 && !city->has_improvement(rules_state, required, true))
		return false;
	if ((bldg->flags & Building::allows_city_level_2) &&
	    static_cast<uint8_t>(static_cast<bool>(rules_state.scenario.map.has_fresh_water(city->x, city->y))))
		return false;
	if ((bldg->flags & Building::allows_city_level_3) && !larger_than_town(rules_state, city)) return false;
	if ((bldg->flags & Building::must_be_near_river) && !map->river_within(city->x, city->y, city_tiles)) return false;
	if ((bldg->flags & Building::must_be_near_water) && !map->river_within(city->x, city->y, city_tiles) && !map->lake_within(city->x, city->y, city_tiles))
		return false;
	if (bldg->bombard_defence > 0 && larger_than_town(rules_state, city)) return false;
	if (static_cast<uint8_t>(strict) && (city->status & status_10) && city->shields > 1 &&
	    !civ3::player(rules_state, city->owner)->improvement_is_plain(rules_state, b) &&
	    !(bldg->flags & Building::capitalization))
		return false;
	if ((bldg->small_wonder_flags & Building::reduces_corruption) &&
	    city->id == civ3::player(rules_state, city->owner)->capital)
		return false;
	if (bldg->flags & Building::required_resources_in_radius) {
		int32_t dy_storage{};
		int32_t dx_storage{};
		int32_t& dx = dx_storage, &dy = dy_storage;
		for (uint32_t i = 0; i < 2; ++i) {
			const int32_t r = bldg->required_resources[i];
			if (r == -1) continue;
			for (int32_t n = 0;; ++n) {
				if (n >= city_tiles) return false;
				map::neighbor_offset(n, &dx, &dy);
				const int32_t x = civ3::map::wrap_coord(city->x + dx, map->width, map->wrap_flags & Map::wraps_x);
				const int32_t y = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
				if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
				if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->get_territory()) != city->owner)
					continue;
				Tile* t = civ3::map::tile_at(rules_state, x, y);
				const uint32_t seen = static_cast<uint32_t>(t->resource_visible_to(rules_state, city->owner));
				if (static_cast<int32_t>(seen) == r) break;
			}
		}
	}
	return !owner_auto_has(rules_state, city, landmass_key(rules_state, city, b));
}

int32_t civ3::City::building_defence_bonus(civ3::GameState& rules_state) {
	City* city = this;
	int32_t best = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true) || obsolete(rules_state, city, b)) continue;
		Building* bldg = civ3::scenario::building(rules_state, b);
		if (larger_than_town(rules_state, city) && bldg->bombard_defence != 0) continue;
		uint32_t times = 1;
		if (bldg->bombard_defence > 0 &&
		    civ3::player(rules_state, city->owner)->count_wonders_with_flag(rules_state, uint32_t{Building::doubles_city_defences}, nullptr) != 0)
			times = 2;
		const auto bonus = static_cast<int32_t>(static_cast<uint32_t>(bldg->defence_bonus) * times);
		if (best <= bonus) best = bonus;
	}
	return best;
}

namespace civ3::cities {

// The improvements it has (or gets everywhere, with `include_auto`) that
// are not obsolete for its owner, as the original walks them, the count read
// again after each.
template <class F> void each_working(civ3::GameState& rules_state, City* city, bool include_auto, F&& f) {
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (city->has_improvement(rules_state, b, include_auto) && !obsolete(rules_state, city, b))
			if (f(b, civ3::scenario::building(rules_state, b))) return;
}

} // namespace civ3::cities

int32_t civ3::City::naval_power(civ3::GameState& rules_state) {
	City* city = this;
	int32_t sum = 0;
	cities::each_working(rules_state, city, true, [&](int32_t, Building* b) {
		sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(b->naval_power));
		return false;
	});
	return sum;
}

namespace civ3::cities {

bool working_with_flag(civ3::GameState& rules_state, City* city, uint32_t flag) {
	bool found = false;
	each_working(rules_state, city, true, [&](int32_t, Building* b) { return found = (b->flags & flag) != 0; });
	return found;
}

} // namespace civ3::cities

bool civ3::City::takes_special_bombard(civ3::GameState& rules_state) {
	City* city = this;
	return cities::working_with_flag(rules_state, city, Building::takes_special_bombard);
}

bool civ3::City::stops_stealth_attack(civ3::GameState& rules_state) {
	City* city = this;
	return cities::working_with_flag(rules_state, city, Building::stops_stealth_attack);
}

// The type's teleport action is in the special actions' word, as the
// telepad check's (unit_can_carry_by_telepad).
bool civ3::City::can_teleport(civ3::GameState& rules_state, Unit* u) {
	City* city = this;
	UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
	bool found = false;
	cities::each_working(rules_state, city, true, [&](int32_t k, Building* b) {
		if (!(b->flags & Building::unit_telepad)) return false;
		if (!(t->actions[UnitType::special_actions] & 0x10008000u)) return false;
		if (!t->building_telepads.contains(k)) return false;
		return found = city->teleports < 1;
	});
	return found;
}

void civ3::City::count_teleport(Unit*) {
	City* city = this;
	city->teleports += 1;
}

// The original walks the improvements a second time where the first finds
// none and it was asked whether one was destroyed, which finds none again;
// its flag of none destroyed is set only after a second walk that finds
// one, which none does.
int32_t civ3::City::naval_bombard_building(civ3::GameState& rules_state, uint8_t* none_destroyed) {
	City* city = this;
	if (none_destroyed) (*none_destroyed) = 0;
	int32_t best = 0, chosen = 0;
	for (int32_t pass = 0;; ++pass) {
		cities::each_working(rules_state, city, false, [&](int32_t k, Building* b) {
			if (b->naval_bombard_defence > best) {
				best = b->naval_bombard_defence;
				chosen = k;
			}
			return false;
		});
		if (best != 0) {
			if (pass == 0) {
				city->add_or_remove_improvement(rules_state, chosen, 0u, 0u);
			} else {
				(*none_destroyed) = 1;
			}
			return chosen;
		}
		if (!none_destroyed || pass == 1) return -1;
	}
}

// A land bombard's, in a town only: the improvement of the most
// bombard_defence, of any (one of none beats the -1 it starts from). Where
// it was asked whether one was destroyed and the first walk finds none, a
// second takes in the improvements it gets everywhere: one found there is
// not destroyed, the flag set.
int32_t civ3::City::bombard_building(civ3::GameState& rules_state, uint8_t* none_destroyed) {
	City* city = this;
	if (none_destroyed) (*none_destroyed) = 0;
	int32_t best = -1, chosen = -1;
	for (int32_t pass = 0;; ++pass) {
		const int32_t size = city->population.size;
		if (size <= rules_state.scenario.rules.city_level_max_size[1] &&
		    size <= rules_state.scenario.rules.city_level_max_size[0]) {
			cities::each_working(rules_state, city, pass != 0, [&](int32_t k, Building* b) {
				if (b->bombard_defence > best) {
					best = b->bombard_defence;
					chosen = k;
				}
				return false;
			});
		}
		if (best != -1) {
			if (pass == 0) {
				city->add_or_remove_improvement(rules_state, chosen, 0u, 0u);
			} else if (none_destroyed) {
				(*none_destroyed) = 1;
			}
			return chosen;
		}
		if (!none_destroyed || pass == 1) return chosen;
	}
}

// The type that one of `type` upgrades to in the city: the first along its
// upgrade_to chain that the city can build, or -1; of that one's base type
// (or itself), the type of the same AI strategies as `type`'s, the base
// type itself among them, or the base type where none has them.
int32_t civ3::City::upgrade_type(civ3::GameState& rules_state, int32_t type) {
	City* city = this;
	int32_t to = civ3::scenario::unit_type(rules_state, type)->upgrade_to;
	while (to != -1 && !city->can_build_unit(rules_state, to, true, 0, true)) to = civ3::scenario::unit_type(rules_state, to)->upgrade_to;
	if (to == -1) return to;
	if (civ3::scenario::unit_type(rules_state, to)->base_type != -1) to = civ3::scenario::unit_type(rules_state, to)->base_type;
	const int32_t count = rules_state.scenario.unit_type_count;
	for (int32_t t = 0; t < count; ++t) {
		if (t != to && civ3::scenario::unit_type(rules_state, t)->base_type != to) continue;
		if (civ3::scenario::unit_type(rules_state, type)->ai_strategies == civ3::scenario::unit_type(rules_state, t)->ai_strategies) return t;
	}
	return to;
}

// Whether the city shows an icon on the HUD: for the screen's player, an
// intelligence agency (a small wonder of allows_spy_missions) whose
// espionage of kind 2 can act; else being its owner's capital.
bool civ3::City::has_hud_icon(civ3::GameState& rules_state) {
	City* city = this;
	Player* owner = player(rules_state, city->owner);
	if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		if (owner->count_wonders_with_small_flag(rules_state, biq::Building::allows_spy_missions, city) > 0 &&
		    owner->espionage_record(1)->can_run_mission(rules_state))
			return true;
	}
	return city->id == civ3::player(rules_state, city->owner)->capital;
}

// Whether the city has barracks: a building of veteran_land_units that its
// owner has not made obsolete by the building's tech.
uint32_t civ3::City::has_barracks(civ3::GameState& rules_state) {
	City* city = this;
	int32_t n = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		const int32_t obsolete = civ3::scenario::building(rules_state, b)->obsolete_by;
		if (obsolete >= 0 && player(rules_state, city->owner)->has_tech(rules_state, obsolete)) continue;
		if (civ3::scenario::building(rules_state, b)->flags & Building::veteran_land_units) ++n;
	}
	return n > 0;
}

// Whether the screen's player can carry out espionage from the city's box:
// in its own city, with an intelligence agency and a spy's espionage that can
// act, or in its capital with a diplomat's; in another's capital, with an
// embassy there at peace, or with a spy planted.
uint8_t civ3::City::can_conduct_espionage(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t owner = city->owner, screen = civ3::game::the_interface().screen_player();
	Player* p = player(rules_state, owner);
	if (owner == screen) {
		if (p->count_wonders_with_small_flag(rules_state, biq::Building::allows_spy_missions, city) > 0 &&
		    p->espionage_record(1)->can_run_mission(rules_state))
			return 1;
		return city->id == p->capital && p->espionage_record(0)->can_run_mission(rules_state);
	}
	if (city->id != p->capital) return 0;
	Player* watcher = player(rules_state, screen);
	if (watcher->embassy[owner] && !watcher->at_war[owner]) return 1;
	return watcher->spy[owner] != 0;
}

int32_t civ3::City::count_improvements_with_flag(civ3::GameState& rules_state, uint32_t flag) {
	City* city = this;
	return count_with(rules_state, city, flag);
}

bool civ3::City::has_improvements(civ3::GameState& rules_state) {
	City* city = this;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (city->has_improvement(rules_state, b, false) && destructible(rules_state, b)) return true;
	return false;
}

bool civ3::City::has_unprotected_improvement(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	return city->has_improvement(rules_state, b, false) && destructible(rules_state, b);
}

int32_t civ3::City::improvement_gold(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	const int32_t cost = improvement_cost(rules_state, city, b);
	return civ3::checked_div(cost, rules_state.scenario.rules.shield_cost_in_gold, "City::improvement_gold");
}

int32_t civ3::City::improvement_shields(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	if (!civ3::player(rules_state, city->owner)->knows_tech_with_flags(rules_state, uint32_t{sale_into_order})) return 0;
	if (city->order.type == City::improvement &&
	    !civ3::player(rules_state, city->owner)->improvement_is_plain(rules_state, city->order.id))
		return 0;
	return improvement_cost(rules_state, city, b) / 4;
}

// The original tail-jumps to the owner's test with the order in its argument
// slot, which nothing reads after it.
bool civ3::City::can_take_outside_shields(civ3::GameState& rules_state, int32_t) {
	City* city = this;
	if (city->order.type != City::improvement) return true;
	return civ3::player(rules_state, city->owner)->improvement_is_plain(rules_state, city->order.id);
}

// A building that draws tourists (wonder_flags' bit 17 [likely]) earns
// commerce once it is more than a thousand years old, more by its age.
int32_t civ3::City::tourism(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	if (!(civ3::scenario::building(rules_state, b)->wonder_flags & Building::draws_tourists)) return 0;
	const auto age = city->buildings.age(rules_state, static_cast<uint32_t>(b));
	if (age <= 1000) return 0;
	if (age < 1500) return 2;
	if (age < 1750) return 4;
	if (age < 1875) return 6;
	if (age < 2000) return 8;
	if (age < 2250) return 10;
	return age >= 2500 ? 14 : 12;
}

// The gold a building that turns shields into gold makes of its shields: one
// for each shield_cost_in_gold of them, or each half of it with a tech of
// flag 0x1000 (at least 1), but 1 for fewer.
int32_t civ3::City::wealth_income(civ3::GameState& rules_state) {
	City* city = this;
	if (city->order.type != City::improvement) return 0;
	if (!(civ3::scenario::building(rules_state, city->order.id)->flags & Building::capitalization)) return 0;
	if (city->yields[City::shields_net] <= 0) return 0;
	const int32_t cost = rules_state.scenario.rules.shield_cost_in_gold;
	int32_t per = cost;
	if (civ3::player(rules_state, city->owner)->knows_tech_with_flags(rules_state, uint32_t{halves_wealth_cost})) {
		const int32_t half = cost / 2;
		per = half >= 1 ? half : 1;
	}
	const int32_t shields = city->yields[City::shields_net];
	if (per > shields) return 1;
	return civ3::checked_div(shields, per, "City::wealth_income");
}

int32_t civ3::City::bombard_defence(civ3::GameState& rules_state) {
	City* city = this;
	if (larger_than_town(rules_state, city)) return 0;
	int32_t best = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true) || obsolete(rules_state, city, b)) continue;
		const auto doubled = [&] {
			const int32_t wonders = civ3::player(rules_state, city->owner)->count_wonders_with_flag(rules_state, uint32_t{Building::doubles_city_defences}, nullptr);
			return static_cast<int32_t>(static_cast<uint32_t>(wonders + 1) * static_cast<uint32_t>(civ3::scenario::building(rules_state, b)->bombard_defence));
		};
		if (best > doubled()) continue;
		best = doubled();
	}
	return best;
}

bool civ3::City::is_walled_town(civ3::GameState& rules_state) {
	City* city = this;
	return !larger_than_town(rules_state, city) && city->bombard_defence(rules_state) > 0;
}

int32_t civ3::City::naval_bombard_defence(civ3::GameState& rules_state) {
	City* city = this;
	int32_t best = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true) || obsolete(rules_state, city, b)) continue;
		const int32_t d = civ3::scenario::building(rules_state, b)->naval_bombard_defence;
		if (best <= d) best = d;
	}
	return best;
}

int32_t civ3::City::air_defence(civ3::GameState& rules_state) {
	City* city = this;
	int32_t sum = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true) || obsolete(rules_state, city, b)) continue;
		sum = sum + civ3::scenario::building(rules_state, b)->air_power;
	}
	return sum;
}

bool civ3::City::reaches_capital(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t capital = civ3::player(rules_state, city->owner)->capital;
	if (capital == -1) return false;
	City* cap{static_cast<City*>(rules_state.city_list.object(capital))};
	return rules_state.trade_net.connected(city, cap, int32_t{city->owner});
}

int32_t civ3::City::largest_adjacent_sea(civ3::GameState& rules_state) {
	City* city = this;
	return static_cast<int32_t>(
		static_cast<uint32_t>(rules_state.scenario.map.largest_adjacent_sea(city->x, city->y)));
}

// The offsets are locals 8 and 4 below the entry esp.
bool civ3::City::on_sea(civ3::GameState& rules_state, int32_t sea) {
	City* city = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	for (int32_t n = 1; n < 9; ++n) {
		const auto [x, y] = around(rules_state, dx, dy, n, city);
		if (!rules_state.scenario.map.in_bounds(x, y)) continue;
		if (!static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water())) continue;
		if (static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_landmass()) == sea) return true;
	}
	return false;
}

// The x offset is the argument's slot, the y offset a local 4 below the
// entry esp.
bool civ3::City::tile_in_area(civ3::GameState& rules_state, int32_t n) {
	City* city = this;
	int32_t result_storage{};
	int32_t n_slot_storage = n;
	const auto [x, y] = around(rules_state, n_slot_storage, result_storage, n, city);
	if (!rules_state.scenario.map.in_bounds(x, y)) return false;
	return civ3::map::tile_at(rules_state, x, y)->city_area == city->id;
}

int32_t civ3::City::specialist_commerce(civ3::GameState& rules_state, int32_t kind, bool science_age) {
	City* city = this;
	return aged_commerce(rules_state, city, kind, science_age, City::specialist_luxury);
}

int32_t civ3::City::rate_commerce(civ3::GameState& rules_state, int32_t kind, bool science_age) {
	City* city = this;
	return aged_commerce(rules_state, city, kind, science_age, City::luxury);
}

// Nothing of an obsolete building but a wonder, nor of one the city has
// that another player built; doubled once the city's building is a thousand
// years old, halved (rounded up) for a mobilized player [likely].
int32_t civ3::Culture::building_points(civ3::GameState& rules_state, int32_t b, City* city) {
	Culture* self = this;
	const bool has = city->has_improvement(rules_state, b, false);
	if (city->improvement_obsolete(rules_state, b) && !(civ3::scenario::building(rules_state, b)->characteristics & Building::wonder))
		return 0;
	if (has && city->buildings.entries[b].civ != self->owner) return 0;
	int32_t points = civ3::scenario::building(rules_state, b)->culture;
	if (has && city->buildings.age(rules_state, static_cast<uint32_t>(b)) >= 1000)
		points = points + points;
	if (civ3::player(rules_state, self->owner)->mobilized == 1)
		points = (points + 1) / 2;
	return points;
}

bool civ3::PlayerHash::look_up(int32_t key, int32_t* value) {
	PlayerHash* h = this;
	if (!h->buckets) return false;
	const uint32_t start = h->bucket_for(key);
	const auto bucket = [&](uint32_t i) -> auto& {
		return h->buckets[static_cast<int32_t>(i)];
	};
	uint32_t i = start;
	while (bucket(i).key != key) {
		i = static_cast<int32_t>(i + 1) < h->bucket_count ? i + 1 : 0;
		if (i == start) return false;
	}
	if (value) (*value) = static_cast<int32_t>(bucket(i).value);
	return true;
}

namespace civ3::map {

// The original looks the tile up again before it checks the player; the
// look-up reads nothing that changes, so the order doesn't matter.
int32_t building_defence_bonus_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player) {
	int32_t bonus = 0;
	bool of_tile = true;
	if (rules_state.scenario.map.in_bounds(x, y)) {
		const auto id = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_city());
		City* city(static_cast<City*>(id_list::object(&rules_state.city_list, int32_t{id})));
		if (city) {
			of_tile = false;
			if (city->resisting_citizens(-1) <= 0) {
				const int32_t size = city->population.size;
				const uint32_t level = size > city_level_max_size(rules_state, 1) ? 2 : size > city_level_max_size(rules_state, 0) ? 1 : 0;
				const int32_t base =
					rules_state.scenario.rules.city_level_defence_bonus[level];
				bonus = city->building_defence_bonus(rules_state) + base;
			}
		}
	}
	if (of_tile) {
		const int32_t fortress = rules_state.scenario.rules.fortress_defence_bonus;
		if (civ3::map::tile_at(rules_state, x, y)->has_fortress(0)) bonus = fortress;
		else if (civ3::map::tile_at(rules_state, x, y)->has_barricade(0)) bonus = fortress + fortress;
	}
	if (player == -1) return bonus;
	if (player >= 0 && player < 32 && (civ3::map::tile_at(rules_state, x, y)->radar_cover & 1u << player))
		bonus = bonus + radar_bonus;
	return bonus;
}

} // namespace civ3::map

// The years since improvement b was built: the year of the game's turn (1
// for a year of 0) less its entry's year. The turn's DATE is a local whose
// address goes to its methods.
int32_t civ3::CityBuildings::age(civ3::GameState& rules_state, uint32_t improvement) {
	CityBuildings* buildings = this;
	const int32_t turn = rules_state.game.turn;
	civ3::Date now_storage(rules_state);
	civ3::Date* now = &now_storage;
	now->set_turn(rules_state, turn);
	const int32_t year = now->year == 0 ? 1 : now->year;
	const int32_t built = buildings->entries[static_cast<int32_t>(improvement)].year;
	return static_cast<int32_t>(static_cast<uint32_t>(year) - static_cast<uint32_t>(built));
}

// count_bits(v): the bits set in v. The original leaves the count in its
// argument's slot too, which no caller reads (dead_args).
uint32_t civ3::game::count_bits(uint32_t value) { return std::popcount(value); }

