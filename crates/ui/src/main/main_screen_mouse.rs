//! The main screen's mouse, its buttons' presses, releases and double
//! clicks and its moves, which choose a tile's unit, open a city or a
//! unit's report, carry out a mode's command on a tile or start the go-to
//! that a held button drags.

use civ3_engine::regions::WindowId;
use civ3_engine::timer::{TimerMethod, Word};
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::map::map::city_at;
use civ3_game::state::{GameState, find_unit};
use civ3_game::unit::Unit;

use crate::advisor_espionage::EspionageWindow;
use crate::civilopedia::Civilopedia;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::event_sink::{self, TimerAt};
use crate::engine::window::message_pump::cursor_update;
use crate::main_screen::{Console, GameInterface};
use crate::source_literals::{STR_GCON_EMBASSIES, STR_GCON_ESPIONAGE};
use crate::state::UiCx;

/// The go-to command for a dragged unit.
pub(crate) const COMMAND_GO_TO: u32 = 0x10;
/// Commands that take a target tile.
const GO_TO: i32 = 1;
const LIKE_GO_TO: i32 = 0x12;
const CREATE_UNIT: i32 = 12;
/// The drag's and the click's timers: the hold that starts a drag and the
/// wait for a double click, in milliseconds, of the windows' timer mode.
const HOLD_WAIT: u32 = 500;
const CLICK_WAIT: u32 = 250;
const TIMER_MODE: u32 = 5;
/// The parts of a city's box under the mouse (Console::city_box_at):
/// none, the espionage icon, the name [guess], the embassies' icon.
const NO_BOX: i32 = -1;
const BOX_ESPIONAGE: i32 = 0;
const BOX_NAME: i32 = 1;
const BOX_EMBASSIES: i32 = 2;
/// The debug mode's show-all copy.
const REVEAL_ALL: u32 = 8;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
}

/// The interface's input shut off: by a task (keys_off) or the main menu.
fn input_off(cx: &UiCx<'_>) -> bool {
	cx.ui.keys_off != 0 || cx.ui.main_menu_shown != 0
}

/// An invalid target blocks the underlying command until the cursor moves.
fn mode(cx: &UiCx<'_>, id: WindowId) -> i32 {
	let screen_data = screen(cx, id);
	if screen_data.invalid_target_cursor != 0 {
		Console::INVALID_TARGET
	} else {
		screen_data.mode
	}
}

/// The map's index of the tile (x, y), as the inlined map_tile callers
/// make it: half a row per y.
fn tile_index(gs: &GameState, x: i32, y: i32) -> u32 {
	(((gs.scenario.map.width >> 1) as u32).wrapping_mul(y as u32) + ((x as u32 & 0xffff) >> 1))
		& 0xffff
}

fn tile_at_index(gs: &GameState, x: i32, y: i32) -> civ3_game::map::TileRef {
	gs.scenario.map.tile(gs, tile_index(gs, x, y) as i32)
}

/// A packed tile of a timer's context: y half rows and x's half.
fn pack(gs: &GameState, x: i32, y: i32) -> u32 {
	tile_index(gs, x, y)
}

/// A timer's packed tile back to its x and y.
fn unpack(gs: &GameState, packed: u32) -> (i32, i32) {
	let row = gs.scenario.map.width >> 1;
	let at = (packed & 0xffff) as i32;
	let (q, r) = (at / row, at % row);
	(((q & 1) + r * 2) & 0xffff, q & 0xffff)
}

/// The place of the screen's hold timer, or its click timer.
fn timer_at(id: WindowId, hold: bool) -> TimerAt {
	let at = if hold {
		Console::HOLD_TIMER_OFFSET
	} else {
		Console::CLICK_TIMER_OFFSET
	};
	TimerAt::Window(id, at)
}

fn reset_timer(cx: &mut UiCx<'_>, id: WindowId, hold: bool) {
	event_sink::reset_timer(cx, timer_at(id, hold));
}

/// A timer of the screen set to `method` of the screen and a packed tile,
/// once after `wait` milliseconds, on the window's messages.
fn set_window_timer(
	cx: &mut UiCx<'_>,
	id: WindowId,
	hold: bool,
	method: TimerMethod,
	packed: u32,
	wait: u32,
) {
	let at = timer_at(id, hold);
	let tick_object = at.tick_object(cx);
	event_sink::reset_timer(cx, at);
	let console = cx.ui.windows.part_mut::<Console>(id);
	let timer = if hold {
		&mut console.hold_timer
	} else {
		&mut console.click_timer
	};
	timer.configure_method_fields(
		Some(method),
		Word::Window(id),
		Word::Integer(packed),
		wait,
		TIMER_MODE,
	);
	timer.start_window(tick_object);
}

/// The tile's map brought to (x, y) and its top unit selected, where it is
/// the screen player's and not the selected one's tile.
fn select_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	reset_timer(cx, id, false);
	let screen_data = screen_mut(cx, id);
	screen_data.clicked_box_part = NO_BOX;
	screen_data.clicked_city = None;
	Console::center_on(cx, id, x, y, 0, 0);
	let mut unit_id = -1;
	if cx.gs.scenario.map.in_bounds(x, y) {
		let tile = tile_at_index(cx.gs, x, y);
		// The list's second argument, none, pushed before the tile is
		// asked.
		let first = cx.gs.tiles[tile].stack_index();
		let mut next = 0;
		unit_id = cx.gs.tile_units.get(first, &mut next);
	}
	let Some(top) = find_unit(cx.gs, unit_id) else {
		return;
	};
	if cx.gs.units[top].owner != screen(cx, id).screen_player {
		return;
	}
	if let Some(current) = screen(cx, id).current_unit_holder.current_unit
		&& cx.gs.units[current].x == x
		&& cx.gs.units[current].y == y
	{
		return;
	}
	if let Some(unit) = Console::unit_at(cx, id, x, y, None) {
		Unit::select(&mut cx.rules(), unit);
	}
}

fn clear_drag(cx: &mut UiCx<'_>, id: WindowId) {
	screen_mut(cx, id).drag = [-1; 4];
}

/// A drag ended, the cursor kept as it is.
fn end_drag(cx: &mut UiCx<'_>, id: WindowId) {
	let screen = screen_mut(cx, id);
	if screen.dragging == 0 {
		return;
	}
	screen.dragging = 0;
	let main = cx.ui.console.id;
	screen_mut(cx, main).render.keep_cursor = 1;
}

/// A drag's go-to aimed at (x, y), where the unit's tile is on the map:
/// the go-to's command given where no mode is, the drag's end moved, and
/// the drag's sound.
fn drag_to(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	if screen(cx, id).mode == 0 {
		Console::issue_command(cx, id, COMMAND_GO_TO, None);
	}
	let screen_data = screen_mut(cx, id);
	screen_data.drag[2] = x;
	screen_data.drag[3] = y;
}

fn drag_from_on_map(cx: &UiCx<'_>, id: WindowId) -> bool {
	let screen_data = screen(cx, id);
	let map = &cx.gs.scenario.map;
	screen_data.drag[0] >= 0
		&& screen_data.drag[0] < map.width
		&& screen_data.drag[1] >= 0
		&& screen_data.drag[1] < map.height
}

/// The mode's command ended, with the range it showed, the screen
/// refreshed where it showed one.
fn end_mode(cx: &mut UiCx<'_>, id: WindowId) {
	let shown = cx.gs.scenario.map.renderer.range_shown;
	Console::set_mode(cx, id, 0, 0xffff_ffffu32 as i32);
	cx.gs.scenario.map.renderer.range_shown = 0;
	if shown != 0 {
		dispatch::redraw(cx, id);
	}
}

/// The main screen's hold timer's method (0x004ee6b0, the screen, a packed
/// tile): the drag starts where the mouse is still on the held tile.
pub fn console_hold_timer(cx: &mut UiCx<'_>, screen_word: Word, packed: Word) {
	let Word::Window(id) = screen_word else {
		return;
	};
	let packed = match packed {
		Word::Integer(packed) => packed,
		Word::Window(_) | Word::Object(_) => 0,
	};
	if screen(cx, id).left_held == 0 {
		return;
	}
	let (x, y) = unpack(cx.gs, packed);
	let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
	let (tx, ty, _) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
	if tx != x || ty != y || !drag_from_on_map(cx, id) {
		return;
	}
	drag_to(cx, id, x, y);
}

/// The main screen's click timer's method (0x004ee590, the screen, a
/// packed tile): no double click came, so the tile of the click selected.
pub fn console_click_timer(cx: &mut UiCx<'_>, screen_word: Word, packed: Word) {
	let Word::Window(id) = screen_word else {
		return;
	};
	let packed = match packed {
		Word::Integer(packed) => packed,
		Word::Window(_) | Word::Object(_) => 0,
	};
	let (x, y) = unpack(cx.gs, packed);
	select_tile(cx, id, x, y);
}

/// Whether `player` has explored the tile (x, y), by its index
/// (0x004eded0).
pub fn player_has_explored_tile(gs: &GameState, player: u32, x: u32, y: i32) -> bool {
	let tile = gs
		.scenario
		.map
		.tile(gs, tile_index(gs, (x & 0xffff) as i32, y) as i32);
	let id = gs.players[player as usize].id as u32;
	(1u32 << (id & 31)) & gs.tiles[tile].explored != 0
}

/// What the screen player sees of the tile by the index of (x, y): its
/// units', cities' and other means, and air reconnaissance.
fn seen_at(gs: &GameState, x: i32, y: i32) -> u32 {
	let tile = &gs.tiles[tile_at_index(gs, x, y)];
	tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon
}

impl Console {
	/// The left button's release anywhere (slot 0x7c, 0x004eb090): a mode's
	/// command ended; a go-to's carried out on the tile.
	pub fn handle_left_up(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) {
		if cx.ui.keys_off != 0 || cx.ui.main_menu_shown != 0 || cx.es.key_swallowed != 0 {
			return;
		}
		if screen(cx, id).double_clicked != 0 {
			screen_mut(cx, id).double_clicked = 0;
		}
		let gui = screen(cx, id).game_interface.id;
		if cx.ui.windows.part::<GameInterface>(gui).dragging_navigator != 0 {
			cx.ui
				.windows
				.part_mut::<GameInterface>(gui)
				.dragging_navigator = 0;
		}
		let m = mode(cx, id);
		// The debug unit's mode stays on for the next placement.
		if m != 0 && m != CREATE_UNIT {
			end_mode(cx, id);
		}
		if m != GO_TO && m != LIKE_GO_TO {
			return;
		}
		screen_mut(cx, id).left_held = 0;
		reset_timer(cx, id, true);
		end_drag(cx, id);
		clear_drag(cx, id);
		let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return;
		}
		let Some(current) = screen(cx, id).current_unit_holder.current_unit else {
			return;
		};
		let main = cx.ui.console.id;
		screen_mut(cx, main).render.keep_cursor = 1;
		if Unit::can_perform_action(&mut cx.rules(), current, UnitPrototype::BUILD_CITY_ACTION) {
			screen_mut(cx, main).render.map_redraw = 1;
		}
		Console::handle_cursor_action(cx, id, m, tx, ty);
	}

	/// The left button's press (slot 0x78, 0x004eb630): the press that ends
	/// a double click does nothing else; held on the tile, the selected
	/// unit's go-to can be dragged from it.
	pub fn left_down(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) {
		if input_off(cx) {
			return;
		}
		if screen(cx, id).double_clicked != 0 {
			screen_mut(cx, id).double_clicked = 0;
			return;
		}
		if screen(cx, id).mode != 0 {
			return;
		}
		let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return;
		}
		let Some(screen_data) = screen(cx, id).current_unit_holder.current_unit else {
			return;
		};
		screen_mut(cx, id).left_held = 1;
		let (x, y) = (tx, ty);
		let packed = pack(cx.gs, x, y);
		set_window_timer(
			cx,
			id,
			true,
			TimerMethod::ConsoleHoldTimer,
			packed,
			HOLD_WAIT,
		);
		let (ux, uy) = (cx.gs.units[screen_data].x, cx.gs.units[screen_data].y);
		let s = screen_mut(cx, id);
		s.drag[0] = ux;
		s.drag[1] = uy;
		s.drag[3] = y;
		s.drag[2] = x;
		s.dragging = 0;
	}

	/// The left button's release (slot 0x74, 0x004eb1d0): a mode's command
	/// carried out on the tile; else what the click came on, a city's box,
	/// else a city's tile, and the unit there; with neither, the tile
	/// selected now, else after the wait for a double click.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) {
		cx.ui.zoom_city = -1;
		if cx.es.key_swallowed != 0 {
			cx.es.key_swallowed = 0;
			return;
		}
		if cx.ui.main_menu_shown != 0 {
			crate::screens::main_menu::main_menu_click(cx);
			return;
		}
		if cx.ui.keys_off != 0 {
			return;
		}
		screen_mut(cx, id).left_held = 0;
		reset_timer(cx, id, true);
		end_drag(cx, id);
		clear_drag(cx, id);
		let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return;
		}
		let m = mode(cx, id);
		// Creating units stays on so one popup can place several, where the
		// original places one; a right-click ends it.
		if m != 0 && m != CREATE_UNIT {
			end_mode(cx, id);
		}
		if m == Console::INVALID_TARGET {
			return;
		}
		if m != 0 {
			let main = cx.ui.console.id;
			screen_mut(cx, main).render.keep_cursor = 1;
			Console::handle_cursor_action(cx, id, m, tx, ty);
			return;
		}
		let hit = Console::city_box_at(cx, id, sx, sy);
		let part = hit.map_or(NO_BOX, |(part, _)| part);
		let screen_data = screen_mut(cx, id);
		screen_data.clicked_city = hit.map(|(_, city)| city);
		screen_data.clicked_box_part = part;
		let (x, y) = (tx, ty);
		if part == NO_BOX {
			screen_mut(cx, id).clicked_city = city_at(cx.gs, x, y);
		}
		let clicked_unit = Console::unit_at(cx, id, x, y, None);
		screen_mut(cx, id).clicked_unit = clicked_unit;
		let screen_data = screen(cx, id);
		if screen_data.clicked_city.is_none() && screen_data.clicked_box_part == NO_BOX {
			select_tile(cx, id, x, y);
			return;
		}
		let packed = pack(cx.gs, x, y);
		// Selecting the garrison clears the city needed by a second tap.
		let wait = if cx.ui.phone.is_some() {
			crate::phone::DOUBLE_TAP_MS
		} else {
			CLICK_WAIT
		};
		set_window_timer(cx, id, false, TimerMethod::ConsoleClickTimer, packed, wait);
	}

	/// The right button's release (slot 0x80, 0x004eb480): a mode cancelled
	/// (the arrow back, and the mode's target and path worked out again for
	/// the mouse's tile where it is off the map); else a city's box's icons
	/// open their Civilopedia pages, and elsewhere the tile's menu.
	pub fn handle_right_click(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) {
		cx.ui.zoom_city = -1;
		if input_off(cx) {
			return;
		}
		end_drag(cx, id);
		clear_drag(cx, id);
		let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return;
		}
		if mode(cx, id) != 0 {
			let shown = cx.gs.scenario.map.renderer.range_shown != 0;
			if screen(cx, id).mode != 0 {
				let (hot_x, hot_y) = (cx.ui.cursor_hot_x[0], cx.ui.cursor_hot_y[0]);
				Console::mode_cursor(cx, id, 0, hot_x, hot_y);
			}
			screen_mut(cx, id).mode_range = -1;
			let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
			let (mx, my, on_map) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
			if !on_map {
				Console::mode_target(cx, id, mx, my);
				let mode = screen(cx, id).mode;
				if mode != 0 && mode != Window::ARROW_CURSOR {
					Console::mode_path(cx, id);
				}
			}
			cx.gs.scenario.map.renderer.range_shown = 0;
			if shown {
				dispatch::redraw(cx, id);
			}
			return;
		}
		let part = Console::city_box_at(cx, id, sx, sy).map_or(NO_BOX, |(part, _)| part);
		if part == NO_BOX {
			Console::right_click_tile(cx, id, tx, ty, sx, sy);
		} else {
			Self::city_icon_help(cx, part);
		}
	}

	pub(crate) fn city_icon_help(cx: &mut UiCx<'_>, part: i32) {
		let pedia = cx.ui.civilopedia.id;
		if part == BOX_EMBASSIES {
			Civilopedia::view_entry_by_key(cx, pedia, STR_GCON_EMBASSIES, true);
		} else if part == BOX_ESPIONAGE {
			Civilopedia::view_entry_by_key(cx, pedia, STR_GCON_ESPIONAGE, true);
		}
	}

	/// The mouse's move (slot 0x6c, 0x004eb710): a drag's go-to follows the
	/// mouse onto another tile; else the mode's target for the tile, and
	/// where it has none the mode ends, and the target and path are worked
	/// out for the mouse's tile where it is off the map. Then the
	/// interface's move.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) {
		let screen_data = screen_mut(cx, id);
		screen_data.mouse_x = sx;
		screen_data.mouse_y = sy;
		if input_off(cx) {
			return;
		}
		let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return;
		}
		if drag_from_on_map(cx, id) {
			let (x, y) = (tx, ty);
			let screen_data = screen(cx, id);
			if x != screen_data.drag[2] || y != screen_data.drag[3] {
				drag_to(cx, id, x, y);
			}
			return;
		}
		if !Console::mode_target(cx, id, tx, ty) {
			if screen(cx, id).mode != 0 {
				let screen_data = screen_mut(cx, id);
				screen_data.mode = 0;
				screen_data.invalid_target_cursor = 0;
				Window::set_cursor(cx, id, Window::ARROW_CURSOR);
				cursor_update(cx);
			}
			screen_mut(cx, id).mode_range = -1;
			let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
			let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
			if !on_map {
				Console::mode_target(cx, id, tx, ty);
				let mode = screen(cx, id).mode;
				if mode != 0 && mode != Window::ARROW_CURSOR {
					Console::mode_path(cx, id);
				}
			}
		}
		let gui = screen(cx, id).game_interface.id;
		dispatch::on_mouse_move(cx, gui, sx as u32, sy as u32);
	}

	/// The left button's double click (slot 0x98, 0x004eada0): a mode
	/// reset; a city's box's espionage, but on its name; else the clicked
	/// city opened (the screen player's where it has explored the city's
	/// tile, another's only with the debug mode's show-all) and another
	/// player's unit there reported, where the screen player sees its tile.
	pub fn double_click(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) {
		if cx.ui.main_menu_shown != 0 {
			crate::screens::main_menu::main_menu_pick(cx, 0xffff_ffffu32 as i32);
			return;
		}
		if cx.ui.keys_off != 0 {
			return;
		}
		let (_, _, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return;
		}
		reset_timer(cx, id, false);
		end_drag(cx, id);
		clear_drag(cx, id);
		let player = screen(cx, id).screen_player;
		if mode(cx, id) != 0 {
			Console::mode_reset(cx, id);
		} else if screen(cx, id).clicked_box_part != NO_BOX {
			if screen(cx, id).clicked_box_part != BOX_NAME {
				let espionage = cx.ui.espionage_window.id;
				EspionageWindow::open_on(cx, espionage, 0xffff_ffffu32 as i32);
			}
		} else {
			// The unit and city a press on the map chose stay until the next
			// such press, which may come turns later, after the game has freed
			// them.
			if let Some(city) = screen(cx, id)
				.clicked_city
				.filter(|&c| cx.gs.cities.contains(c))
			{
				let mut open = false;
				if i32::from(cx.gs.cities[city].owner) == player
					|| Game::has_debug_bit(cx.gs, REVEAL_ALL)
				{
					if Game::has_debug_bit(cx.gs, REVEAL_ALL) {
						open = true;
					} else {
						let (x, y) = (cx.gs.cities[city].x, cx.gs.cities[city].y);
						open = player_has_explored_tile(
							cx.gs,
							player as u32,
							i32::from(x) as u32,
							i32::from(y),
						) || Game::has_debug_bit(cx.gs, REVEAL_ALL);
					}
				}
				if open {
					City::zoom_to(&mut cx.rules(), city, 0);
				}
			}
			if let Some(screen_data) = screen(cx, id)
				.clicked_unit
				.filter(|&u| cx.gs.units.contains(u))
				&& cx.gs.units[screen_data].owner != player
			{
				let (x, y) = (cx.gs.units[screen_data].x, cx.gs.units[screen_data].y);
				let seen = seen_at(cx.gs, x, y);
				let race = cx.gs.players[player as usize].id as u32;
				if seen & (1u32 << (race & 31)) != 0 || Game::has_debug_bit(cx.gs, REVEAL_ALL) {
					Console::other_unit(cx, id, screen_data, false);
				}
			}
		}
		let s = screen_mut(cx, id);
		s.clicked_box_part = NO_BOX;
		s.clicked_city = None;
		s.double_clicked = 1;
	}

	/// The part of a city's box under the screen's point (sx, sy) of the
	/// tile it is on, and the city in `city` (0x004eab10): for each city of
	/// the list in order, it held in `city`, where it is within three tiles
	/// of the tile across and its y three below to three above it (its
	/// first three by map_wrap_y, the rest wrapped where the map wraps
	/// vertically), the box's icon under the point where its box was drawn;
	/// the first icon found and its city, none for a point on no tile.
	pub fn city_box_at(
		cx: &mut UiCx<'_>,
		id: WindowId,
		sx: i32,
		sy: i32,
	) -> Option<(i32, CityRef)> {
		// A phone tests the projected icons directly. Their desktop
		// coordinates can lie on unrelated map tiles after a pinch.
		if cx.ui.phone.is_some() {
			return None;
		}
		let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
		if !on_map {
			return None;
		}
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		let x = tx;
		let mut found = -1;
		for i in 0..=gs.city_list.last {
			let Some(at) = gs.city_list.object(i) else {
				continue;
			};
			let (city_x, city_y) = (i32::from(gs.cities[at].x), i32::from(gs.cities[at].y));
			let across = (-3..=3).rev().any(|d| city_x == map.wrap_x(x + d));
			if !across {
				continue;
			}
			let y = ty;
			let mut down = (1..=3).rev().any(|d| city_y == map.wrap_y(y + d));
			if !down {
				let wraps = map.wrap_flags & civ3_game::map::Civ3World::WRAPS_Y != 0;
				down = (-3..=0).rev().any(|d| {
					let mut v = y + d;
					if wraps {
						v = if v < 0 {
							v + map.height
						} else if v >= map.height {
							v - map.height
						} else {
							v
						};
					}
					city_y == v
				});
				if !down {
					continue;
				}
			}
			// The original pushes the city again for the slot clicked_on_espionage_icon
			// does not read.
			if found == -1 && gs.cities[at].hud_drawn != 0 {
				found = crate::city::city_draw::clicked_on_espionage_icon(gs, at, sx, sy);
			}
			if found != -1 {
				return Some((found, at));
			}
		}
		None
	}
}
