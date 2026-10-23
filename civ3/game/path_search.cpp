// The path search (civ3/include/civ3/game/trade_net.h, docs/re/map.md, "The
// path search"): the cost of a unit's step between two neighbouring tiles,
// which the search asks of every tile it explores. The code is the same in
// both releases but for the registers it keeps its variables in.
//
// The original reads the players' fields at addresses of their own (the
// players_ globals), which the tester keeps apart from `players`, and
// inlines tile_at's index of a tile and the ring of a neighbour's index.
// The enemy scan's results stay in the original's frame, where it writes
// them, and its calls below them; what else the original keeps in its frame
// and its argument slots, which its `ret` pops, nothing reads.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(player_find_enemy_near);

namespace {

using civ3::Map;
using civ3::PathStep;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::UnitType;
using civ3::trade_net::PathFlag;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The abilities it tests (UnitType's index), and the AI strategies of the
// workers and the settlers (PRTO ai_strategies).
constexpr int32_t all_terrain_as_roads = 4, sinks_in_sea = 0x0b, sinks_in_ocean = 0x0c, hidden_nationality = 0x11;
constexpr uint32_t terraform = 1u << 12, settle = 1u << 13;
// The techs' flags it asks for (TECH flags): bridges, and trade over the sea
// and over the ocean.
constexpr uint32_t bridges = 4, sea_trade_tech = 0x2000, ocean_trade_tech = 0x4000;
// The treaty bit of a right of passage (Player::treaties).
constexpr uint32_t passage = 2;
// count_units_at's filter of the defenders (a defence above 0) of a class
// that a player (-1 for any) sees: the cost asks for those of the land on
// land and of the sea on water.
constexpr uint32_t defenders = 6;
// The enemy scan's reach: the 8 neighbours, or for a worker the 48 within 3.
constexpr int32_t neighbours = 9, worker_neighbours = 0x31;
// The enemy scan's results: the destination's in the slot below the return
// address, the start's below it, and the calls below them.
constexpr uint32_t to_found_at = 4, from_found_at = 8, depth = from_found_at;
// The moves left are clamped to this.
constexpr int32_t most_moves = 9999;

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(type)];
}

// The player's fields, from the first player's.
uint32_t player_field(uint32_t first, int32_t player) {
	return first + static_cast<uint32_t>(player) * player_size;
}
uint32_t id_bit(const Cpu& c, int32_t player) {
	return 1u << (rc::rd32(c.mem, player_field(civ3::globals::players_id, player)) & 31);
}
bool is_human(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).human_players() & id_bit(c, player)) != 0;
}
bool at_war(const Cpu& c, int32_t player, int32_t other) {
	return rc::rd8(c.mem, player_field(civ3::globals::players_at_war, player) + static_cast<uint32_t>(other)) != 0;
}
bool has_passage(const Cpu& c, int32_t player, int32_t other) {
	const uint32_t at = player_field(civ3::globals::players_treaties, player) + 4 * static_cast<uint32_t>(other);
	return (rc::rd32(c.mem, at) & passage) != 0;
}
int32_t relation_18(const Cpu& c, int32_t player, int32_t other) {
	constexpr uint32_t stride = sizeof(civ3::PlayerLayout::relations[0]);
	const uint32_t at = player_field(civ3::globals::players_relations_18, player) + stride * static_cast<uint32_t>(other);
	return static_cast<int32_t>(rc::rd32(c.mem, at));
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, const Map& map, int32_t x, int32_t y) {
	return civ3::direct<civ3::map::tile>(c, map, tile_index(map, x, y));
}

bool is_water(Cpu& c, const Tile& t) { return static_cast<uint8_t>(t.call_virtual(c, Tile::is_water)) != 0; }
uint8_t territory(Cpu& c, const Tile& t) { return static_cast<uint8_t>(t.call_virtual(c, Tile::get_territory)); }
bool has(Cpu& c, const Tile& t, Tile::Slot slot) { return t.overlay(c, slot, 0); }

// Whether the player has explored (x, y), and whether it sees it now.
bool explored(Cpu& c, const Map& map, int32_t player, int32_t x, int32_t y) {
	return (tile_there(c, map, x, y).explored() & id_bit(c, player)) != 0;
}
bool in_sight(Cpu& c, const Map& map, int32_t player, int32_t x, int32_t y) {
	const Tile t = tile_there(c, map, x, y), at = civ3::direct<civ3::map::tile_at>(c, x, y);
	const uint32_t seen = t.visible()[0] | t.visible()[1] | at.visible()[2] | at.visible_too();
	return (seen & id_bit(c, player)) != 0;
}

bool ability(Cpu& c, const Unit& u, int32_t which) { return civ3::direct<civ3::units::has_ability>(c, u, which); }
bool knows(Cpu& c, int32_t player, uint32_t flags) {
	return civ3::direct<civ3::players::knows_tech_with_flags>(c, civ3::player(c, static_cast<uint32_t>(player)), flags);
}
bool safe_at_sea(Cpu& c, int32_t player) {
	return civ3::direct<civ3::players::count_wonders_with_flag>(c, civ3::player(c, static_cast<uint32_t>(player)),
	                                                            uint32_t{Building::safe_sea_travel}, civ3::City{c, 0}) != 0;
}
// Whether the unit may enter the territory of a player it meets there (the
// unit's virtual is_enemy_of_player).
bool enemy_of(Cpu& c, const Unit& u, int32_t other, bool entering) {
	return static_cast<uint8_t>(u.call_virtual(c, Unit::is_enemy_of_player, {static_cast<uint32_t>(other), static_cast<uint32_t>(entering)})) != 0;
}

// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
// 9999) gives them.
int32_t moves_left(Cpu& c, const Unit& u) {
	const int32_t used = u.moves_used();
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(civ3::direct<civ3::units::max_move_points>(c, u)) -
	                                    static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}
int32_t times(int32_t a, int32_t b) {
	return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

// The ring of neighbor_offset's n-th tile, as the original's helper (Steam
// 0x005f6680, GOG 0x005e6e30) counts it: its loop runs only below 1, so it
// gives every neighbour ring 0.
int32_t ring(int32_t n) {
	int32_t r = 0;
	if (n < 1) {
		uint32_t k = 1;
		do {
			k += 2;
			++r;
		} while (static_cast<int32_t>(k * k) > n);
	}
	return r;
}

// Whether an enemy the unit would fear is near (x, y), and its index among
// the tiles around it in `found`.
bool enemy_near(Cpu& c, const Unit& u, int32_t player, int32_t x, int32_t y, int32_t reach, uint32_t found) {
	const bool at_war_only = !ability(c, u, hidden_nationality) && !(type_of(c, u.type()).ai_strategies() & settle);
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_player_find_enemy_near,
	                                            civ3::player(c, static_cast<uint32_t>(player)).addr,
	                                            {static_cast<uint32_t>(x), static_cast<uint32_t>(y), 1, static_cast<uint32_t>(at_war_only), 0, 1,
	                                             0, static_cast<uint32_t>(reach), found})) != 0;
}

} // namespace

namespace civ3::trade_net {

int32_t movement_cost(rc::Cpu& c, TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u,
                      int32_t player, uint32_t flags, int32_t direction, gaddr<PathStep> steps) {
	const bool rules = !(flags & PathFlag::terrain_only);
	const auto half = static_cast<uint32_t>(net.map_width() / 2);
	const auto from = static_cast<int32_t>(half * static_cast<uint32_t>(y) + static_cast<uint32_t>(x / 2));
	const auto to = static_cast<int32_t>(half * static_cast<uint32_t>(to_y) + static_cast<uint32_t>(to_x / 2));
	const Map map = the_map(c);
	const auto on_map = [&](int32_t px, int32_t py) { return px >= 0 && px < map.width() && py >= 0 && py < map.height(); };
	if (!on_map(to_x, to_y) || !on_map(x, y)) return -1;
	if (direction > 8 || direction < 1) return -1;
	if (direction == 8) direction = 0;
	const int32_t dx = direct<map::distance_x>(c, map, x, to_x), dy = direct<map::distance_y>(c, map, y, to_y);
	if (static_cast<int32_t>(static_cast<uint32_t>(dx) + static_cast<uint32_t>(dy)) / 2 != 1) return -1;
	const Tile here = direct<map::tile>(c, map, from), there = direct<map::tile>(c, map, to);
	const auto rate = static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_road_movement_rate));
	const auto step_of = [&](int32_t i) { return PathStep{c, steps.addr + static_cast<uint32_t>(i) * static_cast<uint32_t>(sizeof(PathStep::Layout))}; };
	// Whether a human player's unit acts as the player sees it: one not
	// automated.
	const auto by_sight = [&] { return is_human(c, u.owner()) && !u.automated(); };
	const auto attack = [&] { return direct<units::attack_strength>(c, u); };

	if (rules) {
		if (u) {
			// Whether it may leave its tile: one held by another player
			// it can only fight its way out of.
			if (!by_sight()) {
				const int32_t h = direct<map::holder_at>(c, x, y, player, true);
				if (h >= 0 && h != player) {
					if (!(flags & PathFlag::may_attack) || !enemy_of(c, u, h, false) || attack() == 0) return -1;
					if (direct<map::count_units_at>(c, x, y, defenders, player, is_water(c, here), -1) > 0) return -1;
				}
			} else if (in_sight(c, map, player, x, y)) {
				const int32_t h = direct<map::holder_at>(c, x, y, player, true);
				if (h >= 0 && h != player) return -1;
			} else if (explored(c, map, player, x, y)) {
				const int32_t city = direct<map::city_owner_at>(c, x, y);
				if (city >= 0 && city != player) return -1;
				const int32_t building = direct<map::building_owner_at>(c, x, y);
				if (building >= 0 && building != player) return -1;
				if (here.overlay(c, Tile::has_camp, static_cast<uint32_t>(player))) return -1;
			}
			// A unit that cannot sink at sea steps onto a tile the player
			// has not explored for a move at most (or the moves it has
			// left at the start, if fewer), or onto a barricade there of a
			// player it has no right of passage from for its moves left
			// this turn, if more.
			if (flags & PathFlag::unknown_capped) {
				const int32_t owner = u.owner();
				const bool safe = (!ability(c, u, sinks_in_sea) || knows(c, owner, sea_trade_tech) || safe_at_sea(c, owner)) &&
				                  (!ability(c, u, sinks_in_ocean) || knows(c, owner, ocean_trade_tech));
				if (safe && !explored(c, map, player, to_x, to_y)) {
					int32_t most = step_of(from).moves_left();
					if (rate < most) most = rate;
					const int32_t held = territory(c, there);
					if (has(c, there, Tile::has_barricade) && territory(c, there) != player && !has_passage(c, player, held)) {
						if (times(moves_left(c, u), rate) > most) return times(moves_left(c, u), rate);
					}
					return most;
				}
			}
		}
		if (flags & PathFlag::roads_only) return direct<tile::has_road_for>(c, there, static_cast<uint8_t>(player)) ? 0 : -1;
		if (is_human(c, player) || (flags & PathFlag::sea_trade)) {
			if (!explored(c, map, player, x, y) || !explored(c, map, player, to_x, to_y)) return -1;
		}
		if (flags & PathFlag::no_war_units) {
			const int32_t o = direct<map::combat_occupier_at>(c, to_x, to_y, player, false);
			if (o >= 0 && at_war(c, player, o)) return -1;
		}
	}

	if (u) {
		// Units that cannot defend themselves keep away from the enemies
		// they fear: those near the destination, unless the step leaves
		// them no nearer to it [what the original means to compare: its
		// rings are all 0, so no such step is allowed].
		if (rules && !(flags & PathFlag::near_enemies) && direct<units::defence_strength>(c, u) == 0 &&
		    (!is_human(c, u.owner()) || u.automated() || u.state() == Unit::explore) &&
		    direct<map::count_units_at>(c, to_x, to_y, defenders, -1, is_water(c, there), -1) == 0) {
			const int32_t reach = (type_of(c, u.type()).ai_strategies() & terraform) ? worker_neighbours : neighbours;
			const uint32_t to_found = c.esp - to_found_at, from_found = c.esp - from_found_at;
			if (enemy_near(c, u, player, to_x, to_y, reach, to_found)) {
				if (!(flags & PathFlag::away_from_enemies)) return -1;
				if (!enemy_near(c, u, player, x, y, reach, from_found)) return -1;
				const int32_t ring_from = ring(static_cast<int32_t>(rc::rd32(c.mem, from_found)));
				if (ring(static_cast<int32_t>(rc::rd32(c.mem, to_found))) <= ring_from) return -1;
			}
		}
		// Whether it may enter the destination: one held by another
		// player only to attack, a human's unit as its owner sees the tile
		// and only a player it is at war with.
		int32_t h = -1;
		const bool sees = by_sight();
		if (sees) {
			if (in_sight(c, map, player, to_x, to_y)) {
				h = direct<map::holder_at>(c, to_x, to_y, player, true);
			} else if (explored(c, map, player, to_x, to_y)) {
				h = direct<map::city_owner_at>(c, to_x, to_y);
				if (h == -1) h = direct<map::building_owner_at>(c, to_x, to_y);
				if (h == -1 && there.overlay(c, Tile::has_camp, static_cast<uint32_t>(player))) h = 0;
			}
		} else {
			h = direct<map::holder_at>(c, to_x, to_y, player, true);
		}
		if (h >= 0 && h != player) {
			if (!(flags & PathFlag::may_attack)) return -1;
			if (sees ? !at_war(c, player, h) : !enemy_of(c, u, h, true)) return -1;
			if (attack() == 0) return -1;
		}
		if (direct<units::can_pass_between>(c, u, x, y, to_x, to_y, false) != 0) return -1;
	}

	const int32_t held_here = territory(c, here), held_there = territory(c, there);
	// Another player's territory that the player has no right of passage
	// into.
	const auto foreign = [&](int32_t o) { return o > 0 && o != player && !has_passage(c, player, o); };
	if (rules) {
		if ((flags & PathFlag::own_ground) && !foreign(held_here) && foreign(held_there)) return -1;
		if ((flags & PathFlag::no_war_ground) && !(held_here > 0 && at_war(c, player, held_here)) && held_there > 0 &&
		    at_war(c, player, held_there))
			return -1;
		if (flags & PathFlag::irrigable) {
			const int32_t bonus = direct<tile::irrigation_bonus>(c, there);
			if (!direct<tile::has_city>(c, there) && bonus == 0) return -1;
		}
		if (flags & PathFlag::sea_trade) {
			// Trade by sea: from water or a city to water or a city, the
			// sea with its tech or a wonder of safe sea travel, the ocean
			// with its tech, and not into the waters of an enemy.
			if (held_there > 0 && at_war(c, player, held_there)) return -1;
			const auto port = [&](const Tile& t) { return is_water(c, t) || direct<tile::has_city>(c, t); };
			if (!port(here) || !port(there)) return -1;
			if (here.terrain_of(c) == Tile::sea || there.terrain_of(c) == Tile::sea) {
				if (!knows(c, player, sea_trade_tech) && !safe_at_sea(c, player)) return -1;
			}
			if (here.terrain_of(c) == Tile::ocean || there.terrain_of(c) == Tile::ocean) {
				if (!knows(c, player, ocean_trade_tech)) return -1;
			}
		}
		if (flags & PathFlag::liked_ground) {
			const auto liked = [&](int32_t o) { return o > 0 && o != player && relation_18(c, player, o) > 0; };
			if (!liked(held_here) && liked(held_there)) return -1;
		}
	}

	// The cost: none along a railroad, a third of a move along a road (but
	// over a river without bridges, or into territory it has no right of
	// passage into), else the terrain's, a whole move for an air unit, for
	// a sea unit going ashore and onto a terrain the unit ignores, a third
	// for one that takes all terrain as roads.
	const auto along = [&](Tile::Slot road) {
		if (!has(c, here, road) || !has(c, there, road)) return false;
		if ((1u << direction) & here.call_virtual(c, Tile::get_rivers) & 0xFF) {
			if (!knows(c, player, bridges)) return false;
		}
		return !foreign(held_here) && !foreign(held_there);
	};
	const auto terrain_cost = [&] { return times(direct<tile::movement_cost>(c, there), rate); };
	const auto unit_cost = [&](bool by_sea) {
		if (!u) return terrain_cost();
		if (ability(c, u, all_terrain_as_roads)) return 1;
		const int32_t cls = type_of(c, u.type()).unit_class();
		if (by_sea && cls == UnitType::sea && !is_water(c, tile_there(c, map, to_x, to_y))) return rate;
		if (type_of(c, u.type()).unit_class() == UnitType::air) return rate;
		if (direct<units::ignores_movement_cost>(c, u, there.terrain_of(c))) return rate;
		return terrain_cost();
	};
	int32_t cost;
	if (is_water(c, tile_there(c, map, to_x, to_y)) || is_water(c, tile_there(c, map, x, y))) cost = unit_cost(true);
	else if (along(Tile::has_railroad)) cost = 0;
	else if (along(Tile::has_road)) cost = 1;
	else cost = unit_cost(false);
	// Into a barricade of a player it has no right of passage from, all its
	// moves left.
	if (held_there != player && !has_passage(c, player, held_there) && u && has(c, there, Tile::has_barricade))
		cost = times(moves_left(c, u), rate);

	if (!rules || !u || !steps.addr) return cost;
	// Onto a sea or ocean it may sink in, only with more moves left than
	// the step costs; and never more than the moves left.
	const int32_t left = step_of(from).moves_left();
	const int32_t owner = u.owner();
	if (there.terrain_of(c) == Tile::sea && ability(c, u, sinks_in_sea) && !knows(c, owner, sea_trade_tech) &&
	    !safe_at_sea(c, owner) && left <= cost)
		return -1;
	if (there.terrain_of(c) == Tile::ocean && ability(c, u, sinks_in_ocean) && !knows(c, owner, ocean_trade_tech) && left <= cost)
		return -1;
	return cost < left ? cost : left;
}

} // namespace civ3::trade_net

CIV3_ADAPTER(trade_net_movement_cost, civ3::trade_net::movement_cost);
