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
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }
UnitType type_of(const Cpu& c, Unit u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
}
bool allied(const Cpu& c, int32_t owner, int32_t other) {
	return other != -1 && (civ3::player(c, u32(owner)).treaties()[u32(other)] & 4);
}
bool human(const Cpu& c, int32_t owner) {
	const uint32_t id = civ3::player(c, u32(owner)).id();
	return civ3::the_game(c).human_players() & (1u << (id & 31));
}
bool at_war(const Cpu& c, int32_t owner, int32_t other) {
	return civ3::player(c, u32(owner)).at_war()[u32(other)] != 0;
}
int32_t target_player(Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t owner = civ3::direct<civ3::map::city_owner_at>(c, x, y);
	if (owner == -1) owner = civ3::direct<civ3::map::occupier_at>(c, x, y, u.owner(), false);
	return owner;
}
int32_t territory(Cpu& c, int32_t x, int32_t y) {
	return static_cast<uint8_t>(::civ3::Tile(c, civ3::direct<civ3::map::tile_at>(c, x, y).addr).get_territory(c));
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
		const Stack stack{c, civ3::Frame(c).arg<int32_t>(1).ptr()};
		const Unit first = find_unit(the_unit_list(c), direct<map::in_bounds>(c, the_map(c), x, y)
		                                                  ? stack.first(direct<map::tile_at>(c, x, y), 0) : -1);
		return !first || (first.owner() != owner && !allied(c, owner, first.owner()));
	}
	return civ3::direct<civ3::path_finder::find>(c, civ3::the_path_finder(c),
		cruise ? 0x2007u : 0x2207u, x, y, u.owner(), u.id(), 0, 0xfffe, 0xf000001f, true) >= 0;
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
		civ3::direct<civ3::units::attack_tile>(c, u, x, y, true);
		return false;
	}
	const bool lethal_land = direct<has_ability>(c, u, 0x1b), lethal_sea = direct<has_ability>(c, u, 0x1c);
	if (!civ3::direct<civ3::path_finder::tile_defended>(c, x, y,
		(static_cast<uint8_t>(lethal_land) != 0), (static_cast<uint8_t>(lethal_sea) != 0)) &&
	    !direct<tile::has_city>(c, direct<map::tile_at>(c, x, y))) {
		civ3::direct<civ3::units::attack_tile>(c, u, x, y, true);
		return false;
	}
	if (allied(c, u.owner(), victim)) {
		const int32_t screen = civ3::the_main_screen(c).screen_player();
		if (screen == u.owner() || screen == victim) {
			civ3::direct<civ3::ui::main_screen_redraw_explored_tile>(c, civ3::the_main_screen(c),
				u.x(), u.y());
			civ3::direct<civ3::ui::main_screen_map_message>(c, civ3::the_main_screen(c), u.x(),
				u.y(), ::civ3::source_literals::str_noalliance_aggression.ptr().addr, 0);
		}
		return false;
	}
	if (!multiplayer(c) || !human(c, u.owner())) {
		if (!direct<confirm_war>(c, u, victim, true)) return false;
		direct<may_declare_war>(c, u, victim, territory(c, x, y) == victim);
	} else if (!at_war(c, u.owner(), victim)) {
		civ3::direct<civ3::players::declare_war>(c, civ3::Player(c, player(c, u32(u.owner())).addr), victim, 0);
	}
	return type_of(c, u).unit_class() != UnitType::air || !direct<try_flying_over_tile>(c, u, x, y);
}

int32_t bombard_direction(Cpu& c, Unit u, int32_t x, int32_t y) {
	const UnitType type = type_of(c, u);
	const int32_t range = type.unit_class() == UnitType::air ? type.operational_range().get() : type.bombard_range().get();
	const uint32_t diameter = u32(range) * 2 + 1;
	const int32_t direction = civ3::direct<civ3::map::neighbor_index>(c,
		civ3::the_map(c), u.x(), u.y(), x, y, static_cast<int32_t>(diameter * diameter));
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	if (type.unit_class() == UnitType::air) {
		if (civ3::direct<civ3::ui::main_screen_watches_unit_at>(c,
			civ3::the_main_screen(c), x, y, u))
			direct<animate_strike>(c, u, x, y);
		if (multiplayer(c)) {
			if (civ3::direct<civ3::net::is_multiplayer_host>(c))
				direct<net::send_air_bombard>(c, the_mp_object(c), u.id(), x, y, direction);
			u.network_ready() = 0;
			return -1;
		}
	} else {
		const Game game = the_game(c);
		if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
		const bool seen = (game.debug_bits() & 8) ||
		                  static_cast<uint8_t>(civ3::direct<civ3::players::sees_tile>(c,
							civ3::Player(c, player(c, u32(screen)).addr), u.x(), u.y())) ||
		                  (player(c, u32(screen)).contact()[u32(u.owner())] & 0x40);
		if (seen && (civ3::direct<civ3::game::preferences_for>(c, civ3::the_game(c), type.unit_class()) & 0x400) && !multiplayer(c)) {
			civ3::direct<civ3::ui::main_screen_show_tile>(c, civ3::the_main_screen(c), x, y);
			u.unknown_1dc() = 1;
			const uint32_t facing = static_cast<uint32_t>(civ3::direct<civ3::map::direction>(c, static_cast<int32_t>(u32(x) - u32(u.x())),
				static_cast<int32_t>(u32(y) - u32(u.y()))));
			direct<play_attack_animation>(c, u, static_cast<int32_t>(facing));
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
	u.moves_used() = static_cast<int32_t>(u32(u.moves_used()) + u32(civ3::the_scenario(c).rules().road_movement_rate()));
}

void cruise_missile(Cpu& c, Unit u, int32_t x, int32_t y) {
	const UnitType type = type_of(c, u);
	const int32_t range = type.unit_class() == UnitType::air ? type.operational_range().get() : type.bombard_range().get();
	const uint32_t diameter = u32(range) * 2 + 1;
	const int32_t direction = civ3::direct<civ3::map::neighbor_index>(c,
		civ3::the_map(c), u.x(), u.y(), x, y, static_cast<int32_t>(diameter * diameter));
	if (direction < 0) return;
	const int32_t victim = target_player(c, u, x, y);
	const bool empty = victim == -1 || victim == u.owner();
	if (!empty) {
		if (!multiplayer(c) && !direct<confirm_war>(c, u, victim, true)) return;
		if (multiplayer(c))
			civ3::direct<civ3::players::declare_war>(c, civ3::Player(c, player(c, u32(u.owner())).addr), victim, 0);
		direct<may_declare_war>(c, u, victim, territory(c, x, y) == victim);
	}
	if (u.container() != -1) civ3::direct<civ3::units::disembark>(c, u, -1, -1);
	if (civ3::direct<civ3::ui::main_screen_watches_unit_at>(c,
		civ3::the_main_screen(c), x, y, u) &&
	    (empty || !multiplayer(c)))
		direct<animate_cruise_missile>(c, u, x, y);
	if (multiplayer(c)) {
		if (empty)
			direct<net::send_missile_tile>(c, the_mp_object(c), u.id(), x, y);
		else
			direct<net::send_missile_bombard>(c, the_mp_object(c), u.id(), direction);
	} else if (empty) {
		civ3::direct<civ3::units::attack_tile>(c, u, x, y, true);
		civ3::direct<civ3::units::despawn>(c, u, 0, false, false, false, false, false, false);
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
	const Stack stack{c, civ3::Frame(c).local<int32_t>(depth).ptr()};
	int32_t slot = direct_at<map::in_bounds>(c, depth, the_map(c), x, y)
	                   ? stack.first(direct_at<map::tile_at>(c, depth, x, y), depth) : -1;
	for (; slot != -1; slot = stack.after()) {
		const Unit defender = find_unit(the_unit_list(c), slot);
		if (!defender || defender.addr == find_unit(the_unit_list(c), u.opponent()).addr ||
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
