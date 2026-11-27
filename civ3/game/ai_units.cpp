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

CIV3_HAND_WRITTEN(unit_skip_turn);
CIV3_HAND_WRITTEN(unit_set_escortee);
CIV3_HAND_WRITTEN(unit_carried_count);
CIV3_HAND_WRITTEN(unit_fortification_bonus);
CIV3_HAND_WRITTEN(unit_sacrifice);
CIV3_HAND_WRITTEN(unit_attack_tile);
CIV3_HAND_WRITTEN(map_sea_direction);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(city_bombard_defence);
CIV3_HAND_WRITTEN(city_naval_bombard_defence);
CIV3_HAND_WRITTEN(city_has_improvements);
CIV3_HAND_WRITTEN(player_unit_cost);
CIV3_HAND_WRITTEN(unit_ai_barbarian);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(trade_net_tile_connected);
CIV3_HAND_WRITTEN(map_near_fresh_water);
CIV3_HAND_WRITTEN(unit_teleport_by);
CIV3_HAND_WRITTEN(unit_ai_airdrop_value);
CIV3_HAND_WRITTEN(player_contact_count);
CIV3_HAND_WRITTEN(city_count_improvements_with_flag);
CIV3_HAND_WRITTEN(unit_release_escorters);
CIV3_HAND_WRITTEN(unit_rescue_captive);
CIV3_HAND_WRITTEN(unit_capacity);
CIV3_HAND_WRITTEN(map_military_owner_at);
CIV3_HAND_WRITTEN(map_territory_near);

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
using rc::Cpu;
namespace biq = civ3::biq;
CIV3_GLOBAL_INIT(escort_turns, escort_turns, int32_t, 4);

// The state of a go-to and the special action of pillage.
constexpr int32_t going_to = 0x10;
constexpr uint32_t pillage_action = 1u << 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
Player player_at(int32_t q, const Cpu& c) { return civ3::player(c, u32(q)); }
bool human(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).human_players() & bit(civ3::player(c, u32(q)).id())) != 0;
}
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct<civ3::map::tile>(c, map, index_of(map, x, y));
}
biq::UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
bool strategy(const Cpu& c, int32_t type, int32_t s) { return (type_of(c, type).ai_strategies() & bit(s)) != 0; }
// Whether the unit has hit points left: its maximum less its damage above 0.
bool alive(Cpu& c, Unit u) {
	const int32_t left = minus(civ3::direct<civ3::units::max_hit_points>(c, u), u.damage());
	return left >= 0 && (left > 9999 || left != 0);
}
// Its capacity, one more with ability 0x12 where its owner has a wonder of
// small flag 4: unit_capacity, which the original inlines here.
int32_t inlined_capacity(Cpu& c, Unit u) {
	if (civ3::direct<civ3::units::has_ability>(c, u, 0x12) &&
	    civ3::direct<civ3::players::count_wonders_with_small_flag>(c, player_at(u.owner(), c), 4, City{c, 0}) > 0)
		return plus(type_of(c, u.type()).capacity(), 1);
	return type_of(c, u.type()).capacity();
}
int32_t at(Cpu& c, int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	return civ3::direct<civ3::map::count_units_at>(c, x, y, filter, a, b, d);
}

// The move functions of the AI strategies by bit, from bit 0 up (the bits
// of 12, 13 and 18 the dispatcher handles otherwise).
template <auto Move>
void move(Cpu& c, Unit u) { civ3::direct<Move>(c, u); }

using Move = void (*)(Cpu&, Unit);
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
bool ai_can_sacrifice(Cpu& c, Unit u, uint32_t in_city) {
	if (u.owner() == 0 || direct<has_ability>(c, u, 0xd)) return false;
	if (!alive(c, u)) return false;
	if (!direct<players::knows_tech_with_flags>(c, player_at(u.owner(), c), 0x100000u))
		return false;
	if (civ3::player(c, u32(u.owner())).race() == u.race()) return false;
	return !static_cast<uint8_t>(in_city) || direct<map::city_at>(c, u.x(), u.y()) != 0;
}

// Whether (x, y) no longer needs the escort: for an attacker (strategy 0),
// a city or, in a game of victory locations (flag 0x2000), a victory
// location (the tile's has_victory_location) with at most one defender's worth of
// units (defenders twice, artillery and attackers once); for a defender
// (strategy 1), a victory location with at most one defender, or else a
// city with none.
bool escort_released(Cpu& c, Unit u, int32_t x, int32_t y) {
	const bool places = (the_game(c).flags() & 0x2000) != 0;
	const auto place = [&] { return static_cast<uint8_t>(tile_there(c, x, y).has_victory_location(c)) != 0; };
	if (strategy(c, u.type(), 0)) {
		if (!direct<tile::has_city>(c, tile_there(c, x, y)) && (!places || !place())) return false;
		const int32_t defenders = at(c, x, y, 3, 1, -1, -1);
		const int32_t artillery = at(c, x, y, 3, 4, -1, -1);
		return plus(plus(artillery, times(defenders, 2)), at(c, x, y, 3, 0, -1, -1)) <= 1;
	}
	if (!strategy(c, u.type(), 1)) return false;
	if (places && place()) return at(c, x, y, 3, 1, -1, -1) <= 1;
	if (!direct<tile::has_city>(c, tile_there(c, x, y))) return false;
	return at(c, x, y, 3, 1, -1, -1) == 0;
}

// An escort's turn: none for a unit without one. Where the unit it escorts
// stands where it need not, the escort follows it (a land unit by its
// search for a city of its landmass first, in a game of flag 0x2000 by its
// search for a victory location), boards its transport, or pillages its tile where
// the escorted unit has no moves left; else it fortifies, letting go of the
// unit where it is released. Whether it had its turn: not where its way
// leads nowhere.
bool ai_escort(Cpu& c, Unit u) {
	const IdList units = the_unit_list(c);
	const Unit led{c, units.object(direct<escortee>(c, u)).as<Unit>()};
	if (!led) return false;
	if (!direct<escort_released>(c, u, u.x(), u.y())) {
		const bool land = type_of(c, u.type()).unit_class() == 0;
		int32_t direction = 0;
		bool chosen = false;
		if (land) {
			direction = direct<ai_seek_city>(c, u, 0u, 1);
			chosen = direction != 0;
		}
		if (!chosen && (the_game(c).flags() & 0x2000)) {
			direction = direct<ai_seek_victory_location>(c, u, 0u, 1);
			chosen = direction != 0;
		}
		if (!chosen && (u.x() != led.x() || u.y() != led.y())) {
			direction = direct<trade_net::set_unit_path>(c, civ3::the_trade_net(c), u.x(), u.y(), led.x(), led.y(),
			                                               u, u.owner(), 1u, gaddr<int32_t>(nullptr));
			chosen = true;
		}
		if (chosen) {
			if (direction <= 0) return false;
			civ3::direct<civ3::units::set_escortee>(c, u, led.id());
			u.step(c, direction, false);
			return true;
		}
		if (land) {
			const Unit transport{c, units.object(led.container()).as<Unit>()};
			if (transport && !direct<has_ability>(c, transport, 0x12) &&
			    direct<can_load>(c, transport, u)) {
				civ3::direct<civ3::units::set_escortee>(c, u, led.id());
				direct<load>(c, u, transport);
				return true;
			}
			const int32_t used = led.moves_used();
			const int32_t left = minus(direct<max_move_points>(c, led), used);
			if ((left < 0 || (left < 10000 && left == 0)) && (type_of(c, u.type()).actions()[1] & 8) &&
			    direct<can_pillage>(c, u, int32_t{u.x()}, int32_t{u.y()}) &&
			    direct<ai_pillage_value>(c, u, int32_t{u.x()}, int32_t{u.y()}) > 0) {
				civ3::direct<civ3::units::set_escortee>(c, u, led.id());
				civ3::direct<civ3::units::attack_tile>(c, u, u.x(), u.y(), false);
				return true;
			}
		}
		civ3::direct<civ3::units::set_escortee>(c, u, led.id());
	} else {
		civ3::direct<civ3::units::set_escortee>(c, u, -1);
	}
	direct<set_state>(c, u, 1);
	return true;
}

// The AI's dispatcher, which the unit's turn calls: an escort's turn
// first; then for an AI's unit it may sacrifice (asked twice), its turn
// skipped where the second answer is no, and it gives itself up in a city
// or waits (state 0x1d); else the barbarians' move function for player 0's
// units, or that of the first bit of its type's strategies (a flag unit's,
// bit 18, lets go of its escortee and fortifies), or none. Whether it has
// no hit points left.
bool ai_dispatch(Cpu& c, Unit u) {
	if (!direct<ai_escort>(c, u)) {
		if (!human(c, u.owner()) && direct<ai_can_sacrifice>(c, u, 0u)) {
			if (!direct<ai_can_sacrifice>(c, u, 0u)) civ3::direct<civ3::units::skip_turn>(c, u);
			if (direct<map::city_at>(c, u.x(), u.y())) civ3::direct<civ3::units::sacrifice>(c,
				u);
			else direct<take_order>(c, u, 0x1d);
		} else if (u.owner() == 0) {
			civ3::direct<civ3::units::ai_barbarian>(c, u);
		} else {
			const uint32_t s = type_of(c, u.type()).ai_strategies();
			int32_t k = 0;
			while (k < 20 && !(s & bit(k))) ++k;
			if (k == 20) civ3::direct<civ3::units::skip_turn>(c, u);
			else if (k == 12) direct<ai_move_terraformer>(c, u);
			else if (k == 13) direct<ai_move_settler>(c, u);
			else if (k == 18) {
				civ3::direct<civ3::units::set_escortee>(c, u, -1);
				direct<set_state>(c, u, 1);
			} else {
				move_functions[k](c, u);
			}
		}
	}
	return !alive(c, u);
}

// The unit's slot 0x14: the escorters it wants, 1 to 3, by its cost, its
// passengers and its capacity.
int32_t escorts_needed(Cpu& c, Unit u) {
	const int32_t room = inlined_capacity(c, u);
	const int32_t cost = direct<shield_cost>(c, u, false);
	const int32_t carried = civ3::direct<civ3::units::carried_count>(c, u);
	const int32_t n = plus(plus(cost, times(carried, 25)), times(room, 8)) / 40;
	if (n < 1) return 1;
	return n > 3 ? 3 : n;
}

// Its slot 0x18: its cost, half its capacity and twice its passengers over
// three times its defence (at least 1).
int32_t escort_worth(Cpu& c, Unit u) {
	const biq::UnitType r = type_of(c, u.type());
	const int32_t cost = r.shield_cost();
	int32_t defence = times(r.defence(), 3);
	if (defence < 2) defence = 1;
	const int32_t room = inlined_capacity(c, u);
	const int32_t carried = civ3::direct<civ3::units::carried_count>(c, u);
	return plus(plus(cost, room / 2), times(carried, 2)) / defence;
}

// Its slot 0x1c: twice its defence and its air defence, each at least 1.
int32_t escort_strength(Cpu& c, Unit u) {
	const biq::UnitType r = type_of(c, u.type());
	int32_t defence = times(r.defence(), 2);
	if (defence < 2) defence = 1;
	int32_t air = r.air_defence();
	if (air < 2) air = 1;
	return plus(defence, air);
}

// Its slot 0x20: whether as many of its escorters as it needs (slot 0x14)
// are on its tile. The walk of the escorters keeps its index in the
// original's local, 4 below the entry esp.
bool has_enough_escorts(Cpu& c, Unit u) {
	civ3::storage_t<uint32_t> walk_storage{};
	constexpr uint32_t depth = 0x10;
	const civ3::Local<uint32_t> walk = civ3::local_view<uint32_t>(walk_storage);
	// The original keeps `this` in the slot before the walk sets it.
	const int32_t needed = static_cast<int32_t>(u.escorts_needed_at(c, depth));
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t id = direct_at<next_escorter>(c, depth, u, walk.ptr().as<int32_t>(), true); id != -1;
	     id = direct_at<next_escorter>(c, depth, u, walk.ptr().as<int32_t>(), false)) {
		const Unit e = find_unit(units, id);
		if (e && u.x() == e.x() && u.y() == e.y() && ++n >= needed) return true;
	}
	return false;
}

// Its slot 0x24: into `any`, whether an escorter is on its tile, and into
// `moving`, whether one there has moves left and is unhurt or cannot heal
// where it stands. The walk of the escorters keeps its index in
// the first argument's slot.
void escorts_with_it(Cpu& c, Unit u, gaddr<uint8_t> any, gaddr<uint8_t> moving) {
	civ3::storage_t<uint32_t> walk_storage{};
	constexpr uint32_t depth = 0x10;
	const civ3::Local<uint32_t> walk = civ3::local_view<uint32_t>(walk_storage);
	civ3::deref(c, moving) = 0;
	civ3::deref(c, any) = 0;
	const IdList units = the_unit_list(c);
	for (int32_t id = direct_at<next_escorter>(c, 8, u, walk.ptr().as<int32_t>(), true); id != -1;
	     id = direct_at<next_escorter>(c, depth, u, walk.ptr().as<int32_t>(), false)) {
		const Unit e = find_unit(units, id);
		if (!e || u.x() != e.x() || u.y() != e.y()) continue;
		civ3::deref(c, any) = 1;
		const int32_t used = e.moves_used();
		const int32_t left = minus(direct_at<max_move_points>(c, depth, e), used);
		if (left < 0 || (left <= 9999 && left <= 0)) continue;
		if (e.damage() == 0 || !direct_at<can_heal_at>(c, depth, e, e.x(), e.y()))
			civ3::deref(c, moving) = 1;
	}
}

// Its slot 0x28: an AI's unit of ability 0x12 that can pillage (command
// 0x10000008) pillages (x, y) where it is the land of a player at war with
// its owner.
void ai_pillage_at(Cpu& c, Unit u, int32_t x, int32_t y) {
	if (!direct<has_ability>(c, u, 0x12) || human(c, u.owner())) return;
	if (!direct<can_perform_command>(c, u, 0x10000008u)) return;
	const Tile t = tile_there(c, x, y);
	const uint32_t territory = static_cast<uint8_t>(t.get_territory(c));
	if (territory == u32(u.owner()) || static_cast<uint8_t>(t.is_water(c))) return;
	if (!civ3::player(c, u32(u.owner())).at_war()[u32(territory)]) return;
	if (direct<can_pillage>(c, u, x, y))
		civ3::direct<civ3::units::attack_tile>(c, u, x, y, false);
}

// Its slot 0x38: whether the transport takes the unit: not one slower than
// it while it carries any; an attacker, or a defender where it carries no
// other unit of filter 0xb.
bool takes_aboard(Cpu& c, Unit transport, Unit u) {
	if (civ3::direct<civ3::units::carried_count>(c, transport) > 0) {
		const int32_t speed = direct<max_move_points>(c, u);
		if (speed < direct<max_move_points>(c, transport)) return false;
	}
	if (strategy(c, u.type(), 0)) return true;
	if (!strategy(c, u.type(), 1)) return false;
	return direct<count_at>(c, transport, 0xbu, 1, transport.id(), -1) == 0;
}

// The transport on (x, y) the unit should board: on a coast's tile, the
// last of its owner's unhurt transports (strategy bit 10) that can load it.
// In a game of flags 0x24000 a captive takes any; an attacker one carrying
// units of filter 0xb or with its owner at war; a defender one carrying
// such units, or at war fewer defenders than attackers; a settler one less
// than half full of settlers (counting those of filter 2 on its tile where
// the settler is elsewhere); any other unit any. The walk of the tile's
// units keeps its next in the original's local, 0xc below the entry esp.
Unit find_transport(Cpu& c, Unit u, int32_t x, int32_t y) {
	// The first calls are higher, as the original makes them: it saves edi only once
	// the tile has a unit.
	constexpr uint32_t depth = 0x1c, start = 0x18;
	Unit found{c, 0};
	if (!civ3::direct_at<civ3::map::sea_direction>(c, start, civ3::the_map(c), x, y,
		-1, nullptr, nullptr))
		return found;
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, start, map, x, y)) return found;
	const IdList units = the_unit_list(c);
	civ3::storage_t<int32_t> walk_storage{};
	const Stack walk{c, civ3::local_view<int32_t>(walk_storage).ptr()};
	const auto count = [&](Unit t, uint32_t filter, int32_t a, int32_t b) {
		return direct_at<count_at>(c, depth, t, filter, a, b, -1);
	};
	const auto at_war = [&] { return direct_at<players::war_count>(c, depth, player_at(u.owner(), c), true) > 0; };
	const auto half_room = [&](Unit t) {
		int32_t room = type_of(c, t.type()).capacity();
		if (direct_at<has_ability>(c, depth, t, 0x12) &&
		    direct_at<players::count_wonders_with_small_flag>(c, depth, player_at(t.owner(), c), 4, City{c, 0}) > 0)
			room = plus(room, 1);
		return room / 2;
	};
	for (int32_t id = walk.first(direct_at<map::tile>(c, start, map, index_of(map, x, y)), start); id != -1; id = walk.after()) {
		const Unit t = find_unit(units, id);
		if (!t || t.owner() != u.owner() || !strategy(c, t.type(), 10) || t.damage() != 0) continue;
		if (!direct_at<can_load>(c, depth, t, u)) continue;
		if ((the_game(c).flags() & 0x24000) && u.captive_race() != -1) {
			found = t;
			continue;
		}
		if (strategy(c, u.type(), 0)) {
			if (count(t, 0xb, 0xd, t.id()) > 0 || at_war()) found = t;
		} else if (strategy(c, u.type(), 1)) {
			if (count(t, 0xb, 0xd, t.id()) > 0) found = t;
			else if (at_war()) {
				const int32_t defenders = count(t, 0xb, 1, t.id());
				if (defenders < count(t, 0xb, 0, t.id())) found = t;
			}
		} else if (strategy(c, u.type(), 13)) {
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
int32_t ai_pillage_value(Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	const Tile t = tile_there(c, x, y);
	const int32_t kind = static_cast<int32_t>(tile_there(c, x, y).terrain_type(c));
	const biq::Terrain r = civ3::the_scenario(c).terrains()[u32(kind)];
	if (r.impassable()) return 0;
	if (direct<has_ability>(c, u, 0) && r.impassable_by_wheeled()) return 0;
	const int32_t territory = static_cast<uint8_t>(t.get_territory(c));
	civ3::local_view<int32_t>(x_slot_storage) = territory;
	if (territory == 0) return 0;
	if (!static_cast<uint8_t>(u.is_enemy_of_player(c, territory, false))) return 0;
	if (!direct<can_pillage>(c, u, x, y)) return 0;
	int32_t v = t.has_railroad(c, 0) ? 0x40 : 0;
	if (t.has_road(c, 0)) v = plus(v, 0x20);
	if (t.has_irrigation(c, 0)) v = plus(v, 0x20);
	if (t.has_mine(c, 0)) v = plus(v, 0x100);
	if (t.has_radar(c, 0) || t.has_airfield(c, 0)) v = plus(v, 0x80);
	if (direct<tile::has_colony>(c, t)) v = plus(v, 0x100);
	if (t.get_features(c) & (1u << 17)) v = times(v, 2);
	if (!t.has_road(c, 0)) return v;
	if (t.connected_city()[u32(territory)] != -1) v = times(v, 2);
	const int32_t resource = civ3::direct<civ3::tile::resource_visible_to>(c,
		t, territory);
	if (resource == -1) return v;
	if (resource != civ3::direct<civ3::tile::resource_visible_to>(c, t,
		u.owner())) return v;
	const biq::Resource good = civ3::the_scenario(c).resources()[u32(resource)];
	if (civ3::direct<civ3::biq::resource::is_strategic>(c, good)) return v << 4;
	if (civ3::direct<civ3::biq::resource::is_luxury>(c, good)) return times(v, 8);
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
int32_t ai_bombard_value(Cpu& c, Unit u, int32_t x, int32_t y, uint32_t unread) {
	civ3::storage_t<gaddr<City>> y_slot_storage{};
	int32_t x_slot_storage = x;
	(void)unread;

	const civ3::Local<int32_t> x_slot = civ3::local_view<int32_t>(x_slot_storage);
	const civ3::Ptr<City> y_slot = civ3::local_view<gaddr<City>>(y_slot_storage);
	int32_t value = 0;
	const int32_t land = tile_there(c, x, y).get_landmass(c);
	const float bombard = static_cast<float>(type_of(c, u.type()).bombard_strength());
	const int32_t holder = direct<map::occupier_at>(c, x, y, u.owner(), true);
	// The confirmation's popup is built on the stack, at the original's
	// depth: its destructor puts a field of it that may be unset, what the
	// stack held there, into object_arena.
	if (holder != -1 && holder != u.owner() && !direct_at<confirm_war>(c, 0x40, u, holder, false)) return 0;
	if (!human(c, u.owner()) &&
	    !civ3::player(c, u32(u.owner())).at_war()[u32(holder)])
		return 0;
	const City city = direct<map::city_at>(c, x, y);
	y_slot.set(city);
	if (city && u.owner() != city.owner()) value = 10;
	const auto pillage = [&] { return direct<ai_pillage_value>(c, u, x, y); };
	if (holder == -1 || holder == u.owner()) return pillage();
	{
		const uint32_t c_ = static_cast<uint8_t>(direct<has_ability>(c, u, 0x1c));
		const uint32_t b_ = static_cast<uint8_t>(direct<has_ability>(c, u, 0x1b));
		if (!direct<path_finder::tile_defended>(c, x, y, b_ != 0, c_ != 0) &&
		    !direct<tile::has_city>(c, tile_there(c, x, y)))
			return pillage();
	}
	if (!static_cast<uint8_t>(tile_there(c, x, y).is_water(c)) &&
	    !(player_at(u.owner(), c).unknown_1600()[u32(land)] & 3) && !city)
		return value;
	int32_t result = 0;
	x_slot.set(0);
	if (static_cast<uint8_t>(u.is_enemy_of_player(c, holder, false))) {
		const int32_t unit_class = type_of(c, u.type()).unit_class();
		int32_t walls = 0;
		if (city) {
			bool stops = false;
			if (unit_class == 0 && city.population().size() <= civ3::the_scenario(c).rules().city_level_max_size()[1] &&
			    city.population().size() <= civ3::the_scenario(c).rules().city_level_max_size()[0])
				stops = civ3::direct<civ3::cities::bombard_defence>(c,
					city) > 0;
			if (!stops && type_of(c, u.type()).unit_class() == 1)
				stops = civ3::direct<civ3::cities::naval_bombard_defence>(c,
					city) > 0;
			if (stops) walls = 1000000;
		}
		float share = 1.0f;
		const bool sea_lethal = direct<has_ability>(c, u, 0x1c);
		const bool land_lethal = direct<has_ability>(c, u, 0x1b);
		const Unit defender = direct<fighter::bombard_defender>(c, the_fighter(c), u, x, y, u.owner(), land_lethal, sea_lethal);
		if (defender && direct<defence_strength>(c, defender) > 0)
			share = static_cast<float>(static_cast<double>(bombard) / static_cast<double>(direct<defence_strength>(c, defender)));
		int32_t land_cost = 0, sea_cost = 0, air_cost = 0, carrier = 1, land_times = 1, sea_times = 1;
		if (direct<map::in_bounds>(c, the_map(c), x, y)) {
			const IdList units = the_unit_list(c);
			const units::Stack walk{c, x_slot.ptr()};
			int32_t sea = 0;
			for (int32_t id = walk.first(tile_there(c, x, y), 0); id != -1; id = walk.after()) {
				const Unit v = find_unit(units, id);
				if (!v) continue;
				const int32_t cost = civ3::direct<civ3::players::unit_cost>(c,
					player_at(v.owner(), c), v.type(), false);
				switch (type_of(c, v.type()).unit_class()) {
				case 0: land_cost = plus(land_cost, cost); break;
				case 1: sea = plus(sea, cost); break;
				case 2: air_cost = plus(air_cost, cost); break;
				}
				if (inlined_capacity(c, v) > 0) carrier = 2;
			}
			sea_cost = sea;
		}
		if (direct<has_ability>(c, u, 0x1b)) land_times = 10;
		if (direct<has_ability>(c, u, 0x1c)) sea_times = 10;
		int32_t bonus = 0;
		if (city) {
			if (city.population().size() > 1) bonus = 1;
			if (civ3::direct<civ3::cities::has_improvements>(c, city)) bonus = plus(bonus, 1);
			if (city.id() == civ3::player(c, u32(u.owner())).unknown_1608()[u32(land)] &&
			    direct<ai_holds_near_city>(c, u, city))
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
int32_t path_turns(Cpu& c, Unit u, int32_t length, uint32_t depth, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u.moves_used();
	const int32_t left = civ3::direct_at<civ3::clamp_int>(c, depth, minus(direct_at<max_move_points>(c, depth, u), used), 0, 9999);
	const int32_t spent = minus(direct_at<max_move_points>(c, depth, u), left);
	return plus(quotient(c, plus(minus(spent, 1), length), direct_at<max_move_points>(c, depth, u), fn), 1);
}

// Whether an own goal at (x, y) lacks a defender of the unit's kind: for an
// attacker, fewer than two of defenders twice, artillery and attackers;
// for a defender, none.
bool garrison_open(Cpu& c, Unit u, int32_t x, int32_t y, uint32_t depth) {
	if (!strategy(c, u.type(), 1)) {
		const int32_t defenders = direct_at<map::count_units_at>(c, depth, x, y, 3u, 1, -1, -1);
		const int32_t artillery = direct_at<map::count_units_at>(c, depth, x, y, 3u, 4, -1, -1);
		return plus(plus(artillery, times(defenders, 2)), direct_at<map::count_units_at>(c, depth, x, y, 3u, 0, -1, -1)) < 2;
	}
	return direct_at<map::count_units_at>(c, depth, x, y, 3u, 1, -1, -1) == 0;
}

// The search of a goal on the unit's landmass that the AI's escorts and
// units share: of each goal (its place, and who holds it, by `holder`), one
// of the unit's owner where `own` (that lacks a defender of the unit's
// kind, by `open`) or one an enemy holds without a defender of filter 6, reached
// by the path search within `turns`; the direction toward the nearest of
// the owner's first, else the enemy's, or 0. The path's length stays at
// `length_slot`, the original's local.
template <class Goals, class Holder, class Open>
int32_t seek(Cpu& c, Unit u, uint32_t own, int32_t turns, uint32_t depth, uint32_t final_depth, gaddr<int32_t> length_slot,
             Goals&& goals, Holder&& holder, Open&& open, const char* fn) {
	const int16_t land = direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass(c);
	int32_t best_enemy = 9999, best_own = 9999;
	// Whether a goal was found; the goals are cities, victory locations or
	// colonies.
	gaddr<const void> enemy_goal = nullptr, own_goal = nullptr;
	int32_t ex = 0, ey = 0, ox = 0, oy = 0;
	const civ3::TradeNet net = civ3::the_trade_net(c);
	const auto path = [&](int32_t x, int32_t y) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), 0x81u, length_slot);
	};
	goals([&](const auto& goal, int32_t x, int32_t y) {
		if (direct_at<map::tile_at>(c, depth, x, y).get_landmass(c) != land) return;
		const auto [enemy, mine] = holder(goal, x, y);
		if (enemy) {
			if (direct_at<map::count_units_at>(c, depth, x, y, 6u, u.owner(), 0, -1) != 0) return;
			if (path(x, y) <= 0) return;
			const int32_t length = civ3::deref(c, length_slot);
			if (path_turns(c, u, length, depth, fn) <= turns && length < best_enemy) best_enemy = length, enemy_goal = goal.ptr(), ex = x, ey = y;
		} else if (mine && static_cast<uint8_t>(own)) {
			if (!open(x, y) || path(x, y) <= 0) return;
			const int32_t length = civ3::deref(c, length_slot);
			if (path_turns(c, u, length, depth, fn) <= turns && length < best_own) best_own = length, own_goal = goal.ptr(), ox = x, oy = y;
		}
	});
	if (own_goal) ex = ox, ey = oy;
	else if (!enemy_goal) return 0;
	return direct_at<trade_net::set_unit_path>(c, final_depth, net, u.x(), u.y(), ex, ey, u, u.owner(), 0x181u, gaddr<int32_t>(nullptr));
}

// The unit's search of a city of its landmass (an empty one of its owner's
// where `own`, or an enemy's without a defender) within `turns`: the
// direction toward it, or 0.
int32_t ai_seek_city(Cpu& c, Unit u, uint32_t own, int32_t turns) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	return seek(
	    c, u, own, turns, 0x38, 0x34, length,
	    [&](auto&& visit) {
		    const IdList cities = the_city_list(c);
		    for (int32_t i = 0; i <= cities.last(); ++i) {
			    const City city = find_city(cities, i);
			    if (city) visit(city, int32_t{city.x()}, int32_t{city.y()});
		    }
	    },
	    [&](City goal, int32_t, int32_t) {
		    const City city = goal;
		    const bool enemy = u.is_enemy_of_player_at(c, 0x38, city.owner(), 1u) != 0;
		    return std::pair{enemy, !enemy && u32(int32_t{city.owner()}) == u32(u.owner())};
	    },
	    [&](int32_t x, int32_t y) { return garrison_open(c, u, x, y, 0x38); }, "unit_ai_seek_city");
}

// Its search of a victory location of its landmass, for a land unit: one
// that no one or an enemy holds, or one its owner holds where `own`.
int32_t ai_seek_victory_location(Cpu& c, Unit u, uint32_t own, int32_t turns) {
	if (type_of(c, u.type()).unit_class() != 0) return 0;
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	return seek(
	    c, u, own, turns, 0x34, 0x30, length,
	    [&](auto&& visit) {
		    const IdList places = civ3::victory_locations(c);
		    for (int32_t i = 0; i <= places.last(); ++i)
			    if (const MapBuilding place{c, places.object(i).as<MapBuilding>()})
				    visit(place, int32_t{place.x()}, int32_t{place.y()});
	    },
	    [&](const MapBuilding&, int32_t x, int32_t y) {
		    const int32_t holder = direct_at<map::holder_at>(c, 0x34, x, y, u.owner(), true);
		    const bool enemy =
		        holder == -1 || static_cast<uint8_t>(u.is_enemy_of_player_at(c, 0x34, holder, true)) != 0;
		    return std::pair{enemy, !enemy && holder == u.owner()};
	    },
	    [&](int32_t x, int32_t y) { return garrison_open(c, u, x, y, 0x34); }, "unit_ai_seek_victory_location");
}

// Its search of a colony of its landmass (C3X's Unit_seek_colony): an
// enemy's, or its owner's where `own` that no defender (for an attacker, no
// defender or attacker) holds and that a city of its owner's is connected
// to.
int32_t seek_colony(Cpu& c, Unit u, uint32_t own, int32_t turns) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const Map map = the_map(c);
	return seek(
	    c, u, own, turns, 0x34, 0x30, length,
	    [&](auto&& visit) {
		    const IdList colonies = civ3::colonies(c);
		    for (int32_t i = 0; i <= colonies.last(); ++i)
			    if (const MapBuilding place{c, colonies.object(i).as<MapBuilding>()})
				    visit(place, int32_t{place.x()}, int32_t{place.y()});
	    },
	    [&](MapBuilding goal, int32_t, int32_t) {
		    const uint32_t owner = goal.owner();
		    const bool enemy = static_cast<uint8_t>(u.is_enemy_of_player_at(c, 0x34, static_cast<int32_t>(owner), true)) != 0;
		    return std::pair{enemy, !enemy && owner == u32(u.owner())};
	    },
	    [&](int32_t x, int32_t y) {
		    int32_t defenders = direct_at<map::count_units_at>(c, 0x34, x, y, 3u, 1, -1, -1);
		    if (!strategy(c, u.type(), 1)) defenders = plus(defenders, direct_at<map::count_units_at>(c, 0x34, x, y, 3u, 0, -1, -1));
		    if (defenders != 0) return false;
		    return direct_at<map::tile>(c, 0x34, map, index_of(map, x, y)).connected_city()[u32(u.owner())] != -1;
	    },
	    "unit_seek_colony");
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
bool go_to(Cpu& c, Unit u, int16_t land, int32_t x, int32_t y, uint32_t depth, const char* fn) {
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net(c);
	const auto in_city = [&] { return direct_at<tile::has_city>(c, depth, tile_there(c, u.x(), u.y())); };
	const auto go = [&](int32_t direction) {
		civ3::direct<civ3::units::set_escortee>(c, u, -1);
		u.step_at(c, depth, direction, false);
	};
	if (in_city() && (type_of(c, u.type()).actions()[1] & 4) && direct_at<can_airlift>(c, depth, u)) {
		civ3::direct<civ3::units::set_escortee>(c, u, -1);
		direct_at<airlift>(c, depth, u, x, y);
		return true;
	}
	if (direct_at<map::tile>(c, depth, the_map(c), index_of(the_map(c), x, y)).get_landmass(c) == land) {
		const int32_t direction =
		    direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), 1u,
		                                        gaddr<int32_t>(nullptr));
		if (direction < 0) return false;
		if (direction > 0) return go(direction), true;
	}
	if (in_city()) {
		const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{u.x()}, int32_t{u.y()});
		if (transport) {
			civ3::direct<civ3::units::set_escortee>(c, u, -1);
			direct_at<load>(c, depth, u, transport);
			return true;
		}
	}
	Unit best = Unit::none(c);
	int32_t fewest = 9999;
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || u32(int32_t{city.owner()}) != u32(u.owner())) continue;
		if (direct_at<map::tile>(c, depth, the_map(c), index_of(the_map(c), city.x(), city.y())).get_landmass(c) != land) continue;
		const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{city.x()}, int32_t{city.y()});
		if (!transport) continue;
		if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), transport.x(), transport.y(), u, u.owner(), 1u, length) <= 0)
			continue;
		const int32_t len = civ3::deref(c, length);
		int32_t turns = 0;
		if (len >= 1) {
			const int32_t over = minus(direct_at<max_move_points>(c, depth, u), u.moves_used());
			const int32_t left = over < 0 ? 0 : over < 10000 ? over : 9999;
			turns = plus(quotient(c, plus(minus(minus(direct_at<max_move_points>(c, depth, u), left), 1), len),
			                      direct_at<max_move_points>(c, depth, u), fn),
			             1);
		}
		if (turns <= fewest) fewest = turns, best = transport;
	}
	if (best) {
		const Unit transport = best;
		const int32_t direction =
		    direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), transport.x(), transport.y(), u, u.owner(), 1u, gaddr<int32_t>(nullptr));
		if (direction < 0) return false;
		if (direction > 0) return go(direction), true;
	}
	civ3::direct<civ3::units::set_escortee>(c, u, -1);
	direct_at<set_state>(c, depth, u, 0x1d);
	return static_cast<uint8_t>(u.carry_out_orders_at(c, depth)) || u.state() != 0;
}

// The AI's unit's way to its owner's capital (C3X's Unit_ai_go_to_capital):
// none without one.
bool ai_go_to_capital(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x24;
	const int16_t land = direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass(c);
	const City capital{c, the_city_list(c).object(civ3::player(c, u32(u.owner())).capital()).as<City>()};
	if (!capital) return false;
	return go_to(c, u, land, capital.x(), capital.y(), depth, "unit_ai_go_to_capital");
}

// A captive's way home in a game of Reverse Capture the Flag (flag 0x20000):
// to the map building its search names, none without one.
bool ai_take_captive_home(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x24;
	const int16_t land = direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass(c);
	const civ3::MapBuilding home = direct_at<ai_captive_home>(c, depth, u);
	if (!home) return false;
	return go_to(c, u, land, home.x(), home.y(), depth, "unit_ai_take_captive_home");
}

// A unit's strength as a defender, as the choice of defender weighs it:
// its hit points left (0 to 9999) by its fortification and defence.
int32_t defender_strength(Cpu& c, Unit u, uint32_t depth) {
	const int32_t left = minus(direct_at<max_hit_points>(c, depth, u), u.damage());
	const auto hit_points = civ3::direct_at<civ3::clamp_int>(c, depth, left, 0, 9999);
	const auto fortified = civ3::direct_at<civ3::units::fortification_bonus>(c, depth,
		u);
	return times(times(plus(fortified, 100), direct_at<defence_strength>(c, depth, u)), hit_points) / 100;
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
bool seek_escortee(Cpu& c, Unit u, int32_t s, uint32_t slower, uint32_t away, uint32_t loaded) {
	constexpr uint32_t depth = 0x2c;
	if ((type_of(c, u.type()).ai_strategies() & bit(s)) || u.damage() > 0) return false;
	if (direct_at<defence_strength>(c, depth, u) == 0) return false;
	if (direct_at<has_ability>(c, depth, u, 0x11) || direct_at<has_ability>(c, depth, u, 7)) return false;
	const IdList units = the_unit_list(c);
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	int32_t best_turns = 9999, best_want = 0;
	Unit best{c, 0};
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit e = find_unit(units, i);
		if (!e || e == u || e.owner() != u.owner() || !(type_of(c, e.type()).ai_strategies() & bit(s))) continue;
		if (static_cast<uint8_t>(slower)) {
			const int32_t theirs = direct_at<max_move_points>(c, depth, e);
			if (theirs > direct_at<max_move_points>(c, depth, u)) continue;
		}
		if (static_cast<uint8_t>(away)) {
			const Map map = the_map(c);
			if (direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, e.x(), e.y()))) &&
			    (e.state() == 1 || e.state() == 0xf))
				continue;
		}
		if (static_cast<uint8_t>(loaded) && static_cast<uint32_t>(civ3::direct_at<civ3::units::carried_count>(c, depth,
			e)) == 0) continue;
		if (s != 0xb && s != 0xa) {
			const int32_t mine = defender_strength(c, u, depth);
			const int32_t theirs = defender_strength(c, e, depth);
			if (direct_at<fighter::prefer_defender>(c, depth, the_fighter(c), e, theirs, u, mine, true)) continue;
		}
		if (direct_at<has_ability>(c, depth, e, 7) || static_cast<uint8_t>(e.has_strong_escorts_at(c, depth, u)) ||
		    static_cast<uint8_t>(e.has_enough_escorts_at(c, depth)))
			continue;
		if (u.x() == e.x() && u.y() == e.y()) {
			civ3::direct_at<civ3::units::set_escortee>(c, depth, u, e.id());
			direct_at<set_state>(c, depth, u, 0);
			return true;
		}
		if (direct_at<trade_net::set_unit_path>(c, depth, civ3::the_trade_net(c), u.x(), u.y(), e.x(), e.y(), u,
		                                        u.owner(), 1u, length) <= 0)
			continue;
		const int32_t turns = path_turns(c, u, civ3::deref(c, length), depth, "unit_ai_seek_escortee");
		if (turns > escort_turns(c)) continue;
		const auto escorters = direct_at<escorter_count>(c, depth, e, true);
		const int32_t want = minus(static_cast<int32_t>(e.escorts_needed_at(c, depth)), escorters);
		if ((turns < best_turns && want >= best_want) || (minus(turns, 1) <= best_turns && want > best_want))
			best_turns = turns, best = e, best_want = want;
	}
	if (!best) return false;
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, best.id());
	if (!direct_at<has_escorter>(c, depth, best, u.id())) return false;
	direct_at<set_state>(c, depth, u, 0);
	return true;
}

// The searches of a worker job's work that ai_work makes (unit_ai_work_order
// and its three): the city whose work it does is in `shared`, its own city
// (ai_city), else the nearest of its owner's on its landmass, which they find
// once and keep for the next search.
namespace {

City shared_city(Cpu& c, gaddr<gaddr<City>> shared) { return *civ3::deref(c, shared); }
bool can(Cpu& c, uint32_t depth, Unit u, int32_t job, int32_t x, int32_t y) {
	return direct_at<players::can_do_worker_job>(c, depth, player_at(u.owner(), c), job, x, y, false);
}
// Whether its owner has the tech and resources of a job (3, a road; 4, a
// railroad) at (x, y).
bool may_build(Cpu& c, uint32_t depth, Unit u, int32_t job, int32_t x, int32_t y) {
	const int32_t tech = civ3::the_scenario(c).worker_jobs()[u32(job)].required_tech();
	return direct_at<players::has_tech>(c, depth, player_at(u.owner(), c), tech) &&
	       direct_at<players::has_resources_for_job>(c, depth, player_at(u.owner(), c), job, x, y);
}
// Its job's state, after letting go of its escortee, for the city's work.
void work_for(Cpu& c, uint32_t depth, Unit u, City city, int32_t state) {
	u.ai_city() = city.id();
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	direct_at<set_state>(c, depth, u, state);
}
// The worker strategy's bit of the type's worker actions that builds a
// barricade.
bool barricades(const Cpu& c, Unit u) { return (type_of(c, u.type()).actions()[biq::UnitType::worker_actions] & (1u << 16)) != 0; }
constexpr int32_t job_road = 3, job_railroad = 4, job_fortress = 2, job_barricade = 0xc;
bool connected(Cpu& c, uint32_t depth, City city, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::trade_net::tile_connected>(c, depth,
		civ3::the_trade_net(c), city, x, y)) != 0;
}

} // namespace

// The city's tile to work, by its slot 0x40, where a path reaches it: but
// first an aqueduct's job (state 0x14) in a small city that cannot grow
// without one, where its owner lacks the tech flag 2 and no fresh water is
// near, and the city's slot 0x30's job (state 0x18), each where the unit
// keeps it. A tile of no city's area that is no pollution is worked only
// where slot 0x44 is at most the city's 0x138 and one (two for the
// capital). The offsets are locals 0x10 and 0xc below the entry esp.
bool ai_work_city_tile(Cpu& c, Unit u, gaddr<gaddr<City>> shared) {
	constexpr uint32_t depth = 0x10;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const City city = shared_city(c, shared);
	if (!city) return false;
	// Whether its orders are exact (status bit 4 clear), which the original
	// passes in the low byte of the status shifted.
	const uint32_t exact = ((u.status() >> 4) & 0xFFFFFF00u) | (((u.status() >> 4) & 1) ^ 1);
	const auto kept = [&] {
		return static_cast<uint8_t>(u.carry_out_orders_at(c, depth)) || u.state() != 0;
	};
	if (!direct_at<players::knows_tech_with_flags>(c, depth, player_at(u.owner(), c), 2u) && city.yields()[City::food_surplus] <= 1 &&
	    direct_at<cities::requires_improvement_to_grow>(c, depth, city) == -1 &&
	    !static_cast<uint8_t>(civ3::direct_at<civ3::map::near_fresh_water>(c, depth, civ3::the_map(c),
	        int32_t{city.x()}, int32_t{city.y()}, true)) &&
	    (exact & 1)) {
		const int32_t was = u.ai_city();
		u.ai_city() = city.id();
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		direct_at<set_state>(c, depth, u, 0x14);
		if (kept()) return true;
		u.ai_city() = was;
	}
	if (static_cast<uint8_t>(city.has_polluted_tile_at(c, depth))) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		direct_at<set_state>(c, depth, u, 0x18);
		if (kept()) {
			u.ai_city() = -1;
			return true;
		}
	}
	const int32_t n = static_cast<int32_t>(city.best_worker_tile_at(c, depth, u, exact));
	if (n == 0) return false;
	direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
	const Map map = the_map(c);
	const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, civ3::deref(c, dx)));
	const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, civ3::deref(c, dy)));
	const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
	if (x >= map.width() || y >= map.height()) return false;
	const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, wx, wy));
	if (t.city_area() == -1 && !static_cast<uint8_t>(t.has_pollution_or_craters(c, 0))) {
		const int32_t capital = civ3::player(c, u32(int32_t{city.owner()})).capital();
		const int32_t worth = static_cast<int32_t>(city.tiles_without_jobs_at(c, depth, exact));
		if (worth > plus(city.population().size(), city.id() == capital ? 2 : 1)) return false;
	}
	if (u.x() == x && u.y() == y) {
		u.ai_city() = city.id();
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		const int32_t state = city.instruct_worker_at(c, depth, u.x(), u.y(), exact, Unit::none(c));
		direct_at<set_state>(c, depth, u, state);
		return true;
	}
	if (direct_at<trade_net::set_unit_path>(c, depth, civ3::the_trade_net(c), u.x(), u.y(), x, y, u, u.owner(), 1u,
	                                        gaddr<int32_t>(nullptr)) <= 0)
		return false;
	work_for(c, depth, u, city, going_to);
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
bool ai_work_resource_route(Cpu& c, Unit u, gaddr<gaddr<City>> shared) {
	constexpr uint32_t depth = 0x20;
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const int16_t land = direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass(c);
	const City city = shared_city(c, shared);
	if (!city) return false;
	const Map map = the_map(c);
	const civ3::TradeNet net = civ3::the_trade_net(c);
	int32_t shortest = 9999, bx = -1, by = -1;
	for (int32_t n = 1;; ++n) {
		const int32_t side = plus(times(city.culture_level(), 2), 1);
		if (n >= times(side, side)) break;
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, civ3::deref(c, dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		if (direct_at<map::tile_at>(c, depth, x, y).get_landmass(c) != land) continue;
		const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, wx, wy));
		if ((static_cast<uint32_t>(t.get_territory(c)) & 0xFF) != u32(u.owner())) continue;
		if (connected(c, depth, city, x, y)) continue;
		const int32_t r = direct_at<tile::resource_visible_to>(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, wx, wy)), u.owner());
		if (r == -1) continue;
		const biq::Resource good = civ3::the_scenario(c).resources()[u32(r)];
		if (!civ3::direct_at<civ3::biq::resource::is_tradable>(c, depth,
			good)) continue;
		if (direct_at<cities::has_resource>(c, depth, city, r)) continue;
		if (direct_at<players::route_workers_to>(c, depth, player_at(u.owner(), c), x, y) != 0) continue;
		if (direct_at<trade_net::set_unit_path>(c, depth, net, int32_t{city.x()}, int32_t{city.y()}, x, y, u, u.owner(), 0x21u, length) <= 0)
			continue;
		const int32_t len = civ3::deref(c, length);
		if (len < shortest) shortest = len, bx = x, by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return false;
	const int32_t cx = city.x(), cy = city.y();
	if (!may_build(c, depth, u, job_road, cx, cy) && !may_build(c, depth, u, job_railroad, cx, cy)) return false;
	const auto build = [&](int32_t x, int32_t y, bool rail_by_target) {
		const bool rail = rail_by_target ? may_build(c, depth, u, job_railroad, bx, by) : may_build(c, depth, u, job_railroad, cx, cy);
		work_for(c, depth, u, city, rail ? 0x12 : 0x11);
		u.goto_x() = x;
		u.goto_y() = y;
		return true;
	};
	if (u.x() == bx && u.y() == by && (may_build(c, depth, u, job_road, bx, by) || may_build(c, depth, u, job_railroad, bx, by)) &&
	    direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), cx, cy, u, u.owner(), 0x41u, gaddr<int32_t>(nullptr)) > 0)
		return build(cx, cy, true);
	if (connected(c, depth, city, u.x(), u.y()) &&
	    direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), bx, by, u, u.owner(), 0x41u, gaddr<int32_t>(nullptr)) > 0)
		return build(bx, by, false);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) return false;
	if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), cx, cy, u, u.owner(), 1u, gaddr<int32_t>(nullptr)) <= 0) return false;
	work_for(c, depth, u, city, going_to);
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
bool ai_work_fortress(Cpu& c, Unit u, gaddr<gaddr<City>> shared) {
	constexpr uint32_t depth = 0x20;
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const Map map = the_map(c);
	const int16_t land = direct<map::tile>(c, map, index_of(map, u.x(), u.y())).get_landmass(c);
	if (!shared_city(c, shared)) return false;
	int32_t cheapest = 9999, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t ty = quotient(c, i & 0xFFFF, half, "unit_ai_work_fortress");
		const int32_t tx = plus(ty & 1, times((i & 0xFFFF) % half, 2));
		if (direct_at<map::tile>(c, depth, map, index_of(map, tx, ty)).get_landmass(c) != land) continue;
		const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, tx, ty));
		if ((static_cast<uint32_t>(t.get_territory(c)) & 0xFF) != u32(u.owner())) continue;
		if (!static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index_of(map, tx, ty)).is_chokepoint(c))) continue;
		const int32_t x = tx & 0xFFFF, y = ty & 0xFFFF;
		if (direct_at<map::count_units_at>(c, depth, x, y, 3u, 1, -1, -1) == 0) continue;
		const bool here = u.x() == x && u.y() == y;
		if (!here && direct_at<players::workers_at>(c, depth, player_at(u.owner(), c), x, y) > 1) continue;
		if (!can(c, depth, u, job_fortress, x, y) && !(can(c, depth, u, job_barricade, x, y) && barricades(c, u))) continue;
		if (here) {
			bx = x, by = y;
			break;
		}
		if (direct_at<trade_net::set_unit_path>(c, depth, civ3::the_trade_net(c), u.x(), u.y(), x, y, u, u.owner(), 1u,
		                                        length) <= 0)
			continue;
		const int32_t len = plus(civ3::deref(c, length), 1);
		const int32_t cost = times(plus(direct_at<map::count_units_at>(c, depth, x, y, 2u, 0xc, -1, -1), 1), len);
		if (cost < cheapest) cheapest = cost, bx = x, by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return false;
	u.ai_city() = -1;
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	if (u.x() == bx && u.y() == by) {
		direct_at<set_state>(c, depth, u, can(c, depth, u, job_barricade, bx, by) && barricades(c, u) ? 0xe : 4);
		return true;
	}
	direct_at<set_state>(c, depth, u, going_to);
	u.goto_x() = bx;
	u.goto_y() = by;
	return false;
}

// The work of a job's state (ai_work's): a fortress for 1, a road or
// railroad for 0x11 and 0x12 (the city's tile first), the city's tile for
// 0x14 and 0x16 to 0x18, none for the others. Without a city to work for,
// one of the AI's with cities takes none, and any other fortifies.
bool ai_work_order(Cpu& c, Unit u, int32_t state, gaddr<gaddr<City>> shared) {
	const Map map = the_map(c);
	const int16_t land = direct<map::tile>(c, map, index_of(map, u.x(), u.y())).get_landmass(c);
	if (!shared_city(c, shared)) {
		civ3::deref(c, shared) = find_city(the_city_list(c), u.ai_city());
		if (!shared_city(c, shared)) {
			civ3::deref(c, shared) =
			    civ3::direct<civ3::map::nearest_city>(c, u.x(), u.y(), u.owner(), int32_t{land}, -1, -1,
			        civ3::City::none(c));
			if (!shared_city(c, shared)) {
				u.ai_city() = -1;
				if (!human(c, u.owner()) && civ3::player(c, u32(u.owner())).city_count() > 0) return false;
				u.ai_city() = -1;
				civ3::direct<civ3::units::set_escortee>(c, u, -1);
				direct<set_state>(c, u, Unit::fortified);
				return true;
			}
		}
	}
	switch (state) {
	case 1: return direct<ai_work_fortress>(c, u, shared);
	case 0x11:
	case 0x12: return direct<ai_work_city_tile>(c, u, shared) || direct<ai_work_resource_route>(c, u, shared);
	case 0x14:
	case 0x16:
	case 0x17:
	case 0x18: return direct<ai_work_city_tile>(c, u, shared);
	default: return false;
	}
}

// The worker jobs a unit of another strategy takes on as its type's worker
// actions allow: a fortress (bit 4, state 1), a road or railroad to a
// target (bits 2 and 3, states 0x11 and 0x12), irrigation and the changes
// of terrain (bits 6 to 8 and 10, state 0x14), each through the search of
// its work. Whether it took one. The searches share the original's local,
// 4 below the entry esp, 0 at first; the argument is unread.
bool ai_work(Cpu& c, Unit u, uint32_t) {
	constexpr uint32_t depth = 0xc;
	civ3::storage_t<gaddr<City>> shared_storage{};
	const civ3::Ptr<City> shared = civ3::local_view<gaddr<City>>(shared_storage);
	shared.set(nullptr);
	const biq::UnitType r = type_of(c, u.type());
	const auto work = [&](uint32_t state) {
		return direct_at<ai_work_order>(c, depth, u, static_cast<int32_t>(state), shared.ptr());
	};
	if ((r.actions()[2] & (1u << 4)) && work(1)) return true;
	if ((r.actions()[2] & (1u << 2)) && work(0x11)) return true;
	if ((r.actions()[2] & (1u << 3)) && work(0x12)) return true;
	return (r.actions()[2] & (1u << 6 | 1u << 7 | 1u << 8 | 1u << 10)) && work(0x14);
}

// The unit lets go of its escortee and takes the state: whether it had its
// turn, by carrying out its orders or keeping them.
bool take_order_at(Cpu& c, Unit u, int32_t state, uint32_t depth) {
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	direct_at<set_state>(c, depth, u, state);
	return static_cast<uint8_t>(u.carry_out_orders_at(c, depth)) || u.state() != 0;
}

// The explorers' move function (strategy bit 3): a unit of special actions
// 14 or 28 moves to the best tile around it where it finds one; while its
// owner's count 0x1604 for its landmass is 0 it explores (state 0x1a), and
// else in a city disbands; a wounded unit heals (state 0x1b); else it does
// a worker's job, or waits (state 0x1d), or fortifies.
void ai_explore(Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	const Map map = the_map(c);
	const int16_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	if ((type_of(c, u.type()).actions()[1] & 0x10004000u) &&
	    direct_at<ai_seek_best_tile>(c, depth, u))
		return;
	if (player_at(u.owner(), c).unknown_1604()[u32(int32_t{land})] == 0) {
		if (take_order_at(c, u, 0x1a, depth)) return;
	} else if (direct_at<map::city_at>(c, depth, u.x(), u.y())) {
		direct_at<disband>(c, depth, u);
		return;
	}
	if (u.damage() > 0 && take_order_at(c, u, 0x1b, depth)) return;
	if (direct_at<ai_work>(c, depth, u, 3u)) return;
	if (!take_order_at(c, u, 0x1d, depth)) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		direct_at<set_state>(c, depth, u, 1);
	}
}

// The unit fortifies, letting go of its escortee.
void fortify(Cpu& c, Unit u, uint32_t depth) {
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	direct_at<set_state>(c, depth, u, 1);
}

// A unit with no escorter that may move: where one is with it, it
// fortifies; else near an enemy (as far as ability 0x11 allows) it goes for
// cover (state 0x1c), or fortifies.
void guard_alone(Cpu& c, Unit u, bool escorted, uint32_t depth) {
	if (escorted) return fortify(c, u, depth);
	const bool exposed = !direct_at<has_ability>(c, depth, u, 0x11);
	if (!static_cast<uint8_t>(direct_at<civ3::players::find_enemy_near>(c, depth, civ3::player(c, u32(u.owner())),
		                                           u32(u.x()), u32(u.y()), true, exposed, false, true, false, 0x31, gaddr<int32_t>(nullptr))))
		return fortify(c, u, depth);
	if (!take_order_at(c, u, 0x1c, depth)) fortify(c, u, depth);
}

// The direction toward the nearest of the owner's cities on the landmass
// that `wanted` takes, by the path's length (the original's local at
// `length`), or -1 for none.
template <class Wanted>
int32_t toward_city(Cpu& c, Unit u, int32_t land, gaddr<int32_t> length, uint32_t depth, Wanted&& wanted) {
	const Map map = the_map(c);
	const civ3::TradeNet net = civ3::the_trade_net(c);
	int32_t nearest = 9999, bx = -1, by = -1;
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || u32(int32_t{city.owner()}) != u32(u.owner())) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, city.x(), city.y())).get_landmass(c) != land || !wanted(city)) continue;
		if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), int32_t{city.x()}, int32_t{city.y()}, u, u.owner(), 1u,
		                                        length) > 0 &&
		    civ3::deref(c, length) < nearest)
			nearest = civ3::deref(c, length), bx = city.x(), by = city.y();
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return -1;
	return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), bx, by, u, u.owner(), 0x101u, gaddr<int32_t>(nullptr));
}

// The kings' move function (strategy bit 19, the regicide games' kings): a
// king alone in a city stays; one with an escorter that may move follows
// the path it has, or waits for its escorters, or heads for its owner's
// nearest city of its landmass without a king (the path's length is the
// original's local, 4 below the entry esp), else waits (state 0x1d) or
// fortifies; one without stays or goes for cover (guard_alone). The
// escorters' answers are the original's locals 0x19 and 0x1a below the
// entry esp.
void ai_king(Cpu& c, Unit u) {
	civ3::storage_t<uint8_t> any_storage{};
	civ3::storage_t<uint8_t> moving_storage{};
	civ3::storage_t<int32_t> result_storage{};
	constexpr uint32_t depth = 0x2c;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	if (direct_at<map::city_at>(c, depth, u.x(), u.y()) &&
	    direct_at<count_at>(c, depth, u, 0x12u, -1, -1, -1) == 1)
		return fortify(c, u, depth);
	const gaddr<uint8_t> any = civ3::local_view<uint8_t>(any_storage).ptr(), moving = civ3::local_view<uint8_t>(moving_storage).ptr();
	u.escorts_with_it_at(c, depth, any, moving);
	if (!civ3::deref(c, moving)) return guard_alone(c, u, civ3::deref(c, any) != 0, depth);
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	if (direction == 0) {
		if (direct_at<ai_wait_for_escorts>(c, depth, u)) return;
		direction = toward_city(c, u, land, civ3::local_view<int32_t>(result_storage).ptr(), depth, [&](City city) {
			return direct_at<map::count_units_at>(c, depth, int32_t{city.x()}, int32_t{city.y()}, 0x12u, -1, -1, -1) == 0;
		});
	}
	if (direction > 0) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, false);
		return;
	}
	if (!take_order_at(c, u, 0x1d, depth)) fortify(c, u, depth);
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
void ai_move_leader(Cpu& c, Unit u) {
	civ3::storage_t<uint8_t> any_storage{};
	civ3::storage_t<uint8_t> moving_storage{};
	civ3::storage_t<int32_t> result_storage{};
	constexpr uint32_t depth = 0x34;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	const Player owner = player_at(u.owner(), c);
	if (owner.cities_on_landmass()[u32(land)] == 0) return direct_at<disband>(c, depth, u);
	const auto wanted = [&](City city) {
		direct_at<can_hurry_production>(c, depth, u, city, false);
		return true;
	};
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y()); city && wanted(city))
		return direct_at<hurry_production>(c, depth, u);
	const gaddr<uint8_t> any = civ3::local_view<uint8_t>(any_storage).ptr(), moving = civ3::local_view<uint8_t>(moving_storage).ptr();
	u.escorts_with_it_at(c, depth, any, moving);
	if (!civ3::deref(c, moving)) return guard_alone(c, u, civ3::deref(c, any) != 0, depth);
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	if (direction == 0) {
		if (direct_at<ai_wait_for_escorts>(c, depth, u)) return;
		direction = toward_city(c, u, land, civ3::local_view<int32_t>(result_storage).ptr(), depth, wanted);
	}
	if (direction > 0) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, false);
		return;
	}
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y()); city) {
		if (map.continents()[u32(land)].tile_count() >= 0x4b &&
		    direct_at<players::rivals_on_landmass>(c, depth, owner, int32_t{land}) > 0 &&
		    direct_at<ai_can_form_army>(c, depth, u)) {
			direct_at<form_army>(c, depth, u);
			return;
		}
		if (direct_at<ai_can_start_science_age>(c, depth, u))
			return direct_at<start_science_age>(c, depth, u);
		if (city.shields() == 0) {
			direct_at<can_hurry_production>(c, depth, u, city, false);
			return direct_at<hurry_production>(c, depth, u);
		}
	}
	if (!take_order_at(c, u, 0x1d, depth)) fortify(c, u, depth);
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
void ai_move_artillery(Cpu& c, Unit u) {
	civ3::storage_t<uint8_t> any_storage{};
	civ3::storage_t<uint8_t> moving_storage{};
	constexpr uint32_t depth = 0x38;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const auto tiles = [&] {
		const int32_t side = plus(times(type_of(c, u.type()).bombard_range(), 2), 1);
		return times(side, side);
	};
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	civ3::storage_t<int32_t> ty_storage{};
	civ3::storage_t<int32_t> tx_storage{};
	int32_t tx = civ3::local_view<int32_t>(tx_storage), ty = civ3::local_view<int32_t>(ty_storage);
	if (!(u.status() & 4) || direct_at<has_ability>(c, depth, u, 2)) {
		int32_t best = 0;
		tx = ty = -1;
		for (int32_t n = 1; n < tiles(); ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), u.y()));
			if (!inside(x, y)) continue;
			const int32_t value = direct_at<ai_bombard_value>(c, depth, u, x, y, 1u);
			if (value > best) best = value, tx = x, ty = y;
		}
	}
	const auto bombard_or_fortify = [&] {
		if (!inside(tx, ty)) return fortify(c, u, depth);
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		direct_at<units::bombard>(c, depth, u, tx, ty);
	};
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y()); city) {
		const auto artillery = direct_at<count_at>(c, depth, u, 2u, 2, -1, -1);
		if (artillery <= static_cast<int32_t>(city.is_metropolis_at(c, depth))) {
			civ3::direct_at<civ3::units::release_escorters>(c, depth, u);
			return bombard_or_fortify();
		}
	}
	const gaddr<uint8_t> any = civ3::local_view<uint8_t>(any_storage).ptr(), moving = civ3::local_view<uint8_t>(moving_storage).ptr();
	u.escorts_with_it_at(c, depth, any, moving);
	if (!civ3::deref(c, moving)) {
		if (!civ3::deref(c, any)) {
			const bool exposed = !direct_at<has_ability>(c, depth, u, 0x11);
			if (static_cast<uint8_t>(direct_at<civ3::players::find_enemy_near>(c, depth, civ3::player(c, u32(u.owner())),
		                                           u32(u.x()), u32(u.y()), true, exposed, false, true, false, 0x31, gaddr<int32_t>(nullptr))) &&
			    take_order_at(c, u, 0x1c, depth))
				return;
		}
		return bombard_or_fortify();
	}
	if (inside(tx, ty)) return bombard_or_fortify();
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	if (direction == 0) {
		if (direct_at<ai_wait_for_escorts>(c, depth, u)) return;
		direction = -1;
		const City home{c, the_city_list(c).object(player_at(u.owner(), c).unknown_1608()[u32(land)]).as<City>()};
		if (home) {
			civ3::storage_t<int32_t> length_storage{};
			const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
			const civ3::TradeNet net = civ3::the_trade_net(c);
			int32_t nearest = 9999, bx = -1, by = -1;
			for (int32_t n = 1; n < tiles(); ++n) {
				direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
				const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(home.x(), civ3::deref(c, dx)));
				const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(home.y(), civ3::deref(c, dy)));
				if (!inside(x, y) || direct_at<map::tile>(c, depth, map, index_of(map, x, y)).get_landmass(c) != land) continue;
				if (u.x() == x && u.y() == y) return fortify(c, u, depth);
				if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), 0x201u, length) > 0 &&
				    civ3::deref(c, length) < nearest)
					nearest = civ3::deref(c, length), bx = x, by = y;
			}
			if (inside(bx, by))
				direction = direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), bx, by, u, u.owner(), 0x301u, gaddr<int32_t>(nullptr));
		}
	}
	if (direction > 0) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, false);
		return;
	}
	if (direct_at<ai_work>(c, depth, u, 2u)) return;
	if (!take_order_at(c, u, 0x1d, depth)) fortify(c, u, depth);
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
void ai_barbarian(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x34;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net(c);
	if (direct_at<attack_strength>(c, depth, u) == 0 || direct_at<defence_strength>(c, depth, u) == 0) return fortify(c, u, depth);
	const int32_t kind = type_of(c, u.type()).unit_class();
	if (kind != 0 && kind != 1) return fortify(c, u, depth);
	if ((u.status() & 4) && !direct_at<has_ability>(c, depth, u, 2)) return fortify(c, u, depth);
	const auto near = [&](int32_t n, bool y_from_dx) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, y_from_dx ? dx : dy), u.y()));
		return std::pair{x & 0xFFFF, y & 0xFFFF};
	};
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto on_land = [&](int32_t x, int32_t y) {
		return x < map.width() && y < map.height() && direct_at<map::tile>(c, depth, map, index_of(map, x, y)).get_landmass(c) == land;
	};
	const auto enemy_at = [&](int32_t x, int32_t y) {
		const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
		return holder != -1 && civ3::player(c, u32(u.owner())).at_war()[u32(holder)] != 0;
	};
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, out);
	};
	const auto go = [&](int32_t direction, uint32_t flag) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, static_cast<uint8_t>(flag) != 0);
	};
	// The nearest enemy tile among the 168 around it, by the path's length.
	const auto nearest_enemy = [&](bool doubling) {
		int32_t nearest = 9999, bx = -1, by = -1;
		for (int32_t n = 1; n < 0xa9; ++n) {
			const auto [x, y] = near(n, doubling);
			if (!on_land(x, y) || !enemy_at(x, y) || path(x, y, 0x81u, length) <= 0) continue;
			if (doubling && !direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, x, y))))
				civ3::deref(c, length) = times(civ3::deref(c, length), 2);
			if (civ3::deref(c, length) < nearest) nearest = civ3::deref(c, length), bx = x, by = y;
		}
		return inside(bx, by) ? path(bx, by, 0x181u, gaddr<int32_t>(nullptr)) : -1;
	};

	if (kind == 0 && static_cast<uint8_t>(tile_there(c, u.x(), u.y()).has_camp_at(c, depth, 0))) {
		const int32_t basic = civ3::the_scenario(c).rules().basic_barbarian();
		const auto guards = static_cast<int32_t>(
		    u.type() == basic ? direct_at<count_at>(c, depth, u, 1u, basic, -1, -1)
		                      : direct_at<count_at>(c, depth, u, 6u, -1, 0, -1));
		if (guards == 1) return fortify(c, u, depth);
	}
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	if (direction == 0 && kind == 0) {
		for (int32_t n = 1; n < 0x19; ++n) {
			const auto [x, y] = near(n, false);
			if (!on_land(x, y) || !enemy_at(x, y)) continue;
			if (direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y) != 0x400)
				continue;
			if (path(x, y, 0x81u, length) <= 0) continue;
			const int32_t len = civ3::deref(c, length);
			if (len > 0 && path_turns(c, u, len, depth, "unit_ai_barbarian") > 1) continue;
			direction = inside(x, y) ? path(x, y, 0x181u, gaddr<int32_t>(nullptr)) : 0;
			break;
		}
		if (direction == 0) direction = direct_at<ai_seek_city>(c, depth, u, 0u, 1);
		if (direction == 0) direction = direct_at<seek_colony>(c, depth, u, 0u, 2);
		if (direction == 0) {
			if ((type_of(c, u.type()).actions()[1] & 8) && direct_at<can_pillage>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}) &&
			    direct_at<ai_pillage_value>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}) > 0) {
				civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
				civ3::direct_at<civ3::units::attack_tile>(c, depth, u, u.x(), u.y(), false);
				return;
			}
			if (u.damage() > 0 && take_order_at(c, u, 0x1b, depth)) return;
			direction = nearest_enemy(true);
		}
	} else if (direction == 0) {
		if (type_of(c, u.type()).bombard_strength() > 0 && !direct_at<has_ability>(c, depth, u, 3)) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1;; ++n) {
				const int32_t side = plus(times(type_of(c, u.type()).bombard_range(), 2), 1);
				if (n >= times(side, side)) break;
				const auto [x, y] = near(n, false);
				if (x >= map.width() || y >= map.height()) continue;
				const int32_t value = direct_at<ai_bombard_value>(c, depth, u, x, y, 1u);
				if (value > best) best = value, bx = x, by = y;
			}
			if (inside(bx, by)) {
				civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
				direct_at<units::bombard>(c, depth, u, bx, by);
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
		int32_t score = direct_at<random::draw>(c, depth, the_game(c).random(), 0x100) & 0xFFFF;
		if (kind == 1) {
			civ3::direct_at<civ3::map::nearest_city>(c, depth, x, y, -1, -1, -1, -1, civ3::City::none(c));
			score = plus(score, times(civ3::map::nearest_city_steps(c), 16));
		}
		if (score > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by) && the_game(c).ai_patrol() && ((u32(u.id()) ^ ~u32(the_game(c).turn())) & 1)) {
		direction = path(bx, by, 0x81u, gaddr<int32_t>(nullptr));
		if (direction > 0) return go(direction, 1);
	}
	fortify(c, u, depth);
}

// The dword that has_city leaves in eax, which a caller passes on whole:
// its answer in al over the rest of get_city's eax.
uint32_t city_dword(Cpu& c, Tile t, uint32_t depth) {
	const uint32_t city = t.get_city_at(c, depth);
	return (city & 0xFFFFFF00u) | ((city & 0xFFFF) != 0xFFFF ? 1u : 0u);
}

// In a flag game (flags 0x24000) the unit rescues the captives it may and
// takes one it carries home (to the capital, or in Reverse Capture the Flag
// to the flag's place): whether that had its turn.
bool bring_captive(Cpu& c, Unit u, uint32_t depth) {
	if (!(the_game(c).flags() & 0x24000)) return false;
	if (direct_at<can_rescue_captive>(c, depth, u)) civ3::direct_at<civ3::units::rescue_captive>(c, depth,
		u);
	if (u.captive_race() == -1) return false;
	return (the_game(c).flags() & 0x20000) ? direct_at<ai_take_captive_home>(c, depth, u) : direct_at<ai_go_to_capital>(c, depth, u);
}

// The flags' places a unit guards: a unit of filter 0x12 in a regicide game
// (0x1800), a victory location (0x2000), filter 0x13 in a flag game.
bool flag_place(Cpu& c, Unit u, int32_t x, int32_t y, uint32_t depth) {
	const uint32_t flags = the_game(c).flags();
	if ((flags & 0x1800) && direct_at<map::count_units_at>(c, depth, x, y, 0x12u, u.owner(), -1, -1) > 0) return true;
	if ((the_game(c).flags() & 0x2000) && static_cast<uint8_t>(tile_there(c, x, y).has_victory_location(c)))
		return true;
	return (the_game(c).flags() & 0x24000) && direct_at<map::count_units_at>(c, depth, x, y, 0x13u, u.owner(), -1, -1) > 0;
}

// An unguarded tile's worth for an attack: a quarter, a half where a
// military unit holds it, as it is where a unit of combat stands.
int32_t unguarded(Cpu& c, Unit u, int32_t x, int32_t y, int32_t value, uint32_t depth) {
	if (direct_at<map::combat_occupier_at>(c, depth, x, y, u.owner(), true) != -1) return value;
	return civ3::direct_at<civ3::map::military_owner_at>(c, depth, x, y, u.owner(), true) == -1 ? value / 4
	                                                                                                                   : value / 2;
}

// The attack of the land units: the tile of the 288 around the unit on its
// landmass held by an enemy whose battle's odds (Fighter_eval_tile_
// vulnerability) are best, plus 0x40 for a building and 0x80 each for a
// city and a flags' place, at least 0x200 and eight times its owner's
// civilization's aggression, an unguarded tile counting a quarter or a
// half, within a turn or next to its owner's territory, the soonest
// reached of equals: the direction toward it (path flags 0x181), or 0.
int32_t attack_target(Cpu& c, Unit u, int32_t land, gaddr<int32_t> dx, gaddr<int32_t> dy, gaddr<int32_t> length, uint32_t depth,
                      const char* fn) {
	const Map map = the_map(c);
	const civ3::TradeNet net = civ3::the_trade_net(c);
	const auto tile_at = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	int32_t best = 0, fewest = 9999, bx = -1, by = -1;
	for (int32_t n = 1; n < 0x121; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), u.y()));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass(c) != land) continue;
		const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
		if (holder == -1) continue;
		if (!u.is_enemy_of_player_at(c, depth, holder, city_dword(c, tile_at(x, y), depth)))
			continue;
		int32_t value = direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y);
		if (static_cast<uint8_t>(tile_at(x, y).has_building(c))) value = plus(value, 0x40);
		bool held = false;
		if (direct_at<tile::has_city>(c, depth, tile_at(x, y))) held = true, value = plus(value, 0x80);
		if (flag_place(c, u, x, y, depth)) held = true, value = plus(value, 0x80);
		const biq::Civilization civ =
		    civ3::the_scenario(c).civilizations()[u32(civ3::player(c, u32(u.owner())).race())];
		const auto aggression = static_cast<int32_t>(civ.effective_aggression_at(c, depth));
		if (value < plus(times(aggression, 8), 0x200)) continue;
		if (!held) value = unguarded(c, u, x, y, value, depth);
		if (value <= best) continue;
		if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), 0x81u, length) <= 0) continue;
		const int32_t len = civ3::deref(c, length);
		int32_t turns = 0;
		if (len > 0) {
			turns = path_turns(c, u, len, depth, fn);
			if (turns > 1 && !static_cast<uint8_t>(civ3::direct_at<civ3::map::territory_near>(c, depth,
				civ3::the_map(c), x, y, u.owner())))
				continue;
		}
		if (turns <= fewest) fewest = turns, best = value, bx = x, by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return 0;
	return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), bx, by, u, u.owner(), 0x181u, gaddr<int32_t>(nullptr));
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
void ai_army(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x50;
	// What the search gives where it had the unit's turn itself.
	constexpr int32_t had_turn = INT32_MAX;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	civ3::storage_t<int32_t> far_length_storage{};
	civ3::storage_t<int32_t> near_length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), near_length = civ3::local_view<int32_t>(near_length_storage).ptr(), far_length = civ3::local_view<int32_t>(far_length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net(c);
	const auto flags = [&] { return the_game(c).flags().get(); };
	const auto tile_at = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, gaddr<int32_t> out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), how, out);
	};
	const auto wait = [&] {
		if (!take_order_at(c, u, 0x1d, depth)) fortify(c, u, depth);
	};
	const auto odds = [&](int32_t x, int32_t y) {
		return direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y);
	};
	const auto lost_third = [&] { return quotient(c, direct_at<max_hit_points>(c, depth, u), 3, "unit_ai_army"); };

	if (bring_captive(c, u, depth)) return;
	const auto room = [&] {
		const auto capacity = civ3::direct_at<civ3::units::capacity>(c, depth,
			u);
		return minus(capacity, civ3::direct_at<civ3::units::carried_count>(c, depth,
			u));
	};
	if (room() >= 0 && room() > 0) return wait();
	if ((u.status() & 4) && !direct_at<has_ability>(c, depth, u, 2)) return wait();
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		const Tile here = tile_at(u.x(), u.y());
		if (direct_at<tile::has_city>(c, depth, here) ||
		    ((flags() & 0x2000) && static_cast<uint8_t>(tile_at(u.x(), u.y()).has_victory_location(c)))) {
			const auto at = [&](int32_t kind) {
				return direct_at<count_at>(c, depth, u, 3u, kind, -1, -1);
			};
			const int32_t defenders = at(1), artillery = at(4), attackers = at(0);
			if (plus(plus(artillery, times(defenders, 2)), attackers) <= 2) return fortify(c, u, depth), had_turn;
		}
		if (int32_t d = direct_at<ai_seek_city>(c, depth, u, 0u, 1)) return d;
		if (flags() & 0x2000)
			if (int32_t d = direct_at<ai_seek_victory_location>(c, depth, u, 0u, 1)) return d;
		if (int32_t d = direct_at<seek_colony>(c, depth, u, 0u, 1)) return d;
		if (u.damage() > lost_third() && take_order_at(c, u, 0x1b, depth)) return had_turn;

		if (int32_t d = attack_target(c, u, land, dx, dy, near_length, depth, "unit_ai_army")) return d;
		if (u.damage() >= lost_third() && take_order_at(c, u, 0x1b, depth)) return had_turn;
		if (const City home{c, the_city_list(c).object(player_at(u.owner(), c).unknown_1608()[u32(land)]).as<City>()}; home)
			if (int32_t d = path(home.x(), home.y(), 0x181u, gaddr<int32_t>(nullptr))) return d;
		if (u.damage() > 0 && take_order_at(c, u, 0x1b, depth)) return had_turn;

		int32_t best = 0, fewest = 9999, bx = -1, by = -1;
		for (int32_t i = 0; i < (map.tile_count() & 0xFFFF); ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = quotient(c, i & 0xFFFF, half, "unit_ai_army");
			const int32_t column = plus(row & 1, times((i & 0xFFFF) % half, 2));
			if (tile_at(column, row).get_landmass(c) != land) continue;
			const int32_t x = column & 0xFFFF, y = row & 0xFFFF;
			const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
			if (holder == -1 || holder == 0) continue;
			if (!static_cast<uint8_t>(u.is_enemy_of_player_at(c, depth, holder, true))) continue;
			int32_t value = odds(x, y) / 64;
			if (static_cast<uint8_t>(tile_at(column, row).has_building(c))) value = plus(value, 1);
			const bool city = direct_at<tile::has_city>(c, depth, tile_at(column, row));
			if (city) value = plus(value, 2);
			if (flag_place(c, u, x, y, depth)) value = plus(value, 2);
			else if (!city) value = unguarded(c, u, x, y, value, depth);
			if (value <= 0 || value < best || path(x, y, 0x81u, far_length) <= 0) continue;
			if (civ3::deref(c, far_length) < fewest) fewest = civ3::deref(c, far_length), best = value, bx = x, by = y;
		}
		if (inside(bx, by))
			if (int32_t d = path(bx, by, 0x181u, gaddr<int32_t>(nullptr))) return d;

		if (direct_at<tile::has_city>(c, depth, tile_at(u.x(), u.y())))
			if (const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{u.x()}, int32_t{u.y()})) {
				civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
				direct_at<load>(c, depth, u, transport);
				return had_turn;
			}
		Unit carrier = Unit::none(c);
		fewest = 9999;
		const IdList cities = the_city_list(c);
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City city = find_city(cities, i);
			if (!city || u32(int32_t{city.owner()}) != u32(u.owner()) || tile_at(city.x(), city.y()).get_landmass(c) != land) continue;
			const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{city.x()}, int32_t{city.y()});
			if (!transport || path(transport.x(), transport.y(), 0x21u, near_length) <= 0) continue;
			const int32_t length = civ3::deref(c, near_length);
			const int32_t turns = length < 1 ? 0 : path_turns(c, u, length, depth, "unit_ai_army");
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
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, false);
		return;
	}

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), civ3::deref(c, dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass(c) != land) continue;
		const auto hut = [&] { return static_cast<uint8_t>(tile_at(x, y).has_goody_hut_at(c, depth, 0)) != 0; };
		if ((static_cast<uint8_t>(tile_at(x, y).get_territory(c)) != u32(u.owner()) && !hut()) ||
		    (x == u.previous_x() && y == u.previous_y()))
			continue;
		int32_t score = direct_at<random::draw>(c, depth, the_game(c).random(), 0x100) & 0xFFFF;
		if (hut()) score = plus(score, 0x100);
		if (score > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by)) {
		if (!the_game(c).ai_patrol() || !((u32(u.id()) ^ ~u32(the_game(c).turn())) & 1)) return fortify(c, u, depth);
		direction = path(bx, by, 0x81u, gaddr<int32_t>(nullptr));
		if (direction > 0) {
			civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
			u.step_at(c, depth, direction, true);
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
void ai_defence(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x4c;
	constexpr int32_t had_turn = INT32_MAX;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	civ3::storage_t<int32_t> near_length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), near_length = civ3::local_view<int32_t>(near_length_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net(c);
	const Player owner = player_at(u.owner(), c);
	const auto flags = [&] { return the_game(c).flags().get(); };
	const auto tile_at = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, gaddr<int32_t> out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), how, out);
	};
	const auto at = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto wait = [&] {
		if (!take_order_at(c, u, 0x1d, depth)) fortify(c, u, depth);
	};
	const auto defenders_here = [&] {
		return direct_at<count_at>(c, depth, u, 3u, 1, -1, -1);
	};
	const auto defenders_at = [&](int32_t x, int32_t y) { return direct_at<map::count_units_at>(c, depth, x, y, 3u, 1, -1, -1); };
	const auto escort = [&](int32_t s, uint32_t slower, uint32_t away) {
		return direct_at<seek_escortee>(c, depth, u, s, slower, away, 0u);
	};
	const auto here = [&] { return tile_at(u.x(), u.y()); };
	// The player's own or no one's territory, or an enemy's.
	const auto not_rival = [&](uint32_t t) {
		return t == 0 || t == u32(u.owner()) || static_cast<uint8_t>(u.is_enemy_of_player_at(c, depth, static_cast<int32_t>(t), false));
	};
	// The nearest of the places `places` offers by the path's length: their
	// direction (path flags 0x101), 0 for none, or with `stays` had_turn
	// where the unit stands on one, which it keeps.
	const auto nearest = [&](bool stays, auto&& places) -> int32_t {
		int32_t fewest = 9999, bx = -1, by = -1;
		bool kept = false;
		places([&](int32_t x, int32_t y) {
			if (stays && at(x, y)) return kept = true, false;
			if (path(x, y, 1u, length) > 0 && civ3::deref(c, length) < fewest)
				fewest = civ3::deref(c, length), bx = x, by = y;
			return true;
		});
		if (kept) return fortify(c, u, depth), had_turn;
		return inside(bx, by) ? path(bx, by, 0x101u, gaddr<int32_t>(nullptr)) : 0;
	};
	// The map buildings of a list on the landmass that `wanted` takes (the
	// owner's, but for the victory locations), nearest first as above.
	const auto nearest_building = [&](bool stays, IdList items, auto&& wanted) {
		return nearest(stays, [&](auto&& visit) {
			for (int32_t i = 0; i <= items.last(); ++i) {
				const civ3::MapBuilding b{c, items.object(i).as<civ3::MapBuilding>()};
				if (!b || (items != civ3::victory_locations(c) && u32(b.owner()) != u32(u.owner()))) continue;
				const int32_t x = b.x(), y = b.y();
				if (tile_at(x, y).get_landmass(c) != land || !wanted(x, y)) continue;
				if (!visit(x, y)) return;
			}
		});
	};
	// The players' cities on the landmass of their lists (count 0x1608), of
	// players 1 to 31 in the game, that are the unit's owner's.
	const auto list_cities = [&](auto&& visit) {
		for (int32_t k = 1; k < 32; ++k) {
			const Player p = player_at(k, c);
			if (!(the_game(c).player_bits() & bit(p.id()))) continue;
			const City city{c, the_city_list(c).object(p.unknown_1608()[u32(land)]).as<City>()};
			if (!city || u32(int32_t{city.owner()}) != u32(u.owner())) continue;
			if (!visit(city)) return;
		}
	};
	// The map's tiles of the landmass, in order.
	const auto map_tiles = [&](auto&& visit) {
		for (int32_t i = 0; i < (map.tile_count() & 0xFFFF); ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = quotient(c, i & 0xFFFF, half, "unit_ai_defence");
			const int32_t column = plus(row & 1, times((i & 0xFFFF) % half, 2));
			if (tile_at(column, row).get_landmass(c) != land) continue;
			visit(column & 0xFFFF, row & 0xFFFF, column, row);
		}
	};

	if (bring_captive(c, u, depth)) return;
	if ((u.status() & 4) && !direct_at<has_ability>(c, depth, u, 2)) return wait();
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		if ((flags() & 0x2000) && static_cast<uint8_t>(here().has_victory_location(c)) && defenders_here() <= 2)
			return fortify(c, u, depth), had_turn;
		if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y()); city) {
			const bool capital = city.id() == civ3::player(c, u32(int32_t{city.owner()})).capital();
			if (!(owner.unknown_1600()[u32(land)] & 1) &&
			    (!capital || civ3::player(c, u32(u.owner())).city_count() <= 2)) {
				if (defenders_here() <= 1) return fortify(c, u, depth), had_turn;
			} else if (city.keeps_defender_at(c, depth, u.type())) {
				return fortify(c, u, depth), had_turn;
			}
		}
		if ((flags() & 0x1800) && escort(0x13, 0, 0)) return had_turn;
		if ((flags() & 0x24000) && escort(0x12, 0, 0)) return had_turn;
		if ((type_of(c, u.type()).actions()[1] & 0x10004000u) &&
		    direct_at<ai_seek_best_tile>(c, depth, u))
			return had_turn;
		if (escort(0xe, 0, 0) || escort(4, 1, 0) || escort(0xd, 0, 0)) return had_turn;
		const City city = direct_at<map::city_at>(c, depth, u.x(), u.y());
		if (city && city.keeps_defender_at(c, depth, u.type()))
			return fortify(c, u, depth), had_turn;
		if (direct_at<tile::has_colony>(c, depth, here()) && defenders_here() <= 1 &&
		    here().connected_city()[u32(u.owner())] != -1)
			return fortify(c, u, depth), had_turn;
		if (static_cast<uint8_t>(here().has_airfield_at(c, depth, 0)) && defenders_here() <= 2)
			return fortify(c, u, depth), had_turn;
		if (static_cast<uint8_t>(here().has_radar_at(c, depth, 0)) && defenders_here() <= 1)
			return fortify(c, u, depth), had_turn;
		if (static_cast<uint8_t>(here().is_chokepoint(c)) &&
		    not_rival(static_cast<uint8_t>(here().get_territory(c))) && defenders_here() <= 1)
			return fortify(c, u, depth), had_turn;
		if (direct_at<ai_board_here>(c, depth, u)) return had_turn;
		if (city) {
			const auto board = [&](Unit transport) {
				civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
				direct_at<load>(c, depth, u, transport);
			};
			if (const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}))
				return board(transport), had_turn;
			if (u.damage() > 0) return fortify(c, u, depth), had_turn;
			if ((type_of(c, u.type()).actions()[1] & 4) && direct_at<can_airlift>(c, depth, u)) {
				int32_t fewest = 9999, nearest_d = 9999, bx = -1, by = -1;
				list_cities([&](City to) {
					if (civ3::direct_at<civ3::cities::count_improvements_with_flag>(c, depth,
						to, 0x40000) <= 0) return true;
					if (at(to.x(), to.y())) return bx = to.x(), by = to.y(), false;
					const int32_t d = direct_at<map::distance>(c, depth, map, u.x(), u.y(), int32_t{to.x()}, int32_t{to.y()});
					const int32_t n = direct_at<map::count_units_at>(c, depth, int32_t{to.x()}, int32_t{to.y()}, 6u, -1, 0, -1);
					if (n < fewest || (n == fewest && d < nearest_d)) fewest = n, nearest_d = d, bx = to.x(), by = to.y();
					return true;
				});
				if (inside(bx, by) && !at(bx, by)) {
					civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
					direct_at<airlift>(c, depth, u, bx, by);
					return had_turn;
				}
			}
			if (const Unit carrier = direct_at<ai_find_carrier>(c, depth, u, u.x(), u.y()))
				return board(carrier), had_turn;
		}
		if (int32_t d = direct_at<ai_seek_city>(c, depth, u, 1u, 3)) return d;
		if (flags() & 0x2000)
			if (int32_t d = direct_at<ai_seek_victory_location>(c, depth, u, 1u, 3)) return d;
		if (int32_t d = direct_at<seek_colony>(c, depth, u, 1u, 3)) return d;
		if (int32_t d = direct_at<ai_seek_airbase>(c, depth, u, 3)) return d;
		if (int32_t d = direct_at<ai_seek_radar_tower>(c, depth, u, 3)) return d;
		if (escort(2, 0, 1)) return had_turn;
		if (int32_t d = attack_target(c, u, land, dx, dy, near_length, depth, "unit_ai_defence")) return d;
		if (u.damage() > 0 && take_order_at(c, u, 0x1b, depth)) return had_turn;
		if ((owner.unknown_1600()[u32(land)] & 2) &&
		    direct_at<players::units_in_state_on>(c, depth, owner, 0x1e, int32_t{land}) < 2 &&
		    take_order_at(c, u, 0x1e, depth))
			return had_turn;
		if ((type_of(c, u.type()).actions()[1] & 8) && direct_at<can_pillage>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}) &&
		    direct_at<ai_pillage_value>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}) > 0) {
			civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
			civ3::direct_at<civ3::units::attack_tile>(c, depth, u, u.x(), u.y(), false);
			return had_turn;
		}
		{
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1; n < 9; ++n) {
				direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
				const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
				const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), u.y()));
				const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
				if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass(c) != land) continue;
				const int32_t worth = direct_at<ai_pillage_value>(c, depth, u, x, y);
				if (worth == 0) continue;
				const int32_t value = plus(worth, direct_at<random::draw>(c, depth, the_game(c).random(), 0x80) & 0xFFFF);
				if (value > best && path(x, y, 1u, gaddr<int32_t>(nullptr)) > 0) best = value, bx = x, by = y;
			}
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, gaddr<int32_t>(nullptr))) return d;
		}
		if (flags() & 0x2000) {
			const int32_t d = nearest_building(true, civ3::victory_locations(c), [&](int32_t x, int32_t y) {
				const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
				return holder == -1 || (holder == u.owner() && defenders_at(x, y) <= 1);
			});
			if (d) return d;
		}
		if (int32_t d = nearest(true, [&](auto&& visit) {
			    const IdList cities = the_city_list(c);
			    for (int32_t i = 0; i <= cities.last(); ++i) {
				    const City to = find_city(cities, i);
				    if (!to || u32(int32_t{to.owner()}) != u32(u.owner()) || tile_at(to.x(), to.y()).get_landmass(c) != land) continue;
				    const int32_t defenders = defenders_at(to.x(), to.y());
				    if (defenders >= static_cast<int32_t>(to.defenders_wanted_at(c, depth))) continue;
				    if (!visit(int32_t{to.x()}, int32_t{to.y()})) return;
			    }
		    }))
			return d;
		{
			int32_t fewest = 9999;
			Unit army = Unit::none(c);
			const IdList units = the_unit_list(c);
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit a = find_unit(units, i);
				if (!a || a.owner() != u.owner() || tile_at(a.x(), a.y()).get_landmass(c) != land) continue;
				if (!direct_at<has_ability>(c, depth, a, biq::UnitType::army) || !direct_at<can_load>(c, depth, a, u) ||
				    !static_cast<uint8_t>(a.takes_aboard_at(c, depth, u)))
					continue;
				if (path(a.x(), a.y(), 1u, length) > 0 && civ3::deref(c, length) < fewest)
					fewest = civ3::deref(c, length), army = a;
			}
			if (army) {
				const Unit a = army;
				if (int32_t d = path(a.x(), a.y(), 0x101u, gaddr<int32_t>(nullptr))) return d;
			}
		}
		const auto colony_open = [&](int32_t x, int32_t y) {
			return defenders_at(x, y) == 0 && tile_at(x, y).connected_city()[u32(u.owner())] != -1;
		};
		if (int32_t d = nearest_building(false, civ3::colonies(c), colony_open)) return d;
		if (int32_t d = nearest_building(false, civ3::airbases(c), [&](int32_t x, int32_t y) { return defenders_at(x, y) < 2; })) return d;
		if (int32_t d = nearest_building(false, civ3::radar_towers(c), [&](int32_t x, int32_t y) { return defenders_at(x, y) == 0; })) return d;
		{
			int32_t fewest = 9999, bx = -1, by = -1;
			map_tiles([&](int32_t x, int32_t y, int32_t column, int32_t row) {
				if (!static_cast<uint8_t>(tile_at(column, row).is_chokepoint(c))) return;
				if (!not_rival(static_cast<uint8_t>(tile_at(column, row).get_territory(c)))) return;
				if (direct_at<map::count_units_at>(c, depth, x, y, 3u, 1, u.owner(), -1) != 0) return;
				if (path(x, y, 1u, length) > 0 && civ3::deref(c, length) < fewest)
					fewest = civ3::deref(c, length), bx = x, by = y;
			});
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, gaddr<int32_t>(nullptr))) return d;
		}
		if (direct_at<ai_work>(c, depth, u, 1u)) return had_turn;
		if (!(owner.unknown_1600()[u32(land)] & 3) && owner.unknown_1604()[u32(land)] == 0) {
			const auto exploring = direct_at<players::units_in_state_on>(c, depth, owner, 0x1a, int32_t{land});
			const int32_t wars = direct_at<players::war_count>(c, depth, owner, true);
			if (exploring < 2 - (wars != 0 ? 1 : 0) && take_order_at(c, u, 0x1a, depth)) return had_turn;
		}
		if (escort(0, 1, 0)) return had_turn;
		{
			int32_t fewest = 9999, bx = -1, by = -1;
			map_tiles([&](int32_t x, int32_t y, int32_t, int32_t) {
				if (direct_at<ai_pillage_value>(c, depth, u, x, y) <= 0) return;
				if (path(x, y, 1u, length) > 0 && civ3::deref(c, length) < fewest)
					fewest = civ3::deref(c, length), bx = x, by = y;
			});
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, gaddr<int32_t>(nullptr))) return d;
		}
		if (int32_t d = nearest(true, [&](auto&& visit) {
			    list_cities([&](City to) {
				    if (at(to.x(), to.y())) return visit(int32_t{to.x()}, int32_t{to.y()});
				    if (direct_at<map::count_units_at>(c, depth, int32_t{to.x()}, int32_t{to.y()}, 6u, -1, 0, -1) >= 8) return true;
				    return visit(int32_t{to.x()}, int32_t{to.y()});
			    });
		    }))
			return d;
		if (direct_at<ai_work>(c, depth, u, 1u)) return had_turn;
		return 0;
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, false);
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
void ai_offence(Cpu& c, Unit u) {
	civ3::storage_t<int32_t> tx_storage{};
	civ3::storage_t<int32_t> ty_storage{};
	civ3::storage_t<gaddr<Unit>> telepad_storage{};
	constexpr uint32_t depth = 0x50;
	constexpr int32_t had_turn = INT32_MAX;
	const Map map = the_map(c);
	const int32_t land = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).get_landmass(c);
	civ3::storage_t<int32_t> far_length_storage{};
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr(), far_length = civ3::local_view<int32_t>(far_length_storage).ptr();
	const civ3::TradeNet net = civ3::the_trade_net(c);
	const Player owner = player_at(u.owner(), c);
	const auto flags = [&] { return the_game(c).flags().get(); };
	const auto tile_at = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	const auto here = [&] { return tile_at(u.x(), u.y()); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, gaddr<int32_t> out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), how, out);
	};
	const auto wait = [&] {
		if (!take_order_at(c, u, 0x1d, depth)) fortify(c, u, depth);
	};
	const auto at_unit = [&](int32_t kind) {
		return direct_at<count_at>(c, depth, u, 3u, kind, -1, -1);
	};
	// Its tile's defenders and attackers, counted in that order.
	const auto guards = [&] {
		const int32_t defenders = at_unit(1);
		return plus(defenders, at_unit(0));
	};
	const auto escort = [&](int32_t s) { return direct_at<seek_escortee>(c, depth, u, s, 0u, 0u, 0u); };
	const auto aggression = [&] {
		const biq::Civilization civ =
		    civ3::the_scenario(c).civilizations()[u32(civ3::player(c, u32(u.owner())).race())];
		return static_cast<int32_t>(civ.effective_aggression_at(c, depth));
	};
	const auto board = [&](Unit transport) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		direct_at<load>(c, depth, u, transport);
	};
	const auto pillage_here = [&] {
		if (!(type_of(c, u.type()).actions()[1] & 8) || !direct_at<can_pillage>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}) ||
		    direct_at<ai_pillage_value>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}) <= 0)
			return false;
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		civ3::direct_at<civ3::units::attack_tile>(c, depth, u, u.x(), u.y(), false);
		return true;
	};
	// The transport its owner's cities of its landmass reach soonest (within
	// `most` turns): the direction toward it (path flags 0x121), or 0.
	const auto transport_from_cities = [&](int32_t most) -> int32_t {
		Unit carrier = Unit::none(c);
		int32_t fewest = 9999;
		const IdList cities = the_city_list(c);
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City city = find_city(cities, i);
			if (!city || u32(int32_t{city.owner()}) != u32(u.owner()) || tile_at(city.x(), city.y()).get_landmass(c) != land) continue;
			const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{city.x()}, int32_t{city.y()});
			if (!transport || path(transport.x(), transport.y(), 0x21u, length) <= 0) continue;
			const int32_t len = civ3::deref(c, length);
			const int32_t turns = len < 1 ? 0 : path_turns(c, u, len, depth, "unit_ai_offence");
			if (len >= 1 && turns > most) continue;
			if (turns <= fewest) fewest = turns, carrier = transport;
		}
		if (!carrier) return 0;
		const Unit transport = carrier;
		return path(transport.x(), transport.y(), 0x121u, gaddr<int32_t>(nullptr));
	};

	if (bring_captive(c, u, depth)) return;
	if ((u.status() & 4) && !direct_at<has_ability>(c, depth, u, 2)) return wait();
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		u.step_at(c, depth, direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		if (direct_at<tile::has_city>(c, depth, here()) ||
		    ((flags() & 0x2000) && static_cast<uint8_t>(here().has_victory_location(c)))) {
			const int32_t defenders = at_unit(1), artillery = at_unit(4), attackers = at_unit(0);
			if (plus(plus(artillery, times(defenders, 2)), attackers) <= 2) return fortify(c, u, depth), had_turn;
		}
		if ((flags() & 0x1800) && escort(0x13)) return had_turn;
		if ((flags() & 0x24000) && escort(0x12)) return had_turn;
		if (escort(0xe)) return had_turn;
		if (owner.cities_on_landmass()[u32(land)] == 0 && escort(0xd)) return had_turn;
		if (direct_at<tile::has_colony>(c, depth, here()) && guards() <= 1 &&
		    here().connected_city()[u32(u.owner())] != -1)
			return fortify(c, u, depth), had_turn;
		if (static_cast<uint8_t>(here().has_airfield_at(c, depth, 0)) && guards() <= 2)
			return fortify(c, u, depth), had_turn;
		if (static_cast<uint8_t>(here().has_radar_at(c, depth, 0)) && guards() <= 1)
			return fortify(c, u, depth), had_turn;
		if (direct_at<ai_board_here>(c, depth, u)) return had_turn;
		const gaddr<int32_t> tx = civ3::local_view<int32_t>(tx_storage).ptr(), ty = civ3::local_view<int32_t>(ty_storage).ptr();
		if (direct_at<may_teleport>(c, depth, u) && direct_at<find_teleport_target>(c, depth, u, tx, ty) &&
		    inside(civ3::deref(c, tx), civ3::deref(c, ty))) {
			const gaddr<gaddr<Unit>> telepad = civ3::local_view<gaddr<Unit>>(telepad_storage).ptr();
			civ3::deref(c, telepad) = nullptr;
			if (direct_at<find_telepad>(c, depth, u, civ3::deref(c, tx), civ3::deref(c, ty), false, telepad)) {
				civ3::direct_at<civ3::units::teleport_by>(c, depth, u,
					*civ3::deref(c, telepad), civ3::deref(c, tx),
					civ3::deref(c, ty));
				const int32_t used = u.moves_used();
				const auto left = civ3::direct_at<civ3::clamp_int>(c, depth, minus(direct_at<max_move_points>(c, depth, u), used), 0, 9999);
				if (left <= 0) return had_turn;
			}
		}
		if (direct_at<tile::has_city>(c, depth, here())) {
			if (const Unit transport = direct_at<find_transport>(c, depth, u, int32_t{u.x()}, int32_t{u.y()}))
				return board(transport), had_turn;
			if (u.damage() > 0) return fortify(c, u, depth), had_turn;
			if ((type_of(c, u.type()).actions()[1] & 4) && direct_at<can_airlift>(c, depth, u)) {
				int32_t nearest = 9999, bx = -1, by = -1;
				const IdList cities = the_city_list(c);
				for (int32_t i = 0; i <= cities.last(); ++i) {
					const City from = find_city(cities, i);
					if (!from || u32(int32_t{from.owner()}) != u32(u.owner())) continue;
					if (civ3::direct_at<civ3::cities::count_improvements_with_flag>(c, depth,
						from, 0x40000) <= 0) continue;
					const int32_t its = tile_at(from.x(), from.y()).get_landmass(c);
					const City hub{c, cities.object(owner.unknown_1608()[u32(its)]).as<City>()};
					if (!hub) continue;
					const int32_t ydist = direct_at<map::distance_y>(c, depth, map, int32_t{from.y()}, int32_t{hub.y()});
					const int32_t xdist = direct_at<map::distance_x>(c, depth, map, int32_t{from.x()}, int32_t{hub.x()});
					int32_t d = plus(xdist, ydist) / 2;
					if (map.continents()[u32(its)].tile_count() < 0x15) d = times(d, 2);
					if (d < nearest) nearest = d, bx = from.x(), by = from.y();
				}
				if (inside(bx, by) && (u.x() != bx || u.y() != by)) {
					civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
					direct_at<airlift>(c, depth, u, bx, by);
					return had_turn;
				}
			}
			if (const Unit carrier = direct_at<ai_find_carrier>(c, depth, u, u.x(), u.y()))
				return board(carrier), had_turn;
		}
		if ((type_of(c, u.type()).actions()[1] & 0x20) && direct_at<can_airdrop>(c, depth, u)) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1;; ++n) {
				const int32_t side = plus(times(type_of(c, u.type()).operational_range(), 2), 1);
				if (n >= times(side, side)) break;
				direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
				const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx))) & 0xFFFF;
				const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), u.y())) & 0xFFFF;
				if (x >= map.width() || y >= map.height()) continue;
				const auto value = civ3::direct_at<civ3::units::ai_airdrop_value>(c, depth,
					u, x, y);
				if (value > best) best = value, bx = x, by = y;
			}
			if (inside(bx, by)) {
				civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
				direct_at<airdrop>(c, depth, u, bx, by);
				return had_turn;
			}
		}
		if (int32_t d = direct_at<ai_seek_city>(c, depth, u, 1u, 1)) return d;
		if (flags() & 0x2000)
			if (int32_t d = direct_at<ai_seek_victory_location>(c, depth, u, 1u, 1)) return d;
		if (int32_t d = direct_at<seek_colony>(c, depth, u, 1u, 1)) return d;
		if (int32_t d = direct_at<ai_seek_airbase>(c, depth, u, 1)) return d;
		if (int32_t d = direct_at<ai_seek_radar_tower>(c, depth, u, 1)) return d;
		if (civ3::direct_at<civ3::players::contact_count>(c, depth,
			owner) == 0 && escort(0xd)) return had_turn;

		{
			int32_t best = 0, fewest = 9999, bx = -1, by = -1;
			for (int32_t n = 1; n <= 0x121; ++n) {
				direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
				const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
				const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(civ3::deref(c, dy), u.y()));
				const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
				if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass(c) != land) continue;
				const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
				if (holder == -1) continue;
				if (!u.is_enemy_of_player_at(c, depth, holder, city_dword(c, tile_at(x, y), depth)))
					continue;
				int32_t value = direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y);
				if (static_cast<uint8_t>(tile_at(x, y).has_building(c))) value = plus(value, 0x40);
				const bool city = direct_at<tile::has_city>(c, depth, tile_at(x, y));
				if (city) value = plus(value, 0x80);
				if (value < plus(times(aggression(), 8), 0x100)) continue;
				if (flag_place(c, u, x, y, depth)) value = plus(value, 0x100);
				else if (!city) value = unguarded(c, u, x, y, value, depth);
				if (value <= best || path(x, y, 0x81u, length) <= 0) continue;
				const int32_t len = civ3::deref(c, length);
				int32_t turns = 0;
				if (len > 0) {
					turns = path_turns(c, u, len, depth, "unit_ai_offence");
					if (turns > 1 && !static_cast<uint8_t>(civ3::direct_at<civ3::map::territory_near>(c, depth,
						civ3::the_map(c), x, y, u.owner())))
						continue;
				}
				if (turns <= fewest) fewest = turns, best = value, bx = x, by = y;
			}
			if (inside(bx, by) &&
			    (!civ3::direct_at<civ3::tile::is_landmass_city>(c, depth, tile_at(bx, by), u.owner()) ||
			     best >= plus(times(aggression(), 8), 0x200)))
				if (int32_t d = path(bx, by, 0x181u, gaddr<int32_t>(nullptr))) return d;
		}
		if (u.damage() > 0 && take_order_at(c, u, 0x1b, depth)) return had_turn;
		if (direct_at<ai_wait_for_escorts>(c, depth, u)) return had_turn;
		{
			int32_t fewest = 9999;
			Unit army = Unit::none(c);
			const IdList units = the_unit_list(c);
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit a = find_unit(units, i);
				if (!a || a.owner() != u.owner() || tile_at(a.x(), a.y()).get_landmass(c) != land) continue;
				if (!direct_at<has_ability>(c, depth, a, biq::UnitType::army) || !direct_at<can_load>(c, depth, a, u) ||
				    !static_cast<uint8_t>(a.takes_aboard_at(c, depth, u)))
					continue;
				if (path(a.x(), a.y(), 1u, far_length) > 0 && civ3::deref(c, far_length) < fewest)
					fewest = civ3::deref(c, far_length), army = a;
			}
			if (army) {
				const Unit a = army;
				if (int32_t d = path(a.x(), a.y(), 0x101u, gaddr<int32_t>(nullptr))) return d;
			}
		}
		if (const City hub{c, the_city_list(c).object(owner.unknown_1608()[u32(land)]).as<City>()};
		    hub && path(hub.x(), hub.y(), 0x81u, length) > 0) {
			const int32_t len = civ3::deref(c, length);
			const int32_t mine = len < 1 ? 0 : path_turns(c, u, len, depth, "unit_ai_offence");
			bool gather = true;
			if (direct_at<map::count_units_at>(c, depth, int32_t{hub.x()}, int32_t{hub.y()}, 6u, u.owner(), 0, -1) > 0) {
				const IdList units = the_unit_list(c);
				bool sooner = false;
				for (int32_t i = 0; i <= units.last() && !sooner; ++i) {
					const Unit v = find_unit(units, i);
					if (!v || v == u || v.owner() != u.owner() || tile_at(v.x(), v.y()).get_landmass(c) != land) continue;
					if (!strategy(c, v.type(), 0) || (v.state() != 0 && v.state() != 1 && v.state() != 0xf)) continue;
					if (direct_at<trade_net::set_unit_path>(c, depth, net, v.x(), v.y(), int32_t{hub.x()}, int32_t{hub.y()}, v, u.owner(), 0x80u,
					                                        length) <= 0)
						continue;
					const int32_t vlen = civ3::deref(c, length);
					const int32_t theirs = vlen < 1 ? 0 : path_turns(c, v, vlen, depth, "unit_ai_offence");
					if (theirs <= mine) sooner = true;
					else gather = false;
				}
				if (sooner) gather = true;
			}
			if (!gather) {
				if (pillage_here()) return had_turn;
				return fortify(c, u, depth), had_turn;
			}
			if (int32_t d = path(hub.x(), hub.y(), 0x181u, gaddr<int32_t>(nullptr))) return d;
		}
		if (pillage_here()) return had_turn;
		if ((owner.unknown_1600()[u32(land)] & 2) &&
		    direct_at<players::units_in_state_on>(c, depth, owner, 0x1e, int32_t{land}) == 0 &&
		    take_order_at(c, u, 0x1e, depth))
			return had_turn;
		if (int32_t d = transport_from_cities(4)) return d;
		if ((type_of(c, u.type()).actions()[1] & 0x10004000u) &&
		    direct_at<ai_seek_best_tile>(c, depth, u))
			return had_turn;
		if (escort(0xd)) return had_turn;
		if (direct_at<ai_work>(c, depth, u, 0u)) return had_turn;
		if (!(owner.unknown_1600()[u32(land)] & 3) && owner.unknown_1604()[u32(land)] == 0) {
			const auto exploring = direct_at<players::units_in_state_on>(c, depth, owner, 0x1a, int32_t{land});
			const int32_t wars = direct_at<players::war_count>(c, depth, owner, true);
			if (exploring < 2 - (wars != 0 ? 1 : 0) && take_order_at(c, u, 0x1a, depth)) return had_turn;
		}
		{
			int32_t best = 0, fewest = 9999, bx = -1, by = -1, target = -1;
			for (int32_t i = 0; i < (map.tile_count() & 0xFFFF); ++i) {
				const int32_t half = map.width() >> 1;
				const int32_t row = quotient(c, i & 0xFFFF, half, "unit_ai_offence");
				const int32_t column = plus(row & 1, times((i & 0xFFFF) % half, 2));
				if (tile_at(column, row).get_landmass(c) != land) continue;
				const int32_t x = column & 0xFFFF, y = row & 0xFFFF;
				const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
				if (holder == -1 || (holder == 0 && (owner.unknown_1600()[u32(land)] & 2))) continue;
				if (!static_cast<uint8_t>(u.is_enemy_of_player_at(c, depth, holder, true))) continue;
				int32_t value = direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y) / 64;
				if (static_cast<uint8_t>(tile_at(column, row).has_building(c))) value = plus(value, 1);
				const bool city = direct_at<tile::has_city>(c, depth, tile_at(column, row));
				if (city) value = plus(value, 2);
				if (flag_place(c, u, x, y, depth)) {
					value = plus(value, 2);
				} else if (!city) {
					if (holder == 0) value /= 2;
					value = unguarded(c, u, x, y, value, depth);
				}
				if (value <= 0 || value < best || path(x, y, holder ? 0x81u : 0xa1u, far_length) <= 0) continue;
				if (civ3::deref(c, far_length) < fewest)
					fewest = civ3::deref(c, far_length), best = value, bx = x, by = y, target = holder;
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
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		u.step_at(c, depth, direction, false);
		return;
	}

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), civ3::deref(c, dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height() || tile_at(x, y).get_landmass(c) != land) continue;
		const auto hut = [&] { return static_cast<uint8_t>(tile_at(x, y).has_goody_hut_at(c, depth, 0)) != 0; };
		if ((static_cast<uint8_t>(tile_at(x, y).get_territory(c)) != u32(u.owner()) && !hut()) ||
		    (x == u.previous_x() && y == u.previous_y()))
			continue;
		int32_t score = direct_at<random::draw>(c, depth, the_game(c).random(), 0x100) & 0xFFFF;
		if (hut()) score = plus(score, 0x100);
		if (score > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by)) {
		if (!the_game(c).ai_patrol() || !((u32(u.id()) ^ ~u32(the_game(c).turn())) & 1)) return fortify(c, u, depth);
		direction = path(bx, by, 0x81u, gaddr<int32_t>(nullptr));
		if (direction > 0) {
			civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
			u.step_at(c, depth, direction, true);
			return;
		}
	}
	const int32_t left = minus(direct_at<max_move_points>(c, depth, u), u.moves_used());
	if (left >= 0 && (left > 9999 || left > 0) && direct_at<ai_work>(c, depth, u, 0u)) return;
	wait();
}

bool take_order(Cpu& c, Unit u, int32_t state) { return take_order_at(c, u, state, 0); }

namespace {

// The turns a path of `length` takes it, by its moves left this turn
// (moves_left, which the original inlines); none for no path.
int32_t path_turns_inline(Cpu& c, Unit u, int32_t length, uint32_t depth, const char* fn) {
	if (length <= 0) return 0;
	const int32_t spent = minus(direct_at<max_move_points>(c, depth, u), direct_at<moves_left>(c, depth, u));
	return plus(quotient(c, plus(minus(spent, 1), length), direct_at<max_move_points>(c, depth, u), fn), 1);
}

// The search of an airbase or a radar tower of the unit's owner on its
// landmass that none of the defenders (filter 3's kind 1) holds, nor,
// for a unit that is no defender (strategy bit 1), the attackers (kind 0):
// the nearest by the path's length that it reaches within `turns`, toward
// which it takes the path's first step (the direction), or 0. The path's
// length is a local 0x18 below the entry esp.
int32_t seek_building(Cpu& c, Unit u, IdList buildings, int32_t turns, const char* fn) {
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const int16_t land = direct<map::tile_at>(c, u.x(), u.y()).get_landmass(c);
	int32_t shortest = 9999;
	civ3::MapBuilding best{c, 0};
	const civ3::TradeNet net = civ3::the_trade_net(c);
	for (int32_t i = 0; i <= buildings.last(); ++i) {
		const civ3::MapBuilding b{c, buildings.object(i).as<civ3::MapBuilding>()};
		if (!b) continue;
		const int32_t bx = b.x(), by = b.y();
		if (direct_at<map::tile_at>(c, depth, bx, by).get_landmass(c) != land) continue;
		if (int32_t{b.owner()} != u.owner()) continue;
		int32_t held = direct_at<map::count_units_at>(c, depth, bx, by, 3u, 1, -1, -1);
		if (!strategy(c, u.type(), 1)) held = plus(held, direct_at<map::count_units_at>(c, depth, bx, by, 3u, 0, -1, -1));
		if (held != 0) continue;
		if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), bx, by, u, u.owner(), 0x81u, length) <= 0) continue;
		const int32_t len = civ3::deref(c, length);
		if (path_turns_inline(c, u, len, depth, fn) <= turns && len < shortest) shortest = len, best = b;
	}
	if (!best) return 0;
	return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), int32_t{best.x()}, int32_t{best.y()}, u, u.owner(), 0x181u,
	                                           gaddr<int32_t>(nullptr));
}

// The units on its tile (a walk that keeps its next at `next`) that pass
// `pick`, the one that carries the most, the first of them; or none.
template <class Pick> Unit most_carrying(Cpu& c, uint32_t depth, const Stack& walk, int32_t slot, Pick&& pick) {
	const IdList units = the_unit_list(c);
	int32_t most = 0;
	Unit best{c, 0};
	for (; slot != -1; slot = walk.after()) {
		const Unit v = find_unit(units, slot);
		if (!v || !pick(v)) continue;
		const int32_t n = plus(direct_at<carried_count>(c, depth, v), 1);
		if (n > most) most = n, best = v;
	}
	return best;
}

// It lets go of its escortee and fortifies (state 1).
bool fortify_at(Cpu& c, Unit u, uint32_t depth) {
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	direct_at<set_state>(c, depth, u, Unit::fortified);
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

int32_t ai_seek_airbase(Cpu& c, Unit u, int32_t turns) {
	return seek_building(c, u, civ3::airbases(c), turns, "unit_ai_seek_airbase");
}
int32_t ai_seek_radar_tower(Cpu& c, Unit u, int32_t turns) {
	return seek_building(c, u, civ3::radar_towers(c), turns, "unit_ai_seek_radar_tower");
}

// The walk of the tile's units keeps its next in y's argument slot.
Unit ai_find_carrier(Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t y_slot_storage = y;
	const Map map = the_map(c);
	if (!direct<map::in_bounds>(c, map, x, y)) return {c, 0};
	const Stack walk{c, civ3::local_view<int32_t>(y_slot_storage).ptr()};
	const int32_t slot = walk.first(direct<map::tile>(c, map, index_of(map, x, y)), 0);
	if (slot == -1) return {c, 0};
	return most_carrying(c, 0, walk, slot, [&](const Unit& v) {
		return v.owner() == u.owner() && strategy(c, v.type(), 9) && v.damage() == 0 && direct<can_load>(c, v, u);
	});
}

// The walk of its tile's units keeps its next in a local 8 below the entry
// esp. It lets go of its escortee first.
bool ai_board_here(Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	civ3::storage_t<int32_t> walk_storage{};
	const Stack walk{c, civ3::local_view<int32_t>(walk_storage).ptr()};
	const Map map = the_map(c);
	const int32_t slot = inside(map, u.x(), u.y()) ? walk.first(direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())), depth) : -1;
	if (slot == -1) return false;
	const Unit army = most_carrying(c, depth, walk, slot, [&](const Unit& v) {
		return direct_at<has_ability>(c, depth, v, biq::UnitType::army) && direct_at<can_load>(c, depth, v, u) &&
		       static_cast<uint8_t>(v.takes_aboard_at(c, depth, u));
	});
	if (!army) return false;
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	direct_at<load>(c, depth, u, army);
	return true;
}

// The walk of its escorters keeps its index in a local 4 below the entry
// esp. One with no moves left (clamped to 0 to 9999) or elsewhere keeps it
// waiting, fortified; so does none for one of ability 0x1e. The original
// asks a ready one's moves and place again before it counts it.
bool ai_wait_for_ready_escorts(Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	civ3::storage_t<int32_t> walk_storage{};
	const gaddr<int32_t> walk = civ3::local_view<int32_t>(walk_storage).ptr();
	const IdList units = the_unit_list(c);
	bool any = false;
	for (int32_t id = direct_at<next_escorter>(c, depth, u, walk, true); id != -1; id = direct_at<next_escorter>(c, depth, u, walk, false)) {
		const Unit e = find_unit(units, id);
		if (!e) continue;
		if (direct_at<moves_left>(c, depth, e) == 0 || u.x() != e.x() || u.y() != e.y()) return fortify_at(c, u, depth);
		if (direct_at<moves_left>(c, depth, e) > 0 && u.x() == e.x() && u.y() == e.y()) any = true;
	}
	if (any || !direct_at<has_ability>(c, depth, u, 0x1e)) return false;
	return fortify_at(c, u, depth);
}

// Its escorters on its tile: those wounded that can heal there, which it
// waits for where they are at least as many as the unhurt, by pillaging the
// tile where its type may and it pays, else fortified. The walk keeps its
// index in a local 4 below the entry esp.
bool ai_wait_for_escorts(Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	civ3::storage_t<int32_t> walk_storage{};
	const gaddr<int32_t> walk = civ3::local_view<int32_t>(walk_storage).ptr();
	const IdList units = the_unit_list(c);
	int32_t unhurt = 0, healing = 0;
	for (int32_t id = direct_at<next_escorter>(c, depth, u, walk, true); id != -1; id = direct_at<next_escorter>(c, depth, u, walk, false)) {
		const Unit e = find_unit(units, id);
		if (!e || e.x() != u.x() || e.y() != u.y()) continue;
		if (e.damage() <= 0) ++unhurt;
		else if (direct_at<can_heal_at>(c, depth, e, e.x(), e.y())) ++healing;
	}
	if (healing == 0 || healing < unhurt) return false;
	if ((type_of(c, u.type()).actions()[biq::UnitType::special_actions] & pillage_action) && direct_at<can_pillage>(c, depth, u, u.x(), u.y()) &&
	    direct_at<ai_pillage_value>(c, depth, u, u.x(), u.y()) > 0) {
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
		civ3::direct_at<civ3::units::attack_tile>(c, depth, u, u.x(), u.y(), false);
		return true;
	}
	return fortify_at(c, u, depth);
}

// The tile within 4 that its AI values most (slot 0x30), above its own
// tile's and 0, which a path reaches: its go-to there (state 0x10). The
// offsets and the path's length are locals 0xc, 8 and 4 below the entry esp.
bool ai_seek_best_tile(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0xc;
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const auto value = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>(u.ai_tile_value_at(c, depth, x, y));
	};
	int32_t best = value(u.x(), u.y()), bx = u.x(), by = u.y();
	const Map map = the_map(c);
	for (int32_t n = 1; n < 0x51; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const uint32_t wraps = map.wrap_flags();
		const int32_t x = wrapped(wraps & Map::wraps_x, map.width(), plus(civ3::deref(c, dx), u.x()));
		const int32_t y = wrapped(wraps & Map::wraps_y, map.height(), plus(u.y(), civ3::deref(c, dy)));
		if (!inside(map, x, y)) continue;
		if (direct_at<trade_net::set_unit_path>(c, depth, civ3::the_trade_net(c), u.x(), u.y(), x, y, u, u.owner(), 1u,
		                                        length) <= 0)
			continue;
		const int32_t v = value(x, y);
		if (v > best) bx = x, by = y, best = v;
	}
	if (best <= 0 || (bx == u.x() && by == u.y())) return false;
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
	direct_at<set_state>(c, depth, u, going_to);
	u.goto_x() = bx;
	u.goto_y() = by;
	return true;
}

// A great leader (ability 0x13) may form an army in a city: a military one,
// or one of no kind, where its owner has enough cities for one more army.
bool ai_can_form_army(Cpu& c, Unit u) {
	const bool kindless = direct<has_ability>(c, u, biq::UnitType::great_leader) && !(u.leader_kind() & (Unit::military_leader | Unit::scientific_leader));
	if (!kindless && !(direct<has_ability>(c, u, biq::UnitType::great_leader) && (u.leader_kind() & Unit::military_leader))) return false;
	const Map map = the_map(c);
	if (!direct<tile::has_city>(c, direct<map::tile>(c, map, index_of(map, u.x(), u.y())))) return false;
	const Player owner = player_at(u.owner(), c);
	return times(plus(int32_t{owner.army_count()}, 1), civ3::the_scenario(c).rules().cities_per_army()) <= owner.city_count();
}

// A scientific leader (of ability 0x13, its own type's or its army's) in a
// city, where its owner is in no scientific age.
bool ai_can_start_science_age(Cpu& c, Unit u) {
	if (!direct<map::city_at>(c, u.x(), u.y())) return false;
	const int32_t army = direct<army_type>(c, u);
	const auto leads = [&](int32_t t) { return direct<biq::unit_type::has_ability>(c, type_of(c, t), int32_t{biq::UnitType::great_leader}); };
	const bool leader = army != -1 ? leads(u.type()) || leads(army) : leads(u.type());
	if (!leader || !(u.leader_kind() & Unit::scientific_leader)) return false;
	return !direct<players::in_science_age>(c, player_at(u.owner(), c));
}

// The units it carries, on its tile, given no orders. The walk keeps its
// next in a local 4 below the entry esp.
void wake_passengers(Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	civ3::storage_t<int32_t> walk_storage{};
	const Stack walk{c, civ3::local_view<int32_t>(walk_storage).ptr()};
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, depth, map, u.x(), u.y())) return;
	const IdList units = the_unit_list(c);
	for (int32_t slot = walk.first(direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())), depth); slot != -1; slot = walk.after()) {
		const Unit v = find_unit(units, slot);
		if (v && v.container() == u.id()) direct_at<set_state>(c, depth, v, 0);
	}
}

} // namespace civ3::units

CIV3_ADAPTER(unit_ai_dispatch, civ3::units::ai_dispatch);
CIV3_ADAPTER(unit_take_order, civ3::units::take_order);
CIV3_ADAPTER(unit_ai_seek_airbase, civ3::units::ai_seek_airbase);
CIV3_ADAPTER(unit_ai_seek_radar_tower, civ3::units::ai_seek_radar_tower);
CIV3_ADAPTER(unit_ai_find_carrier, civ3::units::ai_find_carrier);
CIV3_ADAPTER(unit_ai_board_here, civ3::units::ai_board_here);
CIV3_ADAPTER(unit_ai_wait_for_ready_escorts, civ3::units::ai_wait_for_ready_escorts);
CIV3_ADAPTER(unit_ai_wait_for_escorts, civ3::units::ai_wait_for_escorts);
CIV3_ADAPTER(unit_ai_seek_best_tile, civ3::units::ai_seek_best_tile);
CIV3_ADAPTER(unit_ai_can_form_army, civ3::units::ai_can_form_army);
CIV3_ADAPTER(unit_ai_can_start_science_age, civ3::units::ai_can_start_science_age);
CIV3_ADAPTER(unit_wake_passengers, civ3::units::wake_passengers);
CIV3_ADAPTER(unit_ai_work_order, civ3::units::ai_work_order);
CIV3_ADAPTER(unit_ai_work_city_tile, civ3::units::ai_work_city_tile);
CIV3_ADAPTER(unit_ai_work_resource_route, civ3::units::ai_work_resource_route);
CIV3_ADAPTER(unit_ai_work_fortress, civ3::units::ai_work_fortress);
CIV3_ADAPTER(unit_ai_escort, civ3::units::ai_escort);
CIV3_ADAPTER(unit_ai_can_sacrifice, civ3::units::ai_can_sacrifice);
CIV3_ADAPTER(unit_escort_released, civ3::units::escort_released);
CIV3_ADAPTER(unit_escorts_needed, civ3::units::escorts_needed);
CIV3_ADAPTER(unit_escort_worth, civ3::units::escort_worth);
CIV3_ADAPTER(unit_escort_strength, civ3::units::escort_strength);
CIV3_ADAPTER(unit_has_enough_escorts, civ3::units::has_enough_escorts);
CIV3_ADAPTER(unit_escorts_with_it, civ3::units::escorts_with_it);
CIV3_ADAPTER(unit_ai_pillage_at, civ3::units::ai_pillage_at);
CIV3_ADAPTER(unit_takes_aboard, civ3::units::takes_aboard);
CIV3_ADAPTER(unit_find_transport, civ3::units::find_transport);
CIV3_ADAPTER(unit_ai_pillage_value, civ3::units::ai_pillage_value);
CIV3_ADAPTER(unit_ai_bombard_value, civ3::units::ai_bombard_value);
CIV3_ADAPTER(unit_ai_seek_city, civ3::units::ai_seek_city);
CIV3_ADAPTER(unit_ai_seek_victory_location, civ3::units::ai_seek_victory_location);
CIV3_ADAPTER(unit_seek_colony, civ3::units::seek_colony);
CIV3_ADAPTER(unit_ai_go_to_capital, civ3::units::ai_go_to_capital);
CIV3_ADAPTER(unit_ai_take_captive_home, civ3::units::ai_take_captive_home);
CIV3_ADAPTER(unit_ai_seek_escortee, civ3::units::seek_escortee);
CIV3_ADAPTER(unit_ai_work, civ3::units::ai_work);
CIV3_ADAPTER(unit_ai_explore, civ3::units::ai_explore);
CIV3_ADAPTER(unit_ai_king, civ3::units::ai_king);
CIV3_ADAPTER(unit_ai_move_leader, civ3::units::ai_move_leader);
CIV3_ADAPTER(unit_ai_move_artillery, civ3::units::ai_move_artillery);
CIV3_ADAPTER(unit_ai_barbarian, civ3::units::ai_barbarian);
CIV3_ADAPTER(unit_ai_army, civ3::units::ai_army);
CIV3_ADAPTER(unit_ai_defence, civ3::units::ai_defence);
CIV3_ADAPTER(unit_ai_offence, civ3::units::ai_offence);
