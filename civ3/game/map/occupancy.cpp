// Who holds a tile (civ3/include/civ3/game/map.h): the owners of the city,
// the building and the units at (x, y), and the count of the units there that
// pass a filter.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::TileUnits;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::Stack;
constexpr int32_t none = -1, barbarians = 0;
// The building the filters' wonders count: the small wonder flag 4.
constexpr uint32_t carries_one_more = 4;

// The tile's index, as the original inlines tile_at's: unchecked.

// The original's tile_units_get inlined with `next` in a register.
int32_t step(TileUnits* list, int32_t slot, int32_t& next) {
	if (list->slots && slot >= 0 && slot <= list->last) {
		civ3::TileUnitSlot* s = &list->slots[slot];
		next = s->next;
		return s->unit;
	}
	next = -1;
	return list->no_unit;
}

bool ability_of(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	return u->has_ability(rules_state, static_cast<int32_t>(ability));
}
bool visible_to(civ3::GameState& rules_state, Unit* u, int32_t player) { return u->is_visible_to(rules_state, player, 1u); }

// Whether the search of the occupiers stops at a unit that `counts` lets
// through: at the first owner but the barbarians, who are what it finds, as
// is a unit of hidden nationality not the player's, only where no one
// else's unit is. `found` starts as -1.
template <class Counts>
bool occupies(civ3::GameState& rules_state, Unit* u, int32_t player, int32_t& found, Counts&& counts) {
	if (!counts()) return false;
	if (ability_of(rules_state, u, UnitType::hidden_nationality) && player != -1 && player != barbarians && player != u->owner) {
		found = barbarians;
		return false;
	}
	found = u->owner;
	return found != barbarians;
}

// What the count's filters ask of a unit, by `filter`: a change of the count.
// `seen(p)` is whether player p (-1 for any) sees it; the original asks it
// first, of a, b or d by the filter.
template <class Seen>
int32_t counted(civ3::GameState& rules_state, Unit* u, uint32_t filter, int32_t a, int32_t b, int32_t d, Seen&& seen) {
	UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
	const auto of_class = [&] { return b == -1 || t->unit_class == b; };
	const auto strategy = [&] { return (t->ai_strategies & 1u << (static_cast<uint32_t>(a) & 31)) != 0; };
	// A container of `id`, -1 for any (or none).
	const auto in = [&](int32_t id) { return id == -1 || u->container == id; };
	const auto action = [&] {
		const uint32_t word = t->actions[static_cast<uint32_t>(a) >> 28];
		return (word & static_cast<uint32_t>(a) & UnitType::action_bits) != 0;
	};
	const auto attack = [&] { return u->attack_strength(rules_state) > 0; };
	const auto defence = [&] { return u->defence_strength(rules_state) > 0; };
	const auto ability = [&](uint32_t which) { return ability_of(rules_state, u, which); };
	switch (filter) {
	case 0x00: return seen(a);
	case 0x01: return seen(b) && u->type == a;
	case 0x02: return seen(b) && strategy();
	case 0x03:
		return seen(b) && strategy() && u->escorted_unit() == -1 && u->container == -1;
	case 0x04: return of_class() && seen(a) && (attack() || defence());
	case 0x05: return of_class() && seen(a) && attack();
	case 0x06: return of_class() && seen(a) && defence();
	case 0x07: return of_class() && seen(a) && t->bombard_strength > 0;
	case 0x08: return seen(b) && ability(static_cast<uint32_t>(a));
	case 0x09: {
		// What a unit outside a container carries, an army one more with
		// the wonder; a unit in one takes one off.
		if (!seen(a)) return 0;
		if (u->container != -1) return -1;
		const auto more = [&] {
			civ3::Player* p = civ3::player(rules_state, static_cast<uint32_t>(u->owner));
			return p->count_wonders_with_small_flag(rules_state, carries_one_more, nullptr) > 0;
		};
		const int32_t capacity = t->capacity;
		if (ability(UnitType::army) && more()) return static_cast<int32_t>(static_cast<uint32_t>(capacity) + 1);
		return capacity;
	}
	case 0x0a: return seen(d) && in(b) && u->type == a;
	case 0x0b: return seen(d) && in(b) && strategy();
	case 0x0c: return seen(d) && in(b) && ability(static_cast<uint32_t>(a));
	case 0x0d:
		return seen(b) && in(a) && ability(UnitType::amphibious) && attack() &&
		       (!(u->status & 4) || ability(UnitType::blitz));
	case 0x0e: return seen(b) && u->state == a;
	case 0x0f:
	case 0x10: return seen(b) && action();
	case 0x11: return seen(a) && u->unknown_22c != 0;
	case 0x12: return seen(a) && ability(UnitType::king);
	case 0x13: return seen(a) && ability(UnitType::flag_unit);
	case 0x14: return seen(b) && in(a) && ability(UnitType::flag_unit);
	case 0x15: return seen(a) && u->captive_race != -1;
	case 0x16: return seen(b) && in(a) && u->captive_race != -1;
	default: return 0;
	}
}

} // namespace

namespace civ3::map {

// Both tail-jump to the tile's method.
int32_t city_owner_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	return map->tile_at(rules_state, x, y)->city_owner(rules_state);
}

int32_t building_owner_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	return map->tile_at(rules_state, x, y)->building_owner(rules_state);
}

// The walk's next slot is in x's argument slot.
int32_t combat_occupier_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, bool by_sight) {
	int32_t x_slot_storage = x;
	int32_t found = none;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return found;
	const Stack s{&x_slot_storage};
	IdList* units = &rules_state.unit_list;
	for (int32_t slot = s.first(rules_state, map->tile_at(rules_state, x, y)); slot != -1; slot = s.after(rules_state)) {
		Unit* u = find_unit(units, slot);
		if (!u) continue;
		if (occupies(rules_state, u, player, found, [&] {
			    if (u->attack_strength(rules_state) <= 0 && u->defence_strength(rules_state) <= 0) return false;
			    return !by_sight || player == -1 || visible_to(rules_state, u, player);
		    }))
			return found;
	}
	return found;
}

int32_t occupier_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, bool by_sight) {
	int32_t found = none;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return found;
	TileUnits* list = &rules_state.tile_units;
	IdList* units = &rules_state.unit_list;
	int32_t next;
	Tile* t = map->tile_at(rules_state, x, y);
	for (int32_t slot = step(list, t->get_unit(), next); slot != -1;
	     slot = step(list, next, next)) {
		Unit* u = find_unit(units, slot);
		if (!u) continue;
		if (occupies(rules_state, u, player, found, [&] { return !by_sight || player == -1 || visible_to(rules_state, u, player); }))
			return found;
	}
	return found;
}

// Barbarian camps use player 0 here, unlike the usual unowned value of -1.
int32_t holder_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, bool by_sight) {
	Map* map = &rules_state.scenario.map;
	IdList* units = &rules_state.unit_list;
	TileUnits* list = &rules_state.tile_units;
	// Whether the player sees the unit, and its owner as the player sees it.
	const auto seen = [&](Unit* u) { return !by_sight || player == -1 || visible_to(rules_state, u, player); };
	const auto owner = [&](Unit* u) { return u->owner_seen_by(rules_state, player); };
	// The walk of the tile's units, as tile_units_get gives them.
	const auto walk = [&](const auto& visit) {
		Tile* t = tile_at(rules_state, x, y);
		int32_t next;
		for (int32_t slot = step(list, t->get_unit(), next); slot != -1;
		     slot = step(list, next, next))
			if (!visit(slot)) return;
	};
	int32_t result;
	if (map->tile_at(rules_state, x, y)->has_city()) {
		result = map->tile_at(rules_state, x, y)->city_owner(rules_state);
	} else if (map->tile_at(rules_state, x, y)->has_building()) {
		result = map->tile_at(rules_state, x, y)->building_owner(rules_state);
		int32_t found = none;
		if (map->in_bounds(x, y)) walk([&](int32_t slot) {
			Unit* u{static_cast<Unit*>((id_list::object(units, slot)))};
			return !u || !seen(u) || (found = owner(u)) == barbarians;
		});
		if (found != none) result = found;
	} else {
		int32_t found = none;
		if (map->in_bounds(x, y)) walk([&](int32_t slot) {
			Unit* u = find_unit(units, slot);
			return !u || !seen(u) || (found = owner(u)) == barbarians;
		});
		result = found;
	}
	if (result == none) {
		Tile* t = map->tile_at(rules_state, x, y);
		if (t->has_camp(player == -1 ? 0u : static_cast<uint32_t>(player)))
			return barbarians;
	}
	return result;
}

// The walk's next slot is in y's argument slot.
int32_t count_units_at(civ3::GameState& rules_state, int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	int32_t y_slot_storage = y;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return 0;
	const Stack s{&y_slot_storage};
	int32_t slot = s.first(rules_state, map->tile_at(rules_state, x, y));
	if (slot == -1) return 0;
	IdList* units = &rules_state.unit_list;
	uint32_t count = 0;
	do {
		if (Unit* u = find_unit(units, slot)) {
			const auto seen = [&](int32_t p) { return p == -1 || visible_to(rules_state, u, p); };
			count += static_cast<uint32_t>(counted(rules_state, u, filter, a, b, d, seen));
		}
		slot = s.after(rules_state);
	} while (slot != -1);
	return static_cast<int32_t>(count);
}

} // namespace civ3::map

int32_t civ3::Unit::owner_seen_by(civ3::GameState& rules_state, int32_t player) {
	Unit* u = this;
	if (ability_of(rules_state, u, UnitType::hidden_nationality) && player != -1 && player != barbarians && player != u->owner)
		return barbarians;
	return u->owner;
}

int32_t civ3::units::count_at(civ3::GameState& rules_state, Unit* u, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	if (!u) return 0;
	return map::count_units_at(rules_state, u->x, u->y, filter, a, b, d);
}

