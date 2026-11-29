// The main screen's helpers of the unit commands (civ3/include/civ3/ui/main_screen.h):
// the modes of the commands that take a tile and their cursors, and what
// main_screen_issue_command hands each of the other commands to.

#include "civ3/guest/frame.h"
#include "civ3/net/state.h"
#include "civ3/guest/native.h"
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
#include "civ3/guest/override.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/controls.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

int32_t hot_x(int32_t mode) { return cursor_hot_x()[mode].get(); }
int32_t hot_y(int32_t mode) { return cursor_hot_y()[mode].get(); }

// The mode's target where the mouse is: the tile under it, which the callee
// writes into the local below the return address and the slot of the first
// argument, where the originals have them, and the mode's path to it. Both
// only where the mouse is off the map: the callee answers 1 there, and the
// originals go on only on 1.
void target_under_mouse(MainScreen self) {
	civ3::storage_t<int32_t> tile_y_storage{};

	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	if (!static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(self, self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr())))
		return;
	civ3::ui::main_screen_mode_target(self, tile_x.get(), tile_y.get());
	if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::ui::main_screen_mode_path(self);
}

// The workers' jobs that these commands start where the unit's owner can do
// them (players::can_do_worker_job with `ask`), and the order each gives.
bool can_job(Unit u, int32_t job) {
	return players::can_do_worker_job(player(u.owner()), job, u.x(), u.y(), true);
}

void job_order(Unit u, uint32_t command, int32_t job, int32_t state) {
	if (units::can_perform_command(u, command) && can_job(u, job)) units::set_state(u, state);
}

// The automatic orders of a worker that works its nearest city's tiles
// (state 0x14, its irrigation; 0x19, all its jobs): only for a type of the
// AI's strategy bit 12, of a city of the unit's owner on its landmass.
City nearest_own_city(Unit u) {
	get_popup_form();
	if (!(civ3::scenario::unit_type(u.type()).ai_strategies() >> 12 & 1)) return City::none();
	const Tile tile = map::tile_at(u.x(), u.y());
	const int32_t landmass = static_cast<int16_t>(tile.get_landmass());
	return map::nearest_city(u.x(), u.y(), u.owner(), landmass, -1, -1, City::none());
}

// The mode's cursor (main_screen_mode_cursor), which the commands' helpers
// inline.
void show_mode_cursor(MainScreen self, int32_t mode, int32_t x, int32_t y) {
	// Mode 5's cursor is shown over the mode before it, which it keeps.
	if (self.mode_5()) {
		if (mode == 5) return;
	} else {
		if (mode == self.mode()) return;
		if (mode == 5) {
			self.mode_5() = 1;
			engine::window_set_cursor_image(self.as<Window>(), screen_cursor_sprites()[mode].ptr(), x, y);
			civ3::engine::cursor_update();
			return;
		}
	}
	self.mode() = mode;
	self.mode_5() = 0;
	if (mode)
		engine::window_set_cursor_image(self.as<Window>(), screen_cursor_sprites()[mode].ptr(), x, y);
	else
		civ3::engine::window_set_cursor(self.as<civ3::Window>(), MainScreen::mode_7f00);
	civ3::engine::cursor_update();
}

// A mode entered, with the target of the tile under the mouse where it is
// off the map (target_under_mouse; or, for a mode of a range around (x, y),
// that range shown on the map): what the
// commands' helpers do in their own frames, as the originals inline it, but
// the bombardment's call of the cursor's method (`call_cursor`).
void enter_mode(MainScreen self, int32_t mode, int32_t target, bool call_cursor = false) {
	if (mode != self.mode()) {
		if (call_cursor)
			main_screen_mode_cursor(self, mode, hot_x(mode), hot_y(mode));
		else
			show_mode_cursor(self, mode, hot_x(mode), hot_y(mode));
	}
	self.unknown_4ed4() = target;
	target_under_mouse(self);
}

void enter_mode_range(MainScreen self, int32_t mode, int32_t range, int32_t x, int32_t y) {
	enter_mode(self, mode, range);
	map_range_shown() = 1;
	map_range() = range;
	map_range_x() = x;
	map_range_y() = y;
	self.as<::civ3::Window>().refresh();
}

} // namespace

void main_screen_mode_cursor(MainScreen self, int32_t mode, int32_t x, int32_t y) {
	show_mode_cursor(self, mode, x, y);
}

void main_screen_set_mode(MainScreen self, int32_t mode, int32_t target) { enter_mode(self, mode, target); }

void main_screen_set_mode_range(MainScreen self, int32_t mode, int32_t range, int32_t x, int32_t y) {
	enter_mode_range(self, mode, range, x, y);
}

void main_screen_mode_reset(MainScreen self) {
	const bool range_shown = map_range_shown() != 0;
	if (self.mode()) {
		self.mode() = 0;
		self.mode_5() = 0;
		civ3::engine::window_set_cursor(self.as<civ3::Window>(), MainScreen::mode_7f00);
		civ3::engine::cursor_update();
	}
	self.unknown_4ed4() = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1 (0x004df578).

	civ3::storage_t<int32_t> tile_y_storage{};
	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	if (static_cast<uint32_t>(civ3::ui::main_screen_tile_from_point(self, self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr()))) {
		civ3::ui::main_screen_mode_target(self, tile_x.get(), tile_y.get());
		if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::ui::main_screen_mode_path(self);
	}
	map_range_shown() = 0;
	if (range_shown) self.as<::civ3::Window>().refresh();
}

uint8_t main_screen_mode_target(MainScreen self, int32_t x, int32_t y) {
	const int32_t mode = self.mode();
	if (!mode) {
		self.goto_shown() = 0;
		return 0;
	}
	// The debug key's new unit and the cities' modes take any tile.
	if (mode == 0xc || mode == 0x14 || mode == 0x15) {
		self.goto_shown() = 1;
		return 1;
	}
	const Unit u(self.current_unit());
	if (!u) {
		self.goto_shown() = 0;
		return 0;
	}
	// A tile beyond the mode's range of the unit is no target.
	if (self.unknown_4ed4() >= 0) {
		const Map map = the_map();
		const int32_t dx = map::distance_x(map, x, u.x());
		const int32_t dy = map::distance_y(map, y, u.y());
		if ((dy + dx) / 2 > self.unknown_4ed4()) {
			self.goto_shown() = 0;
			return 1;
		}
	}
	uint8_t valid = 1;
	switch (mode) {
	case 4: valid = units::check_airdrop_target(u, x, y); break;
	case 6: case 7: case 0xf: case 0x10: valid = units::check_bombard_target(u, x, y); break;
	case 8: valid = units::check_airlift_target(u, x, y); break;
	case 0xa: case 0x13: valid = units::check_rebase_target(u, x, y); break;
	case 0xb: case 0x11: valid = units::check_precision_strike_target(u, x, y); break;
	case 0x16: valid = static_cast<uint8_t>(civ3::units::check_teleport_target(u, x, y)); break;
	default: break;
	}
	self.goto_shown() = valid;
	return 1;
}

void main_screen_mode_path(MainScreen self) {
	// A tile that is no target shows mode 5's cursor over the mode.
	if (!self.goto_shown()) {
		if (!self.mode_5() && self.mode() != 5) {
			self.mode_5() = 1;
			engine::window_set_cursor_image(self.as<Window>(), screen_cursor_sprites()[5].ptr(), hot_x(5), hot_y(5));
			civ3::engine::cursor_update();
		}
		return;
	}
	const int32_t mode = self.mode();
	if (self.mode_5() && mode != 5) {
		self.mode_5() = 0;
		if (mode)
			engine::window_set_cursor_image(self.as<Window>(), screen_cursor_sprites()[mode].ptr(), hot_x(mode), hot_y(mode));
		else
			civ3::engine::window_set_cursor(self.as<civ3::Window>(), MainScreen::mode_7f00);
		civ3::engine::cursor_update();
	}
	if (self.mode() == 1 || self.mode() == 0x12) return;
	// The target's marker on the tile under the mouse, the tile and its place
	// on the screen where the original has them (the callees write them).

	civ3::storage_t<int32_t> tile_y_storage{};
	civ3::storage_t<int32_t> tile_x_storage{};
	const Local<int32_t> tile_x = civ3::local_view<int32_t>(tile_x_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	civ3::storage_t<int32_t> sy_storage{};
	civ3::storage_t<int32_t> sx_storage{};
	const Local<int32_t> sx = civ3::local_view<int32_t>(sx_storage), sy = civ3::local_view<int32_t>(sy_storage);
	civ3::ui::main_screen_tile_from_point(self, self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr());
	main_screen_tile_to_point(self, tile_x.get(), tile_y.get(), sx.ptr(), sy.ptr());
	const Surface surface = self.turn_window().surface();
	const uint32_t scale = civ3::the_scenario().map_zoomed() ? 2 : 1;
	civ3::engine::sprite_draw_scaled(art_assets::worked_elsewhere_sprite(), surface, static_cast<uint32_t>(sx.get()), static_cast<uint32_t>(sy.get()), 1, 1, scale, civ3::Palette::none());
}

void main_screen_load(MainScreen, Unit u) {
	if (!units::can_perform_command(u, 0x10000001)) return;
	const Unit transport = units::select_transport(u, u.x(), u.y(), true);
	if (!transport) return;
	if (!civ3::net::is_multiplayer()) {
		units::load(u, transport);
		return;
	}
	// In a network game the host loads it: a person's unit asks for it, the
	// host's own or the AI's on the host is sent.
	if (u.owner() != civ3::the_main_screen().screen_player()) {
		const uint32_t race = static_cast<uint32_t>(player(u.owner()).id());
		if (the_game().human_players() & 1u << (race & 31)) return;
		if (!net::is_multiplayer_host()) return;
	}
	net::send_rebase(the_mp_object(), u.id(), transport.id());
}

void main_screen_build_barricade(MainScreen, Unit u) { job_order(u, 0x20010000, 0xc, 0xe); }
void main_screen_build_airfield(MainScreen, Unit u) { job_order(u, 0x20002000, 9, 0xb); }
void main_screen_build_outpost(MainScreen, Unit u) { job_order(u, 0x20008000, 0xb, 0xd); }
void main_screen_build_radar_tower(MainScreen, Unit u) { job_order(u, 0x20004000, 0xa, 0xc); }

void main_screen_irrigate(MainScreen self, Unit u) {
	if (!units::can_perform_command(u, 0x20000040) || !can_job(u, 1)) return;
	// Where the screen shows the tile and the unit is animated, the
	// irrigation's animation, facing as it did [guess: unknown_20].
	if (civ3::ui::main_screen_tile_on_screen(self, u.x(), u.y(), 0, 0) &&
	    u.animation().holds_art()) {
		u.animation().queued_kind() = 0xf;
		u.animation().direction() = u.animation().unknown_20();
	}
	units::set_state(u, 3);
	if (u.owner() == self.screen_player()) civ3::game::map_music_next_track();
}

// Automated: by the status bit 0x10, kept clear here, its job its own.
void main_screen_automate(MainScreen, Unit u) {
	if (!units::can_perform_command(u, 0x20000800)) return;
	u.automated() = 1;
	u.ai_city() = -1;
	u.status() &= ~0x10u;
}

void main_screen_join_city(MainScreen, Unit u) {
	if (!units::can_perform_command(u, 0x20001000)) return;
	if (const City city = map::city_at(u.x(), u.y())) units::join_city(u, city);
}

// The air missions that take a tile within the type's operational range of
// the unit: the bombing's mode 7, the recon's 9 and the precision strike's 0xb.
void main_screen_bombing(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x30000001))
		enter_mode_range(self, 7, civ3::scenario::unit_type(u.type()).operational_range(), u.x(), u.y());
}

void main_screen_recon(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x30000002))
		enter_mode_range(self, 9, civ3::scenario::unit_type(u.type()).operational_range(), u.x(), u.y());
}

void main_screen_precision_strike(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x30000010))
		enter_mode_range(self, 0xb, civ3::scenario::unit_type(u.type()).operational_range(), u.x(), u.y());
}

// An interception: the order 0xf, its moves all used.
void main_screen_intercept(MainScreen, Unit u) {
	if (!units::can_perform_command(u, 0x30000004)) return;
	units::set_state(u, 0xf);
	u.moves_used() = units::max_move_points(u);
}

// A rebase takes a city in mode 0xa, or 0x13 while J or X issues it.
void main_screen_rebase(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x30000008))
		enter_mode(self, self.joining() ? 0x13 : 0xa, -1);
}

// A sentry that wakes [guess: status bit 0x100], then fortified.
void main_screen_sentry_wait(MainScreen self, Unit u) {
	if (!units::can_perform_command(u, 0x40000001)) return;
	u.status() |= 0x100;
	main_screen_issue_command(self, 4u, u);
}

// The bombardment's mode 0xf: for a unit of ability 0x14 [guess: it
// bombards from afar] any tile, else one within its type's bombard range.
void main_screen_auto_bombard(MainScreen self, Unit u) {
	if (!units::can_perform_command(u, 0x40000002)) return;
	if (units::has_ability(u, 0x14))
		enter_mode(self, 0xf, -1, true);
	else
		enter_mode_range(self, 0xf, civ3::scenario::unit_type(u.type()).bombard_range(), u.x(), u.y());
}

// A road (mode 0x11) or railroad (0x12) to a tile.
void main_screen_road_to_tile(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40000008))
		civ3::ui::main_screen_job_to_tile(self, u, 0x11);
}

void main_screen_railroad_to_tile(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40000010))
		civ3::ui::main_screen_job_to_tile(self, u, 0x12);
}

void main_screen_auto_trade_routes(MainScreen, Unit u) {
	if (units::can_perform_command(u, 0x40000020)) units::set_state(u, 0x15);
}

void main_screen_auto_irrigate(MainScreen, Unit u) {
	if (!units::can_perform_command(u, 0x40000040)) return;
	if (const City city = nearest_own_city(u)) {
		units::set_state(u, 0x14);
		u.ai_city() = city.id();
	}
}

void main_screen_auto_clear_forest(MainScreen, Unit u) {
	if (units::can_perform_command(u, 0x40000080)) units::set_state(u, 0x16);
}

void main_screen_auto_clear_swamp(MainScreen, Unit u) {
	if (units::can_perform_command(u, 0x40000100)) units::set_state(u, 0x17);
}

void main_screen_auto_clear_pollution(MainScreen, Unit u) {
	if (units::can_perform_command(u, 0x40000200)) units::set_state(u, 0x18);
}

// The nearest city's jobs, automated with the status bit 0x10 where they
// leave the terrain's forests and jungles as they are [guess: `save_tiles`].
void main_screen_auto_city_jobs(MainScreen, Unit u, uint8_t save_tiles) {
	const City city = nearest_own_city(u);
	if (!city) return;
	units::set_state(u, 0x19);
	u.ai_city() = city.id();
	if (save_tiles)
		u.status() |= 0x10;
	else
		u.status() &= ~0x10u;
}

void main_screen_auto_city_actions(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40000400)) main_screen_auto_city_jobs(self, u, uint8_t{0});
}

void main_screen_auto_save_city_tiles(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40004000)) main_screen_auto_city_jobs(self, u, uint8_t{1});
}

void main_screen_auto_save_tiles(MainScreen, Unit u) {
	if (!units::can_perform_command(u, 0x40000800)) return;
	u.automated() = 1;
	u.ai_city() = -1;
	u.status() |= 0x10;
}

// The automatic air missions over the tiles within the operational range:
// the bombing's mode 0x10 and the precision strike's 0x11 (0x40002000,
// which units::can_perform_command allows as it does the strike's
// 0x30000010).
void main_screen_auto_air_bombard(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40001000))
		enter_mode_range(self, 0x10, civ3::scenario::unit_type(u.type()).operational_range(), u.x(), u.y());
}

void main_screen_auto_precision_strike(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40002000))
		enter_mode_range(self, 0x11, civ3::scenario::unit_type(u.type()).operational_range(), u.x(), u.y());
}

void main_screen_go_to_city(MainScreen self, Unit u) {
	if (units::can_perform_command(u, 0x40008000))
		civ3::ui::main_screen_go_to_city_popup(self, u);
}

void main_screen_rename_unit(MainScreen self, Unit u) {
	if (!units::can_perform_command(u, 0x40010000)) return;
	civ3::ui::main_screen_name_unit(self, u, 0);
	civ3::cast<::civ3::Window>(self.main_gui()).refresh();
}

} // namespace civ3::ui

