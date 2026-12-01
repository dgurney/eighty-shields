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

#include "civ3/globals.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::Continent;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
// As the original's cdq, xor, sub: INT32_MIN stays itself.

// The offsets' dwords and the calls below them.

struct Place {
	int32_t x, y;
};

// The n-th neighbour's offset.
Place offset_of(int32_t n) {
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	civ3::map::neighbor_offset(n, dx, dy);
	return {(*dx), (*dy)};
}

// A coordinate wrapped once, where the map wraps that way.
int32_t wrap_once(bool wraps, int32_t size, int32_t v) {
	if (!wraps) return v;
	return v < 0 ? size + v : v >= size ? v - size : v;
}

// (x, y) plus the offset, wrapped.
Place wrapped(Map* map, int32_t x, int32_t y, Place d) {
	const uint32_t wraps = map->wrap_flags;
	return {wrap_once(wraps & Map::wraps_x, map->width, x + d.x),
	        wrap_once(wraps & Map::wraps_y, map->height, y + d.y)};
}
bool on(Map* map, Place q) { return q.x >= 0 && q.x < map->width && q.y >= 0 && q.y < map->height; }
// The same, false off the map.
bool neighbor(Map* map, int32_t x, int32_t y, Place d, Place& out) {
	out = wrapped(map, x, y, d);
	return on(map, out);
}

// A unit type's record.

// The map's lookups through its vtable.
int32_t landmass_of(Tile* t) {
	return static_cast<int16_t>(t->get_landmass());
}

// The game's map's tile at (x, y) by tile_at's index, unchecked: through
// map_tile, or its inlined lookup, which give the same.
Tile* game_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
	return map->tile(rules_state, static_cast<int32_t>(index));
}

// A search of the first `count` tiles around (x, y), from the tile itself,
// for one on the map that passes `test`.
template <class Test> bool any_within(Map* map, int32_t x, int32_t y, int32_t count, Test test) {
	for (int32_t n = 0; n < count; ++n) {
		Place q;
		if (neighbor(map, x, y, offset_of(n), q) && test(map->tile_xy(q.x, q.y))) return true;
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

} // namespace

namespace civ3::map {

// An offset of x taken the shorter way round on a map that wraps east to
// west, and of y on one that wraps north to south; then by the octant of
// (dx, 2 dy), of which the tiles' diamond makes y count twice, the
// direction (neighbor_offset's 1 to 8): north-east 1, east 2, south-east 3,
// south 4, south-west 5, west 6, north-west 7, north 8.
int32_t direction(civ3::GameState& rules_state, int32_t dx, int32_t dy) {
	Map* map = &rules_state.scenario.map;
	const uint32_t wraps = map->wrap_flags;
	const auto around = [](int32_t d, int32_t size) {
		if (d > size / 2) return d - size;
		if (d < -(size / 2)) return d + size;
		return d;
	};
	if (wraps & Map::wraps_x) dx = around(dx, map->width);
	if (wraps & Map::wraps_y) dy = around(dy, map->height);
	const int32_t dy2 = dy + dy;
	if (dx > 0) {
		if (dy2 > 0) return octant_of(dx, dy2, 4, 2, 3);
		return octant_of(dx, 0 - dy2, 8, 2, 1);
	}
	const int32_t west = 0 - dx;
	if (dy2 > 0) return octant_of(west, dy2, 4, 6, 5);
	return octant_of(west, 0 - dy2, 8, 6, 7);
}

} // namespace civ3::map

// Of the sea tiles beside (x, y), a land tile (none for a sea tile), that
// no other player than `player` occupies, where it is not -1: whether one
// is there, and in `out_direction` the direction of the first of the
// largest sea, in `out_landmass` the largest sea. The original reads the
// sea's place again from the direction it found, by the game's map.
bool civ3::Map::sea_direction(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, int32_t* out_direction, int32_t* out_landmass) {
	Map* map = this;
	if (out_direction) (*out_direction) = 0;
	if (out_landmass) (*out_landmass) = 0xffffffffu;
	if (map->tile_xy(x, y)->is_water()) return false;
	bool found = false;
	for (int32_t n = 1; n < 9; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(n), q) || !map->tile_xy(q.x, q.y)->is_water()) continue;
		found = true;
		if (player != -1) {
			const int32_t holder = map::occupier_at(rules_state, q.x, q.y, -1, true);
			if (holder != -1 && holder != player) continue;
		}
		if (out_direction) {
			const int32_t best = (*out_direction);
			if (!best) {
				(*out_direction) = static_cast<uint32_t>(n);
			} else {
				const Place d = offset_of(best);
				const int32_t here = map->continent(landmass_of(game_tile(rules_state, q.x, q.y)))->tile_count;
				const uint32_t wraps = map->wrap_flags;
				const int32_t by = wrap_once(wraps & Map::wraps_y, map->height, d.y + y);
				const int32_t bx = wrap_once(wraps & Map::wraps_x, map->width, d.x + x);
				if (here > map->continent(landmass_of(game_tile(rules_state, bx, by)))->tile_count)
					(*out_direction) = static_cast<uint32_t>(n);
			}
		}
		if (out_landmass) {
			const int32_t best = (*out_landmass);
			if (best == -1) {
				(*out_landmass) = static_cast<uint32_t>(landmass_of(game_tile(rules_state, q.x, q.y)));
			} else {
				const int32_t tiles = map->continent(landmass_of(game_tile(rules_state, q.x, q.y)))->tile_count;
				if (tiles > map->continent(best)->tile_count)
					(*out_landmass) = static_cast<uint32_t>(landmass_of(game_tile(rules_state, q.x, q.y)));
			}
		}
	}
	return found;
}

// Of the sea beside (x, y), the largest by its tiles, the first of equals,
// or -1.
int32_t civ3::Map::largest_adjacent_sea(int32_t x, int32_t y) {
	Map* map = this;
	int32_t best = -1;
	for (int32_t n = 1; n < 9; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(n), q) || !map->tile_xy(q.x, q.y)->is_water()) continue;
		const int32_t sea = landmass_of(map->tile_xy(q.x, q.y));
		if (sea == best) continue;
		if (best == -1) {
			best = sea;
			continue;
		}
		const int32_t tiles = map->continent(sea)->tile_count;
		if (tiles > map->continent(best)->tile_count) best = sea;
	}
	return best;
}

uint8_t civ3::MapBase::has_fresh_water(int32_t x, int32_t y) {
	Map* map = static_cast<civ3::Map*>(this);
	if (static_cast<uint8_t>(map->lake_within(x, y, 9))) return true;
	return map->tile_xy(x, y)->has_river();
}

bool civ3::Map::river_within(int32_t x, int32_t y, int32_t count) {
	Map* map = this;
	return any_within(map, x, y, count, [&](Tile* t) { return t->has_river(); });
}

bool civ3::Map::water_within(int32_t x, int32_t y, int32_t count) {
	Map* map = this;
	return any_within(map, x, y, count, [&](Tile* t) { return t->is_water(); });
}

// A lake: water of a landmass of 20 tiles or fewer.
uint8_t civ3::MapBase::lake_within(int32_t x, int32_t y, int32_t count) {
	Map* map = static_cast<civ3::Map*>(this);
	for (int32_t n = 0; n < count; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(n), q) || !map->tile_xy(q.x, q.y)->is_water()) continue;
		if (map->continent(landmass_of(map->tile_xy(q.x, q.y)))->tile_count <= map::lake_tiles) return true;
	}
	return false;
}

// Fresh water there, or irrigation beside it, or with `through_cities` a
// city beside it with fresh water near it (asked without cities).
bool civ3::Map::near_fresh_water(int32_t x, int32_t y, bool through_cities) {
	Map* map = this;
	if (static_cast<uint8_t>(map->has_fresh_water(x, y))) return true;
	for (int32_t n = 1; n < 9; ++n) {
		Place q;
		if (!neighbor(map, x, y, offset_of(n), q)) continue;
		if (map->tile_xy(q.x, q.y)->has_irrigation(0)) return true;
		if (through_cities && map->tile_xy(q.x, q.y)->has_city() &&
		    map->near_fresh_water(q.x, q.y, false))
			return true;
	}
	return false;
}

// The tile and its 8 neighbours, by the game's map's size and tiles (the
// lookup inlined, which gives the dummy tile out of the tiles).
bool civ3::Map::territory_near(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player) {
	Map* map = this;
	Map* game_map = &rules_state.scenario.map;
	for (int32_t n = 0; n < 9; ++n) {
		const Place q = wrapped(map, x, y, offset_of(n));
		if (!on(game_map, q)) continue;
		const uint32_t index = (static_cast<uint32_t>(game_map->width >> 1) * static_cast<uint32_t>(q.y) + ((static_cast<uint32_t>(q.x) & 0xffff) >> 1)) & 0xffff;
		if (game_map->tile(rules_state, static_cast<int32_t>(index))->get_territory() == static_cast<uint32_t>(player)) return true;
	}
	return false;
}

// The site check of the tile at (x, y) (slot 0x68).
int32_t civ3::Map::colony_block_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, uint32_t colonies) {
	Map* map = this;
	Tile* t = map->tile_xy(x, y);
	return static_cast<int32_t>(map->colony_block(rules_state, t, player, colonies != 0));
}

// The resource's GOOD record is looked up into the tile argument's slot,
// and the TERR record into the slot below the entry esp, as the original
// keeps them.
int32_t civ3::MapBase::colony_block(civ3::GameState& rules_state, Tile* t, int32_t, bool colonies) {
	Map* map = static_cast<civ3::Map*>(this);
	void* good_at_storage{};
	void*& good_at = good_at_storage;
	void* terrain_at_storage{};
	void*& terrain_at = terrain_at_storage;
	const int32_t resource = static_cast<int32_t>(t->get_resource());
	map->scenario_record(rules_state, biq::Resource::tag, resource, &good_at);
	biq::Resource* good = static_cast<biq::Resource*>(good_at);
	if (!good || !static_cast<uint8_t>(good->is_tradable())) return map::colony_no_resource;
	if (t->has_city()) return map::colony_taken;
	if (colonies && t->has_colony()) return map::colony_taken;
	if (static_cast<uint8_t>(t->has_camp(0))) return map::colony_taken;
	const int32_t type = static_cast<int32_t>(t->terrain_type());
	map->scenario_record(rules_state, biq::Terrain::tag, type, &terrain_at);
	if (static_cast<biq::Terrain*>(terrain_at)->allow_colonies) return map::colony_ok;
	return static_cast<uint8_t>(t->is_water()) ? map::colony_water : map::colony_terrain;
}

// What colony_block_at says, but for a site it allows: none for a resource
// the player cannot see or trade, and another player's territory's at x of
// (x, y).
int32_t civ3::Map::colony_blocked(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player) {
	Map* map = this;
	const int32_t site = map->colony_block_at(rules_state, x, y, player, 1u);
	if (site) return site;
	Tile* t = game_tile(rules_state, x, y);
	if (t->resource == -1) return map::colony_no_resource;
	biq::Resource* goods = rules_state.scenario.resources;
	if (!civ3::player(rules_state, player)->has_tech(rules_state, goods[t->resource].required_tech))
		return map::colony_no_resource;
	if (t->resource == -1) return map::colony_no_resource;
	if (!goods[t->resource].is_tradable())
		return map::colony_no_resource;
	if (static_cast<int32_t>(map->tile_xy(x, y)->get_territory())) return map::colony_territory;
	return site;
}

namespace civ3::map {

// The city nearest (x, y) by map::distance of those the filters leave (each
// for -1 none): of `owner`, on `landmass` or, for a sea (from the map's
// largest_sea on), beside it, not of `not_owner`, on a tile `seen_by` has
// explored (all in a network game whose debug bits show the map), and not
// `exclude`; the first of the nearest, of those nearer than 9999. Its
// distance in nearest_city_distance and half the sum of the two distances
// in nearest_city_steps, both the most int for none.
City* nearest_city(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t owner, int32_t landmass, int32_t not_owner, int32_t seen_by, City* exclude) {
	constexpr int32_t none = 0x7fffffff, farthest = 9999;
	constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
	rules_state.nearest_city_distance = none;
	rules_state.nearest_city_steps = none;
	Map* map = &rules_state.scenario.map;
	IdList* cities = &rules_state.city_list;
	int32_t best_distance = farthest;
	City* best(0);
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city(static_cast<City*>(cities->object(i)));
		if (!city) continue;
		if (owner >= 0 && city->owner != owner) continue;
		if (landmass >= 0) {
			const int32_t seas_from = map->largest_sea;
			if (landmass >= seas_from && seas_from != -1) {
				if (!city->on_sea(rules_state, landmass)) continue;
			} else if (landmass_of(game_tile(rules_state, city->x, city->y)) != landmass) {
				continue;
			}
		}
		if (not_owner >= 0 && city->owner == not_owner) continue;
		if (seen_by >= 0) {
			Game* game = &rules_state.game;
			if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
			if ((game->debug_bits & reveal_all) != reveal_all) {
				Tile* t = tile_at(rules_state, city->x, city->y);
				const uint32_t id = static_cast<uint32_t>(player(rules_state, static_cast<uint32_t>(seen_by) & 0xff)->id);
				if (!(t->explored & 1u << (id & 31))) continue;
			}
		}
		if (exclude && city == exclude) continue;
		const int32_t dx = civ3::wrapping_abs(map->distance_x(x, city->x));
		const int32_t dy = civ3::wrapping_abs(map->distance_y(y, city->y));
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		const int32_t d = longer - ((dx + dy) / 2 - shorter + 1) / 2;
		if (d < best_distance) {
			best_distance = d;
			best = city;
		}
	}
	if (!best) return best;
	rules_state.nearest_city_distance = best_distance;
	const uint32_t wraps = map->wrap_flags;
	const auto span = [](bool wrapped, int32_t size, int32_t a, int32_t b) {
		const int32_t d = civ3::wrapping_abs(a - b);
		return wrapped && d > size / 2 ? size - d : d;
	};
	rules_state.nearest_city_steps =
		(span(wraps & Map::wraps_x, map->width, x, best->x) + span(wraps & Map::wraps_y, map->height, y, best->y)) / 2;
	return best;
}

// The units on (x, y) of the game's map, walked by the tile units' list with
// the next's slot in the x argument's slot, as the original keeps it.
template <class Visit> void walk_units(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t* next_at, Visit visit) {
	TileUnits* list = &rules_state.tile_units;
	Tile* t = game_tile(rules_state, x, y);
	auto id = list->get(static_cast<int32_t>(t->get_unit()), next_at);
	while (id != -1) {
		if (Unit* u = find_unit(&rules_state.unit_list, id); u && visit(u)) return;
		id = list->get((*next_at), next_at);
	}
}

// The owner of the first unit of combat on (x, y): one with an attack, a
// defence or a bombardment, or of ability 0x10, seen by `player` where
// `by_sight`; one of hidden nationality (0x11) that is not the player's
// counts as the barbarians' (0), and the barbarians' only where no other's is
// there; -1 for none or off the map.
int32_t military_owner_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, bool by_sight) {
	int32_t x_slot_storage = x;
	Map* map = &rules_state.scenario.map;
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return -1;
	int32_t owner = -1;
	walk_units(rules_state, x, y, &x_slot_storage, [&](Unit* u) {
		// The type's bombardment is asked before and after a nuclear
		// weapon's ability, a cruise missile's or not.
		const auto bombards = [&](bool missile) {
			return civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 &&
			       u->has_ability(rules_state, biq::UnitType::cruise_missile) == missile;
		};
		const bool military = u->attack_strength(rules_state) > 0 ||
		                      u->defence_strength(rules_state) > 0 || bombards(false) ||
		                      u->has_ability(rules_state, biq::UnitType::nuclear) || bombards(true);
		if (!military) return false;
		if (by_sight && player != -1 && !u->is_visible_to(rules_state, player, 1)) return false;
		if (u->has_ability(rules_state, biq::UnitType::hidden_nationality) && player != -1 && player != 0 &&
		    player != u->owner) {
			owner = 0;
			return false;
		}
		owner = u->owner;
		return owner != 0;
	});
	return owner;
}

} // namespace civ3::map

namespace civ3::path_finder {

// A unit on (x, y) with a defence, but of the land a unit of 1 hit point or
// less unless `weak_land`, and of the sea unless `weak_sea`.
bool tile_defended(civ3::GameState& rules_state, int32_t x, int32_t y, bool weak_land, bool weak_sea) {
	Map* map = &rules_state.scenario.map;
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return false;
	TileUnits* list = &rules_state.tile_units;
	Tile* t = game_tile(rules_state, x, y);
	int32_t next;
	const auto first = [&](int32_t slot) {
		if (list->slots && slot >= 0 && slot <= list->last) {
			TileUnitSlot* s = &list->slots[slot];
			next = s->next;
			return s->unit;
		}
		next = -1;
		return list->no_unit;
	};
	// Of more than 1 hit point left (the original's test above 9999 too
	// changes nothing).
	const auto strong = [&](Unit* u) { return u->max_hit_points(rules_state) - u->damage > 1; };
	for (int32_t id = first(static_cast<int32_t>(t->get_unit())); id != -1; id = first(next)) {
		Unit* u = find_unit(&rules_state.unit_list, id);
		if (!u || u->defence_strength(rules_state) <= 0) continue;
		if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == biq::UnitType::land && !weak_land && !strong(u)) continue;
		if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == biq::UnitType::sea && !weak_sea && !strong(u)) continue;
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
int32_t river_defence_bonus(civ3::GameState& rules_state, int32_t from_x, int32_t from_y, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const int32_t bonus = game_tile(rules_state, x, y)->defence_bonus(rules_state);
	if (from_x < 0 || from_x >= map->width || from_y < 0 || from_y >= map->height) return bonus;
	int32_t side = map->neighbor_index(x, y, from_x, from_y, 9);
	if (side == -1) {
		const auto around = [](int32_t d, int32_t size) {
			if (d > size / 2) return d - size;
			if (d < -(size / 2)) return d + size;
			return d;
		};
		const int32_t dy = around(from_y - y, map->height);
		const int32_t dx = around(from_x - x, map->width);
		side = map::direction_of_offset(dx, dy);
	}
	if (side == 8) side = 0;
	const auto rivers = static_cast<uint8_t>(game_tile(rules_state, x, y)->get_rivers());
	// The original's shl takes the count modulo 32, and its test the low byte.
	if (!(static_cast<uint8_t>(1u << (static_cast<uint32_t>(side) & 31)) & rivers)) return bonus;
	return bonus + rules_state.scenario.rules.river_defence_bonus;
}

} // namespace civ3::map

