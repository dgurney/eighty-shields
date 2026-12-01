// The trade network (civ3/include/civ3/game/trade_net.h): its set-up, the
// test of whether two cities are connected and whether a tile is connected
// to a city, the recomputation of the players' connections between the
// cities by their roads, the air and the sea, and the deleting destructors
// of the network and of the path finder.

#include "civ3/engine/snippets.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/interface.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_have_luxury, "HAVE_LUXURY");
CIV3_STRING(str_have_resource, "HAVE_RESOURCE");
CIV3_STRING(str_have_resource_no_unit, "HAVE_RESOURCE_NO_UNIT");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::TradeNet;

// The game's map's tile at a city's place, by map_tile.
Tile* tile_of(civ3::GameState& rules_state, City* city) {
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(city->y) + ((static_cast<uint32_t>(city->x) & 0xffff) >> 1)) & 0xffff;
	return map->tile(rules_state, static_cast<int32_t>(index));
}

// The passes of the recomputation: the roads, the air and the sea.
enum Pass : int32_t { roads, air, sea };

} // namespace

// The original uses the player ID modulo 32 for its bit shift.
bool civ3::TradeNet::connected(City* a, City* b, int32_t player) {
	TradeNet* net = this;
	if (!a || !b) return false;
	if (a == b) return true;
	const uint32_t players = player == -1 ? 1u << (a->owner & 31) | 1u << (b->owner & 31)
	                                      : 1u << (static_cast<uint32_t>(player) & 31);
	const auto row = static_cast<uint32_t>(a->id), column = static_cast<uint32_t>(b->id);
	return static_cast<uint32_t>(net->connections[static_cast<int32_t>(row)][static_cast<int32_t>(column)]) & players;
}

// Its arrays freed, where it has them (0x0057f2c0): the visits', and the
// two pairs of steps and frontiers.
void civ3::TradeNet::free_arrays() {
	TradeNet* net = this;
	const auto free = [&](auto& array) {
		if (!array) return;
		crt::operator_delete(static_cast<void*>(array));
		array = nullptr;
	};
	free(net->per_tile);
	free(net->kept_steps);
	free(net->kept_frontier);
	free(net->steps);
	free(net->frontier);
}

civ3::TradeNet::TradeNet() {
	per_tile = 0;
	kept_steps = 0;
	kept_frontier = 0;
	steps = 0;
	frontier = 0;
}
civ3::TradeNet::~TradeNet() { free_arrays(); }

TradeNet* civ3::TradeNet::scalar_deleting_destructor(uint32_t flags) {
	TradeNet* net = this;
	net->~TradeNet();
	if (flags & 1) crt::operator_delete(net);
	return net;
}

// Its dword at 0x18, which nothing else writes, and its building flags.
civ3::PathFinder::PathFinder() {
	ability = 0;
	improvement_flags = 0;
}

civ3::PathFinder* civ3::PathFinder::scalar_deleting_destructor(uint32_t flags) {
	PathFinder* finder = this;
	finder->~PathFinder();
	if (flags & 1) crt::operator_delete(finder);
	return finder;
}

// The search's key cleared; the arrays freed and made anew for the map's
// tiles, their records' counts none; and no connections.
void civ3::TradeNet::set_up(civ3::GameState& rules_state) {
	TradeNet* net = this;
	Map* map = &rules_state.scenario.map;
	net->map_width = map->width;
	net->key_x = -1;
	net->key_y = -1;
	net->key_unit = 0;
	net->key_player = -1;
	net->key_flags = 0;
	net->free_arrays();
	const auto tiles = static_cast<uint32_t>(map->tile_count);
	net->per_tile = static_cast<int32_t*>(crt::operator_new(tiles * 4));
	net->kept_steps = static_cast<civ3::PathStep*>(crt::operator_new(tiles * sizeof(PathStep)));
	net->kept_frontier = static_cast<civ3::PathStep*>(crt::operator_new(tiles * sizeof(PathStep)));
	net->kept_count = 0;
	net->steps = static_cast<civ3::PathStep*>(crt::operator_new(tiles * sizeof(PathStep)));
	net->frontier = static_cast<civ3::PathStep*>(crt::operator_new(tiles * sizeof(PathStep)));
	net->count = 0;
	for (uint32_t i = 0; i < 512; ++i)
		for (uint32_t j = 0; j < 512; ++j) net->connections[i][j] = 0;
}

// The city that the tile at (x, y) is connected to for the city's owner,
// and that city connected to the city for its owner (connected, inlined).
// The original keeps the owner in the city argument's slot.
bool civ3::TradeNet::tile_connected(civ3::GameState& rules_state, City* city, int32_t x, int32_t y) {
	TradeNet* net = this;
	const uint8_t owner = city->owner;
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
	Tile* t = map->tile(rules_state, static_cast<int32_t>(index));
	City* there = find_city(&rules_state.city_list, t->connected_city[owner]);
	if (!there) return false;
	if (city == there) return true;
	return static_cast<uint32_t>(net->connections[city->id][there->id]) & 1u << (owner & 31);
}

// Cities a and b joined for the player, and with them every city joined to
// b joined to a, and then every two cities joined to a joined to each other.
void civ3::TradeNet::join_connections(civ3::GameState& rules_state, int32_t player, int32_t a, int32_t b) {
	TradeNet* net = this;
	const uint32_t bit = 1u << (static_cast<uint32_t>(player) & 31);
	const auto conn = [&](int32_t i, int32_t j) -> int32_t& { return net->connections[i][j]; };
	const auto join = [&](int32_t i, int32_t j) { conn(i, j) = static_cast<int32_t>(static_cast<uint32_t>(conn(i, j)) | bit); };
	const auto joined = [&](int32_t i, int32_t j) { return (static_cast<uint32_t>(conn(i, j)) & bit) != 0; };
	join(a, b);
	join(b, a);
	IdList* cities = &rules_state.city_list;
	for (int32_t k = 0; k <= cities->last; ++k) {
		if (!joined(b, k)) continue;
		join(a, k);
		join(k, a);
	}
	for (int32_t i = 0; i <= cities->last; ++i)
		for (int32_t j = 0; j <= cities->last; ++j) {
			if (!joined(a, i) || !joined(a, j)) continue;
			join(i, j);
			join(j, i);
		}
}

// Each other player in the game's connections recomputed, then the
// resources.
void civ3::TradeNet::recompute_city_connections(civ3::GameState& rules_state, int32_t avoid_enemy_units) {
	TradeNet* net = this;
	for (uint32_t p = 1; p < 32; ++p) {
		if (rules_state.game.player_bits & 1u << (static_cast<uint32_t>(player(rules_state, p)->id) & 31))
			net->recompute_player_connections(rules_state, static_cast<int32_t>(p), false, avoid_enemy_units != 0, -1);
	}
	net->recompute_resources(rules_state, false);
}

// The player's connections made anew: none; then where `by_roads`, the
// tiles' cities of the player's roads cleared (of every city, or of `city`
// alone) and searched again from each city whose tile has none; the cities
// whose tiles' road reach the same city connected, both ways; then, of the
// cities that can trade by air and by sea, those of players not at war
// with each other joined, by air where the player has explored the other's
// tile, by sea where the path search finds a route (and where `avoid_enemy_units`,
// none onto a tile an enemy's units hold).
void civ3::TradeNet::recompute_player_connections(civ3::GameState& rules_state, int32_t player, bool by_roads, bool avoid_enemy_units, int32_t city) {
	TradeNet* net = this;
	const uint32_t bit = 1u << (static_cast<uint32_t>(player) & 31);
	net->key_x = -1;
	net->key_y = -1;
	net->key_unit = 0;
	net->key_player = -1;
	net->key_flags = 0;
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i)
		for (int32_t j = 0; j <= cities->last; ++j)
			net->connections[i][j] = static_cast<int32_t>(static_cast<uint32_t>(net->connections[i][j]) & ~bit);
	Map* map = &rules_state.scenario.map;
	for (int32_t pass = roads; pass <= sea; ++pass) {
		if (pass == roads) {
			if (by_roads) {
				for (uint32_t t = 0; t < map->tile_count; ++t) {
					const auto connected = [&]() -> auto& { return map->tile(rules_state, static_cast<int32_t>(t))->connected_city[player]; };
					if (city == -1 || connected() == city) connected() = -1;
				}
				for (int32_t i = 0; i <= cities->last; ++i) {
					City* a(static_cast<City*>(cities->object(i)));
					if (a && tile_of(rules_state, a)->connected_city[player] == -1)
						net->set_unit_path(rules_state, a->x, a->y, -1, -1, nullptr, player, trade_net::roads_only, static_cast<int32_t*>(nullptr));
				}
			}
			for (int32_t i = 0; i <= cities->last; ++i) {
				City* a(static_cast<City*>(cities->object(i)));
				if (!a) continue;
				const int16_t reached = tile_of(rules_state, a)->connected_city[player];
				if (reached == -1) continue;
				for (int32_t j = i + 1; j <= cities->last; ++j) {
					City* b(static_cast<City*>(cities->object(j)));
					if (!b || tile_of(rules_state, b)->connected_city[player] != reached) continue;
					net->connections[i][j] = static_cast<int32_t>(static_cast<uint32_t>(net->connections[i][j]) | bit);
					net->connections[j][i] = static_cast<int32_t>(static_cast<uint32_t>(net->connections[j][i]) | bit);
				}
			}
			continue;
		}
		const bool by_air = pass == air;
		const auto can_trade = [&](City* k) {
			return by_air ? k->can_trade_via_air(rules_state) : k->can_trade_via_water(rules_state);
		};
		for (int32_t i = 0; i <= cities->last; ++i) {
			City* a(static_cast<City*>(cities->object(i)));
			if (!a || !can_trade(a)) continue;
			for (int32_t j = i + 1; j <= cities->last; ++j) {
				City* b(static_cast<City*>(cities->object(j)));
				if (!b || civ3::player(rules_state, a->owner)->at_war[b->owner]) continue;
				if (!can_trade(b) || static_cast<uint32_t>(net->connections[i][j]) & bit) continue;
				if (by_air) {
					const uint32_t id = static_cast<uint32_t>(civ3::player(rules_state, player)->id);
					if (!(tile_of(rules_state, b)->explored & 1u << (id & 31))) continue;
				} else {
					const uint32_t flags = trade_net::keep_arrays | trade_net::sea_trade | (avoid_enemy_units ? uint32_t{trade_net::no_war_units} : 0u);
					const int32_t length = rules_state.trade_net.set_unit_path(rules_state, a->x, a->y, b->x, b->y, nullptr, player, flags, static_cast<int32_t*>(nullptr));
					if (length <= 0) continue;
				}
				net->join_connections(rules_state, player, i, j);
			}
		}
	}
}

namespace {

// A tile by tile_at's index, as the map's code computes it from (x, y).

// The neighbour's offset of each direction (neighbor_offset's 1 to 8).
struct Offset {
	int32_t dx, dy;
};
Offset offset_of(int32_t d) {
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	civ3::map::neighbor_offset(d, dx, dy);
	return {(*dx), (*dy)};
}

// Whether the neighbours that a tile's roads reached a city through (by
// direction, 1 to 8) stay joined without the tile: false where they may be
// split, as the original's test of the ring around it decides.
bool ring_joined(const bool (&n)[9]) {
	if (!n[1] && !n[5]) return false;
	const bool f1 = n[1], f3 = n[3], f7 = n[7];
	if (!f3) {
		if (!f7) return false;
		if (f1) goto n1;
		goto n3_unset;
	}
	if (!f7) {
		if (f1) goto n1;
		if (n[8]) return false;
		goto n3_unset;
	}
	if (f1) goto n1;
n3_unset:
	if (f3) goto n5;
	if (n[2]) return false;
	goto n5_unset;
n1:
	if (f3) goto n5;
n5_unset:
	if (n[5]) return true;
	if (n[4]) return false;
	goto n7;
n5:
	if (n[5]) return true;
n7:
	if (f7) return true;
	return !n[6];
}

} // namespace

// For each player in the game but the barbarians, a road built or removed
// at (x, y): where the tile has a road the player may use, its neighbours'
// cities reached by road joined into one (the tiles of the others given the
// first's, and their connections joined), or the player's roads searched
// again where a neighbour's road reaches none; where it has none, the city
// its roads reached cleared from it, or the player's roads to that city
// searched again where its neighbours on them may be split without it. Then
// the resources.
void civ3::TradeNet::road_changed(civ3::GameState& rules_state, int32_t x, int32_t y) {
	TradeNet* net = this;
	Map* map = &rules_state.scenario.map;
	for (uint32_t p = 1; p < 32; ++p) {
		if (!(rules_state.game.player_bits & 1u << (static_cast<uint32_t>(player(rules_state, p)->id) & 31))) continue;
		const auto reached = [&](Tile* t) -> int16_t& { return t->connected_city[p]; };
		const auto recompute = [&](int32_t city) {
			net->recompute_player_connections(rules_state, static_cast<int32_t>(p), true, false, city);
		};
		if (!static_cast<uint8_t>(map->tile_at(rules_state, x, y)->has_road(rules_state, 0))) {
			const int32_t city = reached(map->tile_at(rules_state, x, y));
			if (city == -1) continue;
			bool same[9] = {};
			int32_t count = 1;
			for (int32_t d = 1; d < 9; ++d) {
				const Offset o = offset_of(d);
				const int32_t nx = map->wrap_x(x + o.dx);
				const int32_t ny = map->wrap_y(y + o.dy);
				if (nx >= 0 && nx < map->width && ny >= 0 && ny < map->height &&
				    reached(map->tile_at(rules_state, nx, ny)) == city) {
					++count;
					same[d] = true;
				}
			}
			if (count > 2 && !ring_joined(same)) {
				recompute(city);
				continue;
			}
			reached(map->tile_at(rules_state, x, y)) = -1;
			continue;
		}
		if (!map->tile_at(rules_state, x, y)->has_road_for(rules_state, uint8_t{0})) continue;
		int32_t first = -1;
		bool none_seen = false, some_seen = false, searched = false;
		for (int32_t d = 1; d < 9 && !searched; ++d) {
			const Offset o = offset_of(d);
			int32_t nx = x + o.dx, ny = y + o.dy;
			if (map->wrap_flags & Map::wraps_x) {
				if (nx < 0) nx = nx + map->width;
				else if (nx >= map->width) nx = static_cast<int32_t>(static_cast<uint32_t>(nx) - static_cast<uint32_t>(map->width));
			}
			if (map->wrap_flags & Map::wraps_y) {
				if (ny < 0) ny = ny + map->height;
				else if (ny >= map->height) ny = static_cast<int32_t>(static_cast<uint32_t>(ny) - static_cast<uint32_t>(map->height));
			}
			if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
			if (!map->tile_at(rules_state, nx, ny)->has_road_for(rules_state, static_cast<uint8_t>(p))) continue;
			const int32_t there = reached(map->tile_at(rules_state, nx, ny));
			if (first == -1) first = there;
			if (there == -1) {
				none_seen = true;
				if (some_seen) searched = true;
				continue;
			}
			some_seen = true;
			if (none_seen) {
				searched = true;
				continue;
			}
			if (first == there) continue;
			for (uint32_t i = 0; i < map->tile_count; ++i) {
				if (map->tile(rules_state, static_cast<int32_t>(i))->connected_city[p] == there)
					map->tile(rules_state, static_cast<int32_t>(i))->connected_city[p] = static_cast<int16_t>(first);
			}
			if (!(static_cast<uint32_t>(net->connections[first][there]) & 1u << p))
				net->join_connections(rules_state, static_cast<int32_t>(p), first, there);
		}
		if (searched) {
			recompute(-1);
			continue;
		}
		reached(map->tile_at(rules_state, x, y)) = static_cast<int16_t>(first);
	}
	net->recompute_resources(rules_state, false);
}

namespace {

// A player's three bytes of unknown_1614 for a resource and another player
// (or itself): whether it uses a copy it has (0), whether it has one of its
// own to give (1), and whether that copy is spoken for (2) [guess: how the
// three are read elsewhere].
uint8_t& trade_byte(civ3::GameState& rules_state, uint32_t player, int32_t good, uint32_t other, uint32_t k) {
	return civ3::player(rules_state, player)->unknown_1614[static_cast<int32_t>((static_cast<uint32_t>(good) * 32 + other) * 3 + k)];
}

// A deal's items of a strategic and a luxury resource, which a trade that
// can no longer be kept cancels.
constexpr int32_t item_strategic = 5, item_luxury = 6;
// The player's flags that it has been told of its first luxury and its
// first strategic resource.
constexpr uint32_t told_luxury = 0x40, told_strategic = 0x20;

civ3::biq::Resource* goods(civ3::GameState& rules_state, int32_t good) {
	return &rules_state.scenario.resources[good];
}

bool in_game(civ3::GameState& rules_state, uint32_t p) {
	return rules_state.game.player_bits & 1u << (static_cast<uint32_t>(civ3::player(rules_state, p)->id) & 31);
}

bool tradable(civ3::GameState& rules_state, int32_t good) {
	return static_cast<uint8_t>(goods(rules_state, good)->is_tradable()) != 0;
}

// Whether city `to` is joined to `from` for `player`, or for either city's
// owner where `player` is -1, by the network's bits.
bool joined(TradeNet* net, City* from, City* to, int32_t player) {
	if (from == to) return true;
	const uint32_t bits =
		player == -1 ? 1u << (to->owner & 31) | 1u << (from->owner & 31) : 1u << (static_cast<uint32_t>(player) & 31);
	return static_cast<uint32_t>(net->connections[from->id][to->id]) & bits;
}

// The first city of the list that is the player's and joined to `city`
// (by its own and the player's bits); its slot, or -1.
int32_t first_joined(civ3::GameState& rules_state, TradeNet* net, int32_t city, uint8_t player) {
	IdList* cities = &rules_state.city_list;
	for (int32_t k = 0; k <= cities->last; ++k) {
		City* to = civ3::find_city(cities, city);
		City* from(static_cast<City*>(cities->object(k)));
		if (!from || from->owner != player || !to) continue;
		if (from == to || static_cast<uint32_t>(net->connections[from->id][to->id]) &
		                      (1u << (to->owner & 31) | 1u << (from->owner & 31)))
			return k;
	}
	return -1;
}

void text_param(uint32_t index, const char* text) {
	civ3::engine::text_param_string(index, text, -1, -1);
}

// A popup of the screen player's from the script's entry `key`.
void show(civ3::game::Popup& popup, const char* key) {
	const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? civ3::game::Popup::not_now : 0u;
	popup.text(key, static_cast<int32_t>(0xffffffffu), nullptr, flags);
	popup.show();
}

} // namespace

// The resource `good` that the player's city `city` reaches: each of the
// player's cities joined to it has it; and where the player's capital is
// joined to it, a copy given to the first other player in the game that the
// player trades it to and that has a trade route to it, else kept for the
// player's own use, or counted spare where it has one.
void civ3::TradeNet::connect_resource(civ3::GameState& rules_state, int32_t good, int32_t player, int32_t city) {
	TradeNet* net = this;
	IdList* cities = &rules_state.city_list;
	City* from = find_city(cities, city);
	for (int32_t k = 0; k <= cities->last; ++k) {
		City* to(static_cast<City*>(cities->object(k)));
		if (!to || int32_t{to->owner} != player || !from) continue;
		if (joined(net, to, from, player)) to->resources |= 1u << (static_cast<uint32_t>(good) & 31);
	}
	Player* p = civ3::player(rules_state, player);
	City* capital = find_city(cities, p->capital);
	if (!capital || !from || !joined(net, capital, from, player)) return;
	bool given = false;
	for (uint32_t q = 1; q < 32; ++q) {
		if (!in_game(rules_state, q) || given || int32_t(q) == player) continue;
		if (trade_byte(rules_state, static_cast<uint32_t>(player), good, q, 2) || trade_byte(rules_state, static_cast<uint32_t>(player), good, q, 1)) continue;
		if (!p->trade_route_to(rules_state, static_cast<int32_t>(q), true)) continue;
		given = true;
		trade_byte(rules_state, static_cast<uint32_t>(player), good, q, 2) = 1;
		trade_byte(rules_state, q, good, static_cast<uint32_t>(player), 2) = 1;
	}
	if (given) return;
	if (!trade_byte(rules_state, static_cast<uint32_t>(player), good, static_cast<uint32_t>(player), 0)) {
		trade_byte(rules_state, static_cast<uint32_t>(player), good, static_cast<uint32_t>(player), 0) = 1;
		trade_byte(rules_state, static_cast<uint32_t>(player), good, static_cast<uint32_t>(player), 1) = 1;
	} else {
		++p->spare_resources[good];
	}
}

// The resources of the players' cities and their trades made anew from the
// tiles whose resources their roads reach; the trades the players can no
// longer keep cancelled; each city's happiness recomputed; and, unless
// `quiet`, the screen player told of its first luxury and its first
// strategic resource reached, with a unit it lets a city build.
void civ3::TradeNet::recompute_resources(civ3::GameState& rules_state, bool quiet) {
	TradeNet* net = this;
	int32_t luxury = -1, strategic = -1, luxury_city = -1, strategic_city = -1;
	bool new_luxury = false, new_strategic = false;
	for (uint8_t g = 0; int32_t{g} < rules_state.scenario.resource_count; ++g) {
		if (!tradable(rules_state, g)) continue;
		for (uint32_t a = 1; a < 32; ++a) {
			if (!in_game(rules_state, a)) continue;
			for (uint32_t b = 1; b < 32; ++b) {
				if (!in_game(rules_state, b)) continue;
				trade_byte(rules_state, a, g, b, 2) = 1;
				if (a == b) {
					player(rules_state, a)->spare_resources[g] = 0;
					trade_byte(rules_state, a, g, a, 0) = 0;
				} else if (trade_byte(rules_state, a, g, b, 0)) {
					trade_byte(rules_state, a, g, b, 2) = 0;
				}
			}
		}
	}
	IdList* cities = &rules_state.city_list;
	for (int32_t k = 0; k <= cities->last; ++k)
		if (City* city = find_city(cities, k)) city->resources = 0;
	Map* map = &rules_state.scenario.map;
	Player* screen = player(rules_state, civ3::game::the_interface().screen_player());
	for (uint32_t i = 0; i < map->tile_count; ++i) {
		const auto tile = [&] { return map->tile(rules_state, static_cast<int32_t>(i)); };
		const uint8_t owner = tile()->has_colony()
		                          ? static_cast<uint8_t>(static_cast<uint32_t>(tile()->building_owner(rules_state)))
		                          : static_cast<uint8_t>(tile()->get_territory());
		if (!owner) continue;
		const int32_t city = tile()->connected_city[owner];
		if (city == -1) continue;
		const int32_t good = static_cast<uint8_t>(tile()->resource_visible_to(rules_state, int32_t{owner}));
		if (good >= rules_state.scenario.resource_count || !tradable(rules_state, good)) continue;
		net->connect_resource(rules_state, good, int32_t{owner}, city);
		if (int32_t{owner} != civ3::game::the_interface().screen_player() || (~screen->flags & 0x60) == 0) continue;
		if (goods(rules_state, good)->is_luxury()) {
			if (screen->flags & told_luxury) continue;
			luxury = good;
			if ((luxury_city = first_joined(rules_state, net, city, owner)) != -1) {
				new_luxury = true;
				screen->flags |= told_luxury;
			}
		} else if (goods(rules_state, good)->is_strategic()) {
			if (screen->flags & told_strategic) continue;
			strategic = good;
			if ((strategic_city = first_joined(rules_state, net, city, owner)) != -1) {
				new_strategic = true;
				screen->flags |= told_strategic;
			}
		}
	}
	for (uint8_t g = 0; int32_t{g} < rules_state.scenario.resource_count; ++g) {
		if (!tradable(rules_state, g)) continue;
		for (uint32_t a = 1; a < 32; ++a) {
			if (!in_game(rules_state, a)) continue;
			for (uint32_t b = 1; b < 32; ++b) {
				if (!in_game(rules_state, b) || trade_byte(rules_state, a, g, b, 2) || !trade_byte(rules_state, a, g, b, 1)) continue;
				trade_byte(rules_state, a, g, b, 0) = 0;
				trade_byte(rules_state, b, g, a, 0) = 0;
				trade_byte(rules_state, a, g, b, 2) = 1;
				trade_byte(rules_state, b, g, a, 2) = 1;
				const bool is_strategic =
					static_cast<uint8_t>(goods(rules_state, g)->is_strategic()) != 0;
				player(rules_state, b)->cancel_pact(rules_state, static_cast<int32_t>(a), is_strategic ? item_strategic : item_luxury, int32_t{g}, true);
			}
		}
	}
	for (int32_t k = 0; k <= cities->last; ++k)
		if (City* city = find_city(cities, k)) city->recompute_happiness(rules_state);
	const auto tell = [&] {
		return !quiet && !map->unknown_210 && !static_cast<uint8_t>(civ3::net::is_multiplayer());
	};
	const auto city_name = [&](int32_t k) { return find_city(cities, k)->name.ptr(); };
	if (new_luxury) {
		screen->flags |= told_luxury;
		if (tell()) {
			civ3::game::Popup popup(civ3::game::PopupKind::shared);
			text_param(0, goods(rules_state, luxury)->name.ptr());
			text_param(1, city_name(luxury_city));
			show(popup, ::source_literals::str_have_luxury.ptr());
		}
	}
	if (!new_strategic) return;
	screen->flags |= told_strategic;
	if (!tell()) return;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	text_param(0, goods(rules_state, strategic)->name.ptr());
	text_param(1, city_name(strategic_city));
	biq::UnitType* types = rules_state.scenario.unit_types;
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
		for (uint32_t r = 0; r < 3; ++r) {
			if (types[t].required_resources[r] != strategic) continue;
			if (!find_city(cities, strategic_city)->can_build_unit(rules_state, t, true, 0, 0u)) continue;
			text_param(2, types[t].name.ptr());
			show(popup, ::source_literals::str_have_resource.ptr());
			return;
		}
	}
	show(popup, ::source_literals::str_have_resource_no_unit.ptr());
}

