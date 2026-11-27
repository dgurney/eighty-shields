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

#include "civ3/ui/interface_art.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/city.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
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
#include "civ3/guest/override.h"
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


int32_t city_level_max_size(uint32_t level) {
	return civ3::the_scenario().rules().city_level_max_size()[level];
}

PlayerHash owner_hash(const City& city) {
	return civ3::player(city.owner()).hash();
}

// The tile's index as the original inlines tile_at's, unchecked, of 16-bit
// coordinates.

// Whether the owner's table of improvements without building them has
// `key`: from the bucket key_index gives, each in turn round to it, for a
// table with buckets.
bool owner_auto_has(const City& city, int32_t key) {
	const PlayerHash h = owner_hash(city);
	if (!h.buckets().get()) return false;
	const uint32_t start = h.bucket_for(key);
	const civ3::Bytes buckets(h.buckets().get());
	const auto key_at = [&](uint32_t i) {
		return buckets.at<civ3::PlayerHashBucket>(i * PlayerHash::bucket_size).key().get();
	};
	if (key_at(start) == key) return true;
	const int32_t count = h.bucket_count();
	for (int32_t i = static_cast<int32_t>(start);;) {
		i = i + 1 < count ? i + 1 : 0;
		if (static_cast<uint32_t>(i) == start) return false;
		if (key_at(static_cast<uint32_t>(i)) == key) return true;
	}
}

// The key of a building on the landmass of the city's tile.
int32_t landmass_key(const City& city, int32_t b) {
	const int32_t landmass = civ3::map::tile_at(city.x(), city.y()).landmass_of();
	return static_cast<int32_t>((static_cast<uint32_t>(landmass) + 1) * static_cast<uint32_t>(civ3::the_scenario().building_count().get()) + static_cast<uint32_t>(b));
}

// Whether the owner knows the tech that makes a building obsolete, which
// none below 0 does.
bool obsolete(const City& city, int32_t b) {
	const int32_t tech = civ3::scenario::building(b).obsolete_by();
	return tech >= 0 && civ3::players::has_tech(civ3::player(city.owner()), tech);
}

// How many of the buildings it has, of those that are not obsolete, have a
// flag; the building count is read again after each.
int32_t count_with(const City& city, uint32_t flag) {
	int32_t count = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!civ3::cities::has_improvement(city, b, true) || obsolete(city, b)) continue;
		if (civ3::scenario::building(b).flags() & flag) ++count;
	}
	return count;
}

// The first building with a flag, or -1.
int32_t first_with(uint32_t flag) {
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b)
		if (civ3::scenario::building(b).flags() & flag) return b;
	return -1;
}

// Whether the sea a city is on has more than 20 tiles: `sea` is the
// landmass, or -1 for none.
bool on_large_sea(int32_t sea) {
	return sea != -1 && civ3::the_map().continents()[sea].tile_count() > lake_size;
}

// Whether the city is a town: no larger than both the town's and the
// city's largest size, which the original compares in that order.
bool larger_than_town(const City& city) {
	const int32_t size = city.population().size();
	return size > city_level_max_size(1) || size > city_level_max_size(0);
}

// A coordinate plus an offset, wrapped once around a size as the original
// inlines it where the map wraps that way.

// What an improvement costs the city's owner.
int32_t improvement_cost(const City& city, int32_t b) {
	return civ3::players::improvement_cost(civ3::player(city.owner()), b, false);
}
// The tech flags of a sale's shields toward an order and of the halved
// cost of wealth [what: not known].
constexpr uint32_t sale_into_order = 0x40, halves_wealth_cost = 0x1000;
// Whether a bombardment can destroy a building: no wonder, small wonder,
// palace, aqueduct or hospital.
bool destructible(int32_t b) {
	const Building bldg = civ3::scenario::building(b);
	if (bldg.characteristics() & (Building::wonder | Building::small_wonder)) return false;
	return !(bldg.flags() & (Building::center_of_empire | Building::allows_city_level_2 | Building::allows_city_level_3));
}
// The n-th tile around the city, through neighbor_offset into `dx` and
// `dy`, wrapped as the original inlines it.
std::pair<int32_t, int32_t> around(civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, int32_t n, const City& city) {
	civ3::map::neighbor_offset(n, dx.ptr(), dy.ptr());
	const Map map = civ3::the_map();
	const int32_t x = civ3::map::wrap_coord(city.x() + dx, map.width(), map.wrap_flags() & Map::wraps_x);
	const int32_t y = civ3::map::wrap_coord(city.y() + dy, map.height(), map.wrap_flags() & Map::wraps_y);
	return {x, y};
}
// One of its kinds of commerce, of the yields from `first`; with
// `science_age`, kind 1's a quarter more, truncated, while its owner's
// science age lasts.
int32_t aged_commerce(const City& city, int32_t kind, bool science_age, uint32_t first) {
	const int32_t v = city.yields()[first + static_cast<uint32_t>(kind)];
	if (kind != 1 || !science_age || !civ3::players::in_science_age(civ3::player(city.owner()))) return v;
	return civ3::ftol(static_cast<double>(v) * static_cast<double>(civ3::float_1_25.get()));
}

} // namespace

namespace civ3::bitmap {

bool contains(Bitmap bits, int32_t i) {
	return (bits.bits()[i >> 3] & 1u << (i & 7)) != 0;
}

void set(Bitmap bits, int32_t i, bool on) {
	const uint32_t at = static_cast<uint32_t>(i >> 3);
	const auto mask = static_cast<uint8_t>(1u << (i & 7));
	bits.bits()[at] = static_cast<uint8_t>(on ? bits.bits()[at] | mask : bits.bits()[at] & ~mask);
}

void init(Bitmap bits, int32_t count, bool clear) {
	bits.bit_count() = count;
	bits.byte_count() = static_cast<int32_t>(static_cast<uint32_t>(count) + 7) / 8;
	if (clear) civ3::bytes_of(bits.bits()).fill(0, sizeof(Bitmap::Layout::bits));
}

} // namespace civ3::bitmap

namespace civ3::cities {

bool has_improvement(City city, int32_t b, bool include_auto) {
	if (b == -1) return true;
	const int32_t required = civ3::scenario::building(b).required_government();
	if (required != -1 && required != civ3::player(city.owner()).government()) return false;
	if (include_auto && (owner_auto_has(city, b) || owner_auto_has(city, landmass_key(city, b))))
		return true;
	return bitmap::contains(city.improvements(), b);
}

bool improvement_obsolete(City city, int32_t b) { return obsolete(city, b); }

// More production (none once obsolete), then less maintenance, then less
// pollution.
bool improvement_beats(City city, int32_t b, int32_t production, int32_t maintenance, int32_t pollution) {
	const Building r = civ3::scenario::building(b);
	const int32_t own = improvement_obsolete(city, b) ? 0 : r.production().get();
	if (own != production) return own > production;
	if (r.maintenance() != maintenance) return r.maintenance() < maintenance;
	return r.pollution() < pollution;
}

// The capital is the city list's, inlined; without a route to it, a city's
// own resources count. The count of the offers is called, and not used.
bool has_resource(City city, int32_t r) {
	if (r == -1 || r >= civ3::the_scenario().resource_count()) return false;
	const auto own = [&] { return (city.resources() & 1u << (r & 31)) != 0; };
	const int32_t capital = civ3::player(city.owner()).capital();
	if (capital == -1) return own();
	const City at = find_city(the_city_list(), capital);
	if (!trade_net::connected(civ3::the_trade_net(), city, at, static_cast<int32_t>(city.owner())))
		return own();
	if (players::imports_resource(civ3::player(city.owner()), r)) return true;
	const int32_t id = civ3::player(city.owner()).id();
	if (!(the_game().player_bits() & 1u << (id & 31)) || !own()) return false;
	civ3::players::count_resource_offers(civ3::player(city.owner()), r);
	return false;
}

bool can_trade_via_air(City city) { return count_with(city, Building::allows_air_trade) > 0; }
bool can_trade_via_water(City city) { return count_with(city, Building::allows_water_trade) > 0; }

int32_t improvement_maintenance(City city, int32_t b) {
	if (hash_table::look_up(owner_hash(city), b, gaddr<int32_t>(nullptr))) return 0;
	if (owner_auto_has(city, landmass_key(city, b))) return 0;
	if (players::count_wonders_with_flag(civ3::player(city.owner()), pays_trade_maintenance, City{0}) > 0 &&
	    (civ3::scenario::building(b).characteristics() & Building::commercial))
		return 0;
	return civ3::scenario::building(b).maintenance();
}

// The original indexes the yields unchecked.
int32_t net_commerce(City city, int32_t kind, bool science_age) {
	const int32_t sum = city.yields()[static_cast<uint32_t>(kind) + 6] + city.yields()[static_cast<uint32_t>(kind) + 9];
	if (kind != 1 || !science_age || !civ3::players::in_science_age(civ3::player(city.owner()))) return sum;
	return civ3::ftol(static_cast<double>(sum) * static_cast<double>(civ3::float_1_25.get()));
}

// The offsets are locals 0xc and 8 below the entry esp (the original's 0x10
// and 0xc), the walk's next slot n's argument slot.
bool controls_tile(City city, int32_t n, bool consider_enemies) {
	int32_t n_slot_storage = n;
	if (n == 0) return true;
	if (n >= city_tiles) return false;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const auto dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	map::neighbor_offset(n, dx.ptr(), dy.ptr());
	const Map map = the_map();
	const int32_t x = map::wrap_x(map, city.x() + dx);
	const int32_t y = civ3::map::wrap_coord(city.y() + dy, map.height(), map.wrap_flags() & Map::wraps_y);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return false;
	if (static_cast<uint8_t>(civ3::map::tile_at(x, y).get_territory()) != city.owner())
		return false;
	if (!consider_enemies || !map::in_bounds(map, x, y)) return true;
	const units::Stack s{civ3::local_view<int32_t>(n_slot_storage).ptr()};
	for (int32_t slot = s.first(civ3::map::tile_at(x, y)); slot != -1; slot = s.after()) {
		const IdList units = the_unit_list();
		const Unit u = find_unit(units, slot);
		if (!u) continue;
		if (units::attack_strength(u) <= 0 && units::defence_strength(u) <= 0)
			continue;
		if (players::is_enemy_unit(civ3::player(city.owner()), u) &&
		    units::is_visible_to(u, -1, 1u))
			return false;
	}
	return true;
}

int32_t requires_improvement_to_grow(City city) {
	if (city.population().size() >= city_level_max_size(0) && count_with(city, Building::allows_city_level_2) == 0 &&
	    !map::has_fresh_water(the_map(), city.x(), city.y())) {
		const int32_t b = first_with(Building::allows_city_level_2);
		if (b != -1) return b;
	}
	if (city.population().size() >= city_level_max_size(1) && count_with(city, Building::allows_city_level_3) == 0)
		return first_with(Building::allows_city_level_3);
	return -1;
}

// The recursion over the upgrades passes `exclude_upgradable` as 0.
bool can_build_unit(City city, int32_t type, bool exclude_upgradable, int32_t passed_on, uint32_t allow_kings) {
	if (!players::can_build_unit(civ3::player(city.owner()), type, passed_on, allow_kings != 0)) return false;
	if (exclude_upgradable &&
	    !(biq::unit_type::has_ability(civ3::scenario::unit_type(type), int32_t{UnitType::starts_golden_age}) &&
	      civ3::player(city.owner()).golden_age_end() == -1)) {
		for (int32_t up = civ3::scenario::unit_type(type).upgrade_to(); up != -1; up = civ3::scenario::unit_type(up).upgrade_to())
			if (can_build_unit(city, up, false, passed_on, allow_kings)) return false;
	}
	if (civ3::scenario::unit_type(type).unit_class() == UnitType::sea &&
	    !on_large_sea(civ3::map::largest_adjacent_sea(civ3::the_map(), city.x(), city.y())))
		return false;
	for (uint32_t i = 0; i < 3; ++i) {
		const int32_t r = civ3::scenario::unit_type(type).required_resources()[i];
		if (r != -1 && !has_resource(city, r)) return false;
	}
	return !biq::unit_type::has_ability(civ3::scenario::unit_type(type), int32_t{UnitType::army}) ||
	       players::count_wonders_with_small_flag(civ3::player(city.owner()), Building::builds_armies_without_leader, city) != 0;
}

// The radius's offsets are locals 0x10 and 0xc below the entry esp.
bool can_build_improvement(City city, int32_t b, uint32_t strict) {
	const Map map = the_map();
	if (!players::can_build_improvement(civ3::player(city.owner()), b, static_cast<uint8_t>(strict) != 0)) return false;
	if (has_improvement(city, b, true) || obsolete(city, b)) return false;
	const Building bldg = civ3::scenario::building(b);
	for (uint32_t i = 0; i < 2; ++i) {
		const int32_t r = bldg.required_resources()[i];
		if (r != -1 && !has_resource(city, r)) return false;
	}
	if ((bldg.characteristics() & Building::coastal_installation) &&
	    !on_large_sea(largest_adjacent_sea(city)))
		return false;
	const int32_t required = bldg.required_building();
	if (required > -1 && bldg.required_building_count() == 1 && !has_improvement(city, required, true))
		return false;
	if ((bldg.flags() & Building::allows_city_level_2) &&
	    static_cast<uint8_t>(civ3::map::has_fresh_water(civ3::the_map(), city.x(), city.y())))
		return false;
	if ((bldg.flags() & Building::allows_city_level_3) && !larger_than_town(city)) return false;
	if ((bldg.flags() & Building::must_be_near_river) && !map::river_within(map, city.x(), city.y(), city_tiles)) return false;
	if ((bldg.flags() & Building::must_be_near_water) && !map::river_within(map, city.x(), city.y(), city_tiles) && !map::lake_within(map, city.x(), city.y(), city_tiles))
		return false;
	if (bldg.bombard_defence() > 0 && larger_than_town(city)) return false;
	if (static_cast<uint8_t>(strict) && (city.status() & status_10) && city.shields() > 1 &&
	    !players::improvement_is_plain(civ3::player(city.owner()), b) &&
	    !(bldg.flags() & Building::capitalization))
		return false;
	if ((bldg.small_wonder_flags() & Building::reduces_corruption) &&
	    city.id() == civ3::player(city.owner()).capital())
		return false;
	if (bldg.flags() & Building::required_resources_in_radius) {
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const auto dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
		for (uint32_t i = 0; i < 2; ++i) {
			const int32_t r = bldg.required_resources()[i];
			if (r == -1) continue;
			for (int32_t n = 0;; ++n) {
				if (n >= city_tiles) return false;
				map::neighbor_offset(n, dx.ptr(), dy.ptr());
				const int32_t x = civ3::map::wrap_coord(city.x() + dx, map.width(), map.wrap_flags() & Map::wraps_x);
				const int32_t y = civ3::map::wrap_coord(city.y() + dy, map.height(), map.wrap_flags() & Map::wraps_y);
				if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
				if (static_cast<uint8_t>(civ3::map::tile_at(x, y).get_territory()) != city.owner())
					continue;
				const Tile t = civ3::map::tile_at(x, y);
				const uint32_t seen = static_cast<uint32_t>(civ3::tile::resource_visible_to(t, city.owner()));
				if (static_cast<int32_t>(seen) == r) break;
			}
		}
	}
	return !owner_auto_has(city, landmass_key(city, b));
}

int32_t building_defence_bonus(City city) {
	int32_t best = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!has_improvement(city, b, true) || obsolete(city, b)) continue;
		const Building bldg = civ3::scenario::building(b);
		if (larger_than_town(city) && bldg.bombard_defence() != 0) continue;
		uint32_t times = 1;
		if (bldg.bombard_defence() > 0 &&
		    players::count_wonders_with_flag(civ3::player(city.owner()), uint32_t{Building::doubles_city_defences}, City{0}) != 0)
			times = 2;
		const auto bonus = static_cast<int32_t>(static_cast<uint32_t>(bldg.defence_bonus()) * times);
		if (best <= bonus) best = bonus;
	}
	return best;
}

// The improvements it has (or gets everywhere, with `include_auto`) that
// are not obsolete for its owner, as the original walks them, the count read
// again after each.
template <class F> void each_working(City city, bool include_auto, F&& f) {
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b)
		if (has_improvement(city, b, include_auto) && !obsolete(city, b))
			if (f(b, civ3::scenario::building(b))) return;
}

int32_t naval_power(City city) {
	int32_t sum = 0;
	each_working(city, true, [&](int32_t, const Building& b) {
		sum = static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(b.naval_power()));
		return false;
	});
	return sum;
}

bool working_with_flag(City city, uint32_t flag) {
	bool found = false;
	each_working(city, true, [&](int32_t, const Building& b) { return found = (b.flags() & flag) != 0; });
	return found;
}

bool takes_special_bombard(City city) { return working_with_flag(city, Building::takes_special_bombard); }

bool stops_stealth_attack(City city) { return working_with_flag(city, Building::stops_stealth_attack); }

// The type's teleport action is in the special actions' word, as the
// telepad check's (unit_can_carry_by_telepad).
bool can_teleport(City city, Unit u) {
	const UnitType t = civ3::scenario::unit_type(u.type());
	bool found = false;
	each_working(city, true, [&](int32_t k, const Building& b) {
		if (!(b.flags() & Building::unit_telepad)) return false;
		if (!(t.actions()[UnitType::special_actions] & 0x10008000u)) return false;
		if (!biq::int_list::contains(t.building_telepads(), k)) return false;
		return found = city.teleports() < 1;
	});
	return found;
}

void count_teleport(City city, Unit) { city.teleports() += 1; }

// The original walks the improvements a second time where the first finds
// none and it was asked whether one was destroyed, which finds none again;
// its flag of none destroyed is set only after a second walk that finds
// one, which none does.
int32_t naval_bombard_building(City city, gaddr<uint8_t> none_destroyed) {
	if (none_destroyed) deref(none_destroyed).set(0);
	int32_t best = 0, chosen = 0;
	for (int32_t pass = 0;; ++pass) {
		each_working(city, false, [&](int32_t k, const Building& b) {
			if (b.naval_bombard_defence() > best) {
				best = b.naval_bombard_defence();
				chosen = k;
			}
			return false;
		});
		if (best != 0) {
			if (pass == 0) {
				add_or_remove_improvement(city, chosen, 0u, 0u);
			} else {
				deref(none_destroyed).set(1);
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
int32_t bombard_building(City city, gaddr<uint8_t> none_destroyed) {
	if (none_destroyed) deref(none_destroyed).set(0);
	int32_t best = -1, chosen = -1;
	for (int32_t pass = 0;; ++pass) {
		const int32_t size = city.population().size();
		if (size <= civ3::the_scenario().rules().city_level_max_size()[1] &&
		    size <= civ3::the_scenario().rules().city_level_max_size()[0]) {
			each_working(city, pass != 0, [&](int32_t k, const Building& b) {
				if (b.bombard_defence() > best) {
					best = b.bombard_defence();
					chosen = k;
				}
				return false;
			});
		}
		if (best != -1) {
			if (pass == 0) {
				add_or_remove_improvement(city, chosen, 0u, 0u);
			} else if (none_destroyed) {
				deref(none_destroyed).set(1);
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
int32_t upgrade_type(City city, int32_t type) {
	int32_t to = civ3::scenario::unit_type(type).upgrade_to();
	while (to != -1 && !can_build_unit(city, to, true, 0, true)) to = civ3::scenario::unit_type(to).upgrade_to();
	if (to == -1) return to;
	if (civ3::scenario::unit_type(to).base_type() != -1) to = civ3::scenario::unit_type(to).base_type();
	const int32_t count = civ3::the_scenario().unit_type_count();
	for (int32_t t = 0; t < count; ++t) {
		if (t != to && civ3::scenario::unit_type(t).base_type() != to) continue;
		if (civ3::scenario::unit_type(type).ai_strategies() == civ3::scenario::unit_type(t).ai_strategies()) return t;
	}
	return to;
}

// Whether the city shows an icon on the HUD: for the screen's player, an
// intelligence agency (a small wonder of allows_spy_missions) whose
// espionage of kind 2 can act; else being its owner's capital.
bool has_hud_icon(City city) {
	const Player owner = player(city.owner());
	if (int32_t{city.owner()} == civ3::the_main_screen().screen_player()) {
		if (players::count_wonders_with_small_flag(owner, biq::Building::allows_spy_missions, city) > 0 &&
		    owner.espionage()[1].can_run_mission())
			return true;
	}
	return city.id() == civ3::player(city.owner()).capital();
}

// Whether the city has barracks: a building of veteran_land_units that its
// owner has not made obsolete by the building's tech.
uint32_t has_barracks(City city) {
	int32_t n = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!has_improvement(city, b, true)) continue;
		const int32_t obsolete = civ3::scenario::building(b).obsolete_by();
		if (obsolete >= 0 && players::has_tech(player(city.owner()), obsolete)) continue;
		if (civ3::scenario::building(b).flags() & Building::veteran_land_units) ++n;
	}
	return n > 0;
}

// Whether the screen's player can carry out espionage from the city's box:
// in its own city, with an intelligence agency and a spy's espionage that can
// act, or in its capital with a diplomat's; in another's capital, with an
// embassy there at peace, or with a spy planted.
uint8_t can_conduct_espionage(City city) {
	const int32_t owner = city.owner(), screen = civ3::the_main_screen().screen_player();
	const Player p = player(owner);
	if (owner == screen) {
		if (players::count_wonders_with_small_flag(p, biq::Building::allows_spy_missions, city) > 0 &&
		    p.espionage()[1].can_run_mission())
			return 1;
		return city.id() == p.capital() && p.espionage()[0].can_run_mission();
	}
	if (city.id() != p.capital()) return 0;
	const Player watcher = player(screen);
	if (watcher.embassy()[owner] && !watcher.at_war()[owner]) return 1;
	return watcher.spy()[owner] != 0;
}

// The city's HUD icons, drawn on `surface` at (x, y), each kept with where
// it is: for the screen's player's city its intelligence agency's (as
// has_hud_icon's), and for its capital the capital's and, where its
// espionage of kind 1 can act, the embassy's; for another's capital, the
// spy's where the screen's player has one there, the capital's, and the
// embassy's where it has one and is at peace with the owner.
void draw_hud_icon(City city, Surface surface, int32_t x, int32_t y) {
	constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2;
	for (uint32_t k = 0; k < 9; ++k) city.hud_icons()[k] = -1;
	city.hud_drawn() = 0;
	int32_t icons[3];
	int32_t n = 0;
	const int32_t owner = city.owner(), screen = civ3::the_main_screen().screen_player();
	const Player p = player(owner);
	const auto capital = [&] { return city.id() == civ3::player(owner).capital(); };
	const Player viewer = civ3::player(screen);
	if (owner == screen) {
		if (players::count_wonders_with_small_flag(p, biq::Building::allows_spy_missions, city) > 0 &&
		    p.espionage()[1].can_run_mission())
			icons[n++] = spy_icon;
		if (capital()) {
			icons[n++] = capital_icon;
			if (p.espionage()[0].can_run_mission()) icons[n++] = embassy_icon;
		}
	} else if (capital()) {
		if (viewer.spy()[owner]) icons[n++] = spy_icon;
		icons[n++] = capital_icon;
		if (viewer.embassy()[owner] && !viewer.at_war()[owner]) icons[n++] = embassy_icon;
	}
	for (int32_t i = 0; i < n; ++i) {
		civ3::engine::sprite_draw(the_city_icons()[icons[i]], surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette(0));
		city.hud_icons()[3 * i] = icons[i];
		city.hud_icons()[3 * i + 1] = x;
		city.hud_icons()[3 * i + 2] = y;
		city.hud_drawn() = 1;
	}
}

// The kind of the first icon city_draw_hud_icon drew whose square holds
// (x, y), the spy's or the embassy's (not the capital's), or -1. The
// squares are 25 pixels and edges, a constant of .rdata (0x0066d518).
int32_t hud_icon_at(City city, int32_t x, int32_t y, uint32_t) {
	constexpr int32_t size = 25, capital_icon = 1;
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t kind = city.hud_icons()[3 * k], left = city.hud_icons()[3 * k + 1], top = city.hud_icons()[3 * k + 2];
		if (kind <= -1 || kind == capital_icon) continue;
		if (x < left || x > left + size || y < top || y > top + size) continue;
		return kind;
	}
	return -1;
}

void draw_framed(City city, Surface surface, int32_t x, int32_t y, uint32_t, uint32_t a5, uint32_t a6, int32_t shift) {
	const auto sizes = [&](uint32_t k) { return civ3::the_scenario().rules().city_level_max_size()[k].get(); };
	const int32_t size = city.population().size();
	int32_t level = size > sizes(1) ? 2 : size > sizes(0) ? 1 : 0;
	const Player owner = player(city.owner());
	if (city.id() == owner.capital()) level = std::min(level + 1, 2);
	if (level == 0 && size_level(city) <= 0 && bombard_defence(city) > 0)
		level = 3;
	const int32_t group = civ3::the_scenario().civilizations()[owner.race()].culture_group();
	const Sprite sprite = the_city_sprites()[(owner.era() + level * 4) * 5 + group];
	const uint32_t width_shift = static_cast<uint32_t>(shift) & 31;
	engine::sprite_draw_scaled(sprite, surface, static_cast<uint32_t>(x - (sprite.width().get() >> width_shift)), static_cast<uint32_t>(y - (sprite.height().get() >> width_shift)), a5, a6, static_cast<uint32_t>(shift), Palette(0));
	// The map's zoom asked twice, its answer unread.
	::civ3::the_map().zoomed();
	::civ3::the_map().zoomed();
}

int32_t count_improvements_with_flag(City city, uint32_t flag) { return count_with(city, flag); }

bool has_improvements(City city) {
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b)
		if (has_improvement(city, b, false) && destructible(b)) return true;
	return false;
}

bool has_unprotected_improvement(City city, int32_t b) {
	return has_improvement(city, b, false) && destructible(b);
}

int32_t improvement_gold(City city, int32_t b) {
	const int32_t cost = improvement_cost(city, b);
	return civ3::checked_div(cost, civ3::the_scenario().rules().shield_cost_in_gold(), "city_improvement_gold");
}

int32_t improvement_shields(City city, int32_t b) {
	if (!players::knows_tech_with_flags(civ3::player(city.owner()), uint32_t{sale_into_order})) return 0;
	if (city.order().type() == City::improvement &&
	    !players::improvement_is_plain(civ3::player(city.owner()), city.order().id()))
		return 0;
	return improvement_cost(city, b) / 4;
}

// The original tail-jumps to the owner's test with the order in its argument
// slot, which nothing reads after it.
bool can_take_outside_shields(City city, int32_t) {
	if (city.order().type() != City::improvement) return true;
	return players::improvement_is_plain(civ3::player(city.owner()), city.order().id());
}

// A building that draws tourists (wonder_flags' bit 17 [likely]) earns
// commerce once it is more than a thousand years old, more by its age.
int32_t tourism(City city, int32_t b) {
	if (!(civ3::scenario::building(b).wonder_flags() & Building::draws_tourists)) return 0;
	const auto age = civ3::game::city_building_age(city.buildings(), static_cast<uint32_t>(b));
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
int32_t wealth_income(City city) {
	if (city.order().type() != City::improvement) return 0;
	if (!(civ3::scenario::building(city.order().id()).flags() & Building::capitalization)) return 0;
	if (city.yields()[City::shields_net] <= 0) return 0;
	const int32_t cost = civ3::the_scenario().rules().shield_cost_in_gold();
	int32_t per = cost;
	if (players::knows_tech_with_flags(civ3::player(city.owner()), uint32_t{halves_wealth_cost})) {
		const int32_t half = cost / 2;
		per = half >= 1 ? half : 1;
	}
	const int32_t shields = city.yields()[City::shields_net];
	if (per > shields) return 1;
	return civ3::checked_div(shields, per, "city_wealth_income");
}

int32_t bombard_defence(City city) {
	if (larger_than_town(city)) return 0;
	int32_t best = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!has_improvement(city, b, true) || obsolete(city, b)) continue;
		const auto doubled = [&] {
			const int32_t wonders = players::count_wonders_with_flag(civ3::player(city.owner()), uint32_t{Building::doubles_city_defences}, City{0});
			return static_cast<int32_t>(static_cast<uint32_t>(wonders + 1) * static_cast<uint32_t>(civ3::scenario::building(b).bombard_defence()));
		};
		if (best > doubled()) continue;
		best = doubled();
	}
	return best;
}

bool is_walled_town(City city) {
	return !larger_than_town(city) && bombard_defence(city) > 0;
}

int32_t naval_bombard_defence(City city) {
	int32_t best = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!has_improvement(city, b, true) || obsolete(city, b)) continue;
		const int32_t d = civ3::scenario::building(b).naval_bombard_defence();
		if (best <= d) best = d;
	}
	return best;
}

int32_t air_defence(City city) {
	int32_t sum = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!has_improvement(city, b, true) || obsolete(city, b)) continue;
		sum = sum + civ3::scenario::building(b).air_power();
	}
	return sum;
}

bool reaches_capital(City city) {
	const int32_t capital = civ3::player(city.owner()).capital();
	if (capital == -1) return false;
	const City cap{the_city_list().object(capital).as<City>()};
	return trade_net::connected(civ3::the_trade_net(), city, cap, int32_t{city.owner()});
}

int32_t largest_adjacent_sea(City city) {
	return static_cast<int32_t>(
		static_cast<uint32_t>(civ3::map::largest_adjacent_sea(civ3::the_map(), city.x(), city.y())));
}

// The offsets are locals 8 and 4 below the entry esp.
bool on_sea(City city, int32_t sea) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	for (int32_t n = 1; n < 9; ++n) {
		const auto [x, y] = around(dx, dy, n, city);
		if (!civ3::map::in_bounds(civ3::the_map(), x, y)) continue;
		if (!static_cast<uint8_t>(civ3::map::tile_at(x, y).is_water())) continue;
		if (static_cast<int16_t>(civ3::map::tile_at(x, y).get_landmass()) == sea) return true;
	}
	return false;
}

// The x offset is the argument's slot, the y offset a local 4 below the
// entry esp.
bool tile_in_area(City city, int32_t n) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t n_slot_storage = n;
	const auto [x, y] = around(civ3::local_view<int32_t>(n_slot_storage), civ3::local_view<int32_t>(result_storage), n, city);
	if (!civ3::map::in_bounds(civ3::the_map(), x, y)) return false;
	return civ3::map::tile_at(x, y).city_area() == city.id();
}

int32_t specialist_commerce(City city, int32_t kind, bool science_age) {
	return aged_commerce(city, kind, science_age, City::specialist_luxury);
}

int32_t rate_commerce(City city, int32_t kind, bool science_age) {
	return aged_commerce(city, kind, science_age, City::luxury);
}

} // namespace civ3::cities

namespace civ3::culture {

// Nothing of an obsolete building but a wonder, nor of one the city has
// that another player built; doubled once the city's building is a thousand
// years old, halved (rounded up) for a mobilized player [likely].
int32_t building_points(Culture self, int32_t b, City city) {
	const bool has = cities::has_improvement(city, b, false);
	if (cities::improvement_obsolete(city, b) && !(civ3::scenario::building(b).characteristics() & Building::wonder))
		return 0;
	if (has && city.buildings().entries()[b].civ() != self.owner()) return 0;
	int32_t points = civ3::scenario::building(b).culture();
	if (has && civ3::game::city_building_age(city.buildings(), static_cast<uint32_t>(b)) >= 1000)
		points = points + points;
	if (civ3::player(self.owner()).mobilized() == 1)
		points = (points + 1) / 2;
	return points;
}

} // namespace civ3::culture

namespace civ3::hash_table {

bool look_up(PlayerHash h, int32_t key, gaddr<int32_t> value) {
	if (!h.buckets().get()) return false;
	const uint32_t start = h.bucket_for(key);
	const auto bucket = [&](uint32_t i) {
		return civ3::Bytes(h.buckets().get()).at<PlayerHashBucket>(i * PlayerHash::bucket_size);
	};
	uint32_t i = start;
	while (bucket(i).key() != key) {
		i = static_cast<int32_t>(i + 1) < h.bucket_count() ? i + 1 : 0;
		if (i == start) return false;
	}
	if (value) deref(value).set(static_cast<int32_t>(bucket(i).value()));
	return true;
}

} // namespace civ3::hash_table

namespace civ3::map {

// The original looks the tile up again before it checks the player; the
// look-up reads nothing that changes, so the order doesn't matter.
int32_t building_defence_bonus_at(int32_t x, int32_t y, int32_t player) {
	int32_t bonus = 0;
	bool of_tile = true;
	if (in_bounds(the_map(), x, y)) {
		const auto id = static_cast<int16_t>(civ3::map::tile_at(x, y).get_city());
		const City city(id_list::object(the_city_list(), int32_t{id}).as<City>());
		if (city) {
			of_tile = false;
			if (cities::resisting_citizens(city, -1) <= 0) {
				const int32_t size = city.population().size();
				const uint32_t level = size > city_level_max_size(1) ? 2 : size > city_level_max_size(0) ? 1 : 0;
				const int32_t base =
					the_scenario().rules().city_level_defence_bonus()[level];
				bonus = cities::building_defence_bonus(city) + base;
			}
		}
	}
	if (of_tile) {
		const int32_t fortress = civ3::the_scenario().rules().fortress_defence_bonus();
		if (civ3::map::tile_at(x, y).has_fortress(0)) bonus = fortress;
		else if (civ3::map::tile_at(x, y).has_barricade(0)) bonus = fortress + fortress;
	}
	if (player == -1) return bonus;
	if (player >= 0 && player < 32 && (civ3::map::tile_at(x, y).radar_cover() & 1u << player))
		bonus = bonus + radar_bonus;
	return bonus;
}

} // namespace civ3::map

// The years since improvement b was built: the year of the game's turn (1
// for a year of 0) less its entry's year. The turn's DATE is a local whose
// address goes to its methods.
int32_t civ3::game::city_building_age(CityBuildings buildings, uint32_t improvement) {
	const int32_t turn = civ3::the_game().turn();
	civ3::storage_t<civ3::Date> now_storage{};
	const civ3::Date now = civ3::local_view<civ3::Date>(now_storage);
	civ3::engine::dataio_construct(now.io());
	now.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(now);
	civ3::date::set_turn(now, turn);
	const int32_t year = now.year() == 0 ? 1 : now.year();
	const int32_t built = buildings.entries()[improvement].year();
	civ3::engine::dataio_destruct(now.io());
	return static_cast<int32_t>(static_cast<uint32_t>(year) - static_cast<uint32_t>(built));
}

// count_bits(v): the bits set in v. The original leaves the count in its
// argument's slot too, which no caller reads (dead_args).
uint32_t civ3::game::count_bits(uint32_t value) { return std::popcount(value); }

