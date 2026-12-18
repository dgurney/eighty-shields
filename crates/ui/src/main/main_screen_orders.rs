//! The main screen's helpers of the unit commands, the modes of the
//! commands that take a tile and their cursors, and what
//! Console::issue_command hands each of the other commands to.

use civ3_engine::animation::Animation;
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::biq::worker_job::TerraformImprovement;
use civ3_game::city::CityRef;
use civ3_game::interface::Network;
use civ3_game::map::map::city_at;
use civ3_game::map::map_queries::nearest_city;
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::player::Leader;
use civ3_game::state::{map, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::message_pump::cursor_update;
use crate::main::main_gui::sprite_onto;
use crate::main_screen::Console;
use crate::popup::popup::popup_form;
use crate::state::UiCx;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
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
	let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
	let (tile_x, tile_y, on_map) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
	if on_map {
		return;
	}
	Console::mode_target(cx, id, tile_x, tile_y);
	let mode = screen(cx, id).mode;
	if mode != 0 && mode != Window::ARROW_CURSOR {
		Console::mode_path(cx, id);
	}
}

/// Whether the unit's owner can do the workers' job at its tile
/// (players::can_terraform with `ask`).
fn can_job(cx: &mut UiCx<'_>, unit: UnitRef, job: i32) -> bool {
	let (owner, x, y) = (
		cx.gs.units[unit].owner,
		cx.gs.units[unit].x,
		cx.gs.units[unit].y,
	);
	Leader::can_terraform(&mut cx.rules(), owner, job, x, y, true)
}

fn can(cx: &mut UiCx<'_>, unit: UnitRef, command: u32) -> bool {
	Unit::can_perform_action(&mut cx.rules(), unit, command)
}

/// The job's order given where the unit can carry out the command and its
/// owner can do the job.
fn job_order(cx: &mut UiCx<'_>, unit: UnitRef, command: u32, job: i32) {
	if can(cx, unit, command) && can_job(cx, unit, job) {
		Unit::set_orders(&mut cx.rules(), unit, Unit::orders_for_job(job));
	}
}

/// Irrigate City and Improve Home both limit automation to a terraformer
/// and choose the nearest city on its own landmass.
fn nearest_own_city(cx: &mut UiCx<'_>, unit_ref: UnitRef) -> Option<CityRef> {
	popup_form(cx);
	let unit = &cx.gs.units[unit_ref];
	if (scenario::unit_type(cx.gs, unit.r#type).ai_strategies >> UnitPrototype::TERRAFORM) & 1 == 0
	{
		return None;
	}
	let (x, y, owner) = (unit.x, unit.y, unit.owner);
	let landmass = i32::from(cx.gs.tiles[map::tile_at(cx.gs, x, y)].continent());
	nearest_city(cx.gs, x, y, owner, landmass, -1, -1, None)
}

/// The type's operational range of the unit, of its air missions.
fn operational_range(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).operational_range
}

impl Console {
	/// The mode of a command that takes a tile (Console::mode) and its
	/// cursor (0x004d8620): the cursor sprite of the mode, with its hot spot
	/// at (x, y), or the arrow for mode 0. An invalid target changes only
	/// the cursor, preserving the command for the next tile.
	pub fn mode_cursor(cx: &mut UiCx<'_>, id: WindowId, mode: i32, x: i32, y: i32) {
		let screen_data = screen(cx, id);
		if screen_data.invalid_target_cursor != 0 {
			if mode == Self::INVALID_TARGET {
				return;
			}
		} else {
			if mode == screen_data.mode {
				return;
			}
			if mode == Self::INVALID_TARGET {
				screen_mut(cx, id).invalid_target_cursor = 1;
				set_cursor_image(cx, id, mode, x, y);
				cursor_update(cx);
				return;
			}
		}
		let screen_data = screen_mut(cx, id);
		screen_data.mode = mode;
		screen_data.invalid_target_cursor = 0;
		if mode != 0 {
			set_cursor_image(cx, id, mode, x, y);
		} else {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
		}
		cursor_update(cx);
	}

	/// A mode entered (0x004d8790), with its cursor, targeting range,
	/// and the target of the tile under the
	/// mouse where it is off the map. The commands' helpers inline it.
	pub fn set_mode(cx: &mut UiCx<'_>, id: WindowId, mode: i32, range: i32) {
		if mode != screen(cx, id).mode {
			let (x, y) = (hot_x(cx, mode), hot_y(cx, mode));
			Console::mode_cursor(cx, id, mode, x, y);
		}
		screen_mut(cx, id).mode_range = range;
		target_under_mouse(cx, id);
	}

	/// A mode of a range around (x, y) entered (0x004d8690), which the map
	/// shows.
	pub fn set_mode_range(cx: &mut UiCx<'_>, id: WindowId, mode: i32, range: i32, x: i32, y: i32) {
		Console::set_mode(cx, id, mode, range);
		let renderer = &mut cx.gs.scenario.map.renderer;
		renderer.range_shown = 1;
		renderer.highlight_range = range;
		renderer.highlight_x = x;
		renderer.highlight_y = y;
		dispatch::redraw(cx, id);
	}

	/// The mode ended (0x004df510): the arrow, the target of the tile under
	/// the mouse where it is off the map (0x004df578) and the range taken
	/// off the map.
	pub fn mode_reset(cx: &mut UiCx<'_>, id: WindowId) {
		let range_shown = cx.gs.scenario.map.renderer.range_shown != 0;
		Console::set_mode(cx, id, 0, -1);
		cx.gs.scenario.map.renderer.range_shown = 0;
		if range_shown {
			dispatch::redraw(cx, id);
		}
	}

	/// Whether the mode's target is the tile (x, y) for the selected unit,
	/// in goto_shown (0x004dc2a0): false without a mode or unit. The debug
	/// key's new unit and the cities' modes take any tile; a tile beyond the
	/// mode's range of the unit is no target (but true).
	pub fn mode_target(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
		let mode = screen(cx, id).mode;
		if mode == 0 {
			screen_mut(cx, id).goto_shown = 0;
			return false;
		}
		if matches!(mode, 0xc | 0x14 | 0x15) {
			screen_mut(cx, id).goto_shown = 1;
			return true;
		}
		let Some(screen_data) = screen(cx, id).current_unit_holder.current_unit else {
			screen_mut(cx, id).goto_shown = 0;
			return false;
		};
		let range = screen(cx, id).mode_range;
		if range >= 0 {
			let map = &cx.gs.scenario.map;
			let dx = map.distance_x(x, cx.gs.units[screen_data].x);
			let dy = map.distance_y(y, cx.gs.units[screen_data].y);
			if (dy + dx) / 2 > range {
				screen_mut(cx, id).goto_shown = 0;
				return true;
			}
		}
		let valid = match mode {
			4 => Unit::valid_airdrop_target(cx.gs, screen_data, x, y),
			6 | 7 | 0xf | 0x10 => Unit::valid_artillery_target(cx.gs, screen_data, x, y),
			8 => Unit::valid_airlift_target(cx.gs, screen_data, x, y),
			0xa | 0x13 => Unit::valid_rebase_target(cx.gs, screen_data, x, y),
			0xb | 0x11 => Unit::valid_precision_bombing_target(cx.gs, screen_data, x, y),
			0x16 => Unit::valid_teleport_target(&mut cx.rules(), screen_data, x, y),
			_ => true,
		};
		screen_mut(cx, id).goto_shown = u8::from(valid);
		true
	}

	/// Show the invalid-target cursor off target and restore the command's
	/// cursor on a valid tile (0x004dc480). Except for go-to orders, the
	/// turn window also marks tiles worked by another city.
	pub fn mode_path(cx: &mut UiCx<'_>, id: WindowId) {
		if screen(cx, id).goto_shown == 0 {
			let screen_data = screen(cx, id);
			if screen_data.invalid_target_cursor == 0 && screen_data.mode != Self::INVALID_TARGET {
				screen_mut(cx, id).invalid_target_cursor = 1;
				let invalid = Self::INVALID_TARGET;
				let (x, y) = (hot_x(cx, invalid), hot_y(cx, invalid));
				set_cursor_image(cx, id, invalid, x, y);
				cursor_update(cx);
			}
			return;
		}
		let mode = screen(cx, id).mode;
		if screen(cx, id).invalid_target_cursor != 0 && mode != Self::INVALID_TARGET {
			screen_mut(cx, id).invalid_target_cursor = 0;
			if mode != 0 {
				let (x, y) = (hot_x(cx, mode), hot_y(cx, mode));
				set_cursor_image(cx, id, mode, x, y);
			} else {
				Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			}
			cursor_update(cx);
		}
		let mode = screen(cx, id).mode;
		if mode == 1 || mode == 0x12 {
			return;
		}
		// The target's marker on the tile under the mouse, the tile and its
		// place on the screen where the original has them.
		let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
		let (tile_x, tile_y, _) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
		let (sx, sy) = Console::tile_to_point(cx, id, tile_x, tile_y);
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
	pub fn load(cx: &mut UiCx<'_>, unit_ref: UnitRef) {
		if !can(cx, unit_ref, UnitPrototype::LOAD_ACTION) {
			return;
		}
		let (x, y) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
		let Some(transport) = Unit::transport_available(&mut cx.rules(), unit_ref, x, y, true)
		else {
			return;
		};
		if !is_multiplayer(cx.gs) {
			Unit::board_transport(&mut cx.rules(), unit_ref, transport);
			return;
		}
		let owner = cx.gs.units[unit_ref].owner;
		let main = cx.ui.console.id;
		if owner != screen(cx, main).screen_player {
			let race = cx.gs.players[owner as usize].id as u32;
			if cx.gs.game.human_players & (1u32 << (race & 31)) != 0 {
				return;
			}
			if !is_multiplayer_host(cx.gs) {
				return;
			}
		}
		let (unit, carrier) = (cx.gs.units[unit_ref].id, cx.gs.units[transport].id);
		cx.ui.send_load_transport(cx.gs, cx.es, unit, carrier);
	}

	/// The workers' barricade.
	pub fn build_barricade(cx: &mut UiCx<'_>, unit: UnitRef) {
		job_order(cx, unit, 0x2001_0000, TerraformImprovement::BARRICADE);
	}

	/// The workers' airfield.
	pub fn build_airfield(cx: &mut UiCx<'_>, unit: UnitRef) {
		job_order(cx, unit, 0x2000_2000, TerraformImprovement::AIRFIELD);
	}

	/// The workers' outpost.
	pub fn build_outpost(cx: &mut UiCx<'_>, unit: UnitRef) {
		job_order(cx, unit, 0x2000_8000, TerraformImprovement::OUTPOST);
	}

	/// The workers' radar tower.
	pub fn build_radar_tower(cx: &mut UiCx<'_>, unit: UnitRef) {
		job_order(cx, unit, 0x2000_4000, TerraformImprovement::RADAR_TOWER);
	}

	/// The workers' irrigation: where the screen shows the tile and the
	/// unit is animated, the irrigation's animation, facing as it did; the
	/// map's next track for the screen player's.
	pub fn irrigate(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if !can(cx, unit, 0x2000_0040) || !can_job(cx, unit, TerraformImprovement::IRRIGATION) {
			return;
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if screen(cx, id).tile_on_screen(cx.gs, x, y, 0, 0)
			&& cx.gs.units[unit].animation.holds_art != 0
		{
			let animation = &mut cx.gs.units[unit].animation;
			animation.status.set_required_animation(Animation::IRRIGATE);
			animation.status.required_direction = animation.status.current_direction;
		}
		Unit::set_orders(
			&mut cx.rules(),
			unit,
			Unit::orders_for_job(TerraformImprovement::IRRIGATION),
		);
		if cx.gs.units[unit].owner == screen(cx, id).screen_player {
			civ3_game::audio_policy::update_build_music(&mut cx.rules());
		}
	}

	/// Normal automation clears any previous No Altering restriction.
	pub fn automate(cx: &mut UiCx<'_>, unit_ref: UnitRef) {
		if !can(cx, unit_ref, 0x2000_0800) {
			return;
		}
		let unit = &mut cx.gs.units[unit_ref];
		unit.automated = 1;
		unit.worker_city_id = -1;
		unit.status &= !Unit::NO_ALTERING;
	}

	/// The unit's joining of the city on its tile.
	pub fn join_city(cx: &mut UiCx<'_>, unit: UnitRef) {
		if !can(cx, unit, UnitPrototype::JOIN_CITY_ACTION) {
			return;
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if let Some(city) = city_at(cx.gs, x, y) {
			Unit::join_city(&mut cx.rules(), unit, city);
		}
	}

	/// The bombing's mode 7, over the tiles within the type's operational
	/// range of the unit.
	pub fn bombing(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, UnitPrototype::BOMBING_MISSION) {
			let (range, x, y) = (
				operational_range(cx, unit),
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
			);
			Console::set_mode_range(cx, id, 7, range, x, y);
		}
	}

	/// The recon's mode 9.
	pub fn recon(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, UnitPrototype::RECON_MISSION) {
			let (range, x, y) = (
				operational_range(cx, unit),
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
			);
			Console::set_mode_range(cx, id, 9, range, x, y);
		}
	}

	/// The precision strike's mode 0xb.
	pub fn precision_strike(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, UnitPrototype::PRECISION_STRIKE_MISSION) {
			let (range, x, y) = (
				operational_range(cx, unit),
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
			);
			Console::set_mode_range(cx, id, 0xb, range, x, y);
		}
	}

	/// An interception: the order 0xf, its moves all used.
	pub fn intercept(cx: &mut UiCx<'_>, unit: UnitRef) {
		if !can(cx, unit, UnitPrototype::AIR_SUPERIORITY_MISSION) {
			return;
		}
		Unit::set_orders(&mut cx.rules(), unit, Unit::AIR_SUPERIORITY);
		cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
	}

	/// A rebase takes a city in mode 0xa, or 0x13 while J or X issues it.
	pub fn rebase(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, UnitPrototype::REBASE_MISSION) {
			let mode = if screen(cx, id).joining != 0 {
				0x13
			} else {
				0xa
			};
			Console::set_mode(cx, id, mode, -1);
		}
	}

	/// Shift-Y limits sentry duty to enemies.
	pub fn sentry_enemy_only(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if !can(cx, unit, UnitPrototype::SENTRY_ENEMY_ONLY_ACTION) {
			return;
		}
		cx.gs.units[unit].status |= Unit::SENTRY_ENEMY_ONLY;
		Console::issue_command(cx, id, 4, Some(unit));
	}

	/// Infinite Bombard Range skips the usual range overlay.
	pub fn auto_bombard(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if !can(cx, unit, 0x4000_0002) {
			return;
		}
		if Unit::has_ability(cx.gs, unit, UnitPrototype::INFINITE_BOMBARD_RANGE as i32) {
			Console::set_mode(cx, id, 0xf, -1);
		} else {
			let range = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_range;
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			Console::set_mode_range(cx, id, 0xf, range, x, y);
		}
	}

	/// A road to a tile (mode 0x11).
	pub fn road_to_tile(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0008) {
			Console::road_or_colony_to(cx, id, Some(unit), Unit::ROAD_TO);
		}
	}

	/// A railroad to a tile (mode 0x12).
	pub fn railroad_to_tile(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0010) {
			Console::road_or_colony_to(cx, id, Some(unit), Unit::RAILROAD_TO);
		}
	}

	/// The automatic trade routes (orders 0x15).
	pub fn auto_build_trade_network(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0020) {
			Unit::set_orders(&mut cx.rules(), unit, Unit::BUILD_TRADE_NETWORK);
		}
	}

	/// The automatic irrigation of the nearest city's tiles (orders 0x14).
	pub fn auto_irrigate_city(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if !can(cx, unit, 0x4000_0040) {
			return;
		}
		if let Some(city) = nearest_own_city(cx, unit) {
			Unit::set_orders(&mut cx.rules(), unit, Unit::IRRIGATE);
			cx.gs.units[unit].worker_city_id = cx.gs.cities[city].id;
		}
	}

	/// The automatic clearing of forests (orders 0x16).
	pub fn auto_clear_forest(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0080) {
			Unit::set_orders(&mut cx.rules(), unit, Unit::CLEAR_FOREST);
		}
	}

	/// The Clear Wetlands command calls AI_doClearJungle for both jungle and marsh.
	pub fn auto_clear_jungle(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0100) {
			Unit::set_orders(&mut cx.rules(), unit, Unit::CLEAR_JUNGLE);
		}
	}

	/// The automatic clearing of pollution (orders 0x18).
	pub fn auto_clear_pollution(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0200) {
			Unit::set_orders(&mut cx.rules(), unit, Unit::CLEAR_POLLUTION);
		}
	}

	/// Console::improveHome records the city and applies the No Altering
	/// option independently of the city's automation order.
	pub fn improve_home(cx: &mut UiCx<'_>, unit_ref: UnitRef, no_altering: bool) {
		let Some(city) = nearest_own_city(cx, unit_ref) else {
			return;
		};
		Unit::set_orders(&mut cx.rules(), unit_ref, Unit::IMPROVE_CITY);
		let city_id = cx.gs.cities[city].id;
		let unit = &mut cx.gs.units[unit_ref];
		unit.worker_city_id = city_id;
		if no_altering {
			unit.status |= Unit::NO_ALTERING;
		} else {
			unit.status &= !Unit::NO_ALTERING;
		}
	}

	/// The automation of the nearest city's jobs.
	pub fn automate_this_city_only(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_0400) {
			Console::improve_home(cx, unit, false);
		}
	}

	/// Automate This City Only with No Altering enabled.
	pub fn automate_no_altering_this_city_only(cx: &mut UiCx<'_>, _id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_4000) {
			Console::improve_home(cx, unit, true);
		}
	}

	/// No Altering without a city assignment.
	pub fn automate_no_altering(cx: &mut UiCx<'_>, _id: WindowId, unit_ref: UnitRef) {
		if !can(cx, unit_ref, 0x4000_0800) {
			return;
		}
		let unit = &mut cx.gs.units[unit_ref];
		unit.automated = 1;
		unit.worker_city_id = -1;
		unit.status |= Unit::NO_ALTERING;
	}

	/// The automatic bombing's mode 0x10 over the tiles within the
	/// operational range.
	pub fn auto_air_bombard(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_1000) {
			let (range, x, y) = (
				operational_range(cx, unit),
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
			);
			Console::set_mode_range(cx, id, 0x10, range, x, y);
		}
	}

	/// The automatic precision strike's mode 0x11 (0x40002000, which
	/// units::can_perform_action allows as it does the strike's
	/// 0x30000010).
	pub fn auto_precision_strike(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_2000) {
			let (range, x, y) = (
				operational_range(cx, unit),
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
			);
			Console::set_mode_range(cx, id, 0x11, range, x, y);
		}
	}

	/// The go-to of a city, the popup of the cities it can go to.
	pub fn go_to_city(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if can(cx, unit, 0x4000_8000) {
			Console::goto_city_dialog(cx, id, Some(unit));
		}
	}

	/// The unit's name, and the interface refreshed.
	pub fn rename_unit(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) {
		if !can(cx, unit, 0x4001_0000) {
			return;
		}
		Console::name_unit(cx, unit, false);
		let gui = screen(cx, id).game_interface.id;
		dispatch::redraw(cx, gui);
	}
}
