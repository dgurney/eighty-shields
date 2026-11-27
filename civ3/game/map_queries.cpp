// The map's queries of the tiles around a place: the direction of an
// offset, fresh water, rivers, lakes and seas near a tile, a colony's site,
// another player's territory, the largest sea beside a tile and the
// direction toward one; and the queries of what holds a place: the nearest
// city, the owner of the military units on a tile, whether a tile is
// defended, and a river's defence bonus.
//
// Most search the 8 neighbours (neighbor_offset's 1 to 8) or a ring of them,
// each wrapped once where the map wraps and skipped off the map, through
// the offsets' dwords in guest memory, whose addresses neighbor_offset
// takes: they are below the calls' esp here, the original's in its frame.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"


namespace {

using civ3::City;
using civ3::Continent;
using civ3::gaddr;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
// As the original's cdq, xor, sub: INT32_MIN stays itself.
int32_t magnitude(int32_t v) { return v < 0 ? minus(0, v) : v; }

// The offsets' dwords and the calls below them.
constexpr uint32_t depth = 8;

struct Place {
	int32_t x, y;
};

// The n-th neighbour's offset.
Place offset_of(Cpu& c, int32_t n) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
	return {civ3::deref(c, dx).get(), civ3::deref(c, dy).get()};
}

// A coordinate wrapped once, where the map wraps that way.
int32_t wrap_once(bool wraps, int32_t size, int32_t v) {
	if (!wraps) return v;
	return v < 0 ? plus(size, v) : v >= size ? minus(v, size) : v;
}

// (x, y) plus the offset, wrapped.
Place wrapped(const Map& map, int32_t x, int32_t y, Place d) {
	const uint32_t wraps = map.wrap_flags();
	return {wrap_once(wraps & Map::wraps_x, map.width(), plus(x, d.x)),
	        wrap_once(wraps & Map::wraps_y, map.height(), plus(y, d.y))};
}
bool on(const Map& map, Place q) { return q.x >= 0 && q.x < map.width() && q.y >= 0 && q.y < map.height(); }
// The same, false off the map.
bool neighbor(const Map& map, int32_t x, int32_t y, Place d, Place& out) {
	out = wrapped(map, x, y, d);
	return on(map, out);
}

// A unit type's record.
civ3::biq::UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
}

// The map's lookups through its vtable.
Tile tile_xy(Cpu& c, const Map& map, int32_t x, int32_t y) {
	return map.tile_xy_at(c, depth, x, y);
}
Continent continent(Cpu& c, const Map& map, int32_t landmass) {
	return map.continent_at(c, depth, landmass);
}
int32_t landmass_of(Cpu& c, const Tile& t) {
	return static_cast<int16_t>(t.get_landmass_at(c, depth));
}

// The game's map's tile at (x, y) by tile_at's index, unchecked: through
// map_tile, or its inlined lookup, which give the same.
Tile game_tile(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
	return civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(index));
}

// A search of the first `count` tiles around (x, y), from the tile itself,
// for one on the map that passes `test`.
template <class Test> bool any_within(Cpu& c, const Map& map, int32_t x, int32_t y, int32_t count, Test test) {
	for (int32_t n = 0; n < count; ++n) {
		Place q;
		if (neighbor(map, x, y, offset_of(c, n), q) && test(tile_xy(c, map, q.x, q.y))) return true;
	}
	return false;
}

// The slope that parts a direction from its diagonals (0.41421, about
// tan 22.5 degrees).
CIV3_LITERAL(direction_octant, double, 0.41421);

// The direction of (dx, dy2 / 2) where both are positive: east-ish (2), its
// diagonal (3) or south-ish (4) for dx and dy2 = 2 dy.
int32_t octant_of(int32_t dx, int32_t dy2, int32_t steep, int32_t flat, int32_t diagonal) {
	const double octant = direction_octant;
	if (static_cast<double>(dy2) * octant > static_cast<double>(dx)) return steep;
	return octant * static_cast<double>(dx) > static_cast<double>(dy2) ? flat : diagonal;
}

// The territory's owner of a tile, in al.
uint8_t territory_of(Cpu& c, const Tile& t) { return static_cast<uint8_t>(t.get_territory_at(c, depth)); }

} // namespace

namespace civ3::map {

// An offset of x taken the shorter way round on a map that wraps east to
// west, and of y on one that wraps north to south; then by the octant of
// (dx, 2 dy), of which the tiles' diamond makes y count twice, the
// direction (neighbor_offset's 1 to 8): north-east 1, east 2, south-east 3,
// south 4, south-west 5, west 6, north-west 7, north 8.
int32_t direction(Cpu& c, int32_t dx, int32_t dy) {
	const Map map = the_map(c);
	const uint32_t wraps = map.wrap_flags();
	const auto around = [](int32_t d, int32_t size) {
		if (d > size / 2) return minus(d, size);
		if (d < -(size / 2)) return plus(d, size);
		return d;
	};
	if (wraps & Map::wraps_x) dx = around(dx, map.width());
	if (wraps & Map::wraps_y) dy = around(dy, map.height());
	const int32_t dy2 = plus(dy, dy);
	if (dx > 0) {
		if (dy2 > 0) return octant_of(dx, dy2, 4, 2, 3);
		return octant_of(dx, minus(0, dy2), 8, 2, 1);
	}
	const int32_t west = minus(0, dx);
	if (dy2 > 0) return octant_of(west, dy2, 4, 6, 5);
	return octant_of(west, minus(0, dy2), 8, 6, 7);
}

// Of the sea tiles beside (x, y), a land tile (none for a sea tile), that
// no other player than `player` occupies, where it is not -1: whether one
// is there, and in `out_direction` the direction of the first of the
// largest sea, in `out_landmass` the largest sea. The original reads the
// sea's place again from the direction it found, by the game's map.
bool sea_direction(Cpu& c, Map map, int32_t x, int32_t y, int32_t player, gaddr<int32_t> out_direction,
                   gaddr<int32_t> out_landmass) {
	if (out_direction) civ3::deref(c, out_direction) = 0;
	if (out_landmass) civ3::deref(c, out_landmass) = 0xffffffffu;
	if (tile_xy(c, map, x, y).is_water_at(c, depth)) return false;
	bool found = false;
	for (int32_t n = 1; n < 9; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(c, n), q) || !tile_xy(c, map, q.x, q.y).is_water_at(c, depth)) continue;
		found = true;
		if (player != -1) {
			const int32_t holder = direct_at<occupier_at>(c, depth, q.x, q.y, -1, true);
			if (holder != -1 && holder != player) continue;
		}
		if (out_direction) {
			const int32_t best = civ3::deref(c, out_direction).get();
			if (!best) {
				civ3::deref(c, out_direction) = u32(n);
			} else {
				const Place d = offset_of(c, best);
				const int32_t here = continent(c, map, landmass_of(c, game_tile(c, q.x, q.y))).tile_count();
				const uint32_t wraps = map.wrap_flags();
				const int32_t by = wrap_once(wraps & Map::wraps_y, map.height(), plus(d.y, y));
				const int32_t bx = wrap_once(wraps & Map::wraps_x, map.width(), plus(d.x, x));
				if (here > continent(c, map, landmass_of(c, game_tile(c, bx, by))).tile_count())
					civ3::deref(c, out_direction) = u32(n);
			}
		}
		if (out_landmass) {
			const int32_t best = civ3::deref(c, out_landmass).get();
			if (best == -1) {
				civ3::deref(c, out_landmass) = u32(landmass_of(c, game_tile(c, q.x, q.y)));
			} else {
				const int32_t tiles = continent(c, map, landmass_of(c, game_tile(c, q.x, q.y))).tile_count();
				if (tiles > continent(c, map, best).tile_count())
					civ3::deref(c, out_landmass) = u32(landmass_of(c, game_tile(c, q.x, q.y)));
			}
		}
	}
	return found;
}

// Of the sea beside (x, y), the largest by its tiles, the first of equals,
// or -1.
int32_t largest_adjacent_sea(Cpu& c, Map map, int32_t x, int32_t y) {
	int32_t best = -1;
	for (int32_t n = 1; n < 9; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(c, n), q) || !tile_xy(c, map, q.x, q.y).is_water_at(c, depth)) continue;
		const int32_t sea = landmass_of(c, tile_xy(c, map, q.x, q.y));
		if (sea == best) continue;
		if (best == -1) {
			best = sea;
			continue;
		}
		const int32_t tiles = continent(c, map, sea).tile_count();
		if (tiles > continent(c, map, best).tile_count()) best = sea;
	}
	return best;
}

bool has_fresh_water(Cpu& c, Map map, int32_t x, int32_t y) {
	if (static_cast<uint8_t>(map.lake_within(c, x, y, 9))) return true;
	return tile_xy(c, map, x, y).has_river_at(c, depth);
}

bool river_within(Cpu& c, Map map, int32_t x, int32_t y, int32_t count) {
	return any_within(c, map, x, y, count, [&](const Tile& t) { return t.has_river_at(c, depth); });
}

bool water_within(Cpu& c, Map map, int32_t x, int32_t y, int32_t count) {
	return any_within(c, map, x, y, count, [&](const Tile& t) { return t.is_water_at(c, depth); });
}

// A lake: water of a landmass of 20 tiles or fewer.
bool lake_within(Cpu& c, Map map, int32_t x, int32_t y, int32_t count) {
	for (int32_t n = 0; n < count; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(c, n), q) || !tile_xy(c, map, q.x, q.y).is_water_at(c, depth)) continue;
		if (continent(c, map, landmass_of(c, tile_xy(c, map, q.x, q.y))).tile_count() <= lake_tiles) return true;
	}
	return false;
}

// Fresh water there, or irrigation beside it, or with `through_cities` a
// city beside it with fresh water near it (asked without cities).
bool near_fresh_water(Cpu& c, Map map, int32_t x, int32_t y, bool through_cities) {
	if (static_cast<uint8_t>(map.has_fresh_water(c, x, y))) return true;
	for (int32_t n = 1; n < 9; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(c, n), q)) continue;
		if (tile_xy(c, map, q.x, q.y).has_irrigation_at(c, depth, 0)) return true;
		if (through_cities && direct_at<tile::has_city>(c, depth, tile_xy(c, map, q.x, q.y)) &&
		    direct_at<near_fresh_water>(c, depth, map, q.x, q.y, false))
			return true;
	}
	return false;
}

// The tile and its 8 neighbours, by the game's map's size and tiles (the
// lookup inlined, which gives the dummy tile out of the tiles).
bool territory_near(Cpu& c, Map map, int32_t x, int32_t y, int32_t player) {
	const Map game_map = the_map(c);
	for (int32_t n = 0; n < 9; ++n) {
		const Place q = wrapped(map, x, y, offset_of(c, n));
		if (!on(game_map, q)) continue;
		const uint32_t index = (u32(game_map.width() >> 1) * u32(q.y) + ((u32(q.x) & 0xffff) >> 1)) & 0xffff;
		if (territory_of(c, direct_at<tile>(c, depth, game_map, static_cast<int32_t>(index))) == u32(player)) return true;
	}
	return false;
}

// The site check of the tile at (x, y) (slot 0x68).
int32_t colony_block_at(Cpu& c, Map map, int32_t x, int32_t y, int32_t player, uint32_t colonies) {
	const Tile t = tile_xy(c, map, x, y);
	return static_cast<int32_t>(map.colony_block(c, t, player, colonies != 0));
}

// The resource's GOOD record is looked up into the tile argument's slot,
// and the TERR record into the slot below the entry esp, as the original
// keeps them.
int32_t colony_block(Cpu& c, Map map, Tile t, int32_t, bool colonies) {
	civ3::storage_t<gaddr<void>> good_at_storage{};
	civ3::proxy_t<gaddr<void>> good_at = civ3::local_view<gaddr<void>>(good_at_storage);
	civ3::storage_t<gaddr<void>> terrain_at_storage{};
	civ3::proxy_t<gaddr<void>> terrain_at = civ3::local_view<gaddr<void>>(terrain_at_storage);
	constexpr uint32_t below = 8;
	const int32_t resource = static_cast<int32_t>(t.get_resource_at(c, below));
	map.scenario_record_at(c, below, biq::Resource::tag, resource, good_at.ptr());
	const biq::Resource good(c, good_at.get().as<biq::Resource>());
	if (!good || !static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_tradable>(c, below,
		good))) return colony_no_resource;
	if (direct_at<tile::has_city>(c, below, t)) return colony_taken;
	if (colonies && direct_at<tile::has_colony>(c, below, t)) return colony_taken;
	if (static_cast<uint8_t>(t.has_camp_at(c, below, 0))) return colony_taken;
	const int32_t type = static_cast<int32_t>(t.terrain_type_at(c, below));
	map.scenario_record_at(c, below, biq::Terrain::tag, type, terrain_at.ptr());
	if (biq::Terrain(c, terrain_at.get().as<biq::Terrain>()).allow_colonies()) return colony_ok;
	return static_cast<uint8_t>(t.is_water_at(c, below)) ? colony_water : colony_terrain;
}

// What colony_block_at says, but for a site it allows: none for a resource
// the player cannot see or trade, and another player's territory's at x of
// (x, y).
int32_t colony_blocked(Cpu& c, Map map, int32_t x, int32_t y, int32_t player) {
	const int32_t site = direct_at<colony_block_at>(c, depth, map, x, y, player, 1u);
	if (site) return site;
	const Tile t = game_tile(c, x, y);
	if (t.resource() == -1) return colony_no_resource;
	const Ptr<biq::Resource> goods = the_scenario(c).resources();
	if (!direct<players::has_tech>(c, civ3::player(c, u32(player)), goods[u32(t.resource().get())].required_tech()))
		return colony_no_resource;
	if (t.resource() == -1) return colony_no_resource;
	if (!civ3::direct<civ3::biq::resource::is_tradable>(c,
		goods[u32(t.resource().get())]))
		return colony_no_resource;
	if (territory_of(c, tile_xy(c, map, x, y))) return colony_territory;
	return site;
}

// The city nearest (x, y) by map::distance of those the filters leave (each
// for -1 none): of `owner`, on `landmass` or, for a sea (from the map's
// largest_sea on), beside it, not of `not_owner`, on a tile `seen_by` has
// explored (all in a network game whose debug bits show the map), and not
// `exclude`; the first of the nearest, of those nearer than 9999. Its
// distance in nearest_city_distance and half the sum of the two distances
// in nearest_city_steps, both the most int for none.
City nearest_city(Cpu& c, int32_t x, int32_t y, int32_t owner, int32_t landmass, int32_t not_owner, int32_t seen_by,
                  City exclude) {
	constexpr int32_t none = 0x7fffffff, farthest = 9999;
	constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
	nearest_city_distance(c) = none;
	nearest_city_steps(c) = none;
	const Map map = the_map(c);
	const IdList cities = the_city_list(c);
	int32_t best_distance = farthest;
	City best(c, 0);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city(c, cities.object(i).as<City>());
		if (!city) continue;
		if (owner >= 0 && city.owner() != owner) continue;
		if (landmass >= 0) {
			const int32_t seas_from = map.largest_sea();
			if (landmass >= seas_from && seas_from != -1) {
				if (!direct_at<cities::on_sea>(c, depth, city, landmass)) continue;
			} else if (landmass_of(c, game_tile(c, city.x(), city.y())) != landmass) {
				continue;
			}
		}
		if (not_owner >= 0 && city.owner() == not_owner) continue;
		if (seen_by >= 0) {
			const Game game = the_game(c);
			if (civ3::direct<civ3::net::is_multiplayer>(c)) game.debug_bits() = game.debug_bits() & ~network_cleared;
			if ((game.debug_bits() & reveal_all) != reveal_all) {
				const Tile t = direct_at<tile_at>(c, depth, city.x(), city.y());
				const uint32_t id = u32(player(c, u32(seen_by) & 0xff).id());
				if (!(t.explored() & 1u << (id & 31))) continue;
			}
		}
		if (exclude && city == exclude) continue;
		const int32_t dx = magnitude(direct_at<distance_x>(c, depth, map, x, city.x()));
		const int32_t dy = magnitude(direct_at<distance_y>(c, depth, map, y, city.y()));
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		const int32_t d = minus(longer, plus(minus(plus(dx, dy) / 2, shorter), 1) / 2);
		if (d < best_distance) {
			best_distance = d;
			best = city;
		}
	}
	if (!best) return best;
	nearest_city_distance(c) = best_distance;
	const uint32_t wraps = map.wrap_flags();
	const auto span = [](bool wrapped, int32_t size, int32_t a, int32_t b) {
		const int32_t d = magnitude(minus(a, b));
		return wrapped && d > size / 2 ? minus(size, d) : d;
	};
	nearest_city_steps(c) =
		plus(span(wraps & Map::wraps_x, map.width(), x, best.x()), span(wraps & Map::wraps_y, map.height(), y, best.y())) / 2;
	return best;
}

// The units on (x, y) of the game's map, walked by the tile units' list with
// the next's slot in the x argument's slot, as the original keeps it.
template <class Visit> void walk_units(Cpu& c, int32_t x, int32_t y, gaddr<int32_t> next_at, Visit visit) {
	const TileUnits list = the_tile_units(c);
	const Tile t = game_tile(c, x, y);
	auto id = direct_at<tile_units::get>(c, depth, list, static_cast<int32_t>(t.get_unit(c)),
	                                     next_at);
	while (id != -1) {
		if (const Unit u = find_unit(the_unit_list(c), id); u && visit(u)) return;
		id = tile_units::get(c, list, civ3::deref(c, next_at).get(), next_at);
	}
}

// The owner of the first unit of combat on (x, y): one with an attack, a
// defence or a bombardment, or of ability 0x10, seen by `player` where
// `by_sight`; one of hidden nationality (0x11) that is not the player's
// counts as the barbarians' (0), and the barbarians' only where no other's is
// there; -1 for none or off the map.
int32_t military_owner_at(Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight) {
	int32_t x_slot_storage = x;
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return -1;
	int32_t owner = -1;
	walk_units(c, x, y, civ3::local_view<int32_t>(x_slot_storage).ptr(), [&](const Unit& u) {
		// The type's bombardment is asked before and after a nuclear
		// weapon's ability, a cruise missile's or not.
		const auto bombards = [&](bool missile) {
			return type_of(c, u).bombard_strength() > 0 &&
			       direct_at<units::has_ability>(c, depth, u, biq::UnitType::cruise_missile) == missile;
		};
		const bool military = direct_at<units::attack_strength>(c, depth, u) > 0 ||
		                      direct_at<units::defence_strength>(c, depth, u) > 0 || bombards(false) ||
		                      direct_at<units::has_ability>(c, depth, u, biq::UnitType::nuclear) || bombards(true);
		if (!military) return false;
		if (by_sight && player != -1 && !direct_at<units::is_visible_to>(c, depth, u, player, 1)) return false;
		if (direct_at<units::has_ability>(c, depth, u, biq::UnitType::hidden_nationality) && player != -1 && player != 0 &&
		    player != u.owner()) {
			owner = 0;
			return false;
		}
		owner = u.owner();
		return owner != 0;
	});
	return owner;
}

} // namespace civ3::map

namespace civ3::path_finder {

// A unit on (x, y) with a defence, but of the land a unit of 1 hit point or
// less unless `weak_land`, and of the sea unless `weak_sea`.
bool tile_defended(Cpu& c, int32_t x, int32_t y, bool weak_land, bool weak_sea) {
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return false;
	const TileUnits list = the_tile_units(c);
	const Tile t = game_tile(c, x, y);
	int32_t next;
	const auto first = [&](int32_t slot) {
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			const TileUnitSlot s = list.slots()[u32(slot)];
			next = s.next();
			return s.unit().get();
		}
		next = -1;
		return list.no_unit().get();
	};
	// Of more than 1 hit point left (the original's test above 9999 too
	// changes nothing).
	const auto strong = [&](const Unit& u) { return minus(direct_at<units::max_hit_points>(c, depth, u), u.damage()) > 1; };
	for (int32_t id = first(static_cast<int32_t>(t.get_unit(c))); id != -1; id = first(next)) {
		const Unit u = find_unit(the_unit_list(c), id);
		if (!u || direct_at<units::defence_strength>(c, depth, u) <= 0) continue;
		if (type_of(c, u).unit_class() == biq::UnitType::land && !weak_land && !strong(u)) continue;
		if (type_of(c, u).unit_class() == biq::UnitType::sea && !weak_sea && !strong(u)) continue;
		return true;
	}
	return false;
}

} // namespace civ3::path_finder

namespace civ3::map {

// The defence bonus of (x, y)'s terrain, and the river bonus where a river
// lies on its side toward (from_x, from_y): the side of the direction from
// it there, or where (from_x, from_y) is not beside it, of the offset's
// direction (8, north, as 0). Off the map, the terrain's alone.
int32_t river_defence_bonus(Cpu& c, int32_t from_x, int32_t from_y, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const int32_t bonus = direct_at<tile::defence_bonus>(c, depth, game_tile(c, x, y));
	if (from_x < 0 || from_x >= map.width() || from_y < 0 || from_y >= map.height()) return bonus;
	int32_t side = direct_at<neighbor_index>(c, depth, map, x, y, from_x, from_y, 9);
	if (side == -1) {
		const auto around = [](int32_t d, int32_t size) {
			if (d > size / 2) return minus(d, size);
			if (d < -(size / 2)) return plus(d, size);
			return d;
		};
		const int32_t dy = around(minus(from_y, y), map.height());
		const int32_t dx = around(minus(from_x, x), map.width());
		side = direct_at<map::direction_of_offset>(c, depth, dx, dy);
	}
	if (side == 8) side = 0;
	const auto rivers = static_cast<uint8_t>(game_tile(c, x, y).get_rivers(c));
	// The original's shl takes the count modulo 32, and its test the low byte.
	if (!(static_cast<uint8_t>(1u << (u32(side) & 31)) & rivers)) return bonus;
	return plus(bonus, civ3::the_scenario(c).rules().river_defence_bonus());
}

} // namespace civ3::map

CIV3_ADAPTER(map_direction, civ3::map::direction);
CIV3_ADAPTER(map_sea_direction, civ3::map::sea_direction);
CIV3_ADAPTER(map_largest_adjacent_sea, civ3::map::largest_adjacent_sea);
CIV3_ADAPTER(map_has_fresh_water, civ3::map::has_fresh_water);
CIV3_ADAPTER(map_river_within, civ3::map::river_within);
CIV3_ADAPTER(map_water_within, civ3::map::water_within);
CIV3_ADAPTER(map_lake_within, civ3::map::lake_within);
CIV3_ADAPTER(map_near_fresh_water, civ3::map::near_fresh_water);
CIV3_ADAPTER(map_territory_near, civ3::map::territory_near);
CIV3_ADAPTER(map_colony_block_at, civ3::map::colony_block_at);
CIV3_ADAPTER(map_colony_block, civ3::map::colony_block);
CIV3_ADAPTER(map_colony_blocked, civ3::map::colony_blocked);
CIV3_ADAPTER(find_nearest_city, civ3::map::nearest_city);
CIV3_ADAPTER(map_military_owner_at, civ3::map::military_owner_at);
CIV3_ADAPTER(path_finder_tile_defended, civ3::path_finder::tile_defended);
CIV3_ADAPTER(map_river_defence_bonus, civ3::map::river_defence_bonus);
