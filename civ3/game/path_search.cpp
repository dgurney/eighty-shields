// The path search (civ3/include/civ3/game/trade_net.h): the search of a
// unit's path, and the cost of a step between two neighbouring tiles, which
// it asks of every tile it explores.
//
// The original reads the players' fields at addresses of their own (the
// players_ globals), which the tester keeps apart from `players`, and
// inlines tile_at's index of a tile and the ring of a neighbour's index.
// The enemy scan's results and neighbor_offset's offsets stay in the
// original's frames, where they are written, and the calls below them; what
// else the originals keep in their frames and argument slots, which their
// `ret`s pop, nothing reads.

#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <cstring>

namespace {

using civ3::City;
using civ3::Map;
using civ3::PathStep;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::UnitType;
using civ3::trade_net::PathFlag;
// The AI strategies of the workers and the settlers (PRTO ai_strategies).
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
// The moves left are clamped to this.
constexpr int32_t most_moves = 9999;
// The search's neighbor_offset's offsets, in its frame, and the calls below
// them; the order it explores the neighbours in, diagonal steps first; each
// direction's opposite (neighbor_offset's numbering, 0 for none); and how
// many steps of the unit's path it walks back at most.
CIV3_LITERAL(path_explore_order, int32_t[9], {0, 1, 3, 5, 7, 2, 4, 6, 8});
constexpr int32_t opposite[9] = {0, 5, 6, 7, 8, 1, 2, 3, 4};
constexpr int32_t most_steps = 0x100;
// The unit types' AI strategy of offence (PRTO ai_strategies bit 0), whose
// units the search keeps apart, and count_units_at's filter of a unit type.
constexpr uint32_t offence = 1;
constexpr uint32_t of_type = 1;

UnitType type_of(int32_t type) {
	return civ3::the_scenario().unit_types()[static_cast<uint32_t>(type)];
}

uint32_t id_bit(int32_t player) {
	return 1u << (civ3::the_players()[static_cast<uint32_t>(player)].id().get() & 31);
}
bool is_human(int32_t player) {
	return (civ3::the_game().human_players() & id_bit(player)) != 0;
}
bool at_war(int32_t player, int32_t other) {
	return civ3::the_players()[static_cast<uint32_t>(player)].is_at_war_with(static_cast<uint32_t>(other));
}
bool has_passage(int32_t player, int32_t other) {
	return (civ3::the_players()[static_cast<uint32_t>(player)].treaties()[static_cast<uint32_t>(other)] & passage) != 0;
}
int32_t relation_18(int32_t player, int32_t other) {
	return civ3::the_players()[static_cast<uint32_t>(player)].relations()[static_cast<uint32_t>(other)][18];
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(const Map& map, int32_t x, int32_t y) {
	return civ3::map::tile(map, tile_index(map, x, y));
}

bool is_water(const Tile& t) { return static_cast<uint8_t>(t.is_water()) != 0; }
uint8_t territory(const Tile& t) { return static_cast<uint8_t>(t.get_territory()); }

// Whether the player has explored (x, y), and whether it sees it now.
bool explored(const Map& map, int32_t player, int32_t x, int32_t y) {
	return (tile_there(map, x, y).explored() & id_bit(player)) != 0;
}
bool in_sight(const Map& map, int32_t player, int32_t x, int32_t y) {
	const Tile t = tile_there(map, x, y), at = civ3::map::tile_at(x, y);
	const uint32_t seen = t.visible()[0] | t.visible()[1] | at.visible()[2] | at.visible_by_recon();
	return (seen & id_bit(player)) != 0;
}

bool ability(const Unit& u, int32_t which) { return civ3::units::has_ability(u, which); }
bool knows(int32_t player, uint32_t flags) {
	return civ3::players::knows_tech_with_flags(civ3::player(static_cast<uint32_t>(player)), flags);
}
bool safe_at_sea(int32_t player) {
	return civ3::players::count_wonders_with_flag(civ3::player(static_cast<uint32_t>(player)), uint32_t{Building::safe_sea_travel}, civ3::City{0}) != 0;
}
// Whether the unit may enter the territory of a player it meets there (the
// unit's virtual is_enemy_of_player).
bool enemy_of(const Unit& u, int32_t other, bool entering) {
	return static_cast<uint8_t>(u.is_enemy_of_player(static_cast<uint32_t>(other), static_cast<uint32_t>(entering))) != 0;
}

// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
// 9999) gives them.
int32_t inlined_moves_left(const Unit& u) {
	const int32_t used = u.moves_used();
	const auto v = static_cast<int32_t>(
		static_cast<uint32_t>(civ3::units::max_move_points(u)) - static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}
Player player_of(int32_t player) { return civ3::player(static_cast<uint32_t>(player)); }
int32_t plus(int32_t a, uint32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + b); }
// A coordinate wrapped once around a map that wraps that way, as the search
// inlines it.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return v + size;
	if (v >= size) return v - size;
	return v;
}
// How far apart two coordinates are, the short way round where the map
// wraps that way.
int32_t span(int32_t a, int32_t b, int32_t size, bool wraps) {
	const auto d = static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b));
	const auto far = static_cast<int32_t>(d < 0 ? 0u - static_cast<uint32_t>(d) : static_cast<uint32_t>(d));
	return wraps && far > size / 2 ? size - far : far;
}
int32_t times(int32_t a, int32_t b) {
	return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

// The ring of neighbor_offset's n-th tile, as the original's helper
// (0x005e6e30) counts it: its loop runs only below 1, so it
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
bool enemy_near(const Unit& u, int32_t player, int32_t x, int32_t y, int32_t reach, civ3::gaddr<int32_t> found) {
	// From below the found slots, which movement_cost reads after both
	// searches.
	const bool at_war_only = !civ3::units::has_ability(u, UnitType::hidden_nationality) &&
	                         !(type_of(u.type()).ai_strategies() & settle);
	return static_cast<uint8_t>(civ3::players::find_enemy_near(civ3::player(static_cast<uint32_t>(player)), static_cast<uint32_t>(x), static_cast<uint32_t>(y), true, at_war_only, false, true, false, reach, found)) != 0;
}

} // namespace

namespace civ3::trade_net {

int32_t movement_cost(TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u, int32_t player, uint32_t flags, int32_t direction, gaddr<PathStep> steps) {
	const bool rules = !(flags & PathFlag::terrain_only);
	const auto half = static_cast<uint32_t>(net.map_width() / 2);
	const auto from = static_cast<int32_t>(half * static_cast<uint32_t>(y) + static_cast<uint32_t>(x / 2));
	const auto to = static_cast<int32_t>(half * static_cast<uint32_t>(to_y) + static_cast<uint32_t>(to_x / 2));
	const Map map = the_map();
	const auto on_map = [&](int32_t px, int32_t py) { return px >= 0 && px < map.width() && py >= 0 && py < map.height(); };
	if (!on_map(to_x, to_y) || !on_map(x, y)) return -1;
	if (direction > 8 || direction < 1) return -1;
	if (direction == 8) direction = 0;
	const int32_t dx = map::distance_x(map, x, to_x), dy = map::distance_y(map, y, to_y);
	if (static_cast<int32_t>(static_cast<uint32_t>(dx) + static_cast<uint32_t>(dy)) / 2 != 1) return -1;
	const Tile here = map::tile(map, from), there = map::tile(map, to);
	const auto rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().road_movement_rate().get()));
	const auto step_of = [&](int32_t i) { return PathStep{steps.plus(static_cast<uint32_t>(i))}; };
	// Whether a human player's unit acts as the player sees it: one not
	// automated.
	const auto by_sight = [&] { return is_human(u.owner()) && !u.automated(); };
	const auto attack = [&] { return units::attack_strength(u); };

	if (rules) {
		if (u) {
			// Whether it may leave its tile: one held by another player
			// it can only fight its way out of.
			if (!by_sight()) {
				const int32_t h = map::holder_at(x, y, player, true);
				if (h >= 0 && h != player) {
					if (!(flags & PathFlag::may_attack) || !enemy_of(u, h, false) || attack() == 0) return -1;
					if (map::count_units_at(x, y, defenders, player, is_water(here), -1) > 0) return -1;
				}
			} else if (in_sight(map, player, x, y)) {
				const int32_t h = map::holder_at(x, y, player, true);
				if (h >= 0 && h != player) return -1;
			} else if (explored(map, player, x, y)) {
				const int32_t city = map::city_owner_at(x, y);
				if (city >= 0 && city != player) return -1;
				const int32_t building = map::building_owner_at(x, y);
				if (building >= 0 && building != player) return -1;
				if (here.has_camp(static_cast<uint32_t>(player))) return -1;
			}
			// A unit that cannot sink at sea steps onto a tile the player
			// has not explored for a move at most (or the moves it has
			// left at the start, if fewer), or onto a barricade there of a
			// player it has no right of passage from for its moves left
			// this turn, if more.
			if (flags & PathFlag::unknown_capped) {
				const int32_t owner = u.owner();
				const bool safe = (!ability(u, UnitType::sinks_at_sea) || knows(owner, sea_trade_tech) || safe_at_sea(owner)) &&
				                  (!ability(u, UnitType::sinks_in_ocean) || knows(owner, ocean_trade_tech));
				if (safe && !explored(map, player, to_x, to_y)) {
					int32_t most = step_of(from).moves_left();
					if (rate < most) most = rate;
					const int32_t held = territory(there);
					if (there.has_barricade(0) && territory(there) != player && !has_passage(player, held)) {
						if (times(inlined_moves_left(u), rate) > most) return times(inlined_moves_left(u), rate);
					}
					return most;
				}
			}
		}
		if (flags & PathFlag::roads_only) return tile::has_road_for(there, static_cast<uint8_t>(player)) ? 0 : -1;
		if (is_human(player) || (flags & PathFlag::sea_trade)) {
			if (!explored(map, player, x, y) || !explored(map, player, to_x, to_y)) return -1;
		}
		if (flags & PathFlag::no_war_units) {
			const int32_t o = map::combat_occupier_at(to_x, to_y, player, false);
			if (o >= 0 && at_war(player, o)) return -1;
		}
	}

	if (u) {
		// Units that cannot defend themselves keep away from the enemies
		// they fear: those near the destination, unless the step leaves
		// them no nearer to it [what the original means to compare: its
		// rings are all 0, so no such step is allowed].
		if (rules && !(flags & PathFlag::near_enemies) && units::defence_strength(u) == 0 &&
		    (!is_human(u.owner()) || u.automated() || u.state() == Unit::explore) &&
		    map::count_units_at(to_x, to_y, defenders, -1, is_water(there), -1) == 0) {
			const int32_t reach = (type_of(u.type()).ai_strategies() & terraform) ? worker_neighbours : neighbours;
			civ3::storage_t<int32_t> to_found_storage{};
			civ3::Local<int32_t> to_found = civ3::local_view<int32_t>(to_found_storage);
			civ3::storage_t<int32_t> from_found_storage{};
			civ3::Local<int32_t> from_found = civ3::local_view<int32_t>(from_found_storage);
			if (enemy_near(u, player, to_x, to_y, reach, to_found.ptr())) {
				if (!(flags & PathFlag::away_from_enemies)) return -1;
				if (!enemy_near(u, player, x, y, reach, from_found.ptr())) return -1;
				const int32_t ring_from = ring(from_found.get());
				if (ring(to_found.get()) <= ring_from) return -1;
			}
		}
		// Whether it may enter the destination: one held by another
		// player only to attack, a human's unit as its owner sees the tile
		// and only a player it is at war with.
		int32_t h = -1;
		const bool sees = by_sight();
		if (sees) {
			if (in_sight(map, player, to_x, to_y)) {
				h = map::holder_at(to_x, to_y, player, true);
			} else if (explored(map, player, to_x, to_y)) {
				h = map::city_owner_at(to_x, to_y);
				if (h == -1) h = map::building_owner_at(to_x, to_y);
				if (h == -1 && there.has_camp(static_cast<uint32_t>(player))) h = 0;
			}
		} else {
			h = map::holder_at(to_x, to_y, player, true);
		}
		if (h >= 0 && h != player) {
			if (!(flags & PathFlag::may_attack)) return -1;
			if (sees ? !at_war(player, h) : !enemy_of(u, h, true)) return -1;
			if (attack() == 0) return -1;
		}
		if (units::can_pass_between(u, x, y, to_x, to_y, false) != 0) return -1;
	}

	const int32_t held_here = territory(here), held_there = territory(there);
	// Another player's territory that the player has no right of passage
	// into.
	const auto foreign = [&](int32_t o) { return o > 0 && o != player && !has_passage(player, o); };
	if (rules) {
		if ((flags & PathFlag::own_ground) && !foreign(held_here) && foreign(held_there)) return -1;
		if ((flags & PathFlag::no_war_ground) && !(held_here > 0 && at_war(player, held_here)) && held_there > 0 &&
		    at_war(player, held_there))
			return -1;
		if (flags & PathFlag::irrigable) {
			const int32_t bonus = tile::irrigation_bonus(there);
			if (!tile::has_city(there) && bonus == 0) return -1;
		}
		if (flags & PathFlag::sea_trade) {
			// Trade by sea: from water or a city to water or a city, the
			// sea with its tech or a wonder of safe sea travel, the ocean
			// with its tech, and not into the waters of an enemy.
			if (held_there > 0 && at_war(player, held_there)) return -1;
			const auto port = [&](const Tile& t) { return is_water(t) || tile::has_city(t); };
			if (!port(here) || !port(there)) return -1;
			if (here.terrain_type() == Tile::sea || there.terrain_type() == Tile::sea) {
				if (!knows(player, sea_trade_tech) && !safe_at_sea(player)) return -1;
			}
			if (here.terrain_type() == Tile::ocean || there.terrain_type() == Tile::ocean) {
				if (!knows(player, ocean_trade_tech)) return -1;
			}
		}
		if (flags & PathFlag::liked_ground) {
			const auto liked = [&](int32_t o) { return o > 0 && o != player && relation_18(player, o) > 0; };
			if (!liked(held_here) && liked(held_there)) return -1;
		}
	}

	// The cost: none along a railroad, a third of a move along a road (but
	// over a river without bridges, or into territory it has no right of
	// passage into), else the terrain's, a whole move for an air unit, for
	// a sea unit going ashore and onto a terrain the unit ignores, a third
	// for one that takes all terrain as roads.
	const auto along = [&](bool connected) {
		if (!connected) return false;
		if ((1u << direction) & static_cast<uint32_t>(here.get_rivers()) & 0xFF) {
			if (!knows(player, bridges)) return false;
		}
		return !foreign(held_here) && !foreign(held_there);
	};
	const auto terrain_cost = [&] { return times(tile::movement_cost(there), rate); };
	const auto unit_cost = [&](bool by_sea) {
		if (!u) return terrain_cost();
		if (ability(u, UnitType::all_terrain_as_roads)) return 1;
		const int32_t cls = type_of(u.type()).unit_class();
		if (by_sea && cls == UnitType::sea && !is_water(tile_there(map, to_x, to_y))) return rate;
		if (type_of(u.type()).unit_class() == UnitType::air) return rate;
		if (units::ignores_movement_cost(u, there.terrain_type())) return rate;
		return terrain_cost();
	};
	int32_t cost;
	if (is_water(tile_there(map, to_x, to_y)) || is_water(tile_there(map, x, y))) cost = unit_cost(true);
	else if (along(here.has_railroad(0) && there.has_railroad(0))) cost = 0;
	else if (along(here.has_road(0) && there.has_road(0))) cost = 1;
	else cost = unit_cost(false);
	// Into a barricade of a player it has no right of passage from, all its
	// moves left.
	if (held_there != player && !has_passage(player, held_there) && u && there.has_barricade(0))
		cost = times(inlined_moves_left(u), rate);

	if (!rules || !u || !steps) return cost;
	// Onto a sea or ocean it may sink in, only with more moves left than
	// the step costs; and never more than the moves left.
	const int32_t left = step_of(from).moves_left();
	const int32_t owner = u.owner();
	if (there.terrain_type() == Tile::sea && ability(u, UnitType::sinks_at_sea) && !knows(owner, sea_trade_tech) &&
	    !safe_at_sea(owner) && left <= cost)
		return -1;
	if (there.terrain_type() == Tile::ocean && ability(u, UnitType::sinks_in_ocean) && !knows(owner, ocean_trade_tech) && left <= cost)
		return -1;
	return cost < left ? cost : left;
}

// The search is Dijkstra's over the tiles, with a frontier ordered by the
// cost so far and the distance left: steps[t] holds what it knows of tile
// t, and frontier[1..] the tiles to explore, a list from frontier[0].next
// whose free records start at the count (and run on to unused ones). A
// tile's link is its frontier item's previous, so that an item can be taken
// out when a cheaper way to the tile turns up.
int32_t set_unit_path(TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u, int32_t player, uint32_t flags, gaddr<int32_t> length) {
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const auto index = [&](int32_t px, int32_t py) {
		return static_cast<int32_t>(static_cast<uint32_t>(net.map_width() / 2) * static_cast<uint32_t>(py) +
		                            static_cast<uint32_t>(px / 2));
	};
	const int32_t from = index(x, y), to = index(to_x, to_y);
	if (length) civ3::deref(length) = 0xFFFFFFFFu;
	if (x == to_x && y == to_y) {
		if (length) civ3::deref(length) = 0;
		return 0;
	}
	const Map map = the_map();
	const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().road_movement_rate().get()));
	const auto tile = [&](int32_t i) { return map::tile(map, i); };
	// A unit that sinks there goes nowhere onto the sea or the ocean
	// without the tech or the wonder that make it safe.
	if (u && to_x >= 0 && to_x < map.width() && to_y >= 0 && to_y < map.height()) {
		const int32_t owner = u.owner();
		if (tile(to).terrain_type() == Tile::sea && units::has_ability(u, UnitType::sinks_at_sea) &&
		    !players::knows_tech_with_flags(player_of(owner), sea_trade_tech) &&
		    players::count_wonders_with_flag(player_of(owner), uint32_t{Building::safe_sea_travel}, City{0}) == 0)
			return 0;
		if (tile(to).terrain_type() == Tile::ocean && units::has_ability(u, UnitType::sinks_in_ocean) &&
		    !players::knows_tech_with_flags(player_of(owner), ocean_trade_tech))
			return 0;
	}
	const bool roads = flags & PathFlag::roads_only;
	int16_t city = 0;
	if (roads) {
		if (!tile::has_road_for(tile(from), static_cast<uint8_t>(player))) return 0;
		city = static_cast<int16_t>(map::city_at(x, y).id().get());
	}
	// A sea unit that does not take all terrain as roads estimates the
	// distance left in moves, the others in tiles (by railroad) or in move
	// points.
	const bool at_sea = u && type_of(u.type()).unit_class() == UnitType::sea &&
	                    !units::has_ability(u, UnitType::all_terrain_as_roads);

	const bool kept = flags & PathFlag::keep_arrays;
	const gaddr<PathStep> steps_at = kept ? net.kept_steps().get() : net.steps().get();
	const gaddr<PathStep> frontier_at = kept ? net.kept_frontier().get() : net.frontier().get();
	Field<int32_t> free = kept ? net.kept_count() : net.count();
	const auto step = [&](uint32_t i) { return PathStep{steps_at.plus(i)}; };
	const auto item = [&](uint32_t i) {
		return PathStep{frontier_at.plus(i)};
	};
	const auto copy = [](const PathStep& dst, const PathStep& src) {
		dst.flags() = src.flags().get();
		dst.cost() = src.cost().get();
		dst.estimate() = src.estimate().get();
	};
	if (!kept || net.key_x() != x || net.key_y() != y || net.key_unit() != u || net.key_player() != player ||
	    ((net.key_flags() ^ flags) & ~uint32_t{PathFlag::new_path})) {
		if (kept) {
			net.key_x() = x;
			net.key_unit() = u;
			net.key_y() = y;
			net.key_player() = player;
			net.key_flags() = flags;
		}
		// Both arrays cleared, and the start the frontier's one item.
		const uint32_t bytes = static_cast<uint32_t>(map.tile_count()) * static_cast<uint32_t>(sizeof(PathStepLayout));
		civ3::Bytes(steps_at).fill(0, bytes);
		civ3::Bytes(frontier_at).fill(0, bytes);
		const PathStep head = item(0), start = item(1);
		head.next() = 1;
		start.flags() = PathStep::in_frontier;
		start.cost() = 0;
		start.estimate() = 0;
		if (u) {
			int32_t moves = inlined_moves_left(u);
			if (moves == 0) moves = units::max_move_points(u);
			start.flags() = (start.flags() & 0xFF00FFFFu) | (static_cast<uint32_t>(moves) & 0xFF) << PathStep::moves_shift;
		}
		start.link() = static_cast<uint16_t>(from);
		start.next() = 0;
		const PathStep first = step(static_cast<uint32_t>(from));
		copy(first, start);
		first.link() = 0;
		free = 2;
	}

	// A goal whose step is outside the array, as a unit's cleared go-to
	// (-1, -1) gives, is never reached: the original reads the heap there
	// (docs/re/departures.md, "A path to a goal outside the steps").
	const bool goal_in = static_cast<uint32_t>(to) < static_cast<uint32_t>(map.tile_count());
	const PathStep head = item(0);
	while ((roads || !goal_in || !(step(static_cast<uint32_t>(to)).flags() & PathStep::reached)) && head.next()) {
		// The frontier's first item, the cheapest, reached.
		const uint32_t k = head.next();
		const PathStep current = item(k);
		const uint32_t here = current.link();
		const int32_t half = net.map_width() / 2;
		if (half == 0) civ3::divide_error("trade_net_set_unit_path");
		const int32_t cy = static_cast<int32_t>(here) / half;
		const int32_t cx = (cy & 1) + static_cast<int32_t>(here) % half * 2;
		const PathStep at = step(here);
		at.flags() |= PathStep::reached;
		if (current.next()) step(item(current.next()).link()).link() = 0;
		head.next() = current.next().get();
		current.next() = static_cast<uint16_t>(free.get());
		free = static_cast<int32_t>(k);
		if (roads) tile(static_cast<int32_t>(here)).connected_city()[static_cast<uint32_t>(player)] = city;

		for (int32_t n = 1; n < 9; ++n) {
			const int32_t direction = path_explore_order.get()[n];
			map::neighbor_offset(direction, dx.ptr(), dy.ptr());
			const bool wraps_x = map.wrap_flags() & Map::wraps_x, wraps_y = map.wrap_flags() & Map::wraps_y;
			const int32_t nx = wrapped(plus(cx, dx.get()), map.width(), wraps_x);
			const int32_t ny = wrapped(plus(cy, dy.get()), map.height(), wraps_y);
			if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
			const int32_t there = index(nx, ny);
			const PathStep next = step(static_cast<uint32_t>(there));
			if (next.flags() & PathStep::reached) continue;
			if (roads && (next.flags() & PathStep::in_frontier)) continue;
			const int32_t cost = movement_cost(net, cx, cy, nx, ny, u, player, flags, direction, gaddr<PathStep>(steps_at));
			if (cost < 0) continue;
			int32_t moves = 0;
			if (u) {
				moves = static_cast<int32_t>(at.moves_left()) - cost;
				if (moves == 0) moves = units::max_move_points(u);
			}
			const int32_t held = territory(tile(there));
			const Tile t = tile(there);
			// Its own territory first, then no one's and its partners',
			// then the others'.
			const int32_t ground = held == player ? 1 : held == 0 || has_passage(player, held) ? 2 : 3;
			// An AI's offensive units keep a quarter of a tile's units of
			// their type apart, and its units prefer tiles they defend
			// better: a fifth of what their defence lacks of 100, 40 at
			// most.
			const bool ai = !is_human(player);
			int32_t crowd = 0;
			if (ai && u && (type_of(u.type()).ai_strategies() & offence))
				crowd = map::count_units_at(nx, ny, of_type, u.type(), -1, -1) / 4;
			int32_t exposed = 0;
			if (ai && !(flags & PathFlag::by_terrain) && !roads) {
				int32_t river = 0;
				if (there == to) {
					const int32_t bit = direction != 8 ? direction : 0;
					if ((1u << bit) & static_cast<uint32_t>(tile(static_cast<int32_t>(here)).get_rivers()) & 0xFF)
						river = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().rules().river_defence_bonus().get()));
				}
				const int32_t buildings = map::building_defence_bonus_at(nx, ny, player);
				const int32_t lack = static_cast<int32_t>(static_cast<uint32_t>(river) -
				                                          static_cast<uint32_t>(tile::defence_bonus(t)) -
				                                          static_cast<uint32_t>(buildings) + 100) / 5;
				exposed = lack < 0 ? 0 : lack > 40 ? 40 : lack;
			}
			const uint32_t terrain = (flags & PathFlag::by_terrain) ? static_cast<uint32_t>(tile::movement_cost(t)) : 0;
			const uint32_t total = (static_cast<uint32_t>(cost) << 16) + at.cost() + terrain + static_cast<uint32_t>(exposed) +
			                       static_cast<uint32_t>(crowd) + static_cast<uint32_t>(ground);
			if ((next.flags() & PathStep::in_frontier) && static_cast<int32_t>(total) >= static_cast<int32_t>(next.cost().get()))
				continue;
			if (u) next.flags() = (next.flags() & 0xFF00FFFFu) | (static_cast<uint32_t>(moves) & 0xFF) << PathStep::moves_shift;
			next.cost() = total;
			const uint32_t left = static_cast<uint32_t>(
				plus(span(nx, to_x, map.width(), wraps_x), static_cast<uint32_t>(span(ny, to_y, map.height(), wraps_y))) / 2);
			const auto railroad = [&] {
				return t.has_railroad(0) && !(held > 0 && held != player && !has_passage(player, held));
			};
			next.estimate() = at_sea ? (left * static_cast<uint32_t>(rate) << 16) + total : railroad() ? left + total
			                                                                                           : (left << 16) + total;
			next.flags() = (next.flags() & 0xF8FFFFFFu) |
			               (static_cast<uint32_t>(opposite[direction] - 1) & 7) << PathStep::back_shift;

			// Its frontier item: the one it has, taken out of the list, or
			// a free one.
			uint32_t i;
			if (next.flags() & PathStep::in_frontier) {
				const uint32_t before = next.link();
				i = item(before).next();
				copy(item(i), next);
				const uint32_t after = item(i).next();
				if (after) step(item(after).link()).link() = static_cast<uint16_t>(before);
				item(before).next() = static_cast<uint16_t>(after);
			} else {
				i = static_cast<uint32_t>(free.get());
				const uint16_t spare = item(i).next();
				free = spare ? int32_t{spare} : static_cast<int32_t>(i + 1);
				next.flags() |= PathStep::in_frontier;
				copy(item(i), next);
				item(i).link() = static_cast<uint16_t>(there);
			}
			// In the list: first for the roads' search, else in order of
			// the estimate.
			uint32_t before = 0;
			if (roads) {
				next.link() = 0;
				step(item(head.next()).link()).link() = static_cast<uint16_t>(i);
			} else {
				for (uint32_t j = head.next(); j && next.estimate() >= item(j).estimate(); j = item(j).next()) before = j;
				next.link() = static_cast<uint16_t>(before);
				if (item(before).next()) step(item(item(before).next()).link()).link() = static_cast<uint16_t>(i);
			}
			item(i).next() = item(before).next().get();
			item(before).next() = static_cast<uint16_t>(i);
		}
	}

	if (roads || !goal_in) return 0;
	const PathStep last = step(static_cast<uint32_t>(index(to_x, to_y)));
	if (!(last.flags() & PathStep::reached)) return 0;
	if (length) civ3::deref(length) = step(static_cast<uint32_t>(to)).cost() >> 16;
	const auto back = [&](const PathStep& s) {
		return (s.flags() & PathStep::reached) ? static_cast<int32_t>(s.flags() >> PathStep::back_shift & 7) + 1 : 0;
	};
	if (!u) return opposite[back(step(static_cast<uint32_t>(index(to_x, to_y))))];
	// The way back from the destination: the unit's path is the steps
	// after the first, which it gives.
	const bool write = flags & PathFlag::new_path;
	if (write) u.path_length() = 0;
	int32_t px = to_x, py = to_y;
	for (int32_t n = 1;; ++n) {
		const int32_t d = back(step(static_cast<uint32_t>(index(px, py))));
		map::neighbor_offset(d, dx.ptr(), dy.ptr());
		px = wrapped(plus(px, dx.get()), map.width(), map.wrap_flags() & Map::wraps_x);
		py = wrapped(plus(py, dy.get()), map.height(), map.wrap_flags() & Map::wraps_y);
		if (px == x && py == y) return opposite[d];
		if (write) units::add_path_step(u, static_cast<int8_t>(opposite[d]));
		if (n > most_steps) return opposite[d];
	}
}

} // namespace civ3::trade_net

namespace civ3::units {

// The original moves the path a byte at a time, forwards.
void add_path_step(Unit u, int8_t direction) {
	const int32_t n = u.path_length();
	if (n < static_cast<int32_t>(sizeof(UnitLayout::path))) {
		u.path()[static_cast<uint32_t>(n)] = direction;
		u.path_length() = n + 1;
		return;
	}
	for (uint32_t i = 0; i + 1 < sizeof(UnitLayout::path); ++i) u.path()[i] = u.path()[i + 1].get();
	u.path()[sizeof(UnitLayout::path) - 1] = direction;
}

} // namespace civ3::units

namespace civ3::trade_net {

int32_t back_direction(TradeNet net, int32_t x, int32_t y, uint8_t kept) {
	// Of the kept searches' steps or the others', the tile's where the search
	// reached it, else 0.
	const gaddr<PathStep> table = kept ? net.kept_steps().get() : net.steps().get();
	const int32_t index = (net.map_width() / 2) * y + x / 2;
	const PathStep step(table.plus(static_cast<uint32_t>(index)));
	const uint32_t flags = step.flags();
	if (!(flags & PathStep::reached)) return 0;
	return static_cast<int32_t>((flags >> PathStep::back_shift) & 7) + 1;
}

} // namespace civ3::trade_net

