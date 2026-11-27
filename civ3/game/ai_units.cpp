// The AI's units (#217): the dispatcher that the
// unit's turn calls, the escort's following of the unit it escorts, the
// sacrifice of a wounded unit of a foreign race, and the unit's AI slots
// (0x14 to 0x28, 0x38) as far as these call them.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/clamp.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <climits>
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
CIV3_GLOBAL_INIT(escort_turns, escort_turns, int32_t, 4);

// The state of a go-to and the special action of pillage.
constexpr int32_t going_to = 0x10;
constexpr uint32_t pillage_action = 1u << 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
Player player_at(int32_t q) { return civ3::player(u32(q)); }
bool human(int32_t q) {
	return (civ3::the_game().human_players() & bit(civ3::player(u32(q)).id())) != 0;
}
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, index_of(map, x, y));
}
biq::UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
bool strategy(int32_t type, int32_t s) { return (type_of(type).ai_strategies() & bit(s)) != 0; }
// Whether the unit has hit points left: its maximum less its damage above 0.
bool alive(Unit u) {
	const int32_t left = minus(civ3::units::max_hit_points(u), u.damage());
	return left >= 0 && (left > 9999 || left != 0);
}
// Its capacity, one more with ability 0x12 where its owner has a wonder of
// small flag 4: unit_capacity, which the original inlines here.
int32_t inlined_capacity(Unit u) {
	if (civ3::units::has_ability(u, 0x12) &&
	    civ3::players::count_wonders_with_small_flag(player_at(u.owner()), 4, City{0}) > 0)
		return plus(type_of(u.type()).capacity(), 1);
	return type_of(u.type()).capacity();
}
int32_t at(int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	return civ3::map::count_units_at(x, y, filter, a, b, d);
}

// The move functions of the AI strategies by bit, from bit 0 up (the bits
// of 12, 13 and 18 the dispatcher handles otherwise).
template <auto Move>
void move(Unit u) { Move(u); }

using Move = void (*)(Unit);
constexpr Move move_functions[20] = {
	move<civ3::units::ai_offence>, move<civ3::units::ai_defence>, move<civ3::units::ai_move_artillery>,
	move<civ3::units::ai_explore>, move<civ3::units::ai_army>, move<civ3::units::ai_cruise_missile>,
	move<civ3::units::ai_air_bombard>, move<civ3::units::ai_air_defence>, move<civ3::units::ai_naval_power>,
	move<civ3::units::ai_air_transport>, move<civ3::units::ai_naval_transport>, move<civ3::units::ai_carrier>,
	nullptr, nullptr, move<civ3::units::ai_move_leader>,
	move<civ3::units::ai_nuke>, move<civ3::units::ai_icbm>, move<civ3::units::ai_naval_missile>,
	nullptr, move<civ3::units::ai_king>,
};

} // namespace

namespace civ3::units {

// Whether a wounded unit of a race not its owner's may be given up, where
// its owner knows a tech of flag 0x100000 (C3X's Unit_ai_can_sacrifice):
// not the barbarians', not of ability 0xd; with `in_city`'s low byte only
// in a city.
bool ai_can_sacrifice(Unit u, uint32_t in_city) {
	if (u.owner() == 0 || has_ability(u, 0xd)) return false;
	if (!alive(u)) return false;
	if (!players::knows_tech_with_flags(player_at(u.owner()), 0x100000u))
		return false;
	if (civ3::player(u32(u.owner())).race() == u.race()) return false;
	return !static_cast<uint8_t>(in_city) || map::city_at(u.x(), u.y()) != 0;
}

// Whether (x, y) no longer needs the escort: for an attacker (strategy 0),
// a city or, in a game of victory locations (flag 0x2000), a victory
// location (the tile's has_victory_location) with at most one defender's worth of
// units (defenders twice, artillery and attackers once); for a defender
// (strategy 1), a victory location with at most one defender, or else a
// city with none.
bool escort_released(Unit u, int32_t x, int32_t y) {
	const bool places = (the_game().flags() & 0x2000) != 0;
	const auto place = [&] { return static_cast<uint8_t>(tile_there(x, y).has_victory_location()) != 0; };
	if (strategy(u.type(), 0)) {
		if (!tile::has_city(tile_there(x, y)) && (!places || !place())) return false;
		const int32_t defenders = at(x, y, 3, 1, -1, -1);
		const int32_t artillery = at(x, y, 3, 4, -1, -1);
		return plus(plus(artillery, times(defenders, 2)), at(x, y, 3, 0, -1, -1)) <= 1;
	}
	if (!strategy(u.type(), 1)) return false;
	if (places && place()) return at(x, y, 3, 1, -1, -1) <= 1;
	if (!tile::has_city(tile_there(x, y))) return false;
	return at(x, y, 3, 1, -1, -1) == 0;
}

// An escort's turn: none for a unit without one. Where the unit it escorts
// stands where it need not, the escort follows it (a land unit by its
// search for a city of its landmass first, in a game of flag 0x2000 by its
// search for a victory location), boards its transport, or pillages its tile where
// the escorted unit has no moves left; else it fortifies, letting go of the
// unit where it is released. Whether it had its turn: not where its way
// leads nowhere.
bool ai_escort(Unit u) {
	const IdList units = the_unit_list();
	const Unit led{units.object(escortee(u)).as<Unit>()};
	if (!led) return false;
	if (!escort_released(u, u.x(), u.y())) {
		const bool land = type_of(u.type()).unit_class() == 0;
		int32_t direction = 0;
		bool chosen = false;
		if (land) {
			direction = ai_seek_city(u, 0u, 1);
			chosen = direction != 0;
		}
		if (!chosen && (the_game().flags() & 0x2000)) {
			direction = ai_seek_victory_location(u, 0u, 1);
			chosen = direction != 0;
		}
		if (!chosen && (u.x() != led.x() || u.y() != led.y())) {
			direction = trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), led.x(), led.y(), u, u.owner(), 1u, gaddr<int32_t>(nullptr));
			chosen = true;
		}
		if (chosen) {
			if (direction <= 0) return false;
			civ3::units::set_escortee(u, led.id());
			u.step(direction, false);
			return true;
		}
		if (land) {
			const Unit transport{units.object(led.container()).as<Unit>()};
			if (transport && !has_ability(transport, 0x12) &&
			    can_load(transport, u)) {
				civ3::units::set_escortee(u, led.id());
				load(u, transport);
				return true;
			}
			const int32_t used = led.moves_used();
			const int32_t left = minus(max_move_points(led), used);
			if ((left < 0 || (left < 10000 && left == 0)) && (type_of(u.type()).actions()[1] & 8) &&
			    can_pillage(u, int32_t{u.x()}, int32_t{u.y()}) &&
			    ai_pillage_value(u, int32_t{u.x()}, int32_t{u.y()}) > 0) {
				civ3::units::set_escortee(u, led.id());
				civ3::units::attack_tile(u, u.x(), u.y(), false);
				return true;
			}
		}
		civ3::units::set_escortee(u, led.id());
	} else {
		civ3::units::set_escortee(u, -1);
	}
	set_state(u, 1);
	return true;
}

// The AI's dispatcher, which the unit's turn calls: an escort's turn
// first; then for an AI's unit it may sacrifice (asked twice), its turn
// skipped where the second answer is no, and it gives itself up in a city
// or waits (state 0x1d); else the barbarians' move function for player 0's
// units, or that of the first bit of its type's strategies (a flag unit's,
// bit 18, lets go of its escortee and fortifies), or none. Whether it has
// no hit points left.
bool ai_dispatch(Unit u) {
	if (!ai_escort(u)) {
		if (!human(u.owner()) && ai_can_sacrifice(u, 0u)) {
			if (!ai_can_sacrifice(u, 0u)) civ3::units::skip_turn(u);
			if (map::city_at(u.x(), u.y())) civ3::units::sacrifice(u);
			else take_order(u, 0x1d);
		} else if (u.owner() == 0) {
			civ3::units::ai_barbarian(u);
		} else {
			const uint32_t s = type_of(u.type()).ai_strategies();
			int32_t k = 0;
			while (k < 20 && !(s & bit(k))) ++k;
			if (k == 20) civ3::units::skip_turn(u);
			else if (k == 12) ai_move_terraformer(u);
			else if (k == 13) ai_move_settler(u);
			else if (k == 18) {
				civ3::units::set_escortee(u, -1);
				set_state(u, 1);
			} else {
				move_functions[k](u);
			}
		}
	}
	return !alive(u);
}

// The unit's slot 0x14: the escorters it wants, 1 to 3, by its cost, its
// passengers and its capacity.
int32_t escorts_needed(Unit u) {
	const int32_t room = inlined_capacity(u);
	const int32_t cost = shield_cost(u, false);
	const int32_t carried = civ3::units::carried_count(u);
	const int32_t n = plus(plus(cost, times(carried, 25)), times(room, 8)) / 40;
	if (n < 1) return 1;
	return n > 3 ? 3 : n;
}

// Its slot 0x18: its cost, half its capacity and twice its passengers over
// three times its defence (at least 1).
int32_t escort_worth(Unit u) {
	const biq::UnitType r = type_of(u.type());
	const int32_t cost = r.shield_cost();
	int32_t defence = times(r.defence(), 3);
	if (defence < 2) defence = 1;
	const int32_t room = inlined_capacity(u);
	const int32_t carried = civ3::units::carried_count(u);
	return plus(plus(cost, room / 2), times(carried, 2)) / defence;
}

// Its slot 0x1c: twice its defence and its air defence, each at least 1.
int32_t escort_strength(Unit u) {
	const biq::UnitType r = type_of(u.type());
	int32_t defence = times(r.defence(), 2);
	if (defence < 2) defence = 1;
	int32_t air = r.air_defence();
	if (air < 2) air = 1;
	return plus(defence, air);
}

// Its slot 0x20: whether as many of its escorters as it needs (slot 0x14)
// are on its tile. The walk of the escorters keeps its index in the
// original's local, 4 below the entry esp.
bool has_enough_escorts(Unit u) {
	civ3::storage_t<uint32_t> walk_storage{};
	const civ3::Local<uint32_t> walk = civ3::local_view<uint32_t>(walk_storage);
	// The original keeps `this` in the slot before the walk sets it.
	const int32_t needed = static_cast<int32_t>(u.escorts_needed());
	const IdList units = the_unit_list();
	int32_t n = 0;
	for (int32_t id = next_escorter(u, walk.ptr().as<int32_t>(), true); id != -1;
	     id = next_escorter(u, walk.ptr().as<int32_t>(), false)) {
		const Unit e = find_unit(units, id);
		if (e && u.x() == e.x() && u.y() == e.y() && ++n >= needed) return true;
	}
	return false;
}

// Its slot 0x24: into `any`, whether an escorter is on its tile, and into
// `moving`, whether one there has moves left and is unhurt or cannot heal
// where it stands. The walk of the escorters keeps its index in
// the first argument's slot.
void escorts_with_it(Unit u, gaddr<uint8_t> any, gaddr<uint8_t> moving) {
	civ3::storage_t<uint32_t> walk_storage{};
	const civ3::Local<uint32_t> walk = civ3::local_view<uint32_t>(walk_storage);
	civ3::deref(moving) = 0;
	civ3::deref(any) = 0;
	const IdList units = the_unit_list();
	for (int32_t id = next_escorter(u, walk.ptr().as<int32_t>(), true); id != -1;
	     id = next_escorter(u, walk.ptr().as<int32_t>(), false)) {
		const Unit e = find_unit(units, id);
		if (!e || u.x() != e.x() || u.y() != e.y()) continue;
		civ3::deref(any) = 1;
		const int32_t used = e.moves_used();
		const int32_t left = minus(max_move_points(e), used);
		if (left < 0 || (left <= 9999 && left <= 0)) continue;
		if (e.damage() == 0 || !can_heal_at(e, e.x(), e.y()))
			civ3::deref(moving) = 1;
	}
}

// Its slot 0x28: an AI's unit of ability 0x12 that can pillage (command
// 0x10000008) pillages (x, y) where it is the land of a player at war with
// its owner.
void ai_pillage_at(Unit u, int32_t x, int32_t y) {
	if (!has_ability(u, 0x12) || human(u.owner())) return;
	if (!can_perform_command(u, 0x10000008u)) return;
	const Tile t = tile_there(x, y);
	const uint32_t territory = static_cast<uint8_t>(t.get_territory());
	if (territory == u32(u.owner()) || static_cast<uint8_t>(t.is_water())) return;
	if (!civ3::player(u32(u.owner())).at_war()[u32(territory)]) return;
	if (can_pillage(u, x, y))
		civ3::units::attack_tile(u, x, y, false);
}

// Its slot 0x38: whether the transport takes the unit: not one slower than
// it while it carries any; an attacker, or a defender where it carries no
// other unit of filter 0xb.
bool takes_aboard(Unit transport, Unit u) {
	if (civ3::units::carried_count(transport) > 0) {
		const int32_t speed = max_move_points(u);
		if (speed < max_move_points(transport)) return false;
	}
	if (strategy(u.type(), 0)) return true;
	if (!strategy(u.type(), 1)) return false;
	return count_at(transport, 0xbu, 1, transport.id(), -1) == 0;
}

// The transport on (x, y) the unit should board: on a coast's tile, the
// last of its owner's unhurt transports (strategy bit 10) that can load it.
// In a game of flags 0x24000 a captive takes any; an attacker one carrying
// units of filter 0xb or with its owner at war; a defender one carrying
// such units, or at war fewer defenders than attackers; a settler one less
// than half full of settlers (counting those of filter 2 on its tile where
// the settler is elsewhere); any other unit any. The walk of the tile's
// units keeps its next in the original's local, 0xc below the entry esp.
Unit find_transport(Unit u, int32_t x, int32_t y) {
	// The first calls are higher, as the original makes them: it saves edi only once
	// the tile has a unit.
	Unit found{0};
	if (!civ3::map::sea_direction(civ3::the_map(), x, y, -1, nullptr, nullptr))
		return found;
	const Map map = the_map();
	if (!map::in_bounds(map, x, y)) return found;
	const IdList units = the_unit_list();
	civ3::storage_t<int32_t> walk_storage{};
	const Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	const auto count = [&](Unit t, uint32_t filter, int32_t a, int32_t b) {
		return count_at(t, filter, a, b, -1);
	};
	const auto at_war = [&] { return players::war_count(player_at(u.owner()), true) > 0; };
	const auto half_room = [&](Unit t) {
		int32_t room = type_of(t.type()).capacity();
		if (has_ability(t, 0x12) &&
		    players::count_wonders_with_small_flag(player_at(t.owner()), 4, City{0}) > 0)
			room = plus(room, 1);
		return room / 2;
	};
	for (int32_t id = walk.first(map::tile(map, index_of(map, x, y))); id != -1; id = walk.after()) {
		const Unit t = find_unit(units, id);
		if (!t || t.owner() != u.owner() || !strategy(t.type(), 10) || t.damage() != 0) continue;
		if (!can_load(t, u)) continue;
		if ((the_game().flags() & 0x24000) && u.captive_race() != -1) {
			found = t;
			continue;
		}
		if (strategy(u.type(), 0)) {
			if (count(t, 0xb, 0xd, t.id()) > 0 || at_war()) found = t;
		} else if (strategy(u.type(), 1)) {
			if (count(t, 0xb, 0xd, t.id()) > 0) found = t;
			else if (at_war()) {
				const int32_t defenders = count(t, 0xb, 1, t.id());
				if (defenders < count(t, 0xb, 0, t.id())) found = t;
			}
		} else if (strategy(u.type(), 13)) {
			const bool here = u.x() == x && u.y() == y;
			const int32_t half = half_room(t);
			if ((here ? count(t, 0xb, 0xd, t.id()) : count(t, 2, 0xd, -1)) < half) found = t;
		} else {
			found = t;
		}
	}
	return found;
}

// What pillaging (x, y) is worth to the unit (C3X's
// Unit_ai_eval_pillage_target): 0 on terrain it cannot enter, outside a
// territory, where the territory's owner is no enemy or it cannot pillage;
// else by what is built there (a railroad 0x40, a road and irrigation 0x20
// each, a mine 0x100, radar or an airfield 0x80, a colony 0x100), twice
// that with feature 17, and on a road twice for a city it connects of the
// owner's, then sixteen times for a strategic resource both see, eight
// times for a luxury. The original keeps the territory in the x argument's
// slot.
int32_t ai_pillage_value(Unit u, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	const Tile t = tile_there(x, y);
	const int32_t kind = static_cast<int32_t>(tile_there(x, y).terrain_type());
	const biq::Terrain r = civ3::the_scenario().terrains()[u32(kind)];
	if (r.impassable()) return 0;
	if (has_ability(u, 0) && r.impassable_by_wheeled()) return 0;
	const int32_t territory = static_cast<uint8_t>(t.get_territory());
	civ3::local_view<int32_t>(x_slot_storage) = territory;
	if (territory == 0) return 0;
	if (!static_cast<uint8_t>(u.is_enemy_of_player(territory, false))) return 0;
	if (!can_pillage(u, x, y)) return 0;
	int32_t v = t.has_railroad(0) ? 0x40 : 0;
	if (t.has_road(0)) v = plus(v, 0x20);
	if (t.has_irrigation(0)) v = plus(v, 0x20);
	if (t.has_mine(0)) v = plus(v, 0x100);
	if (t.has_radar(0) || t.has_airfield(0)) v = plus(v, 0x80);
	if (tile::has_colony(t)) v = plus(v, 0x100);
	if (t.get_features() & (1u << 17)) v = times(v, 2);
	if (!t.has_road(0)) return v;
	if (t.connected_city()[u32(territory)] != -1) v = times(v, 2);
	const int32_t resource = civ3::tile::resource_visible_to(t, territory);
	if (resource == -1) return v;
	if (resource != civ3::tile::resource_visible_to(t, u.owner())) return v;
	const biq::Resource good = civ3::the_scenario().resources()[u32(resource)];
	if (civ3::biq::resource::is_strategic(good)) return v << 4;
	if (civ3::biq::resource::is_luxury(good)) return times(v, 8);
	return v;
}

// What bombarding (x, y) is worth to the unit (C3X's
// Unit_ai_eval_bombard_target); the third argument is unread. 0 where an
// enemy's units there are of a player it would not go to war with or an
// AI's of one it is not at war with; a pillage's worth where none or its
// own hold it, or where the path finder sees no defender there and no city
// is there, and the larger of 10 for an enemy city or a pillage elsewhere;
// else, at a city, on water or on a landmass the owner fights over, the
// units' costs there (land, sea by ability 0x1c ten times, air; land by
// ability 0x1b ten times; twice with a carrier), times its bombard over the
// defender's defence, plus the city's size, improvements and whether
// it is its owner's of the landmass (0x1608) that it holds a tile near,
// plus a million for a city whose bombard defence stops it. The
// original keeps its result, then the walk's index, in the x argument's
// slot and the city in the y argument's.
int32_t ai_bombard_value(Unit u, int32_t x, int32_t y, uint32_t unread) {
	civ3::storage_t<gaddr<City>> y_slot_storage{};
	int32_t x_slot_storage = x;
	(void)unread;

	const civ3::Local<int32_t> x_slot = civ3::local_view<int32_t>(x_slot_storage);
	const civ3::Ptr<City> y_slot = civ3::local_view<gaddr<City>>(y_slot_storage);
	int32_t value = 0;
	const int32_t land = tile_there(x, y).get_landmass();
	const float bombard = static_cast<float>(type_of(u.type()).bombard_strength());
	const int32_t holder = map::occupier_at(x, y, u.owner(), true);
	// The confirmation's popup is built on the stack, at the original's
	// depth: its destructor puts a field of it that may be unset, what the
	// stack held there, into object_arena.
	if (holder != -1 && holder != u.owner() && !confirm_war(u, holder, false)) return 0;
	if (!human(u.owner()) &&
	    !civ3::player(u32(u.owner())).at_war()[u32(holder)])
		return 0;
	const City city = map::city_at(x, y);
	y_slot.set(city);
	if (city && u.owner() != city.owner()) value = 10;
	const auto pillage = [&] { return ai_pillage_value(u, x, y); };
	if (holder == -1 || holder == u.owner()) return pillage();
	{
		const uint32_t c_ = static_cast<uint8_t>(has_ability(u, 0x1c));
		const uint32_t b_ = static_cast<uint8_t>(has_ability(u, 0x1b));
		if (!path_finder::tile_defended(x, y, b_ != 0, c_ != 0) &&
		    !tile::has_city(tile_there(x, y)))
			return pillage();
	}
	if (!static_cast<uint8_t>(tile_there(x, y).is_water()) &&
	    !(player_at(u.owner()).unknown_1600()[u32(land)] & 3) && !city)
		return value;
	int32_t result = 0;
	x_slot.set(0);
	if (static_cast<uint8_t>(u.is_enemy_of_player(holder, false))) {
		const int32_t unit_class = type_of(u.type()).unit_class();
		int32_t walls = 0;
		if (city) {
			bool stops = false;
			if (unit_class == 0 && city.population().size() <= civ3::the_scenario().rules().city_level_max_size()[1] &&
			    city.population().size() <= civ3::the_scenario().rules().city_level_max_size()[0])
				stops = civ3::cities::bombard_defence(city) > 0;
			if (!stops && type_of(u.type()).unit_class() == 1)
				stops = civ3::cities::naval_bombard_defence(city) > 0;
			if (stops) walls = 1000000;
		}
		float share = 1.0f;
		const bool sea_lethal = has_ability(u, 0x1c);
		const bool land_lethal = has_ability(u, 0x1b);
		const Unit defender = fighter::bombard_defender(the_fighter(), u, x, y, u.owner(), land_lethal, sea_lethal);
		if (defender && defence_strength(defender) > 0)
			share = static_cast<float>(static_cast<double>(bombard) / static_cast<double>(defence_strength(defender)));
		int32_t land_cost = 0, sea_cost = 0, air_cost = 0, carrier = 1, land_times = 1, sea_times = 1;
		if (map::in_bounds(the_map(), x, y)) {
			const IdList units = the_unit_list();
			const units::Stack walk{x_slot.ptr()};
			int32_t sea = 0;
			for (int32_t id = walk.first(tile_there(x, y)); id != -1; id = walk.after()) {
				const Unit v = find_unit(units, id);
				if (!v) continue;
				const int32_t cost = civ3::players::unit_cost(player_at(v.owner()), v.type(), false);
				switch (type_of(v.type()).unit_class()) {
				case 0: land_cost = plus(land_cost, cost); break;
				case 1: sea = plus(sea, cost); break;
				case 2: air_cost = plus(air_cost, cost); break;
				}
				if (inlined_capacity(v) > 0) carrier = 2;
			}
			sea_cost = sea;
		}
		if (has_ability(u, 0x1b)) land_times = 10;
		if (has_ability(u, 0x1c)) sea_times = 10;
		int32_t bonus = 0;
		if (city) {
			if (city.population().size() > 1) bonus = 1;
			if (civ3::cities::has_improvements(city)) bonus = plus(bonus, 1);
			if (city.id() == civ3::player(u32(u.owner())).unknown_1608()[u32(land)] &&
			    ai_holds_near_city(u, city))
				bonus = plus(bonus, 2);
		}
		const int32_t worth = plus(times(plus(times(sea_times, sea_cost), times(land_times, land_cost)), carrier), air_cost);
		x_slot.set(bonus);
		result = civ3::ftol(static_cast<double>(worth) * static_cast<double>(share) + static_cast<double>(bonus) +
		                    static_cast<double>(walls));
	}
	return result > value ? result : value;
}

// The turns a path of `length` move points takes the unit, as the AI's
// searches count them: none for none, else by its moves left this turn.
int32_t path_turns(Unit u, int32_t length, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u.moves_used();
	const int32_t left = civ3::clamp_int(minus(max_move_points(u), used), 0, 9999);
	const int32_t spent = minus(max_move_points(u), left);
	return plus(quotient(plus(minus(spent, 1), length), max_move_points(u), fn), 1);
}

// Whether an own goal at (x, y) lacks a defender of the unit's kind: for an
// attacker, fewer than two of defenders twice, artillery and attackers;
// for a defender, none.
bool garrison_open(Unit u, int32_t x, int32_t y) {
	if (!strategy(u.type(), 1)) {
		const int32_t defenders = map::count_units_at(x, y, 3u, 1, -1, -1);
		const int32_t artillery = map::count_units_at(x, y, 3u, 4, -1, -1);
		return plus(plus(artillery, times(defenders, 2)), map::count_units_at(x, y, 3u, 0, -1, -1)) < 2;
	}
	return map::count_units_at(x, y, 3u, 1, -1, -1) == 0;
}

// The search of a goal on the unit's landmass that the AI's escorts and
// units share: of each goal (its place, and who holds it, by `holder`), one
// of the unit's owner where `own` (that lacks a defender of the unit's
// kind, by `open`) or one an enemy holds without a defender of filter 6, reached
// by the path search within `turns`; the direction toward the nearest of
// the owner's first, else the enemy's, or 0. The path's length stays at
// `length_slot`, the original's local.
template <class Goals, class Holder, class Open>
int32_t seek(Unit u, uint32_t own, int32_t turns, gaddr<int32_t> length_slot, Goals&& goals, Holder&& holder, Open&& open, const char* fn) {
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	int32_t best_enemy = 9999, best_own = 9999;
	// Whether a goal was found; the goals are cities, victory locations or
	// colonies.
	gaddr<const void> enemy_goal = nullptr, own_goal = nullptr;
	int32_t ex = 0, ey = 0, ox = 0, oy = 0;
	const civ3::TradeNet net = civ3::the_trade_net();
	const auto path = [&](int32_t x, int32_t y) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 0x81u, length_slot);
	};
	goals([&](const auto& goal, int32_t x, int32_t y) {
		if (map::tile_at(x, y).get_landmass() != land) return;
		const auto [enemy, mine] = holder(goal, x, y);
		if (enemy) {
			if (map::count_units_at(x, y, 6u, u.owner(), 0, -1) != 0) return;
			if (path(x, y) <= 0) return;
			const int32_t length = civ3::deref(length_slot);
			if (path_turns(u, length, fn) <= turns && length < best_enemy) best_enemy = length, enemy_goal = goal.ptr(), ex = x, ey = y;
		} else if (mine && static_cast<uint8_t>(own)) {
			if (!open(x, y) || path(x, y) <= 0) return;
			const int32_t length = civ3::deref(length_slot);
			if (path_turns(u, length, fn) <= turns && length < best_own) best_own = length, own_goal = goal.ptr(), ox = x, oy = y;
		}
	});
	if (own_goal) ex = ox, ey = oy;
	else if (!enemy_goal) return 0;
	return trade_net::set_unit_path(net, u.x(), u.y(), ex, ey, u, u.owner(), 0x181u, gaddr<int32_t>(nullptr));
}

// The unit's search of a city of its landmass (an empty one of its owner's
// where `own`, or an enemy's without a defender) within `turns`: the
// direction toward it, or 0.
int32_t ai_seek_city(Unit u, uint32_t own, int32_t turns) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	return seek(u, own, turns, length, [&](auto&& visit) {
		    const IdList cities = the_city_list();
		    for (int32_t i = 0; i <= cities.last(); ++i) {
			    const City city = find_city(cities, i);
			    if (city) visit(city, int32_t{city.x()}, int32_t{city.y()});
		    }
	    }, [&](City goal, int32_t, int32_t) {
		    const City city = goal;
		    const bool enemy = u.is_enemy_of_player(city.owner(), 1u) != 0;
		    return std::pair{enemy, !enemy && u32(int32_t{city.owner()}) == u32(u.owner())};
	    }, [&](int32_t x, int32_t y) { return garrison_open(u, x, y); }, "unit_ai_seek_city");
}

// Its search of a victory location of its landmass, for a land unit: one
// that no one or an enemy holds, or one its owner holds where `own`.
int32_t ai_seek_victory_location(Unit u, uint32_t own, int32_t turns) {
	if (type_of(u.type()).unit_class() != 0) return 0;
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	return seek(u, own, turns, length, [&](auto&& visit) {
		    const IdList places = civ3::victory_locations();
		    for (int32_t i = 0; i <= places.last(); ++i)
			    if (const MapBuilding place{places.object(i).as<MapBuilding>()})
				    visit(place, int32_t{place.x()}, int32_t{place.y()});
	    }, [&](const MapBuilding&, int32_t x, int32_t y) {
		    const int32_t holder = map::holder_at(x, y, u.owner(), true);
		    const bool enemy =
		        holder == -1 || static_cast<uint8_t>(u.is_enemy_of_player(holder, true)) != 0;
		    return std::pair{enemy, !enemy && holder == u.owner()};
	    }, [&](int32_t x, int32_t y) { return garrison_open(u, x, y); }, "unit_ai_seek_victory_location");
}

// Its search of a colony of its landmass (C3X's Unit_seek_colony): an
// enemy's, or its owner's where `own` that no defender (for an attacker, no
// defender or attacker) holds and that a city of its owner's is connected
// to.
int32_t seek_colony(Unit u, uint32_t own, int32_t turns) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const Map map = the_map();
	return seek(u, own, turns, length, [&](auto&& visit) {
		    const IdList colonies = civ3::colonies();
		    for (int32_t i = 0; i <= colonies.last(); ++i)
			    if (const MapBuilding place{colonies.object(i).as<MapBuilding>()})
				    visit(place, int32_t{place.x()}, int32_t{place.y()});
	    }, [&](MapBuilding goal, int32_t, int32_t) {
		    const uint32_t owner = goal.owner();
		    const bool enemy = static_cast<uint8_t>(u.is_enemy_of_player(static_cast<int32_t>(owner), true)) != 0;
		    return std::pair{enemy, !enemy && owner == u32(u.owner())};
	    }, [&](int32_t x, int32_t y) {
		    int32_t defenders = map::count_units_at(x, y, 3u, 1, -1, -1);
		    if (!strategy(u.type(), 1)) defenders = plus(defenders, map::count_units_at(x, y, 3u, 0, -1, -1));
		    if (defenders != 0) return false;
		    return map::tile(map, index_of(map, x, y)).connected_city()[u32(u.owner())] != -1;
	    }, "unit_seek_colony");
}

// The way of an AI's unit to (x, y), which the way to its owner's capital
// and the way home of a captive share: from a city an airlift (action
// 0x10000004) where it may; a step toward it on the same landmass; boarding
// a transport in its city; or a step toward the transport for (x, y)'s
// landmass reached in the fewest turns from a city of its owner's (the
// last of equal ones); else it waits (state 0x1d). Whether it had its
// turn: not where its way leads nowhere, nor where waiting leaves it no
// orders. The path's length is the original's local, 4 below the entry
// esp.
bool go_to(Unit u, int16_t land, int32_t x, int32_t y, const char* fn) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net();
	const auto in_city = [&] { return tile::has_city(tile_there(u.x(), u.y())); };
	const auto go = [&](int32_t direction) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
	};
	if (in_city() && (type_of(u.type()).actions()[1] & 4) && can_airlift(u)) {
		civ3::units::set_escortee(u, -1);
		airlift(u, x, y);
		return true;
	}
	if (map::tile(the_map(), index_of(the_map(), x, y)).get_landmass() == land) {
		const int32_t direction =
		    trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 1u, gaddr<int32_t>(nullptr));
		if (direction < 0) return false;
		if (direction > 0) return go(direction), true;
	}
	if (in_city()) {
		const Unit transport = find_transport(u, int32_t{u.x()}, int32_t{u.y()});
		if (transport) {
			civ3::units::set_escortee(u, -1);
			load(u, transport);
			return true;
		}
	}
	Unit best = Unit::none();
	int32_t fewest = 9999;
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || u32(int32_t{city.owner()}) != u32(u.owner())) continue;
		if (map::tile(the_map(), index_of(the_map(), city.x(), city.y())).get_landmass() != land) continue;
		const Unit transport = find_transport(u, int32_t{city.x()}, int32_t{city.y()});
		if (!transport) continue;
		if (trade_net::set_unit_path(net, u.x(), u.y(), transport.x(), transport.y(), u, u.owner(), 1u, length) <= 0)
			continue;
		const int32_t len = civ3::deref(length);
		int32_t turns = 0;
		if (len >= 1) {
			const int32_t over = minus(max_move_points(u), u.moves_used());
			const int32_t left = over < 0 ? 0 : over < 10000 ? over : 9999;
			turns = plus(quotient(plus(minus(minus(max_move_points(u), left), 1), len), max_move_points(u), fn),
			             1);
		}
		if (turns <= fewest) fewest = turns, best = transport;
	}
	if (best) {
		const Unit transport = best;
		const int32_t direction =
		    trade_net::set_unit_path(net, u.x(), u.y(), transport.x(), transport.y(), u, u.owner(), 1u, gaddr<int32_t>(nullptr));
		if (direction < 0) return false;
		if (direction > 0) return go(direction), true;
	}
	civ3::units::set_escortee(u, -1);
	set_state(u, 0x1d);
	return static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0;
}

// The AI's unit's way to its owner's capital (C3X's Unit_ai_go_to_capital):
// none without one.
bool ai_go_to_capital(Unit u) {
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	const City capital{the_city_list().object(civ3::player(u32(u.owner())).capital()).as<City>()};
	if (!capital) return false;
	return go_to(u, land, capital.x(), capital.y(), "unit_ai_go_to_capital");
}

// A captive's way home in a game of Reverse Capture the Flag (flag 0x20000):
// to the map building its search names, none without one.
bool ai_take_captive_home(Unit u) {
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	const civ3::MapBuilding home = ai_captive_home(u);
	if (!home) return false;
	return go_to(u, land, home.x(), home.y(), "unit_ai_take_captive_home");
}

// A unit's strength as a defender, as the choice of defender weighs it:
// its hit points left (0 to 9999) by its fortification and defence.
int32_t defender_strength(Unit u) {
	const int32_t left = minus(max_hit_points(u), u.damage());
	const auto hit_points = civ3::clamp_int(left, 0, 9999);
	const auto fortified = civ3::units::fortification_bonus(u);
	return times(times(plus(fortified, 100), defence_strength(u)), hit_points) / 100;
}

// An unhurt defender's choice of a unit of the strategy to escort, where
// its own type lacks the strategy and it is neither of ability 0x11 nor 7:
// of its owner's units of the strategy (not one faster than it by `slower`'s
// low byte, not one fortified or of state 0xf in a city by `away`'s, only
// one carrying units by `loaded`'s), not of ability 7, without more strong
// escorts near it than it needs (has_strong_escorts) and with not enough
// escorters, and except for the transports
// (strategies 10 and 11) not one the choice of defender prefers to it,
// the first on its tile, or else the one it reaches within the turns of
// global escort_turns that wants the most escorters, the nearer of two
// within a turn. Whether it joined it; it lets go of its escortee where
// the escortee takes it not. The path's length is the original's local,
// 8 below the entry esp.
bool seek_escortee(Unit u, int32_t s, uint32_t slower, uint32_t away, uint32_t loaded) {
	if ((type_of(u.type()).ai_strategies() & bit(s)) || u.damage() > 0) return false;
	if (defence_strength(u) == 0) return false;
	if (has_ability(u, 0x11) || has_ability(u, 7)) return false;
	const IdList units = the_unit_list();
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	int32_t best_turns = 9999, best_want = 0;
	Unit best{0};
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit e = find_unit(units, i);
		if (!e || e == u || e.owner() != u.owner() || !(type_of(e.type()).ai_strategies() & bit(s))) continue;
		if (static_cast<uint8_t>(slower)) {
			const int32_t theirs = max_move_points(e);
			if (theirs > max_move_points(u)) continue;
		}
		if (static_cast<uint8_t>(away)) {
			const Map map = the_map();
			if (tile::has_city(map::tile(map, index_of(map, e.x(), e.y()))) &&
			    (e.state() == 1 || e.state() == 0xf))
				continue;
		}
		if (static_cast<uint8_t>(loaded) && static_cast<uint32_t>(civ3::units::carried_count(e)) == 0) continue;
		if (s != 0xb && s != 0xa) {
			const int32_t mine = defender_strength(u);
			const int32_t theirs = defender_strength(e);
			if (fighter::prefer_defender(the_fighter(), e, theirs, u, mine, true)) continue;
		}
		if (has_ability(e, 7) || static_cast<uint8_t>(e.has_strong_escorts(u)) ||
		    static_cast<uint8_t>(e.has_enough_escorts()))
			continue;
		if (u.x() == e.x() && u.y() == e.y()) {
			civ3::units::set_escortee(u, e.id());
			set_state(u, 0);
			return true;
		}
		if (trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), e.x(), e.y(), u, u.owner(), 1u, length) <= 0)
			continue;
		const int32_t turns = path_turns(u, civ3::deref(length), "unit_ai_seek_escortee");
		if (turns > escort_turns()) continue;
		const auto escorters = escorter_count(e, true);
		const int32_t want = minus(static_cast<int32_t>(e.escorts_needed()), escorters);
		if ((turns < best_turns && want >= best_want) || (minus(turns, 1) <= best_turns && want > best_want))
			best_turns = turns, best = e, best_want = want;
	}
	if (!best) return false;
	civ3::units::set_escortee(u, best.id());
	if (!has_escorter(best, u.id())) return false;
	set_state(u, 0);
	return true;
}

// The searches of a worker job's work that ai_work makes (unit_ai_work_order
// and its three): the city whose work it does is in `shared`, its own city
// (ai_city), else the nearest of its owner's on its landmass, which they find
// once and keep for the next search.
namespace {

City shared_city(gaddr<gaddr<City>> shared) { return *civ3::deref(shared); }
bool can(Unit u, int32_t job, int32_t x, int32_t y) {
	return players::can_do_worker_job(player_at(u.owner()), job, x, y, false);
}
// Whether its owner has the tech and resources of a job (3, a road; 4, a
// railroad) at (x, y).
bool may_build(Unit u, int32_t job, int32_t x, int32_t y) {
	const int32_t tech = civ3::the_scenario().worker_jobs()[u32(job)].required_tech();
	return players::has_tech(player_at(u.owner()), tech) &&
	       players::has_resources_for_job(player_at(u.owner()), job, x, y);
}
// Its job's state, after letting go of its escortee, for the city's work.
void work_for(Unit u, City city, int32_t state) {
	u.ai_city() = city.id();
	civ3::units::set_escortee(u, -1);
	set_state(u, state);
}
// The worker strategy's bit of the type's worker actions that builds a
// barricade.
bool barricades(Unit u) { return (type_of(u.type()).actions()[biq::UnitType::worker_actions] & (1u << 16)) != 0; }
constexpr int32_t job_road = 3, job_railroad = 4, job_fortress = 2, job_barricade = 0xc;
bool connected(City city, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::trade_net::tile_connected(civ3::the_trade_net(), city, x, y)) != 0;
}

} // namespace

// The city's tile to work, by its slot 0x40, where a path reaches it: but
// first an aqueduct's job (state 0x14) in a small city that cannot grow
// without one, where its owner lacks the tech flag 2 and no fresh water is
// near, and the city's slot 0x30's job (state 0x18), each where the unit
// keeps it. A tile of no city's area that is no pollution is worked only
// where slot 0x44 is at most the city's 0x138 and one (two for the
// capital). The offsets are locals 0x10 and 0xc below the entry esp.
bool ai_work_city_tile(Unit u, gaddr<gaddr<City>> shared) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const City city = shared_city(shared);
	if (!city) return false;
	// Whether its orders are exact (status bit 4 clear), which the original
	// passes in the low byte of the status shifted.
	const uint32_t exact = ((u.status() >> 4) & 0xFFFFFF00u) | (((u.status() >> 4) & 1) ^ 1);
	const auto kept = [&] {
		return static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0;
	};
	if (!players::knows_tech_with_flags(player_at(u.owner()), 2u) && city.yields()[City::food_surplus] <= 1 &&
	    cities::requires_improvement_to_grow(city) == -1 &&
	    !static_cast<uint8_t>(civ3::map::near_fresh_water(civ3::the_map(), int32_t{city.x()}, int32_t{city.y()}, true)) &&
	    (exact & 1)) {
		const int32_t was = u.ai_city();
		u.ai_city() = city.id();
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x14);
		if (kept()) return true;
		u.ai_city() = was;
	}
	if (static_cast<uint8_t>(city.has_polluted_tile())) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x18);
		if (kept()) {
			u.ai_city() = -1;
			return true;
		}
	}
	const int32_t n = static_cast<int32_t>(city.best_worker_tile(u, exact));
	if (n == 0) return false;
	map::neighbor_offset(n, dx, dy);
	const Map map = the_map();
	const int32_t wx = map::wrap_x(map, plus(int32_t{city.x()}, civ3::deref(dx)));
	const int32_t wy = map::wrap_y(map, plus(int32_t{city.y()}, civ3::deref(dy)));
	const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
	if (x >= map.width() || y >= map.height()) return false;
	const Tile t = map::tile(map, index_of(map, wx, wy));
	if (t.city_area() == -1 && !static_cast<uint8_t>(t.has_pollution_or_craters(0))) {
		const int32_t capital = civ3::player(u32(int32_t{city.owner()})).capital();
		const int32_t worth = static_cast<int32_t>(city.tiles_without_jobs(exact));
		if (worth > plus(city.population().size(), city.id() == capital ? 2 : 1)) return false;
	}
	if (u.x() == x && u.y() == y) {
		u.ai_city() = city.id();
		civ3::units::set_escortee(u, -1);
		const int32_t state = city.instruct_worker(u.x(), u.y(), exact, Unit::none());
		set_state(u, state);
		return true;
	}
	if (trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), x, y, u, u.owner(), 1u, gaddr<int32_t>(nullptr)) <= 0)
		return false;
	work_for(u, city, going_to);
	u.goto_x() = x;
	u.goto_y() = y;
	return true;
}

// A road (state 0x11) or railroad (0x12) to connect a resource to the city:
// of the tiles within its radius (culture_level) on the unit's landmass and its
// owner's territory that the trade network has not connected, one of a
// tradable resource the owner sees and the city lacks that no other worker
// is routed to, the nearest from the city by a path; the unit at it builds
// toward the city, else where it is connected goes there to build, else
// outside a network game it goes to the city. The offsets and the path's
// length are locals 0x14, 0x10 and 0x20 below the entry esp.
bool ai_work_resource_route(Unit u, gaddr<gaddr<City>> shared) {
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	const City city = shared_city(shared);
	if (!city) return false;
	const Map map = the_map();
	const civ3::TradeNet net = civ3::the_trade_net();
	int32_t shortest = 9999, bx = -1, by = -1;
	for (int32_t n = 1;; ++n) {
		const int32_t side = plus(times(city.culture_level(), 2), 1);
		if (n >= times(side, side)) break;
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map::wrap_x(map, plus(int32_t{city.x()}, civ3::deref(dx)));
		const int32_t wy = map::wrap_y(map, plus(int32_t{city.y()}, civ3::deref(dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (!map::in_bounds(map, x, y)) continue;
		if (map::tile_at(x, y).get_landmass() != land) continue;
		const Tile t = map::tile(map, index_of(map, wx, wy));
		if ((static_cast<uint32_t>(t.get_territory()) & 0xFF) != u32(u.owner())) continue;
		if (connected(city, x, y)) continue;
		const int32_t r = tile::resource_visible_to(map::tile(map, index_of(map, wx, wy)), u.owner());
		if (r == -1) continue;
		const biq::Resource good = civ3::the_scenario().resources()[u32(r)];
		if (!civ3::biq::resource::is_tradable(good)) continue;
		if (cities::has_resource(city, r)) continue;
		if (players::route_workers_to(player_at(u.owner()), x, y) != 0) continue;
		if (trade_net::set_unit_path(net, int32_t{city.x()}, int32_t{city.y()}, x, y, u, u.owner(), 0x21u, length) <= 0)
			continue;
		const int32_t len = civ3::deref(length);
		if (len < shortest) shortest = len, bx = x, by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return false;
	const int32_t cx = city.x(), cy = city.y();
	if (!may_build(u, job_road, cx, cy) && !may_build(u, job_railroad, cx, cy)) return false;
	const auto build = [&](int32_t x, int32_t y, bool rail_by_target) {
		const bool rail = rail_by_target ? may_build(u, job_railroad, bx, by) : may_build(u, job_railroad, cx, cy);
		work_for(u, city, rail ? 0x12 : 0x11);
		u.goto_x() = x;
		u.goto_y() = y;
		return true;
	};
	if (u.x() == bx && u.y() == by && (may_build(u, job_road, bx, by) || may_build(u, job_railroad, bx, by)) &&
	    trade_net::set_unit_path(net, u.x(), u.y(), cx, cy, u, u.owner(), 0x41u, gaddr<int32_t>(nullptr)) > 0)
		return build(cx, cy, true);
	if (connected(city, u.x(), u.y()) &&
	    trade_net::set_unit_path(net, u.x(), u.y(), bx, by, u, u.owner(), 0x41u, gaddr<int32_t>(nullptr)) > 0)
		return build(bx, by, false);
	if (civ3::net::is_multiplayer()) return false;
	if (trade_net::set_unit_path(net, u.x(), u.y(), cx, cy, u, u.owner(), 1u, gaddr<int32_t>(nullptr)) <= 0) return false;
	work_for(u, city, going_to);
	u.goto_x() = cx;
	u.goto_y() = cy;
	return true;
}

// A fortress (state 4) or barricade (0xe) on a chokepoint of its owner's
// territory on its landmass that its defenders (filter 3's kind 1) hold
// and no other worker is at: its own tile, else the cheapest by the path's
// length and the defenders there of filter 2's kind 0xc, which it heads
// for (state 0x10) without taking it on now (false). The path's length is
// a local 0x20 below the entry esp.
bool ai_work_fortress(Unit u, gaddr<gaddr<City>> shared) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const Map map = the_map();
	const int16_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	if (!shared_city(shared)) return false;
	int32_t cheapest = 9999, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t ty = quotient(i & 0xFFFF, half, "unit_ai_work_fortress");
		const int32_t tx = plus(ty & 1, times((i & 0xFFFF) % half, 2));
		if (map::tile(map, index_of(map, tx, ty)).get_landmass() != land) continue;
		const Tile t = map::tile(map, index_of(map, tx, ty));
		if ((static_cast<uint32_t>(t.get_territory()) & 0xFF) != u32(u.owner())) continue;
		if (!static_cast<uint8_t>(map::tile(map, index_of(map, tx, ty)).is_chokepoint())) continue;
		const int32_t x = tx & 0xFFFF, y = ty & 0xFFFF;
		if (map::count_units_at(x, y, 3u, 1, -1, -1) == 0) continue;
		const bool here = u.x() == x && u.y() == y;
		if (!here && players::workers_at(player_at(u.owner()), x, y) > 1) continue;
		if (!can(u, job_fortress, x, y) && !(can(u, job_barricade, x, y) && barricades(u))) continue;
		if (here) {
			bx = x, by = y;
			break;
		}
		if (trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), x, y, u, u.owner(), 1u, length) <= 0)
			continue;
		const int32_t len = plus(civ3::deref(length), 1);
		const int32_t cost = times(plus(map::count_units_at(x, y, 2u, 0xc, -1, -1), 1), len);
		if (cost < cheapest) cheapest = cost, bx = x, by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return false;
	u.ai_city() = -1;
	civ3::units::set_escortee(u, -1);
	if (u.x() == bx && u.y() == by) {
		set_state(u, can(u, job_barricade, bx, by) && barricades(u) ? 0xe : 4);
		return true;
	}
	set_state(u, going_to);
	u.goto_x() = bx;
	u.goto_y() = by;
	return false;
}

// The work of a job's state (ai_work's): a fortress for 1, a road or
// railroad for 0x11 and 0x12 (the city's tile first), the city's tile for
// 0x14 and 0x16 to 0x18, none for the others. Without a city to work for,
// one of the AI's with cities takes none, and any other fortifies.
bool ai_work_order(Unit u, int32_t state, gaddr<gaddr<City>> shared) {
	const Map map = the_map();
	const int16_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	if (!shared_city(shared)) {
		civ3::deref(shared) = find_city(the_city_list(), u.ai_city());
		if (!shared_city(shared)) {
			civ3::deref(shared) =
			    civ3::map::nearest_city(u.x(), u.y(), u.owner(), int32_t{land}, -1, -1, civ3::City::none());
			if (!shared_city(shared)) {
				u.ai_city() = -1;
				if (!human(u.owner()) && civ3::player(u32(u.owner())).city_count() > 0) return false;
				u.ai_city() = -1;
				civ3::units::set_escortee(u, -1);
				set_state(u, Unit::fortified);
				return true;
			}
		}
	}
	switch (state) {
	case 1: return ai_work_fortress(u, shared);
	case 0x11:
	case 0x12: return ai_work_city_tile(u, shared) || ai_work_resource_route(u, shared);
	case 0x14:
	case 0x16:
	case 0x17:
	case 0x18: return ai_work_city_tile(u, shared);
	default: return false;
	}
}

// The worker jobs a unit of another strategy takes on as its type's worker
// actions allow: a fortress (bit 4, state 1), a road or railroad to a
// target (bits 2 and 3, states 0x11 and 0x12), irrigation and the changes
// of terrain (bits 6 to 8 and 10, state 0x14), each through the search of
// its work. Whether it took one. The searches share the original's local,
// 4 below the entry esp, 0 at first; the argument is unread.
bool ai_work(Unit u, uint32_t) {
	civ3::storage_t<gaddr<City>> shared_storage{};
	const civ3::Ptr<City> shared = civ3::local_view<gaddr<City>>(shared_storage);
	shared.set(nullptr);
	const biq::UnitType r = type_of(u.type());
	const auto work = [&](uint32_t state) {
		return ai_work_order(u, static_cast<int32_t>(state), shared.ptr());
	};
	if ((r.actions()[2] & (1u << 4)) && work(1)) return true;
	if ((r.actions()[2] & (1u << 2)) && work(0x11)) return true;
	if ((r.actions()[2] & (1u << 3)) && work(0x12)) return true;
	return (r.actions()[2] & (1u << 6 | 1u << 7 | 1u << 8 | 1u << 10)) && work(0x14);
}

// The unit lets go of its escortee and takes the state: whether it had its
// turn, by carrying out its orders or keeping them.
bool take_order_at(Unit u, int32_t state) {
	civ3::units::set_escortee(u, -1);
	set_state(u, state);
	return static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0;
}

// The explorers' move function (strategy bit 3): a unit of special actions
// 14 or 28 moves to the best tile around it where it finds one; while its
// owner's count 0x1604 for its landmass is 0 it explores (state 0x1a), and
// else in a city disbands; a wounded unit heals (state 0x1b); else it does
// a worker's job, or waits (state 0x1d), or fortifies.
void ai_explore(Unit u) {
	const Map map = the_map();
	const int16_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	if ((type_of(u.type()).actions()[1] & 0x10004000u) &&
	    ai_seek_best_tile(u))
		return;
	if (player_at(u.owner()).unknown_1604()[u32(int32_t{land})] == 0) {
		if (take_order_at(u, 0x1a)) return;
	} else if (map::city_at(u.x(), u.y())) {
		disband(u);
		return;
	}
	if (u.damage() > 0 && take_order_at(u, 0x1b)) return;
	if (ai_work(u, 3u)) return;
	if (!take_order_at(u, 0x1d)) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	}
}

// The unit fortifies, letting go of its escortee.
void fortify(Unit u) {
	civ3::units::set_escortee(u, -1);
	set_state(u, 1);
}

// A unit with no escorter that may move: where one is with it, it
// fortifies; else near an enemy (as far as ability 0x11 allows) it goes for
// cover (state 0x1c), or fortifies.
void guard_alone(Unit u, bool escorted) {
	if (escorted) return fortify(u);
	const bool exposed = !has_ability(u, 0x11);
	if (!static_cast<uint8_t>(civ3::players::find_enemy_near(civ3::player(u32(u.owner())), u32(u.x()), u32(u.y()), true, exposed, false, true, false, 0x31, gaddr<int32_t>(nullptr))))
		return fortify(u);
	if (!take_order_at(u, 0x1c)) fortify(u);
}

// The direction toward the nearest of the owner's cities on the landmass
// that `wanted` takes, by the path's length (the original's local at
// `length`), or -1 for none.
template <class Wanted>
int32_t toward_city(Unit u, int32_t land, gaddr<int32_t> length, Wanted&& wanted) {
	const Map map = the_map();
	const civ3::TradeNet net = civ3::the_trade_net();
	int32_t nearest = 9999, bx = -1, by = -1;
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || u32(int32_t{city.owner()}) != u32(u.owner())) continue;
		if (map::tile(map, index_of(map, city.x(), city.y())).get_landmass() != land || !wanted(city)) continue;
		if (trade_net::set_unit_path(net, u.x(), u.y(), int32_t{city.x()}, int32_t{city.y()}, u, u.owner(), 1u, length) > 0 &&
		    civ3::deref(length) < nearest)
			nearest = civ3::deref(length), bx = city.x(), by = city.y();
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return -1;
	return trade_net::set_unit_path(net, u.x(), u.y(), bx, by, u, u.owner(), 0x101u, gaddr<int32_t>(nullptr));
}

// The kings' move function (strategy bit 19, the regicide games' kings): a
// king alone in a city stays; one with an escorter that may move follows
// the path it has, or waits for its escorters, or heads for its owner's
// nearest city of its landmass without a king (the path's length is the
// original's local, 4 below the entry esp), else waits (state 0x1d) or
// fortifies; one without stays or goes for cover (guard_alone). The
// escorters' answers are the original's locals 0x19 and 0x1a below the
// entry esp.
void ai_king(Unit u) {
	civ3::storage_t<uint8_t> any_storage{};
	civ3::storage_t<uint8_t> moving_storage{};
	civ3::storage_t<int32_t> result_storage{};
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	if (map::city_at(u.x(), u.y()) &&
	    count_at(u, 0x12u, -1, -1, -1) == 1)
		return fortify(u);
	const gaddr<uint8_t> any = civ3::local_view<uint8_t>(any_storage).ptr(), moving = civ3::local_view<uint8_t>(moving_storage).ptr();
	u.escorts_with_it(any, moving);
	if (!civ3::deref(moving)) return guard_alone(u, civ3::deref(any) != 0);
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	if (direction == 0) {
		if (ai_wait_for_escorts(u)) return;
		direction = toward_city(u, land, civ3::local_view<int32_t>(result_storage).ptr(), [&](City city) {
			return map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, 0x12u, -1, -1, -1) == 0;
		});
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}
	if (!take_order_at(u, 0x1d)) fortify(u);
}

// The leaders' move function (strategy bit 14): without an own city on its
// landmass a leader disbands; in a city it hurries its production. With an
// escorter that may move it follows the path it has, or waits for its
// escorters, or heads for its owner's nearest city of its landmass (the
// path's length is the original's local, 0xc below the entry esp);
// where that gives it no step, in a city it forms an army (on a landmass
// of 0x4b tiles or more with a rival on it), starts a scientific golden
// age, or hurries a city with no shields, else waits (state 0x1d) or
// fortifies; without one it stays or goes for cover (guard_alone).
//
// The original takes only a city whose production takes more than ten
// turns, but it counts the turns of an order of its frame, 8 below the entry
// esp, that it never sets; the rewrite takes every city
// (docs/re/departures.md, "The great leader's order"). It still asks first
// whether it may hurry the city, as the original does. The escorters'
// answers are the original's locals 0x21 and 0x22 below the entry esp.
void ai_move_leader(Unit u) {
	civ3::storage_t<uint8_t> any_storage{};
	civ3::storage_t<uint8_t> moving_storage{};
	civ3::storage_t<int32_t> result_storage{};
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	const Player owner = player_at(u.owner());
	if (owner.cities_on_landmass()[u32(land)] == 0) return disband(u);
	const auto wanted = [&](City city) {
		can_hurry_production(u, city, false);
		return true;
	};
	if (const City city = map::city_at(u.x(), u.y()); city && wanted(city))
		return hurry_production(u);
	const gaddr<uint8_t> any = civ3::local_view<uint8_t>(any_storage).ptr(), moving = civ3::local_view<uint8_t>(moving_storage).ptr();
	u.escorts_with_it(any, moving);
	if (!civ3::deref(moving)) return guard_alone(u, civ3::deref(any) != 0);
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	if (direction == 0) {
		if (ai_wait_for_escorts(u)) return;
		direction = toward_city(u, land, civ3::local_view<int32_t>(result_storage).ptr(), wanted);
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}
	if (const City city = map::city_at(u.x(), u.y()); city) {
		if (map.continents()[u32(land)].tile_count() >= 0x4b &&
		    players::rivals_on_landmass(owner, int32_t{land}) > 0 &&
		    ai_can_form_army(u)) {
			form_army(u);
			return;
		}
		if (ai_can_start_science_age(u))
			return start_science_age(u);
		if (city.shields() == 0) {
			can_hurry_production(u, city, false);
			return hurry_production(u);
		}
	}
	if (!take_order_at(u, 0x1d)) fortify(u);
}

// The artillery's move function (strategy bit 2). Its target is the tile
// within its bombard range (neighbor_offset's first (2 range + 1)^2) that
// its bombardment values most, unless it has attacked this turn without
// blitz (ability 2), where the target is what the original's locals 0x20
// and 0x24 below the entry esp hold, which it never sets on that path
// (unreachable: such a unit has no moves left). In a city that keeps as
// many artillery as slot 0x60 allows it lets go of its escorters. With an
// escorter that may move, it bombards the target, or follows the path it
// has, or waits for its escorters, or heads for the nearest tile in range
// of the landmass's city of its owner's (count 0x1608), fortifying where it
// stands on one (the path's length is the original's local, 8 below the
// entry esp); where that gives it no step, it does a worker's job, or
// waits (state 0x1d), or fortifies. Otherwise (and alone after going for
// cover, guard_alone, where that gives it no turn) it bombards the target
// or fortifies. The offsets are the original's locals 0x1c and 0x18 below
// the entry esp, the escorters' answers 0x25 and 0x26.
void ai_move_artillery(Unit u) {
	civ3::storage_t<uint8_t> any_storage{};
	civ3::storage_t<uint8_t> moving_storage{};
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const auto tiles = [&] {
		const int32_t side = plus(times(type_of(u.type()).bombard_range(), 2), 1);
		return times(side, side);
	};
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	civ3::storage_t<int32_t> ty_storage{};
	civ3::storage_t<int32_t> tx_storage{};
	int32_t tx = civ3::local_view<int32_t>(tx_storage), ty = civ3::local_view<int32_t>(ty_storage);
	if (!(u.status() & 4) || has_ability(u, 2)) {
		int32_t best = 0;
		tx = ty = -1;
		for (int32_t n = 1; n < tiles(); ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
			const int32_t y = map::wrap_y(map, plus(civ3::deref(dy), u.y()));
			if (!inside(x, y)) continue;
			const int32_t value = ai_bombard_value(u, x, y, 1u);
			if (value > best) best = value, tx = x, ty = y;
		}
	}
	const auto bombard_or_fortify = [&] {
		if (!inside(tx, ty)) return fortify(u);
		civ3::units::set_escortee(u, -1);
		units::bombard(u, tx, ty);
	};
	if (const City city = map::city_at(u.x(), u.y()); city) {
		const auto artillery = count_at(u, 2u, 2, -1, -1);
		if (artillery <= static_cast<int32_t>(city.is_metropolis())) {
			civ3::units::release_escorters(u);
			return bombard_or_fortify();
		}
	}
	const gaddr<uint8_t> any = civ3::local_view<uint8_t>(any_storage).ptr(), moving = civ3::local_view<uint8_t>(moving_storage).ptr();
	u.escorts_with_it(any, moving);
	if (!civ3::deref(moving)) {
		if (!civ3::deref(any)) {
			const bool exposed = !has_ability(u, 0x11);
			if (static_cast<uint8_t>(civ3::players::find_enemy_near(civ3::player(u32(u.owner())), u32(u.x()), u32(u.y()), true, exposed, false, true, false, 0x31, gaddr<int32_t>(nullptr))) &&
			    take_order_at(u, 0x1c))
				return;
		}
		return bombard_or_fortify();
	}
	if (inside(tx, ty)) return bombard_or_fortify();
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	if (direction == 0) {
		if (ai_wait_for_escorts(u)) return;
		direction = -1;
		const City home{the_city_list().object(player_at(u.owner()).unknown_1608()[u32(land)]).as<City>()};
		if (home) {
			civ3::storage_t<int32_t> length_storage{};
			const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
			const civ3::TradeNet net = civ3::the_trade_net();
			int32_t nearest = 9999, bx = -1, by = -1;
			for (int32_t n = 1; n < tiles(); ++n) {
				map::neighbor_offset(n, dx, dy);
				const int32_t x = map::wrap_x(map, plus(home.x(), civ3::deref(dx)));
				const int32_t y = map::wrap_y(map, plus(home.y(), civ3::deref(dy)));
				if (!inside(x, y) || map::tile(map, index_of(map, x, y)).get_landmass() != land) continue;
				if (u.x() == x && u.y() == y) return fortify(u);
				if (trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 0x201u, length) > 0 &&
				    civ3::deref(length) < nearest)
					nearest = civ3::deref(length), bx = x, by = y;
			}
			if (inside(bx, by))
				direction = trade_net::set_unit_path(net, u.x(), u.y(), bx, by, u, u.owner(), 0x301u, gaddr<int32_t>(nullptr));
		}
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}
	if (ai_work(u, 2u)) return;
	if (!take_order_at(u, 0x1d)) fortify(u);
}

// The barbarians' move function (player 0's units): none for a unit without
// attack or defence, nor for one that has attacked this turn without blitz
// (ability 2), nor for the last guard of its camp (of the basic barbarian
// type, or a defender of filter 6).
//
// On land, without a path to follow, it attacks the first enemy unit in
// the 24 tiles around it on its landmass that the battle's odds give it
// (Fighter_eval_tile_vulnerability's 0x400) within a turn; or seeks a city
// or a colony of its landmass; or pillages its tile; heals (state 0x1b) if
// wounded; or goes for the nearest of the enemies' tiles in the 168 around
// it, a tile without a city counting twice the path. At sea it bombards the
// tile in its range its bombardment values most where it can bombard and
// lacks ability 3, or goes for the nearest enemy tile, not doubling. That
// failing, it wanders to the neighbour (not the tile it came from) with
// the highest random draw out of 0x100, at sea with sixteen times the
// steps to the nearest city added, where Game+0x514 is set and on every
// other turn by its id. Else it fortifies.
//
// The land's search of the 168 tiles takes the wrapped y from dx, not dy.
// The offsets are the original's locals 0x18 and 0x14 below the entry esp,
// the paths' length 0xc below.
void ai_barbarian(Unit u) {
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net();
	if (attack_strength(u) == 0 || defence_strength(u) == 0) return fortify(u);
	const int32_t kind = type_of(u.type()).unit_class();
	if (kind != 0 && kind != 1) return fortify(u);
	if ((u.status() & 4) && !has_ability(u, 2)) return fortify(u);
	const auto near = [&](int32_t n, bool y_from_dx) {
		map::neighbor_offset(n, dx, dy);
		const int32_t x = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
		const int32_t y = map::wrap_y(map, plus(civ3::deref(y_from_dx ? dx : dy), u.y()));
		return std::pair{x & 0xFFFF, y & 0xFFFF};
	};
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto on_land = [&](int32_t x, int32_t y) {
		return x < map.width() && y < map.height() && map::tile(map, index_of(map, x, y)).get_landmass() == land;
	};
	const auto enemy_at = [&](int32_t x, int32_t y) {
		const int32_t holder = map::holder_at(x, y, u.owner(), true);
		return holder != -1 && civ3::player(u32(u.owner())).at_war()[u32(holder)] != 0;
	};
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, out);
	};
	const auto go = [&](int32_t direction, uint32_t flag) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, static_cast<uint8_t>(flag) != 0);
	};
	// The nearest enemy tile among the 168 around it, by the path's length.
	const auto nearest_enemy = [&](bool doubling) {
		int32_t nearest = 9999, bx = -1, by = -1;
		for (int32_t n = 1; n < 0xa9; ++n) {
			const auto [x, y] = near(n, doubling);
			if (!on_land(x, y) || !enemy_at(x, y) || path(x, y, 0x81u, length) <= 0) continue;
			if (doubling && !tile::has_city(map::tile(map, index_of(map, x, y))))
				civ3::deref(length) = times(civ3::deref(length), 2);
			if (civ3::deref(length) < nearest) nearest = civ3::deref(length), bx = x, by = y;
		}
		return inside(bx, by) ? path(bx, by, 0x181u, gaddr<int32_t>(nullptr)) : -1;
	};

	if (kind == 0 && static_cast<uint8_t>(tile_there(u.x(), u.y()).has_camp(0))) {
		const int32_t basic = civ3::the_scenario().rules().basic_barbarian();
		const auto guards = static_cast<int32_t>(
		    u.type() == basic ? count_at(u, 1u, basic, -1, -1)
		                      : count_at(u, 6u, -1, 0, -1));
		if (guards == 1) return fortify(u);
	}
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	if (direction == 0 && kind == 0) {
		for (int32_t n = 1; n < 0x19; ++n) {
			const auto [x, y] = near(n, false);
			if (!on_land(x, y) || !enemy_at(x, y)) continue;
			if (fighter::eval_tile_vulnerability(the_fighter(), u, x, y) != 0x400)
				continue;
			if (path(x, y, 0x81u, length) <= 0) continue;
			const int32_t len = civ3::deref(length);
			if (len > 0 && path_turns(u, len, "unit_ai_barbarian") > 1) continue;
			direction = inside(x, y) ? path(x, y, 0x181u, gaddr<int32_t>(nullptr)) : 0;
			break;
		}
		if (direction == 0) direction = ai_seek_city(u, 0u, 1);
		if (direction == 0) direction = seek_colony(u, 0u, 2);
		if (direction == 0) {
			if ((type_of(u.type()).actions()[1] & 8) && can_pillage(u, int32_t{u.x()}, int32_t{u.y()}) &&
			    ai_pillage_value(u, int32_t{u.x()}, int32_t{u.y()}) > 0) {
				civ3::units::set_escortee(u, -1);
				civ3::units::attack_tile(u, u.x(), u.y(), false);
				return;
			}
			if (u.damage() > 0 && take_order_at(u, 0x1b)) return;
			direction = nearest_enemy(true);
		}
	} else if (direction == 0) {
		if (type_of(u.type()).bombard_strength() > 0 && !has_ability(u, 3)) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1;; ++n) {
				const int32_t side = plus(times(type_of(u.type()).bombard_range(), 2), 1);
				if (n >= times(side, side)) break;
				const auto [x, y] = near(n, false);
				if (x >= map.width() || y >= map.height()) continue;
				const int32_t value = ai_bombard_value(u, x, y, 1u);
				if (value > best) best = value, bx = x, by = y;
			}
			if (inside(bx, by)) {
				civ3::units::set_escortee(u, -1);
				units::bombard(u, bx, by);
				return;
			}
		}
		direction = nearest_enemy(false);
	}
	if (direction > 0) return go(direction, 0);

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		const auto [x, y] = near(n, false);
		if (!on_land(x, y) || (x == u.previous_x() && y == u.previous_y())) continue;
		int32_t score = random::draw(the_game().random(), 0x100) & 0xFFFF;
		if (kind == 1) {
			civ3::map::nearest_city(x, y, -1, -1, -1, -1, civ3::City::none());
			score = plus(score, times(civ3::map::nearest_city_steps(), 16));
		}
		if (score > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by) && the_game().ai_patrol() && ((u32(u.id()) ^ ~u32(the_game().turn())) & 1)) {
		direction = path(bx, by, 0x81u, gaddr<int32_t>(nullptr));
		if (direction > 0) return go(direction, 1);
	}
	fortify(u);
}

// The dword that has_city leaves in eax, which a caller passes on whole:
// its answer in al over the rest of get_city's eax.
uint32_t city_dword(Tile t) {
	const uint32_t city = t.get_city();
	return (city & 0xFFFFFF00u) | ((city & 0xFFFF) != 0xFFFF ? 1u : 0u);
}

// In a flag game (flags 0x24000) the unit rescues the captives it may and
// takes one it carries home (to the capital, or in Reverse Capture the Flag
// to the flag's place): whether that had its turn.
bool bring_captive(Unit u) {
	if (!(the_game().flags() & 0x24000)) return false;
	if (can_rescue_captive(u)) civ3::units::rescue_captive(u);
	if (u.captive_race() == -1) return false;
	return (the_game().flags() & 0x20000) ? ai_take_captive_home(u) : ai_go_to_capital(u);
}

// The flags' places a unit guards: a unit of filter 0x12 in a regicide game
// (0x1800), a victory location (0x2000), filter 0x13 in a flag game.
bool flag_place(Unit u, int32_t x, int32_t y) {
	const uint32_t flags = the_game().flags();
	if ((flags & 0x1800) && map::count_units_at(x, y, 0x12u, u.owner(), -1, -1) > 0) return true;
	if ((the_game().flags() & 0x2000) && static_cast<uint8_t>(tile_there(x, y).has_victory_location()))
		return true;
	return (the_game().flags() & 0x24000) && map::count_units_at(x, y, 0x13u, u.owner(), -1, -1) > 0;
}

// An unguarded tile's worth for an attack: a quarter, a half where a
// military unit holds it, as it is where a unit of combat stands.
int32_t unguarded(Unit u, int32_t x, int32_t y, int32_t value) {
	if (map::combat_occupier_at(x, y, u.owner(), true) != -1) return value;
	return civ3::map::military_owner_at(x, y, u.owner(), true) == -1 ? value / 4
	                                                                                                                   : value / 2;
}

// The attack of the land units: the tile of the 288 around the unit on its
// landmass held by an enemy whose battle's odds (Fighter_eval_tile_
// vulnerability) are best, plus 0x40 for a building and 0x80 each for a
// city and a flags' place, at least 0x200 and eight times its owner's
// civilization's aggression, an unguarded tile counting a quarter or a
// half, within a turn or next to its owner's territory, the soonest
// reached of equals: the direction toward it (path flags 0x181), or 0.
int32_t attack_target(Unit u, int32_t land, gaddr<int32_t> dx, gaddr<int32_t> dy, gaddr<int32_t> length, const char* fn) {
	const Map map = the_map();
	const civ3::TradeNet net = civ3::the_trade_net();
	const auto tile_at = [&](int32_t x, int32_t y) { return map::tile(map, index_of(map, x, y)); };
	int32_t best = 0, fewest = 9999, bx = -1, by = -1;
	for (int32_t n = 1; n < 0x121; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
		const int32_t wy = map::wrap_y(map, plus(civ3::deref(dy), u.y()));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass() != land) continue;
		const int32_t holder = map::holder_at(x, y, u.owner(), true);
		if (holder == -1) continue;
		if (!u.is_enemy_of_player(holder, city_dword(tile_at(x, y))))
			continue;
		int32_t value = fighter::eval_tile_vulnerability(the_fighter(), u, x, y);
		if (static_cast<uint8_t>(tile_at(x, y).has_building())) value = plus(value, 0x40);
		bool held = false;
		if (tile::has_city(tile_at(x, y))) held = true, value = plus(value, 0x80);
		if (flag_place(u, x, y)) held = true, value = plus(value, 0x80);
		const biq::Civilization civ =
		    civ3::the_scenario().civilizations()[u32(civ3::player(u32(u.owner())).race())];
		const auto aggression = static_cast<int32_t>(civ.effective_aggression());
		if (value < plus(times(aggression, 8), 0x200)) continue;
		if (!held) value = unguarded(u, x, y, value);
		if (value <= best) continue;
		if (trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 0x81u, length) <= 0) continue;
		const int32_t len = civ3::deref(length);
		int32_t turns = 0;
		if (len > 0) {
			turns = path_turns(u, len, fn);
			if (turns > 1 && !static_cast<uint8_t>(civ3::map::territory_near(civ3::the_map(), x, y, u.owner())))
				continue;
		}
		if (turns <= fewest) fewest = turns, best = value, bx = x, by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return 0;
	return trade_net::set_unit_path(net, u.x(), u.y(), bx, by, u, u.owner(), 0x181u, gaddr<int32_t>(nullptr));
}

// The armies' move function (strategy bit 4). In a flag game (flags
// 0x24000) it rescues the captives it may and takes one it carries home
// (to the capital, or in Reverse Capture the Flag the flag's tile). An army
// with room left waits (state 0x1d) to fill up, as does one that has
// attacked this turn without blitz. Otherwise it follows the path it has;
// stays as a city's or a victory location's last garrison (defenders
// twice, artillery and attackers once, at most 2); seeks a city, a victory
// location or a colony of its landmass within a turn; heals when it has
// lost more than a third of its hit points; and attacks the tile among the
// 288 around it whose battle's odds (Fighter_eval_tile_vulnerability) are
// best, plus 0x40 for a building and 0x80 for a city or the flags' guarded
// places, above 0x200 and eight times its civilization's aggression, an
// unguarded tile counting a quarter (a half where a military unit holds
// it), within a turn or near its owner's territory; or heads for its
// landmass's city of its owner's (count 0x1608); or heals; or attacks the
// best of all its enemies' tiles of its landmass (the odds over 64, plus 1
// and 2 as above), the nearest of equals; or boards a transport in its
// city, or heads for the one its owner's cities of its landmass reach
// soonest. That failing, it wanders as the barbarians do, only to its
// owner's territory or a goody hut (worth 0x100 more), else waits or
// fortifies. The offsets are the original's locals 0x10 and 0xc below the
// entry esp, the paths' lengths 0x14 and 4 below.
void ai_army(Unit u) {
	// What the search gives where it had the unit's turn itself.
	constexpr int32_t had_turn = INT32_MAX;
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	civ3::storage_t<int32_t> far_length_storage{};
	civ3::storage_t<int32_t> near_length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), near_length = civ3::local_view<int32_t>(near_length_storage).ptr(), far_length = civ3::local_view<int32_t>(far_length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net();
	const auto flags = [&] { return the_game().flags().get(); };
	const auto tile_at = [&](int32_t x, int32_t y) { return map::tile(map, index_of(map, x, y)); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), how, out);
	};
	const auto wait = [&] {
		if (!take_order_at(u, 0x1d)) fortify(u);
	};
	const auto odds = [&](int32_t x, int32_t y) {
		return fighter::eval_tile_vulnerability(the_fighter(), u, x, y);
	};
	const auto lost_third = [&] { return quotient(max_hit_points(u), 3, "unit_ai_army"); };

	if (bring_captive(u)) return;
	const auto room = [&] {
		const auto capacity = civ3::units::capacity(u);
		return minus(capacity, civ3::units::carried_count(u));
	};
	if (room() >= 0 && room() > 0) return wait();
	if ((u.status() & 4) && !has_ability(u, 2)) return wait();
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		const Tile here = tile_at(u.x(), u.y());
		if (tile::has_city(here) ||
		    ((flags() & 0x2000) && static_cast<uint8_t>(tile_at(u.x(), u.y()).has_victory_location()))) {
			const auto at = [&](int32_t kind) {
				return count_at(u, 3u, kind, -1, -1);
			};
			const int32_t defenders = at(1), artillery = at(4), attackers = at(0);
			if (plus(plus(artillery, times(defenders, 2)), attackers) <= 2) return fortify(u), had_turn;
		}
		if (int32_t d = ai_seek_city(u, 0u, 1)) return d;
		if (flags() & 0x2000)
			if (int32_t d = ai_seek_victory_location(u, 0u, 1)) return d;
		if (int32_t d = seek_colony(u, 0u, 1)) return d;
		if (u.damage() > lost_third() && take_order_at(u, 0x1b)) return had_turn;

		if (int32_t d = attack_target(u, land, dx, dy, near_length, "unit_ai_army")) return d;
		if (u.damage() >= lost_third() && take_order_at(u, 0x1b)) return had_turn;
		if (const City home{the_city_list().object(player_at(u.owner()).unknown_1608()[u32(land)]).as<City>()}; home)
			if (int32_t d = path(home.x(), home.y(), 0x181u, gaddr<int32_t>(nullptr))) return d;
		if (u.damage() > 0 && take_order_at(u, 0x1b)) return had_turn;

		int32_t best = 0, fewest = 9999, bx = -1, by = -1;
		for (int32_t i = 0; i < (map.tile_count() & 0xFFFF); ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = quotient(i & 0xFFFF, half, "unit_ai_army");
			const int32_t column = plus(row & 1, times((i & 0xFFFF) % half, 2));
			if (tile_at(column, row).get_landmass() != land) continue;
			const int32_t x = column & 0xFFFF, y = row & 0xFFFF;
			const int32_t holder = map::holder_at(x, y, u.owner(), true);
			if (holder == -1 || holder == 0) continue;
			if (!static_cast<uint8_t>(u.is_enemy_of_player(holder, true))) continue;
			int32_t value = odds(x, y) / 64;
			if (static_cast<uint8_t>(tile_at(column, row).has_building())) value = plus(value, 1);
			const bool city = tile::has_city(tile_at(column, row));
			if (city) value = plus(value, 2);
			if (flag_place(u, x, y)) value = plus(value, 2);
			else if (!city) value = unguarded(u, x, y, value);
			if (value <= 0 || value < best || path(x, y, 0x81u, far_length) <= 0) continue;
			if (civ3::deref(far_length) < fewest) fewest = civ3::deref(far_length), best = value, bx = x, by = y;
		}
		if (inside(bx, by))
			if (int32_t d = path(bx, by, 0x181u, gaddr<int32_t>(nullptr))) return d;

		if (tile::has_city(tile_at(u.x(), u.y())))
			if (const Unit transport = find_transport(u, int32_t{u.x()}, int32_t{u.y()})) {
				civ3::units::set_escortee(u, -1);
				load(u, transport);
				return had_turn;
			}
		Unit carrier = Unit::none();
		fewest = 9999;
		const IdList cities = the_city_list();
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City city = find_city(cities, i);
			if (!city || u32(int32_t{city.owner()}) != u32(u.owner()) || tile_at(city.x(), city.y()).get_landmass() != land) continue;
			const Unit transport = find_transport(u, int32_t{city.x()}, int32_t{city.y()});
			if (!transport || path(transport.x(), transport.y(), 0x21u, near_length) <= 0) continue;
			const int32_t length = civ3::deref(near_length);
			const int32_t turns = length < 1 ? 0 : path_turns(u, length, "unit_ai_army");
			if (turns <= fewest) fewest = turns, carrier = transport;
		}
		if (carrier) {
			const Unit transport = carrier;
			return path(transport.x(), transport.y(), 0x121u, gaddr<int32_t>(nullptr));
		}
		return 0;
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
		const int32_t wy = map::wrap_y(map, plus(u.y(), civ3::deref(dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass() != land) continue;
		const auto hut = [&] { return static_cast<uint8_t>(tile_at(x, y).has_goody_hut(0)) != 0; };
		if ((static_cast<uint8_t>(tile_at(x, y).get_territory()) != u32(u.owner()) && !hut()) ||
		    (x == u.previous_x() && y == u.previous_y()))
			continue;
		int32_t score = random::draw(the_game().random(), 0x100) & 0xFFFF;
		if (hut()) score = plus(score, 0x100);
		if (score > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by)) {
		if (!the_game().ai_patrol() || !((u32(u.id()) ^ ~u32(the_game().turn())) & 1)) return fortify(u);
		direction = path(bx, by, 0x81u, gaddr<int32_t>(nullptr));
		if (direction > 0) {
			civ3::units::set_escortee(u, -1);
			u.step(direction, true);
			return;
		}
	}
	wait();
}

// The defenders' move function (strategy bit 1). A captive goes home first
// (bring_captive); one that has attacked this turn without blitz waits.
// Otherwise it follows the path it has; stays as the last guard (as many
// as the place wants) of a victory location, a city (of a landmass without
// flag 1, two unless the city is its owner's capital among more than two
// cities, else as many as the city's slot 0x28 keeps), a colony connected
// to its owner's cities, an airfield, a radar tower or a tile of feature 23
// not an enemy's; joins a unit of the flags' strategies, an army, a leader
// or a settler as its escort (seek_escortee); boards a transport, or flies
// from its city to the city with an airport (flag 0x40000) of a player's
// landmass list (count 0x1608) with the fewest units, or boards a carrier;
// seeks a city, victory location, colony, airbase or radar tower of its
// owner's with room within 3 turns; escorts a settler; attacks as the
// armies do (attack_target); heals; goes into reserve (state 0x1e, where
// its landmass has flag 2, as fewer than two others); pillages; goes for
// the best neighbour to pillage (its worth plus a random draw out of 0x80);
// then for the nearest victory location, city wanting defenders, army with
// room, colony, airbase, radar tower or tile of feature 23 to guard, each
// it stands on keeping it; does a worker's job; explores (state 0x1a, where
// its landmass is unexplored and fewer than two others explore, one at
// war); escorts an attacker; goes for the nearest tile to pillage; or for
// the landmass's city of a player's list with fewer than 8 units. Else it
// does a worker's job, or waits, or fortifies. The offsets are the
// original's locals 0x14 and 0x10 below the entry esp, the attack's path
// length 4 below, the others' 0x2c below.
void ai_defence(Unit u) {
	constexpr int32_t had_turn = INT32_MAX;
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	civ3::storage_t<int32_t> near_length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), near_length = civ3::local_view<int32_t>(near_length_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net();
	const Player owner = player_at(u.owner());
	const auto flags = [&] { return the_game().flags().get(); };
	const auto tile_at = [&](int32_t x, int32_t y) { return map::tile(map, index_of(map, x, y)); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), how, out);
	};
	const auto at = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto wait = [&] {
		if (!take_order_at(u, 0x1d)) fortify(u);
	};
	const auto defenders_here = [&] {
		return count_at(u, 3u, 1, -1, -1);
	};
	const auto defenders_at = [&](int32_t x, int32_t y) { return map::count_units_at(x, y, 3u, 1, -1, -1); };
	const auto escort = [&](int32_t s, uint32_t slower, uint32_t away) {
		return seek_escortee(u, s, slower, away, 0u);
	};
	const auto here = [&] { return tile_at(u.x(), u.y()); };
	// The player's own or no one's territory, or an enemy's.
	const auto not_rival = [&](uint32_t t) {
		return t == 0 || t == u32(u.owner()) || static_cast<uint8_t>(u.is_enemy_of_player(static_cast<int32_t>(t), false));
	};
	// The nearest of the places `places` offers by the path's length: their
	// direction (path flags 0x101), 0 for none, or with `stays` had_turn
	// where the unit stands on one, which it keeps.
	const auto nearest = [&](bool stays, auto&& places) -> int32_t {
		int32_t fewest = 9999, bx = -1, by = -1;
		bool kept = false;
		places([&](int32_t x, int32_t y) {
			if (stays && at(x, y)) return kept = true, false;
			if (path(x, y, 1u, length) > 0 && civ3::deref(length) < fewest)
				fewest = civ3::deref(length), bx = x, by = y;
			return true;
		});
		if (kept) return fortify(u), had_turn;
		return inside(bx, by) ? path(bx, by, 0x101u, gaddr<int32_t>(nullptr)) : 0;
	};
	// The map buildings of a list on the landmass that `wanted` takes (the
	// owner's, but for the victory locations), nearest first as above.
	const auto nearest_building = [&](bool stays, IdList items, auto&& wanted) {
		return nearest(stays, [&](auto&& visit) {
			for (int32_t i = 0; i <= items.last(); ++i) {
				const civ3::MapBuilding b{items.object(i).as<civ3::MapBuilding>()};
				if (!b || (items != civ3::victory_locations() && u32(b.owner()) != u32(u.owner()))) continue;
				const int32_t x = b.x(), y = b.y();
				if (tile_at(x, y).get_landmass() != land || !wanted(x, y)) continue;
				if (!visit(x, y)) return;
			}
		});
	};
	// The players' cities on the landmass of their lists (count 0x1608), of
	// players 1 to 31 in the game, that are the unit's owner's.
	const auto list_cities = [&](auto&& visit) {
		for (int32_t k = 1; k < 32; ++k) {
			const Player p = player_at(k);
			if (!(the_game().player_bits() & bit(p.id()))) continue;
			const City city{the_city_list().object(p.unknown_1608()[u32(land)]).as<City>()};
			if (!city || u32(int32_t{city.owner()}) != u32(u.owner())) continue;
			if (!visit(city)) return;
		}
	};
	// The map's tiles of the landmass, in order.
	const auto map_tiles = [&](auto&& visit) {
		for (int32_t i = 0; i < (map.tile_count() & 0xFFFF); ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = quotient(i & 0xFFFF, half, "unit_ai_defence");
			const int32_t column = plus(row & 1, times((i & 0xFFFF) % half, 2));
			if (tile_at(column, row).get_landmass() != land) continue;
			visit(column & 0xFFFF, row & 0xFFFF, column, row);
		}
	};

	if (bring_captive(u)) return;
	if ((u.status() & 4) && !has_ability(u, 2)) return wait();
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		if ((flags() & 0x2000) && static_cast<uint8_t>(here().has_victory_location()) && defenders_here() <= 2)
			return fortify(u), had_turn;
		if (const City city = map::city_at(u.x(), u.y()); city) {
			const bool capital = city.id() == civ3::player(u32(int32_t{city.owner()})).capital();
			if (!(owner.unknown_1600()[u32(land)] & 1) &&
			    (!capital || civ3::player(u32(u.owner())).city_count() <= 2)) {
				if (defenders_here() <= 1) return fortify(u), had_turn;
			} else if (city.keeps_defender(u.type())) {
				return fortify(u), had_turn;
			}
		}
		if ((flags() & 0x1800) && escort(0x13, 0, 0)) return had_turn;
		if ((flags() & 0x24000) && escort(0x12, 0, 0)) return had_turn;
		if ((type_of(u.type()).actions()[1] & 0x10004000u) &&
		    ai_seek_best_tile(u))
			return had_turn;
		if (escort(0xe, 0, 0) || escort(4, 1, 0) || escort(0xd, 0, 0)) return had_turn;
		const City city = map::city_at(u.x(), u.y());
		if (city && city.keeps_defender(u.type()))
			return fortify(u), had_turn;
		if (tile::has_colony(here()) && defenders_here() <= 1 &&
		    here().connected_city()[u32(u.owner())] != -1)
			return fortify(u), had_turn;
		if (static_cast<uint8_t>(here().has_airfield(0)) && defenders_here() <= 2)
			return fortify(u), had_turn;
		if (static_cast<uint8_t>(here().has_radar(0)) && defenders_here() <= 1)
			return fortify(u), had_turn;
		if (static_cast<uint8_t>(here().is_chokepoint()) &&
		    not_rival(static_cast<uint8_t>(here().get_territory())) && defenders_here() <= 1)
			return fortify(u), had_turn;
		if (ai_board_here(u)) return had_turn;
		if (city) {
			const auto board = [&](Unit transport) {
				civ3::units::set_escortee(u, -1);
				load(u, transport);
			};
			if (const Unit transport = find_transport(u, int32_t{u.x()}, int32_t{u.y()}))
				return board(transport), had_turn;
			if (u.damage() > 0) return fortify(u), had_turn;
			if ((type_of(u.type()).actions()[1] & 4) && can_airlift(u)) {
				int32_t fewest = 9999, nearest_d = 9999, bx = -1, by = -1;
				list_cities([&](City to) {
					if (civ3::cities::count_improvements_with_flag(to, 0x40000) <= 0) return true;
					if (at(to.x(), to.y())) return bx = to.x(), by = to.y(), false;
					const int32_t d = map::distance(map, u.x(), u.y(), int32_t{to.x()}, int32_t{to.y()});
					const int32_t n = map::count_units_at(int32_t{to.x()}, int32_t{to.y()}, 6u, -1, 0, -1);
					if (n < fewest || (n == fewest && d < nearest_d)) fewest = n, nearest_d = d, bx = to.x(), by = to.y();
					return true;
				});
				if (inside(bx, by) && !at(bx, by)) {
					civ3::units::set_escortee(u, -1);
					airlift(u, bx, by);
					return had_turn;
				}
			}
			if (const Unit carrier = ai_find_carrier(u, u.x(), u.y()))
				return board(carrier), had_turn;
		}
		if (int32_t d = ai_seek_city(u, 1u, 3)) return d;
		if (flags() & 0x2000)
			if (int32_t d = ai_seek_victory_location(u, 1u, 3)) return d;
		if (int32_t d = seek_colony(u, 1u, 3)) return d;
		if (int32_t d = ai_seek_airbase(u, 3)) return d;
		if (int32_t d = ai_seek_radar_tower(u, 3)) return d;
		if (escort(2, 0, 1)) return had_turn;
		if (int32_t d = attack_target(u, land, dx, dy, near_length, "unit_ai_defence")) return d;
		if (u.damage() > 0 && take_order_at(u, 0x1b)) return had_turn;
		if ((owner.unknown_1600()[u32(land)] & 2) &&
		    players::units_in_state_on(owner, 0x1e, int32_t{land}) < 2 &&
		    take_order_at(u, 0x1e))
			return had_turn;
		if ((type_of(u.type()).actions()[1] & 8) && can_pillage(u, int32_t{u.x()}, int32_t{u.y()}) &&
		    ai_pillage_value(u, int32_t{u.x()}, int32_t{u.y()}) > 0) {
			civ3::units::set_escortee(u, -1);
			civ3::units::attack_tile(u, u.x(), u.y(), false);
			return had_turn;
		}
		{
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1; n < 9; ++n) {
				map::neighbor_offset(n, dx, dy);
				const int32_t wx = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
				const int32_t wy = map::wrap_y(map, plus(civ3::deref(dy), u.y()));
				const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
				if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass() != land) continue;
				const int32_t worth = ai_pillage_value(u, x, y);
				if (worth == 0) continue;
				const int32_t value = plus(worth, random::draw(the_game().random(), 0x80) & 0xFFFF);
				if (value > best && path(x, y, 1u, gaddr<int32_t>(nullptr)) > 0) best = value, bx = x, by = y;
			}
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, gaddr<int32_t>(nullptr))) return d;
		}
		if (flags() & 0x2000) {
			const int32_t d = nearest_building(true, civ3::victory_locations(), [&](int32_t x, int32_t y) {
				const int32_t holder = map::holder_at(x, y, u.owner(), true);
				return holder == -1 || (holder == u.owner() && defenders_at(x, y) <= 1);
			});
			if (d) return d;
		}
		if (int32_t d = nearest(true, [&](auto&& visit) {
			    const IdList cities = the_city_list();
			    for (int32_t i = 0; i <= cities.last(); ++i) {
				    const City to = find_city(cities, i);
				    if (!to || u32(int32_t{to.owner()}) != u32(u.owner()) || tile_at(to.x(), to.y()).get_landmass() != land) continue;
				    const int32_t defenders = defenders_at(to.x(), to.y());
				    if (defenders >= static_cast<int32_t>(to.defenders_wanted())) continue;
				    if (!visit(int32_t{to.x()}, int32_t{to.y()})) return;
			    }
		    }))
			return d;
		{
			int32_t fewest = 9999;
			Unit army = Unit::none();
			const IdList units = the_unit_list();
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit a = find_unit(units, i);
				if (!a || a.owner() != u.owner() || tile_at(a.x(), a.y()).get_landmass() != land) continue;
				if (!has_ability(a, biq::UnitType::army) || !can_load(a, u) ||
				    !static_cast<uint8_t>(a.takes_aboard(u)))
					continue;
				if (path(a.x(), a.y(), 1u, length) > 0 && civ3::deref(length) < fewest)
					fewest = civ3::deref(length), army = a;
			}
			if (army) {
				const Unit a = army;
				if (int32_t d = path(a.x(), a.y(), 0x101u, gaddr<int32_t>(nullptr))) return d;
			}
		}
		const auto colony_open = [&](int32_t x, int32_t y) {
			return defenders_at(x, y) == 0 && tile_at(x, y).connected_city()[u32(u.owner())] != -1;
		};
		if (int32_t d = nearest_building(false, civ3::colonies(), colony_open)) return d;
		if (int32_t d = nearest_building(false, civ3::airbases(), [&](int32_t x, int32_t y) { return defenders_at(x, y) < 2; })) return d;
		if (int32_t d = nearest_building(false, civ3::radar_towers(), [&](int32_t x, int32_t y) { return defenders_at(x, y) == 0; })) return d;
		{
			int32_t fewest = 9999, bx = -1, by = -1;
			map_tiles([&](int32_t x, int32_t y, int32_t column, int32_t row) {
				if (!static_cast<uint8_t>(tile_at(column, row).is_chokepoint())) return;
				if (!not_rival(static_cast<uint8_t>(tile_at(column, row).get_territory()))) return;
				if (map::count_units_at(x, y, 3u, 1, u.owner(), -1) != 0) return;
				if (path(x, y, 1u, length) > 0 && civ3::deref(length) < fewest)
					fewest = civ3::deref(length), bx = x, by = y;
			});
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, gaddr<int32_t>(nullptr))) return d;
		}
		if (ai_work(u, 1u)) return had_turn;
		if (!(owner.unknown_1600()[u32(land)] & 3) && owner.unknown_1604()[u32(land)] == 0) {
			const auto exploring = players::units_in_state_on(owner, 0x1a, int32_t{land});
			const int32_t wars = players::war_count(owner, true);
			if (exploring < 2 - (wars != 0 ? 1 : 0) && take_order_at(u, 0x1a)) return had_turn;
		}
		if (escort(0, 1, 0)) return had_turn;
		{
			int32_t fewest = 9999, bx = -1, by = -1;
			map_tiles([&](int32_t x, int32_t y, int32_t, int32_t) {
				if (ai_pillage_value(u, x, y) <= 0) return;
				if (path(x, y, 1u, length) > 0 && civ3::deref(length) < fewest)
					fewest = civ3::deref(length), bx = x, by = y;
			});
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, gaddr<int32_t>(nullptr))) return d;
		}
		if (int32_t d = nearest(true, [&](auto&& visit) {
			    list_cities([&](City to) {
				    if (at(to.x(), to.y())) return visit(int32_t{to.x()}, int32_t{to.y()});
				    if (map::count_units_at(int32_t{to.x()}, int32_t{to.y()}, 6u, -1, 0, -1) >= 8) return true;
				    return visit(int32_t{to.x()}, int32_t{to.y()});
			    });
		    }))
			return d;
		if (ai_work(u, 1u)) return had_turn;
		return 0;
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}
	wait();
}

// The attackers' move function (strategy bit 0). A captive goes home first
// (bring_captive); one that has attacked this turn without blitz waits.
// Otherwise it follows the path it has; stays as a city's or victory
// location's last garrison (defenders twice, artillery and attackers once,
// at most 2), or a connected colony's, an airfield's or a radar tower's
// last guards; joins a unit of the flags' strategies or a leader, or where
// its owner has no city on its landmass a settler, as its escort; boards a
// transport on its tile; teleports to its AI's telepad; from its city
// boards a transport, or flies to its owner's city with an airport whose
// landmass's city (count 0x1608) is nearest (twice as far on a landmass of
// fewer than 0x15 tiles), or boards a carrier; airdrops onto the best tile
// in its operational range; seeks a city, victory location, colony,
// airbase or radar tower within a turn; escorts a settler while its owner
// has no contact; attacks the best tile of the 289 around it as the armies
// do (attack_target), but above 0x100 and eight times its civilization's
// aggression, 0x100 more for a flags' place, and its landmass's city of its
// owner's only above 0x200 and the eight times; heals; waits for its
// escorters; heads for an army with room; gathers in its landmass's city,
// unless another attacker of its owner that may go (state none, fortified
// or 0xf) is farther from it in turns than it (then it pillages its tile or
// fortifies); pillages; goes into reserve (state 0x1e) where its landmass
// has flag 2 and none is; heads for a transport its owner's cities of its
// landmass reach within 4 turns; moves to the best tile around it; escorts
// a settler; does a worker's job; explores as the defenders do; attacks
// the best of its enemies' tiles of its landmass as the armies do, the
// barbarians' at half their worth (none where the landmass has flag 2,
// path flags 0x20 for them); heads for any transport its owner's cities
// reach. That failing, it wanders as the armies do, then with moves left
// does a worker's job, or waits, or fortifies. The offsets are the
// original's locals 0xc and 8 below the entry esp, the teleport's target
// 0x3c and 0x38 and its telepad 0x14, the paths' lengths 0x28 and 0x10.
void ai_offence(Unit u) {
	civ3::storage_t<int32_t> tx_storage{};
	civ3::storage_t<int32_t> ty_storage{};
	civ3::storage_t<gaddr<Unit>> telepad_storage{};
	constexpr int32_t had_turn = INT32_MAX;
	const Map map = the_map();
	const int32_t land = map::tile(map, index_of(map, u.x(), u.y())).get_landmass();
	civ3::storage_t<int32_t> far_length_storage{};
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr(), far_length = civ3::local_view<int32_t>(far_length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net();
	const Player owner = player_at(u.owner());
	const auto flags = [&] { return the_game().flags().get(); };
	const auto tile_at = [&](int32_t x, int32_t y) { return map::tile(map, index_of(map, x, y)); };
	const auto here = [&] { return tile_at(u.x(), u.y()); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), how, out);
	};
	const auto wait = [&] {
		if (!take_order_at(u, 0x1d)) fortify(u);
	};
	const auto at_unit = [&](int32_t kind) {
		return count_at(u, 3u, kind, -1, -1);
	};
	// Its tile's defenders and attackers, counted in that order.
	const auto guards = [&] {
		const int32_t defenders = at_unit(1);
		return plus(defenders, at_unit(0));
	};
	const auto escort = [&](int32_t s) { return seek_escortee(u, s, 0u, 0u, 0u); };
	const auto aggression = [&] {
		const biq::Civilization civ =
		    civ3::the_scenario().civilizations()[u32(civ3::player(u32(u.owner())).race())];
		return static_cast<int32_t>(civ.effective_aggression());
	};
	const auto board = [&](Unit transport) {
		civ3::units::set_escortee(u, -1);
		load(u, transport);
	};
	const auto pillage_here = [&] {
		if (!(type_of(u.type()).actions()[1] & 8) || !can_pillage(u, int32_t{u.x()}, int32_t{u.y()}) ||
		    ai_pillage_value(u, int32_t{u.x()}, int32_t{u.y()}) <= 0)
			return false;
		civ3::units::set_escortee(u, -1);
		civ3::units::attack_tile(u, u.x(), u.y(), false);
		return true;
	};
	// The transport its owner's cities of its landmass reach soonest (within
	// `most` turns): the direction toward it (path flags 0x121), or 0.
	const auto transport_from_cities = [&](int32_t most) -> int32_t {
		Unit carrier = Unit::none();
		int32_t fewest = 9999;
		const IdList cities = the_city_list();
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City city = find_city(cities, i);
			if (!city || u32(int32_t{city.owner()}) != u32(u.owner()) || tile_at(city.x(), city.y()).get_landmass() != land) continue;
			const Unit transport = find_transport(u, int32_t{city.x()}, int32_t{city.y()});
			if (!transport || path(transport.x(), transport.y(), 0x21u, length) <= 0) continue;
			const int32_t len = civ3::deref(length);
			const int32_t turns = len < 1 ? 0 : path_turns(u, len, "unit_ai_offence");
			if (len >= 1 && turns > most) continue;
			if (turns <= fewest) fewest = turns, carrier = transport;
		}
		if (!carrier) return 0;
		const Unit transport = carrier;
		return path(transport.x(), transport.y(), 0x121u, gaddr<int32_t>(nullptr));
	};

	if (bring_captive(u)) return;
	if ((u.status() & 4) && !has_ability(u, 2)) return wait();
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		if (tile::has_city(here()) ||
		    ((flags() & 0x2000) && static_cast<uint8_t>(here().has_victory_location()))) {
			const int32_t defenders = at_unit(1), artillery = at_unit(4), attackers = at_unit(0);
			if (plus(plus(artillery, times(defenders, 2)), attackers) <= 2) return fortify(u), had_turn;
		}
		if ((flags() & 0x1800) && escort(0x13)) return had_turn;
		if ((flags() & 0x24000) && escort(0x12)) return had_turn;
		if (escort(0xe)) return had_turn;
		if (owner.cities_on_landmass()[u32(land)] == 0 && escort(0xd)) return had_turn;
		if (tile::has_colony(here()) && guards() <= 1 &&
		    here().connected_city()[u32(u.owner())] != -1)
			return fortify(u), had_turn;
		if (static_cast<uint8_t>(here().has_airfield(0)) && guards() <= 2)
			return fortify(u), had_turn;
		if (static_cast<uint8_t>(here().has_radar(0)) && guards() <= 1)
			return fortify(u), had_turn;
		if (ai_board_here(u)) return had_turn;
		const gaddr<int32_t> tx = civ3::local_view<int32_t>(tx_storage).ptr(), ty = civ3::local_view<int32_t>(ty_storage).ptr();
		if (may_teleport(u) && find_teleport_target(u, tx, ty) &&
		    inside(civ3::deref(tx), civ3::deref(ty))) {
			const gaddr<gaddr<Unit>> telepad = civ3::local_view<gaddr<Unit>>(telepad_storage).ptr();
			civ3::deref(telepad) = nullptr;
			if (find_telepad(u, civ3::deref(tx), civ3::deref(ty), false, telepad)) {
				civ3::units::teleport_by(u, *civ3::deref(telepad), civ3::deref(tx), civ3::deref(ty));
				const int32_t used = u.moves_used();
				const auto left = civ3::clamp_int(minus(max_move_points(u), used), 0, 9999);
				if (left <= 0) return had_turn;
			}
		}
		if (tile::has_city(here())) {
			if (const Unit transport = find_transport(u, int32_t{u.x()}, int32_t{u.y()}))
				return board(transport), had_turn;
			if (u.damage() > 0) return fortify(u), had_turn;
			if ((type_of(u.type()).actions()[1] & 4) && can_airlift(u)) {
				int32_t nearest = 9999, bx = -1, by = -1;
				const IdList cities = the_city_list();
				for (int32_t i = 0; i <= cities.last(); ++i) {
					const City from = find_city(cities, i);
					if (!from || u32(int32_t{from.owner()}) != u32(u.owner())) continue;
					if (civ3::cities::count_improvements_with_flag(from, 0x40000) <= 0) continue;
					const int32_t its = tile_at(from.x(), from.y()).get_landmass();
					const City hub{cities.object(owner.unknown_1608()[u32(its)]).as<City>()};
					if (!hub) continue;
					const int32_t ydist = map::distance_y(map, int32_t{from.y()}, int32_t{hub.y()});
					const int32_t xdist = map::distance_x(map, int32_t{from.x()}, int32_t{hub.x()});
					int32_t d = plus(xdist, ydist) / 2;
					if (map.continents()[u32(its)].tile_count() < 0x15) d = times(d, 2);
					if (d < nearest) nearest = d, bx = from.x(), by = from.y();
				}
				if (inside(bx, by) && (u.x() != bx || u.y() != by)) {
					civ3::units::set_escortee(u, -1);
					airlift(u, bx, by);
					return had_turn;
				}
			}
			if (const Unit carrier = ai_find_carrier(u, u.x(), u.y()))
				return board(carrier), had_turn;
		}
		if ((type_of(u.type()).actions()[1] & 0x20) && can_airdrop(u)) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1;; ++n) {
				const int32_t side = plus(times(type_of(u.type()).operational_range(), 2), 1);
				if (n >= times(side, side)) break;
				map::neighbor_offset(n, dx, dy);
				const int32_t x = map::wrap_x(map, plus(u.x(), civ3::deref(dx))) & 0xFFFF;
				const int32_t y = map::wrap_y(map, plus(civ3::deref(dy), u.y())) & 0xFFFF;
				if (x >= map.width() || y >= map.height()) continue;
				const auto value = civ3::units::ai_airdrop_value(u, x, y);
				if (value > best) best = value, bx = x, by = y;
			}
			if (inside(bx, by)) {
				civ3::units::set_escortee(u, -1);
				airdrop(u, bx, by);
				return had_turn;
			}
		}
		if (int32_t d = ai_seek_city(u, 1u, 1)) return d;
		if (flags() & 0x2000)
			if (int32_t d = ai_seek_victory_location(u, 1u, 1)) return d;
		if (int32_t d = seek_colony(u, 1u, 1)) return d;
		if (int32_t d = ai_seek_airbase(u, 1)) return d;
		if (int32_t d = ai_seek_radar_tower(u, 1)) return d;
		if (civ3::players::contact_count(owner) == 0 && escort(0xd)) return had_turn;

		{
			int32_t best = 0, fewest = 9999, bx = -1, by = -1;
			for (int32_t n = 1; n <= 0x121; ++n) {
				map::neighbor_offset(n, dx, dy);
				const int32_t wx = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
				const int32_t wy = map::wrap_y(map, plus(civ3::deref(dy), u.y()));
				const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
				if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass() != land) continue;
				const int32_t holder = map::holder_at(x, y, u.owner(), true);
				if (holder == -1) continue;
				if (!u.is_enemy_of_player(holder, city_dword(tile_at(x, y))))
					continue;
				int32_t value = fighter::eval_tile_vulnerability(the_fighter(), u, x, y);
				if (static_cast<uint8_t>(tile_at(x, y).has_building())) value = plus(value, 0x40);
				const bool city = tile::has_city(tile_at(x, y));
				if (city) value = plus(value, 0x80);
				if (value < plus(times(aggression(), 8), 0x100)) continue;
				if (flag_place(u, x, y)) value = plus(value, 0x100);
				else if (!city) value = unguarded(u, x, y, value);
				if (value <= best || path(x, y, 0x81u, length) <= 0) continue;
				const int32_t len = civ3::deref(length);
				int32_t turns = 0;
				if (len > 0) {
					turns = path_turns(u, len, "unit_ai_offence");
					if (turns > 1 && !static_cast<uint8_t>(civ3::map::territory_near(civ3::the_map(), x, y, u.owner())))
						continue;
				}
				if (turns <= fewest) fewest = turns, best = value, bx = x, by = y;
			}
			if (inside(bx, by) &&
			    (!civ3::tile::is_landmass_city(tile_at(bx, by), u.owner()) ||
			     best >= plus(times(aggression(), 8), 0x200)))
				if (int32_t d = path(bx, by, 0x181u, gaddr<int32_t>(nullptr))) return d;
		}
		if (u.damage() > 0 && take_order_at(u, 0x1b)) return had_turn;
		if (ai_wait_for_escorts(u)) return had_turn;
		{
			int32_t fewest = 9999;
			Unit army = Unit::none();
			const IdList units = the_unit_list();
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit a = find_unit(units, i);
				if (!a || a.owner() != u.owner() || tile_at(a.x(), a.y()).get_landmass() != land) continue;
				if (!has_ability(a, biq::UnitType::army) || !can_load(a, u) ||
				    !static_cast<uint8_t>(a.takes_aboard(u)))
					continue;
				if (path(a.x(), a.y(), 1u, far_length) > 0 && civ3::deref(far_length) < fewest)
					fewest = civ3::deref(far_length), army = a;
			}
			if (army) {
				const Unit a = army;
				if (int32_t d = path(a.x(), a.y(), 0x101u, gaddr<int32_t>(nullptr))) return d;
			}
		}
		if (const City hub{the_city_list().object(owner.unknown_1608()[u32(land)]).as<City>()};
		    hub && path(hub.x(), hub.y(), 0x81u, length) > 0) {
			const int32_t len = civ3::deref(length);
			const int32_t mine = len < 1 ? 0 : path_turns(u, len, "unit_ai_offence");
			bool gather = true;
			if (map::count_units_at(int32_t{hub.x()}, int32_t{hub.y()}, 6u, u.owner(), 0, -1) > 0) {
				const IdList units = the_unit_list();
				bool sooner = false;
				for (int32_t i = 0; i <= units.last() && !sooner; ++i) {
					const Unit v = find_unit(units, i);
					if (!v || v == u || v.owner() != u.owner() || tile_at(v.x(), v.y()).get_landmass() != land) continue;
					if (!strategy(v.type(), 0) || (v.state() != 0 && v.state() != 1 && v.state() != 0xf)) continue;
					if (trade_net::set_unit_path(net, v.x(), v.y(), int32_t{hub.x()}, int32_t{hub.y()}, v, u.owner(), 0x80u, length) <= 0)
						continue;
					const int32_t vlen = civ3::deref(length);
					const int32_t theirs = vlen < 1 ? 0 : path_turns(v, vlen, "unit_ai_offence");
					if (theirs <= mine) sooner = true;
					else gather = false;
				}
				if (sooner) gather = true;
			}
			if (!gather) {
				if (pillage_here()) return had_turn;
				return fortify(u), had_turn;
			}
			if (int32_t d = path(hub.x(), hub.y(), 0x181u, gaddr<int32_t>(nullptr))) return d;
		}
		if (pillage_here()) return had_turn;
		if ((owner.unknown_1600()[u32(land)] & 2) &&
		    players::units_in_state_on(owner, 0x1e, int32_t{land}) == 0 &&
		    take_order_at(u, 0x1e))
			return had_turn;
		if (int32_t d = transport_from_cities(4)) return d;
		if ((type_of(u.type()).actions()[1] & 0x10004000u) &&
		    ai_seek_best_tile(u))
			return had_turn;
		if (escort(0xd)) return had_turn;
		if (ai_work(u, 0u)) return had_turn;
		if (!(owner.unknown_1600()[u32(land)] & 3) && owner.unknown_1604()[u32(land)] == 0) {
			const auto exploring = players::units_in_state_on(owner, 0x1a, int32_t{land});
			const int32_t wars = players::war_count(owner, true);
			if (exploring < 2 - (wars != 0 ? 1 : 0) && take_order_at(u, 0x1a)) return had_turn;
		}
		{
			int32_t best = 0, fewest = 9999, bx = -1, by = -1, target = -1;
			for (int32_t i = 0; i < (map.tile_count() & 0xFFFF); ++i) {
				const int32_t half = map.width() >> 1;
				const int32_t row = quotient(i & 0xFFFF, half, "unit_ai_offence");
				const int32_t column = plus(row & 1, times((i & 0xFFFF) % half, 2));
				if (tile_at(column, row).get_landmass() != land) continue;
				const int32_t x = column & 0xFFFF, y = row & 0xFFFF;
				const int32_t holder = map::holder_at(x, y, u.owner(), true);
				if (holder == -1 || (holder == 0 && (owner.unknown_1600()[u32(land)] & 2))) continue;
				if (!static_cast<uint8_t>(u.is_enemy_of_player(holder, true))) continue;
				int32_t value = fighter::eval_tile_vulnerability(the_fighter(), u, x, y) / 64;
				if (static_cast<uint8_t>(tile_at(column, row).has_building())) value = plus(value, 1);
				const bool city = tile::has_city(tile_at(column, row));
				if (city) value = plus(value, 2);
				if (flag_place(u, x, y)) {
					value = plus(value, 2);
				} else if (!city) {
					if (holder == 0) value /= 2;
					value = unguarded(u, x, y, value);
				}
				if (value <= 0 || value < best || path(x, y, holder ? 0x81u : 0xa1u, far_length) <= 0) continue;
				if (civ3::deref(far_length) < fewest)
					fewest = civ3::deref(far_length), best = value, bx = x, by = y, target = holder;
			}
			if (inside(bx, by))
				if (int32_t d = path(bx, by, target ? 0x181u : 0x1a1u, gaddr<int32_t>(nullptr))) return d;
		}
		return transport_from_cities(INT32_MAX);
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
		const int32_t wy = map::wrap_y(map, plus(u.y(), civ3::deref(dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass() != land) continue;
		const auto hut = [&] { return static_cast<uint8_t>(tile_at(x, y).has_goody_hut(0)) != 0; };
		if ((static_cast<uint8_t>(tile_at(x, y).get_territory()) != u32(u.owner()) && !hut()) ||
		    (x == u.previous_x() && y == u.previous_y()))
			continue;
		int32_t score = random::draw(the_game().random(), 0x100) & 0xFFFF;
		if (hut()) score = plus(score, 0x100);
		if (score > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by)) {
		if (!the_game().ai_patrol() || !((u32(u.id()) ^ ~u32(the_game().turn())) & 1)) return fortify(u);
		direction = path(bx, by, 0x81u, gaddr<int32_t>(nullptr));
		if (direction > 0) {
			civ3::units::set_escortee(u, -1);
			u.step(direction, true);
			return;
		}
	}
	const int32_t left = minus(max_move_points(u), u.moves_used());
	if (left >= 0 && (left > 9999 || left > 0) && ai_work(u, 0u)) return;
	wait();
}

bool take_order(Unit u, int32_t state) { return take_order_at(u, state); }

namespace {

// The turns a path of `length` takes it, by its moves left this turn
// (moves_left, which the original inlines); none for no path.
int32_t path_turns_inline(Unit u, int32_t length, const char* fn) {
	if (length <= 0) return 0;
	const int32_t spent = minus(max_move_points(u), moves_left(u));
	return plus(quotient(plus(minus(spent, 1), length), max_move_points(u), fn), 1);
}

// The search of an airbase or a radar tower of the unit's owner on its
// landmass that none of the defenders (filter 3's kind 1) holds, nor,
// for a unit that is no defender (strategy bit 1), the attackers (kind 0):
// the nearest by the path's length that it reaches within `turns`, toward
// which it takes the path's first step (the direction), or 0. The path's
// length is a local 0x18 below the entry esp.
int32_t seek_building(Unit u, IdList buildings, int32_t turns, const char* fn) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	int32_t shortest = 9999;
	civ3::MapBuilding best{0};
	const civ3::TradeNet net = civ3::the_trade_net();
	for (int32_t i = 0; i <= buildings.last(); ++i) {
		const civ3::MapBuilding b{buildings.object(i).as<civ3::MapBuilding>()};
		if (!b) continue;
		const int32_t bx = b.x(), by = b.y();
		if (map::tile_at(bx, by).get_landmass() != land) continue;
		if (int32_t{b.owner()} != u.owner()) continue;
		int32_t held = map::count_units_at(bx, by, 3u, 1, -1, -1);
		if (!strategy(u.type(), 1)) held = plus(held, map::count_units_at(bx, by, 3u, 0, -1, -1));
		if (held != 0) continue;
		if (trade_net::set_unit_path(net, u.x(), u.y(), bx, by, u, u.owner(), 0x81u, length) <= 0) continue;
		const int32_t len = civ3::deref(length);
		if (path_turns_inline(u, len, fn) <= turns && len < shortest) shortest = len, best = b;
	}
	if (!best) return 0;
	return trade_net::set_unit_path(net, u.x(), u.y(), int32_t{best.x()}, int32_t{best.y()}, u, u.owner(), 0x181u, gaddr<int32_t>(nullptr));
}

// The units on its tile (a walk that keeps its next at `next`) that pass
// `pick`, the one that carries the most, the first of them; or none.
template <class Pick> Unit most_carrying(const Stack& walk, int32_t slot, Pick&& pick) {
	const IdList units = the_unit_list();
	int32_t most = 0;
	Unit best{0};
	for (; slot != -1; slot = walk.after()) {
		const Unit v = find_unit(units, slot);
		if (!v || !pick(v)) continue;
		const int32_t n = plus(carried_count(v), 1);
		if (n > most) most = n, best = v;
	}
	return best;
}

// It lets go of its escortee and fortifies (state 1).
bool fortify_at(Unit u) {
	civ3::units::set_escortee(u, -1);
	set_state(u, Unit::fortified);
	return true;
}

// A coordinate plus an offset, wrapped once around a map that wraps, as the
// original inlines map::wrap_x and wrap_y.
int32_t wrapped(bool wrap, int32_t size, int32_t v) {
	if (!wrap) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? minus(v, size) : v;
}

bool inside(const Map& map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

} // namespace

int32_t ai_seek_airbase(Unit u, int32_t turns) {
	return seek_building(u, civ3::airbases(), turns, "unit_ai_seek_airbase");
}
int32_t ai_seek_radar_tower(Unit u, int32_t turns) {
	return seek_building(u, civ3::radar_towers(), turns, "unit_ai_seek_radar_tower");
}

// The walk of the tile's units keeps its next in y's argument slot.
Unit ai_find_carrier(Unit u, int32_t x, int32_t y) {
	int32_t y_slot_storage = y;
	const Map map = the_map();
	if (!map::in_bounds(map, x, y)) return Unit::none();
	const Stack walk{civ3::local_view<int32_t>(y_slot_storage).ptr()};
	const int32_t slot = walk.first(map::tile(map, index_of(map, x, y)));
	if (slot == -1) return Unit::none();
	return most_carrying(walk, slot, [&](const Unit& v) {
		return v.owner() == u.owner() && strategy(v.type(), 9) && v.damage() == 0 && can_load(v, u);
	});
}

// The walk of its tile's units keeps its next in a local 8 below the entry
// esp. It lets go of its escortee first.
bool ai_board_here(Unit u) {
	civ3::storage_t<int32_t> walk_storage{};
	const Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	const Map map = the_map();
	const int32_t slot = inside(map, u.x(), u.y()) ? walk.first(map::tile(map, index_of(map, u.x(), u.y()))) : -1;
	if (slot == -1) return false;
	const Unit army = most_carrying(walk, slot, [&](const Unit& v) {
		return has_ability(v, biq::UnitType::army) && can_load(v, u) &&
		       static_cast<uint8_t>(v.takes_aboard(u));
	});
	if (!army) return false;
	civ3::units::set_escortee(u, -1);
	load(u, army);
	return true;
}

// The walk of its escorters keeps its index in a local 4 below the entry
// esp. One with no moves left (clamped to 0 to 9999) or elsewhere keeps it
// waiting, fortified; so does none for one of ability 0x1e. The original
// asks a ready one's moves and place again before it counts it.
bool ai_wait_for_ready_escorts(Unit u) {
	civ3::storage_t<int32_t> walk_storage{};
	const gaddr<int32_t> walk = civ3::local_view<int32_t>(walk_storage).ptr();
	const IdList units = the_unit_list();
	bool any = false;
	for (int32_t id = next_escorter(u, walk, true); id != -1; id = next_escorter(u, walk, false)) {
		const Unit e = find_unit(units, id);
		if (!e) continue;
		if (moves_left(e) == 0 || u.x() != e.x() || u.y() != e.y()) return fortify_at(u);
		if (moves_left(e) > 0 && u.x() == e.x() && u.y() == e.y()) any = true;
	}
	if (any || !has_ability(u, 0x1e)) return false;
	return fortify_at(u);
}

// Its escorters on its tile: those wounded that can heal there, which it
// waits for where they are at least as many as the unhurt, by pillaging the
// tile where its type may and it pays, else fortified. The walk keeps its
// index in a local 4 below the entry esp.
bool ai_wait_for_escorts(Unit u) {
	civ3::storage_t<int32_t> walk_storage{};
	const gaddr<int32_t> walk = civ3::local_view<int32_t>(walk_storage).ptr();
	const IdList units = the_unit_list();
	int32_t unhurt = 0, healing = 0;
	for (int32_t id = next_escorter(u, walk, true); id != -1; id = next_escorter(u, walk, false)) {
		const Unit e = find_unit(units, id);
		if (!e || e.x() != u.x() || e.y() != u.y()) continue;
		if (e.damage() <= 0) ++unhurt;
		else if (can_heal_at(e, e.x(), e.y())) ++healing;
	}
	if (healing == 0 || healing < unhurt) return false;
	if ((type_of(u.type()).actions()[biq::UnitType::special_actions] & pillage_action) && can_pillage(u, u.x(), u.y()) &&
	    ai_pillage_value(u, u.x(), u.y()) > 0) {
		civ3::units::set_escortee(u, -1);
		civ3::units::attack_tile(u, u.x(), u.y(), false);
		return true;
	}
	return fortify_at(u);
}

// The tile within 4 that its AI values most (slot 0x30), above its own
// tile's and 0, which a path reaches: its go-to there (state 0x10). The
// offsets and the path's length are locals 0xc, 8 and 4 below the entry esp.
bool ai_seek_best_tile(Unit u) {
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const auto value = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>(u.ai_tile_value(x, y));
	};
	int32_t best = value(u.x(), u.y()), bx = u.x(), by = u.y();
	const Map map = the_map();
	for (int32_t n = 1; n < 0x51; ++n) {
		map::neighbor_offset(n, dx, dy);
		const uint32_t wraps = map.wrap_flags();
		const int32_t x = wrapped(wraps & Map::wraps_x, map.width(), plus(civ3::deref(dx), u.x()));
		const int32_t y = wrapped(wraps & Map::wraps_y, map.height(), plus(u.y(), civ3::deref(dy)));
		if (!inside(map, x, y)) continue;
		if (trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), x, y, u, u.owner(), 1u, length) <= 0)
			continue;
		const int32_t v = value(x, y);
		if (v > best) bx = x, by = y, best = v;
	}
	if (best <= 0 || (bx == u.x() && by == u.y())) return false;
	civ3::units::set_escortee(u, -1);
	set_state(u, going_to);
	u.goto_x() = bx;
	u.goto_y() = by;
	return true;
}

// A great leader (ability 0x13) may form an army in a city: a military one,
// or one of no kind, where its owner has enough cities for one more army.
bool ai_can_form_army(Unit u) {
	const bool kindless = has_ability(u, biq::UnitType::great_leader) && !(u.leader_kind() & (Unit::military_leader | Unit::scientific_leader));
	if (!kindless && !(has_ability(u, biq::UnitType::great_leader) && (u.leader_kind() & Unit::military_leader))) return false;
	const Map map = the_map();
	if (!tile::has_city(map::tile(map, index_of(map, u.x(), u.y())))) return false;
	const Player owner = player_at(u.owner());
	return times(plus(int32_t{owner.army_count()}, 1), civ3::the_scenario().rules().cities_per_army()) <= owner.city_count();
}

// A scientific leader (of ability 0x13, its own type's or its army's) in a
// city, where its owner is in no scientific age.
bool ai_can_start_science_age(Unit u) {
	if (!map::city_at(u.x(), u.y())) return false;
	const int32_t army = army_type(u);
	const auto leads = [&](int32_t t) { return biq::unit_type::has_ability(type_of(t), int32_t{biq::UnitType::great_leader}); };
	const bool leader = army != -1 ? leads(u.type()) || leads(army) : leads(u.type());
	if (!leader || !(u.leader_kind() & Unit::scientific_leader)) return false;
	return !players::in_science_age(player_at(u.owner()));
}

// The units it carries, on its tile, given no orders. The walk keeps its
// next in a local 4 below the entry esp.
void wake_passengers(Unit u) {
	civ3::storage_t<int32_t> walk_storage{};
	const Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	const Map map = the_map();
	if (!map::in_bounds(map, u.x(), u.y())) return;
	const IdList units = the_unit_list();
	for (int32_t slot = walk.first(map::tile(map, index_of(map, u.x(), u.y()))); slot != -1; slot = walk.after()) {
		const Unit v = find_unit(units, slot);
		if (v && v.container() == u.id()) set_state(v, 0);
	}
}

} // namespace civ3::units

