// Who holds a tile (civ3/include/civ3/game/map.h): the owners of the city,
// the building and the units at (x, y), and the count of the units there that
// pass a filter.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"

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

UnitType type_of(int32_t type) {
	return civ3::the_scenario().unit_types()[static_cast<uint32_t>(type)];
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

Tile tile_there(const Map& map, int32_t x, int32_t y) {
	return civ3::map::tile(map, tile_index(map, x, y));
}

bool on_map(const Map& map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

// The original's tile_units_get inlined with `next` in a register.
int32_t step(const TileUnits& list, int32_t slot, int32_t& next) {
	if (list.slots().get() && slot >= 0 && slot <= list.last()) {
		const civ3::TileUnitSlot s = list.slots()[static_cast<uint32_t>(slot)];
		next = s.next();
		return s.unit();
	}
	next = -1;
	return list.no_unit();
}

bool ability_of(const Unit& u, uint32_t ability) {
	return civ3::units::has_ability(u, static_cast<int32_t>(ability));
}
bool visible_to(const Unit& u, int32_t player) { return civ3::units::is_visible_to(u, player, 1u); }

// Whether the search of the occupiers stops at a unit that `counts` lets
// through: at the first owner but the barbarians, who are what it finds, as
// is a unit of hidden nationality not the player's, only where no one
// else's unit is. `found` starts as -1.
template <class Counts>
bool occupies(const Unit& u, int32_t player, int32_t& found, Counts&& counts) {
	if (!counts()) return false;
	if (ability_of(u, UnitType::hidden_nationality) && player != -1 && player != barbarians && player != u.owner()) {
		found = barbarians;
		return false;
	}
	found = u.owner();
	return found != barbarians;
}

// What the count's filters ask of a unit, by `filter`: a change of the count.
// `seen(p)` is whether player p (-1 for any) sees it; the original asks it
// first, of a, b or d by the filter.
template <class Seen>
int32_t counted(const Unit& u, uint32_t filter, int32_t a, int32_t b, int32_t d, Seen&& seen) {
	const UnitType t = type_of(u.type());
	const auto of_class = [&] { return b == -1 || t.unit_class() == b; };
	const auto strategy = [&] { return (t.ai_strategies() & 1u << (static_cast<uint32_t>(a) & 31)) != 0; };
	// A container of `id`, -1 for any (or none).
	const auto in = [&](int32_t id) { return id == -1 || u.container() == id; };
	const auto action = [&] {
		const uint32_t word = t.actions()[static_cast<uint32_t>(a) >> 28];
		return (word & static_cast<uint32_t>(a) & UnitType::action_bits) != 0;
	};
	const auto attack = [&] { return civ3::units::attack_strength(u) > 0; };
	const auto defence = [&] { return civ3::units::defence_strength(u) > 0; };
	const auto ability = [&](uint32_t which) { return ability_of(u, which); };
	switch (filter) {
	case 0x00: return seen(a);
	case 0x01: return seen(b) && u.type() == a;
	case 0x02: return seen(b) && strategy();
	case 0x03:
		return seen(b) && strategy() && civ3::units::escortee(u) == -1 && u.container() == -1;
	case 0x04: return of_class() && seen(a) && (attack() || defence());
	case 0x05: return of_class() && seen(a) && attack();
	case 0x06: return of_class() && seen(a) && defence();
	case 0x07: return of_class() && seen(a) && t.bombard_strength() > 0;
	case 0x08: return seen(b) && ability(static_cast<uint32_t>(a));
	case 0x09: {
		// What a unit outside a container carries, an army one more with
		// the wonder; a unit in one takes one off.
		if (!seen(a)) return 0;
		if (u.container() != -1) return -1;
		const auto more = [&] {
			const civ3::Player p = civ3::player(static_cast<uint32_t>(u.owner().get()));
			return civ3::players::count_wonders_with_small_flag(p, carries_one_more, civ3::City{0}) > 0;
		};
		const int32_t capacity = t.capacity();
		if (ability(UnitType::army) && more()) return static_cast<int32_t>(static_cast<uint32_t>(capacity) + 1);
		return capacity;
	}
	case 0x0a: return seen(d) && in(b) && u.type() == a;
	case 0x0b: return seen(d) && in(b) && strategy();
	case 0x0c: return seen(d) && in(b) && ability(static_cast<uint32_t>(a));
	case 0x0d:
		return seen(b) && in(a) && ability(UnitType::amphibious) && attack() &&
		       (!(u.status() & 4) || ability(UnitType::blitz));
	case 0x0e: return seen(b) && u.state() == a;
	case 0x0f:
	case 0x10: return seen(b) && action();
	case 0x11: return seen(a) && u.unknown_22c() != 0;
	case 0x12: return seen(a) && ability(UnitType::king);
	case 0x13: return seen(a) && ability(UnitType::flag_unit);
	case 0x14: return seen(b) && in(a) && ability(UnitType::flag_unit);
	case 0x15: return seen(a) && u.captive_race() != -1;
	case 0x16: return seen(b) && in(a) && u.captive_race() != -1;
	default: return 0;
	}
}

} // namespace

namespace civ3::map {

// Both tail-jump to the tile's method.
int32_t city_owner_at(int32_t x, int32_t y) {
	const Map map = the_map();
	return tile_there(map, x, y).city_owner();
}

int32_t building_owner_at(int32_t x, int32_t y) {
	const Map map = the_map();
	return tile_there(map, x, y).building_owner();
}

// The walk's next slot is in x's argument slot.
int32_t combat_occupier_at(int32_t x, int32_t y, int32_t player, bool by_sight) {
	int32_t x_slot_storage = x;
	int32_t found = none;
	const Map map = the_map();
	if (!on_map(map, x, y)) return found;
	const Stack s{civ3::local_view<int32_t>(x_slot_storage).ptr()};
	const IdList units = the_unit_list();
	for (int32_t slot = s.first(tile_there(map, x, y)); slot != -1; slot = s.after()) {
		const Unit u = find_unit(units, slot);
		if (!u) continue;
		if (occupies(u, player, found, [&] {
			    if (units::attack_strength(u) <= 0 && units::defence_strength(u) <= 0) return false;
			    return !by_sight || player == -1 || visible_to(u, player);
		    }))
			return found;
	}
	return found;
}

int32_t occupier_at(int32_t x, int32_t y, int32_t player, bool by_sight) {
	int32_t found = none;
	const Map map = the_map();
	if (!on_map(map, x, y)) return found;
	const TileUnits list = the_tile_units();
	const IdList units = the_unit_list();
	int32_t next;
	const Tile t = tile_there(map, x, y);
	for (int32_t slot = step(list, t.get_unit(), next); slot != -1;
	     slot = step(list, next, next)) {
		const Unit u = find_unit(units, slot);
		if (!u) continue;
		if (occupies(u, player, found, [&] { return !by_sight || player == -1 || visible_to(u, player); }))
			return found;
	}
	return found;
}

// The original does not ask again whether (x, y) is on the map where it
// looks up the city and the building. The camp's player is the game's -1
// made 0: the original leaves bits above the low byte, which get_overlays
// drops. What the original keeps in its argument slots no caller reads
// (overrides.toml).
int32_t holder_at(int32_t x, int32_t y, int32_t player, bool by_sight) {
	const Map map = the_map();
	const IdList units = the_unit_list();
	const TileUnits list = the_tile_units();
	// Whether the player sees the unit, and its owner as the player sees it.
	const auto seen = [&](const Unit& u) { return !by_sight || player == -1 || visible_to(u, player); };
	const auto owner = [&](const Unit& u) { return units::owner_seen_by(u, player); };
	// The walk of the tile's units, as tile_units_get gives them.
	const auto walk = [&](const auto& visit) {
		const Tile t = tile_at(x, y);
		int32_t next;
		for (int32_t slot = step(list, t.get_unit(), next); slot != -1;
		     slot = step(list, next, next))
			if (!visit(slot)) return;
	};
	int32_t result;
	if (civ3::tile::has_city(tile_there(map, x, y))) {
		result = tile_there(map, x, y).city_owner();
	} else if (tile_there(map, x, y).has_building()) {
		result = tile_there(map, x, y).building_owner();
		int32_t found = none;
		if (in_bounds(map, x, y)) walk([&](int32_t slot) {
			const Unit u{(id_list::object(units, slot)).as<Unit>()};
			return !u || !seen(u) || (found = owner(u)) == barbarians;
		});
		if (found != none) result = found;
	} else {
		int32_t found = none;
		if (in_bounds(map, x, y)) walk([&](int32_t slot) {
			const Unit u = find_unit(units, slot);
			return !u || !seen(u) || (found = owner(u)) == barbarians;
		});
		result = found;
	}
	if (result == none) {
		const Tile t = tile_there(map, x, y);
		if (t.has_camp(player == -1 ? 0u : static_cast<uint32_t>(player)))
			return barbarians;
	}
	return result;
}

// The walk's next slot is in y's argument slot.
int32_t count_units_at(int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	int32_t y_slot_storage = y;
	const Map map = the_map();
	if (!in_bounds(map, x, y)) return 0;
	const Stack s{civ3::local_view<int32_t>(y_slot_storage).ptr()};
	int32_t slot = s.first(tile_there(map, x, y));
	if (slot == -1) return 0;
	const IdList units = the_unit_list();
	uint32_t count = 0;
	do {
		if (const Unit u = find_unit(units, slot)) {
			const auto seen = [&](int32_t p) { return p == -1 || visible_to(u, p); };
			count += static_cast<uint32_t>(counted(u, filter, a, b, d, seen));
		}
		slot = s.after();
	} while (slot != -1);
	return static_cast<int32_t>(count);
}

} // namespace civ3::map

namespace civ3::units {

int32_t owner_seen_by(Unit u, int32_t player) {
	if (ability_of(u, UnitType::hidden_nationality) && player != -1 && player != barbarians && player != u.owner())
		return barbarians;
	return u.owner();
}

int32_t count_at(Unit u, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	if (!u) return 0;
	return map::count_units_at(u.x(), u.y(), filter, a, b, d);
}

} // namespace civ3::units

