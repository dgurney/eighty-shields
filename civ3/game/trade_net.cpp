// The trade network (civ3/include/civ3/game/trade_net.h): its set-up, the
// test of whether two cities are connected and whether a tile is connected
// to a city, the recomputation of the players' connections between the
// cities by their roads, the air and the sea, and the deleting destructors
// of the network and of the path finder.

#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/override.h"

CIV3_RECOMPILED(trade_net_free_arrays);
CIV3_RECOMPILED(trade_net_join_connections);
CIV3_RECOMPILED(trade_net_recompute_resources);

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::TradeNet;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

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

TradeNet scalar_deleting_destructor(rc::Cpu& c, TradeNet net, uint32_t flags) {
	net.vtable() = globals::trade_net_vtable;
	call_method(c, civ3_trade_net_free_arrays, net.addr);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(net.addr));
	return net;
}

// The path finder holds nothing to release: its destructor only puts its
// vtable back.
uint32_t path_finder_scalar_deleting_destructor(rc::Cpu& c, uint32_t finder, uint32_t flags) {
	rc::wr32(c.mem, finder, globals::path_finder_vtable);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(finder));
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
	call_method(c, civ3_trade_net_free_arrays, net.addr);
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

// Each other player in the game's connections recomputed, then the
// resources.
void recompute_city_connections(Cpu& c, TradeNet net, int32_t avoid_enemy_units) {
	for (uint32_t p = 1; p < 32; ++p) {
		if (the_game(c).player_bits() & 1u << (u32(player(c, p).id()) & 31))
			direct<recompute_player_connections>(c, net, static_cast<int32_t>(p), false, avoid_enemy_units != 0, -1);
	}
	call_method(c, civ3_trade_net_recompute_resources, net.addr, {0});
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
					const int32_t length = direct<set_unit_path>(c, TradeNet(c, globals::trade_net), a.x().get(),
					                                             a.y().get(), b.x().get(), b.y().get(), Unit(c, 0),
					                                             player, flags, gaddr<int32_t>(0));
					if (length <= 0) continue;
				}
				call_method(c, civ3_trade_net_join_connections, net.addr, {u32(player), u32(i), u32(j)});
			}
		}
	}
}

} // namespace civ3::trade_net

CIV3_ADAPTER(trade_net_connected, civ3::trade_net::connected);
CIV3_ADAPTER(trade_net_set_up, civ3::trade_net::set_up);
CIV3_ADAPTER(trade_net_tile_connected, civ3::trade_net::tile_connected);
CIV3_ADAPTER(trade_net_recompute_city_connections, civ3::trade_net::recompute_city_connections);
CIV3_ADAPTER(trade_net_recompute_player_connections, civ3::trade_net::recompute_player_connections);
CIV3_ADAPTER(trade_net_scalar_deleting_destructor, civ3::trade_net::scalar_deleting_destructor);
CIV3_ADAPTER(path_finder_scalar_deleting_destructor, civ3::trade_net::path_finder_scalar_deleting_destructor);
