// Strike orders and the advance after a battle.

#include "civ3/guest/global.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

#include <algorithm>

namespace {

using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
bool allied(int32_t owner, int32_t other) {
	return other != -1 && (civ3::player(owner)->treaties[other] & 4);
}
bool human(int32_t owner) {
	const uint32_t id = civ3::player(owner)->id;
	return civ3::the_game().human_players & (1u << (id & 31));
}
int32_t target_player(Unit* u, int32_t x, int32_t y) {
	int32_t owner = civ3::map::city_owner_at(x, y);
	if (owner == -1) owner = civ3::map::occupier_at(x, y, u->owner, false);
	return owner;
}
int32_t territory(int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::map::tile_at(x, y)->get_territory());
}

} // namespace

bool civ3::Unit::check_bombard_target(int32_t x, int32_t y) {
	Unit* u = this;
	int32_t y_slot_storage = y;
	const bool cruise = u->has_ability(3);
	if (u->has_ability(0x10)) {
		const int32_t owner = u->owner;
		City* city = map::city_at(x, y);
		if (city && (city->owner == owner || allied(owner, city->owner))) return false;
		// The original checks only the first unit on the tile.
		const units::Stack stack{&y_slot_storage};
		Unit* first = find_unit(&the_unit_list(), the_map().in_bounds(x, y)
		                                                  ? stack.first(map::tile_at(x, y)) : -1);
		return !first || (first->owner != owner && !allied(owner, first->owner));
	}
	return civ3::the_path_finder().find(cruise ? 0x2007u : 0x2207u, x, y, u->owner, u->id, 0, 0xfffe, 0xf000001f, true) >= 0;
}

bool civ3::Unit::prepare_bombard(int32_t x, int32_t y) {
	Unit* u = this;
	if ((u->status & 4) && !u->has_ability(2)) return false;
	if (u->has_ability(0x10)) {
		u->nuke(x, y);
		return false;
	}
	if (u->has_ability(3)) {
		u->cruise_missile(x, y);
		return false;
	}
	const int32_t victim = target_player(u, x, y);
	if (victim == -1 || victim == u->owner) {
		u->attack_tile(x, y, true);
		return false;
	}
	const bool lethal_land = u->has_ability(0x1b), lethal_sea = u->has_ability(0x1c);
	if (!civ3::path_finder::tile_defended(x, y, (static_cast<uint8_t>(lethal_land) != 0), (static_cast<uint8_t>(lethal_sea) != 0)) &&
	    !map::tile_at(x, y)->has_city()) {
		u->attack_tile(x, y, true);
		return false;
	}
	if (allied(u->owner, victim)) {
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (screen == u->owner || screen == victim) {
			civ3::game::the_interface().redraw_explored_tile(u->x, u->y);
			civ3::game::the_interface().map_message(u->x, u->y, ::civ3::source_literals::str_noalliance_aggression.ptr(), 0);
		}
		return false;
	}
	if (!civ3::net::is_multiplayer() || !human(u->owner)) {
		if (!u->confirm_war(victim, true)) return false;
		u->may_declare_war(victim, territory(x, y) == victim);
	} else if (!civ3::player(u->owner)->is_at_war_with(victim)) {
		player(u->owner)->declare_war(victim, 0);
	}
	return civ3::scenario::unit_type(u->type)->unit_class != UnitType::air || !u->try_flying_over_tile(x, y);
}

int32_t civ3::Unit::bombard_direction(int32_t x, int32_t y) {
	Unit* u = this;
	UnitType* type = civ3::scenario::unit_type(u->type);
	const int32_t range = type->unit_class == UnitType::air ? type->operational_range : type->bombard_range;
	const uint32_t diameter = static_cast<uint32_t>(range) * 2 + 1;
	const int32_t direction = civ3::the_map().neighbor_index(u->x, u->y, x, y, static_cast<int32_t>(diameter * diameter));
	const int32_t screen = civ3::game::the_interface().screen_player();
	if (type->unit_class == UnitType::air) {
		if (civ3::game::the_interface().watches(x, y, u))
			u->animate_strike(x, y);
		if (civ3::net::is_multiplayer()) {
			if (civ3::net::is_multiplayer_host())
				the_mp_object().MpObject::send_air_bombard(u->id, x, y, direction);
			u->network_ready = 0;
			return -1;
		}
	} else {
		Game* game = &the_game();
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
		const bool seen = (game->debug_bits & 8) ||
		                  static_cast<uint8_t>(player(screen)->sees_tile(u->x, u->y)) ||
		                  (player(screen)->contact[u->owner] & 0x40);
		if (seen && (civ3::the_game().preferences_for(type->unit_class) & 0x400) && !civ3::net::is_multiplayer()) {
			civ3::game::the_interface().show_tile(x, y);
			u->unknown_1dc = 1;
			const uint32_t facing = static_cast<uint32_t>(civ3::map::direction(static_cast<int32_t>(static_cast<uint32_t>(x) - static_cast<uint32_t>(u->x)), static_cast<int32_t>(static_cast<uint32_t>(y) - static_cast<uint32_t>(u->y))));
			u->play_attack_animation(static_cast<int32_t>(facing));
			u->unknown_1dc = 0;
		}
	}
	return direction;
}

void civ3::Unit::bombard(int32_t x, int32_t y) {
	Unit* u = this;
	if (!u->prepare_bombard(x, y)) return;
	if (civ3::net::is_multiplayer()) u->status |= 4;
	const int32_t direction = u->bombard_direction(x, y);
	if (direction == -1) return;
	if (civ3::scenario::unit_type(u->type)->actions[1] & 0x10020000)
		the_fighter().special_bombard(u, direction);
	else
		the_fighter().bombard_tile(u, direction, -500, -500);
	u->status |= 4;
	u->moves_used = static_cast<int32_t>(static_cast<uint32_t>(u->moves_used) + static_cast<uint32_t>(civ3::the_scenario().rules.road_movement_rate));
}

void civ3::Unit::cruise_missile(int32_t x, int32_t y) {
	Unit* u = this;
	UnitType* type = civ3::scenario::unit_type(u->type);
	const int32_t range = type->unit_class == UnitType::air ? type->operational_range : type->bombard_range;
	const uint32_t diameter = static_cast<uint32_t>(range) * 2 + 1;
	const int32_t direction = civ3::the_map().neighbor_index(u->x, u->y, x, y, static_cast<int32_t>(diameter * diameter));
	if (direction < 0) return;
	const int32_t victim = target_player(u, x, y);
	const bool empty = victim == -1 || victim == u->owner;
	if (!empty) {
		if (!civ3::net::is_multiplayer() && !u->confirm_war(victim, true)) return;
		if (civ3::net::is_multiplayer())
			player(u->owner)->declare_war(victim, 0);
		u->may_declare_war(victim, territory(x, y) == victim);
	}
	if (u->container != -1) u->disembark(-1, -1);
	if (civ3::game::the_interface().watches(x, y, u) &&
	    (empty || !civ3::net::is_multiplayer()))
		u->animate_cruise_missile(x, y);
	if (civ3::net::is_multiplayer()) {
		if (empty)
			the_mp_object().MpObject::send_missile_tile(u->id, x, y);
		else
			the_mp_object().MpObject::send_missile_bombard(u->id, direction);
	} else if (empty) {
		u->attack_tile(x, y, true);
		u->despawn(0, false, false, false, false, false, false);
	} else {
		the_fighter().missile_bombard(u, direction);
	}
}

int32_t civ3::Unit::after_win(int32_t x, int32_t y, int32_t victim) {
	Unit* u = this;
	if (!civ3::net::is_multiplayer()) {
		City* city = map::city_at(x, y);
		const bool water = static_cast<bool>(map::tile_at(x, y)->is_water());
		const int32_t count = map::count_units_at(x, y, 6, -1, water, -1);
		if (count == 0 && (!city || civ3::player(u->owner)->is_at_war_with(city->owner))) {
			u->capture_units(x, y, victim);
			return 2;
		}
		return 3;
	}
	int32_t stack_storage{};
	const units::Stack stack{&stack_storage};
	int32_t slot = the_map().in_bounds(x, y)
	                   ? stack.first(map::tile_at(x, y)) : -1;
	for (; slot != -1; slot = stack.after()) {
		Unit* defender = find_unit(&the_unit_list(), slot);
		if (!defender || defender == find_unit(&the_unit_list(), u->opponent) ||
		    defender->defence_strength() <= 0) continue;
		const int32_t hp = static_cast<int32_t>(static_cast<uint32_t>(defender->max_hit_points()) - static_cast<uint32_t>(defender->damage));
		if (std::clamp(hp, 0, 9999) == 0) continue;
		const int32_t kind = civ3::scenario::unit_type(defender->type)->unit_class;
		if (kind == UnitType::air) continue;
		if (kind == UnitType::sea && !map::tile_at(defender->x, defender->y)->is_water()) continue;
		return 3;
	}
	return u->capture_units(x, y, victim) ? 2 : 4;
}

