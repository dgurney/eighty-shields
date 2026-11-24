// The main screen's helpers of the unit commands (civ3/include/civ3/ui/main_screen.h):
// the modes of the commands that take a tile and their cursors, and what
// main_screen_issue_command hands each of the other commands to.

#include "civ3/guest/frame.h"
#include "civ3/guest/native.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/controls.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(worked_elsewhere_marker, worked_elsewhere_sprite, Sprite);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

biq::UnitType type_of(rc::Cpu& c, Unit u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
}

int32_t hot_x(const rc::Cpu& c, int32_t mode) { return cursor_hot_x(c)[u32(mode)].get(); }
int32_t hot_y(const rc::Cpu& c, int32_t mode) { return cursor_hot_y(c)[u32(mode)].get(); }

// The mode's target where the mouse is: the tile under it, which the callee
// writes into the local below the return address and the slot of the first
// argument, where the originals have them, and the mode's path to it. Both
// only where the mouse is off the map: the callee answers 1 there, and the
// originals go on only on 1.
void target_under_mouse(rc::Cpu& c, MainScreen self) {
	constexpr uint32_t depth = 4;
	const Frame frame(c);
	const Local<int32_t> tile_x = frame.local<int32_t>(4), tile_y = frame.arg<int32_t>(0);
	if (!static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
		self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr())))
		return;
	civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
		tile_x.get(), tile_y.get());
	if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::direct_at<civ3::ui::main_screen_mode_path>(c,
		depth, civ3::MainScreen(c, self.addr));
}

// The workers' jobs that these commands start where the unit's owner can do
// them (players::can_do_worker_job with `ask`), and the order each gives.
bool can_job(rc::Cpu& c, Unit u, int32_t job) {
	return direct<players::can_do_worker_job>(c, player(c, u32(u.owner())), job, u.x(), u.y(), true);
}

void job_order(rc::Cpu& c, Unit u, uint32_t command, int32_t job, int32_t state) {
	if (direct<units::can_perform_command>(c, u, command) && can_job(c, u, job)) direct<units::set_state>(c, u, state);
}

// The automatic orders of a worker that works its nearest city's tiles
// (state 0x14, its irrigation; 0x19, all its jobs): only for a type of the
// AI's strategy bit 12, of a city of the unit's owner on its landmass.
uint32_t nearest_own_city(rc::Cpu& c, Unit u) {
	direct<get_popup_form>(c);
	if (!(type_of(c, u).ai_strategies() >> 12 & 1)) return 0;
	const Tile tile = direct<map::tile_at>(c, u.x(), u.y());
	const int32_t landmass = static_cast<int16_t>(::civ3::Tile(c, tile.addr).get_landmass(c));
	return direct<map::nearest_city>(c, u.x(), u.y(), u.owner(), landmass, -1, -1, City(c, 0)).addr;
}


// The mode's cursor (main_screen_mode_cursor), which the commands' helpers
// inline.
void show_mode_cursor(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y) {
	// Mode 5's cursor is shown over the mode before it, which it keeps.
	if (self.mode_5()) {
		if (mode == 5) return;
	} else {
		if (mode == self.mode()) return;
		if (mode == 5) {
			self.mode_5() = 1;
			direct<engine::window_set_cursor_image>(c, Window(c, self.addr), screen_cursor_sprites(c)[u32(mode)].addr, x, y);
			civ3::direct<civ3::engine::cursor_update>(c);
			return;
		}
	}
	self.mode() = mode;
	self.mode_5() = 0;
	if (mode)
		direct<engine::window_set_cursor_image>(c, Window(c, self.addr), screen_cursor_sprites(c)[u32(mode)].addr, x, y);
	else
		civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self.addr), MainScreen::mode_7f00);
	civ3::direct<civ3::engine::cursor_update>(c);
}

// A mode entered, with the target of the tile under the mouse where it is
// off the map (target_under_mouse; or, for a mode of a range around (x, y),
// that range shown on the map): what the
// commands' helpers do in their own frames, as the originals inline it, but
// the bombardment's call of the cursor's method (`call_cursor`).
void enter_mode(rc::Cpu& c, MainScreen self, int32_t mode, int32_t target, bool call_cursor = false) {
	if (mode != self.mode()) {
		if (call_cursor)
			direct<main_screen_mode_cursor>(c, self, mode, hot_x(c, mode), hot_y(c, mode));
		else
			show_mode_cursor(c, self, mode, hot_x(c, mode), hot_y(c, mode));
	}
	self.unknown_4ed4() = target;
	target_under_mouse(c, self);
}

void enter_mode_range(rc::Cpu& c, MainScreen self, int32_t mode, int32_t range, int32_t x, int32_t y) {
	enter_mode(c, self, mode, range);
	map_range_shown(c) = 1;
	map_range(c) = range;
	map_range_x(c) = x;
	map_range_y(c) = y;
	::civ3::Window(c, self.addr).refresh(c);
}

} // namespace

void main_screen_mode_cursor(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y) {
	show_mode_cursor(c, self, mode, x, y);
}

void main_screen_set_mode(rc::Cpu& c, MainScreen self, int32_t mode, int32_t target) { enter_mode(c, self, mode, target); }

void main_screen_set_mode_range(rc::Cpu& c, MainScreen self, int32_t mode, int32_t range, int32_t x, int32_t y) {
	enter_mode_range(c, self, mode, range, x, y);
}

void main_screen_mode_reset(rc::Cpu& c, MainScreen self) {
	const bool range_shown = map_range_shown(c) != 0;
	if (self.mode()) {
		self.mode() = 0;
		self.mode_5() = 0;
		civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self.addr), MainScreen::mode_7f00);
		civ3::direct<civ3::engine::cursor_update>(c);
	}
	self.unknown_4ed4() = -1;
	// The tile under the mouse, where the original has it: x 4 bytes and y 8
	// bytes below the return address. The target is set only where it is off
	// the map, where the callee answers 1 (0x004df578).
	constexpr uint32_t depth = 0x10;
	const Frame frame(c);
	const Local<int32_t> tile_x = frame.local<int32_t>(4), tile_y = frame.local<int32_t>(8);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr),
		self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr()))) {
		civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, civ3::MainScreen(c, self.addr),
			tile_x.get(), tile_y.get());
		if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::direct_at<civ3::ui::main_screen_mode_path>(c,
			depth, civ3::MainScreen(c, self.addr));
	}
	map_range_shown(c) = 0;
	if (range_shown) ::civ3::Window(c, self.addr).refresh(c);
}

uint8_t main_screen_mode_target(rc::Cpu& c, MainScreen self, int32_t x, int32_t y) {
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
	const Unit u(c, self.current_unit());
	if (!u) {
		self.goto_shown() = 0;
		return 0;
	}
	// A tile beyond the mode's range of the unit is no target.
	if (self.unknown_4ed4() >= 0) {
		const Map map = the_map(c);
		const int32_t dx = direct<map::distance_x>(c, map, x, u.x());
		const int32_t dy = direct<map::distance_y>(c, map, y, u.y());
		if ((dy + dx) / 2 > self.unknown_4ed4()) {
			self.goto_shown() = 0;
			return 1;
		}
	}
	uint8_t valid = 1;
	switch (mode) {
	case 4: valid = direct<units::check_airdrop_target>(c, u, x, y); break;
	case 6: case 7: case 0xf: case 0x10: valid = direct<units::check_bombard_target>(c, u, x, y); break;
	case 8: valid = direct<units::check_airlift_target>(c, u, x, y); break;
	case 0xa: case 0x13: valid = direct<units::check_rebase_target>(c, u, x, y); break;
	case 0xb: case 0x11: valid = direct<units::check_precision_strike_target>(c, u, x, y); break;
	case 0x16: valid = static_cast<uint8_t>(civ3::direct<civ3::units::check_teleport_target>(c,
		civ3::Unit(c, u.addr), x, y)); break;
	default: break;
	}
	self.goto_shown() = valid;
	return 1;
}

void main_screen_mode_path(rc::Cpu& c, MainScreen self) {
	// A tile that is no target shows mode 5's cursor over the mode.
	if (!self.goto_shown()) {
		if (!self.mode_5() && self.mode() != 5) {
			self.mode_5() = 1;
			direct<engine::window_set_cursor_image>(c, Window(c, self.addr), screen_cursor_sprites(c)[5].addr, hot_x(c, 5), hot_y(c, 5));
			civ3::direct<civ3::engine::cursor_update>(c);
		}
		return;
	}
	const int32_t mode = self.mode();
	if (self.mode_5() && mode != 5) {
		self.mode_5() = 0;
		if (mode)
			direct<engine::window_set_cursor_image>(c, Window(c, self.addr), screen_cursor_sprites(c)[u32(mode)].addr,
			                                      hot_x(c, mode), hot_y(c, mode));
		else
			civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self.addr), MainScreen::mode_7f00);
		civ3::direct<civ3::engine::cursor_update>(c);
	}
	if (self.mode() == 1 || self.mode() == 0x12) return;
	// The target's marker on the tile under the mouse, the tile and its place
	// on the screen where the original has them (the callees write them).
	constexpr uint32_t depth = 0x18;
	const Frame frame(c);
	const Local<int32_t> tile_x = frame.local<int32_t>(0xc), tile_y = frame.local<int32_t>(0x10);
	const Local<int32_t> sx = frame.local<int32_t>(4), sy = frame.local<int32_t>(8);
	civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, self.addr), self.mouse_x(),
		self.mouse_y(), tile_x.ptr(), tile_y.ptr());
	direct_at<main_screen_tile_to_point>(c, depth, self, tile_x.get(), tile_y.get(), sx.ptr(), sy.ptr());
	const Surface surface = self.turn_window().surface();
	const uint32_t scale = civ3::the_scenario(c).map_zoomed() ? 2 : 1;
	civ3::direct_at<civ3::engine::sprite_draw_scaled>(c, depth, worked_elsewhere_marker(c),
		surface, u32(sx.get()), u32(sy.get()), 1, 1, scale, civ3::Palette(c, 0));
}

void main_screen_load(rc::Cpu& c, MainScreen, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x10000001)) return;
	const Unit transport = direct<units::select_transport>(c, u, u.x(), u.y(), true);
	if (!transport) return;
	if (!civ3::direct<civ3::net::is_multiplayer>(c)) {
		direct<units::load>(c, u, transport);
		return;
	}
	// In a network game the host loads it: a person's unit asks for it, the
	// host's own or the AI's on the host is sent.
	if (u.owner() != civ3::the_main_screen(c).screen_player()) {
		const uint32_t race = u32(player(c, u32(u.owner())).id());
		if (the_game(c).human_players() & 1u << (race & 31)) return;
		if (!direct<net::is_multiplayer_host>(c)) return;
	}
	direct<net::send_rebase>(c, the_mp_object(c), u.id(), transport.id());
}

void main_screen_build_barricade(rc::Cpu& c, MainScreen, Unit u) { job_order(c, u, 0x20010000, 0xc, 0xe); }
void main_screen_build_airfield(rc::Cpu& c, MainScreen, Unit u) { job_order(c, u, 0x20002000, 9, 0xb); }
void main_screen_build_outpost(rc::Cpu& c, MainScreen, Unit u) { job_order(c, u, 0x20008000, 0xb, 0xd); }
void main_screen_build_radar_tower(rc::Cpu& c, MainScreen, Unit u) { job_order(c, u, 0x20004000, 0xa, 0xc); }

void main_screen_irrigate(rc::Cpu& c, MainScreen self, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x20000040) || !can_job(c, u, 1)) return;
	// Where the screen shows the tile and the unit is animated, the
	// irrigation's animation, facing as it did [guess: unknown_20].
	if (civ3::direct<civ3::ui::main_screen_tile_on_screen>(c, civ3::MainScreen(c, self.addr),
		u.x(), u.y(), 0, 0) &&
	    u.animation().holds_art()) {
		u.animation().queued_kind() = 0xf;
		u.animation().direction() = u.animation().unknown_20();
	}
	direct<units::set_state>(c, u, 3);
	if (u.owner() == self.screen_player()) civ3::direct<civ3::game::advisor_close>(c);
}

// Automated: by the status bit 0x10, kept clear here, its job its own.
void main_screen_automate(rc::Cpu& c, MainScreen, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x20000800)) return;
	u.automated() = 1;
	u.ai_city() = -1;
	u.status() &= ~0x10u;
}

void main_screen_join_city(rc::Cpu& c, MainScreen, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x20001000)) return;
	if (const City city = direct<map::city_at>(c, u.x(), u.y())) direct<units::join_city>(c, u, city);
}

// The air missions that take a tile within the type's operational range of
// the unit: the bombing's mode 7, the recon's 9 and the precision strike's 0xb.
void main_screen_bombing(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x30000001))
		enter_mode_range(c, self, 7, type_of(c, u).operational_range(), u.x(), u.y());
}

void main_screen_recon(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x30000002))
		enter_mode_range(c, self, 9, type_of(c, u).operational_range(), u.x(), u.y());
}

void main_screen_precision_strike(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x30000010))
		enter_mode_range(c, self, 0xb, type_of(c, u).operational_range(), u.x(), u.y());
}

// An interception: the order 0xf, its moves all used.
void main_screen_intercept(rc::Cpu& c, MainScreen, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x30000004)) return;
	direct<units::set_state>(c, u, 0xf);
	u.moves_used() = direct<units::max_move_points>(c, u);
}

// A rebase takes a city in mode 0xa, or 0x13 while J or X issues it.
void main_screen_rebase(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x30000008))
		enter_mode(c, self, self.joining() ? 0x13 : 0xa, -1);
}

// A sentry that wakes [guess: status bit 0x100], then fortified.
void main_screen_sentry_wait(rc::Cpu& c, MainScreen self, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x40000001)) return;
	u.status() |= 0x100;
	direct<main_screen_issue_command>(c, self, 4u, u);
}

// The bombardment's mode 0xf: for a unit of ability 0x14 [guess: it
// bombards from afar] any tile, else one within its type's bombard range.
void main_screen_auto_bombard(rc::Cpu& c, MainScreen self, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x40000002)) return;
	if (direct<units::has_ability>(c, u, 0x14))
		enter_mode(c, self, 0xf, -1, true);
	else
		enter_mode_range(c, self, 0xf, type_of(c, u).bombard_range(), u.x(), u.y());
}

// A road (mode 0x11) or railroad (0x12) to a tile.
void main_screen_road_to_tile(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000008))
		civ3::direct<civ3::ui::main_screen_job_to_tile>(c, civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr),
			0x11);
}

void main_screen_railroad_to_tile(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000010))
		civ3::direct<civ3::ui::main_screen_job_to_tile>(c, civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr),
			0x12);
}

void main_screen_auto_trade_routes(rc::Cpu& c, MainScreen, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000020)) direct<units::set_state>(c, u, 0x15);
}

void main_screen_auto_irrigate(rc::Cpu& c, MainScreen, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x40000040)) return;
	if (const uint32_t city = nearest_own_city(c, u)) {
		direct<units::set_state>(c, u, 0x14);
		u.ai_city() = City(c, city).id();
	}
}

void main_screen_auto_clear_forest(rc::Cpu& c, MainScreen, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000080)) direct<units::set_state>(c, u, 0x16);
}

void main_screen_auto_clear_swamp(rc::Cpu& c, MainScreen, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000100)) direct<units::set_state>(c, u, 0x17);
}

void main_screen_auto_clear_pollution(rc::Cpu& c, MainScreen, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000200)) direct<units::set_state>(c, u, 0x18);
}

// The nearest city's jobs, automated with the status bit 0x10 where they
// leave the terrain's forests and jungles as they are [guess: `save_tiles`].
void main_screen_auto_city_jobs(rc::Cpu& c, MainScreen, Unit u, uint8_t save_tiles) {
	const uint32_t city = nearest_own_city(c, u);
	if (!city) return;
	direct<units::set_state>(c, u, 0x19);
	u.ai_city() = City(c, city).id();
	if (save_tiles)
		u.status() |= 0x10;
	else
		u.status() &= ~0x10u;
}

void main_screen_auto_city_actions(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40000400)) direct<main_screen_auto_city_jobs>(c, self, u, uint8_t{0});
}

void main_screen_auto_save_city_tiles(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40004000)) direct<main_screen_auto_city_jobs>(c, self, u, uint8_t{1});
}

void main_screen_auto_save_tiles(rc::Cpu& c, MainScreen, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x40000800)) return;
	u.automated() = 1;
	u.ai_city() = -1;
	u.status() |= 0x10;
}

// The automatic air missions over the tiles within the operational range:
// the bombing's mode 0x10 and the precision strike's 0x11 (0x40002000,
// which units::can_perform_command allows as it does the strike's
// 0x30000010).
void main_screen_auto_air_bombard(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40001000))
		enter_mode_range(c, self, 0x10, type_of(c, u).operational_range(), u.x(), u.y());
}

void main_screen_auto_precision_strike(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40002000))
		enter_mode_range(c, self, 0x11, type_of(c, u).operational_range(), u.x(), u.y());
}

void main_screen_go_to_city(rc::Cpu& c, MainScreen self, Unit u) {
	if (direct<units::can_perform_command>(c, u, 0x40008000))
		civ3::direct<civ3::ui::main_screen_go_to_city_popup>(c, civ3::MainScreen(c, self.addr),
			civ3::Unit(c, u.addr));
}

void main_screen_rename_unit(rc::Cpu& c, MainScreen self, Unit u) {
	if (!direct<units::can_perform_command>(c, u, 0x40010000)) return;
	civ3::direct<civ3::ui::main_screen_name_unit>(c, civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr), 0);
	::civ3::Window(c, self.main_gui().addr).refresh(c);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_mode_cursor, civ3::ui::main_screen_mode_cursor);
CIV3_ADAPTER(main_screen_set_mode, civ3::ui::main_screen_set_mode);
CIV3_ADAPTER(main_screen_set_mode_range, civ3::ui::main_screen_set_mode_range);
CIV3_ADAPTER(main_screen_mode_reset, civ3::ui::main_screen_mode_reset);
CIV3_ADAPTER(main_screen_mode_target, civ3::ui::main_screen_mode_target);
CIV3_ADAPTER(main_screen_mode_path, civ3::ui::main_screen_mode_path);
CIV3_ADAPTER(main_screen_load, civ3::ui::main_screen_load);
CIV3_ADAPTER(main_screen_build_barricade, civ3::ui::main_screen_build_barricade);
CIV3_ADAPTER(main_screen_build_airfield, civ3::ui::main_screen_build_airfield);
CIV3_ADAPTER(main_screen_build_outpost, civ3::ui::main_screen_build_outpost);
CIV3_ADAPTER(main_screen_build_radar_tower, civ3::ui::main_screen_build_radar_tower);
CIV3_ADAPTER(main_screen_irrigate, civ3::ui::main_screen_irrigate);
CIV3_ADAPTER(main_screen_automate, civ3::ui::main_screen_automate);
CIV3_ADAPTER(main_screen_join_city, civ3::ui::main_screen_join_city);
CIV3_ADAPTER(main_screen_bombing, civ3::ui::main_screen_bombing);
CIV3_ADAPTER(main_screen_recon, civ3::ui::main_screen_recon);
CIV3_ADAPTER(main_screen_precision_strike, civ3::ui::main_screen_precision_strike);
CIV3_ADAPTER(main_screen_intercept, civ3::ui::main_screen_intercept);
CIV3_ADAPTER(main_screen_rebase, civ3::ui::main_screen_rebase);
CIV3_ADAPTER(main_screen_sentry_wait, civ3::ui::main_screen_sentry_wait);
CIV3_ADAPTER(main_screen_auto_bombard, civ3::ui::main_screen_auto_bombard);
CIV3_ADAPTER(main_screen_road_to_tile, civ3::ui::main_screen_road_to_tile);
CIV3_ADAPTER(main_screen_railroad_to_tile, civ3::ui::main_screen_railroad_to_tile);
CIV3_ADAPTER(main_screen_auto_trade_routes, civ3::ui::main_screen_auto_trade_routes);
CIV3_ADAPTER(main_screen_auto_irrigate, civ3::ui::main_screen_auto_irrigate);
CIV3_ADAPTER(main_screen_auto_clear_forest, civ3::ui::main_screen_auto_clear_forest);
CIV3_ADAPTER(main_screen_auto_clear_swamp, civ3::ui::main_screen_auto_clear_swamp);
CIV3_ADAPTER(main_screen_auto_clear_pollution, civ3::ui::main_screen_auto_clear_pollution);
CIV3_ADAPTER(main_screen_auto_city_jobs, civ3::ui::main_screen_auto_city_jobs);
CIV3_ADAPTER(main_screen_auto_city_actions, civ3::ui::main_screen_auto_city_actions);
CIV3_ADAPTER(main_screen_auto_save_city_tiles, civ3::ui::main_screen_auto_save_city_tiles);
CIV3_ADAPTER(main_screen_auto_save_tiles, civ3::ui::main_screen_auto_save_tiles);
CIV3_ADAPTER(main_screen_auto_air_bombard, civ3::ui::main_screen_auto_air_bombard);
CIV3_ADAPTER(main_screen_auto_precision_strike, civ3::ui::main_screen_auto_precision_strike);
CIV3_ADAPTER(main_screen_go_to_city, civ3::ui::main_screen_go_to_city);
CIV3_ADAPTER(main_screen_rename_unit, civ3::ui::main_screen_rename_unit);
