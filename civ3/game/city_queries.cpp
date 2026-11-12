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
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(hash_table_look_up);
CIV3_HAND_WRITTEN(player_imports_resource);
CIV3_HAND_WRITTEN(player_count_resource_offers);
CIV3_RECOMPILED(player_in_science_age);
CIV3_HAND_WRITTEN(player_is_enemy_unit);
CIV3_HAND_WRITTEN(player_can_build_unit);
CIV3_HAND_WRITTEN(player_can_build_improvement);
CIV3_HAND_WRITTEN(player_improvement_is_plain);
CIV3_RECOMPILED(city_largest_adjacent_sea);
CIV3_HAND_WRITTEN(city_resisting_citizens);
CIV3_RECOMPILED(map_largest_adjacent_sea);
CIV3_RECOMPILED(map_has_fresh_water);
CIV3_RECOMPILED(map_river_within);
CIV3_RECOMPILED(map_lake_within);
CIV3_RECOMPILED(tile_resource_visible_to);

namespace {

using civ3::Bitmap;
using civ3::City;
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
// What a city's citizens resist with: city_resisting_citizens's race, any.
constexpr uint32_t any_race = 0xFFFFFFFFu;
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
	if (static_cast<uint8_t>(method_at(c, 0, civ3_hash_table_look_up, owner_hash(c, city).addr, {u32(b), 0}))) return 0;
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
	    !on_large_sea(c, static_cast<int32_t>(method_at(c, depth, civ3_city_largest_adjacent_sea, city.addr))))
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

} // namespace civ3::cities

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
			if (static_cast<int32_t>(method_at(c, 0, civ3_city_resisting_citizens, city.addr, {any_race})) <= 0) {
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

CIV3_ADAPTER(bitmap_contains, civ3::bitmap::contains);
CIV3_ADAPTER(bitmap_set, civ3::bitmap::set);
CIV3_ADAPTER(city_has_improvement, civ3::cities::has_improvement);
CIV3_ADAPTER(city_improvement_obsolete, civ3::cities::improvement_obsolete);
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
CIV3_ADAPTER(building_defence_bonus_at, civ3::map::building_defence_bonus_at);
