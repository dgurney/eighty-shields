//! The main screen's helpers of the unit commands, the modes of the
//! commands that take a tile and their cursors, and what
//! MainScreen::issue_command hands each of the other commands to.

use civ3_engine::regions::WindowId;
use civ3_game::city::CityRef;
use civ3_game::interface::Network;
use civ3_game::map::map::city_at;
use civ3_game::map::map_queries::nearest_city;
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::player::Player;
use civ3_game::state::{map, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::message_pump::cursor_update;
use crate::main::main_gui::sprite_onto;
use crate::main_screen::MainScreen;
use crate::popup::popup::get_popup_form;
use crate::state::UiCx;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainScreen {
	cx.ui.windows.part::<MainScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(id)
}

fn hot_x(cx: &UiCx<'_>, mode: i32) -> i32 {
	cx.ui.cursor_hot_x[mode as usize]
}

fn hot_y(cx: &UiCx<'_>, mode: i32) -> i32 {
	cx.ui.cursor_hot_y[mode as usize]
}

/// The mode's cursor sprite set on the screen, with its hot spot.
fn set_cursor_image(cx: &mut UiCx<'_>, id: WindowId, mode: i32, x: i32, y: i32) {
	let sprite = cx.ui.cursor_sprites[mode as usize];
	Window::set_cursor_image(cx, id, Some(sprite), x, y);
}

/// The mode's target where the mouse is: the tile under it and the mode's
/// path to it, both only where the mouse is off the map (the callee
/// answers 1 there, and the originals go on only on 1).
pub(crate) fn target_under_mouse(cx: &mut UiCx<'_>, id: WindowId) {
	let (mut tile_x, mut tile_y) = (0, 0);
	let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
	if MainScreen::tile_from_point(cx, id, mouse_x, mouse_y, &mut tile_x, &mut tile_y) as u32 == 0 {
		return;
	}
	MainScreen::mode_target(cx, id, tile_x, tile_y);
	let mode = screen(cx, id).mode;
	if mode != 0 && mode != MainScreen::mode_7f00 {
		MainScreen::mode_path(cx, id);
	}
}

/// Whether the unit's owner can do the workers' job at its tile
/// (players::can_do_worker_job with `ask`).
fn can_job(cx: &mut UiCx<'_>, u: UnitRef, job: i32) -> bool {
	let (owner, x, y) = (cx.gs.units[u].owner, cx.gs.units[u].x, cx.gs.units[u].y);
	Player::can_do_worker_job(&mut cx.rules(), owner, job, x, y, true)
}

fn can(cx: &mut UiCx<'_>, u: UnitRef, command: u32) -> bool {
	Unit::can_perform_command(&mut cx.rules(), u, command)
}

/// The job's order given where the unit can carry out the command and its
/// owner can do the job.
fn job_order(cx: &mut UiCx<'_>, u: UnitRef, command: u32, job: i32, state: i32) {
	if can(cx, u, command) && can_job(cx, u, job) {
		Unit::set_state(&mut cx.rules(), u, state);
	}
}

/// The nearest city of the unit's owner on its landmass, for a type of the
/// AI's strategy bit 12 [guess: a worker], whose tiles the automatic
/// orders work (state 0x14, its irrigation; 0x19, all its jobs).
fn nearest_own_city(cx: &mut UiCx<'_>, u: UnitRef) -> Option<CityRef> {
	get_popup_form(cx);
	let unit = &cx.gs.units[u];
	if (scenario::unit_type(cx.gs, unit.r#type).ai_strategies >> 12) & 1 == 0 {
		return None;
	}
	let (x, y, owner) = (unit.x, unit.y, unit.owner);
	let landmass = i32::from(cx.gs.tiles[map::tile_at(cx.gs, x, y)].get_landmass());
	nearest_city(cx.gs, x, y, owner, landmass, -1, -1, None)
}

/// A mode entered, with the target of the tile under the mouse where it is
/// off the map: what the commands' helpers do in their own frames, as the
/// originals inline it.
fn enter_mode(cx: &mut UiCx<'_>, id: WindowId, mode: i32, target: i32) {
	if mode != screen(cx, id).mode {
		let (x, y) = (hot_x(cx, mode), hot_y(cx, mode));
		MainScreen::mode_cursor(cx, id, mode, x, y);
	}
	screen_mut(cx, id).unknown_4ed4 = target;
	target_under_mouse(cx, id);
}

/// A mode of a range around (x, y) entered, which the map shows.
fn enter_mode_range(cx: &mut UiCx<'_>, id: WindowId, mode: i32, range: i32, x: i32, y: i32) {
	enter_mode(cx, id, mode, range);
	let renderer = &mut cx.gs.scenario.map.renderer;
	renderer.range_shown = 1;
	renderer.range = range;
	renderer.range_x = x;
	renderer.range_y = y;
	dispatch::refresh(cx, id);
}

/// The type's operational range of the unit, of its air missions.
fn operational_range(cx: &UiCx<'_>, u: UnitRef) -> i32 {
	scenario::unit_type(cx.gs, cx.gs.units[u].r#type).operational_range
}

impl MainScreen {
	/// The mode of a command that takes a tile (MainScreen::mode) and its
	/// cursor (0x004d8620): the cursor sprite of the mode, with its hot spot
	/// at (x, y), or the arrow for mode 0. Mode 5's cursor is shown over the
	/// mode before it, which MainScreen::mode_5 says and which keeps its
	/// own.
	pub fn mode_cursor(cx: &mut UiCx<'_>, id: WindowId, mode: i32, x: i32, y: i32) {
		let s = screen(cx, id);
		if s.mode_5 != 0 {
			if mode == 5 {
				return;
			}
		} else {
			if mode == s.mode {
				return;
			}
			if mode == 5 {
				screen_mut(cx, id).mode_5 = 1;
				set_cursor_image(cx, id, mode, x, y);
				cursor_update(cx);
				return;
			}
		}
		let s = screen_mut(cx, id);
		s.mode = mode;
		s.mode_5 = 0;
		if mode != 0 {
			set_cursor_image(cx, id, mode, x, y);
		} else {
			Window::set_cursor(cx, id, MainScreen::mode_7f00);
		}
		cursor_update(cx);
	}

	/// A mode entered (0x004d8790), with its cursor, `target` [guess: the
	/// range of its target, or -1] and the target of the tile under the
	/// mouse where it is off the map.
	pub fn set_mode(cx: &mut UiCx<'_>, id: WindowId, mode: i32, target: i32) {
		enter_mode(cx, id, mode, target);
	}

	/// A mode of a range around (x, y) entered (0x004d8690), which the map
	/// shows.
	pub fn set_mode_range(cx: &mut UiCx<'_>, id: WindowId, mode: i32, range: i32, x: i32, y: i32) {
		enter_mode_range(cx, id, mode, range, x, y);
	}

	/// The mode ended (0x004df510): the arrow, the target of the tile under
	/// the mouse where it is off the map (0x004df578) and the range taken
	/// off the map.
	pub fn mode_reset(cx: &mut UiCx<'_>, id: WindowId) {
		let range_shown = cx.gs.scenario.map.renderer.range_shown != 0;
		if screen(cx, id).mode != 0 {
			let s = screen_mut(cx, id);
			s.mode = 0;
			s.mode_5 = 0;
			Window::set_cursor(cx, id, MainScreen::mode_7f00);
			cursor_update(cx);
		}
		screen_mut(cx, id).unknown_4ed4 = -1;
		target_under_mouse(cx, id);
		cx.gs.scenario.map.renderer.range_shown = 0;
		if range_shown {
			dispatch::refresh(cx, id);
		}
	}

	/// Whether the mode's target is the tile (x, y) for the selected unit,
	/// in goto_shown (0x004dc2a0): 0 without a mode or unit. The debug key's
	/// new unit and the cities' modes take any tile; a tile beyond the
	/// mode's range of the unit is no target (but 1).
	pub fn mode_target(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u8 {
		let mode = screen(cx, id).mode;
		if mode == 0 {
			screen_mut(cx, id).goto_shown = 0;
			return 0;
		}
		if mode == 0xc || mode == 0x14 || mode == 0x15 {
			screen_mut(cx, id).goto_shown = 1;
			return 1;
		}
		let Some(u) = screen(cx, id).current_unit_holder.current_unit else {
			screen_mut(cx, id).goto_shown = 0;
			return 0;
		};
		let range = screen(cx, id).unknown_4ed4;
		if range >= 0 {
			let map = &cx.gs.scenario.map;
			let dx = map.distance_x(x, cx.gs.units[u].x);
			let dy = map.distance_y(y, cx.gs.units[u].y);
			if (dy + dx) / 2 > range {
				screen_mut(cx, id).goto_shown = 0;
				return 1;
			}
		}
		let valid = match mode {
			4 => u8::from(Unit::check_airdrop_target(cx.gs, u, x, y)),
			6 | 7 | 0xf | 0x10 => u8::from(Unit::check_bombard_target(cx.gs, u, x, y)),
			8 => u8::from(Unit::check_airlift_target(cx.gs, u, x, y)),
			0xa | 0x13 => u8::from(Unit::check_rebase_target(cx.gs, u, x, y)),
			0xb | 0x11 => u8::from(Unit::check_precision_strike_target(cx.gs, u, x, y)),
			0x16 => u8::from(Unit::check_teleport_target(&mut cx.rules(), u, x, y)),
			_ => 1,
		};
		screen_mut(cx, id).goto_shown = valid;
		1
	}

	/// The cursor of the mode's target, its marker drawn on the tile under
	/// the mouse (0x004dc480): a tile that is no target shows mode 5's
	/// cursor over the mode; a target the mode's own, and but for the
	/// go-tos, the marker of a tile worked elsewhere on the turn window.
	pub fn mode_path(cx: &mut UiCx<'_>, id: WindowId) {
		if screen(cx, id).goto_shown == 0 {
			let s = screen(cx, id);
			if s.mode_5 == 0 && s.mode != 5 {
				screen_mut(cx, id).mode_5 = 1;
				let (x, y) = (hot_x(cx, 5), hot_y(cx, 5));
				set_cursor_image(cx, id, 5, x, y);
				cursor_update(cx);
			}
			return;
		}
		let mode = screen(cx, id).mode;
		if screen(cx, id).mode_5 != 0 && mode != 5 {
			screen_mut(cx, id).mode_5 = 0;
			if mode != 0 {
				let (x, y) = (hot_x(cx, mode), hot_y(cx, mode));
				set_cursor_image(cx, id, mode, x, y);
			} else {
				Window::set_cursor(cx, id, MainScreen::mode_7f00);
			}
			cursor_update(cx);
		}
		let mode = screen(cx, id).mode;
		if mode == 1 || mode == 0x12 {
			return;
		}
		// The target's marker on the tile under the mouse, the tile and its
		// place on the screen where the original has them.
		let (mut tile_x, mut tile_y) = (0, 0);
		let (mut sx, mut sy) = (0, 0);
		let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
		MainScreen::tile_from_point(cx, id, mouse_x, mouse_y, &mut tile_x, &mut tile_y);
		MainScreen::tile_to_point(cx, id, tile_x, tile_y, &mut sx, &mut sy);
		let surface = SurfaceAt::Form(screen(cx, id).turn_window.id);
		let scale = if cx.gs.scenario.map_zoomed != 0 { 2 } else { 1 };
		let sprite = cx.ui.worked_elsewhere_sprite;
		sprite_onto(cx, sprite, surface, |calls, s, d| {
			s.draw_scaled(calls, Some(d), sx as u32, sy as u32, 1, 1, scale, None)
		});
	}

	/// Boarding a transport the player picks: in a network game the host
	/// loads it, a person's unit asking for it, the host's own or the AI's
	/// on the host sent.
	pub fn load(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x1000_0001) {
			return;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let Some(transport) = Unit::select_transport(&mut cx.rules(), u, x, y, true) else {
			return;
		};
		if !is_multiplayer(cx.gs) {
			Unit::load(&mut cx.rules(), u, transport);
			return;
		}
		let owner = cx.gs.units[u].owner;
		let main = cx.ui.main_screen.id;
		if owner != screen(cx, main).screen_player {
			let race = cx.gs.players[owner as usize].id as u32;
			if cx.gs.game.human_players & (1u32 << (race & 31)) != 0 {
				return;
			}
			if !is_multiplayer_host(cx.gs) {
				return;
			}
		}
		let (unit, carrier) = (cx.gs.units[u].id, cx.gs.units[transport].id);
		cx.ui.send_rebase(cx.gs, cx.es, unit, carrier);
	}

	/// The workers' barricade.
	pub fn build_barricade(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		job_order(cx, u, 0x2001_0000, 0xc, 0xe);
	}

	/// The workers' airfield.
	pub fn build_airfield(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		job_order(cx, u, 0x2000_2000, 9, 0xb);
	}

	/// The workers' outpost.
	pub fn build_outpost(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		job_order(cx, u, 0x2000_8000, 0xb, 0xd);
	}

	/// The workers' radar tower.
	pub fn build_radar_tower(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		job_order(cx, u, 0x2000_4000, 0xa, 0xc);
	}

	/// The workers' irrigation: where the screen shows the tile and the
	/// unit is animated, the irrigation's animation, facing as it did; the
	/// map's next track for the screen player's.
	pub fn irrigate(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x2000_0040) || !can_job(cx, u, 1) {
			return;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if screen(cx, id).tile_on_screen(cx.gs, x, y, 0, 0) != 0
			&& cx.gs.units[u].animation.holds_art != 0
		{
			let a = &mut cx.gs.units[u].animation;
			a.queued_kind = 0xf;
			a.direction = a.playing_direction;
		}
		Unit::set_state(&mut cx.rules(), u, 3);
		if cx.gs.units[u].owner == screen(cx, id).screen_player {
			civ3_game::audio_policy::map_music_next_track(&mut cx.rules());
		}
	}

	/// Automated: by the status bit 0x10, kept clear here, its job its own.
	pub fn automate(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x2000_0800) {
			return;
		}
		let unit = &mut cx.gs.units[u];
		unit.automated = 1;
		unit.ai_city = -1;
		unit.status &= !0x10;
	}

	/// The unit's joining of the city on its tile.
	pub fn join_city(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x2000_1000) {
			return;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if let Some(city) = city_at(cx.gs, x, y) {
			Unit::join_city(&mut cx.rules(), u, city);
		}
	}

	/// The bombing's mode 7, over the tiles within the type's operational
	/// range of the unit.
	pub fn bombing(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x3000_0001) {
			let (range, x, y) = (operational_range(cx, u), cx.gs.units[u].x, cx.gs.units[u].y);
			enter_mode_range(cx, id, 7, range, x, y);
		}
	}

	/// The recon's mode 9.
	pub fn recon(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x3000_0002) {
			let (range, x, y) = (operational_range(cx, u), cx.gs.units[u].x, cx.gs.units[u].y);
			enter_mode_range(cx, id, 9, range, x, y);
		}
	}

	/// The precision strike's mode 0xb.
	pub fn precision_strike(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x3000_0010) {
			let (range, x, y) = (operational_range(cx, u), cx.gs.units[u].x, cx.gs.units[u].y);
			enter_mode_range(cx, id, 0xb, range, x, y);
		}
	}

	/// An interception: the order 0xf, its moves all used.
	pub fn intercept(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x3000_0004) {
			return;
		}
		Unit::set_state(&mut cx.rules(), u, 0xf);
		cx.gs.units[u].moves_used = Unit::max_move_points(cx.gs, u);
	}

	/// A rebase takes a city in mode 0xa, or 0x13 while J or X issues it.
	pub fn rebase(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x3000_0008) {
			let mode = if screen(cx, id).joining != 0 {
				0x13
			} else {
				0xa
			};
			enter_mode(cx, id, mode, -1);
		}
	}

	/// A sentry that wakes [guess: status bit 0x100], then fortified.
	pub fn sentry_wait(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x4000_0001) {
			return;
		}
		cx.gs.units[u].status |= 0x100;
		MainScreen::issue_command(cx, id, 4, Some(u));
	}

	/// The bombardment's mode 0xf: for a unit of ability 0x14 [guess: it
	/// bombards from afar] any tile, else one within its type's bombard
	/// range.
	pub fn auto_bombard(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x4000_0002) {
			return;
		}
		if Unit::has_ability(cx.gs, u, 0x14) {
			enter_mode(cx, id, 0xf, -1);
		} else {
			let range = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).bombard_range;
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			enter_mode_range(cx, id, 0xf, range, x, y);
		}
	}

	/// A road to a tile (mode 0x11).
	pub fn road_to_tile(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0008) {
			MainScreen::job_to_tile(cx, id, Some(unit), 0x11);
		}
	}

	/// A railroad to a tile (mode 0x12).
	pub fn railroad_to_tile(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0010) {
			MainScreen::job_to_tile(cx, id, Some(unit), 0x12);
		}
	}

	/// The automatic trade routes (state 0x15).
	pub fn auto_trade_routes(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_0020) {
			Unit::set_state(&mut cx.rules(), u, 0x15);
		}
	}

	/// The automatic irrigation of the nearest city's tiles (state 0x14).
	pub fn auto_irrigate(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x4000_0040) {
			return;
		}
		if let Some(city) = nearest_own_city(cx, u) {
			Unit::set_state(&mut cx.rules(), u, 0x14);
			cx.gs.units[u].ai_city = cx.gs.cities[city].id;
		}
	}

	/// The automatic clearing of forests (state 0x16).
	pub fn auto_clear_forest(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_0080) {
			Unit::set_state(&mut cx.rules(), u, 0x16);
		}
	}

	/// The automatic clearing of swamps (state 0x17).
	pub fn auto_clear_swamp(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_0100) {
			Unit::set_state(&mut cx.rules(), u, 0x17);
		}
	}

	/// The automatic clearing of pollution (state 0x18).
	pub fn auto_clear_pollution(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_0200) {
			Unit::set_state(&mut cx.rules(), u, 0x18);
		}
	}

	/// The automation of a worker of its nearest city's jobs (0x004e2f70):
	/// of a type of the AI's strategy bit 12 [guess: a worker], for a city
	/// of its owner on its landmass; `save_tiles` its status bit 0x10
	/// [guess: the terrain's forests and jungles left as they are].
	pub fn auto_city_jobs(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, save_tiles: u8) {
		let Some(city) = nearest_own_city(cx, u) else {
			return;
		};
		Unit::set_state(&mut cx.rules(), u, 0x19);
		let city_id = cx.gs.cities[city].id;
		let unit = &mut cx.gs.units[u];
		unit.ai_city = city_id;
		if save_tiles != 0 {
			unit.status |= 0x10;
		} else {
			unit.status &= !0x10;
		}
	}

	/// The automation of the nearest city's jobs.
	pub fn auto_city_actions(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_0400) {
			MainScreen::auto_city_jobs(cx, id, u, 0);
		}
	}

	/// The automation of the nearest city's jobs, its tiles kept.
	pub fn auto_save_city_tiles(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_4000) {
			MainScreen::auto_city_jobs(cx, id, u, 1);
		}
	}

	/// Automated with the status bit 0x10, its job its own.
	pub fn auto_save_tiles(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if !can(cx, u, 0x4000_0800) {
			return;
		}
		let unit = &mut cx.gs.units[u];
		unit.automated = 1;
		unit.ai_city = -1;
		unit.status |= 0x10;
	}

	/// The automatic bombing's mode 0x10 over the tiles within the
	/// operational range.
	pub fn auto_air_bombard(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_1000) {
			let (range, x, y) = (operational_range(cx, u), cx.gs.units[u].x, cx.gs.units[u].y);
			enter_mode_range(cx, id, 0x10, range, x, y);
		}
	}

	/// The automatic precision strike's mode 0x11 (0x40002000, which
	/// units::can_perform_command allows as it does the strike's
	/// 0x30000010).
	pub fn auto_precision_strike(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) {
		if can(cx, u, 0x4000_2000) {
			let (range, x, y) = (operational_range(cx, u), cx.gs.units[u].x, cx.gs.units[u].y);
			enter_mode_range(cx, id, 0x11, range, x, y);
		}
	}

	/// The go-to of a city, the popup of the cities it can go to.
	pub fn go_to_city(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_8000) {
			MainScreen::go_to_city_popup(cx, id, Some(unit));
		}
	}

	/// The unit's name, and the interface refreshed.
	pub fn rename_unit(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if !can(cx, unit, 0x4001_0000) {
			return;
		}
		MainScreen::name_unit(cx, id, unit, 0);
		let gui = screen(cx, id).main_gui.id;
		dispatch::refresh(cx, gui);
	}
}
