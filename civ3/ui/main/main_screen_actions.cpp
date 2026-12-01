#include "civ3/engine/debug_trace.h"
#include "civ3/globals.h"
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
#include "civ3/exe_names.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

int32_t moves_left(Unit* u) {
	const int32_t used = u->moves_used;
	return clamp_int(u->max_move_points(civ3::game_state) - used, 0, 9999);
}

// Script message keys for units::step failure codes 3..8.
const char* step_message(int32_t result) {
	switch (result) {
	case 3: return ::civ3::source_literals::str_combatconquer.ptr();
	case 4: return ::civ3::source_literals::str_landconquer.ptr();
	case 5: case 6: return ::civ3::source_literals::str_notamphib.ptr();
	case 7: return ::civ3::source_literals::str_noncombatant.ptr();
	case 8: return ::civ3::source_literals::str_blitzlimit.ptr();
	default: return 0;
	}
}

// Direct unit lookup (caller guarantees non-negative id).
Unit* listed_unit(int32_t id) {
	IdList* units = &the_unit_list();
	if (!units->slots || id > units->last) return nullptr;
	return static_cast<Unit*>(units->slots[id].object_address());
}

} // namespace

} // namespace civ3::ui

uint8_t civ3::MainScreen::move_unit(Unit* u, int32_t direction, uint32_t no_ask) {
	MainScreen* self = this;
	if (direction <= 0) return 0;
	if (!u || !u->max_move_points(civ3::game_state)) return 1;
	TileHolders holders_storage{};
	TileHolders* holders = &holders_storage;
	u->holders_toward(civ3::game_state, direction, holders);
	int32_t result = u->can_move_to_adjacent_tile(civ3::game_state, direction, false);
	// Result 9: entering another player's territory or units; confirm war in SP.
	bool step;
	if (!civ3::net::is_multiplayer() && result == 9)
		step = u->confirm_war(civ3::game_state, holders->holder, true) ||
		       (civ3::net::is_multiplayer() && result == 9);
	else
		step = result == 0 || (civ3::net::is_multiplayer() && result == 9);
	if (step) {
		const int32_t x = u->x, y = u->y;
		result = u->step_toward(civ3::game_state, direction, false, 0, no_ask != 0);
		if (u->x == x && u->y == y && ui::moves_left(u) > 0)
			static_cast<::civ3::Window*>(&self->main_gui)->refresh();
	}
	if (u->owner == civ3::the_main_screen().screen_player)
		if (const char* const key = ui::step_message(result))
			self->map_message(u->x, u->y, static_cast<const char*>(key), 0);
	return 1;
}

void civ3::MainScreen::unit_action(Unit* u, int32_t x, int32_t y, int32_t mode) {
	if (!u) return;
	const int32_t holder = map::holder_at(civ3::game_state, x, y, -1, true);
	const bool strike = mode == 0x21;
	if (strike)
		u->precision_strike(civ3::game_state, x, y);
	else
		u->bombard(civ3::game_state, x, y);
	if (!(strike ? u->check_precision_strike_target(civ3::game_state, x, y) : u->check_bombard_target(civ3::game_state, x, y)))
		return;
	if (holder != -1 && !player(civ3::game_state, u->owner)->is_at_war_with(static_cast<uint32_t>(holder))) return;
	u->bombard_y = y;
	u->bombard_x = x;
	u->set_state(civ3::game_state, strike ? 0x21 : mode);
}

void civ3::MainScreen::unit_target(Unit* u, int32_t x, int32_t y, int32_t mode) {
	Map* map = &the_map();
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return;
	const int32_t dx = map->distance_x(x, u->x);
	const int32_t dy = map->distance_y(y, u->y);
	if ((dy + dx) / 2 == 0) return;
	// Road, railroad, or colony-to-tile (modes 0x11..0x13) on the same landmass.
	Tile* there = map::tile_at(civ3::game_state, x, y);
	Tile* here = map::tile_at(civ3::game_state, u->x, u->y);
	const int32_t landmass = static_cast<int16_t>(here->get_landmass());
	if (static_cast<int16_t>(there->get_landmass()) != landmass) return;
	if (mode != 0x11 && mode != 0x12 && mode != 0x13) return;
	u->set_state(civ3::game_state, mode);
	u->goto_x = x;
	u->goto_y = y;
}

uint8_t civ3::MainScreen::create_unit(int32_t x, int32_t y) {
	MainScreen* self = this;
	Player* p = player(civ3::game_state, self->debug_player);
	Unit* u = p->spawn_unit(civ3::game_state, self->debug_type, x, y, -1, -1, uint8_t{0}, 0, -1);
	if (!u) return 0;
	u->experience = self->debug_experience;
	self->draw_tile(x, y, 1, 0);
	if (u->owner == self->screen_player) self->select_unit(u, 0u);
	// Activate inactive player: tested by player ID bit, set by index and race bits.
	Game* game = &the_game();
	const int32_t index = self->debug_player;
	if (!(game->player_bits & 1u << (static_cast<uint32_t>(player(civ3::game_state, index)->id) & 31))) {
		game->player_bits |= 1u << (static_cast<uint32_t>(index) & 31);
		game->races |= 1u << (static_cast<uint32_t>(player(civ3::game_state, self->debug_player)->race) & 31);
	}
	return 1;
}

void civ3::MainScreen::join(Unit* u, int32_t x, int32_t y, uint8_t like) {
	MainScreen* self = this;
	int32_t next{};
	const int32_t ox = u->x, oy = u->y;
	const int32_t unit_class = civ3::scenario::unit_type(civ3::game_state, u->type)->unit_class;
	u->set_escortee(civ3::game_state, -1);
	int32_t previous = u->id;
	next = 0;
	const int32_t direction = the_map().neighbor_index(ox, oy, x, y, 9);
	if (direction == -1) {
		u->set_state(civ3::game_state, 0x10);
		u->goto_x = x;
		u->goto_y = y;
	} else {
		the_main_screen().move_unit(u, direction, 1u);
	}
	if (the_map().in_bounds(ox, oy)) {
		const units::Stack stack{&next};
		for (int32_t id = stack.first(civ3::game_state, map::tile_at(civ3::game_state, ox, oy)); id != -1; id = stack.after(civ3::game_state)) {
			Unit* v(static_cast<Unit*>(the_unit_list().object(id)));
			if (!v || v == u || ui::moves_left(v) <= 0 || civ3::scenario::unit_type(civ3::game_state, v->type)->unit_class != unit_class || v->container != -1 ||
			    (like && v->type != u->type) || v->state != 0 || v->x != ox || v->y != oy)
				continue;
			if (direction == -1) {
				v->group_move = 1;
				v->release_escorters(civ3::game_state);
				static_cast<Unit*>(the_unit_list().object(previous))->release_escorters(civ3::game_state);
				ui::listed_unit(id)->set_escortee(civ3::game_state, previous);
				engine::debug_trace();
			} else {
				the_main_screen().move_unit(v, direction, 1u);
			}
			previous = id;
		}
	}
	if (direction == -1) {
		u->group_move = 1;
		u->take_turn(civ3::game_state);
	}
	static_cast<civ3::MainGui*>(&self->main_gui)->reset_group_buttons();
}

void civ3::MainScreen::join_air(Unit* u, int32_t x, int32_t y, uint8_t like) {
	MainScreen* self = this;
	int32_t next{};
	const int32_t ux = u->x, uy = u->y;
	if (the_map().in_bounds(ux, uy)) {
		const units::Stack stack{&next};
		for (int32_t id = stack.first(civ3::game_state, map::tile_at(civ3::game_state, ux, uy)); id != -1; id = stack.after(civ3::game_state)) {
			Unit* v(static_cast<Unit*>(the_unit_list().object(id)));
			if (!v->check_rebase_target(civ3::game_state, x, y) || !v || ui::moves_left(v) <= 0) continue;
			if (civ3::scenario::unit_type(civ3::game_state, v->type)->unit_class != civ3::scenario::unit_type(civ3::game_state, u->type)->unit_class) continue;
			if (v->containing_army(civ3::game_state) || (like && v->type != u->type) || v->state != 0) continue;
			v->rebase(civ3::game_state, x, y);
		}
	}
	static_cast<civ3::MainGui*>(&self->main_gui)->reset_group_buttons();
}

void civ3::MainScreen::draw_tile(int32_t x, int32_t y, int32_t, int32_t) {
	MainScreen* self = this;
	Map* map = &the_map();
	const uint32_t wraps = map->wrap_flags;
	const int32_t width = map->width, height = map->height;
	const auto wrap = [](bool on, int32_t v, int32_t size) { return on && v < 0 ? size + v : on && v >= size ? v - size : v; };
	const int32_t left = wrap(wraps & Map::wraps_x, self->screen_tile_left, width);
	const int32_t right = wrap(wraps & Map::wraps_x, self->screen_tile_right, width);
	const int32_t top = wrap(wraps & Map::wraps_y, self->screen_tile_top, height);
	const int32_t bottom = wrap(wraps & Map::wraps_y, self->screen_tile_bottom, height);
	// Mark map for redraw if tile falls within the visible (possibly wrapped) viewport.
	const auto within = [](int32_t v, int32_t first, int32_t last) {
		return first < last ? v >= first && v <= last : v >= first || v <= last;
	};
	if (within(x, left, right) && within(y, top, bottom)) civ3::the_animator().map_redraw = 1;
}

void civ3::MainScreen::redraw_explored_tile(int32_t x, int32_t y) {
	MainScreen* self = this;
	if (!self->tile_on_screen(x, y, 0, 0)) return;
	Tile* tile = map::tile_at(civ3::game_state, x, y);
	const uint32_t seer = static_cast<uint32_t>(player(civ3::game_state, self->screen_player)->id);
	if (tile->explored & 1u << (seer & 31)) self->draw_tile(x, y, 0, 0);
}

