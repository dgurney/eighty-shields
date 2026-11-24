// The trade network (civ3/include/civ3/game/trade_net.h): its set-up, the
// test of whether two cities are connected and whether a tile is connected
// to a city, the recomputation of the players' connections between the
// cities by their roads, the air and the sea, and the deleting destructors
// of the network and of the path finder.

#include "civ3/engine/native/snippets.h"
#include "civ3/game/path_finder.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/popup.h"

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
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

// The game's map's tile at a city's place, by map_tile.
Tile tile_of(Cpu& c, const City& city) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(city.y()) + ((u32(city.x()) & 0xffff) >> 1)) & 0xffff;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

// The passes of the recomputation: the roads, the air and the sea.
enum Pass : int32_t { roads, air, sea };

} // namespace

namespace civ3::trade_net {

// The original indexes the table without checking the ids, and its `shl`
// takes the count modulo 32. Its result is in al; callers read nothing else
// of eax, which it leaves as it finds it where a city is missing or the two
// are the same (overrides.toml's returns = "al").
bool connected(rc::Cpu&, TradeNet net, City a, City b, int32_t player) {
	if (!a || !b) return false;
	if (a == b) return true;
	const uint32_t players = player == -1 ? 1u << (a.owner().get() & 31) | 1u << (b.owner().get() & 31)
	                                      : 1u << (static_cast<uint32_t>(player) & 31);
	const auto row = static_cast<uint32_t>(a.id().get()), column = static_cast<uint32_t>(b.id().get());
	return static_cast<uint32_t>(net.connections()[row][column].get()) & players;
}

// Its arrays freed, where it has them (0x0057f2c0): the visits', and the
// two pairs of steps and frontiers.
void free_arrays(rc::Cpu& c, TradeNet net) {
	const auto free = [&](auto array) {
		if (!array) return;
		direct<crt::operator_delete>(c, gaddr<void>(array.get()));
		array = nullptr;
	};
	free(net.per_tile());
	free(net.kept_steps());
	free(net.kept_frontier());
	free(net.steps());
	free(net.frontier());
}

TradeNet scalar_deleting_destructor(rc::Cpu& c, TradeNet net, uint32_t flags) {
	net.vtable() = CIV3_VTABLE(trade_net_vtable);
	civ3::direct<civ3::trade_net::free_arrays>(c, civ3::TradeNet(c, net.addr));
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(net.addr));
	return net;
}

// The path finder holds nothing to release: its destructor only puts its
// vtable back.
PathFinder path_finder_scalar_deleting_destructor(rc::Cpu& c, PathFinder finder, uint32_t flags) {
	finder.vtable() = CIV3_VTABLE(path_finder_vtable);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(finder.addr));
	return finder;
}

// The search's key cleared; the arrays freed and made anew for the map's
// tiles, their records' counts none; and no connections.
void set_up(Cpu& c, TradeNet net) {
	const Map map = the_map(c);
	net.map_width() = map.width();
	net.key_x() = -1;
	net.key_y() = -1;
	net.key_unit() = 0;
	net.key_player() = -1;
	net.key_flags() = 0;
	civ3::direct<civ3::trade_net::free_arrays>(c, civ3::TradeNet(c, net.addr));
	const auto tiles = static_cast<uint32_t>(map.tile_count().get());
	net.per_tile().set(direct<crt::operator_new>(c, tiles * 4).addr);
	net.kept_steps().set(direct<crt::operator_new>(c, tiles * sizeof(PathStep::Layout)).addr);
	net.kept_frontier().set(direct<crt::operator_new>(c, tiles * sizeof(PathStep::Layout)).addr);
	net.kept_count() = 0;
	net.steps().set(direct<crt::operator_new>(c, tiles * sizeof(PathStep::Layout)).addr);
	net.frontier().set(direct<crt::operator_new>(c, tiles * sizeof(PathStep::Layout)).addr);
	net.count() = 0;
	for (uint32_t i = 0; i < 512; ++i)
		for (uint32_t j = 0; j < 512; ++j) net.connections()[i][j] = 0;
}

// The city that the tile at (x, y) is connected to for the city's owner,
// and that city connected to the city for its owner (connected, inlined).
// The original keeps the owner in the city argument's slot.
bool tile_connected(Cpu& c, TradeNet net, City city, int32_t x, int32_t y) {
	const uint8_t owner = city.owner();
	const Map map = the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
	const Tile t = direct<map::tile>(c, map, static_cast<int32_t>(index));
	const City there = find_city(the_city_list(c), t.connected_city()[owner]);
	if (!there) return false;
	if (city == there) return true;
	return static_cast<uint32_t>(net.connections()[u32(city.id())][u32(there.id())].get()) & 1u << (owner & 31);
}

// Cities a and b joined for the player, and with them every city joined to
// b joined to a, and then every two cities joined to a joined to each other.
void join_connections(Cpu& c, TradeNet net, int32_t player, int32_t a, int32_t b) {
	const uint32_t bit = 1u << (u32(player) & 31);
	const auto conn = [&](int32_t i, int32_t j) -> civ3::Field<int32_t> { return net.connections()[u32(i)][u32(j)]; };
	const auto join = [&](int32_t i, int32_t j) { conn(i, j) = static_cast<int32_t>(u32(conn(i, j).get()) | bit); };
	const auto joined = [&](int32_t i, int32_t j) { return (u32(conn(i, j).get()) & bit) != 0; };
	join(a, b);
	join(b, a);
	const IdList cities = the_city_list(c);
	for (int32_t k = 0; k <= cities.last(); ++k) {
		if (!joined(b, k)) continue;
		join(a, k);
		join(k, a);
	}
	for (int32_t i = 0; i <= cities.last(); ++i)
		for (int32_t j = 0; j <= cities.last(); ++j) {
			if (!joined(a, i) || !joined(a, j)) continue;
			join(i, j);
			join(j, i);
		}
}

// Each other player in the game's connections recomputed, then the
// resources.
void recompute_city_connections(Cpu& c, TradeNet net, int32_t avoid_enemy_units) {
	for (uint32_t p = 1; p < 32; ++p) {
		if (the_game(c).player_bits() & 1u << (u32(player(c, p).id()) & 31))
			direct<recompute_player_connections>(c, net, static_cast<int32_t>(p), false, avoid_enemy_units != 0, -1);
	}
	direct<recompute_resources>(c, net, false);
}

// The player's connections made anew: none; then where `by_roads`, the
// tiles' cities of the player's roads cleared (of every city, or of `city`
// alone) and searched again from each city whose tile has none; the cities
// whose tiles' road reach the same city connected, both ways; then, of the
// cities that can trade by air and by sea, those of players not at war
// with each other joined, by air where the player has explored the other's
// tile, by sea where the path search finds a route (and where `avoid_enemy_units`,
// none onto a tile an enemy's units hold).
void recompute_player_connections(Cpu& c, TradeNet net, int32_t player, bool by_roads, bool avoid_enemy_units, int32_t city) {
	const uint32_t bit = 1u << (u32(player) & 31);
	net.key_x() = -1;
	net.key_y() = -1;
	net.key_unit() = 0;
	net.key_player() = -1;
	net.key_flags() = 0;
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i)
		for (int32_t j = 0; j <= cities.last(); ++j)
			net.connections()[u32(i)][u32(j)] = static_cast<int32_t>(u32(net.connections()[u32(i)][u32(j)].get()) & ~bit);
	const Map map = the_map(c);
	for (int32_t pass = roads; pass <= sea; ++pass) {
		if (pass == roads) {
			if (by_roads) {
				for (uint32_t t = 0; t < map.tile_count(); ++t) {
					const auto connected = [&] { return direct<map::tile>(c, map, static_cast<int32_t>(t)).connected_city()[u32(player)]; };
					if (city == -1 || connected() == city) connected() = -1;
				}
				for (int32_t i = 0; i <= cities.last(); ++i) {
					const City a(c, cities.object(i));
					if (a && tile_of(c, a).connected_city()[u32(player)] == -1)
						direct<set_unit_path>(c, net, a.x().get(), a.y().get(), -1, -1, Unit(c, 0), player, roads_only,
						                      gaddr<int32_t>(0));
				}
			}
			for (int32_t i = 0; i <= cities.last(); ++i) {
				const City a(c, cities.object(i));
				if (!a) continue;
				const int16_t reached = tile_of(c, a).connected_city()[u32(player)];
				if (reached == -1) continue;
				for (int32_t j = i + 1; j <= cities.last(); ++j) {
					const City b(c, cities.object(j));
					if (!b || tile_of(c, b).connected_city()[u32(player)] != reached) continue;
					net.connections()[u32(i)][u32(j)] = static_cast<int32_t>(u32(net.connections()[u32(i)][u32(j)].get()) | bit);
					net.connections()[u32(j)][u32(i)] = static_cast<int32_t>(u32(net.connections()[u32(j)][u32(i)].get()) | bit);
				}
			}
			continue;
		}
		const bool by_air = pass == air;
		const auto can_trade = [&](const City& k) {
			return by_air ? direct<cities::can_trade_via_air>(c, k) : direct<cities::can_trade_via_water>(c, k);
		};
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City a(c, cities.object(i));
			if (!a || !can_trade(a)) continue;
			for (int32_t j = i + 1; j <= cities.last(); ++j) {
				const City b(c, cities.object(j));
				if (!b || civ3::player(c, a.owner()).at_war()[b.owner()]) continue;
				if (!can_trade(b) || u32(net.connections()[u32(i)][u32(j)].get()) & bit) continue;
				if (by_air) {
					const uint32_t id = u32(civ3::player(c, u32(player)).id());
					if (!(tile_of(c, b).explored() & 1u << (id & 31))) continue;
				} else {
					const uint32_t flags = keep_arrays | sea_trade | (avoid_enemy_units ? uint32_t{no_war_units} : 0u);
					const int32_t length = direct<set_unit_path>(c, civ3::the_trade_net(c), a.x().get(),
					                                             a.y().get(), b.x().get(), b.y().get(), Unit(c, 0),
					                                             player, flags, gaddr<int32_t>(0));
					if (length <= 0) continue;
				}
				direct<join_connections>(c, net, player, i, j);
			}
		}
	}
}

} // namespace civ3::trade_net

namespace {

// A tile by tile_at's index, as the map's code computes it from (x, y).
Tile tile_at(Cpu& c, const Map& map, int32_t x, int32_t y) {
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

// The neighbour's offset of each direction (neighbor_offset's 1 to 8).
struct Offset {
	int32_t dx, dy;
};
Offset offset_of(Cpu& c, int32_t d) {
	const civ3::gaddr<int32_t> dx = civ3::Frame(c).local<int32_t>(4).ptr(), dy = civ3::Frame(c).local<int32_t>(8).ptr();
	civ3::direct_at<civ3::map::neighbor_offset>(c, 8, d, dx, dy);
	return {civ3::deref(c, dx).get(), civ3::deref(c, dy).get()};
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

namespace civ3::trade_net {

// For each player in the game but the barbarians, a road built or removed
// at (x, y): where the tile has a road the player may use, its neighbours'
// cities reached by road joined into one (the tiles of the others given the
// first's, and their connections joined), or the player's roads searched
// again where a neighbour's road reaches none; where it has none, the city
// its roads reached cleared from it, or the player's roads to that city
// searched again where its neighbours on them may be split without it. Then
// the resources.
void road_changed(Cpu& c, TradeNet net, int32_t x, int32_t y) {
	const Map map = the_map(c);
	for (uint32_t p = 1; p < 32; ++p) {
		if (!(the_game(c).player_bits() & 1u << (u32(player(c, p).id()) & 31))) continue;
		const auto reached = [&](const Tile& t) -> Field<int16_t> { return t.connected_city()[p]; };
		const auto recompute = [&](int32_t city) {
			direct<recompute_player_connections>(c, net, static_cast<int32_t>(p), true, false, city);
		};
		if (!static_cast<uint8_t>(::civ3::Tile(c, tile_at(c, map, x, y).addr).has_road(c, 0))) {
			const int32_t city = reached(tile_at(c, map, x, y));
			if (city == -1) continue;
			bool same[9] = {};
			int32_t count = 1;
			for (int32_t d = 1; d < 9; ++d) {
				const Offset o = offset_of(c, d);
				const int32_t nx = direct<map::wrap_x>(c, map, plus(x, o.dx));
				const int32_t ny = direct<map::wrap_y>(c, map, plus(y, o.dy));
				if (nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height() &&
				    reached(tile_at(c, map, nx, ny)) == city) {
					++count;
					same[d] = true;
				}
			}
			if (count > 2 && !ring_joined(same)) {
				recompute(city);
				continue;
			}
			reached(tile_at(c, map, x, y)) = -1;
			continue;
		}
		if (!direct<tile::has_road_for>(c, tile_at(c, map, x, y), uint8_t{0})) continue;
		int32_t first = -1;
		bool none_seen = false, some_seen = false, searched = false;
		for (int32_t d = 1; d < 9 && !searched; ++d) {
			const Offset o = offset_of(c, d);
			int32_t nx = plus(x, o.dx), ny = plus(y, o.dy);
			if (map.wrap_flags() & Map::wraps_x) {
				if (nx < 0) nx = plus(nx, map.width());
				else if (nx >= map.width()) nx = static_cast<int32_t>(u32(nx) - u32(map.width()));
			}
			if (map.wrap_flags() & Map::wraps_y) {
				if (ny < 0) ny = plus(ny, map.height());
				else if (ny >= map.height()) ny = static_cast<int32_t>(u32(ny) - u32(map.height()));
			}
			if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
			if (!direct<tile::has_road_for>(c, tile_at(c, map, nx, ny), static_cast<uint8_t>(p))) continue;
			const int32_t there = reached(tile_at(c, map, nx, ny));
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
			for (uint32_t i = 0; i < map.tile_count(); ++i) {
				if (direct<map::tile>(c, map, static_cast<int32_t>(i)).connected_city()[p] == there)
					direct<map::tile>(c, map, static_cast<int32_t>(i)).connected_city()[p] = static_cast<int16_t>(first);
			}
			if (!(u32(net.connections()[u32(first)][u32(there)].get()) & 1u << p))
				direct<join_connections>(c, net, static_cast<int32_t>(p), first, there);
		}
		if (searched) {
			recompute(-1);
			continue;
		}
		reached(tile_at(c, map, x, y)) = static_cast<int16_t>(first);
	}
	direct<recompute_resources>(c, net, false);
}

} // namespace civ3::trade_net

namespace {

// A player's three bytes of unknown_1614 for a resource and another player
// (or itself): whether it uses a copy it has (0), whether it has one of its
// own to give (1), and whether that copy is spoken for (2) [guess: how the
// three are read elsewhere].
civ3::Field<uint8_t> trade_byte(Cpu& c, uint32_t player, int32_t good, uint32_t other, uint32_t k) {
	return civ3::player(c, player).unknown_1614()[(u32(good) * 32 + other) * 3 + k];
}

// A deal's items of a strategic and a luxury resource, which a trade that
// can no longer be kept cancels.
constexpr int32_t item_strategic = 5, item_luxury = 6;
// The player's flags that it has been told of its first luxury and its
// first strategic resource.
constexpr uint32_t told_luxury = 0x40, told_strategic = 0x20;

civ3::biq::Resource goods(Cpu& c, int32_t good) {
	return civ3::the_scenario(c).resources()[u32(good)];
}

bool in_game(Cpu& c, uint32_t p) {
	return civ3::the_game(c).player_bits() & 1u << (u32(civ3::player(c, p).id()) & 31);
}

bool tradable(Cpu& c, int32_t good) {
	return static_cast<uint8_t>(civ3::direct<civ3::biq::resource::is_tradable>(c,
		civ3::biq::Resource(c, goods(c, good).addr))) != 0;
}

// Whether city `to` is joined to `from` for `player`, or for either city's
// owner where `player` is -1, by the network's bits.
bool joined(const TradeNet& net, const City& from, const City& to, int32_t player) {
	if (from == to) return true;
	const uint32_t bits =
		player == -1 ? 1u << (to.owner() & 31) | 1u << (from.owner() & 31) : 1u << (u32(player) & 31);
	return u32(net.connections()[u32(from.id())][u32(to.id())].get()) & bits;
}

// The first city of the list that is the player's and joined to `city`
// (by its own and the player's bits); its slot, or -1.
int32_t first_joined(Cpu& c, const TradeNet& net, int32_t city, uint8_t player) {
	const IdList cities = civ3::the_city_list(c);
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City to = civ3::find_city(cities, city);
		const City from(c, cities.object(k));
		if (!from || from.owner() != player || !to) continue;
		if (from == to || u32(net.connections()[u32(from.id())][u32(to.id())].get()) &
		                      (1u << (to.owner() & 31) | 1u << (from.owner() & 31)))
			return k;
	}
	return -1;
}

void text_param(Cpu& c, uint32_t index, uint32_t text) {
	civ3::direct<civ3::engine::text_param_string>(c, index, text, -1, -1);
}

// A popup of the screen player's from the script's entry `key`.
void show(Cpu& c, uint32_t popup, uint32_t key) {
	const uint32_t flags = static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) ? civ3::Popup::not_now : 0u;
	::civ3::Popup(c, popup).set_script_text(c, civ3::script_path(c).addr, key, static_cast<int32_t>(0xffffffffu), 0, flags, 0);
	civ3::direct<civ3::ui::popup_show>(c, civ3::Popup(c, popup), 0, 0);
}

} // namespace

namespace civ3::trade_net {

// The resource `good` that the player's city `city` reaches: each of the
// player's cities joined to it has it; and where the player's capital is
// joined to it, a copy given to the first other player in the game that the
// player trades it to and that has a trade route to it, else kept for the
// player's own use, or counted spare where it has one.
void connect_resource(Cpu& c, TradeNet net, int32_t good, int32_t player, int32_t city) {
	const IdList cities = the_city_list(c);
	const City from = find_city(cities, city);
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City to(c, cities.object(k));
		if (!to || int32_t{to.owner()} != player || !from) continue;
		if (joined(net, to, from, player)) to.resources() |= 1u << (u32(good) & 31);
	}
	const Player p = civ3::player(c, u32(player));
	const City capital = find_city(cities, p.capital());
	if (!capital || !from || !joined(net, capital, from, player)) return;
	bool given = false;
	for (uint32_t q = 1; q < 32; ++q) {
		if (!in_game(c, q) || given || int32_t(q) == player) continue;
		if (trade_byte(c, u32(player), good, q, 2) || trade_byte(c, u32(player), good, q, 1)) continue;
		if (!direct<players::trade_route_to>(c, p, static_cast<int32_t>(q), true)) continue;
		given = true;
		trade_byte(c, u32(player), good, q, 2) = 1;
		trade_byte(c, q, good, u32(player), 2) = 1;
	}
	if (given) return;
	if (!trade_byte(c, u32(player), good, u32(player), 0)) {
		trade_byte(c, u32(player), good, u32(player), 0) = 1;
		trade_byte(c, u32(player), good, u32(player), 1) = 1;
	} else {
		++p.spare_resources()[u32(good)];
	}
}

// The resources of the players' cities and their trades made anew from the
// tiles whose resources their roads reach; the trades the players can no
// longer keep cancelled; each city's happiness recomputed; and, unless
// `quiet`, the screen player told of its first luxury and its first
// strategic resource reached, with a unit it lets a city build.
void recompute_resources(Cpu& c, TradeNet net, bool quiet) {
	int32_t luxury = -1, strategic = -1, luxury_city = -1, strategic_city = -1;
	bool new_luxury = false, new_strategic = false;
	for (uint8_t g = 0; int32_t{g} < civ3::the_scenario(c).resource_count(); ++g) {
		if (!tradable(c, g)) continue;
		for (uint32_t a = 1; a < 32; ++a) {
			if (!in_game(c, a)) continue;
			for (uint32_t b = 1; b < 32; ++b) {
				if (!in_game(c, b)) continue;
				trade_byte(c, a, g, b, 2) = 1;
				if (a == b) {
					player(c, a).spare_resources()[g] = 0;
					trade_byte(c, a, g, a, 0) = 0;
				} else if (trade_byte(c, a, g, b, 0)) {
					trade_byte(c, a, g, b, 2) = 0;
				}
			}
		}
	}
	const IdList cities = the_city_list(c);
	for (int32_t k = 0; k <= cities.last(); ++k)
		if (const City city = find_city(cities, k)) city.resources() = 0;
	const Map map = the_map(c);
	const Player screen = player(c, u32(civ3::the_main_screen(c).screen_player()));
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const auto tile = [&] { return direct<map::tile>(c, map, static_cast<int32_t>(i)); };
		const uint8_t owner = direct<tile::has_colony>(c, tile())
		                          ? static_cast<uint8_t>(static_cast<uint32_t>(::civ3::Tile(c, tile().addr).building_owner(c)))
		                          : static_cast<uint8_t>(::civ3::Tile(c, tile().addr).get_territory(c));
		if (!owner) continue;
		const int32_t city = tile().connected_city()[owner];
		if (city == -1) continue;
		const int32_t good = static_cast<uint8_t>(direct<tile::resource_visible_to>(c, tile(), int32_t{owner}));
		if (good >= civ3::the_scenario(c).resource_count() || !tradable(c, good)) continue;
		direct<connect_resource>(c, net, good, int32_t{owner}, city);
		if (int32_t{owner} != civ3::the_main_screen(c).screen_player() || (~screen.flags() & 0x60) == 0) continue;
		if (civ3::direct<civ3::biq::resource::is_luxury>(c,
			civ3::biq::Resource(c, goods(c, good).addr))) {
			if (screen.flags() & told_luxury) continue;
			luxury = good;
			if ((luxury_city = first_joined(c, net, city, owner)) != -1) {
				new_luxury = true;
				screen.flags() |= told_luxury;
			}
		} else if (civ3::direct<civ3::biq::resource::is_strategic>(c,
			civ3::biq::Resource(c, goods(c, good).addr))) {
			if (screen.flags() & told_strategic) continue;
			strategic = good;
			if ((strategic_city = first_joined(c, net, city, owner)) != -1) {
				new_strategic = true;
				screen.flags() |= told_strategic;
			}
		}
	}
	for (uint8_t g = 0; int32_t{g} < civ3::the_scenario(c).resource_count(); ++g) {
		if (!tradable(c, g)) continue;
		for (uint32_t a = 1; a < 32; ++a) {
			if (!in_game(c, a)) continue;
			for (uint32_t b = 1; b < 32; ++b) {
				if (!in_game(c, b) || trade_byte(c, a, g, b, 2) || !trade_byte(c, a, g, b, 1)) continue;
				trade_byte(c, a, g, b, 0) = 0;
				trade_byte(c, b, g, a, 0) = 0;
				trade_byte(c, a, g, b, 2) = 1;
				trade_byte(c, b, g, a, 2) = 1;
				const bool is_strategic =
					static_cast<uint8_t>(civ3::direct<civ3::biq::resource::is_strategic>(c,
						civ3::biq::Resource(c, goods(c, g).addr))) != 0;
				direct<players::cancel_pact>(c, player(c, b), static_cast<int32_t>(a),
				                             is_strategic ? item_strategic : item_luxury, int32_t{g}, true);
			}
		}
	}
	for (int32_t k = 0; k <= cities.last(); ++k)
		if (const City city = find_city(cities, k)) direct<cities::recompute_happiness>(c, city);
	const auto tell = [&] {
		return !quiet && !map.unknown_210() && !static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c));
	};
	const auto city_name = [&](int32_t k) { return cities.object(k) + static_cast<uint32_t>(offsetof(City::Layout, name)); };
	if (new_luxury) {
		screen.flags() |= told_luxury;
		if (tell()) {
			const uint32_t popup = direct<ui::get_popup_form>(c).addr;
			text_param(c, 0, goods(c, luxury).name().addr);
			text_param(c, 1, city_name(luxury_city));
			show(c, popup, ::source_literals::str_have_luxury.ptr().addr);
		}
	}
	if (!new_strategic) return;
	screen.flags() |= told_strategic;
	if (!tell()) return;
	const uint32_t popup = direct<ui::get_popup_form>(c).addr;
	text_param(c, 0, goods(c, strategic).name().addr);
	text_param(c, 1, city_name(strategic_city));
	const Ptr<biq::UnitType> types = civ3::the_scenario(c).unit_types();
	for (int32_t t = 0; t < civ3::the_scenario(c).unit_type_count(); ++t) {
		for (uint32_t r = 0; r < 3; ++r) {
			if (types[u32(t)].required_resources()[r] != strategic) continue;
			if (!direct<cities::can_build_unit>(c, find_city(cities, strategic_city), t, true, 0, 0u)) continue;
			text_param(c, 2, types[u32(t)].name().addr);
			show(c, popup, ::source_literals::str_have_resource.ptr().addr);
			return;
		}
	}
	show(c, popup, ::source_literals::str_have_resource_no_unit.ptr().addr);
}

} // namespace civ3::trade_net

CIV3_ADAPTER(trade_net_connect_resource, civ3::trade_net::connect_resource);
CIV3_ADAPTER(trade_net_recompute_resources, civ3::trade_net::recompute_resources);
CIV3_ADAPTER(trade_net_road_changed, civ3::trade_net::road_changed);
CIV3_ADAPTER(trade_net_connected, civ3::trade_net::connected);
CIV3_ADAPTER(trade_net_set_up, civ3::trade_net::set_up);
CIV3_ADAPTER(trade_net_join_connections, civ3::trade_net::join_connections);
CIV3_ADAPTER(trade_net_tile_connected, civ3::trade_net::tile_connected);
CIV3_ADAPTER(trade_net_recompute_city_connections, civ3::trade_net::recompute_city_connections);
CIV3_ADAPTER(trade_net_recompute_player_connections, civ3::trade_net::recompute_player_connections);
CIV3_ADAPTER(trade_net_free_arrays, civ3::trade_net::free_arrays);
CIV3_ADAPTER(trade_net_scalar_deleting_destructor, civ3::trade_net::scalar_deleting_destructor);
CIV3_ADAPTER(path_finder_scalar_deleting_destructor, civ3::trade_net::path_finder_scalar_deleting_destructor);
