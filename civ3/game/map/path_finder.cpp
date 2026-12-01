// The path finder's search of the places around a tile for a target
// (civ3/include/civ3/game/path_finder.h).
//
// The searches inline tile_at's index and the map's wrap of a neighbour's
// place; neighbor_offset's offsets and the walks' next slots stay where the
// originals' frames have them, the calls below them. The original reads
// the searching player's sight and treaties through `players`, its wars
// through players_at_war.

#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <algorithm>

namespace {

using civ3::City;
using civ3::Map;
using civ3::PathFinder;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
// The game's debug bit by which every player sees everything.
constexpr uint32_t sees_all = 8;
// Hit points are clamped to this.
constexpr int32_t most_hp = 9999;

int32_t places(PathFinder* f) {
	const int32_t side = f->range + f->range + 1;
	return static_cast<int32_t>(static_cast<uint32_t>(side) * static_cast<uint32_t>(side));
}
bool at_war(civ3::GameState& rules_state, int32_t p, int32_t other) {
	return rules_state.players[p].is_at_war_with(static_cast<uint32_t>(other));
}
bool allied(civ3::GameState& rules_state, int32_t p, int32_t other) { return (civ3::player(rules_state, p)->treaties[other] & 4) != 0; }

// The place of neighbour k around (x, y), as the original wraps it: once
// across an edge that wraps.
bool explored(civ3::GameState& rules_state, PathFinder* f, Tile* t) {
	return t->explored & (1u << (static_cast<uint32_t>(civ3::player(rules_state, f->player)->id) & 31));
}

// Whether the owner of a unit or a city there counts by the relations: none
// without any; the player's own only with `own`; else at war with `at_war`,
// or at peace with `at_peace`.
bool counts(civ3::GameState& rules_state, PathFinder* f, int32_t owner) {
	const uint32_t relations = f->relations;
	const int32_t p = f->player;
	if (!relations) return false;
	if (relations & PathFinder::own) {
		if (p == owner) return true;
	} else if (p == owner) {
		return false;
	}
	if ((relations & PathFinder::at_war) && at_war(rules_state, p, owner)) return true;
	return (relations & PathFinder::at_peace) && !at_war(rules_state, p, owner);
}
// An ally's, which not_allied leaves out.
bool left_out_as_ally(civ3::GameState& rules_state, PathFinder* f, int32_t owner) {
	return (f->kinds & PathFinder::not_allied) && f->player != -1 && owner != -1 && allied(rules_state, f->player, owner);
}

// Walks the places around (x, y) with the map's own wrap (the units'
// search) or the inlined one (the others'), giving each on the map.
template <class Each>
int32_t walk(civ3::GameState& rules_state, PathFinder* f, int32_t& dx, int32_t& dy, Each each) {
	for (int32_t k = 0; k < places(f); ++k) {
		civ3::map::neighbor_offset(k, &dx, &dy);
		Map* map = &rules_state.scenario.map;
		const int32_t x = civ3::map::wrap_coord(f->x + dx, map->width, map->wrap_flags & Map::wraps_x);
		const int32_t y = civ3::map::wrap_coord(f->y + dy, map->height, map->wrap_flags & Map::wraps_y);
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		if (const int32_t found = each(x, y); found != -1) return found;
	}
	return -1;
}

} // namespace

int32_t civ3::PathFinder::find(civ3::GameState& rules_state, uint32_t kinds, int32_t x, int32_t y, int32_t player, int32_t unit, int32_t range, uint32_t relations, uint32_t overlays, bool known_only) {
	PathFinder* f = this;
	f->unit = unit;
	f->y = y;
	f->range = range;
	f->x = x;
	f->player = player;
	f->kinds = kinds;
	f->relations = relations;
	if (!kinds) return -1;
	if (kinds & PathFinder::units)
		if (const int32_t found = f->find_unit(rules_state); found >= 0) return found;
	if (f->kinds & PathFinder::cities)
		if (const int32_t found = f->find_city(rules_state); found >= 0) return found;
	if (f->kinds & PathFinder::tiles)
		if (const int32_t found = f->find_tile(rules_state, overlays, known_only); found >= 0) return found;
	return -1;
}

// The offsets go to the slots of y's argument (dy) and of the range's
// (dx), where the original's frame has them.
bool civ3::PathFinder::in_range(civ3::GameState& rules_state, int32_t from_x, int32_t from_y, int32_t x, int32_t y, int32_t range) {
	int32_t dy = from_y;
	int32_t dx = range;
	const int32_t side = range + range + 1;
	const auto all = static_cast<int32_t>(static_cast<uint32_t>(side) * static_cast<uint32_t>(side));
	for (int32_t k = 0; k < all; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		Map* map = &rules_state.scenario.map;
		const int32_t nx = civ3::map::wrap_coord(dx + from_x, map->width, map->wrap_flags & Map::wraps_x);
		const int32_t ny = civ3::map::wrap_coord(dy + from_y, map->height, map->wrap_flags & Map::wraps_y);
		if (nx >= 0 && nx < map->width && ny >= 0 && ny < map->height && nx == x && ny == y) return true;
	}
	return false;
}

// The frame: the walk of a tile's units' next slot, 0x28 below the entry
// esp, the first unit's 0x1c, and the offsets 0x14 and 0x10. Neighbours
// wrap by the map's own wrap_x and wrap_y. With not_allied, a tile counts
// only where its first units have one the searching unit's bombard may
// hit; the units' answer is the highest of the owners seen, over all the
// places.
int32_t civ3::PathFinder::find_unit(civ3::GameState& rules_state) {
	PathFinder* f = this;
	int32_t next{};
	int32_t first_next{};
	int32_t dx{};
	int32_t dy{};
	civ3::map::tile_at(rules_state, f->x, f->y)->is_water();
	IdList* units = &rules_state.unit_list;
	Unit* u = civ3::find_unit(units, f->unit);
	if (!u) return -1;
	int32_t best = -1;
	for (int32_t k = 0; k < places(f); ++k) {
		map::neighbor_offset(k, &dx, &dy);
		Map* map = &rules_state.scenario.map;
		const int32_t x = map->wrap_x(f->x + dx);
		const int32_t y = map->wrap_y(f->y + dy);
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		if (!explored(rules_state, f, civ3::map::tile_at(rules_state, x, y))) continue;
		if (f->kinds & PathFinder::not_allied) {
			const bool sea = u->has_ability(rules_state, UnitType::lethal_sea);
			const bool land = u->has_ability(rules_state, UnitType::lethal_land);
			bool hit = false;
			for (auto id = civ3::map::first_unit_at(rules_state, x, y, &first_next);
			     id != -1;) {
				Unit* v = civ3::find_unit(units, id);
				if (v && v->bombard_may_hit(rules_state, land, sea)) {
					hit = true;
					break;
				}
				id = rules_state.tile_units.get(first_next, &first_next);
			}
			if (!hit) continue;
		}
		if (!map->in_bounds(x, y)) continue;
		const units::Stack s{&next};
		for (int32_t id = s.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1; id = s.after(rules_state)) {
			Unit* v = civ3::find_unit(units, id);
			if (!v || v == u) continue;
			const uint32_t kinds = f->kinds;
			if (kinds & PathFinder::armed) {
				const bool armed = v->attack_strength(rules_state) > 0 ||
				                   v->defence_strength(rules_state) > 0 ||
				                   civ3::scenario::unit_type(rules_state, v->type)->bombard_strength > 0 ||
				                   v->has_ability(rules_state, UnitType::nuclear);
				// The original also asks the cruise missile's ability of a
				// unit with a bombard strength, which decides nothing.
				if (!armed) continue;
			}
			if ((kinds & PathFinder::carriers) && !v->can_load(rules_state, u)) continue;
			const int32_t owner = v->owner;
			if (!counts(rules_state, f, owner) || left_out_as_ally(rules_state, f, owner)) continue;
			if ((f->kinds & PathFinder::with_ability) && !v->has_ability(rules_state, f->ability)) continue;
			const int32_t p = f->player;
			if (!rules_state.game.has_debug_bit(sees_all) &&
			    !civ3::player(rules_state, p)->sees_tile(rules_state, v->x, v->y) &&
			    !v->owner_on_military_map_of(rules_state, p))
				continue;
			if (!v->is_visible_to(rules_state, f->player, 1)) continue;
			const int32_t searcher = f->player;
			const bool hidden = v->has_ability(rules_state, UnitType::hidden_nationality) && searcher != -1 &&
			                    searcher != 0 && searcher != v->owner;
			if (best > (hidden ? 0 : v->owner)) continue;
			best = v->owner_seen_by(rules_state, f->player);
		}
	}
	return best;
}

// The offsets are locals 8 and 4 below the entry esp.
int32_t civ3::PathFinder::find_city(civ3::GameState& rules_state) {
	PathFinder* f = this;
	int32_t dx{};
	int32_t dy{};
	return walk(rules_state, f, dx, dy, [&](int32_t x, int32_t y) {
		if (!explored(rules_state, f, civ3::map::tile_at(rules_state, x, y))) return -1;
		const int32_t owner = map::city_owner_at(rules_state, x, y);
		if (owner < 0 || !counts(rules_state, f, owner) || left_out_as_ally(rules_state, f, owner)) return -1;
		if ((f->kinds & PathFinder::with_improvement) &&
		    map::city_at(rules_state, x, y)->count_improvements_with_flag(rules_state, f->improvement_flags) == 0)
			return -1;
		return owner;
	});
}

// The offsets are locals 8 and 4 below the entry esp.
int32_t civ3::PathFinder::find_tile(civ3::GameState& rules_state, uint32_t overlays, bool known_only) {
	PathFinder* f = this;
	int32_t dx{};
	int32_t dy{};
	return walk(rules_state, f, dx, dy, [&](int32_t x, int32_t y) {
		if (!explored(rules_state, f, civ3::map::tile_at(rules_state, x, y))) return -1;
		bool has = civ3::map::tile_at(rules_state, x, y)->get_overlays(0) & overlays;
		if (!known_only && !has) has = civ3::map::tile_at(rules_state, x, y)->get_features() & overlays;
		if (!has) return -1;
		const int32_t territory = static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->get_territory());
		if (left_out_as_ally(rules_state, f, territory)) return -1;
		if ((f->kinds & PathFinder::no_city) && civ3::map::tile_at(rules_state, x, y)->has_city()) return -1;
		return territory;
	});
}

bool civ3::Unit::bombard_may_hit(civ3::GameState& rules_state, bool lethal_land_, bool lethal_sea_) {
	Unit* u = this;
	if (u->defence_strength(rules_state) <= 0) return false;
	const auto too_weak = [&] {
		const int32_t hp = u->max_hit_points(rules_state) - u->damage;
		return hp < 0 || (hp <= most_hp && hp <= 1);
	};
	const int32_t kind = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
	if (kind == UnitType::land && !lethal_land_ && too_weak()) return false;
	if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea && !lethal_sea_ && too_weak()) return false;
	return true;
}

