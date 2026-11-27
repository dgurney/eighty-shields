// The AI's city sites and its settlers: a tile's value as a site for a
// player's city, whether a landmass has a site, whether a site is clear of
// another unit's claim, and the settlers' move function (the dispatcher's
// strategy bit 13).
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The offsets that neighbor_offset
// gives and the counts that the path search and the unit's slot 0x24 give
// stay at the original's places below the entry esp, and the calls go below
// them.

#include "civ3/guest/bytes.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/frame.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <climits>

CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(map_sea_direction);
CIV3_HAND_WRITTEN(map_has_fresh_water);
CIV3_HAND_WRITTEN(map_river_within);
CIV3_HAND_WRITTEN(map_lake_within);
CIV3_HAND_WRITTEN(resource_is_tradable);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(unit_set_escortee);

namespace {
namespace site_literals {

CIV3_STRING(ansi_empty, "");

} // namespace site_literals
} // namespace

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;

// The tiles around a site: the 48 within three tiles, of which the 21 of a
// city's area, the 9 of the site and its neighbours; a city in the 25
// within two tiles rules it out.
constexpr int32_t ring_3 = 49, area = 21, ring_1 = 9, ring_2 = 25, ring_45 = 45;
// The most foreign tiles (in the area but the first ring) and tiles of
// cities' areas (the features' bit) a site may have.
constexpr int32_t most_foreign = 4, most_in_areas = 10;
constexpr uint32_t feature_city_area = 1u << 17;
// What the site's own features, its sea and its fresh water add.
constexpr int32_t site_chokepoint = 4, site_sea = 8, site_fresh_water = 4;
// The value every site starts from, and the distance from the nearest city
// it likes (find_nearest_city's, nearest_city_distance).
constexpr int32_t site_base = 1000000, best_distance = 5;
// A sea of more than 20 tiles is no lake.
constexpr int32_t lake_most = 20;
// The fresh water's reach of the fussy value: a river within 45 tiles, a
// lake within 77 [guess: map_river_within's and map_lake_within's counts].
constexpr int32_t river_reach = 0x2d, lake_reach = 0x4d;
// The details' dwords (City_site_details [guess]).
enum Detail : uint32_t {
	d_food, d_shields, d_commerce, d_fresh_water, d_sea, d_luxuries, d_food_shields, d_food_commerce,
	d_rich, d_some, d_barren, detail_count
};
// The units whose target counts as a claim on a site: naval transports
// with a settler aboard, and settlers; the count's filter.
constexpr uint32_t strategy_naval_transport = 1u << 10, strategy_settle = 1u << 13;
constexpr uint32_t filter_carries = 0xb, filter_carries_a = 0xd;
// The nearest a claimed target may be.
constexpr int32_t claim_distance = 5;
// The path search's flags of the settlers (trade_net::set_unit_path): to
// measure a site, to set off for it, to measure a transport and to set off
// for it.
constexpr uint32_t path_measure = 0x601, path_go = 0x701, path_transport = 0x21, path_go_transport = 0x121;
// The enemy scan's flags: the settler's and the escort's.
constexpr uint32_t scan_settler = 0x51, scan_escort = 0x31;
// The unit's states: fortified, and the escort's two waits [guess].
constexpr int32_t state_fortify = 1, state_wait_escort = 0x1c, state_wait = 0x1d;
// The game's flag of a player that its cities may be founded far apart
// [guess: player+0x40 bit 2].
constexpr uint32_t player_flag_expands = 4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
// The absolute value by the sign's mask, which leaves INT32_MIN as it is.
int32_t magnitude(int32_t v) { return minus(v ^ (v >> 31), v >> 31); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
// The map's index of (x, y), with x's low word halved, as the original's
// `shr r16, 1` leaves it.
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
biq::Resource good(const Cpu& c, int32_t g) { return civ3::the_scenario(c).resources()[u32(g)]; }
biq::Terrain terrain(const Cpu& c, int32_t t) { return civ3::the_scenario(c).terrains()[u32(t)]; }
bool in_map(const Map map, int32_t x, int32_t y) {
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}
// A coordinate wrapped as the fussy value does it, once, by the map's own
// wrap flags rather than wrap_x and wrap_y.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	if (v >= size) return minus(v, size);
	return v;
}
int32_t landmass_tiles(Map map, int16_t landmass) {
	return map.continents()[u32(int32_t{landmass})].tile_count();
}

} // namespace

namespace civ3::ai {

// A tile's value as a site for the player's city (-1 for none), above 0 for
// a site: 0 where the site is blocked (map_city_site_blocked), in another's
// territory, within two tiles of a city, with 4 or more foreign tiles or 10
// or more tiles of cities' areas around it. Else a million plus what its 21
// tiles yield and hold, less 8 for each tile its distance from the nearest
// city is off 5. `fussy` (the start's and the new game's sites [guess])
// divides it by its land, the luxuries around it, its good tiles and its
// terrain. `details` takes the last tile's yields and the counts.
int32_t city_site_value(Cpu& c, Game, int32_t x, int32_t y, int32_t player, bool fussy, gaddr<int32_t> details) {
	// The last tile's yields, which the details take: the original's locals
	// (0x3c, 0x40 and 0x20 below the entry esp), unset where no tile of the
	// area reaches its yields. That takes
	// every one in a city's area, which the count of them refuses but near a
	// corner of the map, and only the interface's advice reads the details.
	civ3::storage_t<int32_t> food_storage{};
	int32_t food = civ3::local_view<int32_t>(food_storage);
	civ3::storage_t<int32_t> shields_storage{};
	int32_t shields = civ3::local_view<int32_t>(shields_storage);
	civ3::storage_t<int32_t> commerce_storage{};
	int32_t commerce = civ3::local_view<int32_t>(commerce_storage);
	constexpr uint32_t depth = 0x4c;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Map map = the_map(c);
	if (direct_at<map::city_site_blocked>(c, depth, map, x, y, player, true) != 0) return 0;
	if (player != -1) {
		const uint32_t owner = static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index_of(map, x, y)).get_territory(c));
		if (owner != 0 && owner != u32(player)) return 0;
	}
	const auto around = [&](int32_t n, int32_t& ax, int32_t& ay) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		ax = direct_at<map::wrap_x>(c, depth, map, plus(civ3::deref(c, dx), x));
		ay = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), y));
	};
	const auto tile = [&](int32_t tx, int32_t ty) { return direct_at<map::tile>(c, depth, map, index_of(map, tx, ty)); };
	int32_t foreign = 0, in_areas = 0;
	for (int32_t i = 0; i < ring_3; ++i) {
		int32_t tx, ty;
		around(i, tx, ty);
		if (!in_map(map, tx, ty)) continue;
		if (direct_at<tile::has_city>(c, depth, tile(tx, ty)) && i < ring_2) return 0;
		if (i >= area) continue;
		if (i >= ring_1) {
			const uint32_t owner = static_cast<uint8_t>(tile(tx, ty).get_territory(c));
			if (owner != 0 && owner != u32(player)) ++foreign;
		}
		if (tile(tx, ty).get_features(c) & feature_city_area) ++in_areas;
	}
	if (foreign >= most_foreign || in_areas >= most_in_areas) return 0;

	int32_t chokepoint = 0, sea = 0, fresh_water = 0, rivers = 0, resources = 0, luxuries = 0;
	int32_t food_shields = 0, food_commerce = 0, rich = 0, some = 0, barren = 0, taken = 0, occupied = 0;
	if (static_cast<uint8_t>(tile(x, y).is_chokepoint(c)) && !fussy) chokepoint = site_chokepoint;
	if (civ3::direct_at<civ3::map::sea_direction>(c, depth, civ3::the_map(c), x, y,
		-1, nullptr, nullptr) && !fussy)
		sea = site_sea;
	if (civ3::direct_at<civ3::map::has_fresh_water>(c, depth, civ3::the_map(c), x, y))
		fresh_water = site_fresh_water;
	for (int32_t i = 0; i < area; ++i) {
		int32_t tx, ty;
		around(i, tx, ty);
		if (!in_map(map, tx, ty)) continue;
		if (player != -1) {
			const int32_t holder = direct_at<map::combat_occupier_at>(c, depth, tx, ty, player, true);
			if (holder != -1 && holder != player) ++occupied;
		}
		if (tile(tx, ty).get_features(c) & feature_city_area) {
			++taken;
			continue;
		}
		const int32_t resource = static_cast<int32_t>(tile(tx, ty).get_resource(c));
		if (resource != -1) {
			const biq::Resource record = good(c, resource);
			if (!civ3::direct_at<civ3::biq::resource::is_tradable>(c, depth,
				record)) {
				++resources;
			} else {
				// A resource the capital lacks counts twice as much.
				bool wanted = false;
				if (player != -1) {
					const City capital{c, the_city_list(c).object(civ3::player(c, u32(player)).capital()).as<City>()};
					if (capital && !direct_at<cities::has_resource>(c, depth, capital, resource)) wanted = true;
				}
				resources = plus(resources, i < ring_1 ? (wanted ? 8 : 4) : (wanted ? 4 : 2));
				if (civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
					good(c, resource))) ++luxuries;
			}
		}
		if (static_cast<uint8_t>(tile(tx, ty).has_river(c))) ++rivers;
		int32_t kind;
		if (i == 0 && static_cast<int32_t>(tile(tx, ty).terrain_rule_70(c)) != -1)
			kind = static_cast<int32_t>(tile(tx, ty).base_terrain(c));
		else
			kind = static_cast<int32_t>(tile(tx, ty).terrain_type(c));
		tile(tx, ty);
		const biq::Terrain t = terrain(c, kind);
		if (i < 1) {
			food = 2;
		} else {
			food = t.food();
			if (resource != -1) food = plus(food, good(c, resource).food());
			food = plus(food, t.irrigation_bonus());
			if (static_cast<uint8_t>(tile(tx, ty).is_water(c))) ++food;
		}
		shields = t.shields();
		if (resource != -1) shields = plus(shields, good(c, resource).shields());
		shields = plus(shields, t.mining_bonus());
		if (static_cast<uint8_t>(tile(tx, ty).is_water(c)) &&
		    landmass_tiles(map, tile(tx, ty).get_landmass(c)) > lake_most)
			++shields;
		if (static_cast<int32_t>(tile(tx, ty).terrain_type(c)) == Tile::grassland &&
		    static_cast<uint8_t>(tile(tx, ty).has_feature_16(c)))
			++shields;
		commerce = t.commerce();
		if (resource != -1) commerce = plus(commerce, good(c, resource).commerce());
		commerce = plus(commerce, t.road_bonus());
		if (food > 2 && shields > 0) ++food_shields;
		else if (food > 2 && commerce > 0) ++food_commerce;
		else if (food > 1 && (shields > 0 || commerce > 0)) ++rich;
		else if (food > 0 && (shields > 0 || commerce > 0)) ++some;
		else if (food == 0) ++barren;
	}
	int32_t v = site_base;
	v = plus(v, some / 3);
	v = plus(v, times(minus(food_shields, taken), 2));
	v = plus(v, rich / 2);
	v = minus(minus(v, occupied), barren);
	v = plus(plus(plus(v, food_commerce), luxuries), resources);
	v = plus(plus(plus(plus(v, fresh_water), rivers), sea), chokepoint);
	if (const City nearest = direct_at<map::nearest_city>(c, depth, x, y, -1, -1, -1, -1, City(c, 0))) {
		if (player != -1 && nearest.owner() != u32(player)) v = minus(v, 4);
		const int32_t off = minus(civ3::map::nearest_city_distance(c), best_distance);
		v = plus(v, times(off < 0 ? -off : off, -8));
	}
	if (fussy) {
		if (direct_at<tile::irrigation_bonus>(c, depth, tile(x, y)) == 0) return 0;
		const bool wraps_x = map.wrap_flags() & Map::wraps_x, wraps_y = map.wrap_flags() & Map::wraps_y;
		const auto near = [&](int32_t n, int32_t& ax, int32_t& ay) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			ax = wrapped(plus(civ3::deref(c, dx), x), map.width(), wraps_x);
			ay = wrapped(plus(civ3::deref(c, dy), y), map.height(), wraps_y);
		};
		int32_t land = 0;
		for (int32_t i = 1; i < ring_1; ++i) {
			int32_t tx, ty;
			near(i, tx, ty);
			if (in_map(map, tx, ty) && !static_cast<uint8_t>(tile(tx, ty).is_water(c))) ++land;
		}
		int32_t f = v / (ring_1 - land);
		bool luxury = false;
		for (int32_t i = 0; i < ring_45 && !luxury; ++i) {
			int32_t tx, ty;
			near(i, tx, ty);
			if (!in_map(map, tx, ty)) continue;
			const int32_t resource = static_cast<int32_t>(tile(tx, ty).get_resource(c));
			if (resource != -1 && static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
				good(c, resource))))
				luxury = true;
		}
		if (!luxury) f /= 16;
		int32_t jungle_tiles = 0;
		for (int32_t i = 1; i < area; ++i) {
			int32_t tx, ty;
			near(i, tx, ty);
			if (in_map(map, tx, ty) && static_cast<int32_t>(tile(tx, ty).terrain_type(c)) == Tile::jungle)
				++jungle_tiles;
		}
		v = f / plus(times(jungle_tiles, 32) / 20, 1);
		int32_t good_tiles = 0, strong = 0;
		for (int32_t i = 1; i < ring_1; ++i) {
			int32_t tx, ty;
			near(i, tx, ty);
			if (!in_map(map, tx, ty)) continue;
			int32_t yield = terrain(c, static_cast<int32_t>(tile(tx, ty).terrain_type(c))).food();
			if (static_cast<uint8_t>(tile(tx, ty).is_water(c)) &&
			    landmass_tiles(map, tile(tx, ty).get_landmass(c)) <= lake_most)
				++yield;
			const int32_t resource = static_cast<int32_t>(tile(tx, ty).get_resource(c));
			const bool free_resource = resource != -1 && good(c, resource).required_tech() == -1;
			if (free_resource) yield = plus(yield, good(c, resource).food());
			if (yield <= 1) continue;
			++good_tiles;
			if (civ3::direct_at<civ3::tile::base_shields>(c, depth, tile(tx, ty)) > 0 ||
			    (static_cast<int32_t>(tile(tx, ty).terrain_type(c)) == Tile::grassland &&
			     static_cast<uint8_t>(tile(tx, ty).has_feature_16(c))) ||
			    (free_resource && good(c, resource).shields() > 0))
				++strong;
		}
		if (good_tiles == 0) return 0;
		if (good_tiles == 1) v /= 64;
		if (strong < 2) v /= 128;
		if (!civ3::direct_at<civ3::map::has_fresh_water>(c, depth, civ3::the_map(c),
			x, y)) {
			if (civ3::direct_at<civ3::map::river_within>(c, depth, civ3::the_map(c),
				x, y, river_reach) ||
			    static_cast<uint8_t>(civ3::direct_at<civ3::map::lake_within>(c, depth, civ3::the_map(c),
			        x, y, lake_reach)))
				v /= 256;
			else
				v /= 512;
		}
		if (static_cast<int32_t>(tile(x, y).terrain_type(c)) == Tile::jungle) v /= 1024;
		if (static_cast<int32_t>(tile(x, y).terrain_type(c)) == Tile::desert) v /= 2048;
		if (static_cast<int32_t>(tile(x, y).terrain_type(c)) == Tile::tundra) v /= 4096;
	}
	if (details) {
		const int32_t values[detail_count] = {food, shields, commerce, fresh_water, sea, luxuries, food_shields,
		                                      food_commerce, rich, some, barren};
		const civ3::Bytes output(c, details);
		for (uint32_t k = 0; k < detail_count; ++k) output.at<int32_t>(sizeof(int32_t) * k) = values[k];
	}
	return v < 1 ? 1 : v;
}

} // namespace civ3::ai

namespace civ3::players {

// Whether a tile of the landmass is a site for the player's city
// (city_site_value above 0), the first found.
bool landmass_has_site(Cpu& c, Player p, int32_t landmass) {
	const Map map = the_map(c);
	const int32_t count = static_cast<uint16_t>(map.tile_count());
	for (int32_t i = 0; i < count; ++i) {
		const int32_t half = map.width() >> 1;
		if (half == 0) divide_error(c, "player_landmass_has_site");
		const int32_t y = static_cast<int32_t>(static_cast<int64_t>(i) / half);
		const int32_t x = static_cast<int32_t>((static_cast<int64_t>(i) % half) * 2 + (y & 1));
		const Tile t = direct<map::tile>(c, map, static_cast<int32_t>((u32(times(half, y)) + ((u32(x) >> 1) & 0x7FFF)) & 0xFFFF));
		if (int32_t{t.get_landmass(c)} != landmass) continue;
		if (direct<ai::city_site_value>(c, the_game(c), x & 0xFFFF, y & 0xFFFF, p.id(), false, gaddr<int32_t>(nullptr)) > 0) return true;
	}
	return false;
}

} // namespace civ3::players

namespace civ3::units {

// Whether no other unit of its owner that founds cities, or carries one
// that does, has a target within 5 tiles of (x, y), by the distance that
// counts a diagonal step as one and a half.
bool site_unclaimed(Cpu& c, Unit u, int32_t x, int32_t y) {
	const IdList list = the_unit_list(c);
	const Map map = the_map(c);
	for (int32_t i = 0; i <= list.last(); ++i) {
		const Unit other = find_unit(list, i);
		if (!other || other == u || other.owner() != u.owner()) continue;
		const auto type = civ3::the_scenario(c).unit_types()[u32(other.type())];
		bool claims = false;
		if (type.ai_strategies() & strategy_naval_transport)
			claims = direct<map::count_units_at>(c, other.x(), other.y(), filter_carries, filter_carries_a, other.id(), -1) > 0;
		if (!claims && !(civ3::the_scenario(c).unit_types()[u32(other.type())].ai_strategies() & strategy_settle))
			continue;
		const int32_t tx = other.target_x(), ty = other.target_y();
		if (!in_map(map, tx, ty)) continue;
		int32_t ddx = magnitude(minus(x, tx));
		if ((map.wrap_flags() & Map::wraps_x) && map.width() / 2 < ddx) ddx = minus(map.width(), ddx);
		ddx = magnitude(ddx);
		int32_t ddy = magnitude(minus(y, ty));
		if ((map.wrap_flags() & Map::wraps_y) && map.height() / 2 < ddy) ddy = minus(map.height(), ddy);
		ddy = magnitude(ddy);
		const int32_t longer = ddx > ddy ? ddx : ddy, shorter = ddy < ddx ? ddy : ddx;
		if (longer - ((ddy + ddx) / 2 - shorter + 1) / 2 < claim_distance) return false;
	}
	return true;
}

} // namespace civ3::units

namespace civ3::units {

// The settlers' move function (strategy bit 13). Without cities, it founds
// one where it stands unless the spot is blocked. With twice the optimal
// number of cities, or without the player's flag 4, it joins the city it
// stands in or disbands. Else it takes the best site of its landmass
// within 4 tiles (3 outside its owner's territory) that it reaches in that
// many turns, founds a city where it stands if that is the best and no
// enemy is near, and otherwise, with no enemy in reach, follows its path,
// waits for its escorts, sets off for the site, boards a transport here or
// in one of its owner's cities on its landmass, or sets off for the nearest
// site of the landmass. Near an enemy it asks its slot 0x24 whether to go
// on or stay, and with no escort near it waits for one; with nothing to do
// it waits (state 0x1d) and fortifies where that leaves it idle.
void ai_move_settler(Cpu& c, Unit u) {
	civ3::storage_t<uint8_t> hold_storage{};
	civ3::storage_t<uint8_t> proceed_storage{};
	// The path's length and the query's bytes stay where the original's
	// frame has them: the escorts' query may leave its bytes unset, which are
	// then what the original's frame held there (the tester's call logs
	// differ elsewhere).
	constexpr uint32_t depth = 0x44;
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const gaddr<uint8_t> hold = civ3::local_view<uint8_t>(hold_storage).ptr(), proceed = civ3::local_view<uint8_t>(proceed_storage).ptr();
	const Map map = the_map(c);
	const TradeNet net = civ3::the_trade_net(c);
	const int16_t home = direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass(c);
	const int32_t owner = u.owner();
	const auto none = [&] { u.target_x() = -1, u.target_y() = -1; };
	const auto found = [&] {
		none();
		direct_at<found_city>(c, depth, u, site_literals::ansi_empty.ptr(), -1);
	};
	const auto escortee_none = [&] { civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1); };
	const auto path = [&](int32_t tx, int32_t ty, uint32_t flags, gaddr<int32_t> len) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), tx, ty, u, owner, flags, len);
	};
	const auto enemy_near = [&](bool a, bool b, int32_t neighbours) {
		return static_cast<uint8_t>(direct_at<civ3::players::find_enemy_near>(c, depth, civ3::player(c, u32(owner)),
		                                           u32(u.x()), u32(u.y()), true, false, false, a, b, neighbours, gaddr<int32_t>(nullptr))) != 0;
	};
	const auto site = [&](int32_t x, int32_t y) {
		return direct_at<ai::city_site_value>(c, depth, the_game(c), x, y, owner, false, gaddr<int32_t>(nullptr));
	};
	const auto step = [&](int32_t d) {
		escortee_none();
		u.step_at(c, depth, d, false);
	};
	// No move: it waits, and where that leaves it idle it fortifies.
	const auto wait = [&](int32_t state) {
		escortee_none();
		direct_at<set_state>(c, depth, u, state);
		if (static_cast<uint8_t>(u.carry_out_orders_at(c, depth)) || u.state() != 0) {
			none();
			return;
		}
		none();
		escortee_none();
		direct_at<set_state>(c, depth, u, state_fortify);
	};
	const int32_t cities = civ3::player(c, u32(owner)).city_count();
	if (cities == 0 && direct_at<map::city_site_blocked>(c, depth, the_map(c), int32_t{u.x()}, int32_t{u.y()}, owner, true) == 0) {
		found();
		return;
	}
	const int32_t optimal = direct_at<players::optimal_city_count>(c, depth, civ3::player(c, u32(owner)));
	if (civ3::player(c, u32(owner)).city_count() >= times(optimal, 2) ||
	    !(civ3::player(c, u32(owner)).flags() & player_flag_expands)) {
		if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y())) {
			if (direct_at<cities::not_capped_or_starving>(c, depth, city)) {
				none();
				direct_at<join_city>(c, depth, u, city);
			} else {
				none();
				direct_at<disband>(c, depth, u);
			}
			return;
		}
		escortee_none();
		direct_at<set_state>(c, depth, u, state_wait);
		if (static_cast<uint8_t>(u.carry_out_orders_at(c, depth)) || u.state() != 0) {
			none();
			return;
		}
		none();
		direct_at<disband>(c, depth, u);
		return;
	}

	// The best site in reach, by its value.
	int32_t best_x = -1, best_y = -1, best = 0;
	const uint32_t territory = static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_territory(c));
	const int32_t reach = territory != u32(u.owner()) ? 3 : 4;
	const int32_t tiles = (2 * reach + 1) * (2 * reach + 1);
	for (int32_t k = 0; k < tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), u.y()));
		const int32_t tx = wx & 0xFFFF, ty = wy & 0xFFFF;
		if (tx >= map.width() || ty >= map.height()) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, wx, wy)).get_landmass(c) != home) continue;
		if (!direct_at<site_unclaimed>(c, depth, u, tx, ty)) continue;
		const int32_t v = site(tx, ty);
		if (v <= best) continue;
		if (u.x() != tx || u.y() != ty) {
			if (path(tx, ty, path_measure, length) <= 0) continue;
			int32_t moves = civ3::deref(c, length);
			int32_t turns = 0;
			if (moves >= 1) {
				const int32_t used = u.moves_used();
				const int32_t left = civ3::direct_at<civ3::clamp_int>(c, depth, minus(direct_at<max_move_points>(c, depth, u), used), 0, 9999);
				moves = plus(moves, minus(direct_at<max_move_points>(c, depth, u), left)) - 1;
				turns = quotient(c, moves, direct_at<max_move_points>(c, depth, u), "unit_ai_move_settler") + 1;
			}
			if (turns > reach) continue;
		}
		best = v, best_x = tx, best_y = ty;
	}
	if (in_map(map, best_x, best_y) && u.x() == best_x && u.y() == best_y &&
	    !enemy_near(false, false, scan_settler)) {
		found();
		return;
	}

	if (enemy_near(true, true, scan_settler)) {
		u.escorts_with_it_at(c, depth, hold, proceed);
		if (!civ3::deref(c, proceed)) {
			if (!civ3::deref(c, hold) && enemy_near(true, true, scan_escort)) {
				wait(state_wait_escort);
				return;
			}
			none();
			escortee_none();
			direct_at<set_state>(c, depth, u, state_fortify);
			return;
		}
	}
	const int32_t next = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (next > 0) {
		u.step_at(c, depth, next, false);
		return;
	}
	if (next < 0) {
		wait(state_wait);
		return;
	}
	if (direct_at<units::ai_wait_for_escorts>(c, depth, u)) return;
	if (in_map(map, best_x, best_y)) {
		if (u.x() == best_x && u.y() == best_y) {
			found();
			return;
		}
		u.target_y() = best_y, u.target_x() = best_x;
		const int32_t d = path(best_x, best_y, path_go, gaddr<int32_t>(nullptr));
		if (d != 0) {
			if (d > 0) step(d);
			else wait(state_wait);
			return;
		}
	}
	if (const Unit transport = direct_at<units::find_transport>(c, depth, u, int32_t{u.x()}, int32_t{u.y()})) {
		none();
		escortee_none();
		direct_at<load>(c, depth, u, transport);
		return;
	}
	// A transport in one of its owner's cities on its landmass, the nearest.
	const IdList list = the_city_list(c);
	Unit ship = Unit::none(c);
	int32_t nearest = 9999;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const City city = find_city(list, i);
		if (!city || city.owner() != u32(u.owner())) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).get_landmass(c) != home) continue;
		const Unit t = direct_at<units::find_transport>(c, depth, u, int32_t{city.x()}, int32_t{city.y()});
		if (!t) continue;
		const Unit there = t;
		if (path(there.x(), there.y(), path_transport, length) > 0 && civ3::deref(c, length) < nearest)
			nearest = civ3::deref(c, length), ship = t;
	}
	if (ship) {
		none();
		const Unit there = ship;
		const int32_t d = path(there.x(), there.y(), path_go_transport, gaddr<int32_t>(nullptr));
		if (d != 0) {
			if (d > 0) step(d);
			else wait(state_wait);
			return;
		}
	}
	// The nearest site of its landmass, the best of the nearest.
	best = 0;
	nearest = 9999;
	best_x = -1, best_y = -1;
	const int32_t count = static_cast<uint16_t>(map.tile_count());
	for (int32_t i = 0; i < count; ++i) {
		const int32_t half = map.width() >> 1;
		if (half == 0) divide_error(c, "unit_ai_move_settler");
		const int32_t y = static_cast<int32_t>(static_cast<int64_t>(i) / half);
		const int32_t x = static_cast<int32_t>((static_cast<int64_t>(i) % half) * 2 + (y & 1));
		if (direct_at<map::tile>(c, depth, map, index_of(map, x, y)).get_landmass(c) != home) continue;
		const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
		if (!direct_at<site_unclaimed>(c, depth, u, tx, ty)) continue;
		const int32_t v = site(tx, ty);
		if (v <= 0 || path(tx, ty, path_measure, length) <= 0) continue;
		const int32_t moves = civ3::deref(c, length);
		if (moves < nearest || (moves == nearest && v > best)) best = v, nearest = moves, best_x = tx, best_y = ty;
	}
	if (in_map(map, best_x, best_y)) {
		u.target_x() = best_x, u.target_y() = best_y;
		const int32_t d = path(best_x, best_y, path_go, gaddr<int32_t>(nullptr));
		if (d > 0) {
			step(d);
			return;
		}
	}
	wait(state_wait);
}

} // namespace civ3::units

CIV3_ADAPTER(game_city_site_value, civ3::ai::city_site_value);
CIV3_ADAPTER(player_landmass_has_site, civ3::players::landmass_has_site);
CIV3_ADAPTER(unit_site_unclaimed, civ3::units::site_unclaimed);
CIV3_ADAPTER(unit_ai_move_settler, civ3::units::ai_move_settler);
