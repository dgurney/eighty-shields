// Territory (civ3/include/civ3/game/territory.h):
// the cities' claims on tiles and the borders' hole-filling pass.
//
// The original keeps neighbor_offset's offsets in its frame and argument
// slots, where they stay, with the calls below them; it looks the tiles up
// through the map's vtable each time, and its culture totals at the first
// player's (players + 0x183c) indexed by the owner, unchecked.

#include "civ3/game/replay.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/guest/override.h"
#include "civ3/game/territory.h"
#include "civ3/game/player.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"

namespace {
namespace source_literals {

CIV3_LITERAL(claim_radii, int32_t[7], {
	0, 4, 10, 20, 36, 52, 82
});

} // namespace source_literals
} // namespace


namespace {

using civ3::City;
using civ3::Field;
using civ3::gaddr;
using civ3::Map;
using civ3::Tile;
using rc::Cpu;

// The terrain the pass leaves alone, and whose tiles only the cities' work
// areas claim.
constexpr int32_t ocean = 13;
// The neighbours the pass looks at, in pairs facing each other: neighbor_offset's
// south-west and north-east, and south-east and north-west of the first ring.
constexpr int32_t first_pair[2] = {7, 3}, second_pair[2] = {1, 5};
// The tiles claimant_at looks at, neighbor_offset's 0 to 8.
constexpr int32_t around = 9;

constexpr uint32_t M32 = 0xFFFFFFFFu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

// A coordinate wrapped once where the map wraps that way, as the original
// inlines map_wrap_x and map_wrap_y.
int32_t wrapped(int32_t v, bool wraps, int32_t size) {
	if (!wraps) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? v - size : v;
}

int32_t culture_total(const Cpu& c, uint32_t player) { return civ3::player(c, player).culture().total(); }

// Asked from `depth` below the entry esp, below the caller's kept locals.
uint8_t territory_of(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(t.get_territory_at(c, depth));
}
uint32_t features_of(Cpu& c, uint32_t depth, const Tile& t) {
	return t.get_features_at(c, depth);
}

// The tile `n` around (x, y) by neighbor_offset, whose offsets go to dx and
// dy below the calls' depth, wrapped (x first, as `y_first` is not).
struct Place {
	int32_t x, y;
};
Place neighbor(Cpu& c, const Map& map, uint32_t depth, gaddr<int32_t> dx, gaddr<int32_t> dy, int32_t n, int32_t x,
               int32_t y, bool y_first) {
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
	const uint32_t wraps = map.wrap_flags();
	Place p{};
	const auto wrap_x = [&] { p.x = wrapped(plus(civ3::deref(c, dx), x), wraps & Map::wraps_x, map.width()); };
	const auto wrap_y = [&] {
		p.y = wrapped(plus(civ3::deref(c, dy), y), wraps & Map::wraps_y, map.height());
	};
	if (y_first) {
		wrap_y();
		wrap_x();
	} else {
		wrap_x();
		wrap_y();
	}
	return p;
}

bool on_map(const Map& map, const Place& p) {
	return p.x >= 0 && p.x < map.width() && p.y >= 0 && p.y < map.height();
}

} // namespace

namespace civ3::territory {

City stronger_claim(Cpu& c, Map, City a, City b) {
	const uint8_t owner_a = a.owner(), owner_b = b.owner();
	const int32_t culture_a = a.culture()[owner_a], culture_b = b.culture()[owner_b];
	if (culture_b < culture_a) return a;
	if (culture_a != culture_b) return b;
	switch (game::compare_founding(a.founded(), b.founded())) {
	case game::Order::earlier: return a;
	case game::Order::later: return b;
	case game::Order::same: break;
	}
	const int32_t total_a = culture_total(c, owner_a), total_b = culture_total(c, owner_b);
	if (total_b < total_a) return a;
	return total_a == total_b && owner_a < owner_b ? a : b;
}

// dx is kept in y's argument slot and dy in a local 4 below the entry esp.
int32_t claimant_at(Cpu& c, Map map, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	City best = direct_at<map::city_at>(c, depth, x, y);
	if (!best) {
		const gaddr<int32_t> dx = civ3::Frame(c).arg<int32_t>(1).ptr(), dy = civ3::Frame(c).local<int32_t>(4).ptr();
		for (int32_t n = 0; n < around; ++n) {
			const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
			if (!on_map(map, p)) continue;
			const City city = direct_at<map::city_at>(c, depth, p.x, p.y);
			if (!city) continue;
			best = best ? direct_at<stronger_claim>(c, depth, map, best, city) : city;
		}
		if (!best) return 0;
	}
	return best.owner();
}

// The offsets are locals 0xc and 8 below the entry esp.
int32_t hole_owner(Cpu& c, Map map, int32_t x, int32_t y, int32_t index, int32_t owner) {
	constexpr uint32_t depth = 0xc;
	const gaddr<int32_t> dx = civ3::Frame(c).local<int32_t>(0xc).ptr(), dy = civ3::Frame(c).local<int32_t>(8).ptr();
	bool previewed = false;
	if (index > 0) {
		const Place p = neighbor(c, map, depth, dx, dy, index, x, y, true);
		const int32_t claimant = direct_at<claimant_at>(c, depth, map, p.x, p.y);
		previewed = claimant == 0 || claimant == owner;
	}
	const Tile t = direct_at<map::tile_xy>(c, depth, map, x, y);
	if (t.terrain_type(c) == ocean) return 0;
	if (territory_of(c, depth, t) && !(features_of(c, depth, t) & unclaimed)) return 0;
	// A neighbour's territory, or none (false) off the map or marked.
	const auto side = [&](int32_t n, int32_t& v) {
		const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
		if (!on_map(map, p)) return false;
		const Tile there = direct_at<map::tile_xy>(c, depth, map, p.x, p.y);
		if (features_of(c, depth, there) & unclaimed) return false;
		v = previewed && index == n ? owner : territory_of(c, depth, there);
		return true;
	};
	const auto pair = [&](const int32_t (&ns)[2]) {
		int32_t a = 0, b = 0;
		const bool has_a = side(ns[0], a);
		const bool has_b = side(ns[1], b);
		return has_a && has_b && a == b ? a : 0;
	};
	const int32_t first = pair(first_pair);
	const int32_t second = pair(second_pair);
	if (first <= 0) return second > 0 ? second : 0;
	if (second > 0 && first != second && culture_total(c, u32(first)) < culture_total(c, u32(second))) return second;
	return first;
}

} // namespace civ3::territory

namespace {

// The cities' claims' reach by cultural level, the squared distance from the
// city (culture_level, 1 to 6, indexes it unchecked), and the levels a later
// claim's distance is held to.
constexpr int32_t radius_levels = 6;
// The 169 tiles the claims look at around a tile (neighbor_offset's 0 to
// 0xa8), the 21 of a city's area that reach an ocean.
constexpr int32_t claim_tiles = 0xa9, area_tiles = 0x15;
// Who is the first player and the last the masks of players count.
constexpr int32_t first_player = 1, players_end = 32;
// The worker job whose tech an airfield's new owner needs to keep it.
constexpr uint32_t airfield_job = 9;
// The replay's entry of a tile that changes hands.
constexpr uint32_t replay_territory = 6;
// The terrains that bound where a unit may be moved to, sea and ocean, with
// the techs' flags that let the units that sink there go there (and for the
// sea the wonders' flag 1, the lighthouse's [likely]).
constexpr int32_t sea = 12;
constexpr uint32_t safe_coast_tech = 0x2000, safe_sea_tech = 0x4000, safe_coast_wonder = 1;

int32_t radius(const Cpu& c, int32_t level) {
	return civ3::elements(c, ::source_literals::claim_radii.ptr())[u32(level)];
}

// The tile's index as tile_at's, of 16-bit x, and its place from an index:
// y the index over half the width, x twice the rest, odd on odd rows.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
// These and the helpers below ask from `depth` below the entry esp, below the
// caller's kept locals.
Tile tile_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
int16_t landmass_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return static_cast<int16_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).get_landmass_at(c, depth));
}
int32_t terrain_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).terrain_type_at(c, depth));
}
bool water_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return (static_cast<uint32_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).is_water_at(c, depth)) & 0xFF) != 0;
}
int32_t tile_total(const Map& map) { return map.tile_count() & 0xFFFF; }

bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }

struct Spot {
	int32_t x, y;
};
Spot spot_of(Cpu& c, const Map& map, int32_t k, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(c, fn);
	const int32_t i = k & 0xFFFF;
	const int32_t y = i / half;
	return {(y & 1) + i % half * 2, y};
}

uint8_t territory_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return territory_of(c, depth, tile_there(c, depth, map, x, y));
}

civ3::Player player_of(const Cpu& c, uint32_t i) { return civ3::player(c, i); }
bool in_game(const Cpu& c, const civ3::Player& p) {
	return civ3::the_game(c).player_bits() & 1u << (u32(p.id()) & 31);
}

// The players at war with `owner`, and those at war with one of `a` and `b`
// and not the other, of those in the game.
uint32_t at_war_with(const Cpu& c, uint32_t owner) {
	uint32_t mask = 0;
	for (int32_t i = first_player; i < players_end; ++i) {
		const civ3::Player q = player_of(c, u32(i));
		if (in_game(c, q) && q.at_war()[owner]) mask |= 1u << i;
	}
	return mask;
}
uint32_t war_differs(const Cpu& c, uint32_t a, uint32_t b) {
	uint32_t mask = 0;
	for (int32_t i = first_player; i < players_end; ++i) {
		const civ3::Player q = player_of(c, u32(i));
		if (!in_game(c, q)) continue;
		const bool with_a = q.at_war()[a], with_b = q.at_war()[b];
		if (with_a != with_b) mask |= 1u << i;
	}
	return mask;
}

// Whether a road's tile that changes hands changes the resources a player
// has: a city on it, unless `cities` is false, or a resource whose tech one
// of the owners knows, asked in the order given, the resource read again
// after each.
bool counts_for_resources(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y,
                          std::initializer_list<uint32_t> owners, bool cities = true) {
	if (cities && civ3::direct_at<civ3::tile::has_city>(c, depth, tile_there(c, depth, map, x, y))) return true;
	for (const uint32_t o : owners) {
		const Tile t = tile_there(c, depth, map, x, y);
		const int32_t r = t.resource();
		if (r == -1) continue;
		const int32_t tech = civ3::the_scenario(c).resources()[u32(r)].required_tech();
		if (civ3::direct_at<civ3::players::has_tech>(c, depth, player_of(c, o), tech) && t.resource() != -1) return true;
	}
	return false;
}

} // namespace

namespace civ3::territory {

// The offsets are locals 0x10 and 0xc below the entry esp; the inner loop
// reuses them.
void give_tile(Cpu& c, Map map, int32_t x, int32_t y, int32_t player) {
	constexpr uint32_t depth = 0x10;
	const gaddr<int32_t> dx = civ3::Frame(c).local<int32_t>(0x10).ptr(), dy = civ3::Frame(c).local<int32_t>(0xc).ptr();
	const uint8_t old = territory_of(c, depth, direct_at<map::tile_xy>(c, depth, map, x, y));
	if (old == u32(player)) return;
	direct_at<map::tile_xy>(c, depth, map, x, y).set_territory(c, player);
	direct_at<replay::add>(c, depth, the_replay(c), replay_territory, player, x, y, 0, old);
	if (static_cast<int32_t>(old) > 0) {
		for (int32_t n = 0; n < around; ++n) {
			const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
			if (!on_map(map, p)) continue;
			bool kept = false;
			for (int32_t m = 0; m < around && !kept; ++m) {
				const Place q = neighbor(c, map, depth, dx, dy, m, p.x, p.y, false);
				kept = on_map(map, q) && territory_of(c, depth, direct_at<map::tile_xy>(c, depth, map, q.x, q.y)) == old;
			}
			if (!kept) direct_at<players::unsee_by_territory>(c, depth, player_of(c, old), p.x, p.y);
		}
	}
	if (player <= 0) return;
	for (int32_t n = 0; n < around; ++n) {
		const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
		if (on_map(map, p)) direct_at<players::see_by_territory>(c, depth, player_of(c, u32(player)), p.x, p.y);
	}
	const Player owner = player_of(c, u32(player));
	const auto here = [&] { return direct_at<map::tile_xy>(c, depth, map, x, y); };
	const auto building_in = [&](IdList list) {
		const int16_t id = static_cast<int16_t>(::civ3::Tile(c, here().addr).get_building(c));
		return list.object(id);
	};
	if (direct_at<tile::has_colony>(c, depth, here())) {
		if (const uint32_t colony = building_in(colonies(c))) civ3::direct_at<civ3::buildings::remove_colony>(c,
			depth, civ3::MapBuilding(c, colony), true);
	}
	if (here().has_camp(c, 0)) civ3::direct_at<civ3::players::capture_camp>(c, depth,
		civ3::Player(c, owner.addr), x, y);
	if (here().has_goody_hut(c, 0))
		civ3::direct_at<civ3::players::take_goody_hut>(c, depth, civ3::Player(c, owner.addr), x, y,
			civ3::Unit(c, 0));
	const auto other_owner = [&] { return static_cast<int32_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).building_owner(c)); };
	if (here().has_airfield(c, 0) && other_owner() != player) {
		const uint32_t was = u32(other_owner());
		const City nearest{c, civ3::direct_at<civ3::map::nearest_city>(c, depth, x, y, static_cast<int32_t>(was),
			static_cast<int32_t>(M32), static_cast<int32_t>(M32), static_cast<int32_t>(M32), civ3::City(c, 0)).addr};
		const IdList units = the_unit_list(c);
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u = find_unit(units, i);
			if (!u || u.x() != x || u.y() != y) continue;
			if (civ3::the_scenario(c).unit_types()[u32(u.type())].unit_class() != biq::UnitType::air)
				continue;
			// The original traces "setTerritory" first, through a function
			// that returns at once (debug_trace).
			if (nearest)
				civ3::direct_at<civ3::units::rebase>(c, depth, civ3::Unit(c, u.addr),
					int32_t{static_cast<int16_t>(nearest.x().get())},
					int32_t{static_cast<int16_t>(nearest.y().get())});
			else
				civ3::direct_at<civ3::units::despawn>(c, depth, civ3::Unit(c, u.addr), 0, false, false, false,
					false, false, false);
		}
		if (const uint32_t airfield = building_in(airbases(c))) {
			const int32_t tech = civ3::the_scenario(c).worker_jobs()[airfield_job].required_tech();
			if (direct_at<players::has_tech>(c, depth, owner, tech))
				civ3::direct_at<civ3::buildings::transfer_airbase>(c, depth, civ3::MapBuilding(c, airfield), player);
			else
				civ3::direct_at<civ3::buildings::remove_airbase>(c, depth, civ3::MapBuilding(c, airfield), true);
		}
	}
	if (here().has_radar(c, 0) && other_owner() != player &&
	    tile_there(c, depth, map, x, y).has_radar(c, 0)) {
		const int16_t id = static_cast<int16_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).get_building(c));
		if (const uint32_t tower = civ3::radar_towers(c).object(id))
			civ3::direct_at<civ3::buildings::remove_radar_tower>(c, depth, civ3::MapBuilding(c, tower));
	}
	if (here().has_outpost(c, 0) && other_owner() != player &&
	    tile_there(c, depth, map, x, y).has_outpost(c, 0)) {
		const int16_t id = static_cast<int16_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).get_building(c));
		if (const uint32_t outpost = civ3::outposts(c).object(id))
			civ3::direct_at<civ3::buildings::remove_outpost>(c, depth, civ3::MapBuilding(c, outpost));
	}
}

// neighbor_offset's offsets are locals 0x28 and 0x24 below the entry esp.
// The masks: the players at war with a tile's new owner, or with one of the
// old and new owners but not the other, are told of a tile with a road
// (roads) and of a water tile without one (waters); `lost` has the players
// that lost a tile to another owner in the first two passes.
void recompute_borders(Cpu& c, Map map) {
	constexpr uint32_t depth = 0x28;
	const gaddr<int32_t> dx = civ3::Frame(c).local<int32_t>(0x28).ptr(), dy = civ3::Frame(c).local<int32_t>(0x24).ptr();
	bool resources = false;
	uint32_t roads = 0, waters = 0, lost = 0;
	const auto offset_squared = [&](int32_t n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t ox = civ3::deref(c, dx), oy = civ3::deref(c, dy);
		return static_cast<int32_t>(u32(oy) * u32(oy) + u32(ox) * u32(ox));
	};
	// What changes for the players when (x, y) goes from `old` to `now`. The
	// holes' pass doesn't ask whether a tile that had an owner holds a city
	// (0x005d53de to 0x005d5457, where the claims' pass does at 0x005d4d2d).
	const auto changed_hands = [&](int32_t x, int32_t y, uint32_t old, uint32_t now, bool claims) {
		if (old == 0) {
			if (tile_there(c, depth, map, x, y).has_road(c, 0)) {
				if (counts_for_resources(c, depth, map, x, y, {now})) resources = true;
				roads |= at_war_with(c, now);
			} else if (static_cast<uint32_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).is_water(c)) & 0xFF) {
				waters |= at_war_with(c, now);
			}
			return;
		}
		lost |= 1u << (old & 31);
		if (tile_there(c, depth, map, x, y).has_road(c, 0)) {
			if (counts_for_resources(c, depth, map, x, y, {old, now}, claims)) resources = true;
			roads |= war_differs(c, old, now);
		} else if (static_cast<uint32_t>(::civ3::Tile(c, tile_there(c, depth, map, x, y).addr).is_water(c)) & 0xFF) {
			waters |= war_differs(c, old, now);
		}
	};

	// The claims: of the cities around each tile within their reach, the
	// first found, unless a later one's claim wins and it is no farther
	// than the reach of the smallest level that holds the first.
	for (int32_t k = 0; k < tile_total(map); ++k) {
		const Spot s = spot_of(c, map, k, "recompute_borders");
		const bool ocean_tile = direct_at<map::tile_xy>(c, depth, map, s.x, s.y).terrain_type(c) == ocean;
		const int32_t x = s.x & 0xFFFF, y = s.y & 0xFFFF;
		City best{c, 0};
		int32_t best_n = 0;
		for (int32_t n = 0; n < claim_tiles; ++n) {
			const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
			if (!on_map(map, p) || (ocean_tile && n >= area_tiles)) continue;
			const City city = direct_at<map::city_at>(c, depth, p.x, p.y);
			if (!city || offset_squared(n) > radius(c, city.culture_level())) continue;
			if (!best) {
				best_n = n;
				best = city;
				continue;
			}
			if (direct_at<stronger_claim>(c, depth, map, best, city) == best) continue;
			int32_t level = radius_levels;
			for (int32_t i = 0; i < radius_levels && level == radius_levels; ++i)
				if (offset_squared(best_n) <= radius(c, i)) level = i;
			if (offset_squared(n) > radius(c, level)) continue;
			best_n = n;
			best = city;
		}
		if (!best) {
			if (territory_there(c, depth, map, s.x, s.y))
				::civ3::Tile(c, tile_there(c, depth, map, s.x, s.y).addr).set_flags(c, 2, unclaimed, static_cast<int32_t>(M32), static_cast<int32_t>(M32));
			continue;
		}
		const uint8_t old = territory_there(c, depth, map, s.x, s.y);
		direct_at<give_tile>(c, depth, map, x, y, best.owner());
		if (old != 0 && old == best.owner()) continue;
		changed_hands(s.x, s.y, old, best.owner(), true);
	}

	// The holes: each tile without a territory or with the mark takes the
	// owner of its neighbours, again until no tile changes.
	for (bool changed = true; changed;) {
		changed = false;
		for (int32_t k = 0; k < tile_total(map); ++k) {
			const Spot s = spot_of(c, map, k, "recompute_borders");
			const uint8_t old = territory_there(c, depth, map, s.x, s.y);
			if (old && !(features_of(c, depth, tile_there(c, depth, map, s.x, s.y)) & unclaimed)) continue;
			const int32_t x = s.x & 0xFFFF, y = s.y & 0xFFFF;
			const int32_t now = direct_at<hole_owner>(c, depth, map, x, y, 0, 0);
			if (!now) continue;
			::civ3::Tile(c, tile_there(c, depth, map, s.x, s.y).addr).clear_flags(c, 2, unclaimed, static_cast<int32_t>(M32), static_cast<int32_t>(M32));
			if (now != old) {
				direct_at<give_tile>(c, depth, map, x, y, now);
				changed_hands(s.x, s.y, old, u32(now), false);
			}
			changed = true;
		}
	}

	// The tiles still marked are no one's.
	for (int32_t k = 0; k < tile_total(map); ++k) {
		const Spot s = spot_of(c, map, k, "recompute_borders");
		if (!(features_of(c, depth, tile_there(c, depth, map, s.x, s.y)) & unclaimed)) continue;
		const uint8_t old = territory_there(c, depth, map, s.x, s.y);
		::civ3::Tile(c, tile_there(c, depth, map, s.x, s.y).addr).clear_flags(c, 2, unclaimed, static_cast<int32_t>(M32), static_cast<int32_t>(M32));
		direct_at<give_tile>(c, depth, map, s.x & 0xFFFF, s.y & 0xFFFF, 0);
		if (tile_there(c, depth, map, s.x, s.y).has_road(c, 0)) {
			if (counts_for_resources(c, depth, map, s.x, s.y, {old})) resources = true;
			roads |= at_war_with(c, old);
		} else if (static_cast<uint32_t>(::civ3::Tile(c, tile_there(c, depth, map, s.x, s.y).addr).is_water(c)) & 0xFF) {
			waters |= at_war_with(c, old);
		}
	}

	for (int32_t i = first_player; i < players_end; ++i) {
		const Player q = player_of(c, u32(i));
		if (!in_game(c, q)) continue;
		const uint32_t b = 1u << i;
		if (lost & b) direct_at<players::refresh_unit_sight>(c, depth, q);
		if (!(roads & b) && !(waters & b)) continue;
		civ3::direct_at<civ3::trade_net::recompute_player_connections>(c, depth,
			civ3::the_trade_net(c), i, static_cast<bool>(roads & b), false,
			static_cast<int32_t>(M32));
		resources = true;
	}
	if (resources) civ3::direct_at<civ3::trade_net::recompute_resources>(c, depth,
		civ3::the_trade_net(c), false);
}

} // namespace civ3::territory

namespace civ3::players {

// The cost of a place is the trade network's path to it (the map's distance
// times 100 without one), a quarter of nearest_city_distance more near one of
// the player's cities, and 100 times that on another landmass. The cost is
// a local 0x2c below the entry esp, at the original's place, which the
// path's search fills and the calls after it stay below.
void bounce_trespassers(Cpu& c, Player p, int32_t other) {
	constexpr uint32_t depth = 0x2c;
	const gaddr<int32_t> cost = civ3::Frame(c).local<int32_t>(depth).ptr();
	const Map map = the_map(c);
	const TradeNet net = civ3::the_trade_net(c);
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u = find_unit(the_unit_list(c), i);
		if (!u || u.owner() != p.id()) continue;
		if (territory_there(c, depth, map, u.x(), u.y()) != u32(other)) continue;
		if (!direct_at<units::is_visible_to>(c, depth, u, other, 0) || u.container() != -1 ||
		    direct_at<units::has_ability>(c, depth, u, biq::UnitType::hidden_nationality))
			continue;
		net.key_x() = -1;
		net.key_y() = -1;
		net.key_unit() = 0;
		net.key_player() = -1;
		net.key_flags() = 0;
		const int16_t landmass = landmass_there(c, depth, map, u.x(), u.y());
		int32_t best = 0x7FFFFFFF, best_x = -1, best_y = -1;
		for (int32_t k = 0; k < tile_total(map); ++k) {
			const Spot s = spot_of(c, map, k, "bounce_trespassers");
			const uint8_t owner = territory_there(c, depth, map, s.x, s.y);
			if (owner != 0 && owner != u32(p.id())) continue;
			const int32_t x = s.x & 0xFFFF, y = s.y & 0xFFFF;
			const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
			if (holder != -1 && holder != p.id()) continue;
			const auto terrain = [&] { return terrain_there(c, depth, map, s.x, s.y); };
			const biq::Terrain rules = civ3::the_scenario(c).terrains()[u32(terrain())];
			if (rules.impassable()) continue;
			if (direct_at<units::has_ability>(c, depth, u, biq::UnitType::wheeled) && rules.impassable_by_wheeled()) continue;
			if (direct_at<units::has_ability>(c, depth, u, biq::UnitType::sinks_at_sea) &&
			    !direct_at<knows_tech_with_flags>(c, depth, player_of(c, u32(u.owner())), safe_coast_tech) &&
			    direct_at<count_wonders_with_flag>(c, depth, player_of(c, u32(u.owner())), safe_coast_wonder, City{c, 0}) == 0 &&
			    terrain() == sea)
				continue;
			if (direct_at<units::has_ability>(c, depth, u, biq::UnitType::sinks_in_ocean) &&
			    !direct_at<knows_tech_with_flags>(c, depth, player_of(c, u32(u.owner())), safe_sea_tech) &&
			    terrain() == ocean)
				continue;
			const int32_t kind = civ3::the_scenario(c).unit_types()[u32(u.type())].unit_class();
			if (kind == biq::UnitType::land) {
				if (water_there(c, depth, map, s.x, s.y)) continue;
			} else if (kind == biq::UnitType::sea) {
				if (!water_there(c, depth, map, s.x, s.y)) continue;
			} else if (kind == biq::UnitType::air) {
				if (!direct_at<tile::has_city>(c, depth, tile_there(c, depth, map, s.x, s.y))) continue;
			}
			if (!direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, Unit{c, 0}, 0,
			                                          trade_net::keep_arrays, cost)) {
				const int32_t ddx = direct_at<map::distance_x>(c, depth, map, u.x(), x);
				const int32_t ax = ddx < 0 ? -ddx : ddx;
				const int32_t ddy = direct_at<map::distance_y>(c, depth, map, u.y(), y);
				const int32_t ay = ddy < 0 ? -ddy : ddy;
				const int32_t larger = ax > ay ? ax : ay, smaller = ax < ay ? ax : ay;
				civ3::deref(c, cost) = (larger - ((ax + ay) / 2 - smaller + 1) / 2) * 100;
			}
			const int32_t there = landmass_there(c, depth, map, s.x, s.y);
			if (civ3::direct_at<civ3::map::nearest_city>(c, depth, x, y, p.id(), there, static_cast<int32_t>(M32),
				static_cast<int32_t>(M32), civ3::City(c, 0)).addr ||
			    civ3::direct_at<civ3::map::nearest_city>(c, depth, x, y, p.id(), static_cast<int32_t>(M32),
					static_cast<int32_t>(M32), static_cast<int32_t>(M32), civ3::City(c, 0)).addr)
				civ3::deref(c, cost) += map::nearest_city_distance(c) / 4;
			if (landmass_there(c, depth, map, s.x, s.y) != landmass) civ3::deref(c, cost) *= 100;
			if (civ3::deref(c, cost) < best) {
				best = civ3::deref(c, cost);
				best_x = x;
				best_y = y;
			}
		}
		if (best_x >= 0 && best_x < map.width() && best_y >= 0 && best_y < map.height()) {
			civ3::direct_at<civ3::units::move>(c, depth, civ3::Unit(c, u.addr), best_x, best_y);
			civ3::direct_at<civ3::units::set_state>(c, depth, civ3::Unit(c, u.addr), 0);
		} else if (multiplayer(c, depth)) {
			direct_at<net::despawn>(c, depth, the_mp_object(c), u.id(), 0, 0, 0, 0, 0);
		} else {
			civ3::direct_at<civ3::units::despawn>(c, depth, civ3::Unit(c, u.addr), 0, false, false, false, false,
				false, false);
		}
	}
}

} // namespace civ3::players

CIV3_ADAPTER(territory_stronger_claim, civ3::territory::stronger_claim);
CIV3_ADAPTER(territory_claimant_at, civ3::territory::claimant_at);
CIV3_ADAPTER(territory_hole_owner, civ3::territory::hole_owner);
CIV3_ADAPTER(territory_give_tile, civ3::territory::give_tile);
CIV3_ADAPTER(territory_recompute_borders, civ3::territory::recompute_borders);
CIV3_ADAPTER(territory_bounce_trespassers, civ3::players::bounce_trespassers);
