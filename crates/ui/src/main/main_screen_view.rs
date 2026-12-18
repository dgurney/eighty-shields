//! The main screen's view of the map (which tiles it shows, the tile
//! under a point, the size of a tile at the zoom, its centring on a tile)
//! and its small helpers of the turn, the input timer's tick among them.

use civ3_base::literals::source::FLOAT_HALF;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::{TimerCallback, Word};
use civ3_game::map::{Civ3World, wrap_coord};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::{GameState, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};
use civ3_io::config::EdgeScroll;

use crate::animator_state::ConsoleRender;
use crate::city_form::CityManagementWindow;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::event_sink::{TimerAt, reset_timer, set_timer};
use crate::engine::window::message_pump::game_prepare_screens;
use crate::main_screen::{Console, GameInterface};
use crate::preferences_screen::PreferencesWindow;
use crate::state::{InterfaceState, UiCx};

/// The zoom's tile, in pixels: 0x80 wide and 0x40 high, half as much
/// zoomed out.
fn tile_width(gs: &GameState) -> i32 {
	if gs.scenario.map.is_zoomed(gs) {
		0x40
	} else {
		0x80
	}
}

fn tile_height(gs: &GameState) -> i32 {
	if gs.scenario.map.is_zoomed(gs) {
		0x20
	} else {
		0x40
	}
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
}

/// A tile of the diagonal grid for (x, y), whose x and y must be both even
/// or both odd: one off it is taken for the one beside it, the originals
/// moving x for both.
pub(crate) fn onto_grid(x: i32, y: i32) -> (i32, i32) {
	let mut x = x;
	if (x ^ y) & 1 != 0 {
		if x & 1 != 0 {
			x -= 1;
		}
		if y & 1 != 0 {
			x += 1;
		}
	}
	(x, y)
}

/// The map's place on the screen (map_screen_rect, the map renderer's
/// area): left, top, right and bottom.
fn map_rect(gs: &GameState) -> (i32, i32, i32, i32) {
	let renderer = &gs.scenario.map.renderer;
	(
		renderer.area_left,
		renderer.area_top,
		renderer.area_right,
		renderer.area_bottom,
	)
}

impl Console {
	/// The middle of the tiles shown, on the diagonal grid.
	pub(crate) fn middle_tile(&self) -> (i32, i32) {
		onto_grid(
			(self.screen_tile_left + self.screen_tile_right) / 2,
			(self.screen_tile_top + self.screen_tile_bottom) / 2,
		)
	}

	/// Whether the tile (x, y) of the diagonal grid is shown, `margin`
	/// tiles inside the tiles shown. Only tiles whose x and y are both even
	/// or both odd are shown.
	pub fn tile_on_screen(
		&self,
		gs: &GameState,
		x: i32,
		y: i32,
		margin_x: i32,
		margin_y: i32,
	) -> bool {
		if (x ^ y) & 1 != 0 {
			return false;
		}
		let map = &gs.scenario.map;
		let left = map.wrap_x(self.screen_tile_left + margin_x);
		let right = map.wrap_x(self.screen_tile_right - margin_x);
		let top = map.wrap_y(self.screen_tile_top + margin_y);
		let bottom = map.wrap_y(self.screen_tile_bottom - margin_y);
		let wraps = map.wrap_flags;
		// Where the shown tiles run across the map's edge, a tile past it is
		// counted from the edge, as the left or top one is: the tile and the
		// first shown, each so counted.
		let across = |wrap: bool, first: i32, last: i32, v: i32, size: i32| {
			let start = wrap_coord(first, size, wrap);
			if start <= last {
				return (v, first);
			}
			let v = if v > start && v < size { v - size } else { v };
			let first = if first > 0 { first - size } else { first };
			(v, first)
		};
		let (tx, left) = across(wraps & Civ3World::WRAPS_X != 0, left, right, x, map.width);
		let (ty, top) = across(wraps & Civ3World::WRAPS_Y != 0, top, bottom, y, map.height);
		tx > left && tx < right && ty > top && ty < bottom
	}

	/// Whether the unit's tile is shown, `margin` tiles inside the tiles
	/// shown.
	pub fn unit_on_screen(
		&self,
		gs: &GameState,
		unit: UnitRef,
		margin_x: i32,
		margin_y: i32,
	) -> bool {
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		self.tile_on_screen(gs, x, y, margin_x, margin_y)
	}

	/// The tile under the point (sx, sy) of the map, and whether it is on
	/// the map (0x004e3d69): floor divisions of the point's two diagonals by
	/// a cell.
	pub fn pixel_to_tile(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32) -> (i32, i32, bool) {
		let hh = tile_height(cx.gs) / 2;
		let hw = tile_width(cx.gs) / 2;
		let screen_data = screen(cx, id);
		let px = (screen_data.scroll_x + sx) * hh;
		let py = (screen_data.scroll_y + sy) * hw;
		let cell = 2 * hw * hh;
		let mid = cell / 2;
		let mut a = mid - py + px;
		if a < 0 {
			a -= cell;
		}
		let across = a / cell;
		let mut b = mid + px + py;
		if b < 0 {
			b -= cell;
		}
		let down = b / cell;
		let map = &cx.gs.scenario.map;
		let x = down + across - 1;
		let x = wrap_coord(x, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0);
		let y = down - across - 1;
		let y = wrap_coord(y, map.height, map.wrap_flags & Civ3World::WRAPS_Y != 0);
		(x, y, map.in_bounds(x, y))
	}

	/// The tile shown, the map centred on it where it was not (true then).
	pub fn show_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
		let hidden = !screen(cx, id).tile_on_screen(cx.gs, x, y, 4, 6);
		if hidden {
			screen_mut(cx, id).blink = 0;
			Console::center_on(cx, id, x, y, 0, 0);
			game_prepare_screens(cx);
		}
		hidden
	}

	/// The map centred on (x, y), but under a network game's city screen
	/// unless `always`. A tile off the diagonal grid is taken for the one
	/// beside it.
	pub fn center_on(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, force: i32, always: u8) {
		let city_form = cx.ui.city_management.id;
		if Window::shown(cx, city_form) != 0 && is_multiplayer(cx.gs) && always == 0 {
			return;
		}
		let (x, y) = onto_grid(x, y);
		let px = (x + 1) * (tile_width(cx.gs) / 2);
		let py = (y + 1) * (tile_height(cx.gs) / 2);
		let (left, top, right, bottom) = map_rect(cx.gs);
		Console::set_scroll_position(
			cx,
			id,
			px - (right - left) / 2,
			py - (bottom - top) / 2,
			force as u8,
		);
	}

	/// The view's top left at the pixel (px, py) of the map, its scroll
	/// (0x004df700, which stores them at 0x004df721 and 0x004df727), kept on
	/// it but under the city screen; the tiles shown set and the map redrawn
	/// where it moved, or with `force`. Its third argument is not read.
	pub fn set_scroll_position(cx: &mut UiCx<'_>, id: WindowId, px: i32, py: i32, force: u8) {
		let tw = tile_width(cx.gs);
		let th = tile_height(cx.gs);
		let city_open = {
			let form = cx.ui.city_management.id;
			cx.ui.windows.part::<CityManagementWindow>(form).is_open != 0
		};
		let map = &cx.gs.scenario.map;
		let (left, top, right, bottom) = map_rect(cx.gs);
		let (wraps, map_w, map_h) = (map.wrap_flags, map.width, map.height);
		let screen = screen_mut(cx, id);
		let (old_x, old_y) = (screen.scroll_x, screen.scroll_y);
		screen.scroll_x = px;
		screen.scroll_y = py;
		// The map's size in pixels.
		let map_width = (tw / 2) * map_w;
		let map_height = (th / 2) * map_h;
		let view_height = bottom - top;
		// Kept on the map, but under the city screen: round it where it
		// wraps, else within half a tile of its edges (or, with the flag 4
		// [guess: no poles], from 0 to its edge).
		if !city_open {
			if wraps & Civ3World::WRAPS_X == 0 {
				let last = left - right + map_width;
				screen.scroll_x = screen.scroll_x.min(last).max(tw / 2);
			} else if screen.scroll_x < 0 {
				screen.scroll_x += map_width;
			} else if screen.scroll_x > map_width {
				screen.scroll_x -= map_width;
			}
			let y = screen.scroll_y;
			if wraps & Civ3World::WRAPS_Y != 0 {
				if y < 0 {
					screen.scroll_y = y + map_height;
				} else if y > map_height {
					screen.scroll_y = y - map_height;
				}
			} else if wraps & 4 != 0 {
				let last = th / 2 - view_height + map_height;
				screen.scroll_y = y.min(last).max(0);
			} else {
				let last = map_height - view_height;
				screen.scroll_y = y.min(last).max(th / 2);
			}
		}
		if force == 0 && old_x == screen.scroll_x && old_y == screen.scroll_y {
			return;
		}
		// The tiles shown, one more around, and the map to be drawn anew.
		let (x, y) = (screen.scroll_x, screen.scroll_y);
		screen.screen_tile_left = (left + x) / (tw / 2) - 1;
		screen.screen_tile_right = (right + x) / (tw / 2) + 1;
		screen.render.map_redraw = 1;
		screen.screen_tile_top = (top + y) / (th / 2) - 1;
		screen.screen_tile_bottom = (bottom + y) / (th / 2) + 1;
	}

	/// A scroll's step at the scroll speed and zoom, its width and height:
	/// a whole tile, half or a quarter, the speed kept from 0 to 2.
	pub fn tile_size(cx: &mut UiCx<'_>, id: WindowId) -> (i32, i32) {
		let (tw, th) = (tile_width(cx.gs), tile_height(cx.gs));
		let screen = screen_mut(cx, id);
		let speed = screen.scroll_speed.clamp(0, 2);
		screen.scroll_speed = speed;
		let shift = 2 - speed;
		(tw >> shift, th >> shift)
	}

	/// The turn skipped of each of `player`'s units.
	pub fn skip_units(cx: &mut UiCx<'_>, player: i32) {
		for unit_id in 0..=cx.gs.unit_list.last {
			if let Some(unit) = find_unit(cx.gs, unit_id)
				&& cx.gs.units[unit].owner == player
			{
				Unit::skip_turn(cx.gs, unit);
			}
		}
	}

	/// Whether a person plays `player` and its scenario's leader still
	/// sits out this turn (biq::Leader::skip_first_turn).
	pub fn player_sits_out(cx: &mut UiCx<'_>, player: i32) -> u8 {
		let race = cx.gs.players[player as usize].id;
		if cx.gs.game.human_players & (1u32 << (race as u32 & 31)) == 0 {
			return 0;
		}
		if cx.gs.scenario.leader_count <= 0 || cx.gs.scenario.first_human_player <= -1 {
			return 0;
		}
		if race == 0 {
			return 0;
		}
		let leader = scenario::record(
			cx.gs.scenario.leaders.as_deref(),
			if race > 0 { race - 1 } else { race },
		);
		u8::from(leader.skip_first_turn > cx.gs.game.turn)
	}

	/// Clear the selection cycle and each unit's membership flag.
	pub fn reset_units(cx: &mut UiCx<'_>, id: WindowId) {
		for unit_id in 0..=cx.gs.unit_list.last {
			if let Some(unit) = find_unit(cx.gs, unit_id) {
				cx.gs.units[unit].in_selection_cycle = 0;
			}
		}
		let screen = screen_mut(cx, id);
		screen.cycle_cursor = None;
		screen.clear_selectable();
	}

	/// The preferences screen run (PreferencesWindow::run_prefs) and the
	/// interface refreshed where it is open.
	pub fn preferences(cx: &mut UiCx<'_>, id: WindowId) {
		let prefs = cx.ui.preferences_screen.id;
		PreferencesWindow::run_prefs(cx, prefs);
		let gui = screen(cx, id).game_interface.id;
		if cx.ui.windows.part::<GameInterface>(gui).open != 0 {
			dispatch::redraw(cx, gui);
		}
	}

	/// The map scrolled where the pointer is within 16 pixels of the map's
	/// edge on the screen, and the game's window has the focus (the
	/// original compares the focused window's module with jgl's): each way
	/// by twice the tile's size over the distance to the edge plus one,
	/// centred anew where that moved it (0x004de430).
	pub fn edge_scroll(cx: &mut UiCx<'_>, id: WindowId) {
		if !civ3_window::has_focus() || cx.ui.map_pan_drag.is_some() {
			return;
		}
		match civ3_io::config::current().edge_scroll {
			EdgeScroll::Always => {}
			EdgeScroll::Fullscreen if civ3_window::display::fullscreen() => {}
			EdgeScroll::Fullscreen | EdgeScroll::Off => return,
		}
		let (mut x, mut y) = (screen(cx, id).scroll_x, screen(cx, id).scroll_y);
		let (mut px, mut py) = (0, 0);
		Window::from_pointer(cx, id, &mut px, &mut py);
		Window::to_screen(cx, id, &mut px, &mut py);
		let (left, top, right, bottom) = map_rect(cx.gs);
		let (across, down) = (right - left, bottom - top);
		if !(0..across).contains(&px) || !(0..down).contains(&py) {
			return;
		}
		let (w, h) = Console::tile_size(cx, id);
		if (0..0x10).contains(&px) {
			x += -(w / (px + 1)) * 2;
		}
		if (across - 0x10..across).contains(&px) {
			x += w / (across - px) * 2;
		}
		if (0..0x10).contains(&py) {
			y += -(h / (py + 1)) * 2;
		}
		if (down - 0x10..down).contains(&py) {
			y += h / (down - py) * 2;
		}
		let screen_data = screen(cx, id);
		if x != screen_data.scroll_x || y != screen_data.scroll_y {
			Console::set_scroll_position(cx, id, x, y, 0);
		}
	}

	/// A network game's tick of the main screen, as the game poll's
	/// animations run it (0x004dd740): input_tick's blink of the selected
	/// unit where the turn waits with no unit selected and no modal window
	/// open, without input_tick's tests of the game and with the screen's
	/// own interface and animator; then the sound stopped and the
	/// animations run.
	pub fn mp_tick(cx: &mut UiCx<'_>, id: WindowId) {
		let frequency = civ3_core::timer::frequency();
		cx.ui.input_tick_now = civ3_core::timer::counter();
		let screen_data = screen(cx, id);
		if screen_data.turn_waiting != 0
			&& screen_data.current_unit_holder.current_unit.is_none()
			&& !modal_open(cx)
		{
			let gui = screen_data.game_interface.id;
			blink_tick(cx, frequency, gui);
		}
		civ3_game::audio_policy::auto_update_build_music(&mut cx.rules());
		ConsoleRender::update_states(cx);
	}

	/// The main screen left for the menu: its quit's popup, and back to the
	/// menu where the game is quitting. Returns what the original leaves:
	/// the quit's flag.
	pub fn leave(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Console::cancel(cx, id);
		let quitting = cx.gs.quit_game as u32;
		if quitting != 0 {
			cx.gs.back_to_menu = 1;
		}
		quitting
	}
}

/// Whether a modal window is open (the window system's count).
fn modal_open(cx: &UiCx<'_>) -> bool {
	cx.ui.window_system.modal_count != 0
}

/// The selected unit's blink flipped and the main interface `gui`
/// refreshed where half a second of the performance counter has passed
/// since its last flip (input_tick_now, input_blink_since), the counter's
/// frequency at `frequency`.
fn blink_tick(cx: &mut UiCx<'_>, frequency: i64, gui: WindowId) {
	let since = cx.ui.input_tick_now - cx.ui.input_blink_since;
	let elapsed = since as f64 / frequency as f64;
	let half = f64::from(FLOAT_HALF);
	// fcom sets C0 for < or unordered (NaN), so !(sw & 0x0100) is >=.
	if elapsed >= half {
		dispatch::redraw(cx, gui);
		let screen = cx.ui.console.id;
		let screen_data = screen_mut(cx, screen);
		screen_data.blink = i32::from(screen_data.blink == 0);
		cx.ui.input_blink_since = civ3_core::timer::counter();
	}
}

/// The input timer's tick (0x004de5c0), while a game runs, is not quitting
/// and is no network game: with the turn waiting for a person's orders and
/// no unit selected or modal window open, the selected unit's blink
/// flipped and the main interface refreshed each half second of the
/// performance counter; then the sound stopped [guess: an ended one
/// released], the animations run and, as the turn waits with no modal
/// window, the map scrolled at its edges. Its word is not read; what it
/// returns nothing reads.
pub fn input_tick(cx: &mut UiCx<'_>) {
	if cx.gs.no_game_running != 0 || cx.gs.quit_game != 0 {
		return;
	}
	if is_multiplayer(cx.gs) {
		return;
	}
	let frequency = civ3_core::timer::frequency();
	cx.ui.input_tick_now = civ3_core::timer::counter();
	let screen = cx.ui.console.id;
	let waiting =
		|cx: &UiCx<'_>| cx.ui.windows.part::<Console>(screen).turn_waiting != 0 && !modal_open(cx);
	let console = cx.ui.windows.part::<Console>(screen);
	if waiting(cx) && console.current_unit_holder.current_unit.is_none() {
		let gui = console.game_interface.id;
		blink_tick(cx, frequency, gui);
	}
	civ3_game::audio_policy::auto_update_build_music(&mut cx.rules());
	ConsoleRender::update_states(cx);
	if waiting(cx) {
		Console::edge_scroll(cx, screen);
	}
}

/// The input timer stopped.
pub fn input_pause(cx: &mut UiCx<'_>) {
	reset_timer(cx, TimerAt::Input);
}

/// The input timer started again: input_tick each 0x42 milliseconds (its
/// user 1, its delay 0x42).
pub fn input_resume(cx: &mut UiCx<'_>) {
	set_timer(
		cx,
		TimerAt::Input,
		TimerCallback::InputTick,
		Word::Integer(1),
		0x42,
		0x42,
	);
}

/// The map view to be drawn anew (the main screen's map view's flags' bit
/// 0).
pub fn request_redraw(ui: &mut InterfaceState) {
	let gui = ui.windows.part::<Console>(ui.console.id).game_interface.id;
	ui.windows.part_mut::<GameInterface>(gui).navigator.laid_out |= 1;
}

/// The main screen's exit destructor: its destructor, its storage the
/// interface's.
pub fn main_screen_destroy(cx: &mut UiCx<'_>) {
	let screen = cx.ui.console.id;
	Console::destruct(cx, screen);
}
