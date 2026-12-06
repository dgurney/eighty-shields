//! What the clicks and keys have the units do: a step in a direction, a
//! bombardment or precision strike, a road, railroad or colony to a tile,
//! the debug key's new unit, the group's move or go-to and its air units'
//! rebase, and the map redrawn where a tile changed.

use civ3_base::literals::source as literals;
use civ3_engine::regions::WindowId;
use civ3_game::game::clamp_int;
use civ3_game::map::Map;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{map, scenario, units::Stack};
use civ3_game::unit::{TileHolders, Unit, UnitRef};

use crate::dispatch;
use crate::main_screen::{MainGui, MainScreen};
use crate::state::UiCx;

fn moves_left(cx: &UiCx<'_>, u: UnitRef) -> i32 {
	let used = cx.gs.units[u].moves_used;
	clamp_int(Unit::max_move_points(cx.gs, u) - used, 0, 9999)
}

/// Script message keys for units::step failure codes 3..8.
fn step_message(result: i32) -> Option<&'static [u8]> {
	match result {
		3 => Some(literals::str_combatconquer.get()),
		4 => Some(literals::str_landconquer.get()),
		5 | 6 => Some(literals::str_notamphib.get()),
		7 => Some(literals::str_noncombatant.get()),
		8 => Some(literals::str_blitzlimit.get()),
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

impl MainScreen {
	/// A step of `u` in `direction` (map_neighbor_index's), the screen
	/// player asked to confirm a war, and told why it was not taken: 0 for
	/// no direction, else 1.
	pub fn move_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		u: Option<UnitRef>,
		direction: i32,
		no_ask: u32,
	) -> u8 {
		if direction <= 0 {
			return 0;
		}
		let Some(u) = u else {
			return 1;
		};
		if Unit::max_move_points(cx.gs, u) == 0 {
			return 1;
		}
		let mut holders = TileHolders::default();
		Unit::holders_toward(cx.gs, u, direction, &mut holders);
		let mut result = Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, false);
		// Result 9: entering another player's territory or units; confirm
		// war in SP.
		let step = if !is_multiplayer(cx.gs) && result == 9 {
			Unit::confirm_war(&mut cx.rules(), u, holders.holder, true)
				|| (is_multiplayer(cx.gs) && result == 9)
		} else {
			result == 0 || (is_multiplayer(cx.gs) && result == 9)
		};
		if step {
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			result = Unit::step_toward(&mut cx.rules(), u, direction, false, 0, no_ask != 0);
			if cx.gs.units[u].x == x && cx.gs.units[u].y == y && moves_left(cx, u) > 0 {
				let gui = cx.ui.windows.part::<MainScreen>(id).main_gui.id;
				dispatch::refresh(cx, gui);
			}
		}
		if cx.gs.units[u].owner == cx.ui.screen_player()
			&& let Some(key) = step_message(result)
		{
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			MainScreen::map_message(cx, id, x, y, key, 0);
		}
		1
	}

	/// The bombardment or precision strike (mode 0x21) a mode's click
	/// orders at (x, y).
	pub fn unit_action(
		cx: &mut UiCx<'_>,
		id: WindowId,
		u: Option<UnitRef>,
		x: i32,
		y: i32,
		mode: i32,
	) {
		let Some(u) = u else {
			return;
		};
		let holder = civ3_game::map::occupancy::holder_at(cx.gs, x, y, -1, true);
		let strike = mode == 0x21;
		if strike {
			Unit::precision_strike(&mut cx.rules(), u, x, y);
		} else {
			Unit::bombard(&mut cx.rules(), u, x, y);
		}
		let target = if strike {
			Unit::check_precision_strike_target(cx.gs, u, x, y)
		} else {
			Unit::check_bombard_target(cx.gs, u, x, y)
		};
		if !target {
			return;
		}
		let owner = cx.gs.units[u].owner;
		if holder != -1 && !cx.gs.players[owner as usize].is_at_war_with(holder as u32) {
			return;
		}
		cx.gs.units[u].bombard_y = y;
		cx.gs.units[u].bombard_x = x;
		Unit::set_state(&mut cx.rules(), u, if strike { 0x21 } else { mode });
	}

	/// The road, railroad or colony to a tile of its landmass (modes 0x11
	/// to 0x13).
	pub fn unit_target(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, x: i32, y: i32, mode: i32) {
		let map = &cx.gs.scenario.map;
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return;
		}
		let dx = map.distance_x(x, cx.gs.units[u].x);
		let dy = map.distance_y(y, cx.gs.units[u].y);
		if (dy + dx) / 2 == 0 {
			return;
		}
		// Road, railroad, or colony-to-tile (modes 0x11..0x13) on the same
		// landmass.
		let there = map::tile_at(cx.gs, x, y);
		let here = map::tile_at(cx.gs, cx.gs.units[u].x, cx.gs.units[u].y);
		let landmass = i32::from(cx.gs.tiles[here].get_landmass());
		if i32::from(cx.gs.tiles[there].get_landmass()) != landmass {
			return;
		}
		if mode != 0x11 && mode != 0x12 && mode != 0x13 {
			return;
		}
		Unit::set_state(&mut cx.rules(), u, mode);
		cx.gs.units[u].goto_x = x;
		cx.gs.units[u].goto_y = y;
	}

	/// The debug key's new unit at (x, y): 1, or 0 where none was made.
	pub fn create_unit(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u8 {
		let s = cx.ui.windows.part::<MainScreen>(id);
		let (player, r#type, experience) = (s.debug_player, s.debug_type, s.debug_experience);
		let Some(u) = Player::spawn_unit(&mut cx.rules(), player, r#type, x, y, -1, -1, 0, 0, -1)
		else {
			return 0;
		};
		cx.gs.units[u].experience = experience;
		MainScreen::draw_tile(cx, id, x, y, 1, 0);
		if cx.gs.units[u].owner == cx.ui.windows.part::<MainScreen>(id).screen_player {
			MainScreen::select_unit(cx, id, Some(u), 0);
		}
		// Activate inactive player: tested by player ID bit, set by index
		// and race bits.
		let index = cx.ui.windows.part::<MainScreen>(id).debug_player;
		let player_id = cx.gs.players[index as usize].id as u32;
		if cx.gs.game.player_bits & (1u32 << (player_id & 31)) == 0 {
			cx.gs.game.player_bits |= 1u32 << ((index as u32) & 31);
			let race = cx.gs.players[index as usize].race as u32;
			cx.gs.game.races |= 1u32 << (race & 31);
		}
		1
	}

	/// The group's move or go-to toward (x, y), with the units of its tile
	/// and class (of its type with `like`).
	pub fn join(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, x: i32, y: i32, like: u8) {
		let mut next = 0i32;
		let (ox, oy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let unit_class = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class;
		Unit::set_escortee(&mut cx.rules(), u, -1);
		let mut previous = cx.gs.units[u].id;
		let direction = cx.gs.scenario.map.neighbor_index(ox, oy, x, y, 9);
		let screen = cx.ui.main_screen.id;
		if direction == -1 {
			Unit::set_state(&mut cx.rules(), u, 0x10);
			cx.gs.units[u].goto_x = x;
			cx.gs.units[u].goto_y = y;
		} else {
			MainScreen::move_unit(cx, screen, Some(u), direction, 1);
		}
		if cx.gs.scenario.map.in_bounds(ox, oy) {
			let tile = map::tile_at(cx.gs, ox, oy);
			let mut unit_id = Stack { next: &mut next }.first(cx.gs, tile);
			while unit_id != -1 {
				if let Some(v) = cx.gs.unit_list.object(unit_id)
					&& v != u
					&& moves_left(cx, v) > 0
					&& scenario::unit_type(cx.gs, cx.gs.units[v].r#type).unit_class == unit_class
					&& cx.gs.units[v].container == -1
					&& !(like != 0 && cx.gs.units[v].r#type != cx.gs.units[u].r#type)
					&& cx.gs.units[v].state == 0
					&& cx.gs.units[v].x == ox
					&& cx.gs.units[v].y == oy
				{
					if direction == -1 {
						cx.gs.units[v].group_move = 1;
						Unit::release_escorters(&mut cx.rules(), v);
						let previous_unit = cx
							.gs
							.unit_list
							.object(previous)
							.expect("the group's previous unit");
						Unit::release_escorters(&mut cx.rules(), previous_unit);
						let listed = listed_unit(cx, unit_id).expect("the stack's unit");
						Unit::set_escortee(&mut cx.rules(), listed, previous);
						civ3_engine::audio_helpers::debug_trace();
					} else {
						MainScreen::move_unit(cx, screen, Some(v), direction, 1);
					}
					previous = unit_id;
				}
				unit_id = Stack { next: &mut next }.after(cx.gs);
			}
		}
		if direction == -1 {
			cx.gs.units[u].group_move = 1;
			Unit::take_turn(&mut cx.rules(), u);
		}
		let gui = cx.ui.windows.part::<MainScreen>(id).main_gui.id;
		MainGui::reset_group_buttons(cx, gui);
	}

	/// The group's air units' rebase toward (x, y), with the units of its
	/// tile and class (of its type with `like`).
	pub fn join_air(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, x: i32, y: i32, like: u8) {
		let mut next = 0i32;
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if cx.gs.scenario.map.in_bounds(ux, uy) {
			let tile = map::tile_at(cx.gs, ux, uy);
			let mut unit_id = Stack { next: &mut next }.first(cx.gs, tile);
			while unit_id != -1 {
				// The original asks the unit before it checks it is one; a
				// listed id names a unit.
				let v = cx.gs.unit_list.object(unit_id).expect("the stack's unit");
				let eligible = Unit::check_rebase_target(cx.gs, v, x, y)
					&& moves_left(cx, v) > 0
					&& scenario::unit_type(cx.gs, cx.gs.units[v].r#type).unit_class
						== scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class
					&& Unit::containing_army(cx.gs, v).is_none()
					&& !(like != 0 && cx.gs.units[v].r#type != cx.gs.units[u].r#type)
					&& cx.gs.units[v].state == 0;
				if eligible {
					Unit::rebase(&mut cx.rules(), v, x, y);
				}
				unit_id = Stack { next: &mut next }.after(cx.gs);
			}
		}
		let gui = cx.ui.windows.part::<MainScreen>(id).main_gui.id;
		MainGui::reset_group_buttons(cx, gui);
	}

	/// The map redrawn where the tiles shown (wrapped where the map wraps)
	/// hold (x, y).
	pub fn draw_tile(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		unused_a: i32,
		unused_b: i32,
	) {
		let map = &cx.gs.scenario.map;
		let wraps = map.wrap_flags;
		let (width, height) = (map.width, map.height);
		let wrap = |on: bool, v: i32, size: i32| {
			if on && v < 0 {
				size + v
			} else if on && v >= size {
				v - size
			} else {
				v
			}
		};
		let s = cx.ui.windows.part::<MainScreen>(id);
		let left = wrap(wraps & Map::wraps_x != 0, s.screen_tile_left, width);
		let right = wrap(wraps & Map::wraps_x != 0, s.screen_tile_right, width);
		let top = wrap(wraps & Map::wraps_y != 0, s.screen_tile_top, height);
		let bottom = wrap(wraps & Map::wraps_y != 0, s.screen_tile_bottom, height);
		// Mark map for redraw if tile falls within the visible (possibly
		// wrapped) viewport.
		let within = |v: i32, first: i32, last: i32| {
			if first < last {
				v >= first && v <= last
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
		if cx
			.ui
			.windows
			.part::<MainScreen>(id)
			.tile_on_screen(cx.gs, x, y, 0, 0)
			== 0
		{
			return;
		}
		let tile = map::tile_at(cx.gs, x, y);
		let screen_player = cx.ui.windows.part::<MainScreen>(id).screen_player;
		let seer = cx.gs.players[screen_player as usize].id as u32;
		if cx.gs.tiles[tile].explored & (1u32 << (seer & 31)) != 0 {
			MainScreen::draw_tile(cx, id, x, y, 0, 0);
		}
	}
}
