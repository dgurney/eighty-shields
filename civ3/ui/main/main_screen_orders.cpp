// The main screen's helpers of the unit commands (civ3/include/civ3/ui/main_screen.h):
// the modes of the commands that take a tile and their cursors, and what
// MainScreen::issue_command hands each of the other commands to.

#include "civ3/globals.h"
#include "civ3/net/state.h"
#include "civ3/by_value.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/exe_names.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/controls.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

int32_t hot_x(int32_t mode) { return cursor_hot_x()[mode]; }
int32_t hot_y(int32_t mode) { return cursor_hot_y()[mode]; }

// The mode's target where the mouse is: the tile under it, which the callee
// writes into the local below the return address and the slot of the first
// argument, where the originals have them, and the mode's path to it. Both
// only where the mouse is off the map: the callee answers 1 there, and the
// originals go on only on 1.
void target_under_mouse(MainScreen* self) {
	int32_t tile_y_storage{};

	int32_t tile_x_storage{};
	int32_t& tile_x = tile_x_storage, &tile_y = tile_y_storage;
	if (!static_cast<uint32_t>(self->tile_from_point(self->mouse_x, self->mouse_y, &tile_x, &tile_y)))
		return;
	self->mode_target(tile_x, tile_y);
	if (self->mode && self->mode != MainScreen::mode_7f00) self->mode_path();
}

// The workers' jobs that these commands start where the unit's owner can do
// them (players::can_do_worker_job with `ask`), and the order each gives.
bool can_job(Unit* u, int32_t job) {
	return player(civ3::game_state, u->owner)->can_do_worker_job(civ3::game_state, job, u->x, u->y, true);
}

void job_order(Unit* u, uint32_t command, int32_t job, int32_t state) {
	if (u->can_perform_command(civ3::game_state, command) && can_job(u, job)) u->set_state(civ3::game_state, state);
}

// The automatic orders of a worker that works its nearest city's tiles
// (state 0x14, its irrigation; 0x19, all its jobs): only for a type of the
// AI's strategy bit 12, of a city of the unit's owner on its landmass.
City* nearest_own_city(Unit* u) {
	get_popup_form();
	if (!(civ3::scenario::unit_type(civ3::game_state, u->type)->ai_strategies >> 12 & 1)) return nullptr;
	Tile* tile = map::tile_at(civ3::game_state, u->x, u->y);
	const int32_t landmass = static_cast<int16_t>(tile->get_landmass());
	return map::nearest_city(civ3::game_state, u->x, u->y, u->owner, landmass, -1, -1, nullptr);
}

// The mode's cursor (MainScreen::mode_cursor), which the commands' helpers
// inline.
void show_mode_cursor(MainScreen* self, int32_t mode, int32_t x, int32_t y) {
	// Mode 5's cursor is shown over the mode before it, which it keeps.
	if (self->mode_5) {
		if (mode == 5) return;
	} else {
		if (mode == self->mode) return;
		if (mode == 5) {
			self->mode_5 = 1;
			static_cast<Window*>(self)->Window::set_cursor_image(&screen_cursor_sprites()[mode], x, y);
			civ3::engine::cursor_update();
			return;
		}
	}
	self->mode = mode;
	self->mode_5 = 0;
	if (mode)
		static_cast<Window*>(self)->Window::set_cursor_image(&screen_cursor_sprites()[mode], x, y);
	else
		static_cast<civ3::Window*>(self)->Window::set_cursor(MainScreen::mode_7f00);
	civ3::engine::cursor_update();
}

// A mode entered, with the target of the tile under the mouse where it is
// off the map (target_under_mouse; or, for a mode of a range around (x, y),
// that range shown on the map): what the
// commands' helpers do in their own frames, as the originals inline it, but
// the bombardment's call of the cursor's method (`call_cursor`).
void enter_mode(MainScreen* self, int32_t mode, int32_t target, bool call_cursor = false) {
	if (mode != self->mode) {
		if (call_cursor)
			self->mode_cursor(mode, hot_x(mode), hot_y(mode));
		else
			show_mode_cursor(self, mode, hot_x(mode), hot_y(mode));
	}
	self->unknown_4ed4 = target;
	target_under_mouse(self);
}

void enter_mode_range(MainScreen* self, int32_t mode, int32_t range, int32_t x, int32_t y) {
	enter_mode(self, mode, range);
	map_range_shown() = 1;
	map_range() = range;
	map_range_x() = x;
	map_range_y() = y;
	static_cast<::civ3::Window*>(self)->refresh();
}

} // namespace

} // namespace civ3::ui

void civ3::MainScreen::mode_cursor(int32_t mode, int32_t x, int32_t y) {
	MainScreen* self = this;
	ui::show_mode_cursor(self, mode, x, y);
}

void civ3::MainScreen::set_mode(int32_t mode, int32_t target) {
	MainScreen* self = this;
	ui::enter_mode(self, mode, target);
}

void civ3::MainScreen::set_mode_range(int32_t mode, int32_t range, int32_t x, int32_t y) {
	MainScreen* self = this;
	ui::enter_mode_range(self, mode, range, x, y);
}

void civ3::MainScreen::mode_reset() {
	MainScreen* self = this;
	const bool range_shown = map_range_shown() != 0;
	if (self->mode) {
		self->mode = 0;
		self->mode_5 = 0;
		static_cast<civ3::Window*>(self)->Window::set_cursor(MainScreen::mode_7f00);
		civ3::engine::cursor_update();
	}
	self->unknown_4ed4 = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1 (0x004df578).

	int32_t tile_y_storage{};
	int32_t tile_x_storage{};
	int32_t& tile_x = tile_x_storage, &tile_y = tile_y_storage;
	if (static_cast<uint32_t>(self->tile_from_point(self->mouse_x, self->mouse_y, &tile_x, &tile_y))) {
		self->mode_target(tile_x, tile_y);
		if (self->mode && self->mode != MainScreen::mode_7f00) self->mode_path();
	}
	map_range_shown() = 0;
	if (range_shown) static_cast<::civ3::Window*>(self)->refresh();
}

uint8_t civ3::MainScreen::mode_target(int32_t x, int32_t y) {
	MainScreen* self = this;
	const int32_t mode = self->mode;
	if (!mode) {
		self->goto_shown = 0;
		return 0;
	}
	// The debug key's new unit and the cities' modes take any tile.
	if (mode == 0xc || mode == 0x14 || mode == 0x15) {
		self->goto_shown = 1;
		return 1;
	}
	Unit* u(self->current_unit_holder.current_unit);
	if (!u) {
		self->goto_shown = 0;
		return 0;
	}
	// A tile beyond the mode's range of the unit is no target.
	if (self->unknown_4ed4 >= 0) {
		Map* map = &the_map();
		const int32_t dx = map->distance_x(x, u->x);
		const int32_t dy = map->distance_y(y, u->y);
		if ((dy + dx) / 2 > self->unknown_4ed4) {
			self->goto_shown = 0;
			return 1;
		}
	}
	uint8_t valid = 1;
	switch (mode) {
	case 4: valid = u->check_airdrop_target(civ3::game_state, x, y); break;
	case 6: case 7: case 0xf: case 0x10: valid = u->check_bombard_target(civ3::game_state, x, y); break;
	case 8: valid = u->check_airlift_target(civ3::game_state, x, y); break;
	case 0xa: case 0x13: valid = u->check_rebase_target(civ3::game_state, x, y); break;
	case 0xb: case 0x11: valid = u->check_precision_strike_target(civ3::game_state, x, y); break;
	case 0x16: valid = static_cast<uint8_t>(u->check_teleport_target(civ3::game_state, x, y)); break;
	default: break;
	}
	self->goto_shown = valid;
	return 1;
}

void civ3::MainScreen::mode_path() {
	MainScreen* self = this;
	// A tile that is no target shows mode 5's cursor over the mode.
	if (!self->goto_shown) {
		if (!self->mode_5 && self->mode != 5) {
			self->mode_5 = 1;
			static_cast<Window*>(self)->Window::set_cursor_image(&screen_cursor_sprites()[5], ui::hot_x(5), ui::hot_y(5));
			civ3::engine::cursor_update();
		}
		return;
	}
	const int32_t mode = self->mode;
	if (self->mode_5 && mode != 5) {
		self->mode_5 = 0;
		if (mode)
			static_cast<Window*>(self)->Window::set_cursor_image(&screen_cursor_sprites()[mode], ui::hot_x(mode), ui::hot_y(mode));
		else
			static_cast<civ3::Window*>(self)->Window::set_cursor(MainScreen::mode_7f00);
		civ3::engine::cursor_update();
	}
	if (self->mode == 1 || self->mode == 0x12) return;
	// The target's marker on the tile under the mouse, the tile and its place
	// on the screen where the original has them (the callees write them).

	int32_t tile_y_storage{};
	int32_t tile_x_storage{};
	int32_t& tile_x = tile_x_storage, &tile_y = tile_y_storage;
	int32_t sy_storage{};
	int32_t sx_storage{};
	int32_t& sx = sx_storage, &sy = sy_storage;
	self->tile_from_point(self->mouse_x, self->mouse_y, &tile_x, &tile_y);
	self->tile_to_point(tile_x, tile_y, &sx, &sy);
	Surface* surface = &self->turn_window;
	const uint32_t scale = civ3::the_scenario().map_zoomed ? 2 : 1;
	art_assets::worked_elsewhere_sprite().draw_scaled(surface, static_cast<uint32_t>(sx), static_cast<uint32_t>(sy), 1, 1, scale, nullptr);
}

void civ3::MainScreen::load(Unit* u) {
	if (!u->can_perform_command(civ3::game_state, 0x10000001)) return;
	Unit* transport = u->select_transport(civ3::game_state, u->x, u->y, true);
	if (!transport) return;
	if (!civ3::net::is_multiplayer()) {
		u->load(civ3::game_state, transport);
		return;
	}
	// In a network game the host loads it: a person's unit asks for it, the
	// host's own or the AI's on the host is sent.
	if (u->owner != civ3::the_main_screen().screen_player) {
		const uint32_t race = static_cast<uint32_t>(player(civ3::game_state, u->owner)->id);
		if (the_game().human_players & 1u << (race & 31)) return;
		if (!net::is_multiplayer_host()) return;
	}
	the_mp_object().MpObject::send_rebase(u->id, transport->id);
}

void civ3::MainScreen::build_barricade(Unit* u) {
	ui::job_order(u, 0x20010000, 0xc, 0xe);
}

void civ3::MainScreen::build_airfield(Unit* u) {
	ui::job_order(u, 0x20002000, 9, 0xb);
}

void civ3::MainScreen::build_outpost(Unit* u) {
	ui::job_order(u, 0x20008000, 0xb, 0xd);
}

void civ3::MainScreen::build_radar_tower(Unit* u) {
	ui::job_order(u, 0x20004000, 0xa, 0xc);
}

void civ3::MainScreen::irrigate(Unit* u) {
	MainScreen* self = this;
	if (!u->can_perform_command(civ3::game_state, 0x20000040) || !ui::can_job(u, 1)) return;
	// Where the screen shows the tile and the unit is animated, the
	// irrigation's animation, facing as it did [guess: unknown_20].
	if (self->tile_on_screen(u->x, u->y, 0, 0) &&
	    u->animation.holds_art) {
		u->animation.queued_kind = 0xf;
		u->animation.direction = u->animation.playing_direction;
	}
	u->set_state(civ3::game_state, 3);
	if (u->owner == self->screen_player) civ3::game::map_music_next_track(civ3::game_state);
}

// Automated: by the status bit 0x10, kept clear here, its job its own.
void civ3::MainScreen::automate(Unit* u) {
	if (!u->can_perform_command(civ3::game_state, 0x20000800)) return;
	u->automated = 1;
	u->ai_city = -1;
	u->status &= ~0x10u;
}

void civ3::MainScreen::join_city(Unit* u) {
	if (!u->can_perform_command(civ3::game_state, 0x20001000)) return;
	if (City* city = map::city_at(civ3::game_state, u->x, u->y)) u->join_city(civ3::game_state, city);
}

// The air missions that take a tile within the type's operational range of
// the unit: the bombing's mode 7, the recon's 9 and the precision strike's 0xb.
void civ3::MainScreen::bombing(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x30000001))
		ui::enter_mode_range(self, 7, civ3::scenario::unit_type(civ3::game_state, u->type)->operational_range, u->x, u->y);
}

void civ3::MainScreen::recon(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x30000002))
		ui::enter_mode_range(self, 9, civ3::scenario::unit_type(civ3::game_state, u->type)->operational_range, u->x, u->y);
}

void civ3::MainScreen::precision_strike(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x30000010))
		ui::enter_mode_range(self, 0xb, civ3::scenario::unit_type(civ3::game_state, u->type)->operational_range, u->x, u->y);
}

// An interception: the order 0xf, its moves all used.
void civ3::MainScreen::intercept(Unit* u) {
	if (!u->can_perform_command(civ3::game_state, 0x30000004)) return;
	u->set_state(civ3::game_state, 0xf);
	u->moves_used = u->max_move_points(civ3::game_state);
}

// A rebase takes a city in mode 0xa, or 0x13 while J or X issues it.
void civ3::MainScreen::rebase(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x30000008))
		ui::enter_mode(self, self->joining ? 0x13 : 0xa, -1);
}

// A sentry that wakes [guess: status bit 0x100], then fortified.
void civ3::MainScreen::sentry_wait(Unit* u) {
	MainScreen* self = this;
	if (!u->can_perform_command(civ3::game_state, 0x40000001)) return;
	u->status |= 0x100;
	self->issue_command(4u, u);
}

// The bombardment's mode 0xf: for a unit of ability 0x14 [guess: it
// bombards from afar] any tile, else one within its type's bombard range.
void civ3::MainScreen::auto_bombard(Unit* u) {
	MainScreen* self = this;
	if (!u->can_perform_command(civ3::game_state, 0x40000002)) return;
	if (u->has_ability(civ3::game_state, 0x14))
		ui::enter_mode(self, 0xf, -1, true);
	else
		ui::enter_mode_range(self, 0xf, civ3::scenario::unit_type(civ3::game_state, u->type)->bombard_range, u->x, u->y);
}

// A road (mode 0x11) or railroad (0x12) to a tile.
void civ3::MainScreen::road_to_tile(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40000008))
		self->job_to_tile(u, 0x11);
}

void civ3::MainScreen::railroad_to_tile(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40000010))
		self->job_to_tile(u, 0x12);
}

void civ3::MainScreen::auto_trade_routes(Unit* u) {
	if (u->can_perform_command(civ3::game_state, 0x40000020)) u->set_state(civ3::game_state, 0x15);
}

void civ3::MainScreen::auto_irrigate(Unit* u) {
	if (!u->can_perform_command(civ3::game_state, 0x40000040)) return;
	if (City* city = ui::nearest_own_city(u)) {
		u->set_state(civ3::game_state, 0x14);
		u->ai_city = city->id;
	}
}

void civ3::MainScreen::auto_clear_forest(Unit* u) {
	if (u->can_perform_command(civ3::game_state, 0x40000080)) u->set_state(civ3::game_state, 0x16);
}

void civ3::MainScreen::auto_clear_swamp(Unit* u) {
	if (u->can_perform_command(civ3::game_state, 0x40000100)) u->set_state(civ3::game_state, 0x17);
}

void civ3::MainScreen::auto_clear_pollution(Unit* u) {
	if (u->can_perform_command(civ3::game_state, 0x40000200)) u->set_state(civ3::game_state, 0x18);
}

// The nearest city's jobs, automated with the status bit 0x10 where they
// leave the terrain's forests and jungles as they are [guess: `save_tiles`].
void civ3::MainScreen::auto_city_jobs(Unit* u, uint8_t save_tiles) {
	City* city = ui::nearest_own_city(u);
	if (!city) return;
	u->set_state(civ3::game_state, 0x19);
	u->ai_city = city->id;
	if (save_tiles)
		u->status |= 0x10;
	else
		u->status &= ~0x10u;
}

void civ3::MainScreen::auto_city_actions(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40000400)) self->auto_city_jobs(u, uint8_t{0});
}

void civ3::MainScreen::auto_save_city_tiles(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40004000)) self->auto_city_jobs(u, uint8_t{1});
}

void civ3::MainScreen::auto_save_tiles(Unit* u) {
	if (!u->can_perform_command(civ3::game_state, 0x40000800)) return;
	u->automated = 1;
	u->ai_city = -1;
	u->status |= 0x10;
}

// The automatic air missions over the tiles within the operational range:
// the bombing's mode 0x10 and the precision strike's 0x11 (0x40002000,
// which units::can_perform_command allows as it does the strike's
// 0x30000010).
void civ3::MainScreen::auto_air_bombard(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40001000))
		ui::enter_mode_range(self, 0x10, civ3::scenario::unit_type(civ3::game_state, u->type)->operational_range, u->x, u->y);
}

void civ3::MainScreen::auto_precision_strike(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40002000))
		ui::enter_mode_range(self, 0x11, civ3::scenario::unit_type(civ3::game_state, u->type)->operational_range, u->x, u->y);
}

void civ3::MainScreen::go_to_city(Unit* u) {
	MainScreen* self = this;
	if (u->can_perform_command(civ3::game_state, 0x40008000))
		self->go_to_city_popup(u);
}

void civ3::MainScreen::rename_unit(Unit* u) {
	MainScreen* self = this;
	if (!u->can_perform_command(civ3::game_state, 0x40010000)) return;
	self->name_unit(u, 0);
	static_cast<::civ3::Window*>(&self->main_gui)->refresh();
}

