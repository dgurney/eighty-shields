// Territory (civ3/include/civ3/game/territory.h):
// the cities' claims on tiles and the borders' hole-filling pass.
//
// The original keeps neighbor_offset's offsets in its frame and argument
// slots, where they stay, with the calls below them; it looks the tiles up
// through the map's vtable each time, and its culture totals at the first
// player's (players + 0x183c) indexed by the owner, unchecked.

#include "civ3/game/replay.h"
#include "civ3/net/state.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/exe_names.h"
#include "civ3/game/territory.h"
#include "civ3/game/player.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_LITERAL(claim_radii, int32_t[7], {
	0, 4, 10, 20, 36, 52, 82
});

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Map;
using civ3::Tile;
// The terrain the pass leaves alone, and whose tiles only the cities' work
// areas claim.
constexpr int32_t ocean = 13;
// The neighbours the pass looks at, in pairs facing each other: neighbor_offset's
// south-west and north-east, and south-east and north-west of the first ring.
constexpr int32_t first_pair[2] = {7, 3}, second_pair[2] = {1, 5};
// The tiles claimant_at looks at, neighbor_offset's 0 to 8.
constexpr int32_t around = 9;

constexpr uint32_t M32 = 0xFFFFFFFFu;

// A coordinate wrapped once where the map wraps that way, as the original
// inlines map_wrap_x and map_wrap_y.

int32_t culture_total(civ3::GameState& rules_state, uint32_t player) { return civ3::player(rules_state, player)->culture.total; }

// Asked from `depth` below the entry esp, below the caller's kept locals.
uint32_t features_of(Tile* t) {
	return t->get_features();
}

// The tile `n` around (x, y) by neighbor_offset, whose offsets go to dx and
// dy below the calls' depth, wrapped (x first, as `y_first` is not).
struct Place {
	int32_t x, y;
};
Place neighbor(Map* map, int32_t* dx, int32_t* dy, int32_t n, int32_t x, int32_t y, bool y_first) {
	civ3::map::neighbor_offset(n, dx, dy);
	const uint32_t wraps = map->wrap_flags;
	Place p{};
	const auto wrap_x = [&] { p.x = civ3::map::wrap_coord((*dx) + x, map->width, wraps & Map::wraps_x); };
	const auto wrap_y = [&] {
		p.y = civ3::map::wrap_coord((*dy) + y, map->height, wraps & Map::wraps_y);
	};
	if (y_first) {
		wrap_y();
		wrap_x();
	} else {
		wrap_x();
		wrap_y();
	}
	return p;
}

bool on_map(Map* map, const Place& p) {
	return p.x >= 0 && p.x < map->width && p.y >= 0 && p.y < map->height;
}

} // namespace

City* civ3::Map::stronger_claim(civ3::GameState& rules_state, City* a, City* b) {
	const uint8_t owner_a = a->owner, owner_b = b->owner;
	const int32_t culture_a = a->culture[owner_a], culture_b = b->culture[owner_b];
	if (culture_b < culture_a) return a;
	if (culture_a != culture_b) return b;
	switch (a->founded.compare_founding(&b->founded)) {
	case game::Order::earlier: return a;
	case game::Order::later: return b;
	case game::Order::same: break;
	}
	const int32_t total_a = culture_total(rules_state, owner_a), total_b = culture_total(rules_state, owner_b);
	if (total_b < total_a) return a;
	return total_a == total_b && owner_a < owner_b ? a : b;
}

// dx is kept in y's argument slot and dy in a local 4 below the entry esp.
int32_t civ3::Map::claimant_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = this;
	int32_t y_slot_storage = y;
	City* best = map::city_at(rules_state, x, y);
	if (!best) {
		int32_t dy_storage{};
		int32_t* const dx = &y_slot_storage, *dy = &dy_storage;
		for (int32_t n = 0; n < around; ++n) {
			const Place p = neighbor(map, dx, dy, n, x, y, false);
			if (!on_map(map, p)) continue;
			City* city = map::city_at(rules_state, p.x, p.y);
			if (!city) continue;
			best = best ? map->stronger_claim(rules_state, best, city) : city;
		}
		if (!best) return 0;
	}
	return best->owner;
}

// The offsets are locals 0xc and 8 below the entry esp.
int32_t civ3::Map::hole_owner(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t index, int32_t owner) {
	Map* map = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	bool previewed = false;
	if (index > 0) {
		const Place p = neighbor(map, dx, dy, index, x, y, true);
		const int32_t claimant = map->claimant_at(rules_state, p.x, p.y);
		previewed = claimant == 0 || claimant == owner;
	}
	Tile* t = map->tile_xy(x, y);
	if (t->terrain_type() == ocean) return 0;
	if (static_cast<int32_t>(t->get_territory()) && !(features_of(t) & territory::unclaimed)) return 0;
	// A neighbour's territory, or none (false) off the map or marked.
	const auto side = [&](int32_t n, int32_t& v) {
		const Place p = neighbor(map, dx, dy, n, x, y, false);
		if (!on_map(map, p)) return false;
		Tile* there = map->tile_xy(p.x, p.y);
		if (features_of(there) & territory::unclaimed) return false;
		v = previewed && index == n ? owner : static_cast<int32_t>(there->get_territory());
		return true;
	};
	const auto pair = [&](const int32_t (&ns)[2]) {
		int32_t a = 0, b = 0;
		const bool has_a = side(ns[0], a);
		const bool has_b = side(ns[1], b);
		return has_a && has_b && a == b ? a : 0;
	};
	const int32_t first = pair(first_pair);
	const int32_t second = pair(second_pair);
	if (first <= 0) return second > 0 ? second : 0;
	if (second > 0 && first != second && culture_total(rules_state, static_cast<uint32_t>(first)) < culture_total(rules_state, static_cast<uint32_t>(second))) return second;
	return first;
}

namespace {

// The cities' claims' reach by cultural level, the squared distance from the
// city (culture_level, 1 to 6, indexes it unchecked), and the levels a later
// claim's distance is held to.
constexpr int32_t radius_levels = 6;
// The 169 tiles the claims look at around a tile (neighbor_offset's 0 to
// 0xa8), the 21 of a city's area that reach an ocean.
constexpr int32_t claim_tiles = 0xa9, area_tiles = 0x15;
// Who is the first player and the last the masks of players count.
constexpr int32_t first_player = 1, players_end = 32;
// The worker job whose tech an airfield's new owner needs to keep it.
constexpr uint32_t airfield_job = 9;
// The replay's entry of a tile that changes hands.
constexpr uint32_t replay_territory = 6;
// The terrains that bound where a unit may be moved to, sea and ocean, with
// the techs' flags that let the units that sink there go there (and for the
// sea the wonders' flag 1, the lighthouse's [likely]).
constexpr int32_t sea = 12;
constexpr uint32_t safe_coast_tech = 0x2000, safe_sea_tech = 0x4000, safe_coast_wonder = 1;

int32_t radius(int32_t level) {
	return (::source_literals::claim_radii.ptr())[level];
}

// The tile's index as tile_at's, of 16-bit x, and its place from an index:
// y the index over half the width, x twice the rest, odd on odd rows.
// These and the helpers below ask from `depth` below the entry esp, below the
// caller's kept locals.
int16_t landmass_there(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y) {
	return static_cast<int16_t>(map->tile_at(rules_state, x, y)->get_landmass());
}
int32_t terrain_there(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y) {
	return static_cast<int32_t>(map->tile_at(rules_state, x, y)->terrain_type());
}
bool water_there(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y) {
	return (static_cast<uint32_t>(map->tile_at(rules_state, x, y)->is_water()) & 0xFF) != 0;
}
int32_t tile_total(Map* map) { return map->tile_count & 0xFFFF; }

using Spot = civ3::map::TileCoords;
uint8_t territory_there(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y) {
	return static_cast<int32_t>(map->tile_at(rules_state, x, y)->get_territory());
}

bool in_game(civ3::GameState& rules_state, civ3::Player* p) {
	return rules_state.game.player_bits & 1u << (static_cast<uint32_t>(p->id) & 31);
}

// The players at war with `owner`, and those at war with one of `a` and `b`
// and not the other, of those in the game.
uint32_t at_war_with(civ3::GameState& rules_state, uint32_t owner) {
	uint32_t mask = 0;
	for (int32_t i = first_player; i < players_end; ++i) {
		civ3::Player* q = civ3::player(rules_state, i);
		if (in_game(rules_state, q) && q->at_war[static_cast<int32_t>(owner)]) mask |= 1u << i;
	}
	return mask;
}
uint32_t war_differs(civ3::GameState& rules_state, uint32_t a, uint32_t b) {
	uint32_t mask = 0;
	for (int32_t i = first_player; i < players_end; ++i) {
		civ3::Player* q = civ3::player(rules_state, i);
		if (!in_game(rules_state, q)) continue;
		const bool with_a = q->at_war[static_cast<int32_t>(a)], with_b = q->at_war[static_cast<int32_t>(b)];
		if (with_a != with_b) mask |= 1u << i;
	}
	return mask;
}

// Whether a road's tile that changes hands changes the resources a player
// has: a city on it, unless `cities` is false, or a resource whose tech one
// of the owners knows, asked in the order given, the resource read again
// after each.
bool counts_for_resources(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y, std::initializer_list<uint32_t> owners, bool cities = true) {
	if (cities && map->tile_at(rules_state, x, y)->has_city()) return true;
	for (const uint32_t o : owners) {
		Tile* t = map->tile_at(rules_state, x, y);
		const int32_t r = t->resource;
		if (r == -1) continue;
		const int32_t tech = rules_state.scenario.resources[r].required_tech;
		if (civ3::player(rules_state, o)->has_tech(rules_state, tech) && t->resource != -1) return true;
	}
	return false;
}

} // namespace

// The offsets are locals 0x10 and 0xc below the entry esp; the inner loop
// reuses them.
void civ3::Map::give_tile(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player) {
	Map* map = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	const uint8_t old = static_cast<int32_t>(map->tile_xy(x, y)->get_territory());
	if (old == static_cast<uint32_t>(player)) return;
	map->tile_xy(x, y)->set_territory(player);
	rules_state.replay.add(rules_state, replay_territory, player, x, y, nullptr, old);
	if (static_cast<int32_t>(old) > 0) {
		for (int32_t n = 0; n < around; ++n) {
			const Place p = neighbor(map, dx, dy, n, x, y, false);
			if (!on_map(map, p)) continue;
			bool kept = false;
			for (int32_t m = 0; m < around && !kept; ++m) {
				const Place q = neighbor(map, dx, dy, m, p.x, p.y, false);
				kept = on_map(map, q) && static_cast<int32_t>(map->tile_xy(q.x, q.y)->get_territory()) == old;
			}
			if (!kept) civ3::player(rules_state, old)->unsee_by_territory(rules_state, p.x, p.y);
		}
	}
	if (player <= 0) return;
	for (int32_t n = 0; n < around; ++n) {
		const Place p = neighbor(map, dx, dy, n, x, y, false);
		if (on_map(map, p)) civ3::player(rules_state, player)->see_by_territory(rules_state, p.x, p.y);
	}
	Player* owner = civ3::player(rules_state, player);
	const auto here = [&] { return map->tile_xy(x, y); };
	const auto building_in = [&](IdList* list) {
		const int16_t id = static_cast<int16_t>(here()->get_building());
		return list->object(id);
	};
	if (here()->has_colony()) {
		if (MapBuilding* colony{static_cast<MapBuilding*>(building_in(&rules_state.colony_list))}) colony->remove_colony(rules_state, true);
	}
	if (here()->has_camp(0)) owner->capture_camp(rules_state, x, y);
	if (here()->has_goody_hut(0))
		owner->take_goody_hut(rules_state, x, y, nullptr);
	const auto other_owner = [&] { return static_cast<int32_t>(map->tile_at(rules_state, x, y)->building_owner(rules_state)); };
	if (here()->has_airfield(0) && other_owner() != player) {
		const uint32_t was = static_cast<uint32_t>(other_owner());
		City* nearest = civ3::map::nearest_city(rules_state, x, y, static_cast<int32_t>(was), static_cast<int32_t>(M32), static_cast<int32_t>(M32), static_cast<int32_t>(M32), nullptr);
		IdList* units = &rules_state.unit_list;
		for (int32_t i = 0; i <= units->last; ++i) {
			Unit* u = find_unit(units, i);
			if (!u || u->x != x || u->y != y) continue;
			if (rules_state.scenario.unit_types[u->type].unit_class != biq::UnitType::air)
				continue;
			// The original traces "setTerritory" first, through a function
			// that returns at once (debug_trace).
			if (nearest)
				u->rebase(rules_state, int32_t{static_cast<int16_t>(nearest->x)}, int32_t{static_cast<int16_t>(nearest->y)});
			else
				u->despawn(rules_state, 0, false, false, false, false, false, false);
		}
		if (MapBuilding* airfield{static_cast<MapBuilding*>(building_in(&rules_state.airbase_list))}) {
			const int32_t tech = rules_state.scenario.worker_jobs[airfield_job].required_tech;
			if (owner->has_tech(rules_state, tech))
				airfield->transfer_airbase(rules_state, player);
			else
				airfield->remove_airbase(rules_state, true);
		}
	}
	if (here()->has_radar(0) && other_owner() != player &&
	    map->tile_at(rules_state, x, y)->has_radar(0)) {
		const int16_t id = static_cast<int16_t>(map->tile_at(rules_state, x, y)->get_building());
		if (MapBuilding* tower = static_cast<MapBuilding*>(rules_state.radar_tower_list.object(id)))
			tower->remove_radar_tower(rules_state);
	}
	if (here()->has_outpost(0) && other_owner() != player &&
	    map->tile_at(rules_state, x, y)->has_outpost(0)) {
		const int16_t id = static_cast<int16_t>(map->tile_at(rules_state, x, y)->get_building());
		if (MapBuilding* outpost = static_cast<MapBuilding*>(rules_state.outpost_list.object(id)))
			outpost->remove_outpost(rules_state);
	}
}

// neighbor_offset's offsets are locals 0x28 and 0x24 below the entry esp.
// The masks: the players at war with a tile's new owner, or with one of the
// old and new owners but not the other, are told of a tile with a road
// (roads) and of a water tile without one (waters); `lost` has the players
// that lost a tile to another owner in the first two passes.
void civ3::Map::recompute_borders(civ3::GameState& rules_state) {
	Map* map = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	bool resources = false;
	uint32_t roads = 0, waters = 0, lost = 0;
	const auto offset_squared = [&](int32_t n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t ox = (*dx), oy = (*dy);
		return static_cast<int32_t>(static_cast<uint32_t>(oy) * static_cast<uint32_t>(oy) + static_cast<uint32_t>(ox) * static_cast<uint32_t>(ox));
	};
	// What changes for the players when (x, y) goes from `old` to `now`. The
	// holes' pass doesn't ask whether a tile that had an owner holds a city
	// (0x005d53de to 0x005d5457, where the claims' pass does at 0x005d4d2d).
	const auto changed_hands = [&](int32_t x, int32_t y, uint32_t old, uint32_t now, bool claims) {
		if (old == 0) {
			if (map->tile_at(rules_state, x, y)->has_road(rules_state, 0)) {
				if (counts_for_resources(rules_state, map, x, y, {now})) resources = true;
				roads |= at_war_with(rules_state, now);
			} else if (static_cast<uint32_t>(map->tile_at(rules_state, x, y)->is_water()) & 0xFF) {
				waters |= at_war_with(rules_state, now);
			}
			return;
		}
		lost |= 1u << (old & 31);
		if (map->tile_at(rules_state, x, y)->has_road(rules_state, 0)) {
			if (counts_for_resources(rules_state, map, x, y, {old, now}, claims)) resources = true;
			roads |= war_differs(rules_state, old, now);
		} else if (static_cast<uint32_t>(map->tile_at(rules_state, x, y)->is_water()) & 0xFF) {
			waters |= war_differs(rules_state, old, now);
		}
	};

	// The claims: of the cities around each tile within their reach, the
	// first found, unless a later one's claim wins and it is no farther
	// than the reach of the smallest level that holds the first.
	for (int32_t k = 0; k < tile_total(map); ++k) {
		const Spot s = map->tile_coords(k, "recompute_borders");
		const bool ocean_tile = map->tile_xy(s.x, s.y)->terrain_type() == ocean;
		const int32_t x = s.x & 0xFFFF, y = s.y & 0xFFFF;
		City* best = nullptr;
		int32_t best_n = 0;
		for (int32_t n = 0; n < claim_tiles; ++n) {
			const Place p = neighbor(map, dx, dy, n, x, y, false);
			if (!on_map(map, p) || (ocean_tile && n >= area_tiles)) continue;
			City* city = map::city_at(rules_state, p.x, p.y);
			if (!city || offset_squared(n) > radius(city->culture_level)) continue;
			if (!best) {
				best_n = n;
				best = city;
				continue;
			}
			if (map->stronger_claim(rules_state, best, city) == best) continue;
			int32_t level = radius_levels;
			for (int32_t i = 0; i < radius_levels && level == radius_levels; ++i)
				if (offset_squared(best_n) <= radius(i)) level = i;
			if (offset_squared(n) > radius(level)) continue;
			best_n = n;
			best = city;
		}
		if (!best) {
			if (territory_there(rules_state, map, s.x, s.y))
				map->tile_at(rules_state, s.x, s.y)->set_flags(rules_state, 2, territory::unclaimed, static_cast<int32_t>(M32), static_cast<int32_t>(M32));
			continue;
		}
		const uint8_t old = territory_there(rules_state, map, s.x, s.y);
		map->give_tile(rules_state, x, y, best->owner);
		if (old != 0 && old == best->owner) continue;
		changed_hands(s.x, s.y, old, best->owner, true);
	}

	// The holes: each tile without a territory or with the mark takes the
	// owner of its neighbours, again until no tile changes.
	for (bool changed = true; changed;) {
		changed = false;
		for (int32_t k = 0; k < tile_total(map); ++k) {
			const Spot s = map->tile_coords(k, "recompute_borders");
			const uint8_t old = territory_there(rules_state, map, s.x, s.y);
			if (old && !(features_of(map->tile_at(rules_state, s.x, s.y)) & territory::unclaimed)) continue;
			const int32_t x = s.x & 0xFFFF, y = s.y & 0xFFFF;
			const int32_t now = map->hole_owner(rules_state, x, y, 0, 0);
			if (!now) continue;
			map->tile_at(rules_state, s.x, s.y)->clear_flags(rules_state, 2, territory::unclaimed, static_cast<int32_t>(M32), static_cast<int32_t>(M32));
			if (now != old) {
				map->give_tile(rules_state, x, y, now);
				changed_hands(s.x, s.y, old, static_cast<uint32_t>(now), false);
			}
			changed = true;
		}
	}

	// The tiles still marked are no one's.
	for (int32_t k = 0; k < tile_total(map); ++k) {
		const Spot s = map->tile_coords(k, "recompute_borders");
		if (!(features_of(map->tile_at(rules_state, s.x, s.y)) & territory::unclaimed)) continue;
		const uint8_t old = territory_there(rules_state, map, s.x, s.y);
		map->tile_at(rules_state, s.x, s.y)->clear_flags(rules_state, 2, territory::unclaimed, static_cast<int32_t>(M32), static_cast<int32_t>(M32));
		map->give_tile(rules_state, s.x & 0xFFFF, s.y & 0xFFFF, 0);
		if (map->tile_at(rules_state, s.x, s.y)->has_road(rules_state, 0)) {
			if (counts_for_resources(rules_state, map, s.x, s.y, {old})) resources = true;
			roads |= at_war_with(rules_state, old);
		} else if (static_cast<uint32_t>(map->tile_at(rules_state, s.x, s.y)->is_water()) & 0xFF) {
			waters |= at_war_with(rules_state, old);
		}
	}

	for (int32_t i = first_player; i < players_end; ++i) {
		Player* q = civ3::player(rules_state, i);
		if (!in_game(rules_state, q)) continue;
		const uint32_t b = 1u << i;
		if (lost & b) q->refresh_unit_sight(rules_state);
		if (!(roads & b) && !(waters & b)) continue;
		rules_state.trade_net.recompute_player_connections(rules_state, i, static_cast<bool>(roads & b), false, static_cast<int32_t>(M32));
		resources = true;
	}
	if (resources) rules_state.trade_net.recompute_resources(rules_state, false);
}

// The cost of a place is the trade network's path to it (the map's distance
// times 100 without one), a quarter of nearest_city_distance more near one of
// the player's cities, and 100 times that on another landmass. The cost is
// a local 0x2c below the entry esp, at the original's place, which the
// path's search fills and the calls after it stay below.
void civ3::Player::bounce_trespassers(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	int32_t cost_storage{};
	int32_t* const cost = &cost_storage;
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
		Unit* u = find_unit(&rules_state.unit_list, i);
		if (!u || u->owner != p->id) continue;
		if (territory_there(rules_state, map, u->x, u->y) != static_cast<uint32_t>(other)) continue;
		if (!u->is_visible_to(rules_state, other, 0) || u->container != -1 ||
		    u->has_ability(rules_state, biq::UnitType::hidden_nationality))
			continue;
		net->key_x = -1;
		net->key_y = -1;
		net->key_unit = 0;
		net->key_player = -1;
		net->key_flags = 0;
		const int16_t landmass = landmass_there(rules_state, map, u->x, u->y);
		int32_t best = 0x7FFFFFFF, best_x = -1, best_y = -1;
		for (int32_t k = 0; k < tile_total(map); ++k) {
			const Spot s = map->tile_coords(k, "bounce_trespassers");
			const uint8_t owner = territory_there(rules_state, map, s.x, s.y);
			if (owner != 0 && owner != static_cast<uint32_t>(p->id)) continue;
			const int32_t x = s.x & 0xFFFF, y = s.y & 0xFFFF;
			const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
			if (holder != -1 && holder != p->id) continue;
			const auto terrain = [&] { return terrain_there(rules_state, map, s.x, s.y); };
			biq::Terrain* rules = &rules_state.scenario.terrains[terrain()];
			if (rules->impassable) continue;
			if (u->has_ability(rules_state, biq::UnitType::wheeled) && rules->impassable_by_wheeled) continue;
			if (u->has_ability(rules_state, biq::UnitType::sinks_at_sea) &&
			    !civ3::player(rules_state, u->owner)->knows_tech_with_flags(rules_state, safe_coast_tech) &&
			    civ3::player(rules_state, u->owner)->count_wonders_with_flag(rules_state, safe_coast_wonder, nullptr) == 0 &&
			    terrain() == sea)
				continue;
			if (u->has_ability(rules_state, biq::UnitType::sinks_in_ocean) &&
			    !civ3::player(rules_state, u->owner)->knows_tech_with_flags(rules_state, safe_sea_tech) &&
			    terrain() == ocean)
				continue;
			const int32_t kind = rules_state.scenario.unit_types[u->type].unit_class;
			if (kind == biq::UnitType::land) {
				if (water_there(rules_state, map, s.x, s.y)) continue;
			} else if (kind == biq::UnitType::sea) {
				if (!water_there(rules_state, map, s.x, s.y)) continue;
			} else if (kind == biq::UnitType::air) {
				if (!map->tile_at(rules_state, s.x, s.y)->has_city()) continue;
			}
			if (!net->set_unit_path(rules_state, u->x, u->y, x, y, nullptr, 0, trade_net::keep_arrays, cost)) {
				const int32_t ddx = map->distance_x(u->x, x);
				const int32_t ax = ddx < 0 ? -ddx : ddx;
				const int32_t ddy = map->distance_y(u->y, y);
				const int32_t ay = ddy < 0 ? -ddy : ddy;
				const int32_t larger = ax > ay ? ax : ay, smaller = ax < ay ? ax : ay;
				(*cost) = (larger - ((ax + ay) / 2 - smaller + 1) / 2) * 100;
			}
			const int32_t there = landmass_there(rules_state, map, s.x, s.y);
			if (civ3::map::nearest_city(rules_state, x, y, p->id, there, static_cast<int32_t>(M32), static_cast<int32_t>(M32), nullptr) ||
			    civ3::map::nearest_city(rules_state, x, y, p->id, static_cast<int32_t>(M32), static_cast<int32_t>(M32), static_cast<int32_t>(M32), nullptr))
				(*cost) += rules_state.nearest_city_distance / 4;
			if (landmass_there(rules_state, map, s.x, s.y) != landmass) (*cost) *= 100;
			if ((*cost) < best) {
				best = (*cost);
				best_x = x;
				best_y = y;
			}
		}
		if (best_x >= 0 && best_x < map->width && best_y >= 0 && best_y < map->height) {
			u->move(rules_state, best_x, best_y);
			u->set_state(rules_state, 0);
		} else if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
		} else {
			u->despawn(rules_state, 0, false, false, false, false, false, false);
		}
	}
}

