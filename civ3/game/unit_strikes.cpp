// Strike orders and the advance after a battle (docs/re/combat.md).

#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <algorithm>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(player_sees_tile);
CIV3_HAND_WRITTEN(player_declare_war);
CIV3_RECOMPILED(path_finder_find);
CIV3_RECOMPILED(path_finder_tile_defended);
CIV3_RECOMPILED(main_screen_redraw_explored_tile);
CIV3_RECOMPILED(main_screen_show_tile);
CIV3_RECOMPILED(main_screen_watches_unit_at);
CIV3_RECOMPILED(unit_animate_strike);
CIV3_RECOMPILED(unit_play_attack_animation);
CIV3_RECOMPILED(map_neighbor_index);
CIV3_RECOMPILED(map_direction);
CIV3_RECOMPILED(game_preferences_for);
CIV3_RECOMPILED(unit_attack_tile);
CIV3_RECOMPILED(mp_send_air_bombard);
CIV3_RECOMPILED(mp_send_missile_tile);
CIV3_RECOMPILED(mp_send_missile_bombard);
CIV3_RECOMPILED(unit_disembark);
CIV3_HAND_WRITTEN(unit_despawn);

namespace {

using civ3::Field;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
UnitType type_of(const Cpu& c, Unit u) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(u.type())];
}
bool allied(const Cpu& c, int32_t owner, int32_t other) {
	return other != -1 && (Field<uint32_t>(c.mem, civ3::globals::players_treaties + u32(owner) * sizeof(civ3::PlayerLayout) + u32(other) * 4) & 4);
}
bool human(const Cpu& c, int32_t owner) {
	const uint32_t id = Field<uint32_t>(c.mem, civ3::globals::players_id + u32(owner) * sizeof(civ3::PlayerLayout));
	return civ3::the_game(c).human_players() & (1u << (id & 31));
}
bool at_war(const Cpu& c, int32_t owner, int32_t other) {
	return Field<uint8_t>(c.mem, civ3::globals::players_at_war + u32(owner) * sizeof(civ3::PlayerLayout) + u32(other)) != 0;
}
int32_t target_player(Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t owner = civ3::direct<civ3::map::city_owner_at>(c, x, y);
	if (owner == -1) owner = civ3::direct<civ3::map::occupier_at>(c, x, y, u.owner(), false);
	return owner;
}
int32_t territory(Cpu& c, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::call_virtual(c, civ3::direct<civ3::map::tile_at>(c, x, y).addr,
	                                              Tile::get_territory));
}

} // namespace

namespace civ3::units {

bool check_bombard_target(Cpu& c, Unit u, int32_t x, int32_t y) {
	const bool cruise = direct<has_ability>(c, u, 3);
	if (direct<has_ability>(c, u, 0x10)) {
		const int32_t owner = u.owner();
		const City city = direct<map::city_at>(c, x, y);
		if (city && (city.owner() == owner || allied(c, owner, city.owner()))) return false;
		// The original checks only the first unit on the tile.
		const Stack stack{c, c.esp + 8};
		const Unit first = find_unit(the_unit_list(c), direct<map::in_bounds>(c, the_map(c), x, y)
		                                                  ? stack.first(direct<map::tile_at>(c, x, y), 0) : -1);
		return !first || (first.owner() != owner && !allied(c, owner, first.owner()));
	}
	return static_cast<int32_t>(call_method(c, civ3_path_finder_find, globals::path_finder,
	                                      {cruise ? 0x2007u : 0x2207u, u32(x), u32(y), u32(u.owner()),
	                                       u32(u.id()), 0, 0xfffe, 0xf000001f, 1})) >= 0;
}

bool prepare_bombard(Cpu& c, Unit u, int32_t x, int32_t y) {
	if ((u.status() & 4) && !direct<has_ability>(c, u, 2)) return false;
	if (direct<has_ability>(c, u, 0x10)) {
		direct<nuke>(c, u, x, y);
		return false;
	}
	if (direct<has_ability>(c, u, 3)) {
		direct<cruise_missile>(c, u, x, y);
		return false;
	}
	const int32_t victim = target_player(c, u, x, y);
	if (victim == -1 || victim == u.owner()) {
		call_method(c, civ3_unit_attack_tile, u.addr, {u32(x), u32(y), 1});
		return false;
	}
	const bool lethal_land = direct<has_ability>(c, u, 0x1b), lethal_sea = direct<has_ability>(c, u, 0x1c);
	if (!static_cast<uint8_t>(call_method(c, civ3_path_finder_tile_defended, globals::path_finder,
	                                    {u32(x), u32(y), lethal_land, lethal_sea})) &&
	    !direct<tile::has_city>(c, direct<map::tile_at>(c, x, y))) {
		call_method(c, civ3_unit_attack_tile, u.addr, {u32(x), u32(y), 1});
		return false;
	}
	if (allied(c, u.owner(), victim)) {
		const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
		if (screen == u.owner() || screen == victim) {
			call_method(c, civ3_main_screen_redraw_explored_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
			call_method(c, civ3_main_screen_map_message, globals::main_screen,
			            {u32(u.x()), u32(u.y()), globals::str_noalliance_aggression, 0});
		}
		return false;
	}
	if (!multiplayer(c) || !human(c, u.owner())) {
		if (!direct<confirm_war>(c, u, victim, true)) return false;
		direct<may_declare_war>(c, u, victim, territory(c, x, y) == victim);
	} else if (!at_war(c, u.owner(), victim)) {
		call_method(c, civ3_player_declare_war, player(c, u32(u.owner())).addr, {u32(victim), 0});
	}
	return type_of(c, u).unit_class() != UnitType::air || !direct<try_flying_over_tile>(c, u, x, y);
}

int32_t bombard_direction(Cpu& c, Unit u, int32_t x, int32_t y) {
	const UnitType type = type_of(c, u);
	const int32_t range = type.unit_class() == UnitType::air ? type.operational_range().get() : type.bombard_range().get();
	const uint32_t diameter = u32(range) * 2 + 1;
	const int32_t direction = static_cast<int32_t>(call_method(c, civ3_map_neighbor_index, globals::map,
	                                                         {u32(u.x()), u32(u.y()), u32(x), u32(y), diameter * diameter}));
	const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
	if (type.unit_class() == UnitType::air) {
		if (static_cast<uint8_t>(call_method(c, civ3_main_screen_watches_unit_at, globals::main_screen, {u32(x), u32(y), u.addr})))
			call_method(c, civ3_unit_animate_strike, u.addr, {u32(x), u32(y)});
		if (multiplayer(c)) {
			if (static_cast<uint8_t>(call(c, civ3_is_multiplayer_host)))
				call_method(c, civ3_mp_send_air_bombard, globals::mp_object, {u32(u.id()), u32(x), u32(y), u32(direction)});
			u.unknown_258() = 0;
			return -1;
		}
	} else {
		const Game game = the_game(c);
		if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
		const bool seen = (game.debug_bits() & 8) ||
		                  static_cast<uint8_t>(call_method(c, civ3_player_sees_tile, player(c, u32(screen)).addr, {u32(u.x()), u32(u.y())})) ||
		                  (player(c, u32(screen)).contact()[u32(u.owner())] & 0x40);
		if (seen && (call_method(c, civ3_game_preferences_for, globals::game, {u32(type.unit_class())}) & 0x400) && !multiplayer(c)) {
			call_method(c, civ3_main_screen_show_tile, globals::main_screen, {u32(x), u32(y)});
			u.unknown_1dc() = 1;
			const uint32_t facing = call_method(c, civ3_map_direction, globals::map_directions, {u32(x) - u32(u.x()), u32(y) - u32(u.y())});
			call_method(c, civ3_unit_play_attack_animation, u.addr, {facing});
			u.unknown_1dc() = 0;
		}
	}
	return direction;
}

void bombard(Cpu& c, Unit u, int32_t x, int32_t y) {
	if (!direct<prepare_bombard>(c, u, x, y)) return;
	if (multiplayer(c)) u.status() |= 4;
	const int32_t direction = direct<bombard_direction>(c, u, x, y);
	if (direction == -1) return;
	if (type_of(c, u).actions()[1] & 0x10020000)
		direct<fighter::special_bombard>(c, the_fighter(c), u, direction);
	else
		direct<fighter::bombard_tile>(c, the_fighter(c), u, direction, -500, -500);
	u.status() |= 4;
	u.moves_used() = static_cast<int32_t>(u32(u.moves_used()) + u32(Field<int32_t>(c.mem, globals::scenario_road_movement_rate)));
}

void cruise_missile(Cpu& c, Unit u, int32_t x, int32_t y) {
	const UnitType type = type_of(c, u);
	const int32_t range = type.unit_class() == UnitType::air ? type.operational_range().get() : type.bombard_range().get();
	const uint32_t diameter = u32(range) * 2 + 1;
	const int32_t direction = static_cast<int32_t>(call_method(c, civ3_map_neighbor_index, globals::map,
	                                                         {u32(u.x()), u32(u.y()), u32(x), u32(y), diameter * diameter}));
	if (direction < 0) return;
	const int32_t victim = target_player(c, u, x, y);
	const bool empty = victim == -1 || victim == u.owner();
	if (!empty) {
		if (!multiplayer(c) && !direct<confirm_war>(c, u, victim, true)) return;
		if (multiplayer(c))
			call_method(c, civ3_player_declare_war, player(c, u32(u.owner())).addr, {u32(victim), 0});
		direct<may_declare_war>(c, u, victim, territory(c, x, y) == victim);
	}
	if (u.container() != -1) call_method(c, civ3_unit_disembark, u.addr, {~0u, ~0u});
	if (static_cast<uint8_t>(call_method(c, civ3_main_screen_watches_unit_at, globals::main_screen, {u32(x), u32(y), u.addr})) &&
	    (empty || !multiplayer(c)))
		direct<animate_cruise_missile>(c, u, x, y);
	if (multiplayer(c)) {
		if (empty)
			call_method(c, civ3_mp_send_missile_tile, globals::mp_object, {u32(u.id()), u32(x), u32(y)});
		else
			call_method(c, civ3_mp_send_missile_bombard, globals::mp_object, {u32(u.id()), u32(direction)});
	} else if (empty) {
		call_method(c, civ3_unit_attack_tile, u.addr, {u32(x), u32(y), 1});
		call_method(c, civ3_unit_despawn, u.addr, {0, 0, 0, 0, 0, 0, 0});
	} else {
		direct<fighter::missile_bombard>(c, the_fighter(c), u, direction);
	}
}

int32_t after_win(Cpu& c, Unit u, int32_t x, int32_t y, int32_t victim) {
	if (!multiplayer(c)) {
		const City city = direct<map::city_at>(c, x, y);
		const bool water = direct<tile::is_water>(c, direct<map::tile_at>(c, x, y));
		const int32_t count = direct<map::count_units_at>(c, x, y, 6, -1, water, -1);
		if (count == 0 && (!city || at_war(c, u.owner(), city.owner()))) {
			direct<capture_units>(c, u, x, y, victim);
			return 2;
		}
		return 3;
	}
	constexpr uint32_t depth = 8;
	const Stack stack{c, c.esp - depth};
	int32_t slot = direct_at<map::in_bounds>(c, depth, the_map(c), x, y)
	                   ? stack.first(direct_at<map::tile_at>(c, depth, x, y), depth) : -1;
	for (; slot != -1; slot = stack.after()) {
		const Unit defender = find_unit(the_unit_list(c), slot);
		if (!defender || defender.addr == find_unit(the_unit_list(c), u.unknown_248()).addr ||
		    direct_at<defence_strength>(c, depth, defender) <= 0) continue;
		const int32_t hp = static_cast<int32_t>(u32(direct_at<max_hit_points>(c, depth, defender)) - u32(defender.damage()));
		if (std::clamp(hp, 0, 9999) == 0) continue;
		const int32_t kind = type_of(c, defender).unit_class();
		if (kind == UnitType::air) continue;
		if (kind == UnitType::sea && !direct_at<tile::is_water>(c, depth, direct_at<map::tile_at>(c, depth, defender.x(), defender.y()))) continue;
		return 3;
	}
	return direct<capture_units>(c, u, x, y, victim) ? 2 : 4;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_check_bombard_target, civ3::units::check_bombard_target);
CIV3_ADAPTER(unit_prepare_bombard, civ3::units::prepare_bombard);
CIV3_ADAPTER(unit_bombard_direction, civ3::units::bombard_direction);
CIV3_ADAPTER(unit_bombard_tile, civ3::units::bombard);
CIV3_ADAPTER(unit_after_win, civ3::units::after_win);
CIV3_ADAPTER(unit_cruise_missile, civ3::units::cruise_missile);
