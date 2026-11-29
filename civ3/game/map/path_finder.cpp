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
#include "civ3/game/state.h"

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
// The game's debug bit by which every player sees everything.
constexpr uint32_t sees_all = 8;
// Hit points are clamped to this.
constexpr int32_t most_hp = 9999;

int32_t places(const PathFinder& f) {
	const int32_t side = f.range() + f.range() + 1;
	return static_cast<int32_t>(static_cast<uint32_t>(side) * static_cast<uint32_t>(side));
}
bool at_war(int32_t p, int32_t other) {
	return civ3::the_players()[p].is_at_war_with(static_cast<uint32_t>(other));
}
bool allied(int32_t p, int32_t other) { return (civ3::player(p).treaties()[other] & 4) != 0; }

// The place of neighbour k around (x, y), as the original wraps it: once
// across an edge that wraps.
bool explored(const PathFinder& f, const Tile& t) {
	return t.explored() & (1u << (static_cast<uint32_t>(civ3::player(f.player()).id()) & 31));
}

// Whether the owner of a unit or a city there counts by the relations: none
// without any; the player's own only with `own`; else at war with `at_war`,
// or at peace with `at_peace`.
bool counts(const PathFinder& f, int32_t owner) {
	const uint32_t relations = f.relations();
	const int32_t p = f.player();
	if (!relations) return false;
	if (relations & PathFinder::own) {
		if (p == owner) return true;
	} else if (p == owner) {
		return false;
	}
	if ((relations & PathFinder::at_war) && at_war(p, owner)) return true;
	return (relations & PathFinder::at_peace) && !at_war(p, owner);
}
// An ally's, which not_allied leaves out.
bool left_out_as_ally(const PathFinder& f, int32_t owner) {
	return (f.kinds() & PathFinder::not_allied) && f.player() != -1 && owner != -1 && allied(f.player(), owner);
}

// Walks the places around (x, y) with the map's own wrap (the units'
// search) or the inlined one (the others'), giving each on the map.
template <class Each>
int32_t walk(const PathFinder& f, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, Each each) {
	for (int32_t k = 0; k < places(f); ++k) {
		civ3::map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const Map map = civ3::the_map();
		const int32_t x = civ3::map::wrap_coord(f.x() + dx.get(), map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t y = civ3::map::wrap_coord(f.y() + dy.get(), map.height(), map.wrap_flags() & Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		if (const int32_t found = each(x, y); found != -1) return found;
	}
	return -1;
}

} // namespace

namespace civ3::path_finder {

int32_t find(PathFinder f, uint32_t kinds, int32_t x, int32_t y, int32_t player, int32_t unit, int32_t range, uint32_t relations, uint32_t overlays, bool known_only) {
	f.unit() = unit;
	f.y() = y;
	f.range() = range;
	f.x() = x;
	f.player() = player;
	f.kinds() = kinds;
	f.relations() = relations;
	if (!kinds) return -1;
	if (kinds & PathFinder::units)
		if (const int32_t found = find_unit(f); found >= 0) return found;
	if (f.kinds() & PathFinder::cities)
		if (const int32_t found = find_city(f); found >= 0) return found;
	if (f.kinds() & PathFinder::tiles)
		if (const int32_t found = find_tile(f, overlays, known_only); found >= 0) return found;
	return -1;
}

// The offsets go to the slots of y's argument (dy) and of the range's
// (dx), where the original's frame has them.
bool in_range(PathFinder, int32_t from_x, int32_t from_y, int32_t x, int32_t y, int32_t range) {
	int32_t from_y_slot_storage = from_y;
	int32_t range_slot_storage = range;
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(range_slot_storage);
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(from_y_slot_storage);
	const int32_t side = range + range + 1;
	const auto all = static_cast<int32_t>(static_cast<uint32_t>(side) * static_cast<uint32_t>(side));
	for (int32_t k = 0; k < all; ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const Map map = the_map();
		const int32_t nx = civ3::map::wrap_coord(dx.get() + from_x, map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t ny = civ3::map::wrap_coord(dy.get() + from_y, map.height(), map.wrap_flags() & Map::wraps_y);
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
int32_t find_unit(PathFinder f) {
	civ3::storage_t<int32_t> next_storage{};
	civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t> first_next_storage{};
	civ3::Local<int32_t> first_next = civ3::local_view<int32_t>(first_next_storage);
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	civ3::map::tile_at(f.x(), f.y()).is_water();
	const IdList units = the_unit_list();
	const Unit u = civ3::find_unit(units, f.unit());
	if (!u) return -1;
	int32_t best = -1;
	for (int32_t k = 0; k < places(f); ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const Map map = the_map();
		const int32_t x = map::wrap_x(map, f.x() + dx.get());
		const int32_t y = map::wrap_y(map, f.y() + dy.get());
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		if (!explored(f, civ3::map::tile_at(x, y))) continue;
		if (f.kinds() & PathFinder::not_allied) {
			const bool sea = units::has_ability(u, UnitType::lethal_sea);
			const bool land = units::has_ability(u, UnitType::lethal_land);
			bool hit = false;
			for (auto id = civ3::map::first_unit_at(x, y, first_next.ptr());
			     id != -1;) {
				const Unit v = find_unit(units, id);
				if (v && units::bombard_may_hit(v, land, sea)) {
					hit = true;
					break;
				}
				id = tile_units::get(the_tile_units(), first_next.get(), first_next.ptr());
			}
			if (!hit) continue;
		}
		if (!map::in_bounds(map, x, y)) continue;
		const units::Stack s{next.ptr()};
		for (int32_t id = s.first(civ3::map::tile_at(x, y)); id != -1; id = s.after()) {
			const Unit v = civ3::find_unit(units, id);
			if (!v || v == u) continue;
			const uint32_t kinds = f.kinds();
			if (kinds & PathFinder::armed) {
				const bool armed = units::attack_strength(v) > 0 ||
				                   units::defence_strength(v) > 0 ||
				                   civ3::scenario::unit_type(v.type()).bombard_strength() > 0 ||
				                   units::has_ability(v, UnitType::nuclear);
				// The original also asks the cruise missile's ability of a
				// unit with a bombard strength, which decides nothing.
				if (!armed) continue;
			}
			if ((kinds & PathFinder::carriers) && !units::can_load(v, u)) continue;
			const int32_t owner = v.owner();
			if (!counts(f, owner) || left_out_as_ally(f, owner)) continue;
			if ((f.kinds() & PathFinder::with_ability) && !units::has_ability(v, f.ability())) continue;
			const int32_t p = f.player();
			if (!civ3::game::has_debug_bit(civ3::the_game(), sees_all) &&
			    !players::sees_tile(civ3::player(p), v.x(), v.y()) &&
			    !units::owner_on_military_map_of(v, p))
				continue;
			if (!units::is_visible_to(v, f.player(), 1)) continue;
			const int32_t searcher = f.player();
			const bool hidden = units::has_ability(v, UnitType::hidden_nationality) && searcher != -1 &&
			                    searcher != 0 && searcher != v.owner();
			if (best > (hidden ? 0 : v.owner())) continue;
			best = units::owner_seen_by(v, f.player());
		}
	}
	return best;
}

// The offsets are locals 8 and 4 below the entry esp.
int32_t find_city(PathFinder f) {
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	return walk(f, dx, dy, [&](int32_t x, int32_t y) {
		if (!explored(f, civ3::map::tile_at(x, y))) return -1;
		const int32_t owner = map::city_owner_at(x, y);
		if (owner < 0 || !counts(f, owner) || left_out_as_ally(f, owner)) return -1;
		if ((f.kinds() & PathFinder::with_improvement) &&
		    cities::count_improvements_with_flag(map::city_at(x, y), f.improvement_flags()) == 0)
			return -1;
		return owner;
	});
}

// The offsets are locals 8 and 4 below the entry esp.
int32_t find_tile(PathFinder f, uint32_t overlays, bool known_only) {
	civ3::storage_t<int32_t> dx_storage{};
	civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	return walk(f, dx, dy, [&](int32_t x, int32_t y) {
		if (!explored(f, civ3::map::tile_at(x, y))) return -1;
		bool has = civ3::map::tile_at(x, y).get_overlays(0) & overlays;
		if (!known_only && !has) has = civ3::map::tile_at(x, y).get_features() & overlays;
		if (!has) return -1;
		const int32_t territory = static_cast<uint8_t>(civ3::map::tile_at(x, y).get_territory());
		if (left_out_as_ally(f, territory)) return -1;
		if ((f.kinds() & PathFinder::no_city) && tile::has_city(civ3::map::tile_at(x, y))) return -1;
		return territory;
	});
}

} // namespace civ3::path_finder

namespace civ3::units {

bool bombard_may_hit(Unit u, bool lethal_land_, bool lethal_sea_) {
	if (defence_strength(u) <= 0) return false;
	const auto too_weak = [&] {
		const int32_t hp = max_hit_points(u) - u.damage();
		return hp < 0 || (hp <= most_hp && hp <= 1);
	};
	const int32_t kind = civ3::scenario::unit_type(u.type()).unit_class();
	if (kind == UnitType::land && !lethal_land_ && too_weak()) return false;
	if (civ3::scenario::unit_type(u.type()).unit_class() == UnitType::sea && !lethal_sea_ && too_weak()) return false;
	return true;
}

} // namespace civ3::units

