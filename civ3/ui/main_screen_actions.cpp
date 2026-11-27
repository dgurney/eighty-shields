// What the main screen's clicks and keys have the units do
// (civ3/include/civ3/ui/main_screen.h): a unit's step, the orders a mode's
// click gives, the debug key's new unit, the group's moves, and the redraw
// of a tile shown.

#include "civ3/engine/debug_trace.h"
#include "civ3/guest/frame.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/animator.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }

biq::UnitType type_of(rc::Cpu& c, int32_t type) {
	return civ3::the_scenario(c).unit_types()[u32(type)];
}

// The moves the unit has left, from 0 to 9999, its calls `depth` below the
// entry esp.
int32_t moves_left(rc::Cpu& c, Unit u, uint32_t depth) {
	const int32_t used = u.moves_used();
	return direct_at<clamp_int>(c, depth, direct_at<units::max_move_points>(c, depth, u) - used, 0, 9999);
}

// The script's keys of why a step was not taken (units::step's results 3 to
// 8): the conquest of a city by a fight or by land, a step that needs an
// amphibious unit, a non-combatant's and the blitz's limit.
gaddr<const char> step_message(int32_t result) {
	switch (result) {
	case 3: return ::civ3::source_literals::str_combatconquer.ptr();
	case 4: return ::civ3::source_literals::str_landconquer.ptr();
	case 5: case 6: return ::civ3::source_literals::str_notamphib.ptr();
	case 7: return ::civ3::source_literals::str_noncombatant.ptr();
	case 8: return ::civ3::source_literals::str_blitzlimit.ptr();
	default: return 0;
	}
}

// The world's unit list's unit of `id`, as the originals inline its look-up
// where they know the id is not negative.
gaddr<Unit> listed_unit(rc::Cpu& c, int32_t id) {
	const IdList units = the_unit_list(c);
	if (!units.slots().get() || id > units.last()) return nullptr;
	return units.slots()[u32(id)].object_address().as<Unit>();
}

} // namespace

uint8_t main_screen_move_unit(rc::Cpu& c, MainScreen self, Unit u, int32_t direction, uint32_t no_ask) {
	if (direction <= 0) return 0;
	if (!u || !direct_at<units::max_move_points>(c, 0x24, u)) return 1;
	// What holds the tile it steps to, which units_holders_toward writes into
	// the frame where the original has it (its holder at 0x10).
	constexpr uint32_t depth = 0x24;
	civ3::storage_t<TileHolders> holders_storage{};
	const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
	civ3::direct_at<civ3::units::holders_toward>(c, depth, u, direction, holders.ptr());
	int32_t result = direct_at<units::can_move_to_adjacent_tile>(c, depth, u, direction, false);
	// 9: a step into a player's territory or units, which the screen player
	// confirms as a war outside a network game.
	bool step;
	if (!multiplayer(c, depth) && result == 9)
		step = direct_at<units::confirm_war>(c, depth, u, holders.holder(), true) ||
		       (multiplayer(c, depth) && result == 9);
	else
		step = result == 0 || (multiplayer(c, depth) && result == 9);
	if (step) {
		const int32_t x = u.x(), y = u.y();
		// Its last argument as the caller gave it.
		result = direct_at<units::step>(c, depth, u, direction, false, 0, no_ask != 0);
		if (u.x() == x && u.y() == y && moves_left(c, u, depth) > 0)
			civ3::cast<::civ3::Window>(c, self.main_gui()).refresh_at(c, depth);
	}
	if (u.owner() == civ3::the_main_screen(c).screen_player())
		if (const gaddr<const char> key = step_message(result))
			direct_at<main_screen_map_message>(c, depth, self, u.x(), u.y(), gaddr<const char>(key), 0);
	return 1;
}

void main_screen_unit_action(rc::Cpu& c, MainScreen, Unit u, int32_t x, int32_t y, int32_t mode) {
	if (!u) return;
	const int32_t holder = direct<map::holder_at>(c, x, y, -1, true);
	// A precision strike (mode 0x21) or bombardment aimed at the tile, the
	// order given where it can strike there and no one holds it but a player
	// the unit's owner is at war with.
	const bool strike = mode == 0x21;
	if (strike)
		direct<units::precision_strike>(c, u, x, y);
	else
		direct<units::bombard>(c, u, x, y);
	if (!(strike ? direct<units::check_precision_strike_target>(c, u, x, y) : direct<units::check_bombard_target>(c, u, x, y)))
		return;
	if (holder != -1 && !player(c, u32(u.owner())).is_at_war_with(u32(holder))) return;
	u.bombard_y() = y;
	u.bombard_x() = x;
	direct<units::set_state>(c, u, strike ? 0x21 : mode);
}

void main_screen_unit_target(rc::Cpu& c, MainScreen, Unit u, int32_t x, int32_t y, int32_t mode) {
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return;
	const int32_t dx = direct<map::distance_x>(c, map, x, u.x());
	const int32_t dy = direct<map::distance_y>(c, map, y, u.y());
	if ((dy + dx) / 2 == 0) return;
	// The road, railroad or colony (0x11 to 0x13) to a tile of the unit's
	// landmass, its go-to there.
	const Tile there = direct<map::tile_at>(c, x, y);
	const Tile here = direct<map::tile_at>(c, u.x(), u.y());
	const int32_t landmass = static_cast<int16_t>(here.get_landmass(c));
	if (static_cast<int16_t>(there.get_landmass(c)) != landmass) return;
	if (mode != 0x11 && mode != 0x12 && mode != 0x13) return;
	direct<units::set_state>(c, u, mode);
	u.goto_x() = x;
	u.goto_y() = y;
}

uint8_t main_screen_create_unit(rc::Cpu& c, MainScreen self, int32_t x, int32_t y) {
	const Player p = player(c, u32(self.debug_player()));
	const Unit u = direct<players::spawn_unit>(c, p, self.debug_type(), x, y, -1, -1, uint8_t{0}, 0, -1);
	if (!u) return 0;
	u.experience() = self.debug_experience();
	direct<main_screen_draw_tile>(c, self, x, y, 1, 0);
	if (u.owner() == self.screen_player()) direct<main_screen_select_unit>(c, self, u, 0u);
	// A player not in the game yet joins it: tested by its civilization's
	// bit, set by its index's, and its race's.
	const Game game = the_game(c);
	const int32_t index = self.debug_player();
	if (!(game.player_bits() & 1u << (u32(player(c, u32(index)).id()) & 31))) {
		game.player_bits() |= 1u << (u32(index) & 31);
		game.races() |= 1u << (u32(player(c, u32(self.debug_player())).race()) & 31);
	}
	return 1;
}

void main_screen_join(rc::Cpu& c, MainScreen self, Unit u, int32_t x, int32_t y, uint8_t like) {
	civ3::storage_t<int32_t> next_storage{};
	// The tile's walk's next slot is the argument slot of `u`, which the
	// original takes for it (0 at first), and the walk's calls go below the
	// frame.
	constexpr uint32_t depth = 0x24;
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const int32_t ox = u.x(), oy = u.y();
	const int32_t unit_class = type_of(c, u.type()).unit_class();
	direct_at<units::set_escortee>(c, depth, u, -1);
	int32_t previous = u.id();
	next.set(0);
	// The group's leader moves a step toward (x, y), or takes it as its
	// go-to; the units of its tile and class that have moves left, are in
	// no army or transport and have no orders (of its type with `like`)
	// follow it, or where it takes the go-to escort it one behind another.
	const int32_t direction = direct_at<map::neighbor_index>(c, depth, the_map(c), ox, oy, x, y, 9);
	if (direction == -1) {
		direct_at<units::set_state>(c, depth, u, 0x10);
		u.goto_x() = x;
		u.goto_y() = y;
	} else {
		direct_at<main_screen_move_unit>(c, depth, the_main_screen(c), u, direction, 1u);
	}
	if (direct_at<map::in_bounds>(c, depth, the_map(c), ox, oy)) {
		const units::Stack stack{c, next.ptr()};
		for (int32_t id = stack.first(direct_at<map::tile_at>(c, depth, ox, oy), depth); id != -1; id = stack.after()) {
			const Unit v(c, the_unit_list(c).object(id).as<Unit>());
			if (!v || v == u || moves_left(c, v, depth) <= 0 || type_of(c, v.type()).unit_class() != unit_class || v.container() != -1 ||
			    (like && v.type() != u.type()) || v.state() != 0 || v.x() != ox || v.y() != oy)
				continue;
			if (direction == -1) {
				v.group_move() = 1;
				direct_at<units::release_escorters>(c, depth, v);
				direct_at<units::release_escorters>(c, depth, Unit(c, the_unit_list(c).object(previous).as<Unit>()));
				direct_at<units::set_escortee>(c, depth, Unit(c, listed_unit(c, id)), previous);
				direct_at<engine::debug_trace>(c, depth);
			} else {
				direct_at<main_screen_move_unit>(c, depth, the_main_screen(c), v, direction, 1u);
			}
			previous = id;
		}
	}
	if (direction == -1) {
		u.group_move() = 1;
		u.take_turn_at(c, depth);
	}
	civ3::direct_at<civ3::ui::main_gui_reset_group_buttons>(c, depth,
		civ3::cast<civ3::MainGui>(c, self.main_gui()));
}

void main_screen_join_air(rc::Cpu& c, MainScreen self, Unit u, int32_t x, int32_t y, uint8_t like) {
	civ3::storage_t<int32_t> next_storage{};
	// The tile's walk's next slot is the argument slot of `u`, as in the join.
	constexpr uint32_t depth = 0x14;
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const int32_t ux = u.x(), uy = u.y();
	// The aircraft of the tile that can rebase to (x, y), have moves left, are
	// of its class, in no army and have no orders (of its type with `like`)
	// rebase with it.
	if (direct_at<map::in_bounds>(c, depth, the_map(c), ux, uy)) {
		const units::Stack stack{c, next.ptr()};
		for (int32_t id = stack.first(direct_at<map::tile_at>(c, depth, ux, uy), depth); id != -1; id = stack.after()) {
			const Unit v(c, the_unit_list(c).object(id).as<Unit>());
			if (!direct_at<units::check_rebase_target>(c, depth, v, x, y) || !v || moves_left(c, v, depth) <= 0) continue;
			if (type_of(c, v.type()).unit_class() != type_of(c, u.type()).unit_class()) continue;
			if (direct_at<units::containing_army>(c, depth, v) || (like && v.type() != u.type()) || v.state() != 0) continue;
			direct_at<units::rebase>(c, depth, v, x, y);
		}
	}
	civ3::direct_at<civ3::ui::main_gui_reset_group_buttons>(c, depth,
		civ3::cast<civ3::MainGui>(c, self.main_gui()));
}

void main_screen_draw_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t, int32_t) {
	const Map map = the_map(c);
	const uint32_t wraps = map.wrap_flags();
	const int32_t width = map.width(), height = map.height();
	const auto wrap = [](bool on, int32_t v, int32_t size) { return on && v < 0 ? size + v : on && v >= size ? v - size : v; };
	const int32_t left = wrap(wraps & Map::wraps_x, self.screen_tile_left(), width);
	const int32_t right = wrap(wraps & Map::wraps_x, self.screen_tile_right(), width);
	const int32_t top = wrap(wraps & Map::wraps_y, self.screen_tile_top(), height);
	const int32_t bottom = wrap(wraps & Map::wraps_y, self.screen_tile_bottom(), height);
	// Within the tiles shown, which run across the edge where the first is
	// past the last: the map to be drawn anew.
	const auto within = [](int32_t v, int32_t first, int32_t last) {
		return first < last ? v >= first && v <= last : v >= first || v <= last;
	};
	if (within(x, left, right) && within(y, top, bottom)) civ3::the_animator(c).map_redraw() = 1;
}

void main_screen_redraw_explored_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y) {
	if (!direct<main_screen_tile_on_screen>(c, self, x, y, 0, 0)) return;
	const Tile tile = direct<map::tile_at>(c, x, y);
	const uint32_t seer = u32(player(c, u32(self.screen_player())).id());
	if (tile.explored() & 1u << (seer & 31)) direct<main_screen_draw_tile>(c, self, x, y, 0, 0);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_move_unit, civ3::ui::main_screen_move_unit);
CIV3_ADAPTER(main_screen_unit_action, civ3::ui::main_screen_unit_action);
CIV3_ADAPTER(main_screen_unit_target, civ3::ui::main_screen_unit_target);
CIV3_ADAPTER(main_screen_create_unit, civ3::ui::main_screen_create_unit);
CIV3_ADAPTER(main_screen_join, civ3::ui::main_screen_join);
CIV3_ADAPTER(main_screen_join_air, civ3::ui::main_screen_join_air);
CIV3_ADAPTER(main_screen_draw_tile, civ3::ui::main_screen_draw_tile);
CIV3_ADAPTER(main_screen_redraw_explored_tile, civ3::ui::main_screen_redraw_explored_tile);
