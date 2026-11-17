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

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <utility>

CIV3_HAND_WRITTEN(player_imports_resource);
CIV3_HAND_WRITTEN(player_count_resource_offers);
CIV3_HAND_WRITTEN(player_in_science_age);
CIV3_HAND_WRITTEN(player_is_enemy_unit);
CIV3_HAND_WRITTEN(player_can_build_unit);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_scaled);
CIV3_HAND_WRITTEN(player_can_build_improvement);
CIV3_HAND_WRITTEN(player_improvement_is_plain);
CIV3_HAND_WRITTEN(city_resisting_citizens);
CIV3_HAND_WRITTEN(map_largest_adjacent_sea);
CIV3_HAND_WRITTEN(map_has_fresh_water);
CIV3_HAND_WRITTEN(map_river_within);
CIV3_HAND_WRITTEN(map_lake_within);
CIV3_HAND_WRITTEN(tile_resource_visible_to);
CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(city_building_age);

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
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

int32_t building_count(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
UnitType unit_type(const Cpu& c, int32_t t) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}
int32_t city_level_max_size(const Cpu& c, uint32_t level) {
	return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4 * level);
}

Player owner(const Cpu& c, const City& city) { return civ3::player(c, city.owner()); }
// The owner's field at its players_ global.
template <class T> T owner_field(const Cpu& c, const City& city, uint32_t first) {
	return civ3::Field<T>(c.mem, first + city.owner() * player_size);
}
PlayerHash owner_hash(const Cpu& c, const City& city) {
	return {c, civ3::globals::players_hash + city.owner() * player_size};
}

// The tile's index as the original inlines tile_at's, unchecked, of 16-bit
// coordinates.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}

// Whether the owner's table of improvements without building them has
// `key`: from the bucket key_index gives, each in turn round to it, for a
// table with buckets.
bool owner_auto_has(Cpu& c, const City& city, int32_t key) {
	const PlayerHash h = owner_hash(c, city);
	if (!h.buckets()) return false;
	const uint32_t start = h.call_virtual(c, PlayerHash::key_index, {u32(key)});
	const uint32_t buckets = h.buckets();
	const auto key_at = [&](uint32_t i) {
		return static_cast<int32_t>(rc::rd32(c.mem, buckets + i * PlayerHash::bucket_size));
	};
	if (key_at(start) == key) return true;
	const int32_t count = h.bucket_count();
	for (int32_t i = static_cast<int32_t>(start);;) {
		i = plus(i, 1) < count ? plus(i, 1) : 0;
		if (u32(i) == start) return false;
		if (key_at(u32(i)) == key) return true;
	}
}

// The key of a building on the landmass of the city's tile.
int32_t landmass_key(Cpu& c, uint32_t depth, const City& city, int32_t b) {
	const int32_t landmass = tile_there(c, depth, city.x(), city.y()).landmass_of(c);
	return static_cast<int32_t>((u32(landmass) + 1) * u32(building_count(c)) + u32(b));
}

// Whether the owner knows the tech that makes a building obsolete, which
// none below 0 does.
bool obsolete(Cpu& c, uint32_t depth, const City& city, int32_t b) {
	const int32_t tech = building(c, b).obsolete_by();
	return tech >= 0 && civ3::direct_at<civ3::players::has_tech>(c, depth, owner(c, city), tech);
}

// How many of the buildings it has, of those that are not obsolete, have a
// flag; the building count is read again after each.
int32_t count_with(Cpu& c, const City& city, uint32_t flag) {
	int32_t count = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!civ3::direct<civ3::cities::has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		if (building(c, b).flags() & flag) ++count;
	}
	return count;
}

// The first building with a flag, or -1.
int32_t first_with(const Cpu& c, uint32_t flag) {
	for (int32_t b = 0; b < building_count(c); ++b)
		if (building(c, b).flags() & flag) return b;
	return -1;
}

// Whether the sea a city is on has more than 20 tiles: `sea` is the
// landmass, or -1 for none.
bool on_large_sea(const Cpu& c, int32_t sea) {
	return sea != -1 && civ3::the_map(c).continents()[u32(sea)].tile_count() > lake_size;
}

// Whether the city is a town: no larger than both the town's and the
// city's largest size, which the original compares in that order.
bool larger_than_town(const Cpu& c, const City& city) {
	const int32_t size = city.population().size();
	return size > city_level_max_size(c, 1) || size > city_level_max_size(c, 0);
}

bool owner_method(Cpu& c, uint32_t depth, rc::HostFn fn, const City& city, std::initializer_list<uint32_t> args) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, fn, owner(c, city).addr, args)) != 0;
}
bool map_method(Cpu& c, rc::HostFn fn, std::initializer_list<uint32_t> args) {
	return static_cast<uint8_t>(civ3::method_at(c, 0, fn, civ3::globals::map, args)) != 0;
}

// A coordinate plus an offset, wrapped once around a size as the original
// inlines it where the map wraps that way.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	return v < 0 ? plus(v, size) : v >= size ? plus(v, -size) : v;
}

// What an improvement costs the city's owner.
int32_t improvement_cost(Cpu& c, const City& city, int32_t b) {
	return static_cast<int32_t>(civ3::call_method(c, civ3_player_improvement_cost, owner(c, city).addr, {u32(b), 0}));
}
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
// The tech flags of a sale's shields toward an order and of the halved
// cost of wealth [what: not known].
constexpr uint32_t sale_into_order = 0x40, halves_wealth_cost = 0x1000;
// Whether a bombardment can destroy a building: no wonder, small wonder,
// palace, aqueduct or hospital.
bool destructible(const Cpu& c, int32_t b) {
	const Building bldg = building(c, b);
	if (bldg.characteristics() & (Building::wonder | Building::small_wonder)) return false;
	return !(bldg.flags() & (Building::center_of_empire | Building::allows_city_level_2 | Building::allows_city_level_3));
}
bool on_map(const Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}
// The n-th tile around the city, through neighbor_offset into `dx` and
// `dy`, wrapped as the original inlines it.
std::pair<int32_t, int32_t> around(Cpu& c, uint32_t depth, uint32_t dx, uint32_t dy, int32_t n, const City& city) {
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, civ3::gaddr<int32_t>(dx), civ3::gaddr<int32_t>(dy));
	const Map map = civ3::the_map(c);
	const int32_t x = wrapped(plus(city.x(), civ3::Field<int32_t>(c.mem, dx)), map.width(), map.wrap_flags() & Map::wraps_x);
	const int32_t y = wrapped(plus(city.y(), civ3::Field<int32_t>(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
	return {x, y};
}
// One of its kinds of commerce, of the yields from `first`; with
// `science_age`, kind 1's a quarter more, truncated, while its owner's
// science age lasts.
int32_t aged_commerce(Cpu& c, const City& city, int32_t kind, bool science_age, uint32_t first) {
	const int32_t v = city.yields()[first + u32(kind)];
	if (kind != 1 || !science_age || !owner_method(c, 0, civ3_player_in_science_age, city, {})) return v;
	rc::fpush(c, static_cast<double>(v));
	rc::farith(c, 0, rc::ldf32(c.mem, civ3::globals::float_1_25), '*', false);
	return static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
}

} // namespace

namespace civ3::bitmap {

bool contains(rc::Cpu&, Bitmap bits, int32_t i) {
	return (bits.bits()[u32(i >> 3)] & 1u << (i & 7)) != 0;
}

void set(rc::Cpu&, Bitmap bits, int32_t i, bool on) {
	const uint32_t at = u32(i >> 3);
	const auto mask = static_cast<uint8_t>(1u << (i & 7));
	bits.bits()[at] = static_cast<uint8_t>(on ? bits.bits()[at] | mask : bits.bits()[at] & ~mask);
}

void init(rc::Cpu& c, Bitmap bits, int32_t count, bool clear) {
	bits.bit_count() = count;
	bits.byte_count() = static_cast<int32_t>(u32(count) + 7) / 8;
	if (clear) civ3::guest_fill(c.mem, bits.bits().addr, 0, sizeof(Bitmap::Layout::bits));
}

} // namespace civ3::bitmap

namespace civ3::cities {

bool has_improvement(rc::Cpu& c, City city, int32_t b, bool include_auto) {
	if (b == -1) return true;
	const int32_t required = building(c, b).required_government();
	if (required != -1 && required != owner_field<int32_t>(c, city, globals::players_government)) return false;
	if (include_auto && (owner_auto_has(c, city, b) || owner_auto_has(c, city, landmass_key(c, 0, city, b))))
		return true;
	return direct<bitmap::contains>(c, city.improvements(), b);
}

bool improvement_obsolete(rc::Cpu& c, City city, int32_t b) { return obsolete(c, 0, city, b); }

// More production (none once obsolete), then less maintenance, then less
// pollution.
bool improvement_beats(rc::Cpu& c, City city, int32_t b, int32_t production, int32_t maintenance, int32_t pollution) {
	const Building r = building(c, b);
	const int32_t own = direct<improvement_obsolete>(c, city, b) ? 0 : r.production().get();
	if (own != production) return own > production;
	if (r.maintenance() != maintenance) return r.maintenance() < maintenance;
	return r.pollution() < pollution;
}

// The capital is the city list's, inlined; without a route to it, a city's
// own resources count. The count of the offers is called, and not used.
bool has_resource(rc::Cpu& c, City city, int32_t r) {
	if (r == -1 || r >= Field<int32_t>(c.mem, globals::scenario_good_count)) return false;
	const auto own = [&] { return (city.resources() & 1u << (r & 31)) != 0; };
	const int32_t capital = owner_field<int32_t>(c, city, globals::players_capital);
	if (capital == -1) return own();
	const City at = find_city(the_city_list(c), capital);
	if (!direct<trade_net::connected>(c, TradeNet(c, globals::trade_net), city, at, static_cast<int32_t>(city.owner())))
		return own();
	if (owner_method(c, 0, civ3_player_imports_resource, city, {u32(r)})) return true;
	const int32_t id = owner_field<int32_t>(c, city, globals::players_id);
	if (!(the_game(c).player_bits() & 1u << (id & 31)) || !own()) return false;
	method_at(c, 0, civ3_player_count_resource_offers, owner(c, city).addr, {u32(r)});
	return false;
}

bool can_trade_via_air(rc::Cpu& c, City city) { return count_with(c, city, Building::allows_air_trade) > 0; }
bool can_trade_via_water(rc::Cpu& c, City city) { return count_with(c, city, Building::allows_water_trade) > 0; }

int32_t improvement_maintenance(rc::Cpu& c, City city, int32_t b) {
	if (direct<hash_table::look_up>(c, owner_hash(c, city), b, gaddr<int32_t>(0))) return 0;
	if (owner_auto_has(c, city, landmass_key(c, 0, city, b))) return 0;
	if (direct<players::count_wonders_with_flag>(c, owner(c, city), pays_trade_maintenance, City{c, 0}) > 0 &&
	    (building(c, b).characteristics() & Building::commercial))
		return 0;
	return building(c, b).maintenance();
}

// The original indexes the yields unchecked. The science age's product is
// rounded to the precision control, as `fmul` rounds it.
int32_t net_commerce(rc::Cpu& c, City city, int32_t kind, bool science_age) {
	const int32_t sum = plus(city.yields()[u32(kind) + 6], city.yields()[u32(kind) + 9]);
	if (kind != 1 || !science_age || !owner_method(c, 0, civ3_player_in_science_age, city, {})) return sum;
	rc::fpush(c, static_cast<double>(sum));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_1_25), '*', false);
	return static_cast<int32_t>(direct<crt::_ftol>(c));
}

// The offsets are locals 0xc and 8 below the entry esp (the original's 0x10
// and 0xc), the walk's next slot n's argument slot.
bool controls_tile(rc::Cpu& c, City city, int32_t n, bool consider_enemies) {
	constexpr uint32_t depth = 0xc;
	if (n == 0) return true;
	if (n >= city_tiles) return false;
	const uint32_t dx = c.esp - depth, dy = dx + 4;
	direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	const Map map = the_map(c);
	const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
	const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return false;
	if (static_cast<uint8_t>(tile_there(c, depth, x, y).call_virtual(c, Tile::get_territory)) != city.owner())
		return false;
	if (!consider_enemies || !direct_at<map::in_bounds>(c, depth, map, x, y)) return true;
	const units::Stack s{c, c.esp + 4};
	for (int32_t slot = s.first(tile_there(c, depth, x, y), depth); slot != -1; slot = s.after()) {
		const IdList units = the_unit_list(c);
		const Unit u = find_unit(units, slot);
		if (!u) continue;
		if (direct_at<units::attack_strength>(c, depth, u) <= 0 && direct_at<units::defence_strength>(c, depth, u) <= 0)
			continue;
		if (owner_method(c, depth, civ3_player_is_enemy_unit, city, {u.addr}) &&
		    direct_at<units::is_visible_to>(c, depth, u, -1, 1u))
			return false;
	}
	return true;
}

int32_t requires_improvement_to_grow(rc::Cpu& c, City city) {
	if (city.population().size() >= city_level_max_size(c, 0) && count_with(c, city, Building::allows_city_level_2) == 0 &&
	    !map_method(c, civ3_map_has_fresh_water, {u32(city.x()), u32(city.y())})) {
		const int32_t b = first_with(c, Building::allows_city_level_2);
		if (b != -1) return b;
	}
	if (city.population().size() >= city_level_max_size(c, 1) && count_with(c, city, Building::allows_city_level_3) == 0)
		return first_with(c, Building::allows_city_level_3);
	return -1;
}

// The recursion over the upgrades passes `exclude_upgradable` as 0.
bool can_build_unit(rc::Cpu& c, City city, int32_t type, bool exclude_upgradable, int32_t passed_on,
                    uint32_t allow_kings) {
	if (!owner_method(c, 0, civ3_player_can_build_unit, city, {u32(type), u32(passed_on), allow_kings})) return false;
	if (exclude_upgradable &&
	    !(direct<biq::unit_type::has_ability>(c, unit_type(c, type), int32_t{UnitType::starts_golden_age}) &&
	      owner_field<int32_t>(c, city, globals::players_golden_age_end) == -1)) {
		for (int32_t up = unit_type(c, type).upgrade_to(); up != -1; up = unit_type(c, up).upgrade_to())
			if (direct<can_build_unit>(c, city, up, false, passed_on, allow_kings)) return false;
	}
	if (unit_type(c, type).unit_class() == UnitType::sea &&
	    !on_large_sea(c, static_cast<int32_t>(method_at(c, 0, civ3_map_largest_adjacent_sea, globals::map,
	                                                    {u32(city.x()), u32(city.y())}))))
		return false;
	for (uint32_t i = 0; i < 3; ++i) {
		const int32_t r = unit_type(c, type).required_resources()[i];
		if (r != -1 && !direct<has_resource>(c, city, r)) return false;
	}
	return !direct<biq::unit_type::has_ability>(c, unit_type(c, type), int32_t{UnitType::army}) ||
	       direct<players::count_wonders_with_small_flag>(c, owner(c, city), Building::builds_armies_without_leader,
	                                                       city) != 0;
}

// The radius's offsets are locals 0x10 and 0xc below the entry esp.
bool can_build_improvement(rc::Cpu& c, City city, int32_t b, uint32_t strict) {
	constexpr uint32_t depth = 0x10;
	const Map map = the_map(c);
	if (!owner_method(c, depth, civ3_player_can_build_improvement, city, {u32(b), strict})) return false;
	if (direct_at<has_improvement>(c, depth, city, b, true) || obsolete(c, depth, city, b)) return false;
	const Building bldg = building(c, b);
	for (uint32_t i = 0; i < 2; ++i) {
		const int32_t r = bldg.required_resources()[i];
		if (r != -1 && !direct_at<has_resource>(c, depth, city, r)) return false;
	}
	if ((bldg.characteristics() & Building::coastal_installation) &&
	    !on_large_sea(c, direct_at<largest_adjacent_sea>(c, depth, city)))
		return false;
	const int32_t required = bldg.required_building();
	if (required > -1 && bldg.required_building_count() == 1 && !direct_at<has_improvement>(c, depth, city, required, true))
		return false;
	const auto near = [&](rc::HostFn fn) {
		const uint32_t r = method_at(c, depth, fn, globals::map, {u32(city.x()), u32(city.y()), u32(city_tiles)});
		return static_cast<uint8_t>(r) != 0;
	};
	if ((bldg.flags() & Building::allows_city_level_2) &&
	    static_cast<uint8_t>(method_at(c, depth, civ3_map_has_fresh_water, globals::map, {u32(city.x()), u32(city.y())})))
		return false;
	if ((bldg.flags() & Building::allows_city_level_3) && !larger_than_town(c, city)) return false;
	if ((bldg.flags() & Building::must_be_near_river) && !near(civ3_map_river_within)) return false;
	if ((bldg.flags() & Building::must_be_near_water) && !near(civ3_map_river_within) && !near(civ3_map_lake_within))
		return false;
	if (bldg.bombard_defence() > 0 && larger_than_town(c, city)) return false;
	if (static_cast<uint8_t>(strict) && (city.status() & status_10) && city.shields() > 1 &&
	    !owner_method(c, depth, civ3_player_improvement_is_plain, city, {u32(b)}) &&
	    !(bldg.flags() & Building::capitalization))
		return false;
	if ((bldg.small_wonder_flags() & Building::reduces_corruption) &&
	    city.id() == owner_field<int32_t>(c, city, globals::players_capital))
		return false;
	if (bldg.flags() & Building::required_resources_in_radius) {
		const uint32_t dx = c.esp - depth, dy = dx + 4;
		for (uint32_t i = 0; i < 2; ++i) {
			const int32_t r = bldg.required_resources()[i];
			if (r == -1) continue;
			for (int32_t n = 0;; ++n) {
				if (n >= city_tiles) return false;
				direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
				const int32_t x = wrapped(plus(city.x(), Field<int32_t>(c.mem, dx)), map.width(),
				                          map.wrap_flags() & Map::wraps_x);
				const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy)), map.height(),
				                          map.wrap_flags() & Map::wraps_y);
				if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
				if (static_cast<uint8_t>(tile_there(c, depth, x, y).call_virtual(c, Tile::get_territory)) != city.owner())
					continue;
				const Tile t = tile_there(c, depth, x, y);
				const uint32_t seen = method_at(c, depth, civ3_tile_resource_visible_to, t.addr, {u32(city.owner())});
				if (static_cast<int32_t>(seen) == r) break;
			}
		}
	}
	return !owner_auto_has(c, city, landmass_key(c, depth, city, b));
}

int32_t building_defence_bonus(rc::Cpu& c, City city) {
	int32_t best = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		const Building bldg = building(c, b);
		if (larger_than_town(c, city) && bldg.bombard_defence() != 0) continue;
		uint32_t times = 1;
		if (bldg.bombard_defence() > 0 &&
		    direct<players::count_wonders_with_flag>(c, owner(c, city), uint32_t{Building::doubles_city_defences},
		                                             City{c, 0}) != 0)
			times = 2;
		const auto bonus = static_cast<int32_t>(u32(bldg.defence_bonus()) * times);
		if (best <= bonus) best = bonus;
	}
	return best;
}

// The improvements it has (or gets everywhere, with `include_auto`) that
// are not obsolete for its owner, as the original walks them, the count read
// again after each.
template <class F> void each_working(rc::Cpu& c, City city, bool include_auto, F&& f) {
	for (int32_t b = 0; b < building_count(c); ++b)
		if (direct<has_improvement>(c, city, b, include_auto) && !obsolete(c, 0, city, b))
			if (f(b, building(c, b))) return;
}

int32_t naval_power(rc::Cpu& c, City city) {
	int32_t sum = 0;
	each_working(c, city, true, [&](int32_t, const Building& b) {
		sum = static_cast<int32_t>(u32(sum) + u32(b.naval_power()));
		return false;
	});
	return sum;
}

bool working_with_flag(rc::Cpu& c, City city, uint32_t flag) {
	bool found = false;
	each_working(c, city, true, [&](int32_t, const Building& b) { return found = (b.flags() & flag) != 0; });
	return found;
}

bool takes_special_bombard(rc::Cpu& c, City city) { return working_with_flag(c, city, Building::takes_special_bombard); }

bool stops_stealth_attack(rc::Cpu& c, City city) { return working_with_flag(c, city, Building::stops_stealth_attack); }

// The type's teleport action is in the special actions' word, as the
// telepad check's (unit_can_carry_by_telepad).
bool can_teleport(rc::Cpu& c, City city, Unit u) {
	const UnitType t = unit_type(c, u.type());
	bool found = false;
	each_working(c, city, true, [&](int32_t k, const Building& b) {
		if (!(b.flags() & Building::unit_telepad)) return false;
		if (!(t.actions()[UnitType::special_actions] & 0x10008000u)) return false;
		if (!direct<biq::int_list::contains>(c, t.building_telepads(), k)) return false;
		return found = city.teleports() < 1;
	});
	return found;
}

void count_teleport(rc::Cpu&, City city, uint32_t) { city.teleports() += 1; }

// The original walks the improvements a second time where the first finds
// none and it was asked whether one was destroyed, which finds none again;
// its flag of none destroyed is set only after a second walk that finds
// one, which none does.
int32_t naval_bombard_building(rc::Cpu& c, City city, gaddr<uint8_t> none_destroyed) {
	if (none_destroyed.addr) rc::wr8(c.mem, none_destroyed.addr, 0);
	int32_t best = 0, chosen = 0;
	for (int32_t pass = 0;; ++pass) {
		each_working(c, city, false, [&](int32_t k, const Building& b) {
			if (b.naval_bombard_defence() > best) {
				best = b.naval_bombard_defence();
				chosen = k;
			}
			return false;
		});
		if (best != 0) {
			if (pass == 0) {
				direct<add_or_remove_improvement>(c, city, chosen, 0u, 0u);
			} else {
				rc::wr8(c.mem, none_destroyed.addr, 1);
			}
			return chosen;
		}
		if (!none_destroyed.addr || pass == 1) return -1;
	}
}

// A land bombard's, in a town only: the improvement of the most
// bombard_defence, of any (one of none beats the -1 it starts from). Where
// it was asked whether one was destroyed and the first walk finds none, a
// second takes in the improvements it gets everywhere: one found there is
// not destroyed, the flag set.
int32_t bombard_building(rc::Cpu& c, City city, gaddr<uint8_t> none_destroyed) {
	if (none_destroyed.addr) rc::wr8(c.mem, none_destroyed.addr, 0);
	int32_t best = -1, chosen = -1;
	for (int32_t pass = 0;; ++pass) {
		const int32_t size = city.population().size();
		if (size <= Field<int32_t>(c.mem, globals::scenario_city_level_max_size + 4) &&
		    size <= Field<int32_t>(c.mem, globals::scenario_city_level_max_size)) {
			each_working(c, city, pass != 0, [&](int32_t k, const Building& b) {
				if (b.bombard_defence() > best) {
					best = b.bombard_defence();
					chosen = k;
				}
				return false;
			});
		}
		if (best != -1) {
			if (pass == 0) {
				direct<add_or_remove_improvement>(c, city, chosen, 0u, 0u);
			} else if (none_destroyed.addr) {
				rc::wr8(c.mem, none_destroyed.addr, 1);
			}
			return chosen;
		}
		if (!none_destroyed.addr || pass == 1) return chosen;
	}
}

// The type that one of `type` upgrades to in the city: the first along its
// upgrade_to chain that the city can build, or -1; of that one's base type
// (or itself), the type of the same AI strategies as `type`'s, the base
// type itself among them, or the base type where none has them.
int32_t upgrade_type(rc::Cpu& c, City city, int32_t type) {
	const auto unit_type = [&](int32_t t) { return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)]; };
	int32_t to = unit_type(type).upgrade_to();
	while (to != -1 && !direct<can_build_unit>(c, city, to, true, 0, true)) to = unit_type(to).upgrade_to();
	if (to == -1) return to;
	if (unit_type(to).base_type() != -1) to = unit_type(to).base_type();
	const int32_t count = Field<int32_t>(c.mem, globals::scenario_unit_type_count);
	for (int32_t t = 0; t < count; ++t) {
		if (t != to && unit_type(t).base_type() != to) continue;
		if (unit_type(type).ai_strategies() == unit_type(t).ai_strategies()) return t;
	}
	return to;
}

// Whether the city shows an icon on the HUD: for the screen's player, an
// intelligence agency (a small wonder of allows_spy_missions) whose
// espionage of kind 2 can act; else being its owner's capital.
bool has_hud_icon(rc::Cpu& c, City city) {
	const Player owner = player(c, city.owner());
	if (int32_t{city.owner()} == Field<int32_t>(c.mem, globals::screen_player)) {
		if (direct<players::count_wonders_with_small_flag>(c, owner, biq::Building::allows_spy_missions, city) > 0 &&
		    static_cast<uint8_t>(call_virtual(c, owner.espionage()[1].addr, Espionage::can_act)))
			return true;
	}
	return city.id() == Field<int32_t>(c.mem, globals::players_capital + u32(city.owner()) * player_size);
}

// Whether the city has barracks: a building of veteran_land_units that its
// owner has not made obsolete by the building's tech.
uint32_t has_barracks(rc::Cpu& c, City city) {
	int32_t n = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct_at<has_improvement>(c, 0x14, city, b, true)) continue;
		const int32_t obsolete = building(c, b).obsolete_by();
		if (obsolete >= 0 && direct_at<players::has_tech>(c, 0x18, player(c, city.owner()), obsolete)) continue;
		if (building(c, b).flags() & Building::veteran_land_units) ++n;
	}
	return n > 0;
}

// Whether the screen's player can carry out espionage from the city's box:
// in its own city, with an intelligence agency and a spy's espionage that can
// act, or in its capital with a diplomat's; in another's capital, with an
// embassy there at peace, or with a spy planted.
uint8_t can_conduct_espionage(rc::Cpu& c, City city) {
	const int32_t owner = city.owner(), screen = Field<int32_t>(c.mem, globals::screen_player);
	const Player p = player(c, u32(owner));
	if (owner == screen) {
		if (direct_at<players::count_wonders_with_small_flag>(c, 0xc, p, biq::Building::allows_spy_missions, city) > 0 &&
		    static_cast<uint8_t>(virtual_at(c, 8, p.espionage()[1].addr, Espionage::can_act)))
			return 1;
		return city.id() == p.capital() && static_cast<uint8_t>(virtual_at(c, 8, p.espionage()[0].addr, Espionage::can_act));
	}
	if (city.id() != p.capital()) return 0;
	const Player watcher = player(c, u32(screen));
	if (watcher.embassy()[u32(owner)] && !watcher.at_war()[u32(owner)]) return 1;
	return watcher.spy()[u32(owner)] != 0;
}

// The city's HUD icons, drawn on `surface` at (x, y), each kept with where
// it is: for the screen's player's city its intelligence agency's (as
// has_hud_icon's), and for its capital the capital's and, where its
// espionage of kind 1 can act, the embassy's; for another's capital, the
// spy's where the screen's player has one there, the capital's, and the
// embassy's where it has one and is at peace with the owner.
void draw_hud_icon(rc::Cpu& c, City city, uint32_t surface, int32_t x, int32_t y) {
	constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2;
	constexpr uint32_t sprite_size = 0x2c;
	for (uint32_t k = 0; k < 9; ++k) city.hud_icons()[k] = -1;
	city.hud_drawn() = 0;
	int32_t icons[3];
	int32_t n = 0;
	const int32_t owner = city.owner(), screen = Field<int32_t>(c.mem, globals::screen_player);
	const Player p = player(c, u32(owner));
	const auto capital = [&] { return city.id() == Field<int32_t>(c.mem, globals::players_capital + u32(owner) * player_size); };
	const auto mine_of = [&](uint32_t global) { return rc::rd8(c.mem, global + u32(screen) * player_size + u32(owner)) != 0; };
	if (owner == screen) {
		if (direct<players::count_wonders_with_small_flag>(c, p, biq::Building::allows_spy_missions, city) > 0 &&
		    static_cast<uint8_t>(call_virtual(c, p.espionage()[1].addr, Espionage::can_act)))
			icons[n++] = spy_icon;
		if (capital()) {
			icons[n++] = capital_icon;
			if (static_cast<uint8_t>(call_virtual(c, p.espionage()[0].addr, Espionage::can_act))) icons[n++] = embassy_icon;
		}
	} else if (capital()) {
		if (mine_of(globals::players_spy)) icons[n++] = spy_icon;
		icons[n++] = capital_icon;
		if (mine_of(globals::players_embassy) && !mine_of(globals::players_at_war)) icons[n++] = embassy_icon;
	}
	for (int32_t i = 0; i < n; ++i) {
		call_method(c, civ3_sprite_draw, globals::city_icon_sprites + u32(icons[i]) * sprite_size, {surface, u32(x), u32(y), 0});
		city.hud_icons()[u32(3 * i)] = icons[i];
		city.hud_icons()[u32(3 * i + 1)] = x;
		city.hud_icons()[u32(3 * i + 2)] = y;
		city.hud_drawn() = 1;
	}
}

// The kind of the first icon city_draw_hud_icon drew whose square holds
// (x, y), the spy's or the embassy's (not the capital's), or -1. The
// squares are 25 pixels and edges, a constant of .rdata (0x0066d518).
int32_t hud_icon_at(rc::Cpu&, City city, int32_t x, int32_t y, uint32_t) {
	constexpr int32_t size = 25, capital_icon = 1;
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t kind = city.hud_icons()[3 * k], left = city.hud_icons()[3 * k + 1], top = city.hud_icons()[3 * k + 2];
		if (kind <= -1 || kind == capital_icon) continue;
		if (x < left || x > plus(left, size) || y < top || y > plus(top, size)) continue;
		return kind;
	}
	return -1;
}

void draw_framed(rc::Cpu& c, City city, uint32_t surface, int32_t x, int32_t y, uint32_t, uint32_t a5, uint32_t a6,
                 int32_t shift) {
	constexpr uint32_t depth = 8, sprite_size = 0x2c;
	const auto sizes = [&](uint32_t k) { return Field<int32_t>(c.mem, globals::scenario_city_level_max_size + 4 * k).get(); };
	const int32_t size = city.population().size();
	int32_t level = size > sizes(1) ? 2 : size > sizes(0) ? 1 : 0;
	const Player owner = player(c, city.owner());
	if (city.id() == owner.capital()) level = std::min(level + 1, 2);
	if (level == 0 && direct_at<size_level>(c, depth, city) <= 0 && direct_at<bombard_defence>(c, depth, city) > 0)
		level = 3;
	const int32_t group = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(owner.race())].culture_group();
	const uint32_t sprite = globals::city_sprites + u32((owner.era() + level * 4) * 5 + group) * sprite_size;
	const auto half = [&](uint32_t at) { return Field<int32_t>(c.mem, sprite + at).get() >> (u32(shift) & 31); };
	method_at(c, depth, civ3_sprite_draw_scaled, sprite,
	          {surface, u32(x - half(0x18)), u32(y - half(0x1c)), a5, a6, u32(shift), 0});
	// The map's zoom asked twice, its answer unread.
	virtual_at(c, depth, globals::map, Map::zoomed_slot);
	virtual_at(c, depth, globals::map, Map::zoomed_slot);
}

int32_t count_improvements_with_flag(rc::Cpu& c, City city, uint32_t flag) { return count_with(c, city, flag); }

bool has_improvements(rc::Cpu& c, City city) {
	for (int32_t b = 0; b < building_count(c); ++b)
		if (direct<has_improvement>(c, city, b, false) && destructible(c, b)) return true;
	return false;
}

bool has_unprotected_improvement(rc::Cpu& c, City city, int32_t b) {
	return direct<has_improvement>(c, city, b, false) && destructible(c, b);
}

int32_t improvement_gold(rc::Cpu& c, City city, int32_t b) {
	const int32_t cost = improvement_cost(c, city, b);
	return quotient(c, cost, Field<int32_t>(c.mem, globals::scenario_shield_cost_in_gold), "city_improvement_gold");
}

int32_t improvement_shields(rc::Cpu& c, City city, int32_t b) {
	if (!direct<players::knows_tech_with_flags>(c, owner(c, city), uint32_t{sale_into_order})) return 0;
	if (city.order().type() == City::improvement &&
	    !owner_method(c, 0, civ3_player_improvement_is_plain, city, {u32(city.order().id())}))
		return 0;
	return improvement_cost(c, city, b) / 4;
}

// The original tail-jumps to the owner's test with the order in its argument
// slot, which nothing reads after it.
bool can_take_outside_shields(rc::Cpu& c, City city, int32_t) {
	if (city.order().type() != City::improvement) return true;
	return owner_method(c, 0, civ3_player_improvement_is_plain, city, {u32(city.order().id())});
}

// A building that draws tourists (wonder_flags' bit 17 [likely]) earns
// commerce once it is more than a thousand years old, more by its age.
int32_t tourism(rc::Cpu& c, City city, int32_t b) {
	if (!(building(c, b).wonder_flags() & Building::draws_tourists)) return 0;
	const auto age = static_cast<int32_t>(method_at(c, 0, civ3_city_building_age, city.buildings().addr, {u32(b)}));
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
int32_t wealth_income(rc::Cpu& c, City city) {
	if (city.order().type() != City::improvement) return 0;
	if (!(building(c, city.order().id()).flags() & Building::capitalization)) return 0;
	if (city.yields()[City::shields_net] <= 0) return 0;
	const int32_t cost = Field<int32_t>(c.mem, globals::scenario_shield_cost_in_gold);
	int32_t per = cost;
	if (direct<players::knows_tech_with_flags>(c, owner(c, city), uint32_t{halves_wealth_cost})) {
		const int32_t half = cost / 2;
		per = half >= 1 ? half : 1;
	}
	const int32_t shields = city.yields()[City::shields_net];
	if (per > shields) return 1;
	return quotient(c, shields, per, "city_wealth_income");
}

int32_t bombard_defence(rc::Cpu& c, City city) {
	if (larger_than_town(c, city)) return 0;
	int32_t best = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		const auto doubled = [&] {
			const int32_t wonders = direct<players::count_wonders_with_flag>(
				c, owner(c, city), uint32_t{Building::doubles_city_defences}, City{c, 0});
			return static_cast<int32_t>(u32(plus(wonders, 1)) * u32(building(c, b).bombard_defence()));
		};
		if (best > doubled()) continue;
		best = doubled();
	}
	return best;
}

bool is_walled_town(rc::Cpu& c, City city) {
	return !larger_than_town(c, city) && direct<bombard_defence>(c, city) > 0;
}

int32_t naval_bombard_defence(rc::Cpu& c, City city) {
	int32_t best = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		const int32_t d = building(c, b).naval_bombard_defence();
		if (best <= d) best = d;
	}
	return best;
}

int32_t air_defence(rc::Cpu& c, City city) {
	int32_t sum = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		sum = plus(sum, building(c, b).air_power());
	}
	return sum;
}

bool reaches_capital(rc::Cpu& c, City city) {
	const int32_t capital = owner_field<int32_t>(c, city, globals::players_capital);
	if (capital == -1) return false;
	const City cap{c, the_city_list(c).object(capital)};
	return direct<trade_net::connected>(c, TradeNet(c, globals::trade_net), city, cap, int32_t{city.owner()});
}

int32_t largest_adjacent_sea(rc::Cpu& c, City city) {
	return static_cast<int32_t>(
		method_at(c, 0, civ3_map_largest_adjacent_sea, globals::map, {u32(city.x()), u32(city.y())}));
}

// The offsets are locals 8 and 4 below the entry esp.
bool on_sea(rc::Cpu& c, City city, int32_t sea) {
	constexpr uint32_t depth = 8;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	for (int32_t n = 1; n < 9; ++n) {
		const auto [x, y] = around(c, depth, dx, dy, n, city);
		if (!on_map(c, x, y)) continue;
		if (!static_cast<uint8_t>(tile_there(c, depth, x, y).call_virtual(c, Tile::is_water))) continue;
		if (static_cast<int16_t>(tile_there(c, depth, x, y).call_virtual(c, Tile::get_landmass)) == sea) return true;
	}
	return false;
}

// The x offset is the argument's slot, the y offset a local 4 below the
// entry esp.
bool tile_in_area(rc::Cpu& c, City city, int32_t n) {
	constexpr uint32_t depth = 4;
	const auto [x, y] = around(c, depth, c.esp + 4, c.esp - 4, n, city);
	if (!on_map(c, x, y)) return false;
	return tile_there(c, depth, x, y).city_area() == city.id();
}

int32_t specialist_commerce(rc::Cpu& c, City city, int32_t kind, bool science_age) {
	return aged_commerce(c, city, kind, science_age, City::specialist_luxury);
}

int32_t rate_commerce(rc::Cpu& c, City city, int32_t kind, bool science_age) {
	return aged_commerce(c, city, kind, science_age, City::luxury);
}

} // namespace civ3::cities

namespace civ3::culture {

// Nothing of an obsolete building but a wonder, nor of one the city has
// that another player built; doubled once the city's building is a thousand
// years old, halved (rounded up) for a mobilized player [likely].
int32_t building_points(rc::Cpu& c, Culture self, int32_t b, City city) {
	const bool has = direct<cities::has_improvement>(c, city, b, false);
	if (direct<cities::improvement_obsolete>(c, city, b) && !(building(c, b).characteristics() & Building::wonder))
		return 0;
	if (has && city.buildings().entries()[u32(b)].civ() != self.owner()) return 0;
	int32_t points = building(c, b).culture();
	if (has && static_cast<int32_t>(method_at(c, 0, civ3_city_building_age, city.buildings().addr, {u32(b)})) >= 1000)
		points = plus(points, points);
	if (Field<int32_t>(c.mem, globals::players_mobilized + u32(self.owner()) * player_size) == 1)
		points = plus(points, 1) / 2;
	return points;
}

} // namespace civ3::culture

namespace civ3::hash_table {

bool look_up(rc::Cpu& c, PlayerHash h, int32_t key, gaddr<int32_t> value) {
	if (!h.buckets()) return false;
	const uint32_t start = h.call_virtual(c, PlayerHash::key_index, {u32(key)});
	const auto bucket = [&](uint32_t i) { return h.buckets() + i * PlayerHash::bucket_size; };
	uint32_t i = start;
	while (static_cast<int32_t>(rc::rd32(c.mem, bucket(i))) != key) {
		i = static_cast<int32_t>(i + 1) < h.bucket_count() ? i + 1 : 0;
		if (i == start) return false;
	}
	if (value.addr) Field<int32_t>(c.mem, value.addr) = static_cast<int32_t>(rc::rd32(c.mem, bucket(i) + 4));
	return true;
}

} // namespace civ3::hash_table

namespace civ3::map {

// The original looks the tile up again before it checks the player; the
// look-up reads nothing that changes, so the order doesn't matter.
int32_t building_defence_bonus_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player) {
	int32_t bonus = 0;
	bool of_tile = true;
	if (direct<in_bounds>(c, the_map(c), x, y)) {
		const auto id = static_cast<int16_t>(tile_there(c, 0, x, y).call_virtual(c, Tile::get_city));
		const City city{c, direct<id_list::object>(c, the_city_list(c), int32_t{id})};
		if (city) {
			of_tile = false;
			if (direct<cities::resisting_citizens>(c, city, -1) <= 0) {
				const int32_t size = city.population().size();
				const uint32_t level = size > city_level_max_size(c, 1) ? 2 : size > city_level_max_size(c, 0) ? 1 : 0;
				const int32_t base =
					Field<int32_t>(c.mem, globals::scenario_city_level_defence_bonus + 4 * level);
				bonus = plus(direct<cities::building_defence_bonus>(c, city), base);
			}
		}
	}
	if (of_tile) {
		const int32_t fortress = Field<int32_t>(c.mem, globals::scenario_fortress_defence_bonus);
		if (tile_there(c, 0, x, y).overlay(c, Tile::has_fortress, 0)) bonus = fortress;
		else if (tile_there(c, 0, x, y).overlay(c, Tile::has_barricade, 0)) bonus = plus(fortress, fortress);
	}
	if (player == -1) return bonus;
	if (player >= 0 && player < 32 && (tile_there(c, 0, x, y).radar_cover() & 1u << player))
		bonus = plus(bonus, radar_bonus);
	return bonus;
}

} // namespace civ3::map

// The years since improvement b was built: the year of the game's turn (1
// for a year of 0) less its entry's year. The turn's DATE is a local whose
// address goes to its methods.
CIV3_THISCALL(city_building_age, 1) {
	constexpr uint32_t depth = 0x84;
	const civ3::CityBuildings buildings(c, c.ecx);
	const int32_t turn = civ3::the_game(c).turn();
	const civ3::Date now(c.mem, c.esp - 0x7c);
	civ3::method_at(c, depth, civ3_dataio_construct, now.addr);
	now.io().vtable() = civ3::globals::date_vtable;
	civ3::direct_at<civ3::date::construct>(c, depth, now);
	civ3::direct_at<civ3::date::set_turn>(c, depth, now, turn);
	const int32_t year = now.year() == 0 ? 1 : now.year();
	const int32_t built = buildings.entries()[A(0)].year();
	civ3::method_at(c, depth, civ3_dataio_destruct, now.addr);
	return static_cast<uint32_t>(year) - static_cast<uint32_t>(built);
}

// count_bits(v): the bits set in v. The original leaves the count in its
// argument's slot too, which no caller reads (dead_args).
CIV3_CDECL(count_bits) { return static_cast<uint32_t>(__builtin_popcount(A(0))); }

CIV3_ADAPTER(bitmap_contains, civ3::bitmap::contains);
CIV3_ADAPTER(bitmap_set, civ3::bitmap::set);
CIV3_ADAPTER(bitmap_init, civ3::bitmap::init);
CIV3_ADAPTER(city_has_improvement, civ3::cities::has_improvement);
CIV3_ADAPTER(city_improvement_obsolete, civ3::cities::improvement_obsolete);
CIV3_ADAPTER(city_improvement_beats, civ3::cities::improvement_beats);
CIV3_ADAPTER(city_has_resource, civ3::cities::has_resource);
CIV3_ADAPTER(city_can_trade_via_air, civ3::cities::can_trade_via_air);
CIV3_ADAPTER(city_can_trade_via_water, civ3::cities::can_trade_via_water);
CIV3_ADAPTER(city_improvement_maintenance, civ3::cities::improvement_maintenance);
CIV3_ADAPTER(city_net_commerce, civ3::cities::net_commerce);
CIV3_ADAPTER(city_controls_tile, civ3::cities::controls_tile);
CIV3_ADAPTER(city_requires_improvement_to_grow, civ3::cities::requires_improvement_to_grow);
CIV3_ADAPTER(city_can_build_unit, civ3::cities::can_build_unit);
CIV3_ADAPTER(city_can_build_improvement, civ3::cities::can_build_improvement);
CIV3_ADAPTER(city_building_defence_bonus, civ3::cities::building_defence_bonus);
CIV3_ADAPTER(city_naval_power, civ3::cities::naval_power);
CIV3_ADAPTER(city_takes_special_bombard, civ3::cities::takes_special_bombard);
CIV3_ADAPTER(city_stops_stealth_attack, civ3::cities::stops_stealth_attack);
CIV3_ADAPTER(city_can_teleport, civ3::cities::can_teleport);
CIV3_ADAPTER(city_count_teleport, civ3::cities::count_teleport);
CIV3_ADAPTER(city_naval_bombard_building, civ3::cities::naval_bombard_building);
CIV3_ADAPTER(city_bombard_building, civ3::cities::bombard_building);
CIV3_ADAPTER(city_upgrade_type, civ3::cities::upgrade_type);
CIV3_ADAPTER(city_has_barracks, civ3::cities::has_barracks);
CIV3_ADAPTER(city_can_conduct_espionage, civ3::cities::can_conduct_espionage);
CIV3_ADAPTER(city_has_hud_icon, civ3::cities::has_hud_icon);
CIV3_ADAPTER(city_draw_hud_icon, civ3::cities::draw_hud_icon);
CIV3_ADAPTER(city_hud_icon_at, civ3::cities::hud_icon_at);
CIV3_ADAPTER(building_defence_bonus_at, civ3::map::building_defence_bonus_at);
CIV3_ADAPTER(city_count_improvements_with_flag, civ3::cities::count_improvements_with_flag);
CIV3_ADAPTER(city_has_improvements, civ3::cities::has_improvements);
CIV3_ADAPTER(city_has_unprotected_improvement, civ3::cities::has_unprotected_improvement);
CIV3_ADAPTER(city_improvement_gold, civ3::cities::improvement_gold);
CIV3_ADAPTER(city_improvement_shields, civ3::cities::improvement_shields);
CIV3_ADAPTER(city_can_take_outside_shields, civ3::cities::can_take_outside_shields);
CIV3_ADAPTER(city_tourism, civ3::cities::tourism);
CIV3_ADAPTER(city_wealth_income, civ3::cities::wealth_income);
CIV3_ADAPTER(city_bombard_defence, civ3::cities::bombard_defence);
CIV3_ADAPTER(city_is_walled_town, civ3::cities::is_walled_town);
CIV3_ADAPTER(city_naval_bombard_defence, civ3::cities::naval_bombard_defence);
CIV3_ADAPTER(city_air_defence, civ3::cities::air_defence);
CIV3_ADAPTER(city_reaches_capital, civ3::cities::reaches_capital);
CIV3_ADAPTER(city_largest_adjacent_sea, civ3::cities::largest_adjacent_sea);
CIV3_ADAPTER(city_on_sea, civ3::cities::on_sea);
CIV3_ADAPTER(city_tile_in_area, civ3::cities::tile_in_area);
CIV3_ADAPTER(city_specialist_commerce, civ3::cities::specialist_commerce);
CIV3_ADAPTER(city_rate_commerce, civ3::cities::rate_commerce);
CIV3_ADAPTER(culture_building_points, civ3::culture::building_points);
CIV3_ADAPTER(hash_table_look_up, civ3::hash_table::look_up);
CIV3_ADAPTER(city_draw_framed, civ3::cities::draw_framed);
