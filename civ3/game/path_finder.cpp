// The path finder's search of the places around a tile for a target
// (civ3/include/civ3/game/path_finder.h).
//
// The searches inline tile_at's index and the map's wrap of a neighbour's
// place; neighbor_offset's offsets and the walks' next slots stay where the
// originals' frames have them, the calls below them. The original reads
// the searching player's sight and treaties through `players`, its wars
// through players_at_war.

#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <algorithm>


namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::PathFinder;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

// The game's debug bit by which every player sees everything.
constexpr uint32_t sees_all = 8;
// Hit points are clamped to this.
constexpr int32_t most_hp = 9999;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t places(const PathFinder& f) {
	const int32_t side = plus(plus(f.range(), f.range()), 1);
	return static_cast<int32_t>(u32(side) * u32(side));
}
UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
}
Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
bool at_war(const Cpu& c, int32_t p, int32_t other) {
	return civ3::the_players(c)[u32(p)].is_at_war_with(u32(other));
}
bool allied(const Cpu& c, int32_t p, int32_t other) { return (player_of(c, p).treaties()[u32(other)] & 4) != 0; }

// The place of neighbour k around (x, y), as the original wraps it: once
// across an edge that wraps.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	return v >= size ? plus(v, -size) : v;
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}
bool explored(const Cpu& c, const PathFinder& f, const Tile& t) {
	return t.explored() & (1u << (u32(player_of(c, f.player()).id()) & 31));
}

// Whether the owner of a unit or a city there counts by the relations: none
// without any; the player's own only with `own`; else at war with `at_war`,
// or at peace with `at_peace`.
bool counts(const Cpu& c, const PathFinder& f, int32_t owner) {
	const uint32_t relations = f.relations();
	const int32_t p = f.player();
	if (!relations) return false;
	if (relations & PathFinder::own) {
		if (p == owner) return true;
	} else if (p == owner) {
		return false;
	}
	if ((relations & PathFinder::at_war) && at_war(c, p, owner)) return true;
	return (relations & PathFinder::at_peace) && !at_war(c, p, owner);
}
// An ally's, which not_allied leaves out.
bool left_out_as_ally(const Cpu& c, const PathFinder& f, int32_t owner) {
	return (f.kinds() & PathFinder::not_allied) && f.player() != -1 && owner != -1 && allied(c, f.player(), owner);
}

// Walks the places around (x, y) with the map's own wrap (the units'
// search) or the inlined one (the others'), giving each on the map.
template <class Each>
int32_t walk(Cpu& c, uint32_t depth, const PathFinder& f, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, Each each) {
	for (int32_t k = 0; k < places(f); ++k) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const Map map = civ3::the_map(c);
		const int32_t x = wrapped(plus(f.x(), dx.get()), map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t y = wrapped(plus(f.y(), dy.get()), map.height(), map.wrap_flags() & Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		if (const int32_t found = each(x, y); found != -1) return found;
	}
	return -1;
}

} // namespace

namespace civ3::path_finder {

int32_t find(rc::Cpu& c, PathFinder f, uint32_t kinds, int32_t x, int32_t y, int32_t player, int32_t unit,
             int32_t range, uint32_t relations, uint32_t overlays, bool known_only) {
	constexpr uint32_t depth = 4;
	f.unit() = unit;
	f.y() = y;
	f.range() = range;
	f.x() = x;
	f.player() = player;
	f.kinds() = kinds;
	f.relations() = relations;
	if (!kinds) return -1;
	if (kinds & PathFinder::units)
		if (const int32_t found = direct_at<find_unit>(c, depth, f); found >= 0) return found;
	if (f.kinds() & PathFinder::cities)
		if (const int32_t found = direct_at<find_city>(c, depth, f); found >= 0) return found;
	if (f.kinds() & PathFinder::tiles)
		if (const int32_t found = direct_at<find_tile>(c, depth, f, overlays, known_only); found >= 0) return found;
	return -1;
}

// The offsets go to the slots of y's argument (dy) and of the range's
// (dx), where the original's frame has them.
bool in_range(rc::Cpu& c, PathFinder, int32_t from_x, int32_t from_y, int32_t x, int32_t y, int32_t range) {
	int32_t from_y_slot_storage = from_y;
	int32_t range_slot_storage = range;
	constexpr uint32_t depth = 0x10;
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(range_slot_storage);
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(from_y_slot_storage);
	const int32_t side = plus(plus(range, range), 1);
	const auto all = static_cast<int32_t>(u32(side) * u32(side));
	for (int32_t k = 0; k < all; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const Map map = the_map(c);
		const int32_t nx = wrapped(plus(dx.get(), from_x), map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t ny = wrapped(plus(dy.get(), from_y), map.height(), map.wrap_flags() & Map::wraps_y);
		if (nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height() && nx == x && ny == y) return true;
	}
	return false;
}

// The frame: the walk of a tile's units' next slot, 0x28 below the entry
// esp, the first unit's 0x1c, and the offsets 0x14 and 0x10. Neighbours
// wrap by the map's own wrap_x and wrap_y. With not_allied, a tile counts
// only where its first units have one the searching unit's bombard may
// hit; the units' answer is the highest of the owners seen, over all the
// places.
int32_t find_unit(rc::Cpu& c, PathFinder f) {
	constexpr uint32_t depth = 0x3c;
	civ3::storage_t<int32_t> next_storage{};
	civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t> first_next_storage{};
	civ3::Local<int32_t> first_next = civ3::local_view<int32_t>(first_next_storage);
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	tile_there(c, depth, f.x(), f.y()).is_water_at(c, depth);
	const IdList units = the_unit_list(c);
	const Unit u = civ3::find_unit(units, f.unit());
	if (!u) return -1;
	int32_t best = -1;
	for (int32_t k = 0; k < places(f); ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const Map map = the_map(c);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(f.x(), dx.get()));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(f.y(), dy.get()));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		if (!explored(c, f, tile_there(c, depth, x, y))) continue;
		if (f.kinds() & PathFinder::not_allied) {
			const bool sea = direct_at<units::has_ability>(c, depth, u, UnitType::lethal_sea);
			const bool land = direct_at<units::has_ability>(c, depth, u, UnitType::lethal_land);
			bool hit = false;
			for (auto id = civ3::direct_at<civ3::map::first_unit_at>(c, depth, x, y,
				first_next.ptr());
			     id != -1;) {
				const Unit v = find_unit(units, id);
				if (v && direct_at<units::bombard_may_hit>(c, depth, v, land, sea)) {
					hit = true;
					break;
				}
				id = direct_at<tile_units::get>(c, depth, the_tile_units(c), first_next.get(),
				                                first_next.ptr());
			}
			if (!hit) continue;
		}
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		const units::Stack s{c, next.ptr()};
		for (int32_t id = s.first(tile_there(c, depth, x, y), depth); id != -1; id = s.after()) {
			const Unit v = civ3::find_unit(units, id);
			if (!v || v == u) continue;
			const uint32_t kinds = f.kinds();
			if (kinds & PathFinder::armed) {
				const bool armed = direct_at<units::attack_strength>(c, depth, v) > 0 ||
				                   direct_at<units::defence_strength>(c, depth, v) > 0 ||
				                   type_of(c, v).bombard_strength() > 0 ||
				                   direct_at<units::has_ability>(c, depth, v, UnitType::nuclear);
				// The original also asks the cruise missile's ability of a
				// unit with a bombard strength, which decides nothing.
				if (!armed) continue;
			}
			if ((kinds & PathFinder::carriers) && !direct_at<units::can_load>(c, depth, v, u)) continue;
			const int32_t owner = v.owner();
			if (!counts(c, f, owner) || left_out_as_ally(c, f, owner)) continue;
			if ((f.kinds() & PathFinder::with_ability) && !direct_at<units::has_ability>(c, depth, v, f.ability())) continue;
			const int32_t p = f.player();
			if (!civ3::direct_at<civ3::game::has_debug_bit>(c, depth,
				civ3::the_game(c), sees_all) &&
			    !direct_at<players::sees_tile>(c, depth, player_of(c, p), v.x(), v.y()) &&
			    !direct_at<units::owner_on_military_map_of>(c, depth, v, p))
				continue;
			if (!direct_at<units::is_visible_to>(c, depth, v, f.player(), 1)) continue;
			const int32_t searcher = f.player();
			const bool hidden = direct_at<units::has_ability>(c, depth, v, UnitType::hidden_nationality) && searcher != -1 &&
			                    searcher != 0 && searcher != v.owner();
			if (best > (hidden ? 0 : v.owner())) continue;
			best = direct_at<units::owner_seen_by>(c, depth, v, f.player());
		}
	}
	return best;
}

// The offsets are locals 8 and 4 below the entry esp.
int32_t find_city(rc::Cpu& c, PathFinder f) {
	constexpr uint32_t depth = 0x1c;
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	return walk(c, depth, f, dx, dy, [&](int32_t x, int32_t y) {
		if (!explored(c, f, tile_there(c, depth, x, y))) return -1;
		const int32_t owner = direct_at<map::city_owner_at>(c, depth, x, y);
		if (owner < 0 || !counts(c, f, owner) || left_out_as_ally(c, f, owner)) return -1;
		if ((f.kinds() & PathFinder::with_improvement) &&
		    direct_at<cities::count_improvements_with_flag>(c, depth, direct_at<map::city_at>(c, depth, x, y),
		                                                    f.improvement_flags()) == 0)
			return -1;
		return owner;
	});
}

// The offsets are locals 8 and 4 below the entry esp.
int32_t find_tile(rc::Cpu& c, PathFinder f, uint32_t overlays, bool known_only) {
	constexpr uint32_t depth = 0x1c;
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	return walk(c, depth, f, dx, dy, [&](int32_t x, int32_t y) {
		if (!explored(c, f, tile_there(c, depth, x, y))) return -1;
		bool has = tile_there(c, depth, x, y).get_overlays_at(c, depth, 0) & overlays;
		if (!known_only && !has) has = tile_there(c, depth, x, y).get_features_at(c, depth) & overlays;
		if (!has) return -1;
		const int32_t territory = static_cast<uint8_t>(tile_there(c, depth, x, y).get_territory_at(c, depth));
		if (left_out_as_ally(c, f, territory)) return -1;
		if ((f.kinds() & PathFinder::no_city) && direct_at<tile::has_city>(c, depth, tile_there(c, depth, x, y))) return -1;
		return territory;
	});
}

} // namespace civ3::path_finder

namespace civ3::units {

bool bombard_may_hit(rc::Cpu& c, Unit u, bool lethal_land_, bool lethal_sea_) {
	constexpr uint32_t depth = 4;
	if (direct_at<defence_strength>(c, depth, u) <= 0) return false;
	const auto too_weak = [&] {
		const int32_t hp = plus(direct_at<max_hit_points>(c, depth, u), -u.damage());
		return hp < 0 || (hp <= most_hp && hp <= 1);
	};
	const int32_t kind = type_of(c, u).unit_class();
	if (kind == UnitType::land && !lethal_land_ && too_weak()) return false;
	if (type_of(c, u).unit_class() == UnitType::sea && !lethal_sea_ && too_weak()) return false;
	return true;
}

} // namespace civ3::units

CIV3_ADAPTER(path_finder_find, civ3::path_finder::find);
CIV3_ADAPTER(path_finder_in_range, civ3::path_finder::in_range);
CIV3_ADAPTER(path_finder_find_unit, civ3::path_finder::find_unit);
CIV3_ADAPTER(path_finder_find_city, civ3::path_finder::find_city);
CIV3_ADAPTER(path_finder_find_tile, civ3::path_finder::find_tile);
CIV3_ADAPTER(unit_bombard_may_hit, civ3::units::bombard_may_hit);
