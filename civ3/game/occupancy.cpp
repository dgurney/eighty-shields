// Who holds a tile (civ3/include/civ3/game/map.h, docs/re/map.md, "Who holds
// a tile"): the owners of the city, the building and the units at (x, y), and
// the count of the units there that pass a filter. The code is the same in
// both releases but for the registers and frames below.
//
// The units' queries they call save callee-saved registers where the game's
// date reads them (units::Holding), so the calls are at the original's
// depths, with the registers the original holds there.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::TileUnits;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::holding;
using civ3::units::Stack;
using rc::Cpu;

constexpr int32_t none = -1, barbarians = 0;
// The abilities the queries test (UnitType's index): hidden nationality,
// which shows a unit as the barbarians', and those of the filters.
constexpr uint32_t blitz = 2, amphibious = 6, ability_0d = 0x0d, hidden_nationality = 0x11, ability_1d = 0x1d;
// The building the filters' wonders count: the small wonder flag 4.
constexpr uint32_t carries_one_more = 4;

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(type)];
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

Tile tile_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}

bool on_map(const Map& map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

// The original's tile_units_get inlined with `next` in a register.
int32_t step(const TileUnits& list, int32_t slot, int32_t& next) {
	if (list.slots().get() && slot >= 0 && slot <= list.last()) {
		const auto s = list.slots()[static_cast<uint32_t>(slot)];
		next = s.next();
		return s.unit();
	}
	next = -1;
	return list.no_unit();
}

void put(Cpu& c, uint32_t at, int32_t v) { rc::wr32(c.mem, at, static_cast<uint32_t>(v)); }

bool ability_of(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
}
bool visible_to(Cpu& c, uint32_t depth, const Unit& u, int32_t player) {
	return civ3::direct_at<civ3::units::is_visible_to>(c, depth, u, player, 1u);
}

// Whether the search of the occupiers stops at a unit that `counts` lets
// through: at the first owner but the barbarians, who are what it finds, as
// is a unit of hidden nationality not the player's, only where no one
// else's unit is. `found` starts as -1.
template <class Counts>
bool occupies(Cpu& c, uint32_t depth, const Unit& u, int32_t player, int32_t& found, Counts&& counts) {
	if (!counts()) return false;
	if (ability_of(c, depth, u, hidden_nationality) && player != -1 && player != barbarians && player != u.owner()) {
		found = barbarians;
		return false;
	}
	found = u.owner();
	return found != barbarians;
}

// What the count's filters ask of a unit, by `filter`: a change of the count.
// `seen(p)` is whether player p (-1 for any) sees it; the original asks it
// first, of a, b or d by the filter.
template <class Seen> int32_t counted(Cpu& c, uint32_t depth, const Unit& u, uint32_t filter, int32_t a, int32_t b,
                                      int32_t d, Seen&& seen) {
	const UnitType t = type_of(c, u.type());
	const auto of_class = [&] { return b == -1 || t.unit_class() == b; };
	const auto strategy = [&] { return (t.ai_strategies() & 1u << (static_cast<uint32_t>(a) & 31)) != 0; };
	// A container of `id`, -1 for any (or none).
	const auto in = [&](int32_t id) { return id == -1 || u.container() == id; };
	const auto action = [&] {
		const uint32_t word = t.actions()[static_cast<uint32_t>(a) >> 28];
		return (word & static_cast<uint32_t>(a) & UnitType::action_bits) != 0;
	};
	const auto attack = [&] { return civ3::direct_at<civ3::units::attack_strength>(c, depth, u) > 0; };
	const auto defence = [&] { return civ3::direct_at<civ3::units::defence_strength>(c, depth, u) > 0; };
	const auto ability = [&](uint32_t which) { return ability_of(c, depth, u, which); };
	switch (filter) {
	case 0x00: return seen(a);
	case 0x01: return seen(b) && u.type() == a;
	case 0x02: return seen(b) && strategy();
	case 0x03:
		return seen(b) && strategy() && civ3::direct_at<civ3::units::escortee>(c, depth, u) == -1 && u.container() == -1;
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
			const civ3::Player p = civ3::player(c, static_cast<uint32_t>(u.owner().get()));
			return civ3::direct_at<civ3::players::count_wonders_with_small_flag>(c, depth, p, carries_one_more,
			                                                                     civ3::City{c, 0}) > 0;
		};
		const int32_t capacity = t.capacity();
		if (ability(UnitType::army) && more()) return static_cast<int32_t>(static_cast<uint32_t>(capacity) + 1);
		return capacity;
	}
	case 0x0a: return seen(d) && in(b) && u.type() == a;
	case 0x0b: return seen(d) && in(b) && strategy();
	case 0x0c: return seen(d) && in(b) && ability(static_cast<uint32_t>(a));
	case 0x0d:
		return seen(b) && in(a) && ability(amphibious) && attack() &&
		       (!(u.status() & 4) || ability(blitz));
	case 0x0e: return seen(b) && u.state() == a;
	case 0x0f:
	case 0x10: return seen(b) && action();
	case 0x11: return seen(a) && u.unknown_22c() != 0;
	case 0x12: return seen(a) && ability(ability_1d);
	case 0x13: return seen(a) && ability(ability_0d);
	case 0x14: return seen(b) && in(a) && ability(ability_0d);
	case 0x15: return seen(a) && u.captive_race() != -1;
	case 0x16: return seen(b) && in(a) && u.captive_race() != -1;
	default: return 0;
	}
}

} // namespace

namespace civ3::map {

// Both tail-jump to the tile's method.
int32_t city_owner_at(rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	return static_cast<int32_t>(tile_there(c, 0, map, x, y).call_virtual(c, Tile::city_owner));
}

int32_t building_owner_at(rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	return static_cast<int32_t>(tile_there(c, 0, map, x, y).call_virtual(c, Tile::building_owner));
}

// The walk's next slot is in x's argument slot. The calls hold in edi what
// the original has found so far, which has_ability saves; Steam's ebx is the
// caller's but for its low byte, which none of them keeps.
int32_t combat_occupier_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight) {
	constexpr uint32_t depth = off(16, 12);
	int32_t found = none;
	const Map map = the_map(c);
	if (!on_map(map, x, y)) return found;
	const Stack s{c, c.esp + 4};
	const IdList units = the_unit_list(c);
	for (int32_t slot = s.first(tile_there(c, depth, map, x, y), depth); slot != -1; slot = s.after()) {
		const Unit u = find_unit(units, slot);
		if (!u) continue;
		if (holding(c, {.edi = static_cast<uint32_t>(found)}, [&] {
			    return occupies(c, depth, u, player, found, [&] {
				    if (direct_at<units::attack_strength>(c, depth, u) <= 0 &&
				        direct_at<units::defence_strength>(c, depth, u) <= 0)
					    return false;
				    return !by_sight || player == -1 || visible_to(c, depth, u, player);
			    });
		    }))
			return found;
	}
	return found;
}

// The walk's next slot is in edi, and the player in ebx: has_ability saves
// both.
int32_t occupier_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight) {
	constexpr uint32_t depth = 16;
	int32_t found = none;
	const Map map = the_map(c);
	if (!on_map(map, x, y)) return found;
	const TileUnits list = the_tile_units(c);
	const IdList units = the_unit_list(c);
	int32_t next;
	const Tile t = tile_there(c, depth, map, x, y);
	for (int32_t slot = step(list, static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_unit)), next);
	     slot != -1; slot = step(list, next, next)) {
		const Unit u = find_unit(units, slot);
		if (!u) continue;
		if (holding(c, {.ebx = static_cast<uint32_t>(player), .edi = static_cast<uint32_t>(next)}, [&] {
			    return occupies(c, depth, u, player, found,
			                    [&] { return !by_sight || player == -1 || visible_to(c, depth, u, player); });
		    }))
			return found;
	}
	return found;
}

// The calls hold y in edi, and Steam's the player in ebx, which has_ability
// saves. The original keeps what it finds in argument slots: Steam's in y's
// and the walks' next slot in x's; GOG halves x's low word in its slot, and
// keeps the building's owner in a local, the walk's next slot in y's on a
// building's tile and in x's elsewhere, and there what it finds in y's.
// Neither asks again whether (x, y) is on the map where it looks up the
// city and the building. The camp's player is the game's -1 made 0 in its
// low byte, but for the bits above it, Steam's what map_tile leaves of the
// map in ecx and GOG's the caller's ebx.
int32_t holder_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight) {
	constexpr uint32_t depth = off(20, 16);
	const uint32_t x_slot = c.esp + 4, y_slot = c.esp + 8;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	// Whether the player sees the unit, and its owner as the player sees it.
	const auto held = [&](auto f) {
		return holding(c, {.ebx = release_is_gog ? std::optional<uint32_t>{} : static_cast<uint32_t>(player),
		                   .edi = static_cast<uint32_t>(y)},
		               f);
	};
	const auto seen = [&](const Unit& u) {
		return !by_sight || player == -1 || held([&] { return visible_to(c, depth, u, player); });
	};
	const auto owner = [&](const Unit& u) {
		return held([&] { return direct_at<units::owner_seen_by>(c, depth, u, player); });
	};
	if constexpr (release_is_gog)
		rc::wr16(c.mem, x_slot, static_cast<uint16_t>((static_cast<uint32_t>(x) & 0xFFFF) >> 1));
	int32_t result;
	if (direct_at<civ3::tile::has_city>(c, depth, tile_there(c, depth, map, x, y))) {
		result = static_cast<int32_t>(virtual_at(c, depth, tile_there(c, depth, map, x, y).addr, Tile::city_owner));
		if constexpr (!release_is_gog) put(c, y_slot, result);
	} else if (static_cast<uint8_t>(virtual_at(c, depth, tile_there(c, depth, map, x, y).addr, Tile::has_building))) {
		result = static_cast<int32_t>(virtual_at(c, depth, tile_there(c, depth, map, x, y).addr, Tile::building_owner));
		if constexpr (!release_is_gog) put(c, y_slot, result);
		int32_t found = none;
		if (direct_at<in_bounds>(c, depth, map, x, y)) {
			const Stack s{c, release_is_gog ? y_slot : x_slot};
			for (int32_t slot = s.first(direct_at<tile_at>(c, depth, x, y), depth); slot != -1; slot = s.after()) {
				const Unit u(c, direct_at<id_list::object>(c, depth, units, slot));
				if (!u || !seen(u)) continue;
				if ((found = owner(u)) != barbarians) break;
			}
		}
		if (found != none) {
			result = found;
			if constexpr (!release_is_gog) put(c, y_slot, result);
		}
	} else {
		int32_t found = none;
		if constexpr (release_is_gog) put(c, y_slot, found);
		if (direct_at<in_bounds>(c, depth, map, x, y)) {
			// The walk's next unit through tile_units_get, not inlined.
			const Stack s{c, x_slot};
			const auto after = [&] {
				return direct_at<tile_units::get>(c, depth, the_tile_units(c),
				                                  static_cast<int32_t>(rc::rd32(c.mem, x_slot)), gaddr<int32_t>(x_slot));
			};
			for (int32_t slot = s.first(direct_at<tile_at>(c, depth, x, y), depth); slot != -1; slot = after()) {
				const Unit u = find_unit(units, slot);
				if (!u || !seen(u)) continue;
				found = owner(u);
				if constexpr (release_is_gog) put(c, y_slot, found);
				if (found != barbarians) break;
			}
		}
		if constexpr (!release_is_gog) put(c, y_slot, found);
		result = found;
	}
	if (result == none) {
		constexpr uint32_t camp_depth = 20;
		const Tile t = tile_there(c, camp_depth, map, x, y);
		const auto p = static_cast<uint32_t>(player);
		const uint32_t arg = release_is_gog ? ((c.ebx & 0xFFFFFF00u) | static_cast<uint8_t>((player == -1) - 1)) & p
		                                    : (((map.addr & 0xFFFFFF00u) | (player == -1)) - 1) & p;
		if (static_cast<uint8_t>(virtual_at(c, camp_depth, t.addr, Tile::has_camp, {arg}))) return barbarians;
	}
	return result;
}

// The walk's next slot is in y's argument slot. The calls hold a in edi and
// b in ebx, which has_ability saves.
int32_t count_units_at(rc::Cpu& c, int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	constexpr uint32_t walk_depth = 12, depth = 16;
	const Map map = the_map(c);
	if (!direct_at<in_bounds>(c, walk_depth, map, x, y)) return 0;
	const Stack s{c, c.esp + 8};
	int32_t slot = s.first(tile_there(c, walk_depth, map, x, y), walk_depth);
	if (slot == -1) return 0;
	const IdList units = the_unit_list(c);
	uint32_t count = 0;
	do {
		if (const Unit u = find_unit(units, slot)) {
			const auto seen = [&](int32_t p) { return p == -1 || visible_to(c, depth, u, p); };
			const int32_t by = holding(c, {.ebx = static_cast<uint32_t>(b), .edi = static_cast<uint32_t>(a)},
			                           [&] { return counted(c, depth, u, filter, a, b, d, seen); });
			count += static_cast<uint32_t>(by);
		}
		slot = s.after();
	} while (slot != -1);
	return static_cast<int32_t>(count);
}

} // namespace civ3::map

namespace civ3::units {

// It saves esi, below which it asks the ability.
int32_t owner_seen_by(rc::Cpu& c, Unit u, int32_t player) {
	if (ability_of(c, 4, u, hidden_nationality) && player != -1 && player != barbarians && player != u.owner())
		return barbarians;
	return u.owner();
}

} // namespace civ3::units

CIV3_ADAPTER(city_owner_at, civ3::map::city_owner_at);
CIV3_ADAPTER(building_owner_at, civ3::map::building_owner_at);
CIV3_ADAPTER(combat_occupier_at, civ3::map::combat_occupier_at);
CIV3_ADAPTER(occupier_at, civ3::map::occupier_at);
CIV3_ADAPTER(holder_at, civ3::map::holder_at);
CIV3_ADAPTER(count_units_at, civ3::map::count_units_at);
CIV3_ADAPTER(unit_owner_seen_by, civ3::units::owner_seen_by);
