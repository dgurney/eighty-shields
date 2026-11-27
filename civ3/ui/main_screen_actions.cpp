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

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

biq::UnitType type_of(int32_t type) {
	return civ3::the_scenario().unit_types()[u32(type)];
}

// The moves the unit has left, from 0 to 9999, its calls `depth` below the
// entry esp.
int32_t moves_left(Unit u) {
	const int32_t used = u.moves_used();
	return clamp_int(units::max_move_points(u) - used, 0, 9999);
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
gaddr<Unit> listed_unit(int32_t id) {
	const IdList units = the_unit_list();
	if (!units.slots().get() || id > units.last()) return nullptr;
	return units.slots()[u32(id)].object_address().as<Unit>();
}

} // namespace

uint8_t main_screen_move_unit(MainScreen self, Unit u, int32_t direction, uint32_t no_ask) {
	if (direction <= 0) return 0;
	if (!u || !units::max_move_points(u)) return 1;
	// What holds the tile it steps to, which units_holders_toward writes into
	// the frame where the original has it (its holder at 0x10).
	civ3::storage_t<TileHolders> holders_storage{};
	const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
	civ3::units::holders_toward(u, direction, holders.ptr());
	int32_t result = units::can_move_to_adjacent_tile(u, direction, false);
	// 9: a step into a player's territory or units, which the screen player
	// confirms as a war outside a network game.
	bool step;
	if (!multiplayer() && result == 9)
		step = units::confirm_war(u, holders.holder(), true) ||
		       (multiplayer() && result == 9);
	else
		step = result == 0 || (multiplayer() && result == 9);
	if (step) {
		const int32_t x = u.x(), y = u.y();
		// Its last argument as the caller gave it.
		result = units::step(u, direction, false, 0, no_ask != 0);
		if (u.x() == x && u.y() == y && moves_left(u) > 0)
			civ3::cast<::civ3::Window>(self.main_gui()).refresh();
	}
	if (u.owner() == civ3::the_main_screen().screen_player())
		if (const gaddr<const char> key = step_message(result))
			main_screen_map_message(self, u.x(), u.y(), gaddr<const char>(key), 0);
	return 1;
}

void main_screen_unit_action(MainScreen, Unit u, int32_t x, int32_t y, int32_t mode) {
	if (!u) return;
	const int32_t holder = map::holder_at(x, y, -1, true);
	// A precision strike (mode 0x21) or bombardment aimed at the tile, the
	// order given where it can strike there and no one holds it but a player
	// the unit's owner is at war with.
	const bool strike = mode == 0x21;
	if (strike)
		units::precision_strike(u, x, y);
	else
		units::bombard(u, x, y);
	if (!(strike ? units::check_precision_strike_target(u, x, y) : units::check_bombard_target(u, x, y)))
		return;
	if (holder != -1 && !player(u32(u.owner())).is_at_war_with(u32(holder))) return;
	u.bombard_y() = y;
	u.bombard_x() = x;
	units::set_state(u, strike ? 0x21 : mode);
}

void main_screen_unit_target(MainScreen, Unit u, int32_t x, int32_t y, int32_t mode) {
	const Map map = the_map();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return;
	const int32_t dx = map::distance_x(map, x, u.x());
	const int32_t dy = map::distance_y(map, y, u.y());
	if ((dy + dx) / 2 == 0) return;
	// The road, railroad or colony (0x11 to 0x13) to a tile of the unit's
	// landmass, its go-to there.
	const Tile there = map::tile_at(x, y);
	const Tile here = map::tile_at(u.x(), u.y());
	const int32_t landmass = static_cast<int16_t>(here.get_landmass());
	if (static_cast<int16_t>(there.get_landmass()) != landmass) return;
	if (mode != 0x11 && mode != 0x12 && mode != 0x13) return;
	units::set_state(u, mode);
	u.goto_x() = x;
	u.goto_y() = y;
}

uint8_t main_screen_create_unit(MainScreen self, int32_t x, int32_t y) {
	const Player p = player(u32(self.debug_player()));
	const Unit u = players::spawn_unit(p, self.debug_type(), x, y, -1, -1, uint8_t{0}, 0, -1);
	if (!u) return 0;
	u.experience() = self.debug_experience();
	main_screen_draw_tile(self, x, y, 1, 0);
	if (u.owner() == self.screen_player()) main_screen_select_unit(self, u, 0u);
	// A player not in the game yet joins it: tested by its civilization's
	// bit, set by its index's, and its race's.
	const Game game = the_game();
	const int32_t index = self.debug_player();
	if (!(game.player_bits() & 1u << (u32(player(u32(index)).id()) & 31))) {
		game.player_bits() |= 1u << (u32(index) & 31);
		game.races() |= 1u << (u32(player(u32(self.debug_player())).race()) & 31);
	}
	return 1;
}

void main_screen_join(MainScreen self, Unit u, int32_t x, int32_t y, uint8_t like) {
	civ3::storage_t<int32_t> next_storage{};
	// The tile's walk's next slot is the argument slot of `u`, which the
	// original takes for it (0 at first), and the walk's calls go below the
	// frame.
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const int32_t ox = u.x(), oy = u.y();
	const int32_t unit_class = type_of(u.type()).unit_class();
	units::set_escortee(u, -1);
	int32_t previous = u.id();
	next.set(0);
	// The group's leader moves a step toward (x, y), or takes it as its
	// go-to; the units of its tile and class that have moves left, are in
	// no army or transport and have no orders (of its type with `like`)
	// follow it, or where it takes the go-to escort it one behind another.
	const int32_t direction = map::neighbor_index(the_map(), ox, oy, x, y, 9);
	if (direction == -1) {
		units::set_state(u, 0x10);
		u.goto_x() = x;
		u.goto_y() = y;
	} else {
		main_screen_move_unit(the_main_screen(), u, direction, 1u);
	}
	if (map::in_bounds(the_map(), ox, oy)) {
		const units::Stack stack{next.ptr()};
		for (int32_t id = stack.first(map::tile_at(ox, oy)); id != -1; id = stack.after()) {
			const Unit v(the_unit_list().object(id).as<Unit>());
			if (!v || v == u || moves_left(v) <= 0 || type_of(v.type()).unit_class() != unit_class || v.container() != -1 ||
			    (like && v.type() != u.type()) || v.state() != 0 || v.x() != ox || v.y() != oy)
				continue;
			if (direction == -1) {
				v.group_move() = 1;
				units::release_escorters(v);
				units::release_escorters(Unit(the_unit_list().object(previous).as<Unit>()));
				units::set_escortee(Unit(listed_unit(id)), previous);
				engine::debug_trace();
			} else {
				main_screen_move_unit(the_main_screen(), v, direction, 1u);
			}
			previous = id;
		}
	}
	if (direction == -1) {
		u.group_move() = 1;
		u.take_turn();
	}
	civ3::ui::main_gui_reset_group_buttons(civ3::cast<civ3::MainGui>(self.main_gui()));
}

void main_screen_join_air(MainScreen self, Unit u, int32_t x, int32_t y, uint8_t like) {
	civ3::storage_t<int32_t> next_storage{};
	// The tile's walk's next slot is the argument slot of `u`, as in the join.
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const int32_t ux = u.x(), uy = u.y();
	// The aircraft of the tile that can rebase to (x, y), have moves left, are
	// of its class, in no army and have no orders (of its type with `like`)
	// rebase with it.
	if (map::in_bounds(the_map(), ux, uy)) {
		const units::Stack stack{next.ptr()};
		for (int32_t id = stack.first(map::tile_at(ux, uy)); id != -1; id = stack.after()) {
			const Unit v(the_unit_list().object(id).as<Unit>());
			if (!units::check_rebase_target(v, x, y) || !v || moves_left(v) <= 0) continue;
			if (type_of(v.type()).unit_class() != type_of(u.type()).unit_class()) continue;
			if (units::containing_army(v) || (like && v.type() != u.type()) || v.state() != 0) continue;
			units::rebase(v, x, y);
		}
	}
	civ3::ui::main_gui_reset_group_buttons(civ3::cast<civ3::MainGui>(self.main_gui()));
}

void main_screen_draw_tile(MainScreen self, int32_t x, int32_t y, int32_t, int32_t) {
	const Map map = the_map();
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
	if (within(x, left, right) && within(y, top, bottom)) civ3::the_animator().map_redraw() = 1;
}

void main_screen_redraw_explored_tile(MainScreen self, int32_t x, int32_t y) {
	if (!main_screen_tile_on_screen(self, x, y, 0, 0)) return;
	const Tile tile = map::tile_at(x, y);
	const uint32_t seer = u32(player(u32(self.screen_player())).id());
	if (tile.explored() & 1u << (seer & 31)) main_screen_draw_tile(self, x, y, 0, 0);
}

} // namespace civ3::ui

