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

#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/enemy_scan.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include "civ3/raw.h"
#include "platform/log.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <memory>
#include <optional>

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
// Ring-1 offsets of neighbor_offset(1..8), clockwise from NE.
constexpr int8_t dir_dx[9] = {0, 1, 2, 1, 0, -1, -2, -1, 0};
constexpr int8_t dir_dy[9] = {0, -1, 0, 1, 2, 1, 0, -1, -2};
constexpr int32_t most_steps = 0x100;
// The unit types' AI strategy of offence (PRTO ai_strategies bit 0), whose
// units the search keeps apart, and count_units_at's filter of a unit type.
constexpr uint32_t offence = 1;
constexpr uint32_t of_type = 1;

uint32_t id_bit(civ3::GameState& rules_state, int32_t player) {
	return 1u << (rules_state.players[player].id & 31);
}
bool is_human(civ3::GameState& rules_state, int32_t player) {
	return (rules_state.game.human_players & id_bit(rules_state, player)) != 0;
}
bool at_war(civ3::GameState& rules_state, int32_t player, int32_t other) {
	return rules_state.players[player].is_at_war_with(static_cast<uint32_t>(other));
}
bool has_passage(civ3::GameState& rules_state, int32_t player, int32_t other) {
	return (rules_state.players[player].treaties[other] & passage) != 0;
}
int32_t relation_18(civ3::GameState& rules_state, int32_t player, int32_t other) {
	return rules_state.players[player].relations[other][18];
}

// The tile's index, as the original inlines tile_at's: unchecked.

// Whether the player has explored (x, y), and whether it sees it now.
bool explored(civ3::GameState& rules_state, Map* map, int32_t player, int32_t x, int32_t y) {
	return (map->tile_at(rules_state, x, y)->explored & id_bit(rules_state, player)) != 0;
}
bool in_sight(civ3::GameState& rules_state, Map* map, int32_t player, int32_t x, int32_t y) {
	Tile* t = map->tile_at(rules_state, x, y), *at = civ3::map::tile_at(rules_state, x, y);
	const uint32_t seen = t->visible[0] | t->visible[1] | at->visible[2] | at->visible_by_recon;
	return (seen & id_bit(rules_state, player)) != 0;
}

bool ability(civ3::GameState& rules_state, Unit* u, int32_t which) { return u->has_ability(rules_state, which); }
bool knows(civ3::GameState& rules_state, int32_t player, uint32_t flags) {
	return civ3::player(rules_state, static_cast<uint32_t>(player))->knows_tech_with_flags(rules_state, flags);
}
bool safe_at_sea(civ3::GameState& rules_state, int32_t player) {
	return civ3::player(rules_state, static_cast<uint32_t>(player))->count_wonders_with_flag(rules_state, uint32_t{Building::safe_sea_travel}, nullptr) != 0;
}
// Whether the unit may enter the territory of a player it meets there (the
// unit's virtual is_enemy_of_player).
bool enemy_of(civ3::GameState& rules_state, Unit* u, int32_t other, bool entering) {
	return static_cast<uint8_t>(u->is_enemy_of_player(rules_state, static_cast<uint32_t>(other), static_cast<uint32_t>(entering))) != 0;
}

// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
// 9999) gives them.
int32_t inlined_moves_left(civ3::GameState& rules_state, Unit* u) {
	const int32_t used = u->moves_used;
	const auto v = static_cast<int32_t>(
		static_cast<uint32_t>(u->max_move_points(rules_state)) - static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}
// A coordinate wrapped once around a map that wraps that way, as the search
// inlines it.
// How far apart two coordinates are, the short way round where the map
// wraps that way.
int32_t span(int32_t a, int32_t b, int32_t size, bool wraps) {
	const auto d = static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b));
	const auto far = static_cast<int32_t>(d < 0 ? 0u - static_cast<uint32_t>(d) : static_cast<uint32_t>(d));
	return wraps && far > size / 2 ? size - far : far;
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
// the tiles around it in `found`: through the memo of the scans that
// set_unit_path installs, where it does (civ3/include/civ3/game/enemy_scan.h).
bool enemy_near(civ3::GameState& rules_state, Unit* u, int32_t player, int32_t x, int32_t y, int32_t reach, int32_t* found) {
	// From below the found slots, which movement_cost reads after both
	// searches.
	const bool at_war_only = !u->has_ability(rules_state, UnitType::hidden_nationality) &&
	                         !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & settle);
	return static_cast<uint8_t>(civ3::player(rules_state, static_cast<uint32_t>(player))->find_enemy_near_memo(rules_state, static_cast<uint32_t>(x), static_cast<uint32_t>(y), true, at_war_only, false, true, false, reach, found)) != 0;
}

// Search-invariant properties of the map, player, unit, and flags for one
// TradeNet::set_unit_path search. Between the loop's start and end nothing
// writes the map's dimensions/wrap flags, the road movement rate, the
// scenario's unit types or terrains, any player's humanity/techs/wonders/
// diplomacy/treaties/relations, or any unit's owner/type/automated/state/
// moves_used/unknown_1ed/container/position. Checked against the full
// movement_cost in deterministic mode (CIV3R_SCAN_MEMO=check).
struct SearchContext {
	Map* map;
	int32_t half;
	int32_t map_width, map_height;
	bool wraps_x, wraps_y;
	int32_t rate;
	int32_t player;
	uint32_t player_bit;
	bool player_is_human;
	bool ai;
	uint32_t flags;
	bool rules;
	bool roads;
	bool check_mode;
	bool knows_bridges_known = false, knows_bridges = false;
	bool player_sea_trade_known = false, player_sea_trade = false;
	bool player_ocean_trade_known = false, player_ocean_trade = false;

	Unit* u;
	int32_t u_owner = 0;
	bool u_owner_is_human = false;
	bool by_sight = false;
	int32_t u_type = -1;
	int32_t u_class = 0;
	int32_t u_attack = 0;
	int32_t u_defence = 0;
	int32_t u_max_moves = 0;
	int32_t u_moves_left = 0;
	bool u_all_terrain_as_roads = false;
	bool u_wheeled = false;
	bool u_hidden_nationality = false;
	bool u_sinks_at_sea = false;
	bool u_sinks_in_ocean = false;
	bool u_checks_enemies = false;
	int32_t u_enemy_reach = 0;
	bool u_enemy_at_war_only = false;
	bool u_is_offence = false;
	bool u_safe_at_sea_known = false, u_safe_at_sea = false;
	bool u_safe_in_ocean_known = false, u_safe_in_ocean = false;
	uint16_t u_ignores_terrain = 0;
	uint16_t u_impassable_terrain = 0;
	uint8_t enemy_of_leaving[32]{};
	uint8_t enemy_of_entering[32]{};

	SearchContext(civ3::GameState& rules_state, TradeNet* net, Unit* unit, int32_t p, uint32_t f, bool check)
		: map(&rules_state.scenario.map), half(net->map_width / 2), map_width(map->width), map_height(map->height),
		  wraps_x((map->wrap_flags & Map::wraps_x) != 0), wraps_y((map->wrap_flags & Map::wraps_y) != 0),
		  rate(static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.rules.road_movement_rate))),
		  player(p), player_bit(id_bit(rules_state, p)),
		  player_is_human((rules_state.game.human_players & player_bit) != 0), ai(!player_is_human), flags(f),
		  rules(!(f & PathFlag::terrain_only)), roads((f & PathFlag::roads_only) != 0), check_mode(check), u(unit) {
		if (!u) return;
		u_owner = u->owner;
		u_owner_is_human = is_human(rules_state, u_owner);
		by_sight = u_owner_is_human && !u->automated;
		u_type = u->type;
		UnitType* ut = civ3::scenario::unit_type(rules_state, u_type);
		u_class = ut->unit_class;
		const int32_t of_army = u->army_type(rules_state);
		UnitType* army_ut = of_army != -1 ? civ3::scenario::unit_type(rules_state, of_army) : nullptr;
		const auto has_ab = [&](int32_t ab) {
			return ut->has_ability(ab) || (army_ut && army_ut->has_ability(ab));
		};
		u_attack = u->attack_strength(rules_state);
		u_defence = u->defence_strength(rules_state);
		u_max_moves = u->max_move_points(rules_state);
		const auto v = static_cast<int32_t>(
			static_cast<uint32_t>(u_max_moves) - static_cast<uint32_t>(u->moves_used));
		u_moves_left = v < 0 ? 0 : v > most_moves ? most_moves : v;
		u_all_terrain_as_roads = has_ab(UnitType::all_terrain_as_roads);
		u_wheeled = has_ab(UnitType::wheeled);
		u_hidden_nationality = has_ab(UnitType::hidden_nationality);
		u_sinks_at_sea = has_ab(UnitType::sinks_at_sea);
		u_sinks_in_ocean = has_ab(UnitType::sinks_in_ocean);
		u_checks_enemies = rules && !(flags & PathFlag::near_enemies) && u_defence == 0 &&
		                   (!u_owner_is_human || u->automated || u->state == Unit::explore);
		u_enemy_reach = (ut->ai_strategies & terraform) ? worker_neighbours : neighbours;
		u_enemy_at_war_only = !u_hidden_nationality && !(ut->ai_strategies & settle);
		u_is_offence = ai && (ut->ai_strategies & offence) != 0;
		const int32_t terrains = std::min(rules_state.scenario.terrain_count, 14);
		for (int32_t t = 0; t < terrains; ++t) {
			if (ut->ignore_movement_cost[t] || (army_ut && army_ut->ignore_movement_cost[t]))
				u_ignores_terrain |= static_cast<uint16_t>(1u << t);
			civ3::biq::Terrain* tr = civ3::scenario::terrain(rules_state, t);
			if (tr->impassable || (u_wheeled && tr->impassable_by_wheeled))
				u_impassable_terrain |= static_cast<uint16_t>(1u << t);
		}
	}

	bool player_knows_bridges(civ3::GameState& rules_state) {
		if (!knows_bridges_known) {
			knows_bridges = knows(rules_state, player, bridges);
			knows_bridges_known = true;
		}
		return knows_bridges;
	}
	bool player_can_sea_trade(civ3::GameState& rules_state) {
		if (!player_sea_trade_known) {
			player_sea_trade = knows(rules_state, player, sea_trade_tech) || safe_at_sea(rules_state, player);
			player_sea_trade_known = true;
		}
		return player_sea_trade;
	}
	bool player_can_ocean_trade(civ3::GameState& rules_state) {
		if (!player_ocean_trade_known) {
			player_ocean_trade = knows(rules_state, player, ocean_trade_tech);
			player_ocean_trade_known = true;
		}
		return player_ocean_trade;
	}
	bool unit_safe_at_sea(civ3::GameState& rules_state) {
		if (!u_sinks_at_sea) return true;
		if (!u_safe_at_sea_known) {
			u_safe_at_sea = knows(rules_state, u_owner, sea_trade_tech) || safe_at_sea(rules_state, u_owner);
			u_safe_at_sea_known = true;
		}
		return u_safe_at_sea;
	}
	bool unit_safe_in_ocean(civ3::GameState& rules_state) {
		if (!u_sinks_in_ocean) return true;
		if (!u_safe_in_ocean_known) {
			u_safe_in_ocean = knows(rules_state, u_owner, ocean_trade_tech);
			u_safe_in_ocean_known = true;
		}
		return u_safe_in_ocean;
	}
	bool unit_enemy_of(civ3::GameState& rules_state, int32_t other, bool entering) {
		if (static_cast<uint32_t>(other) >= 32) return enemy_of(rules_state, u, other, entering);
		uint8_t& slot = entering ? enemy_of_entering[other] : enemy_of_leaving[other];
		if (!slot) slot = enemy_of(rules_state, u, other, entering) ? 2 : 1;
		return slot == 2;
	}
	bool ignores_terrain(civ3::GameState& rules_state, int32_t t) const {
		if (static_cast<uint32_t>(t) < 14u) return (u_ignores_terrain & (1u << t)) != 0;
		return u->ignores_movement_cost(rules_state, t) != 0;
	}
	bool terrain_impassable(civ3::GameState& rules_state, int32_t t) const {
		if (static_cast<uint32_t>(t) < 14u) return (u_impassable_terrain & (1u << t)) != 0;
		civ3::biq::Terrain* tr = civ3::scenario::terrain(rules_state, t);
		return tr->impassable || (u_wheeled && tr->impassable_by_wheeled);
	}
};

struct FrontierIndex {
	static constexpr uint32_t buckets = 2048;
	static constexpr uint32_t words = buckets / 64;
	uint64_t mask[words]{};
	uint16_t tail[buckets];

	// Monotonic bucket map: buckets 0..511 cover low-bit (railroad) estimates
	// in steps of 16; buckets 512..2047 cover move-point estimates >= 0x10000
	// one per unit in the upper 16 bits.
	static uint32_t bucket_of(uint32_t est) {
		if (est < 0x10000u) {
			const uint32_t b = est >> 4;
			return b < 511u ? b : 511u;
		}
		const uint32_t b = 512u + ((est >> 16) - 1u);
		return b < buckets ? b : buckets - 1u;
	}

	void set_bit(uint32_t b) { mask[b >> 6] |= 1ull << (b & 63); }
	void clear_bit(uint32_t b) { mask[b >> 6] &= ~(1ull << (b & 63)); }
	bool has_bit(uint32_t b) const { return (mask[b >> 6] & (1ull << (b & 63))) != 0; }

	uint32_t prev_nonempty(uint32_t b) const {
		uint32_t w = b >> 6;
		const uint32_t bit = b & 63;
		if (bit) {
			const uint64_t m = mask[w] & ((1ull << bit) - 1ull);
			if (m) return (w << 6) | static_cast<uint32_t>(63 - std::countl_zero(m));
		}
		while (w > 0) {
			--w;
			if (mask[w]) return (w << 6) | static_cast<uint32_t>(63 - std::countl_zero(mask[w]));
		}
		return buckets;
	}

	void rebuild(const PathStep* frontier) {
		std::memset(mask, 0, sizeof mask);
		for (uint32_t j = frontier[0].next; j; j = frontier[j].next) {
			const uint32_t b = bucket_of(frontier[j].estimate);
			set_bit(b);
			tail[b] = static_cast<uint16_t>(j);
		}
	}

	void on_remove(const PathStep* frontier, uint32_t idx, uint32_t prev, uint32_t old_est) {
		const uint32_t b = bucket_of(old_est);
		if (tail[b] == idx) {
			if (prev && bucket_of(frontier[prev].estimate) == b) {
				tail[b] = static_cast<uint16_t>(prev);
			} else {
				clear_bit(b);
			}
		}
	}

	uint32_t find_before_and_insert(const PathStep* frontier, uint32_t idx, uint32_t est) {
		const uint32_t b = bucket_of(est);
		if (has_bit(b)) {
			const uint32_t t = tail[b];
			if (est >= frontier[t].estimate) {
				tail[b] = static_cast<uint16_t>(idx);
				return t;
			}
			const uint32_t bp = prev_nonempty(b);
			uint32_t before = bp < buckets ? tail[bp] : 0u;
			for (uint32_t j = frontier[before].next; j && est >= frontier[j].estimate; j = frontier[j].next)
				before = j;
			return before;
		}
		const uint32_t bp = prev_nonempty(b);
		const uint32_t before = bp < buckets ? tail[bp] : 0u;
		set_bit(b);
		tail[b] = static_cast<uint16_t>(idx);
		return before;
	}
};

// Per-tile memo for one TradeNet::set_unit_path search: host state, never part
// of the game, hashed or saved. Each entry is valid only under the generation
// and on-map (x, y) place it was written for, so a new search starts in O(1).
//
// Proof that nothing remembered changes during the search:
// - The memo remembers only what movement_cost (0x0057f360), can_pass_between
//   (with transport == false), and set_unit_path (0x00580540) read of one tile:
//   is_water, terrain_type, get_territory, get_rivers, has_city, has_road(0),
//   has_railroad(0), has_barricade(0), has_camp(player), has_road_for(player),
//   irrigation_bonus, movement_cost, defence_bonus, city_owner_at,
//   building_owner_at, building_defence_bonus_at, holder_at, combat_occupier_at,
//   count_units_at, and find_enemy_near_memo. All Tile queries go through
//   Tile's virtual methods on first touch.
// - Between the memo's start and end, set_unit_path writes only its steps and
//   frontier arrays, its free count, and with roads_only the tiles'
//   connected_city (which none of the remembered queries read). The unit's
//   path is written after the loop ends. Nothing draws a random number.
// - In deterministic mode (CIV3R_SCAN_MEMO=check), every step's cost,
//   per-tile set_unit_path values, and frontier insertion point are also
//   computed in full and compared, trapping on any difference.
struct PathTileMemo {
	enum Known : uint32_t {
		k_is_water = 1u << 0,
		k_terrain = 1u << 1,
		k_territory = 1u << 2,
		k_rivers = 1u << 3,
		k_has_city = 1u << 4,
		k_has_road = 1u << 5,
		k_has_railroad = 1u << 6,
		k_has_barricade = 1u << 7,
		k_has_camp = 1u << 8,
		k_has_road_for = 1u << 9,
		k_holder = 1u << 10,
		k_city_owner = 1u << 11,
		k_building_owner = 1u << 12,
		k_move_cost = 1u << 13,
		k_can_leave = 1u << 14,
		k_can_enter_holder = 1u << 15,
		k_no_war_units = 1u << 16,
		k_defenders_any = 1u << 17,
		k_defenders_player = 1u << 18,
		k_enemy_near = 1u << 19,
		k_irrigable = 1u << 20,
		k_ai_defence = 1u << 21,
		k_ai_crowd = 1u << 22,
		k_surface = 1u << 23,
	};
	enum Flag : uint16_t {
		f_is_water = 1u << 0,
		f_has_city = 1u << 1,
		f_has_road = 1u << 2,
		f_has_railroad = 1u << 3,
		f_has_barricade = 1u << 4,
		f_has_camp = 1u << 5,
		f_has_road_for = 1u << 6,
		f_can_leave_ok = 1u << 7,
		f_can_enter_holder_ok = 1u << 8,
		f_no_war_units_ok = 1u << 9,
		f_defenders_any = 1u << 10,
		f_defenders_player = 1u << 11,
		f_enemy_near_hit = 1u << 12,
		f_irrigable_ok = 1u << 13,
	};
	struct Entry {
		uint32_t gen;
		uint32_t place;
		uint32_t known;
		uint16_t flags;
		uint8_t territory;
		uint8_t rivers;
		uint8_t terrain;
		int8_t holder;
		int8_t city_owner;
		int8_t building_owner;
		int32_t move_cost;
		int32_t enemy_found;
		int32_t ai_defence;
		int32_t ai_crowd;
	};
	static constexpr uint32_t max_tiles = 0x10000;

	uint32_t generation = 0;
	FrontierIndex frontier_index;
	Entry entries[max_tiles];

	void restart() {
		if (++generation == 0) {
			std::memset(static_cast<void*>(entries), 0, sizeof entries);
			generation = 1;
		}
	}

	Entry& at(uint32_t tile_index, int32_t x, int32_t y) {
		Entry& e = entries[tile_index & 0xFFFFu];
		const uint32_t p = (static_cast<uint32_t>(y) << 16) | (static_cast<uint32_t>(x) & 0xFFFFu);
		if (e.gen != generation || e.place != p) {
			e.gen = generation;
			e.place = p;
			e.known = 0;
			e.flags = 0;
		}
		return e;
	}
};

constexpr uint32_t path_memo_depths = 4;
std::unique_ptr<PathTileMemo> path_tile_memos[path_memo_depths];
uint32_t path_memo_depth = 0;

class PathTileMemoScope {
public:
	explicit PathTileMemoScope(bool active) {
		if (active && path_memo_depth < path_memo_depths) {
			auto& slot = path_tile_memos[path_memo_depth];
			if (!slot) slot = std::make_unique<PathTileMemo>();
			memo_ = slot.get();
			memo_->restart();
		}
		++path_memo_depth;
	}
	~PathTileMemoScope() { --path_memo_depth; }
	PathTileMemoScope(const PathTileMemoScope&) = delete;
	PathTileMemoScope& operator=(const PathTileMemoScope&) = delete;
	PathTileMemo* get() const { return memo_; }

private:
	PathTileMemo* memo_ = nullptr;
};

using TileEntry = PathTileMemo::Entry;

inline bool tile_is_water(TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_is_water)) {
		e.known |= PathTileMemo::k_is_water;
		if (t->is_water() != 0) e.flags |= PathTileMemo::f_is_water;
	}
	return (e.flags & PathTileMemo::f_is_water) != 0;
}
inline int32_t tile_terrain(TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_terrain)) {
		e.known |= PathTileMemo::k_terrain;
		e.terrain = static_cast<uint8_t>(t->terrain_type());
	}
	return static_cast<int32_t>(e.terrain);
}
inline int32_t tile_territory(TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_territory)) {
		e.known |= PathTileMemo::k_territory;
		e.territory = t->get_territory();
	}
	return static_cast<int32_t>(e.territory);
}
inline uint8_t tile_rivers(TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_rivers)) {
		e.known |= PathTileMemo::k_rivers;
		e.rivers = t->get_rivers();
	}
	return e.rivers;
}
inline bool tile_has_city(TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_has_city)) {
		e.known |= PathTileMemo::k_has_city;
		if (t->has_city()) e.flags |= PathTileMemo::f_has_city;
	}
	return (e.flags & PathTileMemo::f_has_city) != 0;
}
inline bool tile_has_road(civ3::GameState& rules_state, TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_has_road)) {
		e.known |= PathTileMemo::k_has_road;
		if (t->has_road(rules_state, 0) != 0) e.flags |= PathTileMemo::f_has_road;
	}
	return (e.flags & PathTileMemo::f_has_road) != 0;
}
inline bool tile_has_railroad(civ3::GameState& rules_state, TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_has_railroad)) {
		e.known |= PathTileMemo::k_has_railroad;
		if (t->has_railroad(rules_state, 0) != 0) e.flags |= PathTileMemo::f_has_railroad;
	}
	return (e.flags & PathTileMemo::f_has_railroad) != 0;
}
inline bool tile_has_barricade(TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_has_barricade)) {
		e.known |= PathTileMemo::k_has_barricade;
		if (t->has_barricade(0) != 0) e.flags |= PathTileMemo::f_has_barricade;
	}
	return (e.flags & PathTileMemo::f_has_barricade) != 0;
}
inline bool tile_has_camp(TileEntry& e, Tile* t, int32_t player) {
	if (!(e.known & PathTileMemo::k_has_camp)) {
		e.known |= PathTileMemo::k_has_camp;
		if (t->has_camp(static_cast<uint32_t>(player)) != 0) e.flags |= PathTileMemo::f_has_camp;
	}
	return (e.flags & PathTileMemo::f_has_camp) != 0;
}
inline bool tile_has_road_for(civ3::GameState& rules_state, TileEntry& e, Tile* t, int32_t player) {
	if (!(e.known & PathTileMemo::k_has_road_for)) {
		e.known |= PathTileMemo::k_has_road_for;
		if (t->has_road_for(rules_state, static_cast<uint8_t>(player))) e.flags |= PathTileMemo::f_has_road_for;
	}
	return (e.flags & PathTileMemo::f_has_road_for) != 0;
}
inline int32_t tile_holder(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y, int32_t player) {
	if (!(e.known & PathTileMemo::k_holder)) {
		e.known |= PathTileMemo::k_holder;
		e.holder = static_cast<int8_t>(civ3::map::holder_at(rules_state, x, y, player, true));
	}
	return static_cast<int32_t>(e.holder);
}
inline int32_t tile_city_owner(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y) {
	if (!(e.known & PathTileMemo::k_city_owner)) {
		e.known |= PathTileMemo::k_city_owner;
		e.city_owner = static_cast<int8_t>(civ3::map::city_owner_at(rules_state, x, y));
	}
	return static_cast<int32_t>(e.city_owner);
}
inline int32_t tile_building_owner(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y) {
	if (!(e.known & PathTileMemo::k_building_owner)) {
		e.known |= PathTileMemo::k_building_owner;
		e.building_owner = static_cast<int8_t>(civ3::map::building_owner_at(rules_state, x, y));
	}
	return static_cast<int32_t>(e.building_owner);
}
inline int32_t tile_move_cost(civ3::GameState& rules_state, TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_move_cost)) {
		e.known |= PathTileMemo::k_move_cost;
		e.move_cost = t->movement_cost(rules_state);
	}
	return e.move_cost;
}
inline bool tile_defenders_any(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y, Tile* t) {
	if (!(e.known & PathTileMemo::k_defenders_any)) {
		e.known |= PathTileMemo::k_defenders_any;
		if (civ3::map::count_units_at(rules_state, x, y, defenders, -1, tile_is_water(e, t), -1) > 0)
			e.flags |= PathTileMemo::f_defenders_any;
	}
	return (e.flags & PathTileMemo::f_defenders_any) != 0;
}
inline bool tile_defenders_player(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y, Tile* t, int32_t player) {
	if (!(e.known & PathTileMemo::k_defenders_player)) {
		e.known |= PathTileMemo::k_defenders_player;
		if (civ3::map::count_units_at(rules_state, x, y, defenders, player, tile_is_water(e, t), -1) > 0)
			e.flags |= PathTileMemo::f_defenders_player;
	}
	return (e.flags & PathTileMemo::f_defenders_player) != 0;
}
inline bool tile_enemy_near(civ3::GameState& rules_state, const SearchContext& ctx, TileEntry& e, int32_t x, int32_t y, int32_t& found) {
	if (!(e.known & PathTileMemo::k_enemy_near)) {
		e.known |= PathTileMemo::k_enemy_near;
		int32_t f{};
		Player* p = civ3::player(rules_state, static_cast<uint32_t>(ctx.player));
		if (static_cast<uint8_t>(p->find_enemy_near_memo(rules_state, static_cast<uint32_t>(x), static_cast<uint32_t>(y), true, ctx.u_enemy_at_war_only, false, true, false, ctx.u_enemy_reach, &f)) != 0)
			e.flags |= PathTileMemo::f_enemy_near_hit;
		e.enemy_found = f;
	} else if (ctx.check_mode) {
		int32_t full_found{};
		Player* p = civ3::player(rules_state, static_cast<uint32_t>(ctx.player));
		const bool full_hit = static_cast<uint8_t>(p->find_enemy_near(rules_state, static_cast<uint32_t>(x), static_cast<uint32_t>(y), true, ctx.u_enemy_at_war_only, false, true, false, ctx.u_enemy_reach, &full_found)) != 0;
		const bool cached_hit = (e.flags & PathTileMemo::f_enemy_near_hit) != 0;
		if (cached_hit != full_hit || e.enemy_found != full_found)
			platform::fatal("path tile memo: enemy_near at (%d, %d) player %d got hit=%d found=%d, full hit=%d found=%d",
			                x, y, ctx.player, int32_t{cached_hit}, e.enemy_found, int32_t{full_hit}, full_found);
	}
	found = e.enemy_found;
	return (e.flags & PathTileMemo::f_enemy_near_hit) != 0;
}
inline bool tile_irrigable_ok(civ3::GameState& rules_state, TileEntry& e, Tile* t) {
	if (!(e.known & PathTileMemo::k_irrigable)) {
		e.known |= PathTileMemo::k_irrigable;
		const int32_t bonus = t->irrigation_bonus(rules_state);
		if (tile_has_city(e, t) || bonus != 0) e.flags |= PathTileMemo::f_irrigable_ok;
	}
	return (e.flags & PathTileMemo::f_irrigable_ok) != 0;
}
inline int32_t tile_ai_defence(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y, Tile* t, int32_t player) {
	if (!(e.known & PathTileMemo::k_ai_defence)) {
		e.known |= PathTileMemo::k_ai_defence;
		e.ai_defence = static_cast<int32_t>(static_cast<uint32_t>(t->defence_bonus(rules_state)) +
		                                    static_cast<uint32_t>(civ3::map::building_defence_bonus_at(rules_state, x, y, player)));
	}
	return e.ai_defence;
}
inline int32_t tile_ai_crowd(civ3::GameState& rules_state, TileEntry& e, int32_t x, int32_t y, int32_t unit_type) {
	if (!(e.known & PathTileMemo::k_ai_crowd)) {
		e.known |= PathTileMemo::k_ai_crowd;
		e.ai_crowd = civ3::map::count_units_at(rules_state, x, y, of_type, unit_type, -1, -1) / 4;
	}
	return e.ai_crowd;
}

// Populates the surface fields every passable land tile needs on first entry
// into step pricing, so subsequent visits read them directly with no calls.
void fill_surface(civ3::GameState& rules_state, TileEntry& e, Tile* t) {
	tile_territory(e, t);
	tile_rivers(e, t);
	tile_is_water(e, t);
	tile_has_railroad(rules_state, e, t);
	tile_has_road(rules_state, e, t);
	tile_has_barricade(e, t);
	e.known |= PathTileMemo::k_surface;
}

// Unit::can_pass_between with transport == false, using search-invariant unit
// properties and the per-tile memo. When transport is false, a land unit on a
// water tile always fails without needing select_transport (which is read-only
// when ask == false).
inline bool can_pass_step(civ3::GameState& rules_state, const SearchContext& ctx, PathTileMemo& memo, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Tile* here, Tile* there, TileEntry& fe, TileEntry& te) {
	if (tile_city_owner(rules_state, te, to_x, to_y) == ctx.u_owner) return true;
	if (ctx.u_class == UnitType::air) return true;
	if (ctx.u_class == UnitType::sea) {
		const bool here_water = tile_is_water(fe, here);
		const bool there_water = tile_is_water(te, there);
		if (here_water && there_water) {
			const auto n = ctx.map->neighbor_index(x, y, to_x, to_y, 9);
			if (n == 2 || n == 4 || n == 6 || n == 8) {
				int32_t dx{}, dy{};
				const auto corner_water = [&](int32_t k) {
					civ3::map::neighbor_offset(k % 8 + 1, &dx, &dy);
					const int32_t cx = ctx.map->wrap_x(x + dx);
					const int32_t cy = ctx.map->wrap_y(y + dy);
					if (!ctx.map->in_bounds(cx, cy)) return false;
					const uint32_t ci = static_cast<uint32_t>(ctx.map->tile_index(cx, cy));
					return tile_is_water(memo.at(ci, cx, cy), ctx.map->tile(rules_state, static_cast<int32_t>(ci)));
				};
				if (!corner_water(n + 6) && !corner_water(n)) return false;
			}
		}
		if (!there_water) return false;
		return !ctx.terrain_impassable(rules_state, tile_terrain(te, there));
	}
	if (tile_is_water(te, there)) return false;
	if (!ctx.terrain_impassable(rules_state, tile_terrain(te, there))) return true;
	return tile_has_road(rules_state, te, there) && tile_has_road(rules_state, fe, here);
}

int32_t movement_cost_in_search(civ3::GameState& rules_state, SearchContext& ctx, PathTileMemo& memo, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t from, Tile* here, Tile* there, TileEntry& fe, TileEntry& te, int32_t direction, PathStep* steps) {
	const auto on_map = [&](int32_t px, int32_t py) {
		return px >= 0 && px < ctx.map_width && py >= 0 && py < ctx.map_height;
	};
	if (!on_map(to_x, to_y) || !on_map(x, y)) return -1;
	if (direction > 8 || direction < 1) return -1;
	if (direction == 8) direction = 0;
	const int32_t dx = span(x, to_x, ctx.map_width, ctx.wraps_x);
	const int32_t dy = span(y, to_y, ctx.map_height, ctx.wraps_y);
	if (static_cast<int32_t>(static_cast<uint32_t>(dx) + static_cast<uint32_t>(dy)) / 2 != 1) return -1;
	const int32_t player = ctx.player;
	const uint32_t flags = ctx.flags;
	const int32_t rate = ctx.rate;
	Unit* u = ctx.u;
	const auto explored_tile = [&](Tile* t) { return (t->explored & ctx.player_bit) != 0; };
	const auto seen_tile = [&](Tile* t) {
		return ((t->visible[0] | t->visible[1] | t->visible[2] | t->visible_by_recon) & ctx.player_bit) != 0;
	};

	if (ctx.rules) {
		if (u) {
			if (!(fe.known & PathTileMemo::k_can_leave)) {
				fe.known |= PathTileMemo::k_can_leave;
				bool ok = true;
				if (!ctx.by_sight) {
					const int32_t h = tile_holder(rules_state, fe, x, y, player);
					if (h >= 0 && h != player) {
						if (!(flags & PathFlag::may_attack) || !ctx.unit_enemy_of(rules_state, h, false) || ctx.u_attack == 0 ||
						    tile_defenders_player(rules_state, fe, x, y, here, player))
							ok = false;
					}
				} else if (seen_tile(here)) {
					const int32_t h = tile_holder(rules_state, fe, x, y, player);
					if (h >= 0 && h != player) ok = false;
				} else if (explored_tile(here)) {
					const int32_t city = tile_city_owner(rules_state, fe, x, y);
					if (city >= 0 && city != player) ok = false;
					else {
						const int32_t building = tile_building_owner(rules_state, fe, x, y);
						if ((building >= 0 && building != player) || tile_has_camp(fe, here, player)) ok = false;
					}
				}
				if (ok) fe.flags |= PathTileMemo::f_can_leave_ok;
			}
			if (!(fe.flags & PathTileMemo::f_can_leave_ok)) return -1;

			if (flags & PathFlag::unknown_capped) {
				const bool safe = ctx.unit_safe_at_sea(rules_state) && ctx.unit_safe_in_ocean(rules_state);
				if (safe && !explored_tile(there)) {
					int32_t most = (steps + from)->moves_left();
					if (rate < most) most = rate;
					const int32_t held = tile_territory(te, there);
					if (tile_has_barricade(te, there) && held != player && !has_passage(rules_state, player, held)) {
						if (ctx.u_moves_left * rate > most) return ctx.u_moves_left * rate;
					}
					return most;
				}
			}
		}
		if (ctx.roads) return tile_has_road_for(rules_state, te, there, player) ? 0 : -1;
		if (ctx.player_is_human || (flags & PathFlag::sea_trade)) {
			if (!explored_tile(here) || !explored_tile(there)) return -1;
		}
		if (flags & PathFlag::no_war_units) {
			if (!(te.known & PathTileMemo::k_no_war_units)) {
				te.known |= PathTileMemo::k_no_war_units;
				const int32_t o = civ3::map::combat_occupier_at(rules_state, to_x, to_y, player, false);
				if (!(o >= 0 && at_war(rules_state, player, o))) te.flags |= PathTileMemo::f_no_war_units_ok;
			}
			if (!(te.flags & PathTileMemo::f_no_war_units_ok)) return -1;
		}
	}

	if (u) {
		if (ctx.u_checks_enemies && !tile_defenders_any(rules_state, te, to_x, to_y, there)) {
			int32_t to_found{};
			if (tile_enemy_near(rules_state, ctx, te, to_x, to_y, to_found)) {
				if (!(flags & PathFlag::away_from_enemies)) return -1;
				int32_t from_found{};
				if (!tile_enemy_near(rules_state, ctx, fe, x, y, from_found)) return -1;
				if (ring(to_found) <= ring(from_found)) return -1;
			}
		}
		if (!(te.known & PathTileMemo::k_can_enter_holder)) {
			te.known |= PathTileMemo::k_can_enter_holder;
			int32_t h = -1;
			if (ctx.by_sight) {
				if (seen_tile(there)) {
					h = tile_holder(rules_state, te, to_x, to_y, player);
				} else if (explored_tile(there)) {
					h = tile_city_owner(rules_state, te, to_x, to_y);
					if (h == -1) h = tile_building_owner(rules_state, te, to_x, to_y);
					if (h == -1 && tile_has_camp(te, there, player)) h = 0;
				}
			} else {
				h = tile_holder(rules_state, te, to_x, to_y, player);
			}
			bool ok = true;
			if (h >= 0 && h != player) {
				if (!(flags & PathFlag::may_attack)) ok = false;
				else if (ctx.by_sight ? !at_war(rules_state, player, h) : !ctx.unit_enemy_of(rules_state, h, true)) ok = false;
				else if (ctx.u_attack == 0) ok = false;
			}
			if (ok) te.flags |= PathTileMemo::f_can_enter_holder_ok;
		}
		if (!(te.flags & PathTileMemo::f_can_enter_holder_ok)) return -1;
		if (!can_pass_step(rules_state, ctx, memo, x, y, to_x, to_y, here, there, fe, te)) return -1;
	}

	if (!(fe.known & PathTileMemo::k_surface)) fill_surface(rules_state, fe, here);
	if (!(te.known & PathTileMemo::k_surface)) fill_surface(rules_state, te, there);
	const int32_t held_here = static_cast<int32_t>(fe.territory);
	const int32_t held_there = static_cast<int32_t>(te.territory);
	const auto foreign = [&](int32_t o) { return o > 0 && o != player && !has_passage(rules_state, player, o); };
	if (ctx.rules) {
		if ((flags & PathFlag::own_ground) && !foreign(held_here) && foreign(held_there)) return -1;
		if ((flags & PathFlag::no_war_ground) && !(held_here > 0 && at_war(rules_state, player, held_here)) && held_there > 0 &&
		    at_war(rules_state, player, held_there))
			return -1;
		if (flags & PathFlag::irrigable) {
			if (!tile_irrigable_ok(rules_state, te, there)) return -1;
		}
		if (flags & PathFlag::sea_trade) {
			if (held_there > 0 && at_war(rules_state, player, held_there)) return -1;
			if (!((fe.flags & PathTileMemo::f_is_water) || tile_has_city(fe, here)) ||
			    !((te.flags & PathTileMemo::f_is_water) || tile_has_city(te, there)))
				return -1;
			const int32_t th = tile_terrain(fe, here), tt = tile_terrain(te, there);
			if (th == Tile::sea || tt == Tile::sea) {
				if (!ctx.player_can_sea_trade(rules_state)) return -1;
			}
			if (th == Tile::ocean || tt == Tile::ocean) {
				if (!ctx.player_can_ocean_trade(rules_state)) return -1;
			}
		}
		if (flags & PathFlag::liked_ground) {
			const auto liked = [&](int32_t o) { return o > 0 && o != player && relation_18(rules_state, player, o) > 0; };
			if (!liked(held_here) && liked(held_there)) return -1;
		}
	}

	const auto along = [&](bool connected) {
		if (!connected) return false;
		if ((1u << direction) & static_cast<uint32_t>(fe.rivers) & 0xFF) {
			if (!ctx.player_knows_bridges(rules_state)) return false;
		}
		return !foreign(held_here) && !foreign(held_there);
	};
	const bool here_water = (fe.flags & PathTileMemo::f_is_water) != 0;
	const bool there_water = (te.flags & PathTileMemo::f_is_water) != 0;
	int32_t cost;
	if (there_water || here_water) {
		if (!u) cost = tile_move_cost(rules_state, te, there) * rate;
		else if (ctx.u_all_terrain_as_roads) cost = 1;
		else if (ctx.u_class == UnitType::sea && !there_water) cost = rate;
		else if (ctx.u_class == UnitType::air || ctx.ignores_terrain(rules_state, tile_terrain(te, there))) cost = rate;
		else cost = tile_move_cost(rules_state, te, there) * rate;
	} else if (along((fe.flags & PathTileMemo::f_has_railroad) && (te.flags & PathTileMemo::f_has_railroad))) {
		cost = 0;
	} else if (along((fe.flags & PathTileMemo::f_has_road) && (te.flags & PathTileMemo::f_has_road))) {
		cost = 1;
	} else {
		if (!u) cost = tile_move_cost(rules_state, te, there) * rate;
		else if (ctx.u_all_terrain_as_roads) cost = 1;
		else if (ctx.u_class == UnitType::air || ctx.ignores_terrain(rules_state, tile_terrain(te, there))) cost = rate;
		else cost = tile_move_cost(rules_state, te, there) * rate;
	}
	if ((te.flags & PathTileMemo::f_has_barricade) && u && held_there != player && !has_passage(rules_state, player, held_there))
		cost = ctx.u_moves_left * rate;

	if (!ctx.rules || !u || !steps) return cost;
	const int32_t left = (steps + from)->moves_left();
	if (ctx.u_sinks_at_sea && tile_terrain(te, there) == Tile::sea && !ctx.unit_safe_at_sea(rules_state) && left <= cost)
		return -1;
	if (ctx.u_sinks_in_ocean && tile_terrain(te, there) == Tile::ocean && !ctx.unit_safe_in_ocean(rules_state) && left <= cost)
		return -1;
	return cost < left ? cost : left;
}

// Cold deterministic-mode cross-checks for set_unit_path's per-tile step values
// and frontier insertion point, kept out of the hot loop's register allocation.
void check_step_total(civ3::GameState& rules_state, Tile* here_tile, Tile* t, int32_t nx, int32_t ny, int32_t there, int32_t to, int32_t direction, Unit* u, int32_t player, uint32_t flags, bool roads, int32_t cost, uint32_t at_cost, uint32_t total, int32_t held) {
	const int32_t full_held = static_cast<int32_t>(t->get_territory());
	const int32_t full_ground = full_held == player ? 1 : full_held == 0 || has_passage(rules_state, player, full_held) ? 2 : 3;
	const bool full_ai = !is_human(rules_state, player);
	const int32_t full_crowd = full_ai && u && (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & offence)
		                           ? civ3::map::count_units_at(rules_state, nx, ny, of_type, u->type, -1, -1) / 4
		                           : 0;
	int32_t full_exposed = 0;
	if (full_ai && !(flags & PathFlag::by_terrain) && !roads) {
		int32_t river = 0;
		if (there == to) {
			const int32_t bit = direction != 8 ? direction : 0;
			if ((1u << bit) & static_cast<uint32_t>(here_tile->get_rivers()) & 0xFF)
				river = static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.rules.river_defence_bonus));
		}
		const int32_t buildings = civ3::map::building_defence_bonus_at(rules_state, nx, ny, player);
		const int32_t lack = static_cast<int32_t>(static_cast<uint32_t>(river) -
		                                          static_cast<uint32_t>(t->defence_bonus(rules_state)) -
		                                          static_cast<uint32_t>(buildings) + 100) / 5;
		full_exposed = lack < 0 ? 0 : lack > 40 ? 40 : lack;
	}
	const uint32_t full_terrain = (flags & PathFlag::by_terrain) ? static_cast<uint32_t>(t->movement_cost(rules_state)) : 0;
	const uint32_t full_total = (static_cast<uint32_t>(cost) << 16) + at_cost + full_terrain + static_cast<uint32_t>(full_exposed) +
	                            static_cast<uint32_t>(full_crowd) + static_cast<uint32_t>(full_ground);
	if (total != full_total || held != full_held)
		platform::fatal("path search memo: step total at (%d, %d) got %#x (held %d), full %#x (held %d)",
		                nx, ny, total, held, full_total, full_held);
}

void check_frontier_before(const PathStep* frontier, uint32_t estimate, uint32_t before) {
	uint32_t full_before = 0;
	for (uint32_t j = frontier[0].next; j && estimate >= frontier[j].estimate; j = frontier[j].next)
		full_before = j;
	if (before != full_before)
		platform::fatal("path search frontier index: estimate %#x gave before=%u, full=%u",
		                estimate, before, full_before);
}

} // namespace

int32_t civ3::TradeNet::movement_cost(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit* u, int32_t player, uint32_t flags, int32_t direction, PathStep* steps) {
	TradeNet* net = this;
	const bool rules = !(flags & trade_net::PathFlag::terrain_only);
	const auto half = static_cast<uint32_t>(net->map_width / 2);
	const auto from = static_cast<int32_t>(half * static_cast<uint32_t>(y) + static_cast<uint32_t>(x / 2));
	const auto to = static_cast<int32_t>(half * static_cast<uint32_t>(to_y) + static_cast<uint32_t>(to_x / 2));
	Map* map = &rules_state.scenario.map;
	const auto on_map = [&](int32_t px, int32_t py) { return px >= 0 && px < map->width && py >= 0 && py < map->height; };
	if (!on_map(to_x, to_y) || !on_map(x, y)) return -1;
	if (direction > 8 || direction < 1) return -1;
	if (direction == 8) direction = 0;
	const int32_t dx = map->distance_x(x, to_x), dy = map->distance_y(y, to_y);
	if (static_cast<int32_t>(static_cast<uint32_t>(dx) + static_cast<uint32_t>(dy)) / 2 != 1) return -1;
	Tile* here = map->tile(rules_state, from), *there = map->tile(rules_state, to);
	const auto rate = static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.rules.road_movement_rate));
	const auto step_of = [&](int32_t i) { return (steps + i); };
	// Whether a human player's unit acts as the player sees it: one not
	// automated.
	const auto by_sight = [&] { return is_human(rules_state, u->owner) && !u->automated; };
	const auto attack = [&] { return u->attack_strength(rules_state); };

	if (rules) {
		if (u) {
			// Whether it may leave its tile: one held by another player
			// it can only fight its way out of.
			if (!by_sight()) {
				const int32_t h = map::holder_at(rules_state, x, y, player, true);
				if (h >= 0 && h != player) {
					if (!(flags & trade_net::PathFlag::may_attack) || !enemy_of(rules_state, u, h, false) || attack() == 0) return -1;
					if (map::count_units_at(rules_state, x, y, defenders, player, (here->is_water() != 0), -1) > 0) return -1;
				}
			} else if (in_sight(rules_state, map, player, x, y)) {
				const int32_t h = map::holder_at(rules_state, x, y, player, true);
				if (h >= 0 && h != player) return -1;
			} else if (explored(rules_state, map, player, x, y)) {
				const int32_t city = map::city_owner_at(rules_state, x, y);
				if (city >= 0 && city != player) return -1;
				const int32_t building = map::building_owner_at(rules_state, x, y);
				if (building >= 0 && building != player) return -1;
				if (here->has_camp(static_cast<uint32_t>(player))) return -1;
			}
			// A unit that cannot sink at sea steps onto a tile the player
			// has not explored for a move at most (or the moves it has
			// left at the start, if fewer), or onto a barricade there of a
			// player it has no right of passage from for its moves left
			// this turn, if more.
			if (flags & trade_net::PathFlag::unknown_capped) {
				const int32_t owner = u->owner;
				const bool safe = (!ability(rules_state, u, UnitType::sinks_at_sea) || knows(rules_state, owner, sea_trade_tech) || safe_at_sea(rules_state, owner)) &&
				                  (!ability(rules_state, u, UnitType::sinks_in_ocean) || knows(rules_state, owner, ocean_trade_tech));
				if (safe && !explored(rules_state, map, player, to_x, to_y)) {
					int32_t most = step_of(from)->moves_left();
					if (rate < most) most = rate;
					const int32_t held = static_cast<int32_t>(there->get_territory());
					if (there->has_barricade(0) && static_cast<int32_t>(there->get_territory()) != player && !has_passage(rules_state, player, held)) {
						if (inlined_moves_left(rules_state, u) * rate > most) return inlined_moves_left(rules_state, u) * rate;
					}
					return most;
				}
			}
		}
		if (flags & trade_net::PathFlag::roads_only) return there->has_road_for(rules_state, static_cast<uint8_t>(player)) ? 0 : -1;
		if (is_human(rules_state, player) || (flags & trade_net::PathFlag::sea_trade)) {
			if (!explored(rules_state, map, player, x, y) || !explored(rules_state, map, player, to_x, to_y)) return -1;
		}
		if (flags & trade_net::PathFlag::no_war_units) {
			const int32_t o = map::combat_occupier_at(rules_state, to_x, to_y, player, false);
			if (o >= 0 && at_war(rules_state, player, o)) return -1;
		}
	}

	if (u) {
		// Units that cannot defend themselves keep away from the enemies
		// they fear: those near the destination, unless the step leaves
		// them no nearer to it [what the original means to compare: its
		// rings are all 0, so no such step is allowed].
		if (rules && !(flags & trade_net::PathFlag::near_enemies) && u->defence_strength(rules_state) == 0 &&
		    (!is_human(rules_state, u->owner) || u->automated || u->state == Unit::explore) &&
		    map::count_units_at(rules_state, to_x, to_y, defenders, -1, (there->is_water() != 0), -1) == 0) {
			const int32_t reach = (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & terraform) ? worker_neighbours : neighbours;
			int32_t to_found{};
			int32_t from_found{};
			if (enemy_near(rules_state, u, player, to_x, to_y, reach, &to_found)) {
				if (!(flags & trade_net::PathFlag::away_from_enemies)) return -1;
				if (!enemy_near(rules_state, u, player, x, y, reach, &from_found)) return -1;
				const int32_t ring_from = ring(from_found);
				if (ring(to_found) <= ring_from) return -1;
			}
		}
		// Whether it may enter the destination: one held by another
		// player only to attack, a human's unit as its owner sees the tile
		// and only a player it is at war with.
		int32_t h = -1;
		const bool sees = by_sight();
		if (sees) {
			if (in_sight(rules_state, map, player, to_x, to_y)) {
				h = map::holder_at(rules_state, to_x, to_y, player, true);
			} else if (explored(rules_state, map, player, to_x, to_y)) {
				h = map::city_owner_at(rules_state, to_x, to_y);
				if (h == -1) h = map::building_owner_at(rules_state, to_x, to_y);
				if (h == -1 && there->has_camp(static_cast<uint32_t>(player))) h = 0;
			}
		} else {
			h = map::holder_at(rules_state, to_x, to_y, player, true);
		}
		if (h >= 0 && h != player) {
			if (!(flags & trade_net::PathFlag::may_attack)) return -1;
			if (sees ? !at_war(rules_state, player, h) : !enemy_of(rules_state, u, h, true)) return -1;
			if (attack() == 0) return -1;
		}
		if (u->can_pass_between(rules_state, x, y, to_x, to_y, false) != 0) return -1;
	}

	const int32_t held_here = static_cast<int32_t>(here->get_territory()), held_there = static_cast<int32_t>(there->get_territory());
	// Another player's territory that the player has no right of passage
	// into.
	const auto foreign = [&](int32_t o) { return o > 0 && o != player && !has_passage(rules_state, player, o); };
	if (rules) {
		if ((flags & trade_net::PathFlag::own_ground) && !foreign(held_here) && foreign(held_there)) return -1;
		if ((flags & trade_net::PathFlag::no_war_ground) && !(held_here > 0 && at_war(rules_state, player, held_here)) && held_there > 0 &&
		    at_war(rules_state, player, held_there))
			return -1;
		if (flags & trade_net::PathFlag::irrigable) {
			const int32_t bonus = there->irrigation_bonus(rules_state);
			if (!there->has_city() && bonus == 0) return -1;
		}
		if (flags & trade_net::PathFlag::sea_trade) {
			// Trade by sea: from water or a city to water or a city, the
			// sea with its tech or a wonder of safe sea travel, the ocean
			// with its tech, and not into the waters of an enemy.
			if (held_there > 0 && at_war(rules_state, player, held_there)) return -1;
			const auto port = [&](Tile* t) { return (t->is_water() != 0) || t->has_city(); };
			if (!port(here) || !port(there)) return -1;
			if (here->terrain_type() == Tile::sea || there->terrain_type() == Tile::sea) {
				if (!knows(rules_state, player, sea_trade_tech) && !safe_at_sea(rules_state, player)) return -1;
			}
			if (here->terrain_type() == Tile::ocean || there->terrain_type() == Tile::ocean) {
				if (!knows(rules_state, player, ocean_trade_tech)) return -1;
			}
		}
		if (flags & trade_net::PathFlag::liked_ground) {
			const auto liked = [&](int32_t o) { return o > 0 && o != player && relation_18(rules_state, player, o) > 0; };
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
		if ((1u << direction) & static_cast<uint32_t>(here->get_rivers()) & 0xFF) {
			if (!knows(rules_state, player, bridges)) return false;
		}
		return !foreign(held_here) && !foreign(held_there);
	};
	const auto terrain_cost = [&] { return there->movement_cost(rules_state) * rate; };
	const auto unit_cost = [&](bool by_sea) {
		if (!u) return terrain_cost();
		if (ability(rules_state, u, UnitType::all_terrain_as_roads)) return 1;
		const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
		if (by_sea && cls == UnitType::sea && !(map->tile_at(rules_state, to_x, to_y)->is_water() != 0)) return rate;
		if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::air) return rate;
		if (u->ignores_movement_cost(rules_state, there->terrain_type())) return rate;
		return terrain_cost();
	};
	int32_t cost;
	if ((map->tile_at(rules_state, to_x, to_y)->is_water() != 0) || (map->tile_at(rules_state, x, y)->is_water() != 0)) cost = unit_cost(true);
	else if (along(here->has_railroad(rules_state, 0) && there->has_railroad(rules_state, 0))) cost = 0;
	else if (along(here->has_road(rules_state, 0) && there->has_road(rules_state, 0))) cost = 1;
	else cost = unit_cost(false);
	// Into a barricade of a player it has no right of passage from, all its
	// moves left.
	if (held_there != player && !has_passage(rules_state, player, held_there) && u && there->has_barricade(0))
		cost = inlined_moves_left(rules_state, u) * rate;

	if (!rules || !u || !steps) return cost;
	// Onto a sea or ocean it may sink in, only with more moves left than
	// the step costs; and never more than the moves left.
	const int32_t left = step_of(from)->moves_left();
	const int32_t owner = u->owner;
	if (there->terrain_type() == Tile::sea && ability(rules_state, u, UnitType::sinks_at_sea) && !knows(rules_state, owner, sea_trade_tech) &&
	    !safe_at_sea(rules_state, owner) && left <= cost)
		return -1;
	if (there->terrain_type() == Tile::ocean && ability(rules_state, u, UnitType::sinks_in_ocean) && !knows(rules_state, owner, ocean_trade_tech) && left <= cost)
		return -1;
	return cost < left ? cost : left;
}

// The search is Dijkstra's over the tiles, with a frontier ordered by the
// cost so far and the distance left: steps[t] holds what it knows of tile
// t, and frontier[1..] the tiles to explore, a list from frontier[0].next
// whose free records start at the count (and run on to unused ones). A
// tile's link is its frontier item's previous, so that an item can be taken
// out when a cheaper way to the tile turns up.
int32_t civ3::TradeNet::set_unit_path(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit* u, int32_t player, uint32_t flags, int32_t* length) {
	TradeNet* net = this;
	int32_t dx{};
	int32_t dy{};
	const auto index = [&](int32_t px, int32_t py) {
		return static_cast<int32_t>(static_cast<uint32_t>(net->map_width / 2) * static_cast<uint32_t>(py) +
		                            static_cast<uint32_t>(px / 2));
	};
	const int32_t from = index(x, y), to = index(to_x, to_y);
	if (length) (*length) = 0xFFFFFFFFu;
	if (x == to_x && y == to_y) {
		if (length) (*length) = 0;
		return 0;
	}
	Map* map = &rules_state.scenario.map;
	const int32_t rate = static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.rules.road_movement_rate));
	const auto tile = [&](int32_t i) { return map->tile(rules_state, i); };
	// A unit that sinks there goes nowhere onto the sea or the ocean
	// without the tech or the wonder that make it safe.
	if (u && to_x >= 0 && to_x < map->width && to_y >= 0 && to_y < map->height) {
		const int32_t owner = u->owner;
		if (tile(to)->terrain_type() == Tile::sea && u->has_ability(rules_state, UnitType::sinks_at_sea) &&
		    !civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, sea_trade_tech) &&
		    civ3::player(rules_state, owner)->count_wonders_with_flag(rules_state, uint32_t{Building::safe_sea_travel}, nullptr) == 0)
			return 0;
		if (tile(to)->terrain_type() == Tile::ocean && u->has_ability(rules_state, UnitType::sinks_in_ocean) &&
		    !civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, ocean_trade_tech))
			return 0;
	}
	const bool roads = flags & trade_net::PathFlag::roads_only;
	int16_t city = 0;
	if (roads) {
		if (!tile(from)->has_road_for(rules_state, static_cast<uint8_t>(player))) return 0;
		city = static_cast<int16_t>(map::city_at(rules_state, x, y)->id);
	}
	// A sea unit that does not take all terrain as roads estimates the
	// distance left in moves, the others in tiles (by railroad) or in move
	// points.
	const bool at_sea = u && civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea &&
	                    !u->has_ability(rules_state, UnitType::all_terrain_as_roads);

	const bool kept = flags & trade_net::PathFlag::keep_arrays;
	PathStep* steps_at = kept ? net->kept_steps : net->steps;
	PathStep* frontier_at = kept ? net->kept_frontier : net->frontier;
	int32_t& free = kept ? net->kept_count : net->count;
	const auto step = [&](uint32_t i) { return (steps_at + static_cast<int32_t>(i)); };
	const auto item = [&](uint32_t i) {
		return frontier_at + static_cast<int32_t>(i);
	};
	const auto copy = [](PathStep* dst, PathStep* src) {
		dst->flags = src->flags;
		dst->cost = src->cost;
		dst->estimate = src->estimate;
	};
	if (!kept || net->key_x != x || net->key_y != y || net->key_unit != u || net->key_player != player ||
	    ((net->key_flags ^ flags) & ~uint32_t{trade_net::PathFlag::new_path})) {
		if (kept) {
			net->key_x = x;
			net->key_unit = u;
			net->key_y = y;
			net->key_player = player;
			net->key_flags = flags;
		}
		// Both arrays cleared, and the start the frontier's one item.
		const uint32_t bytes = static_cast<uint32_t>(map->tile_count) * static_cast<uint32_t>(sizeof(PathStep));
		std::memset(civ3::raw_bytes(steps_at), 0, bytes);
		std::memset(civ3::raw_bytes(frontier_at), 0, bytes);
		PathStep* head = item(0), *start = item(1);
		head->next = 1;
		start->flags = PathStep::in_frontier;
		start->cost = 0;
		start->estimate = 0;
		if (u) {
			int32_t moves = inlined_moves_left(rules_state, u);
			if (moves == 0) moves = u->max_move_points(rules_state);
			start->flags = (start->flags & 0xFF00FFFFu) | (static_cast<uint32_t>(moves) & 0xFF) << PathStep::moves_shift;
		}
		start->link = static_cast<uint16_t>(from);
		start->next = 0;
		PathStep* first = step(static_cast<uint32_t>(from));
		copy(first, start);
		first->link = 0;
		free = 2;
	}

	// A goal whose step is outside the array, as a unit's cleared go-to
	// (-1, -1) gives, is never reached; the original reads out-of-bounds
	// heap memory there.
	const bool goal_in = static_cast<uint32_t>(to) < static_cast<uint32_t>(map->tile_count);
	PathStep* head = item(0);
	const auto needs_expansion = [&] {
		return (roads || !goal_in || !(step(static_cast<uint32_t>(to))->flags & PathStep::reached)) && head->next;
	};
	if (needs_expansion()) {
		// The search's enemy scans and per-tile queries remembered while it
		// explores, which changes nothing they read; they end before the unit's
		// path is written. Deferred until the first expansion so kept-search
		// hits avoid constructing the search context or rebuilding the frontier
		// index.
		players::EnemyScanMemo::Scope remembered_scans;
		const players::MemoMode memo_mode = players::scan_memo_mode();
		PathTileMemoScope tile_memo_scope(memo_mode != players::MemoMode::off);
		PathTileMemo* tile_memo = tile_memo_scope.get();
		std::optional<SearchContext> search_ctx;
		if (tile_memo) search_ctx.emplace(rules_state, net, u, player, flags, memo_mode == players::MemoMode::check);
		FrontierIndex* frontier_index = (!roads && tile_memo) ? &tile_memo->frontier_index : nullptr;
		if (frontier_index) frontier_index->rebuild(frontier_at);
		const int32_t map_width = map->width, map_height = map->height;
		const bool wraps_x = (map->wrap_flags & Map::wraps_x) != 0, wraps_y = (map->wrap_flags & Map::wraps_y) != 0;
		const int32_t half = net->map_width / 2;
		do {
			// The frontier's first item, the cheapest, reached.
			const uint32_t k = head->next;
			PathStep* current = item(k);
			const uint32_t here = current->link;
			if (half == 0) civ3::divide_error("TradeNet::set_unit_path");
			const int32_t cy = static_cast<int32_t>(here) / half;
			const int32_t cx = (cy & 1) + static_cast<int32_t>(here) % half * 2;
			PathStep* at = step(here);
			at->flags |= PathStep::reached;
			if (frontier_index) frontier_index->on_remove(frontier_at, k, 0, current->estimate);
			if (current->next) step(item(current->next)->link)->link = 0;
			head->next = current->next;
			current->next = static_cast<uint16_t>(free);
			free = static_cast<int32_t>(k);
			Tile* here_tile = tile(static_cast<int32_t>(here));
			if (roads) here_tile->connected_city[player] = city;
			TileEntry* from_entry = tile_memo ? &tile_memo->at(here, cx, cy) : nullptr;

			for (int32_t n = 1; n < 9; ++n) {
				const int32_t direction = path_explore_order.get()[n];
				if (memo_mode == players::MemoMode::check) {
					map::neighbor_offset(direction, &dx, &dy);
					if (dx != dir_dx[direction] || dy != dir_dy[direction])
						platform::fatal("path search direction table: dir %d got (%d, %d), full (%d, %d)",
						                direction, int32_t{dir_dx[direction]}, int32_t{dir_dy[direction]}, dx, dy);
				}
				const int32_t nx = civ3::map::wrap_coord(cx + dir_dx[direction], map_width, wraps_x);
				const int32_t ny = civ3::map::wrap_coord(cy + dir_dy[direction], map_height, wraps_y);
				if (nx < 0 || nx >= map_width || ny < 0 || ny >= map_height) continue;
				const int32_t there = index(nx, ny);
				PathStep* next = step(static_cast<uint32_t>(there));
				if (next->flags & PathStep::reached) continue;
				if (roads && (next->flags & PathStep::in_frontier)) continue;
				Tile* t = tile(there);
				TileEntry* to_entry = tile_memo ? &tile_memo->at(static_cast<uint32_t>(there), nx, ny) : nullptr;
				int32_t cost;
				if (search_ctx) {
					cost = movement_cost_in_search(rules_state, *search_ctx, *tile_memo, cx, cy, nx, ny, static_cast<int32_t>(here), here_tile, t, *from_entry, *to_entry, direction, static_cast<PathStep*>(steps_at));
					if (memo_mode == players::MemoMode::check) {
						const int32_t full = net->movement_cost(rules_state, cx, cy, nx, ny, u, player, flags, direction, static_cast<PathStep*>(steps_at));
						if (cost != full)
							platform::fatal("path search memo: step (%d, %d)->(%d, %d) dir %d player %d flags %#x got %d, full %d",
							                cx, cy, nx, ny, direction, player, flags, cost, full);
					}
				} else {
					cost = net->movement_cost(rules_state, cx, cy, nx, ny, u, player, flags, direction, static_cast<PathStep*>(steps_at));
				}
				if (cost < 0) continue;
				int32_t moves = 0;
				if (u) {
					moves = static_cast<int32_t>(at->moves_left()) - cost;
					if (moves == 0) {
						moves = search_ctx ? search_ctx->u_max_moves : u->max_move_points(rules_state);
						if (memo_mode == players::MemoMode::check && search_ctx) {
							const int32_t full_max = u->max_move_points(rules_state);
							if (moves != full_max)
								platform::fatal("path search memo: max_move_points got %d, full %d", moves, full_max);
						}
					}
				}
				const int32_t held = to_entry ? tile_territory(*to_entry, t) : static_cast<int32_t>(t->get_territory());
				// Its own territory first, then no one's and its partners',
				// then the others'.
				const int32_t ground = held == player ? 1 : held == 0 || has_passage(rules_state, player, held) ? 2 : 3;
				// An AI's offensive units keep a quarter of a tile's units of
				// their type apart, and its units prefer tiles they defend
				// better: a fifth of what their defence lacks of 100, 40 at
				// most.
				const bool ai = search_ctx ? search_ctx->ai : !is_human(rules_state, player);
				int32_t crowd = 0;
				if (search_ctx ? search_ctx->u_is_offence : (ai && u && (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & offence)))
					crowd = to_entry ? tile_ai_crowd(rules_state, *to_entry, nx, ny, u->type)
					                 : map::count_units_at(rules_state, nx, ny, of_type, u->type, -1, -1) / 4;
				int32_t exposed = 0;
				if (ai && !(flags & trade_net::PathFlag::by_terrain) && !roads) {
					int32_t river = 0;
					if (there == to) {
						const int32_t bit = direction != 8 ? direction : 0;
						const uint8_t rivers_here = from_entry ? tile_rivers(*from_entry, here_tile) : here_tile->get_rivers();
						if ((1u << bit) & static_cast<uint32_t>(rivers_here) & 0xFF)
							river = static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.rules.river_defence_bonus));
					}
					const int32_t def = to_entry ? tile_ai_defence(rules_state, *to_entry, nx, ny, t, player)
					                             : static_cast<int32_t>(static_cast<uint32_t>(t->defence_bonus(rules_state)) +
					                                                    static_cast<uint32_t>(map::building_defence_bonus_at(rules_state, nx, ny, player)));
					const int32_t lack = static_cast<int32_t>(static_cast<uint32_t>(river) - static_cast<uint32_t>(def) + 100) / 5;
					exposed = lack < 0 ? 0 : lack > 40 ? 40 : lack;
				}
				const uint32_t terrain = (flags & trade_net::PathFlag::by_terrain)
					                         ? static_cast<uint32_t>(to_entry ? tile_move_cost(rules_state, *to_entry, t) : t->movement_cost(rules_state))
					                         : 0;
				const uint32_t total = (static_cast<uint32_t>(cost) << 16) + at->cost + terrain + static_cast<uint32_t>(exposed) +
				                       static_cast<uint32_t>(crowd) + static_cast<uint32_t>(ground);
				if (memo_mode == players::MemoMode::check && to_entry)
					check_step_total(rules_state, here_tile, t, nx, ny, there, to, direction, u, player, flags, roads, cost, at->cost, total, held);
				if ((next->flags & PathStep::in_frontier) && static_cast<int32_t>(total) >= static_cast<int32_t>(next->cost))
					continue;
				if (u) next->flags = (next->flags & 0xFF00FFFFu) | (static_cast<uint32_t>(moves) & 0xFF) << PathStep::moves_shift;
				next->cost = total;
				const uint32_t left = static_cast<uint32_t>(
					(span(nx, to_x, map_width, wraps_x) + span(ny, to_y, map_height, wraps_y)) / 2);
				const auto railroad = [&] {
					const bool has_rr = to_entry ? tile_has_railroad(rules_state, *to_entry, t) : (t->has_railroad(rules_state, 0) != 0);
					if (memo_mode == players::MemoMode::check && to_entry && has_rr != (t->has_railroad(rules_state, 0) != 0))
						platform::fatal("path search memo: railroad at (%d, %d) disagreed", nx, ny);
					return has_rr && !(held > 0 && held != player && !has_passage(rules_state, player, held));
				};
				next->estimate = at_sea ? (left * static_cast<uint32_t>(rate) << 16) + total : railroad() ? left + total
				                                                                                           : (left << 16) + total;
				next->flags = (next->flags & 0xF8FFFFFFu) |
				               (static_cast<uint32_t>(opposite[direction] - 1) & 7) << PathStep::back_shift;

				// Its frontier item: the one it has, taken out of the list, or
				// a free one.
				uint32_t i;
				if (next->flags & PathStep::in_frontier) {
					const uint32_t before_rm = next->link;
					i = item(before_rm)->next;
					if (frontier_index) frontier_index->on_remove(frontier_at, i, before_rm, item(i)->estimate);
					copy(item(i), next);
					const uint32_t after = item(i)->next;
					if (after) step(item(after)->link)->link = static_cast<uint16_t>(before_rm);
					item(before_rm)->next = static_cast<uint16_t>(after);
				} else {
					i = static_cast<uint32_t>(free);
					const uint16_t spare = item(i)->next;
					free = spare ? int32_t{spare} : static_cast<int32_t>(i + 1);
					next->flags |= PathStep::in_frontier;
					copy(item(i), next);
					item(i)->link = static_cast<uint16_t>(there);
				}
				// In the list: first for the roads' search, else in order of
				// the estimate.
				uint32_t before = 0;
				if (roads) {
					next->link = 0;
					step(item(head->next)->link)->link = static_cast<uint16_t>(i);
				} else {
					if (frontier_index) {
						before = frontier_index->find_before_and_insert(frontier_at, i, next->estimate);
						if (memo_mode == players::MemoMode::check)
							check_frontier_before(frontier_at, next->estimate, before);
					} else {
						for (uint32_t j = head->next; j && next->estimate >= item(j)->estimate; j = item(j)->next) before = j;
					}
					next->link = static_cast<uint16_t>(before);
					if (item(before)->next) step(item(item(before)->next)->link)->link = static_cast<uint16_t>(i);
				}
				item(i)->next = item(before)->next;
				item(before)->next = static_cast<uint16_t>(i);
			}
		} while (needs_expansion());
	}
	if (roads || !goal_in) return 0;
	PathStep* last = step(static_cast<uint32_t>(index(to_x, to_y)));
	if (!(last->flags & PathStep::reached)) return 0;
	if (length) (*length) = step(static_cast<uint32_t>(to))->cost >> 16;
	const auto back = [&](PathStep* s) {
		return (s->flags & PathStep::reached) ? static_cast<int32_t>(s->flags >> PathStep::back_shift & 7) + 1 : 0;
	};
	if (!u) return opposite[back(step(static_cast<uint32_t>(index(to_x, to_y))))];
	// The way back from the destination: the unit's path is the steps
	// after the first, which it gives.
	const bool write = flags & trade_net::PathFlag::new_path;
	if (write) u->path_length = 0;
	int32_t px = to_x, py = to_y;
	for (int32_t n = 1;; ++n) {
		const int32_t d = back(step(static_cast<uint32_t>(index(px, py))));
		map::neighbor_offset(d, &dx, &dy);
		px = civ3::map::wrap_coord(px + dx, map->width, map->wrap_flags & Map::wraps_x);
		py = civ3::map::wrap_coord(py + dy, map->height, map->wrap_flags & Map::wraps_y);
		if (px == x && py == y) return opposite[d];
		if (write) u->add_path_step(static_cast<int8_t>(opposite[d]));
		if (n > most_steps) return opposite[d];
	}
}

// The original moves the path a byte at a time, forwards.
void civ3::Unit::add_path_step(int8_t direction) {
	Unit* u = this;
	const int32_t n = u->path_length;
	if (n < static_cast<int32_t>(sizeof(Unit::path))) {
		u->path[n] = direction;
		u->path_length = n + 1;
		return;
	}
	for (uint32_t i = 0; i + 1 < sizeof(Unit::path); ++i) u->path[static_cast<int32_t>(i)] = u->path[static_cast<int32_t>(i + 1)];
	u->path[sizeof(Unit::path) - 1] = direction;
}

int32_t civ3::TradeNet::back_direction(int32_t x, int32_t y, uint8_t kept) {
	TradeNet* net = this;
	// Of the kept searches' steps or the others', the tile's where the search
	// reached it, else 0.
	PathStep* table = kept ? net->kept_steps : net->steps;
	const int32_t index = (net->map_width / 2) * y + x / 2;
	PathStep* step((table + index));
	const uint32_t flags = step->flags;
	if (!(flags & PathStep::reached)) return 0;
	return static_cast<int32_t>((flags >> PathStep::back_shift) & 7) + 1;
}

