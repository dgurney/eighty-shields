#include "civ3/game/ai.h"

#include "ai_movement.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/global.h"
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
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
namespace biq = civ3::biq;

using namespace civ3::units::ai_movement;

// The state of air superiority.
constexpr int32_t superiority = 0xf;

bool enemy(Unit* u, int32_t player) {
	return static_cast<uint8_t>(u->is_enemy_of_player(player, true)) != 0;
}
int32_t citizens_of_race(City* city, int32_t player) {
	return static_cast<int32_t>(
	    static_cast<uint32_t>(city->count_citizens_of_race(civ3::player(player)->race)));
}

// The tile within `range` of (x, y) that `value` gives the most, more than
// 0, in the order of neighbor_offset's (from 1), the first of the best; or
// none (-1, -1). The offsets stay at dx and dy.
template <class Range, class Value>
std::pair<int32_t, int32_t> best_in_range(int32_t x, int32_t y, Range&& range, Value&& value) {
	Map* map = &civ3::the_map();
	int32_t dx{}, dy{};
	int32_t best = 0, bx = -1, by = -1;
	const auto tiles = [&] {
		const int32_t side = range() * 2 + 1;
		return side * side;
	};
	for (int32_t n = 1; n < tiles(); ++n) {
		civ3::map::neighbor_offset(n, &dx, &dy);
		const int32_t tx = map->wrap_x(dx + x);
		const int32_t ty = map->wrap_y(dy + y);
		if (!map->in_bounds(tx, ty)) continue;
		const int32_t v = value(tx, ty);
		if (v > best) best = v, bx = tx, by = ty;
	}
	return {bx, by};
}

int32_t half_distance(Map* map, int32_t x, int32_t y, int32_t ux, int32_t uy) {
	const uint32_t wraps = map->wrap_flags;
	const auto along = [](bool wrap, int32_t size, int32_t d) {
		if (d < 0) d = 0 - d;
		return wrap && d > size / 2 ? size - d : d;
	};
	const int32_t dx = along(wraps & Map::wraps_x, map->width, x - ux);
	const int32_t dy = along(wraps & Map::wraps_y, map->height, y - uy);
	return (dx + dy) / 2;
}

} // namespace

// The enemies' bombers (aircraft of some bombard strength) that the unit's
// owner sees and whose range reaches (x, y), by half the distances: 16 for
// each of an enemy's, 1 for each that is only hostile.
int32_t civ3::Unit::ai_air_threat_at(int32_t x, int32_t y) {
	Unit* u = this;
	IdList* units = &the_unit_list();
	Map* map = &the_map();
	Player* owner = civ3::player(u->owner);
	int32_t threat = 0;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* v = find_unit(units, i);
		if (!v) continue;
		biq::UnitType* t = civ3::scenario::unit_type(v->type);
		if (t->unit_class != biq::UnitType::air || t->bombard_strength <= 0) continue;
		if (!v->is_visible_to(u->owner, 1u)) continue;
		if (half_distance(map, x, y, v->x, v->y) > t->operational_range) continue;
		if (owner->is_enemy_unit(v))
			threat = threat + 16;
		else if (owner->is_hostile_unit(v))
			threat = threat + 1;
	}
	return threat;
}

// What an aircraft risks at (x, y): 1 for a city of an enemy there with an
// air defence, and one more for each enemy aircraft it sees on air
// superiority (state 0xf) within half its range (at least 1, none for a
// range of 0), by half the distances.
int32_t civ3::Unit::ai_air_danger_at(int32_t x, int32_t y) {
	Unit* u = this;
	int32_t danger = 0;
	if (City* city = map::city_at(x, y)) {
		const uint8_t holder = city->owner;
		if (int32_t{holder} != u->owner && static_cast<uint8_t>(u->is_enemy_of_player(static_cast<int32_t>(holder), false)) &&
		    city->air_defence() > 0)
			danger = 1;
	}
	IdList* units = &the_unit_list();
	Map* map = &the_map();
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* v = find_unit(units, i);
		if (!v) continue;
		if (!static_cast<uint8_t>(u->is_enemy_of_unit(v, false))) continue;
		if (civ3::scenario::unit_type(v->type)->unit_class != biq::UnitType::air || v->state != superiority) continue;
		if (!v->is_visible_to(u->owner, 1u)) continue;
		const int32_t range = civ3::scenario::unit_type(v->type)->operational_range;
		const int32_t reach = range == 0 ? 0 : range / 2 > 1 ? range / 2 : 1;
		if (half_distance(map, x, y, v->x, v->y) <= reach) ++danger;
	}
	return danger;
}

// Whether the unit's owner holds a tile within 3 of the city on its
// landmass: one whose combat occupier, as the owner sees it, is the owner.
bool civ3::Unit::ai_holds_near_city(City* city) {
	Unit* u = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	Map* map = &the_map();
	const int16_t land = map->tile_at(city->x, city->y)->get_landmass();
	for (int32_t n = 1; n < 0x31; ++n) {
		map::neighbor_offset(n, dx, dy);
		const uint32_t wraps = map->wrap_flags;
		const int32_t x = civ3::map::wrap_coord(city->x + (*dx), map->width, wraps & Map::wraps_x);
		const int32_t y = civ3::map::wrap_coord(city->y + (*dy), map->height, wraps & Map::wraps_y);
		if (!map->in_bounds(x, y)) continue;
		if (map->tile_at(x, y)->get_landmass() != land) continue;
		const int32_t owner = u->owner;
		if (map::combat_occupier_at(x, y, owner, true) == owner) return true;
	}
	return false;
}

// Whether the unit can land on (x, y), or with `passengers` the units it
// carries can: none on impassable terrain, nor a wheeled one on terrain
// impassable to wheels. The walk of its tile's units keeps its next in the
// last argument's slot.
bool civ3::Unit::ai_can_drop_at(int32_t x, int32_t y, bool passengers) {
	Unit* u = this;
	int32_t walk_storage = static_cast<int32_t>(passengers);
	Map* map = &the_map();
	const auto blocked = [&](Unit* w) {
		Tile* t = map->tile_at(x, y);
		biq::Terrain* r = &civ3::the_scenario().terrains[static_cast<int32_t>(t->terrain_type())];
		if (r->impassable) return true;
		return w->has_ability(biq::UnitType::wheeled) && r->impassable_by_wheeled;
	};
	if (!passengers) return !blocked(u);
	const units::Stack walk{&walk_storage};
	int32_t slot = -1;
	if (map->in_bounds(u->x, u->y)) slot = walk.first(map::tile_at(u->x, u->y));
	IdList* units = &the_unit_list();
	for (; slot != -1; slot = walk.after()) {
		Unit* w = find_unit(units, slot);
		if (w && w->container == u->id && blocked(w)) return false;
	}
	return true;
}

// What a strike at (x, y) is worth to the unit: the cost of the defender it
// would bombard, an enemy's of another race than its owner's, by its
// experience (half for green, twice for veteran, four times for elite) if it
// has an attack or a defence; none unless that is more than the unit's own
// cost.
int32_t civ3::Unit::ai_strike_value(int32_t x, int32_t y) {
	Unit* u = this;
	Unit* d = civ3::the_fighter().bombard_defender(u, x, y, u->owner, true, true);
	if (!d) return 0;
	if (!static_cast<uint8_t>(u->is_enemy_of_unit(d, false))) return 0;
	if (d->race == civ3::player(u->owner)->race) return 0;
	const auto cost = [&](Unit* v) {
		return civ3::player(v->owner)->unit_cost(v->type, false);
	};
	int32_t value = cost(d);
	if (d->attack_strength() > 0 || d->defence_strength() > 0) {
		switch (static_cast<uint32_t>(d->experience)) {
		case 0: value /= 2; break;
		case 2: value = value + value; break;
		case 3: value = value * 4; break;
		default: break;
		}
	}
	return value > cost(u) ? value : 0;
}

// Checks diplomacy once when evaluating targets for a loaded missile transport.
int32_t civ3::Unit::ai_nuke_value(City* city, uint32_t checked) {
	Unit* u = this;
	int32_t dx_storage{};
	Map* map = &the_map();
	const int32_t owner = city->owner;
	if (!enemy(u, owner)) return 0;
	if (static_cast<uint8_t>(checked)) {
		const int32_t attitude = civ3::player(u->owner)->attitude_toward(owner, false);
		if (attitude != (map->height + map->width) / 2 &&
		    civ3::player(u->owner)->relations[owner][11] <= 0 &&
		    civ3::player(u->owner)->relations[owner][12] <= 0)
			return 0;
	}
	int32_t dy_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	const auto around = [&](int32_t n, auto&& visit) {
		map::neighbor_offset(n, dx, dy);
		const int32_t x = map->wrap_x(city->x + (*dx));
		const int32_t y = map->wrap_y(city->y + (*dy));
		return !map->in_bounds(x, y) || visit(x, y);
	};
	for (int32_t n = 1; n < 9; ++n) {
		const bool friendly_near = !around(n, [&](int32_t x, int32_t y) {
			const int32_t territory =
			    static_cast<uint8_t>(map->tile_at(x, y)->get_territory());
			if (territory > 0 && !enemy(u, territory)) return false;
			const int32_t holder = map::holder_at(x, y, u->owner, true);
			return holder <= 0 || enemy(u, holder);
		});
		if (friendly_near) return 0;
	}
	int32_t value = citizens_of_race(city, owner) * 2 + 1;
	value = value + city->yields[City::commerce_net] + city->culture_income * 2 + city->yields[City::shields_net];
	for (int32_t n = 0; n < 9; ++n) {
		around(n, [&](int32_t x, int32_t y) {
			value = value + map::count_units_at(x, y, 0, u->owner, -1, -1);
			Tile* t = map->tile_at(x, y);
			if (!t->has_road(0)) return true;
			const auto resource = t->resource_visible_to(owner);
			if (resource == -1) return true;
			biq::Resource* good = &civ3::the_scenario().resources[resource];
			if (good->is_strategic())
				value = value + civ3::player(owner)->strategic_value(resource, false, false) / 40;
			else if (good->is_luxury())
				value = value + civ3::player(owner)->luxury_value(resource, false, false) / 80;
			return true;
		});
	}
	if (civ3::player(owner)->count_wonders_with_small_flag(0x40, nullptr) > 0) value /= 2;
	return civ3::checked_div(value, citizens_of_race(city, u->owner) + 1, "Unit::ai_nuke_value");
}

// The cruise missiles' move function (strategy bit 5): it strikes the tile
// within its bombard range that its strike value gives the most, or else
void civ3::Unit::ai_cruise_missile() {
	Unit* u = this;
	const auto [x, y] = best_in_range(u->x, u->y, [&] { return civ3::scenario::unit_type(u->type)->bombard_range; }, [&](int32_t tx, int32_t ty) { return u->ai_strike_value(tx, ty); });
	u->set_escortee(-1);
	if (x != -1) u->bombard(x, y);
	else u->set_state(1);
}

// The tactical nukes' move function (strategy bit 15): it strikes the
// enemy city within its bombard range of the highest nuclear value, or
// boards the first naval missile transport (strategy bit 17) on its tile
void civ3::Unit::ai_nuke() {
	Unit* u = this;
	Map* map = &the_map();
	const auto [x, y] = best_in_range(u->x, u->y, [&] { return civ3::scenario::unit_type(u->type)->bombard_range; }, [&](int32_t tx, int32_t ty) {
		    City* city = map::city_at(tx, ty);
		    if (!city || city->owner == u->owner) return 0;
		    return u->ai_nuke_value(city, 1u);
	    });
	if (x != -1) {
		u->set_escortee(-1);
		u->bombard(x, y);
		return;
	}
	if (map->in_bounds(u->x, u->y)) {
		IdList* units = &the_unit_list();
		TileUnits* list = &the_tile_units();
		int32_t next_storage{};
		int32_t* const next = &next_storage;
		Tile* t = map->tile_at(u->x, u->y);
		int32_t id = list->get(static_cast<int32_t>(t->get_unit()), next);
		while (id != -1) {
			Unit* carrier = find_unit(units, id);
			if (carrier && strategy(carrier->type, 17) && carrier->can_load(u)) {
				u->set_escortee(-1);
				u->load(carrier);
				return;
			}
			const int32_t slot = (*next);
			if (list->slots && slot >= 0 && slot <= list->last) {
				(*next) = list->slots[slot].next;
				id = list->slots[slot].unit;
			} else {
				(*next) = -1;
				id = list->no_unit;
			}
		}
	}
	u->set_escortee(-1);
	u->set_state(1);
}

// The ICBMs' move function (strategy bit 16): it strikes the city of
// another player of the highest nuclear value anywhere, the first of the
// best, or else fortifies.
void civ3::Unit::ai_icbm() {
	Unit* u = this;
	IdList* cities = &the_city_list();
	int32_t best = 0, x = -1, y = -1;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner == u->owner) continue;
		const int32_t value = u->ai_nuke_value(city, 1u);
		if (value > best) best = value, x = city->x, y = city->y;
	}
	u->set_escortee(-1);
	if (the_map().in_bounds(x, y)) u->bombard(x, y);
	else u->set_state(1);
}

// The original checks the target tile before querying each neighboring tile.
int32_t civ3::Unit::ai_airdrop_value(int32_t x, int32_t y) {
	Unit* u = this;
	Map* map = &the_map();
	const int32_t land = static_cast<int16_t>(map->tile_at(x, y)->get_landmass());
	const uint32_t aircraft = civ3::scenario::unit_type(u->type)->unit_class == 2;
	if (!u->ai_can_drop_at(x, y, aircraft != 0)) return 0;
	const int32_t holder = map::holder_at(x, y, u->owner, true);
	if (holder != -1 && holder != u->owner) return 0;
	int32_t value = 0;
	int32_t* const homes = civ3::player(u->owner)->unknown_1608;
	if (City* home{static_cast<City*>(the_city_list().object(homes[land]))}; home) {
		value = civ3::checked_div(0x400, map->distance(x, y, home->x, home->y), "Unit::ai_airdrop_value");
		int32_t dy_storage{};
		int32_t dx_storage{};
		int32_t* const dx = &dx_storage, *dy = &dy_storage;
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t tx = map->wrap_x((*dx) + x);
			const int32_t ty = map->wrap_y((*dy) + y);
			if (map->in_bounds(x, y) && map::combat_occupier_at(tx, ty, u->owner, true) == -1) value = value + 1;
		}
	}
	Tile* t = map->tile_at(x, y);
	int32_t worth = t->has_railroad(0) ? 0x11 : 1;
	if (t->has_road(0)) worth = worth + 8;
	if (t->has_irrigation(0)) worth = worth + 8;
	if (t->has_mine(0)) worth = worth + 0x40;
	if (t->has_radar(0) || t->has_airfield(0)) worth = worth + 0x20;
	if (t->has_colony()) worth = worth + 0x40;
	if (t->get_features() & (1u << 17)) worth = worth * 2;
	const auto resource = t->resource_visible_to(holder);
	if (resource != -1 && resource == t->resource_visible_to(u->owner)) {
		biq::Resource* good = &civ3::the_scenario().resources[resource];
		if (good->is_strategic()) worth = worth + 0x200;
		else if (good->is_luxury()) worth = worth + 0x100;
	}
	const uint32_t territory = static_cast<uint8_t>(t->get_territory());
	Player* owner = civ3::player(u->owner);
	// Unclaimed territory is the byte 255. The original indexed reads
	// at player+0xd30+255 and player+0xeb0+4*255 reach these two fields.
	const bool hostile = territory == 255
	    ? (static_cast<uint32_t>(owner->unknown_db0[31]) >> 24) || (owner->password[0xa8] & 0x20)
	    : owner->at_war[static_cast<int32_t>(territory)] || (owner->contact[static_cast<int32_t>(territory)] & 0x20);
	if (!hostile) worth /= 8;
	value = value + worth;
	const uint32_t flags = the_game().flags;
	if (((flags & 0x1800) && map::count_units_at(x, y, 0x12, u->owner, -1, -1) > 0) ||
	    ((flags & 0x2000) && static_cast<uint32_t>(map->tile_at(x, y)->has_victory_location()) & 0xFF) ||
	    ((flags & 0x24000) && map::count_units_at(x, y, 0x13, u->owner, -1, -1) > 0))
		value = value + 0x100;
	return value;
}

// Transport targets favor tiles the passengers can reach and use after landing.
void civ3::Unit::ai_air_transport() {
	Unit* u = this;
	Map* map = &the_map();
	const auto carried = [&] { return u->carried_count(); };
	const auto set_down = [&] {
		if (carried() > 0) u->disembark_passengers(u->x, u->y);
	};
	const auto stay = [&] {
		set_down();
		u->set_escortee(-1);
		u->set_state(1);
	};
	if (u->damage > 0) return stay();
	if (u->can_airdrop()) {
		const auto [x, y] = best_in_range(u->x, u->y, [&] { return civ3::scenario::unit_type(u->type)->operational_range; }, [&](int32_t tx, int32_t ty) {
			    if (u->ai_air_danger_at(tx, ty)) return 0;
			    return u->ai_airdrop_value(tx, ty);
		    });
		if (x != -1) {
			u->set_escortee(-1);
			u->airdrop(x, y);
			return;
		}
	}
	IdList* cities = &the_city_list();
	int32_t* const homes = civ3::player(u->owner)->unknown_1608;
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count;
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses.last) -
		                                static_cast<uint32_t>(civ3::the_map().landmasses.free_count) + 1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u->x == x && u->y == y; };
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner != u->owner || !static_cast<uint8_t>(city->enough_defenders()) ||
		    !u->in_rebase_range(city->x, city->y))
			continue;
		for (int32_t k = 0; k < landmasses(); ++k) {
			City* home{static_cast<City*>(cities->object(homes[k]))};
			if (!home) continue;
			const int32_t dy = map->distance_y(city->y, home->y);
			const int32_t dx = map->distance_x(city->x, home->x);
			if ((dx + dy) / 2 > civ3::scenario::unit_type(u->type)->operational_range) continue;
			if (here(city->x, city->y)) {
				tx = city->x, ty = city->y;
				break;
			}
			int32_t value = map::count_units_at(city->x, city->y, 2, 0, -1, -1) + 1;
			value = value + map::count_units_at(city->x, city->y, 2, 1, -1, -1);
			if (map::count_units_at(city->x, city->y, 2, 9, -1, -1) == 0) value = value * 2;
			Continent* continent = &civ3::the_map().continents[k];
			if (continent->tile_count > 0x15) value = value * 2;
			if (value > best) best = value, tx = city->x, ty = city->y;
		}
		if (here(tx, ty)) break;
	}
	if (!map->in_bounds(tx, ty) || here(tx, ty)) return stay();
	u->set_escortee(-1);
	u->rebase(tx, ty);
	set_down();
}

// 0x0044f400 reuses the last path length on the fallback pass.
// If the first pass never searched, there is no length to reuse.
civ3::MapBuilding* civ3::Unit::ai_captive_home() {
	Unit* u = this;
	const int16_t land = map::tile_at(u->x, u->y)->get_landmass();
	IdList* places = &civ3::the_victory_location_list();
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	const auto race = [&](int32_t q) { return civ3::player(q)->race; };
	const auto alliance = [&](int32_t q) { return setup->civ_alliance(race(q)); };
	const auto may_enter = [&](civ3::MapBuilding* b) {
		const int32_t holder = map::holder_at(b->x, b->y, u->owner, true);
		if (alliance(u->owner)) {
			const int32_t theirs = alliance(holder);
			if (alliance(u->owner) == theirs) return true;
		}
		if (holder == -1) return true;
		return holder == u->owner && map::count_units_at(b->x, b->y, 3, 1, -1, -1) <= 1;
	};
	int32_t nearest = 9999;
	bool searched = false;
	civ3::MapBuilding* found = nullptr;
	for (int32_t id = 0; id <= places->last; ++id) {
		civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(places->object(id))};
		if (!b || map::tile_at(b->x, b->y)->get_landmass() != land || !may_enter(b)) continue;
		if (u->x == b->x && u->y == b->y) continue;
		const int32_t direction = civ3::the_trade_net().set_unit_path(u->x, u->y, b->x, b->y, u, u->owner, 1u, length);
		searched = true;
		if (direction > 0 && (*length) < nearest) nearest = (*length), found = b;
	}
	if (found || !searched) return found;
	const int32_t last = (*length);
	for (int32_t id = 0; id <= places->last; ++id) {
		civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(places->object(id))};
		if (!b || !may_enter(b) || (u->x == b->x && u->y == b->y)) continue;
		if (last < nearest) nearest = last, found = b;
	}
	return found;
}

namespace civ3::units {

// Where the unit fortifies its air defence: its state 0xf, its escortee
// let go.
void air_guard(Unit* u) {
	u->set_escortee(-1);
	u->set_state(0xf);
}

// An aircraft's strike on (x, y): a precision strike (air mission bit 4,
// its owner knowing the tech of flag 0x80) on a city that is not its
// owner's city of that landmass (the 0x1608 array) and is larger than
// size 1 or has improvements of the kind its query asks, else a
// bombardment.
void strike(Unit* u, int32_t x, int32_t y) {
	Map* map = &the_map();
	City* city = map::city_at(x, y);
	if ((civ3::scenario::unit_type(u->type)->actions[biq::UnitType::air_missions] & 0x10) &&
	    u->can_precision_strike() && city) {
		const int32_t land =
		    static_cast<int16_t>(map->tile_at(city->x, city->y)->get_landmass());
		int32_t* const homes = civ3::player(u->owner)->unknown_1608;
		if (city->id != homes[land] &&
		    (city->population.size > 1 || static_cast<uint8_t>(city->has_improvements()))) {
			u->set_escortee(-1);
			u->precision_strike(x, y);
			return;
		}
	}
	u->set_escortee(-1);
	u->bombard(x, y);
}

} // namespace civ3::units

// Rebase according to enemy threat per defender, breaking ties in search order.
void civ3::Unit::ai_air_defence() {
	Unit* u = this;
	Map* map = &the_map();
	u->set_state(0);
	if (u->damage > 0) {
		u->set_escortee(-1);
		u->set_state(1);
		return;
	}
	const auto guarding = [&](int32_t x, int32_t y) {
		return civ3::player(u->owner)->units_in_state_at(0xf, x, y);
	};
	const auto threat = [&](int32_t x, int32_t y) {
		return u->ai_air_threat_at(x, y);
	};
	if (City* city = map::city_at(u->x, u->y);
	    city && static_cast<uint8_t>(city->enough_defenders())) {
		auto need = static_cast<int32_t>(city->is_city_or_larger());
		need = need < 1 ? 1 : static_cast<int32_t>(city->is_city_or_larger());
		if (guarding(u->x, u->y) < need) return units::air_guard(u);
	}
	int32_t best = 0, tx = -1, ty = -1;
	const auto weigh = [&](int32_t x, int32_t y) {
		const int32_t danger = threat(x, y) + 1;
		const bool here = u->x == x && u->y == y;
		const int32_t guards = map::count_units_at(x, y, 2, 7, -1, -1);
		const int32_t value = civ3::checked_div(danger, guards + (here ? 0 : 1), "Unit::ai_air_defence");
		if (value > best) best = value, tx = x, ty = y;
	};
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (city && city->owner == u->owner && static_cast<uint8_t>(city->enough_defenders()) &&
		    u->in_rebase_range(city->x, city->y))
			weigh(city->x, city->y);
	}
	IdList* units = &the_unit_list();
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* carrier = find_unit(units, id);
		if (carrier && carrier->owner == u->owner && carrier->can_load(u) &&
		    u->in_rebase_range(carrier->x, carrier->y) &&
		    static_cast<uint8_t>(carrier->escorter_here()))
			weigh(carrier->x, carrier->y);
	}
	IdList* bases = &civ3::the_airbase_list();
	for (int32_t id = 0; id <= bases->last; ++id) {
		civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(bases->object(id))};
		if (b && b->owner == u->owner && u->in_rebase_range(b->x, b->y) &&
		    map::count_units_at(b->x, b->y, 3, 1, -1, -1) >= 2)
			weigh(b->x, b->y);
	}
	if (map->in_bounds(tx, ty) && (u->x != tx || u->y != ty)) {
		u->set_escortee(-1);
		u->rebase(tx, ty);
		return;
	}
	if ((u->status & 4) && !u->has_ability(2)) return units::air_guard(u);
	biq::UnitType* type = civ3::scenario::unit_type(u->type);
	if (!(type->actions[biq::UnitType::air_missions] & 1) || type->bombard_strength <= 0) return units::air_guard(u);
	const int32_t guards = guarding(u->x, u->y);
	if (threat(u->x, u->y) > guards) return units::air_guard(u);
	const auto [x, y] = best_in_range(u->x, u->y, [&] { return civ3::scenario::unit_type(u->type)->operational_range; }, [&](int32_t bx, int32_t by) {
		    const int32_t value = u->ai_bombard_value(bx, by, 1u);
		    const int32_t danger = u->ai_air_danger_at(bx, by);
		    return civ3::checked_div(value, danger + 1, "Unit::ai_air_defence");
	    });
	if (x == -1) return units::air_guard(u);
	units::strike(u, x, y);
}

// Rebase scores depend on the kind of base and the cities it can reach.
void civ3::Unit::ai_air_bombard() {
	Unit* u = this;
	// The calls are at each original's depth: the strike's confirmation
	// builds a popup whose destructor puts a field that may be unset, what
	// the stack held there, into object_arena.
	Map* map = &the_map();
	const auto fortify = [&] {
		u->set_escortee(-1);
		u->set_state(1);
	};
	if (u->damage > 0) return fortify();
	int32_t bx = -1, by = -1;
	if (!(u->status & 4) || u->has_ability(2)) {
		int32_t dy_storage{};
		int32_t dx_storage{};
		int32_t* const dx = &dx_storage, *dy = &dy_storage;
		const auto tiles = [&] {
			const int32_t side = civ3::scenario::unit_type(u->type)->operational_range * 2 + 1;
			return side * side;
		};
		int32_t best = 0;
		for (int32_t n = 1; n < tiles(); ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map->wrap_x(u->x + (*dx));
			const int32_t y = map->wrap_y(u->y + (*dy));
			if (!map->in_bounds(x, y)) continue;
			const int32_t value = u->ai_bombard_value(x, y, 1u);
			const int32_t danger = u->ai_air_danger_at(x, y);
			const int32_t v = civ3::checked_div(value, danger + 1, "Unit::ai_air_bombard");
			if (v > best) best = v, bx = x, by = y;
		}
	}
	const auto attack = [&] {
		if (map->in_bounds(bx, by)) return units::strike(u, bx, by);
		fortify();
	};
	const auto here = [&](int32_t x, int32_t y) { return u->x == x && u->y == y; };
	const auto rebase_to = [&](int32_t x, int32_t y) {
		u->set_escortee(-1);
		u->rebase(x, y);
	};
	IdList* cities = &the_city_list();
	IdList* units = &the_unit_list();
	IdList* bases = &civ3::the_airbase_list();
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count;
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses.last) -
		                                static_cast<uint32_t>(civ3::the_map().landmasses.free_count) + 1);
	};
	Player* owner = civ3::player(u->owner);
	const auto bombers = [&](int32_t x, int32_t y) { return map::count_units_at(x, y, 2, 6, -1, -1); };
	// The fronts' rating of a base at (x, y), `near` its test of a city.
	int32_t best = 0, tx = -1, ty = -1;
	const auto rate = [&](int32_t x, int32_t y, auto&& near) {
		for (int32_t k = 0; k < landmasses(); ++k) {
			City* home{static_cast<City*>(cities->object(owner->unknown_1608[k]))};
			if (!home || !u->ai_holds_near_city(home) || !near(home))
				continue;
			const int32_t count = owner->cities_on_landmass[k];
			const uint32_t flags = static_cast<uint32_t>(owner->unknown_1600[k]);
			int32_t v = (flags & 2) ? count + 2 : count + 1;
			if (flags & 1) v = v * 2;
			const int32_t there = here(x, y) ? 1 : 0;
			if (there + v - bombers(x, y) < 1) v = 1;
			else v = v + there - bombers(x, y);
			if (v > best) best = v, tx = x, ty = y;
		}
	};
	const auto within = [&](int32_t x, int32_t y) {
		return [&, x, y](City* home) {
			const int32_t dy = map->distance_y(y, home->y);
			const int32_t dx = map->distance_x(x, home->x);
			return (dx + dy) / 2 <= civ3::scenario::unit_type(u->type)->operational_range;
		};
	};
	// The end of a search that found a base, which bombards its target
	// without a precision strike.
	const auto settle = [&] {
		if (!here(tx, ty)) return rebase_to(tx, ty);
		if (!map->in_bounds(bx, by)) return fortify();
		u->set_escortee(-1);
		u->bombard(bx, by);
	};
	const auto carrier_takes = [&](Unit* carrier) {
		return carrier && carrier->owner == u->owner && carrier->can_load(u) &&
		       static_cast<uint8_t>(carrier->escorter_here()) &&
		       u->in_rebase_range(carrier->x, carrier->y);
	};
	if (cities->last >= 0) {
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city || city->owner != u->owner || !static_cast<uint8_t>(city->enough_defenders()) ||
			    !u->in_rebase_range(city->x, city->y))
				continue;
			rate(city->x, city->y, [&](City* home) {
				const int32_t range = civ3::scenario::unit_type(u->type)->operational_range;
				return map->distance_sum(city->x, city->y, home->x, home->y) <= range;
			});
		}
		if (map->in_bounds(tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (units->last >= 0) {
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* carrier = find_unit(units, id);
			if (carrier_takes(carrier)) rate(carrier->x, carrier->y, within(carrier->x, carrier->y));
		}
		if (map->in_bounds(tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (bases->last >= 0) {
		for (int32_t id = 0; id <= bases->last; ++id) {
			civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(bases->object(id))};
			if (!b || b->owner != u->owner || map::count_units_at(b->x, b->y, 3, 1, -1, -1) <= 1 ||
			    !u->in_rebase_range(b->x, b->y))
				continue;
			rate(b->x, b->y, within(b->x, b->y));
		}
		if (map->in_bounds(tx, ty)) return settle();
	}
	const auto exposed = [&] {
		if (!map->in_bounds(bx, by)) return true;
		if (City* city = map::city_at(u->x, u->y);
		    city && !static_cast<uint8_t>(city->enough_defenders()))
			return true;
		if (Unit* carrier{static_cast<Unit*>(units->object(u->container))};
		    carrier && !static_cast<uint8_t>(carrier->escorter_here()))
			return true;
		if (!map->tile_at(u->x, u->y)->has_airfield(0)) return false;
		const int16_t id = static_cast<int16_t>(
		    map->tile_at(u->x, u->y)->get_building());
		civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(bases->object(id))};
		return b && map::count_units_at(b->x, b->y, 3, 1, -1, -1) < 2;
	};
	if (exposed()) {
		int32_t nearest = 9999;
		tx = -1, ty = -1;
		const auto toward_enemies = [&](int32_t x, int32_t y) {
			for (int32_t p = 1; p < 32; ++p) {
				if (!(the_game().player_bits & civ3::bit(civ3::player(p)->id)) || !static_cast<uint8_t>(u->is_enemy_of_player(p, false)))
					continue;
				if (civ3::map::nearest_city(x, y, p, -1, -1, -1, nullptr) &&
				    civ3::map::nearest_city_steps() < nearest)
					nearest = civ3::map::nearest_city_steps(), tx = x, ty = y;
			}
		};
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city || city->owner != u->owner) continue;
			const int32_t there = here(city->x, city->y) ? 1 : 0;
			if (bombers(city->x, city->y) > there + 2 || !static_cast<uint8_t>(city->enough_defenders()) ||
			    !u->in_rebase_range(city->x, city->y))
				continue;
			toward_enemies(city->x, city->y);
		}
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* carrier = find_unit(units, id);
			if (carrier_takes(carrier)) toward_enemies(carrier->x, carrier->y);
		}
		for (int32_t id = 0; id <= bases->last; ++id) {
			civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(bases->object(id))};
			if (!b || b->owner != u->owner) continue;
			const int32_t there = here(b->x, b->y) ? 1 : 0;
			if (bombers(b->x, b->y) > there + 2 ||
			    map::count_units_at(b->x, b->y, 3, 1, -1, -1) <= 1 ||
			    !u->in_rebase_range(b->x, b->y))
				continue;
			toward_enemies(b->x, b->y);
		}
		if (map->in_bounds(tx, ty) && !here(tx, ty)) return rebase_to(tx, ty);
	}
	attack();
}

