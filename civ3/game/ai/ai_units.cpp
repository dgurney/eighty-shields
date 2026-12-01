#include "civ3/globals.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <climits>
#include <utility>

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
namespace biq = civ3::biq;
CIV3_GLOBAL_INIT(escort_turns, escort_turns, int32_t, 4);

// The state of a go-to and the special action of pillage.
constexpr int32_t going_to = 0x10;
constexpr uint32_t pillage_action = 1u << 3;

bool strategy(civ3::GameState& rules_state, int32_t type, int32_t s) { return (civ3::scenario::unit_type(rules_state, type)->ai_strategies & civ3::bit(s)) != 0; }
// Whether the unit has hit points left: its maximum less its damage above 0.
bool alive(civ3::GameState& rules_state, Unit* u) {
	const int32_t left = u->max_hit_points(rules_state) - u->damage;
	return left >= 0 && (left > 9999 || left != 0);
}
int32_t at(civ3::GameState& rules_state, int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d) {
	return civ3::map::count_units_at(rules_state, x, y, filter, a, b, d);
}

// The move functions of the AI strategies by bit, from bit 0 up (the bits
// of 12, 13 and 18 the dispatcher handles otherwise).
template <auto Move>
void move(civ3::GameState& rules_state, Unit* u) { (u->*Move)(rules_state); }

using Move = void (*)(civ3::GameState&, Unit*);
constexpr Move move_functions[20] = {
	move<&civ3::Unit::ai_offence>, move<&civ3::Unit::ai_defence>, move<&civ3::Unit::ai_move_artillery>,
	move<&civ3::Unit::ai_explore>, move<&civ3::Unit::ai_army>, move<&civ3::Unit::ai_cruise_missile>,
	move<&civ3::Unit::ai_air_bombard>, move<&civ3::Unit::ai_air_defence>, move<&civ3::Unit::ai_naval_power>,
	move<&civ3::Unit::ai_air_transport>, move<&civ3::Unit::ai_naval_transport>, move<&civ3::Unit::ai_carrier>,
	nullptr, nullptr, move<&civ3::Unit::ai_move_leader>,
	move<&civ3::Unit::ai_nuke>, move<&civ3::Unit::ai_icbm>, move<&civ3::Unit::ai_naval_missile>,
	nullptr, move<&civ3::Unit::ai_king>,
};

} // namespace

// Whether a wounded unit of a race not its owner's may be given up, where
// its owner knows a tech of flag 0x100000 (C3X's Unit_ai_can_sacrifice):
// not the barbarians', not of ability 0xd; with `in_city`'s low byte only
// in a city.
bool civ3::Unit::ai_can_sacrifice(civ3::GameState& rules_state, uint32_t in_city) {
	Unit* u = this;
	if (u->owner == 0 || u->has_ability(rules_state, 0xd)) return false;
	if (!alive(rules_state, u)) return false;
	if (!civ3::player(rules_state, u->owner)->knows_tech_with_flags(rules_state, 0x100000u))
		return false;
	if (civ3::player(rules_state, u->owner)->race == u->race) return false;
	return !static_cast<uint8_t>(in_city) || map::city_at(rules_state, u->x, u->y) != 0;
}

// Whether (x, y) no longer needs the escort: for an attacker (strategy 0),
// a city or, in a game of victory locations (flag 0x2000), a victory
// location (the tile's has_victory_location) with at most one defender's worth of
// units (defenders twice, artillery and attackers once); for a defender
// (strategy 1), a victory location with at most one defender, or else a
// city with none.
bool civ3::Unit::escort_released(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	const bool places = (rules_state.game.flags & 0x2000) != 0;
	const auto place = [&] { return static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_victory_location()) != 0; };
	if (strategy(rules_state, u->type, 0)) {
		if (!civ3::map::tile_at(rules_state, x, y)->has_city() && (!places || !place())) return false;
		const int32_t defenders = at(rules_state, x, y, 3, 1, -1, -1);
		const int32_t artillery = at(rules_state, x, y, 3, 4, -1, -1);
		return artillery + defenders * 2 + at(rules_state, x, y, 3, 0, -1, -1) <= 1;
	}
	if (!strategy(rules_state, u->type, 1)) return false;
	if (places && place()) return at(rules_state, x, y, 3, 1, -1, -1) <= 1;
	if (!civ3::map::tile_at(rules_state, x, y)->has_city()) return false;
	return at(rules_state, x, y, 3, 1, -1, -1) == 0;
}

// An escort's turn: none for a unit without one. Where the unit it escorts
// stands where it need not, the escort follows it (a land unit by its
// search for a city of its landmass first, in a game of flag 0x2000 by its
// search for a victory location), boards its transport, or pillages its tile where
// the escorted unit has no moves left; else it fortifies, letting go of the
// unit where it is released. Whether it had its turn: not where its way
// leads nowhere.
bool civ3::Unit::ai_escort(civ3::GameState& rules_state) {
	Unit* u = this;
	IdList* units = &rules_state.unit_list;
	Unit* led{static_cast<Unit*>(units->object(u->escorted_unit()))};
	if (!led) return false;
	if (!u->escort_released(rules_state, u->x, u->y)) {
		const bool land = civ3::scenario::unit_type(rules_state, u->type)->unit_class == 0;
		int32_t direction = 0;
		bool chosen = false;
		if (land) {
			direction = u->ai_seek_city(rules_state, 0u, 1);
			chosen = direction != 0;
		}
		if (!chosen && (rules_state.game.flags & 0x2000)) {
			direction = u->ai_seek_victory_location(rules_state, 0u, 1);
			chosen = direction != 0;
		}
		if (!chosen && (u->x != led->x || u->y != led->y)) {
			direction = rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, led->x, led->y, u, u->owner, 1u, static_cast<int32_t*>(nullptr));
			chosen = true;
		}
		if (chosen) {
			if (direction <= 0) return false;
			u->set_escortee(rules_state, led->id);
			u->step(rules_state, direction, false);
			return true;
		}
		if (land) {
			Unit* transport{static_cast<Unit*>(units->object(led->container))};
			if (transport && !transport->has_ability(rules_state, 0x12) &&
			    transport->can_load(rules_state, u)) {
				u->set_escortee(rules_state, led->id);
				u->load(rules_state, transport);
				return true;
			}
			const int32_t used = led->moves_used;
			const int32_t left = led->max_move_points(rules_state) - used;
			if ((left < 0 || (left < 10000 && left == 0)) && (civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 8) &&
			    u->can_pillage(rules_state, int32_t{u->x}, int32_t{u->y}) &&
			    u->ai_pillage_value(rules_state, int32_t{u->x}, int32_t{u->y}) > 0) {
				u->set_escortee(rules_state, led->id);
				u->attack_tile(rules_state, u->x, u->y, false);
				return true;
			}
		}
		u->set_escortee(rules_state, led->id);
	} else {
		u->set_escortee(rules_state, -1);
	}
	u->set_state(rules_state, 1);
	return true;
}

// Finish escort work before dispatching by the first applicable AI strategy.
bool civ3::Unit::ai_dispatch(civ3::GameState& rules_state) {
	Unit* u = this;
	if (!u->ai_escort(rules_state)) {
		if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && u->ai_can_sacrifice(rules_state, 0u)) {
			if (!u->ai_can_sacrifice(rules_state, 0u)) u->skip_turn(rules_state);
			if (map::city_at(rules_state, u->x, u->y)) u->sacrifice(rules_state);
			else u->take_order(rules_state, 0x1d);
		} else if (u->owner == 0) {
			u->ai_barbarian(rules_state);
		} else {
			const uint32_t s = civ3::scenario::unit_type(rules_state, u->type)->ai_strategies;
			int32_t k = 0;
			while (k < 20 && !(s & civ3::bit(k))) ++k;
			if (k == 20) u->skip_turn(rules_state);
			else if (k == 12) u->ai_move_terraformer(rules_state);
			else if (k == 13) u->ai_move_settler(rules_state);
			else if (k == 18) {
				u->set_escortee(rules_state, -1);
				u->set_state(rules_state, 1);
			} else {
				move_functions[k](rules_state, u);
			}
		}
	}
	return !alive(rules_state, u);
}

// The unit's slot 0x14: the escorters it wants, 1 to 3, by its cost, its
// passengers and its capacity.
int32_t civ3::Unit::escorts_needed(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t room = u->capacity(rules_state);
	const int32_t cost = u->shield_cost(rules_state, false);
	const int32_t carried = u->carried_count(rules_state);
	const int32_t n = (cost + carried * 25 + room * 8) / 40;
	if (n < 1) return 1;
	return n > 3 ? 3 : n;
}

// Its slot 0x18: its cost, half its capacity and twice its passengers over
// three times its defence (at least 1).
int32_t civ3::Unit::escort_worth(civ3::GameState& rules_state) {
	Unit* u = this;
	biq::UnitType* r = civ3::scenario::unit_type(rules_state, u->type);
	const int32_t cost = r->shield_cost;
	int32_t defence = r->defence * 3;
	if (defence < 2) defence = 1;
	const int32_t room = u->capacity(rules_state);
	const int32_t carried = u->carried_count(rules_state);
	return (cost + room / 2 + carried * 2) / defence;
}

// Its slot 0x1c: twice its defence and its air defence, each at least 1.
int32_t civ3::Unit::escort_strength(civ3::GameState& rules_state) {
	Unit* u = this;
	biq::UnitType* r = civ3::scenario::unit_type(rules_state, u->type);
	int32_t defence = r->defence * 2;
	if (defence < 2) defence = 1;
	int32_t air = r->air_defence;
	if (air < 2) air = 1;
	return defence + air;
}

// Its slot 0x20: whether as many of its escorters as it needs (slot 0x14)
// are on its tile. The walk of the escorters keeps its index in the
// original's local, 4 below the entry esp.
uint8_t civ3::Unit::has_enough_escorts(civ3::GameState& rules_state) {
	Unit* u = this;
	uint32_t walk{};
	// The original keeps `this` in the slot before the walk sets it.
	const int32_t needed = static_cast<int32_t>(u->escorts_needed(rules_state));
	IdList* units = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t id = u->next_escorter(reinterpret_cast<int32_t*>(&walk), true); id != -1;
	     id = u->next_escorter(reinterpret_cast<int32_t*>(&walk), false)) {
		Unit* e = find_unit(units, id);
		if (e && u->x == e->x && u->y == e->y && ++n >= needed) return true;
	}
	return false;
}

// Its slot 0x24: into `any`, whether an escorter is on its tile, and into
// `moving`, whether one there has moves left and is unhurt or cannot heal
// where it stands. The walk of the escorters keeps its index in
// the first argument's slot.
void civ3::Unit::escorts_with_it(civ3::GameState& rules_state, uint8_t* any, uint8_t* moving) {
	Unit* u = this;
	uint32_t walk{};
	(*moving) = 0;
	(*any) = 0;
	IdList* units = &rules_state.unit_list;
	for (int32_t id = u->next_escorter(reinterpret_cast<int32_t*>(&walk), true); id != -1;
	     id = u->next_escorter(reinterpret_cast<int32_t*>(&walk), false)) {
		Unit* e = find_unit(units, id);
		if (!e || u->x != e->x || u->y != e->y) continue;
		(*any) = 1;
		const int32_t used = e->moves_used;
		const int32_t left = e->max_move_points(rules_state) - used;
		if (left < 0 || (left <= 9999 && left <= 0)) continue;
		if (e->damage == 0 || !e->can_heal_at(rules_state, e->x, e->y))
			(*moving) = 1;
	}
}

// Its slot 0x28: an AI's unit of ability 0x12 that can pillage (command
// 0x10000008) pillages (x, y) where it is the land of a player at war with
// its owner.
void civ3::Unit::ai_pillage(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (!u->has_ability(rules_state, 0x12) || civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id)) return;
	if (!u->can_perform_command(rules_state, 0x10000008u)) return;
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	const uint32_t territory = static_cast<uint8_t>(t->get_territory());
	if (territory == static_cast<uint32_t>(u->owner) || static_cast<uint8_t>(t->is_water())) return;
	if (!civ3::player(rules_state, u->owner)->at_war[static_cast<int32_t>(territory)]) return;
	if (u->can_pillage(rules_state, x, y))
		u->attack_tile(rules_state, x, y, false);
}

// Its slot 0x38: whether the transport takes the unit: not one slower than
// it while it carries any; an attacker, or a defender where it carries no
// other unit of filter 0xb.
uint8_t civ3::Unit::takes_aboard(civ3::GameState& rules_state, Unit* u) {
	Unit* transport = this;
	if (transport->carried_count(rules_state) > 0) {
		const int32_t speed = u->max_move_points(rules_state);
		if (speed < transport->max_move_points(rules_state)) return false;
	}
	if (strategy(rules_state, u->type, 0)) return true;
	if (!strategy(rules_state, u->type, 1)) return false;
	return units::count_at(rules_state, transport, 0xbu, 1, transport->id, -1) == 0;
}

// The transport on (x, y) the unit should board: on a coast's tile, the
// last of its owner's unhurt transports (strategy bit 10) that can load it.
// In a game of flags 0x24000 a captive takes any; an attacker one carrying
// units of filter 0xb or with its owner at war; a defender one carrying
// such units, or at war fewer defenders than attackers; a settler one less
// than half full of settlers (counting those of filter 2 on its tile where
// the settler is elsewhere); any other unit any. The walk of the tile's
// units keeps its next in the original's local, 0xc below the entry esp.
Unit* civ3::Unit::find_transport(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	// The first calls are higher, as the original makes them: it saves edi only once
	// the tile has a unit.
	Unit* found = nullptr;
	if (!rules_state.scenario.map.sea_direction(rules_state, x, y, -1, nullptr, nullptr))
		return found;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return found;
	IdList* units = &rules_state.unit_list;
	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	const auto count = [&](Unit* t, uint32_t filter, int32_t a, int32_t b) {
		return units::count_at(rules_state, t, filter, a, b, -1);
	};
	const auto at_war = [&] { return civ3::player(rules_state, u->owner)->war_count(rules_state, true) > 0; };
	const auto half_room = [&](Unit* t) {
		int32_t room = civ3::scenario::unit_type(rules_state, t->type)->capacity;
		if (t->has_ability(rules_state, 0x12) &&
		    civ3::player(rules_state, t->owner)->count_wonders_with_small_flag(rules_state, 4, nullptr) > 0)
			room = room + 1;
		return room / 2;
	};
	for (int32_t id = walk.first(rules_state, map->tile_at(rules_state, x, y)); id != -1; id = walk.after(rules_state)) {
		Unit* t = find_unit(units, id);
		if (!t || t->owner != u->owner || !strategy(rules_state, t->type, 10) || t->damage != 0) continue;
		if (!t->can_load(rules_state, u)) continue;
		if ((rules_state.game.flags & 0x24000) && u->captive_race != -1) {
			found = t;
			continue;
		}
		if (strategy(rules_state, u->type, 0)) {
			if (count(t, 0xb, 0xd, t->id) > 0 || at_war()) found = t;
		} else if (strategy(rules_state, u->type, 1)) {
			if (count(t, 0xb, 0xd, t->id) > 0) found = t;
			else if (at_war()) {
				const int32_t defenders = count(t, 0xb, 1, t->id);
				if (defenders < count(t, 0xb, 0, t->id)) found = t;
			}
		} else if (strategy(rules_state, u->type, 13)) {
			const bool here = u->x == x && u->y == y;
			const int32_t half = half_room(t);
			if ((here ? count(t, 0xb, 0xd, t->id) : count(t, 2, 0xd, -1)) < half) found = t;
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
int32_t civ3::Unit::ai_pillage_value(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	[[maybe_unused]] int32_t x_slot_storage = x;
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	const int32_t kind = static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->terrain_type());
	biq::Terrain* r = &rules_state.scenario.terrains[kind];
	if (r->impassable) return 0;
	if (u->has_ability(rules_state, 0) && r->impassable_by_wheeled) return 0;
	const int32_t territory = static_cast<uint8_t>(t->get_territory());
	x_slot_storage = territory;
	if (territory == 0) return 0;
	if (!static_cast<uint8_t>(u->is_enemy_of_player(rules_state, territory, false))) return 0;
	if (!u->can_pillage(rules_state, x, y)) return 0;
	int32_t v = t->has_railroad(rules_state, 0) ? 0x40 : 0;
	if (t->has_road(rules_state, 0)) v = v + 0x20;
	if (t->has_irrigation(0)) v = v + 0x20;
	if (t->has_mine(0)) v = v + 0x100;
	if (t->has_radar(0) || t->has_airfield(0)) v = v + 0x80;
	if (t->has_colony()) v = v + 0x100;
	if (t->get_features() & (1u << 17)) v = v * 2;
	if (!t->has_road(rules_state, 0)) return v;
	if (t->connected_city[territory] != -1) v = v * 2;
	const int32_t resource = t->resource_visible_to(rules_state, territory);
	if (resource == -1) return v;
	if (resource != t->resource_visible_to(rules_state, u->owner)) return v;
	biq::Resource* good = &rules_state.scenario.resources[resource];
	if (good->is_strategic()) return v << 4;
	if (good->is_luxury()) return v * 8;
	return v;
}

int32_t civ3::Unit::ai_bombard_value(civ3::GameState& rules_state, int32_t x, int32_t y, uint32_t unread) {
	Unit* u = this;
	City* y_slot_storage{};
	int32_t x_slot = x;
	(void)unread;

	auto&& y_slot = y_slot_storage;
	int32_t value = 0;
	const int32_t land = civ3::map::tile_at(rules_state, x, y)->get_landmass();
	const float bombard = static_cast<float>(civ3::scenario::unit_type(rules_state, u->type)->bombard_strength);
	const int32_t holder = map::occupier_at(rules_state, x, y, u->owner, true);
	// The confirmation's popup is built on the stack, at the original's
	// depth: its destructor puts a field of it that may be unset, what the
	// stack held there, into object_arena.
	if (holder != -1 && holder != u->owner && !u->confirm_war(rules_state, holder, false)) return 0;
	// No holder (-1) reads the byte before the array, as the original: the
	// top byte of the last war weariness.
	Player* owner = civ3::player(rules_state, u->owner);
	const uint8_t at_war = holder == -1 ? static_cast<uint8_t>(static_cast<uint32_t>(owner->unknown_cb0[31]) >> 24) : owner->at_war[holder];
	if (!civ3::game::player_is_human(rules_state, owner->id) && !at_war) return 0;
	City* city = map::city_at(rules_state, x, y);
	y_slot = city;
	if (city && u->owner != city->owner) value = 10;
	const auto pillage = [&] { return u->ai_pillage_value(rules_state, x, y); };
	if (holder == -1 || holder == u->owner) return pillage();
	{
		const uint32_t c_ = static_cast<uint8_t>(u->has_ability(rules_state, 0x1c));
		const uint32_t b_ = static_cast<uint8_t>(u->has_ability(rules_state, 0x1b));
		if (!path_finder::tile_defended(rules_state, x, y, b_ != 0, c_ != 0) &&
		    !civ3::map::tile_at(rules_state, x, y)->has_city())
			return pillage();
	}
	if (!static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water()) &&
	    !(civ3::player(rules_state, u->owner)->unknown_1600[land] & 3) && !city)
		return value;
	int32_t result = 0;
	x_slot = 0;
	if (static_cast<uint8_t>(u->is_enemy_of_player(rules_state, holder, false))) {
		const int32_t unit_class = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
		int32_t walls = 0;
		if (city) {
			bool stops = false;
			if (unit_class == 0 && city->population.size <= rules_state.scenario.rules.city_level_max_size[1] &&
			    city->population.size <= rules_state.scenario.rules.city_level_max_size[0])
				stops = city->bombard_defence(rules_state) > 0;
			if (!stops && civ3::scenario::unit_type(rules_state, u->type)->unit_class == 1)
				stops = city->naval_bombard_defence(rules_state) > 0;
			if (stops) walls = 1000000;
		}
		float share = 1.0f;
		const bool sea_lethal = u->has_ability(rules_state, 0x1c);
		const bool land_lethal = u->has_ability(rules_state, 0x1b);
		Unit* defender = rules_state.scenario.fighter.bombard_defender(rules_state, u, x, y, u->owner, land_lethal, sea_lethal);
		if (defender && defender->defence_strength(rules_state) > 0)
			share = static_cast<float>(static_cast<double>(bombard) / static_cast<double>(defender->defence_strength(rules_state)));
		int32_t land_cost = 0, sea_cost = 0, air_cost = 0, carrier = 1, land_times = 1, sea_times = 1;
		if (rules_state.scenario.map.in_bounds(x, y)) {
			IdList* units = &rules_state.unit_list;
			const units::Stack walk{&x_slot};
			int32_t sea = 0;
			for (int32_t id = walk.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1; id = walk.after(rules_state)) {
				Unit* v = find_unit(units, id);
				if (!v) continue;
				const int32_t cost = civ3::player(rules_state, v->owner)->unit_cost(rules_state, v->type, false);
				switch (civ3::scenario::unit_type(rules_state, v->type)->unit_class) {
				case 0: land_cost = land_cost + cost; break;
				case 1: sea = sea + cost; break;
				case 2: air_cost = air_cost + cost; break;
				}
				if (v->capacity(rules_state) > 0) carrier = 2;
			}
			sea_cost = sea;
		}
		if (u->has_ability(rules_state, 0x1b)) land_times = 10;
		if (u->has_ability(rules_state, 0x1c)) sea_times = 10;
		int32_t bonus = 0;
		if (city) {
			if (city->population.size > 1) bonus = 1;
			if (city->has_improvements(rules_state)) bonus = bonus + 1;
			if (city->id == civ3::player(rules_state, u->owner)->unknown_1608[land] &&
			    u->ai_holds_near_city(rules_state, city))
				bonus = bonus + 2;
		}
		const int32_t worth = (sea_times * sea_cost + land_times * land_cost) * carrier + air_cost;
		x_slot = bonus;
		result = civ3::ftol(static_cast<double>(worth) * static_cast<double>(share) + static_cast<double>(bonus) +
		                    static_cast<double>(walls));
	}
	return result > value ? result : value;
}

namespace civ3::units {

// The turns a path of `length` move points takes the unit, as the AI's
// searches count them: none for none, else by its moves left this turn.
int32_t path_turns(civ3::GameState& rules_state, Unit* u, int32_t length, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u->moves_used;
	const int32_t left = civ3::clamp_int(u->max_move_points(rules_state) - used, 0, 9999);
	const int32_t spent = u->max_move_points(rules_state) - left;
	return civ3::checked_div(spent - 1 + length, u->max_move_points(rules_state), fn) + 1;
}

// Whether an own goal at (x, y) lacks a defender of the unit's kind: for an
// attacker, fewer than two of defenders twice, artillery and attackers;
// for a defender, none.
bool garrison_open(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	if (!strategy(rules_state, u->type, 1)) {
		const int32_t defenders = map::count_units_at(rules_state, x, y, 3u, 1, -1, -1);
		const int32_t artillery = map::count_units_at(rules_state, x, y, 3u, 4, -1, -1);
		return artillery + defenders * 2 + map::count_units_at(rules_state, x, y, 3u, 0, -1, -1) < 2;
	}
	return map::count_units_at(rules_state, x, y, 3u, 1, -1, -1) == 0;
}

// The search of a goal on the unit's landmass that the AI's escorts and
// units share: of each goal (its place, and who holds it, by `holder`), one
// of the unit's owner where `own` (that lacks a defender of the unit's
// kind, by `open`) or one an enemy holds without a defender of filter 6, reached
// by the path search within `turns`; the direction toward the nearest of
// the owner's first, else the enemy's, or 0. The path's length stays at
// `length_slot`, the original's local.
template <class Goals, class Holder, class Open>
int32_t seek(civ3::GameState& rules_state, Unit* u, uint32_t own, int32_t turns, int32_t* length_slot, Goals&& goals, Holder&& holder, Open&& open, const char* fn) {
	const int16_t land = map::tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t best_enemy = 9999, best_own = 9999;
	// Whether a goal was found; the goals are cities, victory locations or
	// colonies.
	const void* enemy_goal = nullptr, *own_goal = nullptr;
	int32_t ex = 0, ey = 0, ox = 0, oy = 0;
	civ3::TradeNet* net = &rules_state.trade_net;
	const auto path = [&](int32_t x, int32_t y) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 0x81u, length_slot);
	};
	goals([&](const auto& goal, int32_t x, int32_t y) {
		if (map::tile_at(rules_state, x, y)->get_landmass() != land) return;
		const auto [enemy, mine] = holder(goal, x, y);
		if (enemy) {
			if (map::count_units_at(rules_state, x, y, 6u, u->owner, 0, -1) != 0) return;
			if (path(x, y) <= 0) return;
			const int32_t length = (*length_slot);
			if (path_turns(rules_state, u, length, fn) <= turns && length < best_enemy) best_enemy = length, enemy_goal = goal, ex = x, ey = y;
		} else if (mine && static_cast<uint8_t>(own)) {
			if (!open(x, y) || path(x, y) <= 0) return;
			const int32_t length = (*length_slot);
			if (path_turns(rules_state, u, length, fn) <= turns && length < best_own) best_own = length, own_goal = goal, ox = x, oy = y;
		}
	});
	if (own_goal) ex = ox, ey = oy;
	else if (!enemy_goal) return 0;
	return net->set_unit_path(rules_state, u->x, u->y, ex, ey, u, u->owner, 0x181u, static_cast<int32_t*>(nullptr));
}

} // namespace civ3::units

// The unit's search of a city of its landmass (an empty one of its owner's
// where `own`, or an enemy's without a defender) within `turns`: the
// direction toward it, or 0.
int32_t civ3::Unit::ai_seek_city(civ3::GameState& rules_state, uint32_t own, int32_t turns) {
	Unit* u = this;
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	return units::seek(rules_state, u, own, turns, length, [&](auto&& visit) {
		    IdList* cities = &rules_state.city_list;
		    for (int32_t i = 0; i <= cities->last; ++i) {
			    City* city = find_city(cities, i);
			    if (city) visit(city, int32_t{city->x}, int32_t{city->y});
		    }
	    }, [&](City* goal, int32_t, int32_t) {
		    City* city = goal;
		    const bool enemy = u->is_enemy_of_player(rules_state, city->owner, 1u) != 0;
		    return std::pair{enemy, !enemy && static_cast<uint32_t>(int32_t{city->owner}) == static_cast<uint32_t>(u->owner)};
	    }, [&](int32_t x, int32_t y) { return units::garrison_open(rules_state, u, x, y); }, "unit_ai_seek_city");
}

// Its search of a victory location of its landmass, for a land unit: one
// that no one or an enemy holds, or one its owner holds where `own`.
int32_t civ3::Unit::ai_seek_victory_location(civ3::GameState& rules_state, uint32_t own, int32_t turns) {
	Unit* u = this;
	if (civ3::scenario::unit_type(rules_state, u->type)->unit_class != 0) return 0;
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	return units::seek(rules_state, u, own, turns, length, [&](auto&& visit) {
		    IdList* places = &rules_state.victory_location_list;
		    for (int32_t i = 0; i <= places->last; ++i)
			    if (MapBuilding* place{static_cast<MapBuilding*>(places->object(i))})
				    visit(place, int32_t{place->x}, int32_t{place->y});
	    }, [&](MapBuilding*, int32_t x, int32_t y) {
		    const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
		    const bool enemy =
		        holder == -1 || static_cast<uint8_t>(u->is_enemy_of_player(rules_state, holder, true)) != 0;
		    return std::pair{enemy, !enemy && holder == u->owner};
	    }, [&](int32_t x, int32_t y) { return units::garrison_open(rules_state, u, x, y); }, "unit_ai_seek_victory_location");
}

// Its search of a colony of its landmass (C3X's Unit_seek_colony): an
// enemy's, or its owner's where `own` that no defender (for an attacker, no
// defender or attacker) holds and that a city of its owner's is connected
// to.
int32_t civ3::Unit::seek_colony(civ3::GameState& rules_state, uint32_t own, int32_t turns) {
	Unit* u = this;
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	Map* map = &rules_state.scenario.map;
	return units::seek(rules_state, u, own, turns, length, [&](auto&& visit) {
		    IdList* colonies = &rules_state.colony_list;
		    for (int32_t i = 0; i <= colonies->last; ++i)
			    if (MapBuilding* place{static_cast<MapBuilding*>(colonies->object(i))})
				    visit(place, int32_t{place->x}, int32_t{place->y});
	    }, [&](MapBuilding* goal, int32_t, int32_t) {
		    const uint32_t owner = goal->owner;
		    const bool enemy = static_cast<uint8_t>(u->is_enemy_of_player(rules_state, static_cast<int32_t>(owner), true)) != 0;
		    return std::pair{enemy, !enemy && owner == static_cast<uint32_t>(u->owner)};
	    }, [&](int32_t x, int32_t y) {
		    int32_t defenders = map::count_units_at(rules_state, x, y, 3u, 1, -1, -1);
		    if (!strategy(rules_state, u->type, 1)) defenders = defenders + map::count_units_at(rules_state, x, y, 3u, 0, -1, -1);
		    if (defenders != 0) return false;
		    return map->tile_at(rules_state, x, y)->connected_city[u->owner] != -1;
	    }, "unit_seek_colony");
}

namespace civ3::units {

bool go_to(civ3::GameState& rules_state, Unit* u, int16_t land, int32_t x, int32_t y, const char* fn) {
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	civ3::TradeNet* net = &rules_state.trade_net;
	const auto in_city = [&] { return civ3::map::tile_at(rules_state, u->x, u->y)->has_city(); };
	const auto go = [&](int32_t direction) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
	};
	if (in_city() && (civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 4) && u->can_airlift(rules_state)) {
		u->set_escortee(rules_state, -1);
		u->airlift(rules_state, x, y);
		return true;
	}
	if (rules_state.scenario.map.tile_at(rules_state, x, y)->get_landmass() == land) {
		const int32_t direction =
		    net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 1u, static_cast<int32_t*>(nullptr));
		if (direction < 0) return false;
		if (direction > 0) return go(direction), true;
	}
	if (in_city()) {
		Unit* transport = u->find_transport(rules_state, int32_t{u->x}, int32_t{u->y});
		if (transport) {
			u->set_escortee(rules_state, -1);
			u->load(rules_state, transport);
			return true;
		}
	}
	Unit* best = nullptr;
	int32_t fewest = 9999;
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (!city || static_cast<uint32_t>(int32_t{city->owner}) != static_cast<uint32_t>(u->owner)) continue;
		if (rules_state.scenario.map.tile_at(rules_state, city->x, city->y)->get_landmass() != land) continue;
		Unit* transport = u->find_transport(rules_state, int32_t{city->x}, int32_t{city->y});
		if (!transport) continue;
		if (net->set_unit_path(rules_state, u->x, u->y, transport->x, transport->y, u, u->owner, 1u, length) <= 0)
			continue;
		const int32_t len = (*length);
		int32_t turns = 0;
		if (len >= 1) {
			const int32_t over = u->max_move_points(rules_state) - u->moves_used;
			const int32_t left = over < 0 ? 0 : over < 10000 ? over : 9999;
			turns = civ3::checked_div(u->max_move_points(rules_state) - left - 1 + len, u->max_move_points(rules_state), fn) + 1;
		}
		if (turns <= fewest) fewest = turns, best = transport;
	}
	if (best) {
		Unit* transport = best;
		const int32_t direction =
		    net->set_unit_path(rules_state, u->x, u->y, transport->x, transport->y, u, u->owner, 1u, static_cast<int32_t*>(nullptr));
		if (direction < 0) return false;
		if (direction > 0) return go(direction), true;
	}
	u->set_escortee(rules_state, -1);
	u->set_state(rules_state, 0x1d);
	return static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0;
}

} // namespace civ3::units

// The AI's unit's way to its owner's capital (C3X's Unit_ai_go_to_capital):
// none without one.
bool civ3::Unit::ai_go_to_capital(civ3::GameState& rules_state) {
	Unit* u = this;
	const int16_t land = map::tile_at(rules_state, u->x, u->y)->get_landmass();
	City* capital{static_cast<City*>(rules_state.city_list.object(civ3::player(rules_state, u->owner)->capital))};
	if (!capital) return false;
	return units::go_to(rules_state, u, land, capital->x, capital->y, "unit_ai_go_to_capital");
}

// A captive's way home in a game of Reverse Capture the Flag (flag 0x20000):
// to the map building its search names, none without one.
bool civ3::Unit::ai_take_captive_home(civ3::GameState& rules_state) {
	Unit* u = this;
	const int16_t land = map::tile_at(rules_state, u->x, u->y)->get_landmass();
	civ3::MapBuilding* home = u->ai_captive_home(rules_state);
	if (!home) return false;
	return units::go_to(rules_state, u, land, home->x, home->y, "unit_ai_take_captive_home");
}

// A unit's strength as a defender, as the choice of defender weighs it:
// its hit points left (0 to 9999) by its fortification and defence.
int32_t civ3::Unit::defender_strength(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t left = u->max_hit_points(rules_state) - u->damage;
	const auto hit_points = civ3::clamp_int(left, 0, 9999);
	const auto fortified = u->fortification_bonus(rules_state);
	return ((fortified + 100) * u->defence_strength(rules_state) * hit_points) / 100;
}

bool civ3::Unit::seek_escortee(civ3::GameState& rules_state, int32_t s, uint32_t slower, uint32_t away, uint32_t loaded) {
	Unit* u = this;
	if ((civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & civ3::bit(s)) || u->damage > 0) return false;
	if (u->defence_strength(rules_state) == 0) return false;
	if (u->has_ability(rules_state, 0x11) || u->has_ability(rules_state, 7)) return false;
	IdList* units = &rules_state.unit_list;
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	int32_t best_turns = 9999, best_want = 0;
	Unit* best = nullptr;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* e = find_unit(units, i);
		if (!e || e == u || e->owner != u->owner || !(civ3::scenario::unit_type(rules_state, e->type)->ai_strategies & civ3::bit(s))) continue;
		if (static_cast<uint8_t>(slower)) {
			const int32_t theirs = e->max_move_points(rules_state);
			if (theirs > u->max_move_points(rules_state)) continue;
		}
		if (static_cast<uint8_t>(away)) {
			Map* map = &rules_state.scenario.map;
			if (map->tile_at(rules_state, e->x, e->y)->has_city() &&
			    (e->state == 1 || e->state == 0xf))
				continue;
		}
		if (static_cast<uint8_t>(loaded) && static_cast<uint32_t>(e->carried_count(rules_state)) == 0) continue;
		if (s != 0xb && s != 0xa) {
			const int32_t mine = u->defender_strength(rules_state);
			const int32_t theirs = e->defender_strength(rules_state);
			if (rules_state.scenario.fighter.prefer_defender(rules_state, e, theirs, u, mine, true)) continue;
		}
		if (e->has_ability(rules_state, 7) || static_cast<uint8_t>(e->has_strong_escorts(rules_state, u)) ||
		    static_cast<uint8_t>(e->has_enough_escorts(rules_state)))
			continue;
		if (u->x == e->x && u->y == e->y) {
			u->set_escortee(rules_state, e->id);
			u->set_state(rules_state, 0);
			return true;
		}
		if (rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, e->x, e->y, u, u->owner, 1u, length) <= 0)
			continue;
		const int32_t turns = units::path_turns(rules_state, u, (*length), "unit_ai_seek_escortee");
		if (turns > escort_turns()) continue;
		const auto escorters = e->escorter_count(rules_state, true);
		const int32_t want = (static_cast<int32_t>(e->escorts_needed(rules_state))) - escorters;
		if ((turns < best_turns && want >= best_want) || (turns - 1 <= best_turns && want > best_want))
			best_turns = turns, best = e, best_want = want;
	}
	if (!best) return false;
	u->set_escortee(rules_state, best->id);
	if (!best->has_escorter(u->id)) return false;
	u->set_state(rules_state, 0);
	return true;
}

namespace civ3::units {

// The searches of a worker job's work that ai_work makes (unit_ai_work_order
// and its three): the city whose work it does is in `shared`, its own city
// (ai_city), else the nearest of its owner's on its landmass, which they find
// once and keep for the next search.
namespace {

City* shared_city(City** shared) { return (*shared); }
bool can(civ3::GameState& rules_state, Unit* u, int32_t job, int32_t x, int32_t y) {
	return civ3::player(rules_state, u->owner)->can_do_worker_job(rules_state, job, x, y, false);
}
// Whether its owner has the tech and resources of a job (3, a road; 4, a
// railroad) at (x, y).
bool may_build(civ3::GameState& rules_state, Unit* u, int32_t job, int32_t x, int32_t y) {
	const int32_t tech = rules_state.scenario.worker_jobs[job].required_tech;
	return civ3::player(rules_state, u->owner)->has_tech(rules_state, tech) &&
	       civ3::player(rules_state, u->owner)->has_resources_for_job(rules_state, job, x, y);
}
// Its job's state, after letting go of its escortee, for the city's work.
void work_for(civ3::GameState& rules_state, Unit* u, City* city, int32_t state) {
	u->ai_city = city->id;
	u->set_escortee(rules_state, -1);
	u->set_state(rules_state, state);
}
// The worker strategy's bit of the type's worker actions that builds a
// barricade.
bool barricades(civ3::GameState& rules_state, Unit* u) { return (civ3::scenario::unit_type(rules_state, u->type)->actions[biq::UnitType::worker_actions] & (1u << 16)) != 0; }
constexpr int32_t job_road = 3, job_railroad = 4, job_fortress = 2, job_barricade = 0xc;
bool connected(civ3::GameState& rules_state, City* city, int32_t x, int32_t y) {
	return static_cast<uint8_t>(rules_state.trade_net.tile_connected(rules_state, city, x, y)) != 0;
}

} // namespace

} // namespace civ3::units

// The city's tile to work, by its slot 0x40, where a path reaches it: but
// first an aqueduct's job (state 0x14) in a small city that cannot grow
// without one, where its owner lacks the tech flag 2 and no fresh water is
// near, and the city's slot 0x30's job (state 0x18), each where the unit
// keeps it. A tile of no city's area that is no pollution is worked only
// where slot 0x44 is at most the city's 0x138 and one (two for the
// capital). The offsets are locals 0x10 and 0xc below the entry esp.
bool civ3::Unit::ai_work_city_tile(civ3::GameState& rules_state, City** shared) {
	Unit* u = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	City* city = units::shared_city(shared);
	if (!city) return false;
	// Whether its orders are exact (status bit 4 clear), which the original
	// passes in the low byte of the status shifted.
	const uint32_t exact = ((u->status >> 4) & 0xFFFFFF00u) | (((u->status >> 4) & 1) ^ 1);
	const auto kept = [&] {
		return static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0;
	};
	if (!civ3::player(rules_state, u->owner)->knows_tech_with_flags(rules_state, 2u) && city->yields[City::food_surplus] <= 1 &&
	    city->requires_improvement_to_grow(rules_state) == -1 &&
	    !static_cast<uint8_t>(rules_state.scenario.map.near_fresh_water(int32_t{city->x}, int32_t{city->y}, true)) &&
	    (exact & 1)) {
		const int32_t was = u->ai_city;
		u->ai_city = city->id;
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x14);
		if (kept()) return true;
		u->ai_city = was;
	}
	if (static_cast<uint8_t>(city->has_polluted_tile(rules_state))) {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x18);
		if (kept()) {
			u->ai_city = -1;
			return true;
		}
	}
	const int32_t n = static_cast<int32_t>(city->best_worker_tile(rules_state, u, exact));
	if (n == 0) return false;
	map::neighbor_offset(n, dx, dy);
	Map* map = &rules_state.scenario.map;
	const int32_t wx = map->wrap_x(int32_t{city->x} + (*dx));
	const int32_t wy = map->wrap_y(int32_t{city->y} + (*dy));
	const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
	if (x >= map->width || y >= map->height) return false;
	Tile* t = map->tile_at(rules_state, wx, wy);
	if (t->city_area == -1 && !static_cast<uint8_t>(t->has_pollution_or_craters(0))) {
		const int32_t capital = civ3::player(rules_state, int32_t{city->owner})->capital;
		const int32_t worth = static_cast<int32_t>(city->tiles_without_jobs(rules_state, exact));
		if (worth > city->population.size + (city->id == capital ? 2 : 1)) return false;
	}
	if (u->x == x && u->y == y) {
		u->ai_city = city->id;
		u->set_escortee(rules_state, -1);
		const int32_t state = city->instruct_worker(rules_state, u->x, u->y, exact, nullptr);
		u->set_state(rules_state, state);
		return true;
	}
	if (rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 1u, static_cast<int32_t*>(nullptr)) <= 0)
		return false;
	units::work_for(rules_state, u, city, going_to);
	u->goto_x = x;
	u->goto_y = y;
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
bool civ3::Unit::ai_work_resource_route(civ3::GameState& rules_state, City** shared) {
	Unit* u = this;
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage;
	const int16_t land = map::tile_at(rules_state, u->x, u->y)->get_landmass();
	City* city = units::shared_city(shared);
	if (!city) return false;
	Map* map = &rules_state.scenario.map;
	civ3::TradeNet* net = &rules_state.trade_net;
	int32_t shortest = 9999, bx = -1, by = -1;
	for (int32_t n = 1;; ++n) {
		const int32_t side = city->culture_level * 2 + 1;
		if (n >= side * side) break;
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map->wrap_x(int32_t{city->x} + (*dx));
		const int32_t wy = map->wrap_y(int32_t{city->y} + (*dy));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (!map->in_bounds(x, y)) continue;
		if (map::tile_at(rules_state, x, y)->get_landmass() != land) continue;
		Tile* t = map->tile_at(rules_state, wx, wy);
		if ((static_cast<uint32_t>(t->get_territory()) & 0xFF) != static_cast<uint32_t>(u->owner)) continue;
		if (units::connected(rules_state, city, x, y)) continue;
		const int32_t r = map->tile_at(rules_state, wx, wy)->resource_visible_to(rules_state, u->owner);
		if (r == -1) continue;
		biq::Resource* good = &rules_state.scenario.resources[r];
		if (!good->is_tradable()) continue;
		if (city->has_resource(rules_state, r)) continue;
		if (civ3::player(rules_state, u->owner)->route_workers_to(rules_state, x, y) != 0) continue;
		if (net->set_unit_path(rules_state, int32_t{city->x}, int32_t{city->y}, x, y, u, u->owner, 0x21u, length) <= 0)
			continue;
		const int32_t len = (*length);
		if (len < shortest) shortest = len, bx = x, by = y;
	}
	if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return false;
	const int32_t cx = city->x, cy = city->y;
	if (!units::may_build(rules_state, u, units::job_road, cx, cy) && !units::may_build(rules_state, u, units::job_railroad, cx, cy)) return false;
	const auto build = [&](int32_t x, int32_t y, bool rail_by_target) {
		const bool rail = rail_by_target ? units::may_build(rules_state, u, units::job_railroad, bx, by) : units::may_build(rules_state, u, units::job_railroad, cx, cy);
		units::work_for(rules_state, u, city, rail ? 0x12 : 0x11);
		u->goto_x = x;
		u->goto_y = y;
		return true;
	};
	if (u->x == bx && u->y == by && (units::may_build(rules_state, u, units::job_road, bx, by) || units::may_build(rules_state, u, units::job_railroad, bx, by)) &&
	    net->set_unit_path(rules_state, u->x, u->y, cx, cy, u, u->owner, 0x41u, static_cast<int32_t*>(nullptr)) > 0)
		return build(cx, cy, true);
	if (units::connected(rules_state, city, u->x, u->y) &&
	    net->set_unit_path(rules_state, u->x, u->y, bx, by, u, u->owner, 0x41u, static_cast<int32_t*>(nullptr)) > 0)
		return build(bx, by, false);
	if (civ3::net::is_multiplayer()) return false;
	if (net->set_unit_path(rules_state, u->x, u->y, cx, cy, u, u->owner, 1u, static_cast<int32_t*>(nullptr)) <= 0) return false;
	units::work_for(rules_state, u, city, going_to);
	u->goto_x = cx;
	u->goto_y = cy;
	return true;
}

// A fortress (state 4) or barricade (0xe) on a chokepoint of its owner's
// territory on its landmass that its defenders (filter 3's kind 1) hold
// and no other worker is at: its own tile, else the cheapest by the path's
// length and the defenders there of filter 2's kind 0xc, which it heads
// for (state 0x10) without taking it on now (false). The path's length is
// a local 0x20 below the entry esp.
bool civ3::Unit::ai_work_fortress(civ3::GameState& rules_state, City** shared) {
	Unit* u = this;
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	Map* map = &rules_state.scenario.map;
	const int16_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	if (!units::shared_city(shared)) return false;
	int32_t cheapest = 9999, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const int32_t half = map->width >> 1;
		const int32_t ty = civ3::checked_div(i & 0xFFFF, half, "Unit::ai_work_fortress");
		const int32_t tx = (ty & 1) + (i & 0xFFFF) % half * 2;
		if (map->tile_at(rules_state, tx, ty)->get_landmass() != land) continue;
		Tile* t = map->tile_at(rules_state, tx, ty);
		if ((static_cast<uint32_t>(t->get_territory()) & 0xFF) != static_cast<uint32_t>(u->owner)) continue;
		if (!static_cast<uint8_t>(map->tile_at(rules_state, tx, ty)->is_chokepoint())) continue;
		const int32_t x = tx & 0xFFFF, y = ty & 0xFFFF;
		if (map::count_units_at(rules_state, x, y, 3u, 1, -1, -1) == 0) continue;
		const bool here = u->x == x && u->y == y;
		if (!here && civ3::player(rules_state, u->owner)->workers_at(rules_state, x, y) > 1) continue;
		if (!units::can(rules_state, u, units::job_fortress, x, y) && !(units::can(rules_state, u, units::job_barricade, x, y) && units::barricades(rules_state, u))) continue;
		if (here) {
			bx = x, by = y;
			break;
		}
		if (rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 1u, length) <= 0)
			continue;
		const int32_t len = (*length) + 1;
		const int32_t cost = (map::count_units_at(rules_state, x, y, 2u, 0xc, -1, -1) + 1) * len;
		if (cost < cheapest) cheapest = cost, bx = x, by = y;
	}
	if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return false;
	u->ai_city = -1;
	u->set_escortee(rules_state, -1);
	if (u->x == bx && u->y == by) {
		u->set_state(rules_state, units::can(rules_state, u, units::job_barricade, bx, by) && units::barricades(rules_state, u) ? 0xe : 4);
		return true;
	}
	u->set_state(rules_state, going_to);
	u->goto_x = bx;
	u->goto_y = by;
	return false;
}

// The work of a job's state (ai_work's): a fortress for 1, a road or
// railroad for 0x11 and 0x12 (the city's tile first), the city's tile for
// 0x14 and 0x16 to 0x18, none for the others. Without a city to work for,
// one of the AI's with cities takes none, and any other fortifies.
bool civ3::Unit::ai_work_order(civ3::GameState& rules_state, int32_t state, City** shared) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int16_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	if (!units::shared_city(shared)) {
		(*shared) = find_city(&rules_state.city_list, u->ai_city);
		if (!units::shared_city(shared)) {
			(*shared) =
			    civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, int32_t{land}, -1, -1, nullptr);
			if (!units::shared_city(shared)) {
				u->ai_city = -1;
				if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && civ3::player(rules_state, u->owner)->city_count > 0) return false;
				u->ai_city = -1;
				u->set_escortee(rules_state, -1);
				u->set_state(rules_state, Unit::fortified);
				return true;
			}
		}
	}
	switch (state) {
	case 1: return u->ai_work_fortress(rules_state, shared);
	case 0x11:
	case 0x12: return u->ai_work_city_tile(rules_state, shared) || u->ai_work_resource_route(rules_state, shared);
	case 0x14:
	case 0x16:
	case 0x17:
	case 0x18: return u->ai_work_city_tile(rules_state, shared);
	default: return false;
	}
}

// The worker jobs a unit of another strategy takes on as its type's worker
// actions allow: a fortress (bit 4, state 1), a road or railroad to a
// target (bits 2 and 3, states 0x11 and 0x12), irrigation and the changes
// of terrain (bits 6 to 8 and 10, state 0x14), each through the search of
// its work. Whether it took one. The searches share the original's local,
// 4 below the entry esp, 0 at first; the argument is unread.
bool civ3::Unit::ai_work(civ3::GameState& rules_state, uint32_t) {
	Unit* u = this;
	City* shared_storage{};
	auto&& shared = shared_storage;
	shared = nullptr;
	biq::UnitType* r = civ3::scenario::unit_type(rules_state, u->type);
	const auto work = [&](uint32_t state) {
		return u->ai_work_order(rules_state, static_cast<int32_t>(state), &shared);
	};
	if ((r->actions[2] & (1u << 4)) && work(1)) return true;
	if ((r->actions[2] & (1u << 2)) && work(0x11)) return true;
	if ((r->actions[2] & (1u << 3)) && work(0x12)) return true;
	return (r->actions[2] & (1u << 6 | 1u << 7 | 1u << 8 | 1u << 10)) && work(0x14);
}

namespace civ3::units {

// The unit lets go of its escortee and takes the state: whether it had its
// turn, by carrying out its orders or keeping them.
bool take_order_at(civ3::GameState& rules_state, Unit* u, int32_t state) {
	u->set_escortee(rules_state, -1);
	u->set_state(rules_state, state);
	return static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0;
}

} // namespace civ3::units

// The explorers' move function (strategy bit 3): a unit of special actions
// 14 or 28 moves to the best tile around it where it finds one; while its
// owner's count 0x1604 for its landmass is 0 it explores (state 0x1a), and
// else in a city disbands; a wounded unit heals (state 0x1b); else it does
// a worker's job, or waits (state 0x1d), or fortifies.
void civ3::Unit::ai_explore(civ3::GameState& rules_state) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int16_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 0x10004000u) &&
	    u->ai_seek_best_tile(rules_state))
		return;
	if (civ3::player(rules_state, u->owner)->unknown_1604[int32_t{land}] == 0) {
		if (units::take_order_at(rules_state, u, 0x1a)) return;
	} else if (map::city_at(rules_state, u->x, u->y)) {
		u->disband(rules_state);
		return;
	}
	if (u->damage > 0 && units::take_order_at(rules_state, u, 0x1b)) return;
	if (u->ai_work(rules_state, 3u)) return;
	if (!units::take_order_at(rules_state, u, 0x1d)) {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 1);
	}
}

namespace civ3::units {

// The unit fortifies, letting go of its escortee.
void fortify(civ3::GameState& rules_state, Unit* u) {
	u->set_escortee(rules_state, -1);
	u->set_state(rules_state, 1);
}

// A unit with no escorter that may move: where one is with it, it
// fortifies; else near an enemy (as far as ability 0x11 allows) it goes for
// cover (state 0x1c), or fortifies.
void guard_alone(civ3::GameState& rules_state, Unit* u, bool escorted) {
	if (escorted) return fortify(rules_state, u);
	const bool exposed = !u->has_ability(rules_state, 0x11);
	if (!static_cast<uint8_t>(civ3::player(rules_state, u->owner)->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), true, exposed, false, true, false, 0x31, static_cast<int32_t*>(nullptr))))
		return fortify(rules_state, u);
	if (!take_order_at(rules_state, u, 0x1c)) fortify(rules_state, u);
}

// The direction toward the nearest of the owner's cities on the landmass
// that `wanted` takes, by the path's length (the original's local at
// `length`), or -1 for none.
template <class Wanted>
int32_t toward_city(civ3::GameState& rules_state, Unit* u, int32_t land, int32_t* length, Wanted&& wanted) {
	Map* map = &rules_state.scenario.map;
	civ3::TradeNet* net = &rules_state.trade_net;
	int32_t nearest = 9999, bx = -1, by = -1;
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (!city || static_cast<uint32_t>(int32_t{city->owner}) != static_cast<uint32_t>(u->owner)) continue;
		if (map->tile_at(rules_state, city->x, city->y)->get_landmass() != land || !wanted(city)) continue;
		if (net->set_unit_path(rules_state, u->x, u->y, int32_t{city->x}, int32_t{city->y}, u, u->owner, 1u, length) > 0 &&
		    (*length) < nearest)
			nearest = (*length), bx = city->x, by = city->y;
	}
	if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return -1;
	return net->set_unit_path(rules_state, u->x, u->y, bx, by, u, u->owner, 0x101u, static_cast<int32_t*>(nullptr));
}

} // namespace civ3::units

// The kings' move function (strategy bit 19, the regicide games' kings): a
// king alone in a city stays; one with an escorter that may move follows
// the path it has, or waits for its escorters, or heads for its owner's
// nearest city of its landmass without a king (the path's length is the
// original's local, 4 below the entry esp), else waits (state 0x1d) or
// fortifies; one without stays or goes for cover (guard_alone). The
// escorters' answers are the original's locals 0x19 and 0x1a below the
// entry esp.
void civ3::Unit::ai_king(civ3::GameState& rules_state) {
	Unit* u = this;
	uint8_t any_storage{};
	uint8_t moving_storage{};
	int32_t result_storage{};
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	if (map::city_at(rules_state, u->x, u->y) &&
	    units::count_at(rules_state, u, 0x12u, -1, -1, -1) == 1)
		return units::fortify(rules_state, u);
	uint8_t* const any = &any_storage, *moving = &moving_storage;
	u->escorts_with_it(rules_state, any, moving);
	if (!(*moving)) return units::guard_alone(rules_state, u, (*any) != 0);
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	if (direction == 0) {
		if (u->ai_wait_for_escorts(rules_state)) return;
		direction = units::toward_city(rules_state, u, land, &result_storage, [&](City* city) {
			return map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, 0x12u, -1, -1, -1) == 0;
		});
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}
	if (!units::take_order_at(rules_state, u, 0x1d)) units::fortify(rules_state, u);
}

void civ3::Unit::ai_move_leader(civ3::GameState& rules_state) {
	Unit* u = this;
	uint8_t any_storage{};
	uint8_t moving_storage{};
	int32_t result_storage{};
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	Player* owner = civ3::player(rules_state, u->owner);
	if (owner->cities_on_landmass[land] == 0) return u->disband(rules_state);
	const auto wanted = [&](City* city) {
		u->can_hurry_production(rules_state, city, false);
		return true;
	};
	if (City* city = map::city_at(rules_state, u->x, u->y); city && wanted(city))
		return u->hurry_production(rules_state);
	uint8_t* const any = &any_storage, *moving = &moving_storage;
	u->escorts_with_it(rules_state, any, moving);
	if (!(*moving)) return units::guard_alone(rules_state, u, (*any) != 0);
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	if (direction == 0) {
		if (u->ai_wait_for_escorts(rules_state)) return;
		direction = units::toward_city(rules_state, u, land, &result_storage, wanted);
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}
	if (City* city = map::city_at(rules_state, u->x, u->y); city) {
		if (map->continents[land].tile_count >= 0x4b &&
		    owner->rivals_on_landmass(rules_state, int32_t{land}) > 0 &&
		    u->ai_can_form_army(rules_state)) {
			u->form_army(rules_state);
			return;
		}
		if (u->ai_can_start_science_age(rules_state))
			return u->start_science_age(rules_state);
		if (city->shields == 0) {
			u->can_hurry_production(rules_state, city, false);
			return u->hurry_production(rules_state);
		}
	}
	if (!units::take_order_at(rules_state, u, 0x1d)) units::fortify(rules_state, u);
}

void civ3::Unit::ai_move_artillery(civ3::GameState& rules_state) {
	Unit* u = this;
	uint8_t any_storage{};
	uint8_t moving_storage{};
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	const auto tiles = [&] {
		const int32_t side = civ3::scenario::unit_type(rules_state, u->type)->bombard_range * 2 + 1;
		return side * side;
	};
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; };
	int32_t ty_storage{};
	int32_t tx_storage{};
	int32_t tx = tx_storage, ty = ty_storage;
	if (!(u->status & 4) || u->has_ability(rules_state, 2)) {
		int32_t best = 0;
		tx = ty = -1;
		for (int32_t n = 1; n < tiles(); ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map->wrap_x(u->x + (*dx));
			const int32_t y = map->wrap_y((*dy) + u->y);
			if (!inside(x, y)) continue;
			const int32_t value = u->ai_bombard_value(rules_state, x, y, 1u);
			if (value > best) best = value, tx = x, ty = y;
		}
	}
	const auto bombard_or_fortify = [&] {
		if (!inside(tx, ty)) return units::fortify(rules_state, u);
		u->set_escortee(rules_state, -1);
		u->bombard(rules_state, tx, ty);
	};
	if (City* city = map::city_at(rules_state, u->x, u->y); city) {
		const auto artillery = units::count_at(rules_state, u, 2u, 2, -1, -1);
		if (artillery <= static_cast<int32_t>(city->is_metropolis(rules_state))) {
			u->release_escorters(rules_state);
			return bombard_or_fortify();
		}
	}
	uint8_t* const any = &any_storage, *moving = &moving_storage;
	u->escorts_with_it(rules_state, any, moving);
	if (!(*moving)) {
		if (!(*any)) {
			const bool exposed = !u->has_ability(rules_state, 0x11);
			if (static_cast<uint8_t>(civ3::player(rules_state, u->owner)->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), true, exposed, false, true, false, 0x31, static_cast<int32_t*>(nullptr))) &&
			    units::take_order_at(rules_state, u, 0x1c))
				return;
		}
		return bombard_or_fortify();
	}
	if (inside(tx, ty)) return bombard_or_fortify();
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	if (direction == 0) {
		if (u->ai_wait_for_escorts(rules_state)) return;
		direction = -1;
		City* home{static_cast<City*>(rules_state.city_list.object(civ3::player(rules_state, u->owner)->unknown_1608[land]))};
		if (home) {
			int32_t length_storage{};
			int32_t* const length = &length_storage;
			civ3::TradeNet* net = &rules_state.trade_net;
			int32_t nearest = 9999, bx = -1, by = -1;
			for (int32_t n = 1; n < tiles(); ++n) {
				map::neighbor_offset(n, dx, dy);
				const int32_t x = map->wrap_x(home->x + (*dx));
				const int32_t y = map->wrap_y(home->y + (*dy));
				if (!inside(x, y) || map->tile_at(rules_state, x, y)->get_landmass() != land) continue;
				if (u->x == x && u->y == y) return units::fortify(rules_state, u);
				if (net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 0x201u, length) > 0 &&
				    (*length) < nearest)
					nearest = (*length), bx = x, by = y;
			}
			if (inside(bx, by))
				direction = net->set_unit_path(rules_state, u->x, u->y, bx, by, u, u->owner, 0x301u, static_cast<int32_t*>(nullptr));
		}
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}
	if (u->ai_work(rules_state, 2u)) return;
	if (!units::take_order_at(rules_state, u, 0x1d)) units::fortify(rules_state, u);
}

void civ3::Unit::ai_barbarian(civ3::GameState& rules_state) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage;
	civ3::TradeNet* net = &rules_state.trade_net;
	if (u->attack_strength(rules_state) == 0 || u->defence_strength(rules_state) == 0) return units::fortify(rules_state, u);
	const int32_t kind = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
	if (kind != 0 && kind != 1) return units::fortify(rules_state, u);
	if ((u->status & 4) && !u->has_ability(rules_state, 2)) return units::fortify(rules_state, u);
	const auto near = [&](int32_t n, bool y_from_dx) {
		map::neighbor_offset(n, dx, dy);
		const int32_t x = map->wrap_x(u->x + (*dx));
		const int32_t y = map->wrap_y((*(y_from_dx ? dx : dy)) + u->y);
		return std::pair{x & 0xFFFF, y & 0xFFFF};
	};
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; };
	const auto on_land = [&](int32_t x, int32_t y) {
		return x < map->width && y < map->height && map->tile_at(rules_state, x, y)->get_landmass() == land;
	};
	const auto enemy_at = [&](int32_t x, int32_t y) {
		const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
		return holder != -1 && civ3::player(rules_state, u->owner)->at_war[holder] != 0;
	};
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, out);
	};
	const auto go = [&](int32_t direction, uint32_t flag) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, static_cast<uint8_t>(flag) != 0);
	};
	// The nearest enemy tile among the 168 around it, by the path's length.
	const auto nearest_enemy = [&](bool doubling) {
		int32_t nearest = 9999, bx = -1, by = -1;
		for (int32_t n = 1; n < 0xa9; ++n) {
			const auto [x, y] = near(n, doubling);
			if (!on_land(x, y) || !enemy_at(x, y) || path(x, y, 0x81u, length) <= 0) continue;
			if (doubling && !map->tile_at(rules_state, x, y)->has_city())
				(*length) = (*length) * 2;
			if ((*length) < nearest) nearest = (*length), bx = x, by = y;
		}
		return inside(bx, by) ? path(bx, by, 0x181u, static_cast<int32_t*>(nullptr)) : -1;
	};

	if (kind == 0 && static_cast<uint8_t>(civ3::map::tile_at(rules_state, u->x, u->y)->has_camp(0))) {
		const int32_t basic = rules_state.scenario.rules.basic_barbarian;
		const auto guards = static_cast<int32_t>(
		    u->type == basic ? units::count_at(rules_state, u, 1u, basic, -1, -1)
		                      : units::count_at(rules_state, u, 6u, -1, 0, -1));
		if (guards == 1) return units::fortify(rules_state, u);
	}
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	if (direction == 0 && kind == 0) {
		for (int32_t n = 1; n < 0x19; ++n) {
			const auto [x, y] = near(n, false);
			if (!on_land(x, y) || !enemy_at(x, y)) continue;
			if (rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y) != 0x400)
				continue;
			if (path(x, y, 0x81u, length) <= 0) continue;
			const int32_t len = (*length);
			if (len > 0 && units::path_turns(rules_state, u, len, "unit_ai_barbarian") > 1) continue;
			direction = inside(x, y) ? path(x, y, 0x181u, static_cast<int32_t*>(nullptr)) : 0;
			break;
		}
		if (direction == 0) direction = u->ai_seek_city(rules_state, 0u, 1);
		if (direction == 0) direction = u->seek_colony(rules_state, 0u, 2);
		if (direction == 0) {
			if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 8) && u->can_pillage(rules_state, int32_t{u->x}, int32_t{u->y}) &&
			    u->ai_pillage_value(rules_state, int32_t{u->x}, int32_t{u->y}) > 0) {
				u->set_escortee(rules_state, -1);
				u->attack_tile(rules_state, u->x, u->y, false);
				return;
			}
			if (u->damage > 0 && units::take_order_at(rules_state, u, 0x1b)) return;
			direction = nearest_enemy(true);
		}
	} else if (direction == 0) {
		if (civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 && !u->has_ability(rules_state, 3)) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1;; ++n) {
				const int32_t side = civ3::scenario::unit_type(rules_state, u->type)->bombard_range * 2 + 1;
				if (n >= side * side) break;
				const auto [x, y] = near(n, false);
				if (x >= map->width || y >= map->height) continue;
				const int32_t value = u->ai_bombard_value(rules_state, x, y, 1u);
				if (value > best) best = value, bx = x, by = y;
			}
			if (inside(bx, by)) {
				u->set_escortee(rules_state, -1);
				u->bombard(rules_state, bx, by);
				return;
			}
		}
		direction = nearest_enemy(false);
	}
	if (direction > 0) return go(direction, 0);

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		const auto [x, y] = near(n, false);
		if (!on_land(x, y) || (x == u->previous_x && y == u->previous_y)) continue;
		int32_t score = rules_state.game.random.draw(0x100) & 0xFFFF;
		if (kind == 1) {
			civ3::map::nearest_city(rules_state, x, y, -1, -1, -1, -1, nullptr);
			score = score + rules_state.nearest_city_steps * 16;
		}
		if (score > best && path(x, y, 0x81u, static_cast<int32_t*>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by) && rules_state.game.ai_patrol && ((static_cast<uint32_t>(u->id) ^ ~static_cast<uint32_t>(rules_state.game.turn)) & 1)) {
		direction = path(bx, by, 0x81u, static_cast<int32_t*>(nullptr));
		if (direction > 0) return go(direction, 1);
	}
	units::fortify(rules_state, u);
}

namespace civ3::units {

// The dword that has_city leaves in eax, which a caller passes on whole:
// its answer in al over the rest of get_city's eax.
uint32_t city_dword(Tile* t) {
	const uint32_t city = t->get_city();
	return (city & 0xFFFFFF00u) | ((city & 0xFFFF) != 0xFFFF ? 1u : 0u);
}

// In a flag game (flags 0x24000) the unit rescues the captives it may and
// takes one it carries home (to the capital, or in Reverse Capture the Flag
// to the flag's place): whether that had its turn.
bool bring_captive(civ3::GameState& rules_state, Unit* u) {
	if (!(rules_state.game.flags & 0x24000)) return false;
	if (u->can_rescue_captive(rules_state)) u->rescue_captive(rules_state);
	if (u->captive_race == -1) return false;
	return (rules_state.game.flags & 0x20000) ? u->ai_take_captive_home(rules_state) : u->ai_go_to_capital(rules_state);
}

// The flags' places a unit guards: a unit of filter 0x12 in a regicide game
// (0x1800), a victory location (0x2000), filter 0x13 in a flag game.
bool flag_place(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	const uint32_t flags = rules_state.game.flags;
	if ((flags & 0x1800) && map::count_units_at(rules_state, x, y, 0x12u, u->owner, -1, -1) > 0) return true;
	if ((rules_state.game.flags & 0x2000) && static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_victory_location()))
		return true;
	return (rules_state.game.flags & 0x24000) && map::count_units_at(rules_state, x, y, 0x13u, u->owner, -1, -1) > 0;
}

// An unguarded tile's worth for an attack: a quarter, a half where a
// military unit holds it, as it is where a unit of combat stands.
int32_t unguarded(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y, int32_t value) {
	if (map::combat_occupier_at(rules_state, x, y, u->owner, true) != -1) return value;
	return civ3::map::military_owner_at(rules_state, x, y, u->owner, true) == -1 ? value / 4
	                                                                                                                   : value / 2;
}

// The attack of the land units: the tile of the 288 around the unit on its
// landmass held by an enemy whose battle's odds (Fighter_eval_tile_
// vulnerability) are best, plus 0x40 for a building and 0x80 each for a
// city and a flags' place, at least 0x200 and eight times its owner's
// civilization's aggression, an unguarded tile counting a quarter or a
// half, within a turn or next to its owner's territory, the soonest
// reached of equals: the direction toward it (path flags 0x181), or 0.
int32_t attack_target(civ3::GameState& rules_state, Unit* u, int32_t land, int32_t* dx, int32_t* dy, int32_t* length, const char* fn) {
	Map* map = &rules_state.scenario.map;
	civ3::TradeNet* net = &rules_state.trade_net;
	const auto tile_at = [&](int32_t x, int32_t y) { return map->tile_at(rules_state, x, y); };
	int32_t best = 0, fewest = 9999, bx = -1, by = -1;
	for (int32_t n = 1; n < 0x121; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map->wrap_x(u->x + (*dx));
		const int32_t wy = map->wrap_y((*dy) + u->y);
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map->width || y >= map->height || tile_at(x, y)->get_landmass() != land) continue;
		const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
		if (holder == -1) continue;
		if (!u->is_enemy_of_player(rules_state, holder, city_dword(tile_at(x, y))))
			continue;
		int32_t value = rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y);
		if (static_cast<uint8_t>(tile_at(x, y)->has_building())) value = value + 0x40;
		bool held = false;
		if (tile_at(x, y)->has_city()) held = true, value = value + 0x80;
		if (flag_place(rules_state, u, x, y)) held = true, value = value + 0x80;
		biq::Civilization* civ =
		    &rules_state.scenario.civilizations[civ3::player(rules_state, u->owner)->race];
		const auto aggression = static_cast<int32_t>(civ->effective_aggression(rules_state));
		if (value < aggression * 8 + 0x200) continue;
		if (!held) value = unguarded(rules_state, u, x, y, value);
		if (value <= best) continue;
		if (net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 0x81u, length) <= 0) continue;
		const int32_t len = (*length);
		int32_t turns = 0;
		if (len > 0) {
			turns = path_turns(rules_state, u, len, fn);
			if (turns > 1 && !static_cast<uint8_t>(rules_state.scenario.map.territory_near(rules_state, x, y, u->owner)))
				continue;
		}
		if (turns <= fewest) fewest = turns, best = value, bx = x, by = y;
	}
	if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return 0;
	return net->set_unit_path(rules_state, u->x, u->y, bx, by, u, u->owner, 0x181u, static_cast<int32_t*>(nullptr));
}

} // namespace civ3::units

void civ3::Unit::ai_army(civ3::GameState& rules_state) {
	Unit* u = this;
	// What the search gives where it had the unit's turn itself.
	constexpr int32_t had_turn = INT32_MAX;
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t far_length_storage{};
	int32_t near_length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *near_length = &near_length_storage, *far_length = &far_length_storage;
	civ3::TradeNet* net = &rules_state.trade_net;
	const auto flags = [&] { return rules_state.game.flags; };
	const auto tile_at = [&](int32_t x, int32_t y) { return map->tile_at(rules_state, x, y); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, how, out);
	};
	const auto wait = [&] {
		if (!units::take_order_at(rules_state, u, 0x1d)) units::fortify(rules_state, u);
	};
	const auto odds = [&](int32_t x, int32_t y) {
		return rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y);
	};
	const auto lost_third = [&] { return civ3::checked_div(u->max_hit_points(rules_state), 3, "Unit::ai_army"); };

	if (units::bring_captive(rules_state, u)) return;
	const auto room = [&] {
		const auto capacity = u->capacity(rules_state);
		return capacity - u->carried_count(rules_state);
	};
	if (room() >= 0 && room() > 0) return wait();
	if ((u->status & 4) && !u->has_ability(rules_state, 2)) return wait();
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		Tile* here = tile_at(u->x, u->y);
		if (here->has_city() ||
		    ((flags() & 0x2000) && static_cast<uint8_t>(tile_at(u->x, u->y)->has_victory_location()))) {
			const auto at = [&](int32_t kind) {
				return units::count_at(rules_state, u, 3u, kind, -1, -1);
			};
			const int32_t defenders = at(1), artillery = at(4), attackers = at(0);
			if (artillery + defenders * 2 + attackers <= 2) return units::fortify(rules_state, u), had_turn;
		}
		if (int32_t d = u->ai_seek_city(rules_state, 0u, 1)) return d;
		if (flags() & 0x2000)
			if (int32_t d = u->ai_seek_victory_location(rules_state, 0u, 1)) return d;
		if (int32_t d = u->seek_colony(rules_state, 0u, 1)) return d;
		if (u->damage > lost_third() && units::take_order_at(rules_state, u, 0x1b)) return had_turn;

		if (int32_t d = units::attack_target(rules_state, u, land, dx, dy, near_length, "unit_ai_army")) return d;
		if (u->damage >= lost_third() && units::take_order_at(rules_state, u, 0x1b)) return had_turn;
		if (City* home{static_cast<City*>(rules_state.city_list.object(civ3::player(rules_state, u->owner)->unknown_1608[land]))}; home)
			if (int32_t d = path(home->x, home->y, 0x181u, static_cast<int32_t*>(nullptr))) return d;
		if (u->damage > 0 && units::take_order_at(rules_state, u, 0x1b)) return had_turn;

		int32_t best = 0, fewest = 9999, bx = -1, by = -1;
		for (int32_t i = 0; i < (map->tile_count & 0xFFFF); ++i) {
			const int32_t half = map->width >> 1;
			const int32_t row = civ3::checked_div(i & 0xFFFF, half, "Unit::ai_army");
			const int32_t column = (row & 1) + (i & 0xFFFF) % half * 2;
			if (tile_at(column, row)->get_landmass() != land) continue;
			const int32_t x = column & 0xFFFF, y = row & 0xFFFF;
			const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
			if (holder == -1 || holder == 0) continue;
			if (!static_cast<uint8_t>(u->is_enemy_of_player(rules_state, holder, true))) continue;
			int32_t value = odds(x, y) / 64;
			if (static_cast<uint8_t>(tile_at(column, row)->has_building())) value = value + 1;
			const bool city = tile_at(column, row)->has_city();
			if (city) value = value + 2;
			if (units::flag_place(rules_state, u, x, y)) value = value + 2;
			else if (!city) value = units::unguarded(rules_state, u, x, y, value);
			if (value <= 0 || value < best || path(x, y, 0x81u, far_length) <= 0) continue;
			if ((*far_length) < fewest) fewest = (*far_length), best = value, bx = x, by = y;
		}
		if (inside(bx, by))
			if (int32_t d = path(bx, by, 0x181u, static_cast<int32_t*>(nullptr))) return d;

		if (tile_at(u->x, u->y)->has_city())
			if (Unit* transport = u->find_transport(rules_state, int32_t{u->x}, int32_t{u->y})) {
				u->set_escortee(rules_state, -1);
				u->load(rules_state, transport);
				return had_turn;
			}
		Unit* carrier = nullptr;
		fewest = 9999;
		IdList* cities = &rules_state.city_list;
		for (int32_t i = 0; i <= cities->last; ++i) {
			City* city = find_city(cities, i);
			if (!city || static_cast<uint32_t>(int32_t{city->owner}) != static_cast<uint32_t>(u->owner) || tile_at(city->x, city->y)->get_landmass() != land) continue;
			Unit* transport = u->find_transport(rules_state, int32_t{city->x}, int32_t{city->y});
			if (!transport || path(transport->x, transport->y, 0x21u, near_length) <= 0) continue;
			const int32_t length = (*near_length);
			const int32_t turns = length < 1 ? 0 : units::path_turns(rules_state, u, length, "unit_ai_army");
			if (turns <= fewest) fewest = turns, carrier = transport;
		}
		if (carrier) {
			Unit* transport = carrier;
			return path(transport->x, transport->y, 0x121u, static_cast<int32_t*>(nullptr));
		}
		return 0;
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map->wrap_x(u->x + (*dx));
		const int32_t wy = map->wrap_y(u->y + (*dy));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map->width || y >= map->height || tile_at(x, y)->get_landmass() != land) continue;
		const auto hut = [&] { return static_cast<uint8_t>(tile_at(x, y)->has_goody_hut(0)) != 0; };
		if ((static_cast<uint8_t>(tile_at(x, y)->get_territory()) != static_cast<uint32_t>(u->owner) && !hut()) ||
		    (x == u->previous_x && y == u->previous_y))
			continue;
		int32_t score = rules_state.game.random.draw(0x100) & 0xFFFF;
		if (hut()) score = score + 0x100;
		if (score > best && path(x, y, 0x81u, static_cast<int32_t*>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by)) {
		if (!rules_state.game.ai_patrol || !((static_cast<uint32_t>(u->id) ^ ~static_cast<uint32_t>(rules_state.game.turn)) & 1)) return units::fortify(rules_state, u);
		direction = path(bx, by, 0x81u, static_cast<int32_t*>(nullptr));
		if (direction > 0) {
			u->set_escortee(rules_state, -1);
			u->step(rules_state, direction, true);
			return;
		}
	}
	wait();
}

void civ3::Unit::ai_defence(civ3::GameState& rules_state) {
	Unit* u = this;
	constexpr int32_t had_turn = INT32_MAX;
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t near_length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t length_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *near_length = &near_length_storage, *length = &length_storage;
	civ3::TradeNet* net = &rules_state.trade_net;
	Player* owner = civ3::player(rules_state, u->owner);
	const auto flags = [&] { return rules_state.game.flags; };
	const auto tile_at = [&](int32_t x, int32_t y) { return map->tile_at(rules_state, x, y); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, how, out);
	};
	const auto at = [&](int32_t x, int32_t y) { return u->x == x && u->y == y; };
	const auto wait = [&] {
		if (!units::take_order_at(rules_state, u, 0x1d)) units::fortify(rules_state, u);
	};
	const auto defenders_here = [&] {
		return units::count_at(rules_state, u, 3u, 1, -1, -1);
	};
	const auto defenders_at = [&](int32_t x, int32_t y) { return map::count_units_at(rules_state, x, y, 3u, 1, -1, -1); };
	const auto escort = [&](int32_t s, uint32_t slower, uint32_t away) {
		return u->seek_escortee(rules_state, s, slower, away, 0u);
	};
	const auto here = [&] { return tile_at(u->x, u->y); };
	// The player's own or no one's territory, or an enemy's.
	const auto not_rival = [&](uint32_t t) {
		return t == 0 || t == static_cast<uint32_t>(u->owner) || static_cast<uint8_t>(u->is_enemy_of_player(rules_state, static_cast<int32_t>(t), false));
	};
	// The nearest of the places `places` offers by the path's length: their
	// direction (path flags 0x101), 0 for none, or with `stays` had_turn
	// where the unit stands on one, which it keeps.
	const auto nearest = [&](bool stays, auto&& places) -> int32_t {
		int32_t fewest = 9999, bx = -1, by = -1;
		bool kept = false;
		places([&](int32_t x, int32_t y) {
			if (stays && at(x, y)) return kept = true, false;
			if (path(x, y, 1u, length) > 0 && (*length) < fewest)
				fewest = (*length), bx = x, by = y;
			return true;
		});
		if (kept) return units::fortify(rules_state, u), had_turn;
		return inside(bx, by) ? path(bx, by, 0x101u, static_cast<int32_t*>(nullptr)) : 0;
	};
	// The map buildings of a list on the landmass that `wanted` takes (the
	// owner's, but for the victory locations), nearest first as above.
	const auto nearest_building = [&](bool stays, IdList* items, auto&& wanted) {
		return nearest(stays, [&](auto&& visit) {
			for (int32_t i = 0; i <= items->last; ++i) {
				civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(items->object(i))};
				if (!b || (items != &rules_state.victory_location_list && static_cast<uint32_t>(b->owner) != static_cast<uint32_t>(u->owner))) continue;
				const int32_t x = b->x, y = b->y;
				if (tile_at(x, y)->get_landmass() != land || !wanted(x, y)) continue;
				if (!visit(x, y)) return;
			}
		});
	};
	// The players' cities on the landmass of their lists (count 0x1608), of
	// players 1 to 31 in the game, that are the unit's owner's.
	const auto list_cities = [&](auto&& visit) {
		for (int32_t k = 1; k < 32; ++k) {
			Player* p = civ3::player(rules_state, k);
			if (!(rules_state.game.player_bits & civ3::bit(p->id))) continue;
			City* city{static_cast<City*>(rules_state.city_list.object(p->unknown_1608[land]))};
			if (!city || static_cast<uint32_t>(int32_t{city->owner}) != static_cast<uint32_t>(u->owner)) continue;
			if (!visit(city)) return;
		}
	};
	// The map's tiles of the landmass, in order.
	const auto map_tiles = [&](auto&& visit) {
		for (int32_t i = 0; i < (map->tile_count & 0xFFFF); ++i) {
			const int32_t half = map->width >> 1;
			const int32_t row = civ3::checked_div(i & 0xFFFF, half, "Unit::ai_defence");
			const int32_t column = (row & 1) + (i & 0xFFFF) % half * 2;
			if (tile_at(column, row)->get_landmass() != land) continue;
			visit(column & 0xFFFF, row & 0xFFFF, column, row);
		}
	};

	if (units::bring_captive(rules_state, u)) return;
	if ((u->status & 4) && !u->has_ability(rules_state, 2)) return wait();
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		if ((flags() & 0x2000) && static_cast<uint8_t>(here()->has_victory_location()) && defenders_here() <= 2)
			return units::fortify(rules_state, u), had_turn;
		if (City* city = map::city_at(rules_state, u->x, u->y); city) {
			const bool capital = city->id == civ3::player(rules_state, int32_t{city->owner})->capital;
			if (!(owner->unknown_1600[land] & 1) &&
			    (!capital || civ3::player(rules_state, u->owner)->city_count <= 2)) {
				if (defenders_here() <= 1) return units::fortify(rules_state, u), had_turn;
			} else if (city->keeps_defender(rules_state, u->type)) {
				return units::fortify(rules_state, u), had_turn;
			}
		}
		if ((flags() & 0x1800) && escort(0x13, 0, 0)) return had_turn;
		if ((flags() & 0x24000) && escort(0x12, 0, 0)) return had_turn;
		if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 0x10004000u) &&
		    u->ai_seek_best_tile(rules_state))
			return had_turn;
		if (escort(0xe, 0, 0) || escort(4, 1, 0) || escort(0xd, 0, 0)) return had_turn;
		City* city = map::city_at(rules_state, u->x, u->y);
		if (city && city->keeps_defender(rules_state, u->type))
			return units::fortify(rules_state, u), had_turn;
		if (here()->has_colony() && defenders_here() <= 1 &&
		    here()->connected_city[u->owner] != -1)
			return units::fortify(rules_state, u), had_turn;
		if (static_cast<uint8_t>(here()->has_airfield(0)) && defenders_here() <= 2)
			return units::fortify(rules_state, u), had_turn;
		if (static_cast<uint8_t>(here()->has_radar(0)) && defenders_here() <= 1)
			return units::fortify(rules_state, u), had_turn;
		if (static_cast<uint8_t>(here()->is_chokepoint()) &&
		    not_rival(static_cast<uint8_t>(here()->get_territory())) && defenders_here() <= 1)
			return units::fortify(rules_state, u), had_turn;
		if (u->ai_board_here(rules_state)) return had_turn;
		if (city) {
			const auto board = [&](Unit* transport) {
				u->set_escortee(rules_state, -1);
				u->load(rules_state, transport);
			};
			if (Unit* transport = u->find_transport(rules_state, int32_t{u->x}, int32_t{u->y}))
				return board(transport), had_turn;
			if (u->damage > 0) return units::fortify(rules_state, u), had_turn;
			if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 4) && u->can_airlift(rules_state)) {
				int32_t fewest = 9999, nearest_d = 9999, bx = -1, by = -1;
				list_cities([&](City* to) {
					if (to->count_improvements_with_flag(rules_state, 0x40000) <= 0) return true;
					if (at(to->x, to->y)) return bx = to->x, by = to->y, false;
					const int32_t d = map->distance(u->x, u->y, int32_t{to->x}, int32_t{to->y});
					const int32_t n = map::count_units_at(rules_state, int32_t{to->x}, int32_t{to->y}, 6u, -1, 0, -1);
					if (n < fewest || (n == fewest && d < nearest_d)) fewest = n, nearest_d = d, bx = to->x, by = to->y;
					return true;
				});
				if (inside(bx, by) && !at(bx, by)) {
					u->set_escortee(rules_state, -1);
					u->airlift(rules_state, bx, by);
					return had_turn;
				}
			}
			if (Unit* carrier = u->ai_find_carrier(rules_state, u->x, u->y))
				return board(carrier), had_turn;
		}
		if (int32_t d = u->ai_seek_city(rules_state, 1u, 3)) return d;
		if (flags() & 0x2000)
			if (int32_t d = u->ai_seek_victory_location(rules_state, 1u, 3)) return d;
		if (int32_t d = u->seek_colony(rules_state, 1u, 3)) return d;
		if (int32_t d = u->ai_seek_airbase(rules_state, 3)) return d;
		if (int32_t d = u->ai_seek_radar_tower(rules_state, 3)) return d;
		if (escort(2, 0, 1)) return had_turn;
		if (int32_t d = units::attack_target(rules_state, u, land, dx, dy, near_length, "unit_ai_defence")) return d;
		if (u->damage > 0 && units::take_order_at(rules_state, u, 0x1b)) return had_turn;
		if ((owner->unknown_1600[land] & 2) &&
		    owner->units_in_state_on(rules_state, 0x1e, int32_t{land}) < 2 &&
		    units::take_order_at(rules_state, u, 0x1e))
			return had_turn;
		if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 8) && u->can_pillage(rules_state, int32_t{u->x}, int32_t{u->y}) &&
		    u->ai_pillage_value(rules_state, int32_t{u->x}, int32_t{u->y}) > 0) {
			u->set_escortee(rules_state, -1);
			u->attack_tile(rules_state, u->x, u->y, false);
			return had_turn;
		}
		{
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1; n < 9; ++n) {
				map::neighbor_offset(n, dx, dy);
				const int32_t wx = map->wrap_x(u->x + (*dx));
				const int32_t wy = map->wrap_y((*dy) + u->y);
				const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
				if (x >= map->width || y >= map->height || tile_at(x, y)->get_landmass() != land) continue;
				const int32_t worth = u->ai_pillage_value(rules_state, x, y);
				if (worth == 0) continue;
				const int32_t value = worth + (rules_state.game.random.draw(0x80) & 0xFFFF);
				if (value > best && path(x, y, 1u, static_cast<int32_t*>(nullptr)) > 0) best = value, bx = x, by = y;
			}
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, static_cast<int32_t*>(nullptr))) return d;
		}
		if (flags() & 0x2000) {
			const int32_t d = nearest_building(true, &rules_state.victory_location_list, [&](int32_t x, int32_t y) {
				const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
				return holder == -1 || (holder == u->owner && defenders_at(x, y) <= 1);
			});
			if (d) return d;
		}
		if (int32_t d = nearest(true, [&](auto&& visit) {
			    IdList* cities = &rules_state.city_list;
			    for (int32_t i = 0; i <= cities->last; ++i) {
				    City* to = find_city(cities, i);
				    if (!to || static_cast<uint32_t>(int32_t{to->owner}) != static_cast<uint32_t>(u->owner) || tile_at(to->x, to->y)->get_landmass() != land) continue;
				    const int32_t defenders = defenders_at(to->x, to->y);
				    if (defenders >= static_cast<int32_t>(to->defenders_wanted(rules_state))) continue;
				    if (!visit(int32_t{to->x}, int32_t{to->y})) return;
			    }
		    }))
			return d;
		{
			int32_t fewest = 9999;
			Unit* army = nullptr;
			IdList* units = &rules_state.unit_list;
			for (int32_t i = 0; i <= units->last; ++i) {
				Unit* a = find_unit(units, i);
				if (!a || a->owner != u->owner || tile_at(a->x, a->y)->get_landmass() != land) continue;
				if (!a->has_ability(rules_state, biq::UnitType::army) || !a->can_load(rules_state, u) ||
				    !static_cast<uint8_t>(a->takes_aboard(rules_state, u)))
					continue;
				if (path(a->x, a->y, 1u, length) > 0 && (*length) < fewest)
					fewest = (*length), army = a;
			}
			if (army) {
				Unit* a = army;
				if (int32_t d = path(a->x, a->y, 0x101u, static_cast<int32_t*>(nullptr))) return d;
			}
		}
		const auto colony_open = [&](int32_t x, int32_t y) {
			return defenders_at(x, y) == 0 && tile_at(x, y)->connected_city[u->owner] != -1;
		};
		if (int32_t d = nearest_building(false, &rules_state.colony_list, colony_open)) return d;
		if (int32_t d = nearest_building(false, &rules_state.airbase_list, [&](int32_t x, int32_t y) { return defenders_at(x, y) < 2; })) return d;
		if (int32_t d = nearest_building(false, &rules_state.radar_tower_list, [&](int32_t x, int32_t y) { return defenders_at(x, y) == 0; })) return d;
		{
			int32_t fewest = 9999, bx = -1, by = -1;
			map_tiles([&](int32_t x, int32_t y, int32_t column, int32_t row) {
				if (!static_cast<uint8_t>(tile_at(column, row)->is_chokepoint())) return;
				if (!not_rival(static_cast<uint8_t>(tile_at(column, row)->get_territory()))) return;
				if (map::count_units_at(rules_state, x, y, 3u, 1, u->owner, -1) != 0) return;
				if (path(x, y, 1u, length) > 0 && (*length) < fewest)
					fewest = (*length), bx = x, by = y;
			});
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, static_cast<int32_t*>(nullptr))) return d;
		}
		if (u->ai_work(rules_state, 1u)) return had_turn;
		if (!(owner->unknown_1600[land] & 3) && owner->unknown_1604[land] == 0) {
			const auto exploring = owner->units_in_state_on(rules_state, 0x1a, int32_t{land});
			const int32_t wars = owner->war_count(rules_state, true);
			if (exploring < 2 - (wars != 0 ? 1 : 0) && units::take_order_at(rules_state, u, 0x1a)) return had_turn;
		}
		if (escort(0, 1, 0)) return had_turn;
		{
			int32_t fewest = 9999, bx = -1, by = -1;
			map_tiles([&](int32_t x, int32_t y, int32_t, int32_t) {
				if (u->ai_pillage_value(rules_state, x, y) <= 0) return;
				if (path(x, y, 1u, length) > 0 && (*length) < fewest)
					fewest = (*length), bx = x, by = y;
			});
			if (inside(bx, by))
				if (int32_t d = path(bx, by, 0x101u, static_cast<int32_t*>(nullptr))) return d;
		}
		if (int32_t d = nearest(true, [&](auto&& visit) {
			    list_cities([&](City* to) {
				    if (at(to->x, to->y)) return visit(int32_t{to->x}, int32_t{to->y});
				    if (map::count_units_at(rules_state, int32_t{to->x}, int32_t{to->y}, 6u, -1, 0, -1) >= 8) return true;
				    return visit(int32_t{to->x}, int32_t{to->y});
			    });
		    }))
			return d;
		if (u->ai_work(rules_state, 1u)) return had_turn;
		return 0;
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}
	wait();
}

void civ3::Unit::ai_offence(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t tx_storage{};
	int32_t ty_storage{};
	Unit* telepad_storage{};
	constexpr int32_t had_turn = INT32_MAX;
	Map* map = &rules_state.scenario.map;
	const int32_t land = map->tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t far_length_storage{};
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage, *far_length = &far_length_storage;
	civ3::TradeNet* net = &rules_state.trade_net;
	Player* owner = civ3::player(rules_state, u->owner);
	const auto flags = [&] { return rules_state.game.flags; };
	const auto tile_at = [&](int32_t x, int32_t y) { return map->tile_at(rules_state, x, y); };
	const auto here = [&] { return tile_at(u->x, u->y); };
	const auto inside = [&](int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; };
	const auto path = [&](int32_t x, int32_t y, uint32_t how, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, how, out);
	};
	const auto wait = [&] {
		if (!units::take_order_at(rules_state, u, 0x1d)) units::fortify(rules_state, u);
	};
	const auto at_unit = [&](int32_t kind) {
		return units::count_at(rules_state, u, 3u, kind, -1, -1);
	};
	// Its tile's defenders and attackers, counted in that order.
	const auto guards = [&] {
		const int32_t defenders = at_unit(1);
		return defenders + at_unit(0);
	};
	const auto escort = [&](int32_t s) { return u->seek_escortee(rules_state, s, 0u, 0u, 0u); };
	const auto aggression = [&] {
		biq::Civilization* civ =
		    &rules_state.scenario.civilizations[civ3::player(rules_state, u->owner)->race];
		return static_cast<int32_t>(civ->effective_aggression(rules_state));
	};
	const auto board = [&](Unit* transport) {
		u->set_escortee(rules_state, -1);
		u->load(rules_state, transport);
	};
	const auto pillage_here = [&] {
		if (!(civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 8) || !u->can_pillage(rules_state, int32_t{u->x}, int32_t{u->y}) ||
		    u->ai_pillage_value(rules_state, int32_t{u->x}, int32_t{u->y}) <= 0)
			return false;
		u->set_escortee(rules_state, -1);
		u->attack_tile(rules_state, u->x, u->y, false);
		return true;
	};
	// The transport its owner's cities of its landmass reach soonest (within
	// `most` turns): the direction toward it (path flags 0x121), or 0.
	const auto transport_from_cities = [&](int32_t most) -> int32_t {
		Unit* carrier = nullptr;
		int32_t fewest = 9999;
		IdList* cities = &rules_state.city_list;
		for (int32_t i = 0; i <= cities->last; ++i) {
			City* city = find_city(cities, i);
			if (!city || static_cast<uint32_t>(int32_t{city->owner}) != static_cast<uint32_t>(u->owner) || tile_at(city->x, city->y)->get_landmass() != land) continue;
			Unit* transport = u->find_transport(rules_state, int32_t{city->x}, int32_t{city->y});
			if (!transport || path(transport->x, transport->y, 0x21u, length) <= 0) continue;
			const int32_t len = (*length);
			const int32_t turns = len < 1 ? 0 : units::path_turns(rules_state, u, len, "unit_ai_offence");
			if (len >= 1 && turns > most) continue;
			if (turns <= fewest) fewest = turns, carrier = transport;
		}
		if (!carrier) return 0;
		Unit* transport = carrier;
		return path(transport->x, transport->y, 0x121u, static_cast<int32_t*>(nullptr));
	};

	if (units::bring_captive(rules_state, u)) return;
	if ((u->status & 4) && !u->has_ability(rules_state, 2)) return wait();
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	const auto search = [&]() -> int32_t {
		if (here()->has_city() ||
		    ((flags() & 0x2000) && static_cast<uint8_t>(here()->has_victory_location()))) {
			const int32_t defenders = at_unit(1), artillery = at_unit(4), attackers = at_unit(0);
			if (artillery + defenders * 2 + attackers <= 2) return units::fortify(rules_state, u), had_turn;
		}
		if ((flags() & 0x1800) && escort(0x13)) return had_turn;
		if ((flags() & 0x24000) && escort(0x12)) return had_turn;
		if (escort(0xe)) return had_turn;
		if (owner->cities_on_landmass[land] == 0 && escort(0xd)) return had_turn;
		if (here()->has_colony() && guards() <= 1 &&
		    here()->connected_city[u->owner] != -1)
			return units::fortify(rules_state, u), had_turn;
		if (static_cast<uint8_t>(here()->has_airfield(0)) && guards() <= 2)
			return units::fortify(rules_state, u), had_turn;
		if (static_cast<uint8_t>(here()->has_radar(0)) && guards() <= 1)
			return units::fortify(rules_state, u), had_turn;
		if (u->ai_board_here(rules_state)) return had_turn;
		int32_t* const tx = &tx_storage, *ty = &ty_storage;
		if (u->may_teleport(rules_state) && u->find_teleport_target(rules_state, tx, ty) &&
		    inside((*tx), (*ty))) {
			Unit** const telepad = &telepad_storage;
			(*telepad) = nullptr;
			if (u->find_telepad(rules_state, (*tx), (*ty), false, telepad)) {
				u->teleport_by(rules_state, (*telepad), (*tx), (*ty));
				const int32_t used = u->moves_used;
				const auto left = civ3::clamp_int(u->max_move_points(rules_state) - used, 0, 9999);
				if (left <= 0) return had_turn;
			}
		}
		if (here()->has_city()) {
			if (Unit* transport = u->find_transport(rules_state, int32_t{u->x}, int32_t{u->y}))
				return board(transport), had_turn;
			if (u->damage > 0) return units::fortify(rules_state, u), had_turn;
			if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 4) && u->can_airlift(rules_state)) {
				int32_t nearest = 9999, bx = -1, by = -1;
				IdList* cities = &rules_state.city_list;
				for (int32_t i = 0; i <= cities->last; ++i) {
					City* from = find_city(cities, i);
					if (!from || static_cast<uint32_t>(int32_t{from->owner}) != static_cast<uint32_t>(u->owner)) continue;
					if (from->count_improvements_with_flag(rules_state, 0x40000) <= 0) continue;
					const int32_t its = tile_at(from->x, from->y)->get_landmass();
					City* hub{static_cast<City*>(cities->object(owner->unknown_1608[its]))};
					if (!hub) continue;
					const int32_t ydist = map->distance_y(int32_t{from->y}, int32_t{hub->y});
					const int32_t xdist = map->distance_x(int32_t{from->x}, int32_t{hub->x});
					int32_t d = (xdist + ydist) / 2;
					if (map->continents[its].tile_count < 0x15) d = d * 2;
					if (d < nearest) nearest = d, bx = from->x, by = from->y;
				}
				if (inside(bx, by) && (u->x != bx || u->y != by)) {
					u->set_escortee(rules_state, -1);
					u->airlift(rules_state, bx, by);
					return had_turn;
				}
			}
			if (Unit* carrier = u->ai_find_carrier(rules_state, u->x, u->y))
				return board(carrier), had_turn;
		}
		if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 0x20) && u->can_airdrop(rules_state)) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t n = 1;; ++n) {
				const int32_t side = civ3::scenario::unit_type(rules_state, u->type)->operational_range * 2 + 1;
				if (n >= side * side) break;
				map::neighbor_offset(n, dx, dy);
				const int32_t x = map->wrap_x(u->x + (*dx)) & 0xFFFF;
				const int32_t y = map->wrap_y((*dy) + u->y) & 0xFFFF;
				if (x >= map->width || y >= map->height) continue;
				const auto value = u->ai_airdrop_value(rules_state, x, y);
				if (value > best) best = value, bx = x, by = y;
			}
			if (inside(bx, by)) {
				u->set_escortee(rules_state, -1);
				u->airdrop(rules_state, bx, by);
				return had_turn;
			}
		}
		if (int32_t d = u->ai_seek_city(rules_state, 1u, 1)) return d;
		if (flags() & 0x2000)
			if (int32_t d = u->ai_seek_victory_location(rules_state, 1u, 1)) return d;
		if (int32_t d = u->seek_colony(rules_state, 1u, 1)) return d;
		if (int32_t d = u->ai_seek_airbase(rules_state, 1)) return d;
		if (int32_t d = u->ai_seek_radar_tower(rules_state, 1)) return d;
		if (owner->contact_count(rules_state) == 0 && escort(0xd)) return had_turn;

		{
			int32_t best = 0, fewest = 9999, bx = -1, by = -1;
			for (int32_t n = 1; n <= 0x121; ++n) {
				map::neighbor_offset(n, dx, dy);
				const int32_t wx = map->wrap_x(u->x + (*dx));
				const int32_t wy = map->wrap_y((*dy) + u->y);
				const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
				if (x >= map->width || y >= map->height || tile_at(x, y)->get_landmass() != land) continue;
				const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
				if (holder == -1) continue;
				if (!u->is_enemy_of_player(rules_state, holder, units::city_dword(tile_at(x, y))))
					continue;
				int32_t value = rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y);
				if (static_cast<uint8_t>(tile_at(x, y)->has_building())) value = value + 0x40;
				const bool city = tile_at(x, y)->has_city();
				if (city) value = value + 0x80;
				if (value < aggression() * 8 + 0x100) continue;
				if (units::flag_place(rules_state, u, x, y)) value = value + 0x100;
				else if (!city) value = units::unguarded(rules_state, u, x, y, value);
				if (value <= best || path(x, y, 0x81u, length) <= 0) continue;
				const int32_t len = (*length);
				int32_t turns = 0;
				if (len > 0) {
					turns = units::path_turns(rules_state, u, len, "unit_ai_offence");
					if (turns > 1 && !static_cast<uint8_t>(rules_state.scenario.map.territory_near(rules_state, x, y, u->owner)))
						continue;
				}
				if (turns <= fewest) fewest = turns, best = value, bx = x, by = y;
			}
			if (inside(bx, by) &&
			    (!tile_at(bx, by)->is_landmass_city(rules_state, u->owner) ||
			     best >= aggression() * 8 + 0x200))
				if (int32_t d = path(bx, by, 0x181u, static_cast<int32_t*>(nullptr))) return d;
		}
		if (u->damage > 0 && units::take_order_at(rules_state, u, 0x1b)) return had_turn;
		if (u->ai_wait_for_escorts(rules_state)) return had_turn;
		{
			int32_t fewest = 9999;
			Unit* army = nullptr;
			IdList* units = &rules_state.unit_list;
			for (int32_t i = 0; i <= units->last; ++i) {
				Unit* a = find_unit(units, i);
				if (!a || a->owner != u->owner || tile_at(a->x, a->y)->get_landmass() != land) continue;
				if (!a->has_ability(rules_state, biq::UnitType::army) || !a->can_load(rules_state, u) ||
				    !static_cast<uint8_t>(a->takes_aboard(rules_state, u)))
					continue;
				if (path(a->x, a->y, 1u, far_length) > 0 && (*far_length) < fewest)
					fewest = (*far_length), army = a;
			}
			if (army) {
				Unit* a = army;
				if (int32_t d = path(a->x, a->y, 0x101u, static_cast<int32_t*>(nullptr))) return d;
			}
		}
		if (City* hub{static_cast<City*>(rules_state.city_list.object(owner->unknown_1608[land]))};
		    hub && path(hub->x, hub->y, 0x81u, length) > 0) {
			const int32_t len = (*length);
			const int32_t mine = len < 1 ? 0 : units::path_turns(rules_state, u, len, "unit_ai_offence");
			bool gather = true;
			if (map::count_units_at(rules_state, int32_t{hub->x}, int32_t{hub->y}, 6u, u->owner, 0, -1) > 0) {
				IdList* units = &rules_state.unit_list;
				bool sooner = false;
				for (int32_t i = 0; i <= units->last && !sooner; ++i) {
					Unit* v = find_unit(units, i);
					if (!v || v == u || v->owner != u->owner || tile_at(v->x, v->y)->get_landmass() != land) continue;
					if (!strategy(rules_state, v->type, 0) || (v->state != 0 && v->state != 1 && v->state != 0xf)) continue;
					if (net->set_unit_path(rules_state, v->x, v->y, int32_t{hub->x}, int32_t{hub->y}, v, u->owner, 0x80u, length) <= 0)
						continue;
					const int32_t vlen = (*length);
					const int32_t theirs = vlen < 1 ? 0 : units::path_turns(rules_state, v, vlen, "unit_ai_offence");
					if (theirs <= mine) sooner = true;
					else gather = false;
				}
				if (sooner) gather = true;
			}
			if (!gather) {
				if (pillage_here()) return had_turn;
				return units::fortify(rules_state, u), had_turn;
			}
			if (int32_t d = path(hub->x, hub->y, 0x181u, static_cast<int32_t*>(nullptr))) return d;
		}
		if (pillage_here()) return had_turn;
		if ((owner->unknown_1600[land] & 2) &&
		    owner->units_in_state_on(rules_state, 0x1e, int32_t{land}) == 0 &&
		    units::take_order_at(rules_state, u, 0x1e))
			return had_turn;
		if (int32_t d = transport_from_cities(4)) return d;
		if ((civ3::scenario::unit_type(rules_state, u->type)->actions[1] & 0x10004000u) &&
		    u->ai_seek_best_tile(rules_state))
			return had_turn;
		if (escort(0xd)) return had_turn;
		if (u->ai_work(rules_state, 0u)) return had_turn;
		if (!(owner->unknown_1600[land] & 3) && owner->unknown_1604[land] == 0) {
			const auto exploring = owner->units_in_state_on(rules_state, 0x1a, int32_t{land});
			const int32_t wars = owner->war_count(rules_state, true);
			if (exploring < 2 - (wars != 0 ? 1 : 0) && units::take_order_at(rules_state, u, 0x1a)) return had_turn;
		}
		{
			int32_t best = 0, fewest = 9999, bx = -1, by = -1, target = -1;
			for (int32_t i = 0; i < (map->tile_count & 0xFFFF); ++i) {
				const int32_t half = map->width >> 1;
				const int32_t row = civ3::checked_div(i & 0xFFFF, half, "Unit::ai_offence");
				const int32_t column = (row & 1) + (i & 0xFFFF) % half * 2;
				if (tile_at(column, row)->get_landmass() != land) continue;
				const int32_t x = column & 0xFFFF, y = row & 0xFFFF;
				const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
				if (holder == -1 || (holder == 0 && (owner->unknown_1600[land] & 2))) continue;
				if (!static_cast<uint8_t>(u->is_enemy_of_player(rules_state, holder, true))) continue;
				int32_t value = rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y) / 64;
				if (static_cast<uint8_t>(tile_at(column, row)->has_building())) value = value + 1;
				const bool city = tile_at(column, row)->has_city();
				if (city) value = value + 2;
				if (units::flag_place(rules_state, u, x, y)) {
					value = value + 2;
				} else if (!city) {
					if (holder == 0) value /= 2;
					value = units::unguarded(rules_state, u, x, y, value);
				}
				if (value <= 0 || value < best || path(x, y, holder ? 0x81u : 0xa1u, far_length) <= 0) continue;
				if ((*far_length) < fewest)
					fewest = (*far_length), best = value, bx = x, by = y, target = holder;
			}
			if (inside(bx, by))
				if (int32_t d = path(bx, by, target ? 0x181u : 0x1a1u, static_cast<int32_t*>(nullptr))) return d;
		}
		return transport_from_cities(INT32_MAX);
	};
	if (direction == 0) {
		direction = search();
		if (direction == had_turn) return;
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}

	int32_t best = 0, bx = -1, by = -1;
	for (int32_t n = 1; n < 9; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map->wrap_x(u->x + (*dx));
		const int32_t wy = map->wrap_y(u->y + (*dy));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map->width || y >= map->height || tile_at(x, y)->get_landmass() != land) continue;
		const auto hut = [&] { return static_cast<uint8_t>(tile_at(x, y)->has_goody_hut(0)) != 0; };
		if ((static_cast<uint8_t>(tile_at(x, y)->get_territory()) != static_cast<uint32_t>(u->owner) && !hut()) ||
		    (x == u->previous_x && y == u->previous_y))
			continue;
		int32_t score = rules_state.game.random.draw(0x100) & 0xFFFF;
		if (hut()) score = score + 0x100;
		if (score > best && path(x, y, 0x81u, static_cast<int32_t*>(nullptr)) > 0) best = score, bx = x, by = y;
	}
	if (inside(bx, by)) {
		if (!rules_state.game.ai_patrol || !((static_cast<uint32_t>(u->id) ^ ~static_cast<uint32_t>(rules_state.game.turn)) & 1)) return units::fortify(rules_state, u);
		direction = path(bx, by, 0x81u, static_cast<int32_t*>(nullptr));
		if (direction > 0) {
			u->set_escortee(rules_state, -1);
			u->step(rules_state, direction, true);
			return;
		}
	}
	const int32_t left = u->max_move_points(rules_state) - u->moves_used;
	if (left >= 0 && (left > 9999 || left > 0) && u->ai_work(rules_state, 0u)) return;
	wait();
}

bool civ3::Unit::take_order(civ3::GameState& rules_state, int32_t state) {
	Unit* u = this;
	return units::take_order_at(rules_state, u, state);
}

namespace civ3::units {

namespace {

// The turns a path of `length` takes it, by its moves left this turn
// (moves_left, which the original inlines); none for no path.
int32_t path_turns_inline(civ3::GameState& rules_state, Unit* u, int32_t length, const char* fn) {
	if (length <= 0) return 0;
	const int32_t spent = u->max_move_points(rules_state) - u->moves_left(rules_state);
	return civ3::checked_div(spent - 1 + length, u->max_move_points(rules_state), fn) + 1;
}

// The search of an airbase or a radar tower of the unit's owner on its
// landmass that none of the defenders (filter 3's kind 1) holds, nor,
// for a unit that is no defender (strategy bit 1), the attackers (kind 0):
// the nearest by the path's length that it reaches within `turns`, toward
// which it takes the path's first step (the direction), or 0. The path's
// length is a local 0x18 below the entry esp.
int32_t seek_building(civ3::GameState& rules_state, Unit* u, IdList* buildings, int32_t turns, const char* fn) {
	int32_t length_storage{};
	int32_t* const length = &length_storage;
	const int16_t land = map::tile_at(rules_state, u->x, u->y)->get_landmass();
	int32_t shortest = 9999;
	civ3::MapBuilding* best = nullptr;
	civ3::TradeNet* net = &rules_state.trade_net;
	for (int32_t i = 0; i <= buildings->last; ++i) {
		civ3::MapBuilding* b{static_cast<civ3::MapBuilding*>(buildings->object(i))};
		if (!b) continue;
		const int32_t bx = b->x, by = b->y;
		if (map::tile_at(rules_state, bx, by)->get_landmass() != land) continue;
		if (int32_t{b->owner} != u->owner) continue;
		int32_t held = map::count_units_at(rules_state, bx, by, 3u, 1, -1, -1);
		if (!strategy(rules_state, u->type, 1)) held = held + map::count_units_at(rules_state, bx, by, 3u, 0, -1, -1);
		if (held != 0) continue;
		if (net->set_unit_path(rules_state, u->x, u->y, bx, by, u, u->owner, 0x81u, length) <= 0) continue;
		const int32_t len = (*length);
		if (path_turns_inline(rules_state, u, len, fn) <= turns && len < shortest) shortest = len, best = b;
	}
	if (!best) return 0;
	return net->set_unit_path(rules_state, u->x, u->y, int32_t{best->x}, int32_t{best->y}, u, u->owner, 0x181u, static_cast<int32_t*>(nullptr));
}

// The units on its tile (a walk that keeps its next at `next`) that pass
// `pick`, the one that carries the most, the first of them; or none.
template <class Pick> Unit* most_carrying(civ3::GameState& rules_state, const Stack& walk, int32_t slot, Pick&& pick) {
	IdList* units = &rules_state.unit_list;
	int32_t most = 0;
	Unit* best = nullptr;
	for (; slot != -1; slot = walk.after(rules_state)) {
		Unit* v = find_unit(units, slot);
		if (!v || !pick(v)) continue;
		const int32_t n = v->carried_count(rules_state) + 1;
		if (n > most) most = n, best = v;
	}
	return best;
}

// It lets go of its escortee and fortifies (state 1).
bool fortify_at(civ3::GameState& rules_state, Unit* u) {
	u->set_escortee(rules_state, -1);
	u->set_state(rules_state, Unit::fortified);
	return true;
}

// A coordinate plus an offset, wrapped once around a map that wraps, as the
// original inlines map::wrap_x and wrap_y.

} // namespace

} // namespace civ3::units

int32_t civ3::Unit::ai_seek_airbase(civ3::GameState& rules_state, int32_t turns) {
	Unit* u = this;
	return units::seek_building(rules_state, u, &rules_state.airbase_list, turns, "unit_ai_seek_airbase");
}

int32_t civ3::Unit::ai_seek_radar_tower(civ3::GameState& rules_state, int32_t turns) {
	Unit* u = this;
	return units::seek_building(rules_state, u, &rules_state.radar_tower_list, turns, "unit_ai_seek_radar_tower");
}

// The walk of the tile's units keeps its next in y's argument slot.
Unit* civ3::Unit::ai_find_carrier(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t y_slot_storage = y;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return nullptr;
	const units::Stack walk{&y_slot_storage};
	const int32_t slot = walk.first(rules_state, map->tile_at(rules_state, x, y));
	if (slot == -1) return nullptr;
	return units::most_carrying(rules_state, walk, slot, [&](Unit* v) {
		return v->owner == u->owner && strategy(rules_state, v->type, 9) && v->damage == 0 && v->can_load(rules_state, u);
	});
}

// The walk of its tile's units keeps its next in a local 8 below the entry
// esp. It lets go of its escortee first.
bool civ3::Unit::ai_board_here(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	Map* map = &rules_state.scenario.map;
	const int32_t slot = map->in_bounds(u->x, u->y) ? walk.first(rules_state, map->tile_at(rules_state, u->x, u->y)) : -1;
	if (slot == -1) return false;
	Unit* army = units::most_carrying(rules_state, walk, slot, [&](Unit* v) {
		return v->has_ability(rules_state, biq::UnitType::army) && v->can_load(rules_state, u) &&
		       static_cast<uint8_t>(v->takes_aboard(rules_state, u));
	});
	if (!army) return false;
	u->set_escortee(rules_state, -1);
	u->load(rules_state, army);
	return true;
}

// The walk of its escorters keeps its index in a local 4 below the entry
// esp. One with no moves left (clamped to 0 to 9999) or elsewhere keeps it
// waiting, fortified; so does none for one of ability 0x1e. The original
// asks a ready one's moves and place again before it counts it.
bool civ3::Unit::ai_wait_for_ready_escorts(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t walk_storage{};
	int32_t* const walk = &walk_storage;
	IdList* units = &rules_state.unit_list;
	bool any = false;
	for (int32_t id = u->next_escorter(walk, true); id != -1; id = u->next_escorter(walk, false)) {
		Unit* e = find_unit(units, id);
		if (!e) continue;
		if (e->moves_left(rules_state) == 0 || u->x != e->x || u->y != e->y) return units::fortify_at(rules_state, u);
		if (e->moves_left(rules_state) > 0 && u->x == e->x && u->y == e->y) any = true;
	}
	if (any || !u->has_ability(rules_state, 0x1e)) return false;
	return units::fortify_at(rules_state, u);
}

// Its escorters on its tile: those wounded that can heal there, which it
// waits for where they are at least as many as the unhurt, by pillaging the
// tile where its type may and it pays, else fortified. The walk keeps its
// index in a local 4 below the entry esp.
bool civ3::Unit::ai_wait_for_escorts(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t walk_storage{};
	int32_t* const walk = &walk_storage;
	IdList* units = &rules_state.unit_list;
	int32_t unhurt = 0, healing = 0;
	for (int32_t id = u->next_escorter(walk, true); id != -1; id = u->next_escorter(walk, false)) {
		Unit* e = find_unit(units, id);
		if (!e || e->x != u->x || e->y != u->y) continue;
		if (e->damage <= 0) ++unhurt;
		else if (e->can_heal_at(rules_state, e->x, e->y)) ++healing;
	}
	if (healing == 0 || healing < unhurt) return false;
	if ((civ3::scenario::unit_type(rules_state, u->type)->actions[biq::UnitType::special_actions] & pillage_action) && u->can_pillage(rules_state, u->x, u->y) &&
	    u->ai_pillage_value(rules_state, u->x, u->y) > 0) {
		u->set_escortee(rules_state, -1);
		u->attack_tile(rules_state, u->x, u->y, false);
		return true;
	}
	return units::fortify_at(rules_state, u);
}

// The tile within 4 that its AI values most (slot 0x30), above its own
// tile's and 0, which a path reaches: its go-to there (state 0x10). The
// offsets and the path's length are locals 0xc, 8 and 4 below the entry esp.
bool civ3::Unit::ai_seek_best_tile(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage;
	const auto value = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>(u->ai_tile_value(rules_state, x, y));
	};
	int32_t best = value(u->x, u->y), bx = u->x, by = u->y;
	Map* map = &rules_state.scenario.map;
	for (int32_t n = 1; n < 0x51; ++n) {
		map::neighbor_offset(n, dx, dy);
		const uint32_t wraps = map->wrap_flags;
		const int32_t x = civ3::map::wrap_coord((*dx) + u->x, map->width, wraps & Map::wraps_x);
		const int32_t y = civ3::map::wrap_coord(u->y + (*dy), map->height, wraps & Map::wraps_y);
		if (!map->in_bounds(x, y)) continue;
		if (rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 1u, length) <= 0)
			continue;
		const int32_t v = value(x, y);
		if (v > best) bx = x, by = y, best = v;
	}
	if (best <= 0 || (bx == u->x && by == u->y)) return false;
	u->set_escortee(rules_state, -1);
	u->set_state(rules_state, going_to);
	u->goto_x = bx;
	u->goto_y = by;
	return true;
}

// A great leader (ability 0x13) may form an army in a city: a military one,
// or one of no kind, where its owner has enough cities for one more army.
bool civ3::Unit::ai_can_form_army(civ3::GameState& rules_state) {
	Unit* u = this;
	const bool kindless = u->has_ability(rules_state, biq::UnitType::great_leader) && !(u->leader_kind & (Unit::military_leader | Unit::scientific_leader));
	if (!kindless && !(u->has_ability(rules_state, biq::UnitType::great_leader) && (u->leader_kind & Unit::military_leader))) return false;
	Map* map = &rules_state.scenario.map;
	if (!map->tile_at(rules_state, u->x, u->y)->has_city()) return false;
	Player* owner = civ3::player(rules_state, u->owner);
	return (int32_t{owner->army_count} + 1) * rules_state.scenario.rules.cities_per_army <= owner->city_count;
}

// A scientific leader (of ability 0x13, its own type's or its army's) in a
// city, where its owner is in no scientific age.
bool civ3::Unit::ai_can_start_science_age(civ3::GameState& rules_state) {
	Unit* u = this;
	if (!map::city_at(rules_state, u->x, u->y)) return false;
	const int32_t army = u->army_type(rules_state);
	const auto leads = [&](int32_t t) { return civ3::scenario::unit_type(rules_state, t)->has_ability(int32_t{biq::UnitType::great_leader}); };
	const bool leader = army != -1 ? leads(u->type) || leads(army) : leads(u->type);
	if (!leader || !(u->leader_kind & Unit::scientific_leader)) return false;
	return !civ3::player(rules_state, u->owner)->in_science_age(rules_state);
}

// The units it carries, on its tile, given no orders. The walk keeps its
// next in a local 4 below the entry esp.
void civ3::Unit::wake_passengers(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(u->x, u->y)) return;
	IdList* units = &rules_state.unit_list;
	for (int32_t slot = walk.first(rules_state, map->tile_at(rules_state, u->x, u->y)); slot != -1; slot = walk.after(rules_state)) {
		Unit* v = find_unit(units, slot);
		if (v && v->container == u->id) v->set_state(rules_state, 0);
	}
}

