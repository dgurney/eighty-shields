#include "civ3/game/ai.h"

#include "ai_movement.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

#include <climits>
#include <array>
#include <utility>

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
namespace biq = civ3::biq;

using namespace civ3::units::ai_movement;

// The state of air superiority.
constexpr int32_t superiority = 0xf;

bool enemy(Unit u, int32_t player) {
	return static_cast<uint8_t>(u.is_enemy_of_player(player, true)) != 0;
}
int32_t citizens_of_race(City city, int32_t player) {
	return static_cast<int32_t>(
	    static_cast<uint32_t>(civ3::cities::count_citizens_of_race(city, civ3::player(player).race())));
}

// The tile within `range` of (x, y) that `value` gives the most, more than
// 0, in the order of neighbor_offset's (from 1), the first of the best; or
// none (-1, -1). The offsets stay at dx and dy.
template <class Range, class Value>
std::pair<int32_t, int32_t> best_in_range(int32_t x, int32_t y, Range&& range, Value&& value) {
	const Map map = civ3::the_map();
	int32_t dx{}, dy{};
	int32_t best = 0, bx = -1, by = -1;
	const auto tiles = [&] {
		const int32_t side = range() * 2 + 1;
		return side * side;
	};
	for (int32_t n = 1; n < tiles(); ++n) {
		civ3::map::neighbor_offset(n, civ3::local_view<int32_t>(dx).ptr(), civ3::local_view<int32_t>(dy).ptr());
		const int32_t tx = civ3::map::wrap_x(map, dx + x);
		const int32_t ty = civ3::map::wrap_y(map, dy + y);
		if (!civ3::map::in_bounds(map, tx, ty)) continue;
		const int32_t v = value(tx, ty);
		if (v > best) best = v, bx = tx, by = ty;
	}
	return {bx, by};
}

int32_t half_distance(const Map& map, int32_t x, int32_t y, int32_t ux, int32_t uy) {
	const uint32_t wraps = map.wrap_flags();
	const auto along = [](bool wrap, int32_t size, int32_t d) {
		if (d < 0) d = 0 - d;
		return wrap && d > size / 2 ? size - d : d;
	};
	const int32_t dx = along(wraps & Map::wraps_x, map.width(), x - ux);
	const int32_t dy = along(wraps & Map::wraps_y, map.height(), y - uy);
	return (dx + dy) / 2;
}

} // namespace

namespace civ3::units {

// The enemies' bombers (aircraft of some bombard strength) that the unit's
// owner sees and whose range reaches (x, y), by half the distances: 16 for
// each of an enemy's, 1 for each that is only hostile.
int32_t ai_air_threat_at(Unit u, int32_t x, int32_t y) {
	const IdList units = the_unit_list();
	const Map map = the_map();
	const Player owner = civ3::player(u.owner());
	int32_t threat = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v = find_unit(units, i);
		if (!v) continue;
		const biq::UnitType t = civ3::scenario::unit_type(v.type());
		if (t.unit_class() != biq::UnitType::air || t.bombard_strength() <= 0) continue;
		if (!is_visible_to(v, u.owner(), 1u)) continue;
		if (half_distance(map, x, y, v.x(), v.y()) > t.operational_range()) continue;
		if (civ3::players::is_enemy_unit(owner, v))
			threat = threat + 16;
		else if (players::is_hostile_unit(owner, v))
			threat = threat + 1;
	}
	return threat;
}

// What an aircraft risks at (x, y): 1 for a city of an enemy there with an
// air defence, and one more for each enemy aircraft it sees on air
// superiority (state 0xf) within half its range (at least 1, none for a
// range of 0), by half the distances.
int32_t ai_air_danger_at(Unit u, int32_t x, int32_t y) {
	int32_t danger = 0;
	if (const City city = map::city_at(x, y)) {
		const uint8_t holder = city.owner();
		if (int32_t{holder} != u.owner() && static_cast<uint8_t>(u.is_enemy_of_player(static_cast<int32_t>(holder), false)) &&
		    cities::air_defence(city) > 0)
			danger = 1;
	}
	const IdList units = the_unit_list();
	const Map map = the_map();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v = find_unit(units, i);
		if (!v) continue;
		if (!static_cast<uint8_t>(u.is_enemy_of_unit(v, false))) continue;
		if (civ3::scenario::unit_type(v.type()).unit_class() != biq::UnitType::air || v.state() != superiority) continue;
		if (!is_visible_to(v, u.owner(), 1u)) continue;
		const int32_t range = civ3::scenario::unit_type(v.type()).operational_range();
		const int32_t reach = range == 0 ? 0 : range / 2 > 1 ? range / 2 : 1;
		if (half_distance(map, x, y, v.x(), v.y()) <= reach) ++danger;
	}
	return danger;
}

// Whether the unit's owner holds a tile within 3 of the city on its
// landmass: one whose combat occupier, as the owner sees it, is the owner.
bool ai_holds_near_city(Unit u, City city) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Map map = the_map();
	const int16_t land = civ3::map::tile_at(map, city.x(), city.y()).get_landmass();
	for (int32_t n = 1; n < 0x31; ++n) {
		map::neighbor_offset(n, dx, dy);
		const uint32_t wraps = map.wrap_flags();
		const int32_t x = civ3::map::wrap_coord(city.x() + civ3::deref(dx), map.width(), wraps & Map::wraps_x);
		const int32_t y = civ3::map::wrap_coord(city.y() + civ3::deref(dy), map.height(), wraps & Map::wraps_y);
		if (!civ3::map::in_bounds(map, x, y)) continue;
		if (civ3::map::tile_at(map, x, y).get_landmass() != land) continue;
		const int32_t owner = u.owner();
		if (map::combat_occupier_at(x, y, owner, true) == owner) return true;
	}
	return false;
}

// Whether the unit can land on (x, y), or with `passengers` the units it
// carries can: none on impassable terrain, nor a wheeled one on terrain
// impassable to wheels. The walk of its tile's units keeps its next in the
// last argument's slot.
bool ai_can_drop_at(Unit u, int32_t x, int32_t y, bool passengers) {
	civ3::storage_t<int32_t> walk_storage = static_cast<int32_t>(passengers);
	const Map map = the_map();
	const auto blocked = [&](const Unit& w) {
		const Tile t = civ3::map::tile_at(map, x, y);
		const biq::Terrain r = civ3::the_scenario().terrains()[static_cast<int32_t>(t.terrain_type())];
		if (r.impassable()) return true;
		return has_ability(w, biq::UnitType::wheeled) && r.impassable_by_wheeled();
	};
	if (!passengers) return !blocked(u);
	const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	int32_t slot = -1;
	if (map::in_bounds(map, u.x(), u.y())) slot = walk.first(map::tile_at(u.x(), u.y()));
	const IdList units = the_unit_list();
	for (; slot != -1; slot = walk.after()) {
		const Unit w = find_unit(units, slot);
		if (w && w.container() == u.id() && blocked(w)) return false;
	}
	return true;
}

// What a strike at (x, y) is worth to the unit: the cost of the defender it
// would bombard, an enemy's of another race than its owner's, by its
// experience (half for green, twice for veteran, four times for elite) if it
// has an attack or a defence; none unless that is more than the unit's own
// cost.
int32_t ai_strike_value(Unit u, int32_t x, int32_t y) {
	const Unit d = fighter::bombard_defender(civ3::the_fighter(), u, x, y, u.owner(), true, true);
	if (!d) return 0;
	if (!static_cast<uint8_t>(u.is_enemy_of_unit(d, false))) return 0;
	if (d.race() == civ3::player(u.owner()).race()) return 0;
	const auto cost = [&](const Unit& v) {
		return civ3::players::unit_cost(civ3::player(v.owner()), v.type(), false);
	};
	int32_t value = cost(d);
	if (attack_strength(d) > 0 || defence_strength(d) > 0) {
		switch (static_cast<uint32_t>(d.experience())) {
		case 0: value /= 2; break;
		case 2: value = value + value; break;
		case 3: value = value * 4; break;
		default: break;
		}
	}
	return value > cost(u) ? value : 0;
}

// Checks diplomacy once when evaluating targets for a loaded missile transport.
int32_t ai_nuke_value(Unit u, City city, uint32_t checked) {
	civ3::storage_t<int32_t> dx_storage{};
	const Map map = the_map();
	const int32_t owner = city.owner();
	if (!enemy(u, owner)) return 0;
	if (static_cast<uint8_t>(checked)) {
		const int32_t attitude = players::attitude_toward(civ3::player(u.owner()), owner, false);
		if (attitude != (map.height() + map.width()) / 2 &&
		    civ3::player(u.owner()).relations()[owner][11] <= 0 &&
		    civ3::player(u.owner()).relations()[owner][12] <= 0)
			return 0;
	}
	civ3::storage_t<int32_t> dy_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const auto around = [&](int32_t n, auto&& visit) {
		map::neighbor_offset(n, dx, dy);
		const int32_t x = map::wrap_x(map, city.x() + civ3::deref(dx));
		const int32_t y = map::wrap_y(map, city.y() + civ3::deref(dy));
		return !civ3::map::in_bounds(map, x, y) || visit(x, y);
	};
	for (int32_t n = 1; n < 9; ++n) {
		const bool friendly_near = !around(n, [&](int32_t x, int32_t y) {
			const int32_t territory =
			    static_cast<uint8_t>(civ3::map::tile_at(map, x, y).get_territory());
			if (territory > 0 && !enemy(u, territory)) return false;
			const int32_t holder = map::holder_at(x, y, u.owner(), true);
			return holder <= 0 || enemy(u, holder);
		});
		if (friendly_near) return 0;
	}
	int32_t value = citizens_of_race(city, owner) * 2 + 1;
	value = value + city.yields()[City::commerce_net] + city.culture_income() * 2 + city.yields()[City::shields_net];
	for (int32_t n = 0; n < 9; ++n) {
		around(n, [&](int32_t x, int32_t y) {
			value = value + map::count_units_at(x, y, 0, u.owner(), -1, -1);
			const Tile t = civ3::map::tile_at(map, x, y);
			if (!t.has_road(0)) return true;
			const auto resource = civ3::tile::resource_visible_to(t, owner);
			if (resource == -1) return true;
			const biq::Resource good = civ3::the_scenario().resources()[resource];
			if (civ3::biq::resource::is_strategic(good))
				value = value + players::strategic_value(civ3::player(owner), resource, false, false) / 40;
			else if (civ3::biq::resource::is_luxury(good))
				value = value + players::luxury_value(civ3::player(owner), resource, false, false) / 80;
			return true;
		});
	}
	if (players::count_wonders_with_small_flag(civ3::player(owner), 0x40, City{0}) > 0) value /= 2;
	return civ3::checked_div(value, citizens_of_race(city, u.owner()) + 1, "unit_ai_nuke_value");
}

// The cruise missiles' move function (strategy bit 5): it strikes the tile
// within its bombard range that its strike value gives the most, or else
void ai_cruise_missile(Unit u) {
	const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return civ3::scenario::unit_type(u.type()).bombard_range().get(); }, [&](int32_t tx, int32_t ty) { return ai_strike_value(u, tx, ty); });
	civ3::units::set_escortee(u, -1);
	if (x != -1) units::bombard(u, x, y);
	else set_state(u, 1);
}

// The tactical nukes' move function (strategy bit 15): it strikes the
// enemy city within its bombard range of the highest nuclear value, or
// boards the first naval missile transport (strategy bit 17) on its tile
void ai_nuke(Unit u) {
	const Map map = the_map();
	const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return civ3::scenario::unit_type(u.type()).bombard_range().get(); }, [&](int32_t tx, int32_t ty) {
		    const City city = map::city_at(tx, ty);
		    if (!city || city.owner() == u.owner()) return 0;
		    return ai_nuke_value(u, city, 1u);
	    });
	if (x != -1) {
		civ3::units::set_escortee(u, -1);
		units::bombard(u, x, y);
		return;
	}
	if (map::in_bounds(map, u.x(), u.y())) {
		const IdList units = the_unit_list();
		const TileUnits list = the_tile_units();
		civ3::storage_t<int32_t> next_storage{};
		const gaddr<int32_t> next = civ3::local_view<int32_t>(next_storage).ptr();
		const Tile t = civ3::map::tile_at(map, u.x(), u.y());
		int32_t id = tile_units::get(list, static_cast<int32_t>(t.get_unit()), next);
		while (id != -1) {
			const Unit carrier = find_unit(units, id);
			if (carrier && strategy(carrier.type(), 17) && can_load(carrier, u)) {
				civ3::units::set_escortee(u, -1);
				load(u, carrier);
				return;
			}
			const int32_t slot = civ3::deref(next);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				civ3::deref(next) = list.slots()[slot].next();
				id = list.slots()[slot].unit();
			} else {
				civ3::deref(next) = -1;
				id = list.no_unit();
			}
		}
	}
	civ3::units::set_escortee(u, -1);
	set_state(u, 1);
}

// The ICBMs' move function (strategy bit 16): it strikes the city of
// another player of the highest nuclear value anywhere, the first of the
// best, or else fortifies.
void ai_icbm(Unit u) {
	const IdList cities = the_city_list();
	int32_t best = 0, x = -1, y = -1;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() == u.owner()) continue;
		const int32_t value = ai_nuke_value(u, city, 1u);
		if (value > best) best = value, x = city.x(), y = city.y();
	}
	civ3::units::set_escortee(u, -1);
	if (civ3::map::in_bounds(the_map(), x, y)) units::bombard(u, x, y);
	else set_state(u, 1);
}

// The original checks the target tile before querying each neighboring tile.
int32_t ai_airdrop_value(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	const int32_t land = static_cast<int16_t>(civ3::map::tile_at(map, x, y).get_landmass());
	const uint32_t aircraft = civ3::scenario::unit_type(u.type()).unit_class() == 2;
	if (!ai_can_drop_at(u, x, y, aircraft != 0)) return 0;
	const int32_t holder = map::holder_at(x, y, u.owner(), true);
	if (holder != -1 && holder != u.owner()) return 0;
	int32_t value = 0;
	const civ3::Bytes homes(civ3::player(u.owner()).unknown_1608());
	if (const City home{the_city_list().object(homes.at<int32_t>(static_cast<uint32_t>(land) * sizeof(int32_t))).as<City>()}; home) {
		value = civ3::checked_div(0x400, map::distance(map, x, y, home.x(), home.y()), "unit_ai_airdrop_value");
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t tx = map::wrap_x(map, civ3::deref(dx) + x);
			const int32_t ty = map::wrap_y(map, civ3::deref(dy) + y);
			if (civ3::map::in_bounds(map, x, y) && map::combat_occupier_at(tx, ty, u.owner(), true) == -1) value = value + 1;
		}
	}
	const Tile t = civ3::map::tile_at(map, x, y);
	int32_t worth = t.has_railroad(0) ? 0x11 : 1;
	if (t.has_road(0)) worth = worth + 8;
	if (t.has_irrigation(0)) worth = worth + 8;
	if (t.has_mine(0)) worth = worth + 0x40;
	if (t.has_radar(0) || t.has_airfield(0)) worth = worth + 0x20;
	if (tile::has_colony(t)) worth = worth + 0x40;
	if (t.get_features() & (1u << 17)) worth = worth * 2;
	const auto resource = civ3::tile::resource_visible_to(t, holder);
	if (resource != -1 && resource == civ3::tile::resource_visible_to(t, u.owner())) {
		const biq::Resource good = civ3::the_scenario().resources()[resource];
		if (civ3::biq::resource::is_strategic(good)) worth = worth + 0x200;
		else if (civ3::biq::resource::is_luxury(good)) worth = worth + 0x100;
	}
	const uint32_t territory = static_cast<uint8_t>(t.get_territory());
	const Player owner = civ3::player(u.owner());
	// Unclaimed territory is the byte 255. The original indexed reads
	// at player+0xd30+255 and player+0xeb0+4*255 reach these two fields.
	const bool hostile = territory == 255
	    ? (static_cast<uint32_t>(owner.unknown_db0()[31].get()) >> 24) || (owner.password().bytes()[0xa8] & 0x20)
	    : owner.at_war()[territory] || (owner.contact()[territory] & 0x20);
	if (!hostile) worth /= 8;
	value = value + worth;
	const uint32_t flags = the_game().flags();
	if (((flags & 0x1800) && map::count_units_at(x, y, 0x12, u.owner(), -1, -1) > 0) ||
	    ((flags & 0x2000) && static_cast<uint32_t>(civ3::map::tile_at(map, x, y).has_victory_location()) & 0xFF) ||
	    ((flags & 0x24000) && map::count_units_at(x, y, 0x13, u.owner(), -1, -1) > 0))
		value = value + 0x100;
	return value;
}

// Transport targets favor tiles the passengers can reach and use after landing.
void ai_air_transport(Unit u) {
	const Map map = the_map();
	const auto carried = [&] { return civ3::units::carried_count(u); };
	const auto set_down = [&] {
		if (carried() > 0) disembark_passengers(u, u.x(), u.y());
	};
	const auto stay = [&] {
		set_down();
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	if (u.damage() > 0) return stay();
	if (can_airdrop(u)) {
		const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return civ3::scenario::unit_type(u.type()).operational_range().get(); }, [&](int32_t tx, int32_t ty) {
			    if (ai_air_danger_at(u, tx, ty)) return 0;
			    return ai_airdrop_value(u, tx, ty);
		    });
		if (x != -1) {
			civ3::units::set_escortee(u, -1);
			airdrop(u, x, y);
			return;
		}
	}
	const IdList cities = the_city_list();
	const civ3::Bytes homes(civ3::player(u.owner()).unknown_1608());
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
		                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() != u.owner() || !static_cast<uint8_t>(city.enough_defenders()) ||
		    !in_rebase_range(u, city.x(), city.y()))
			continue;
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City home{cities.object(homes.at<int32_t>(static_cast<uint32_t>(k) * sizeof(int32_t))).as<City>()};
			if (!home) continue;
			const int32_t dy = map::distance_y(map, city.y(), home.y());
			const int32_t dx = map::distance_x(map, city.x(), home.x());
			if ((dx + dy) / 2 > civ3::scenario::unit_type(u.type()).operational_range()) continue;
			if (here(city.x(), city.y())) {
				tx = city.x(), ty = city.y();
				break;
			}
			int32_t value = map::count_units_at(city.x(), city.y(), 2, 0, -1, -1) + 1;
			value = value + map::count_units_at(city.x(), city.y(), 2, 1, -1, -1);
			if (map::count_units_at(city.x(), city.y(), 2, 9, -1, -1) == 0) value = value * 2;
			const Continent continent = civ3::the_map().continents()[k];
			if (continent.tile_count() > 0x15) value = value * 2;
			if (value > best) best = value, tx = city.x(), ty = city.y();
		}
		if (here(tx, ty)) break;
	}
	if (!civ3::map::in_bounds(map, tx, ty) || here(tx, ty)) return stay();
	civ3::units::set_escortee(u, -1);
	rebase(u, tx, ty);
	set_down();
}

// 0x0044f400 reuses the last path length on the fallback pass.
// If the first pass never searched, there is no length to reuse.
civ3::MapBuilding ai_captive_home(Unit u) {
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	const IdList places = civ3::the_victory_location_list();
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const auto race = [&](int32_t q) { return civ3::player(q).race(); };
	const auto alliance = [&](int32_t q) { return biq::game_setup::civ_alliance(setup, race(q)); };
	const auto may_enter = [&](civ3::MapBuilding b) {
		const int32_t holder = map::holder_at(b.x(), b.y(), u.owner(), true);
		if (alliance(u.owner())) {
			const int32_t theirs = alliance(holder);
			if (alliance(u.owner()) == theirs) return true;
		}
		if (holder == -1) return true;
		return holder == u.owner() && map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) <= 1;
	};
	int32_t nearest = 9999;
	bool searched = false;
	civ3::MapBuilding found{0};
	for (int32_t id = 0; id <= places.last(); ++id) {
		const civ3::MapBuilding b{places.object(id).as<civ3::MapBuilding>()};
		if (!b || map::tile_at(b.x(), b.y()).get_landmass() != land || !may_enter(b)) continue;
		if (u.x() == b.x() && u.y() == b.y()) continue;
		const int32_t direction = trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), b.x(), b.y(), u, u.owner(), 1u, length);
		searched = true;
		if (direction > 0 && civ3::deref(length) < nearest) nearest = civ3::deref(length), found = b;
	}
	if (found || !searched) return found;
	const int32_t last = civ3::deref(length);
	for (int32_t id = 0; id <= places.last(); ++id) {
		const civ3::MapBuilding b{places.object(id).as<civ3::MapBuilding>()};
		if (!b || !may_enter(b) || (u.x() == b.x() && u.y() == b.y())) continue;
		if (last < nearest) nearest = last, found = b;
	}
	return found;
}

// Where the unit fortifies its air defence: its state 0xf, its escortee
// let go.
void air_guard(Unit u) {
	civ3::units::set_escortee(u, -1);
	set_state(u, 0xf);
}

// An aircraft's strike on (x, y): a precision strike (air mission bit 4,
// its owner knowing the tech of flag 0x80) on a city that is not its
// owner's city of that landmass (the 0x1608 array) and is larger than
// size 1 or has improvements of the kind its query asks, else a
// bombardment.
void strike(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	const City city = map::city_at(x, y);
	if ((civ3::scenario::unit_type(u.type()).actions()[biq::UnitType::air_missions] & 0x10) &&
	    units::can_precision_strike(u) && city) {
		const int32_t land =
		    static_cast<int16_t>(civ3::map::tile_at(map, city.x(), city.y()).get_landmass());
		const civ3::Bytes homes(civ3::player(u.owner()).unknown_1608());
		if (city.id() != homes.at<int32_t>(static_cast<uint32_t>(land) * sizeof(int32_t)) &&
		    (city.population().size() > 1 || static_cast<uint8_t>(civ3::cities::has_improvements(city)))) {
			civ3::units::set_escortee(u, -1);
			precision_strike(u, x, y);
			return;
		}
	}
	civ3::units::set_escortee(u, -1);
	units::bombard(u, x, y);
}

// Rebase according to enemy threat per defender, breaking ties in search order.
void ai_air_defence(Unit u) {
	const Map map = the_map();
	set_state(u, 0);
	if (u.damage() > 0) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
		return;
	}
	const auto guarding = [&](int32_t x, int32_t y) {
		return players::units_in_state_at(civ3::player(u.owner()), 0xf, x, y);
	};
	const auto threat = [&](int32_t x, int32_t y) {
		return ai_air_threat_at(u, x, y);
	};
	if (const City city = map::city_at(u.x(), u.y());
	    city && static_cast<uint8_t>(city.enough_defenders())) {
		auto need = static_cast<int32_t>(city.is_city_or_larger());
		need = need < 1 ? 1 : static_cast<int32_t>(city.is_city_or_larger());
		if (guarding(u.x(), u.y()) < need) return air_guard(u);
	}
	int32_t best = 0, tx = -1, ty = -1;
	const auto weigh = [&](int32_t x, int32_t y) {
		const int32_t danger = threat(x, y) + 1;
		const bool here = u.x() == x && u.y() == y;
		const int32_t guards = map::count_units_at(x, y, 2, 7, -1, -1);
		const int32_t value = civ3::checked_div(danger, guards + (here ? 0 : 1), "unit_ai_air_defence");
		if (value > best) best = value, tx = x, ty = y;
	};
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (city && city.owner() == u.owner() && static_cast<uint8_t>(city.enough_defenders()) &&
		    in_rebase_range(u, city.x(), city.y()))
			weigh(city.x(), city.y());
	}
	const IdList units = the_unit_list();
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit carrier = find_unit(units, id);
		if (carrier && carrier.owner() == u.owner() && can_load(carrier, u) &&
		    in_rebase_range(u, carrier.x(), carrier.y()) &&
		    static_cast<uint8_t>(carrier.escorter_here()))
			weigh(carrier.x(), carrier.y());
	}
	const IdList bases = civ3::the_airbase_list();
	for (int32_t id = 0; id <= bases.last(); ++id) {
		const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
		if (b && b.owner() == u.owner() && in_rebase_range(u, b.x(), b.y()) &&
		    map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) >= 2)
			weigh(b.x(), b.y());
	}
	if (civ3::map::in_bounds(map, tx, ty) && (u.x() != tx || u.y() != ty)) {
		civ3::units::set_escortee(u, -1);
		rebase(u, tx, ty);
		return;
	}
	if ((u.status() & 4) && !has_ability(u, 2)) return air_guard(u);
	const biq::UnitType type = civ3::scenario::unit_type(u.type());
	if (!(type.actions()[biq::UnitType::air_missions] & 1) || type.bombard_strength() <= 0) return air_guard(u);
	const int32_t guards = guarding(u.x(), u.y());
	if (threat(u.x(), u.y()) > guards) return air_guard(u);
	const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return civ3::scenario::unit_type(u.type()).operational_range().get(); }, [&](int32_t bx, int32_t by) {
		    const int32_t value = ai_bombard_value(u, bx, by, 1u);
		    const int32_t danger = ai_air_danger_at(u, bx, by);
		    return civ3::checked_div(value, danger + 1, "unit_ai_air_defence");
	    });
	if (x == -1) return air_guard(u);
	strike(u, x, y);
}

// Rebase scores depend on the kind of base and the cities it can reach.
void ai_air_bombard(Unit u) {
	// The calls are at each original's depth: the strike's confirmation
	// builds a popup whose destructor puts a field that may be unset, what
	// the stack held there, into object_arena.
	const Map map = the_map();
	const auto fortify = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	if (u.damage() > 0) return fortify();
	int32_t bx = -1, by = -1;
	if (!(u.status() & 4) || has_ability(u, 2)) {
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
		const auto tiles = [&] {
			const int32_t side = civ3::scenario::unit_type(u.type()).operational_range() * 2 + 1;
			return side * side;
		};
		int32_t best = 0;
		for (int32_t n = 1; n < tiles(); ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map::wrap_x(map, u.x() + civ3::deref(dx));
			const int32_t y = map::wrap_y(map, u.y() + civ3::deref(dy));
			if (!map::in_bounds(map, x, y)) continue;
			const int32_t value = ai_bombard_value(u, x, y, 1u);
			const int32_t danger = ai_air_danger_at(u, x, y);
			const int32_t v = civ3::checked_div(value, danger + 1, "unit_ai_air_bombard");
			if (v > best) best = v, bx = x, by = y;
		}
	}
	const auto attack = [&] {
		if (civ3::map::in_bounds(map, bx, by)) return strike(u, bx, by);
		fortify();
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto rebase_to = [&](int32_t x, int32_t y) {
		civ3::units::set_escortee(u, -1);
		rebase(u, x, y);
	};
	const IdList cities = the_city_list();
	const IdList units = the_unit_list();
	const IdList bases = civ3::the_airbase_list();
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
		                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
	};
	const Player owner = civ3::player(u.owner());
	const auto bombers = [&](int32_t x, int32_t y) { return map::count_units_at(x, y, 2, 6, -1, -1); };
	// The fronts' rating of a base at (x, y), `near` its test of a city.
	int32_t best = 0, tx = -1, ty = -1;
	const auto rate = [&](int32_t x, int32_t y, auto&& near) {
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City home{cities.object(owner.unknown_1608()[k]).as<City>()};
			if (!home || !ai_holds_near_city(u, home) || !near(home))
				continue;
			const int32_t count = owner.cities_on_landmass()[k];
			const uint32_t flags = static_cast<uint32_t>(owner.unknown_1600()[k]);
			int32_t v = (flags & 2) ? count + 2 : count + 1;
			if (flags & 1) v = v * 2;
			const int32_t there = here(x, y) ? 1 : 0;
			if (there + v - bombers(x, y) < 1) v = 1;
			else v = v + there - bombers(x, y);
			if (v > best) best = v, tx = x, ty = y;
		}
	};
	const auto within = [&](int32_t x, int32_t y) {
		return [&, x, y](City home) {
			const int32_t dy = map::distance_y(map, y, home.y());
			const int32_t dx = map::distance_x(map, x, home.x());
			return (dx + dy) / 2 <= civ3::scenario::unit_type(u.type()).operational_range();
		};
	};
	// The end of a search that found a base, which bombards its target
	// without a precision strike.
	const auto settle = [&] {
		if (!here(tx, ty)) return rebase_to(tx, ty);
		if (!civ3::map::in_bounds(map, bx, by)) return fortify();
		civ3::units::set_escortee(u, -1);
		units::bombard(u, bx, by);
	};
	const auto carrier_takes = [&](Unit carrier) {
		return carrier && carrier.owner() == u.owner() && can_load(carrier, u) &&
		       static_cast<uint8_t>(carrier.escorter_here()) &&
		       in_rebase_range(u, carrier.x(), carrier.y());
	};
	if (cities.last() >= 0) {
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || city.owner() != u.owner() || !static_cast<uint8_t>(city.enough_defenders()) ||
			    !in_rebase_range(u, city.x(), city.y()))
				continue;
			rate(city.x(), city.y(), [&](City home) {
				const int32_t range = civ3::scenario::unit_type(u.type()).operational_range();
				return civ3::map::distance_sum(map, city.x(), city.y(), home.x(), home.y()) <= range;
			});
		}
		if (civ3::map::in_bounds(map, tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (units.last() >= 0) {
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit carrier = find_unit(units, id);
			if (carrier_takes(carrier)) rate(carrier.x(), carrier.y(), within(carrier.x(), carrier.y()));
		}
		if (civ3::map::in_bounds(map, tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (bases.last() >= 0) {
		for (int32_t id = 0; id <= bases.last(); ++id) {
			const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
			if (!b || b.owner() != u.owner() || map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) <= 1 ||
			    !in_rebase_range(u, b.x(), b.y()))
				continue;
			rate(b.x(), b.y(), within(b.x(), b.y()));
		}
		if (civ3::map::in_bounds(map, tx, ty)) return settle();
	}
	const auto exposed = [&] {
		if (!civ3::map::in_bounds(map, bx, by)) return true;
		if (const City city = map::city_at(u.x(), u.y());
		    city && !static_cast<uint8_t>(city.enough_defenders()))
			return true;
		if (const Unit carrier{units.object(u.container()).as<Unit>()};
		    carrier && !static_cast<uint8_t>(carrier.escorter_here()))
			return true;
		if (!civ3::map::tile_at(map, u.x(), u.y()).has_airfield(0)) return false;
		const int16_t id = static_cast<int16_t>(
		    civ3::map::tile_at(map, u.x(), u.y()).get_building());
		const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
		return b && map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) < 2;
	};
	if (exposed()) {
		int32_t nearest = 9999;
		tx = -1, ty = -1;
		const auto toward_enemies = [&](int32_t x, int32_t y) {
			for (int32_t p = 1; p < 32; ++p) {
				if (!(the_game().player_bits() & civ3::bit(civ3::player(p).id())) || !static_cast<uint8_t>(u.is_enemy_of_player(p, false)))
					continue;
				if (civ3::map::nearest_city(x, y, p, -1, -1, -1, civ3::City(0)) &&
				    civ3::map::nearest_city_steps() < nearest)
					nearest = civ3::map::nearest_city_steps(), tx = x, ty = y;
			}
		};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || city.owner() != u.owner()) continue;
			const int32_t there = here(city.x(), city.y()) ? 1 : 0;
			if (bombers(city.x(), city.y()) > there + 2 || !static_cast<uint8_t>(city.enough_defenders()) ||
			    !in_rebase_range(u, city.x(), city.y()))
				continue;
			toward_enemies(city.x(), city.y());
		}
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit carrier = find_unit(units, id);
			if (carrier_takes(carrier)) toward_enemies(carrier.x(), carrier.y());
		}
		for (int32_t id = 0; id <= bases.last(); ++id) {
			const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
			if (!b || b.owner() != u.owner()) continue;
			const int32_t there = here(b.x(), b.y()) ? 1 : 0;
			if (bombers(b.x(), b.y()) > there + 2 ||
			    map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) <= 1 ||
			    !in_rebase_range(u, b.x(), b.y()))
				continue;
			toward_enemies(b.x(), b.y());
		}
		if (civ3::map::in_bounds(map, tx, ty) && !here(tx, ty)) return rebase_to(tx, ty);
	}
	attack();
}

} // namespace civ3::units
