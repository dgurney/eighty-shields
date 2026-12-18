//! What the clicks and keys have the units do: a step in a direction, a
//! bombardment or precision strike, a road, railroad or colony to a tile,
//! the debug key's new unit, the group's move or go-to and its air units'
//! rebase, and the map redrawn where a tile changed.

use civ3_base::literals::source as literals;
use civ3_engine::regions::WindowId;
use civ3_game::game::clamp_int;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{map, scenario, units::Stack};
use civ3_game::unit::{DestinationInfo, Unit, UnitRef};

use crate::dispatch;
use crate::main_screen::{Console, GameInterface};
use crate::state::UiCx;

fn moves_left(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	let used = cx.gs.units[unit].moves_used;
	clamp_int(Unit::max_move_points(cx.gs, unit) - used, 0, 9999)
}

/// Script message keys for units::step failure codes 3..8.
fn step_message(result: i32) -> Option<&'static [u8]> {
	match result {
		3 => Some(literals::STR_COMBATCONQUER),
		4 => Some(literals::STR_LANDCONQUER),
		5 | 6 => Some(literals::STR_NOTAMPHIB),
		7 => Some(literals::STR_NONCOMBATANT),
		8 => Some(literals::STR_BLITZLIMIT),
		_ => None,
	}
}

/// Direct unit lookup (the caller's id is not negative).
fn listed_unit(cx: &UiCx<'_>, id: i32) -> Option<UnitRef> {
	let units = &cx.gs.unit_list;
	if id > units.last {
		return None;
	}
	units.object(id)
}

impl Console {
	/// A step of `unit` in `direction` (map_neighbor_index's), the screen
	/// player asked to confirm a war, and told why it was not taken: false
	/// for no direction, else true.
	pub fn move_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		unit: Option<UnitRef>,
		direction: i32,
		no_ask: bool,
	) -> bool {
		if direction <= 0 {
			return false;
		}
		let Some(unit) = unit else {
			return true;
		};
		if Unit::max_move_points(cx.gs, unit) == 0 {
			return true;
		}
		let mut holders = DestinationInfo::default();
		Unit::destination_info_toward(cx.gs, unit, direction, &mut holders);
		let mut result = Unit::can_move_unit(&mut cx.rules(), unit, direction, false);
		// Result 9: entering another player's territory or units; confirm
		// war in SP.
		let step = if !is_multiplayer(cx.gs) && result == 9 {
			Unit::act_of_aggression(&mut cx.rules(), unit, holders.holder, true)
		} else {
			result == 0 || (is_multiplayer(cx.gs) && result == 9)
		};
		if step {
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			result = Unit::step_toward(&mut cx.rules(), unit, direction, false, no_ask);
			if cx.gs.units[unit].x == x && cx.gs.units[unit].y == y && moves_left(cx, unit) > 0 {
				let gui = cx.ui.windows.part::<Console>(id).game_interface.id;
				dispatch::redraw(cx, gui);
			}
		}
		if cx.gs.units[unit].owner == cx.ui.screen_player()
			&& let Some(key) = step_message(result)
		{
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			Console::set_message(cx, id, x, y, key, 0);
		}
		true
	}

	/// Console::setUnitAutoArty attacks once and queues further attacks only
	/// if the target is still valid and the attack would not break the peace.
	pub fn set_unit_auto_artillery(
		cx: &mut UiCx<'_>,
		unit: Option<UnitRef>,
		x: i32,
		y: i32,
		orders: i32,
	) {
		let Some(unit) = unit else {
			return;
		};
		let holder = civ3_game::map::occupancy::holder_at(cx.gs, x, y, -1, true);
		let strike = orders == Unit::AUTO_PRECISION_STRIKE;
		if strike {
			Unit::precision_bomb(&mut cx.rules(), unit, x, y);
		} else {
			Unit::bombard(&mut cx.rules(), unit, x, y);
		}
		let target = if strike {
			Unit::valid_precision_bombing_target(cx.gs, unit, x, y)
		} else {
			Unit::valid_artillery_target(cx.gs, unit, x, y)
		};
		if !target {
			return;
		}
		let owner = cx.gs.units[unit].owner;
		if holder != -1 && !cx.gs.players[owner as usize].is_at_war_with(holder as u32) {
			return;
		}
		cx.gs.units[unit].bombard_y = y;
		cx.gs.units[unit].bombard_x = x;
		Unit::set_orders(&mut cx.rules(), unit, orders);
	}

	/// The build destination must be on the worker's landmass.
	pub fn set_road_or_colony_to(cx: &mut UiCx<'_>, unit: UnitRef, x: i32, y: i32, orders: i32) {
		let map = &cx.gs.scenario.map;
		if !map.in_bounds(x, y) {
			return;
		}
		let dx = map.distance_x(x, cx.gs.units[unit].x);
		let dy = map.distance_y(y, cx.gs.units[unit].y);
		if (dy + dx) / 2 == 0 {
			return;
		}
		let there = map::tile_at(cx.gs, x, y);
		let here = map::tile_at(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y);
		let landmass = i32::from(cx.gs.tiles[here].continent());
		if i32::from(cx.gs.tiles[there].continent()) != landmass {
			return;
		}
		if !(Unit::ROAD_TO..=Unit::COLONY).contains(&orders) {
			return;
		}
		Unit::set_orders(&mut cx.rules(), unit, orders);
		cx.gs.units[unit].goto_x = x;
		cx.gs.units[unit].goto_y = y;
	}

	/// The debug key's new unit at (x, y): whether one was made.
	pub fn create_unit(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
		let console = cx.ui.windows.part::<Console>(id);
		let (player, r#type, experience) = (
			console.debug_player,
			console.debug_type,
			console.debug_experience,
		);
		let Some(unit) =
			Leader::spawn_unit(&mut cx.rules(), player, r#type, x, y, -1, -1, 0, 0, -1)
		else {
			return false;
		};
		cx.gs.units[unit].experience = experience;
		Console::draw_tile(cx, id, x, y);
		if cx.gs.units[unit].owner == cx.ui.windows.part::<Console>(id).screen_player {
			Console::set_active_unit(cx, id, Some(unit), 0);
		}
		// Activate inactive player: tested by player ID bit, set by index
		// and race bits.
		let index = cx.ui.windows.part::<Console>(id).debug_player;
		let player_id = cx.gs.players[index as usize].id as u32;
		if cx.gs.game.active_players & (1u32 << (player_id & 31)) == 0 {
			cx.gs.game.active_players |= 1u32 << ((index as u32) & 31);
			let race = cx.gs.players[index as usize].race;
			cx.gs.set_civ_in_play(race, true);
		}
		true
	}

	/// The group's move or go-to toward (x, y), with the units of its tile
	/// and class (of its type with `like`).
	pub fn join(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef, x: i32, y: i32, like: u8) {
		let mut next = 0i32;
		let (ox, oy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let unit_class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		Unit::set_protected_unit(&mut cx.rules(), unit, -1);
		let mut previous = cx.gs.units[unit].id;
		let direction = cx.gs.scenario.map.neighbor_index(ox, oy, x, y, 9);
		let screen = cx.ui.console.id;
		if direction == -1 {
			Unit::set_orders(&mut cx.rules(), unit, Unit::GO_TO);
			cx.gs.units[unit].goto_x = x;
			cx.gs.units[unit].goto_y = y;
		} else {
			Console::move_unit(cx, screen, Some(unit), direction, true);
		}
		if cx.gs.scenario.map.in_bounds(ox, oy) {
			let tile = map::tile_at(cx.gs, ox, oy);
			let mut unit_id = Stack { next: &mut next }.first(cx.gs, tile);
			while unit_id != -1 {
				if let Some(v) = cx.gs.unit_list.object(unit_id)
					&& v != unit
					&& moves_left(cx, v) > 0
					&& scenario::unit_type(cx.gs, cx.gs.units[v].r#type).unit_class == unit_class
					&& cx.gs.units[v].container == -1
					&& !(like != 0 && cx.gs.units[v].r#type != cx.gs.units[unit].r#type)
					&& cx.gs.units[v].orders == 0
					&& cx.gs.units[v].x == ox
					&& cx.gs.units[v].y == oy
				{
					if direction == -1 {
						cx.gs.units[v].stack_move = 1;
						Unit::clear_protection(&mut cx.rules(), v);
						let previous_unit = cx
							.gs
							.unit_list
							.object(previous)
							.expect("the group's previous unit");
						Unit::clear_protection(&mut cx.rules(), previous_unit);
						let listed = listed_unit(cx, unit_id).expect("the stack's unit");
						Unit::set_protected_unit(&mut cx.rules(), listed, previous);
					} else {
						Console::move_unit(cx, screen, Some(v), direction, true);
					}
					previous = unit_id;
				}
				unit_id = Stack { next: &mut next }.after(cx.gs);
			}
		}
		if direction == -1 {
			cx.gs.units[unit].stack_move = 1;
			Unit::ai_take_turn(&mut cx.rules(), unit);
		}
		let gui = cx.ui.windows.part::<Console>(id).game_interface.id;
		GameInterface::deactivate_stack_buttons(cx, gui);
	}

	/// The group's air units' rebase toward (x, y), with the units of its
	/// tile and class (of its type with `like`).
	pub fn join_air(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef, x: i32, y: i32, like: u8) {
		let mut next = 0i32;
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if cx.gs.scenario.map.in_bounds(ux, uy) {
			let tile = map::tile_at(cx.gs, ux, uy);
			let mut unit_id = Stack { next: &mut next }.first(cx.gs, tile);
			while unit_id != -1 {
				// The original asks the unit before it checks it is one; a
				// listed id names a unit.
				let v = cx.gs.unit_list.object(unit_id).expect("the stack's unit");
				let eligible = Unit::valid_rebase_target(cx.gs, v, x, y)
					&& moves_left(cx, v) > 0
					&& scenario::unit_type(cx.gs, cx.gs.units[v].r#type).unit_class
						== scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
					&& Unit::containing_army(cx.gs, v).is_none()
					&& !(like != 0 && cx.gs.units[v].r#type != cx.gs.units[unit].r#type)
					&& cx.gs.units[v].orders == 0;
				if eligible {
					Unit::rebase(&mut cx.rules(), v, x, y);
				}
				unit_id = Stack { next: &mut next }.after(cx.gs);
			}
		}
		let gui = cx.ui.windows.part::<Console>(id).game_interface.id;
		GameInterface::deactivate_stack_buttons(cx, gui);
	}

	/// The map redrawn where the tiles shown (wrapped where the map wraps)
	/// hold (x, y).
	pub fn draw_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let map = &cx.gs.scenario.map;
		let console = cx.ui.windows.part::<Console>(id);
		let left = map.wrap_x(console.screen_tile_left);
		let right = map.wrap_x(console.screen_tile_right);
		let top = map.wrap_y(console.screen_tile_top);
		let bottom = map.wrap_y(console.screen_tile_bottom);
		// Mark map for redraw if tile falls within the visible (possibly
		// wrapped) viewport.
		let within = |v: i32, first: i32, last: i32| {
			if first < last {
				(first..=last).contains(&v)
			} else {
				v >= first || v <= last
			}
		};
		if within(x, left, right) && within(y, top, bottom) {
			cx.ui.animator_mut().map_redraw = 1;
		}
	}

	/// The map redrawn where the tiles shown hold (x, y) and the screen
	/// player has explored that tile.
	pub fn redraw_explored_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if !cx
			.ui
			.windows
			.part::<Console>(id)
			.tile_on_screen(cx.gs, x, y, 0, 0)
		{
			return;
		}
		let tile = map::tile_at(cx.gs, x, y);
		let screen_player = cx.ui.windows.part::<Console>(id).screen_player;
		let seer = cx.gs.players[screen_player as usize].id as u32;
		if cx.gs.tiles[tile].explored & (1u32 << (seer & 31)) != 0 {
			Console::draw_tile(cx, id, x, y);
		}
	}
}
