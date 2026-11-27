// Strike orders and the advance after a battle.

#include "civ3/guest/frame.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/path_finder.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"

#include <algorithm>

namespace {

using civ3::Field;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
UnitType type_of(Unit u) {
	return civ3::the_scenario().unit_types()[u32(u.type())];
}
bool allied(int32_t owner, int32_t other) {
	return other != -1 && (civ3::player(u32(owner)).treaties()[u32(other)] & 4);
}
bool human(int32_t owner) {
	const uint32_t id = civ3::player(u32(owner)).id();
	return civ3::the_game().human_players() & (1u << (id & 31));
}
bool at_war(int32_t owner, int32_t other) {
	return civ3::player(u32(owner)).at_war()[u32(other)] != 0;
}
int32_t target_player(Unit u, int32_t x, int32_t y) {
	int32_t owner = civ3::map::city_owner_at(x, y);
	if (owner == -1) owner = civ3::map::occupier_at(x, y, u.owner(), false);
	return owner;
}
int32_t territory(int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::map::tile_at(x, y).get_territory());
}

} // namespace

namespace civ3::units {

bool check_bombard_target(Unit u, int32_t x, int32_t y) {
	int32_t y_slot_storage = y;
	const bool cruise = has_ability(u, 3);
	if (has_ability(u, 0x10)) {
		const int32_t owner = u.owner();
		const City city = map::city_at(x, y);
		if (city && (city.owner() == owner || allied(owner, city.owner()))) return false;
		// The original checks only the first unit on the tile.
		const Stack stack{civ3::local_view<int32_t>(y_slot_storage).ptr()};
		const Unit first = find_unit(the_unit_list(), map::in_bounds(the_map(), x, y)
		                                                  ? stack.first(map::tile_at(x, y)) : -1);
		return !first || (first.owner() != owner && !allied(owner, first.owner()));
	}
	return civ3::path_finder::find(civ3::the_path_finder(), cruise ? 0x2007u : 0x2207u, x, y, u.owner(), u.id(), 0, 0xfffe, 0xf000001f, true) >= 0;
}

bool prepare_bombard(Unit u, int32_t x, int32_t y) {
	if ((u.status() & 4) && !has_ability(u, 2)) return false;
	if (has_ability(u, 0x10)) {
		nuke(u, x, y);
		return false;
	}
	if (has_ability(u, 3)) {
		cruise_missile(u, x, y);
		return false;
	}
	const int32_t victim = target_player(u, x, y);
	if (victim == -1 || victim == u.owner()) {
		civ3::units::attack_tile(u, x, y, true);
		return false;
	}
	const bool lethal_land = has_ability(u, 0x1b), lethal_sea = has_ability(u, 0x1c);
	if (!civ3::path_finder::tile_defended(x, y, (static_cast<uint8_t>(lethal_land) != 0), (static_cast<uint8_t>(lethal_sea) != 0)) &&
	    !tile::has_city(map::tile_at(x, y))) {
		civ3::units::attack_tile(u, x, y, true);
		return false;
	}
	if (allied(u.owner(), victim)) {
		const int32_t screen = civ3::the_main_screen().screen_player();
		if (screen == u.owner() || screen == victim) {
			civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), u.x(), u.y());
			civ3::ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::civ3::source_literals::str_noalliance_aggression.ptr(), 0);
		}
		return false;
	}
	if (!multiplayer() || !human(u.owner())) {
		if (!confirm_war(u, victim, true)) return false;
		may_declare_war(u, victim, territory(x, y) == victim);
	} else if (!at_war(u.owner(), victim)) {
		civ3::players::declare_war(player(u32(u.owner())), victim, 0);
	}
	return type_of(u).unit_class() != UnitType::air || !try_flying_over_tile(u, x, y);
}

int32_t bombard_direction(Unit u, int32_t x, int32_t y) {
	const UnitType type = type_of(u);
	const int32_t range = type.unit_class() == UnitType::air ? type.operational_range().get() : type.bombard_range().get();
	const uint32_t diameter = u32(range) * 2 + 1;
	const int32_t direction = civ3::map::neighbor_index(civ3::the_map(), u.x(), u.y(), x, y, static_cast<int32_t>(diameter * diameter));
	const int32_t screen = civ3::the_main_screen().screen_player();
	if (type.unit_class() == UnitType::air) {
		if (civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u))
			animate_strike(u, x, y);
		if (multiplayer()) {
			if (civ3::net::is_multiplayer_host())
				net::send_air_bombard(the_mp_object(), u.id(), x, y, direction);
			u.network_ready() = 0;
			return -1;
		}
	} else {
		const Game game = the_game();
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		const bool seen = (game.debug_bits() & 8) ||
		                  static_cast<uint8_t>(civ3::players::sees_tile(player(u32(screen)), u.x(), u.y())) ||
		                  (player(u32(screen)).contact()[u32(u.owner())] & 0x40);
		if (seen && (civ3::game::preferences_for(civ3::the_game(), type.unit_class()) & 0x400) && !multiplayer()) {
			civ3::ui::main_screen_show_tile(civ3::the_main_screen(), x, y);
			u.unknown_1dc() = 1;
			const uint32_t facing = static_cast<uint32_t>(civ3::map::direction(static_cast<int32_t>(u32(x) - u32(u.x())), static_cast<int32_t>(u32(y) - u32(u.y()))));
			play_attack_animation(u, static_cast<int32_t>(facing));
			u.unknown_1dc() = 0;
		}
	}
	return direction;
}

void bombard(Unit u, int32_t x, int32_t y) {
	if (!prepare_bombard(u, x, y)) return;
	if (multiplayer()) u.status() |= 4;
	const int32_t direction = bombard_direction(u, x, y);
	if (direction == -1) return;
	if (type_of(u).actions()[1] & 0x10020000)
		fighter::special_bombard(the_fighter(), u, direction);
	else
		fighter::bombard_tile(the_fighter(), u, direction, -500, -500);
	u.status() |= 4;
	u.moves_used() = static_cast<int32_t>(u32(u.moves_used()) + u32(civ3::the_scenario().rules().road_movement_rate()));
}

void cruise_missile(Unit u, int32_t x, int32_t y) {
	const UnitType type = type_of(u);
	const int32_t range = type.unit_class() == UnitType::air ? type.operational_range().get() : type.bombard_range().get();
	const uint32_t diameter = u32(range) * 2 + 1;
	const int32_t direction = civ3::map::neighbor_index(civ3::the_map(), u.x(), u.y(), x, y, static_cast<int32_t>(diameter * diameter));
	if (direction < 0) return;
	const int32_t victim = target_player(u, x, y);
	const bool empty = victim == -1 || victim == u.owner();
	if (!empty) {
		if (!multiplayer() && !confirm_war(u, victim, true)) return;
		if (multiplayer())
			civ3::players::declare_war(player(u32(u.owner())), victim, 0);
		may_declare_war(u, victim, territory(x, y) == victim);
	}
	if (u.container() != -1) civ3::units::disembark(u, -1, -1);
	if (civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u) &&
	    (empty || !multiplayer()))
		animate_cruise_missile(u, x, y);
	if (multiplayer()) {
		if (empty)
			net::send_missile_tile(the_mp_object(), u.id(), x, y);
		else
			net::send_missile_bombard(the_mp_object(), u.id(), direction);
	} else if (empty) {
		civ3::units::attack_tile(u, x, y, true);
		civ3::units::despawn(u, 0, false, false, false, false, false, false);
	} else {
		fighter::missile_bombard(the_fighter(), u, direction);
	}
}

int32_t after_win(Unit u, int32_t x, int32_t y, int32_t victim) {
	if (!multiplayer()) {
		const City city = map::city_at(x, y);
		const bool water = tile::is_water(map::tile_at(x, y));
		const int32_t count = map::count_units_at(x, y, 6, -1, water, -1);
		if (count == 0 && (!city || at_war(u.owner(), city.owner()))) {
			capture_units(u, x, y, victim);
			return 2;
		}
		return 3;
	}
	civ3::storage_t<int32_t> stack_storage{};
	const Stack stack{civ3::local_view<int32_t>(stack_storage).ptr()};
	int32_t slot = map::in_bounds(the_map(), x, y)
	                   ? stack.first(map::tile_at(x, y)) : -1;
	for (; slot != -1; slot = stack.after()) {
		const Unit defender = find_unit(the_unit_list(), slot);
		if (!defender || defender == find_unit(the_unit_list(), u.opponent()) ||
		    defence_strength(defender) <= 0) continue;
		const int32_t hp = static_cast<int32_t>(u32(max_hit_points(defender)) - u32(defender.damage()));
		if (std::clamp(hp, 0, 9999) == 0) continue;
		const int32_t kind = type_of(defender).unit_class();
		if (kind == UnitType::air) continue;
		if (kind == UnitType::sea && !tile::is_water(map::tile_at(defender.x(), defender.y()))) continue;
		return 3;
	}
	return capture_units(u, x, y, victim) ? 2 : 4;
}

} // namespace civ3::units

