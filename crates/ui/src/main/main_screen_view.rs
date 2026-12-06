//! The main screen's view of the map (which tiles it shows, the tile
//! under a point, the size of a tile at the zoom, its centring on a tile)
//! and its small helpers of the turn, the input timer's tick among them.

use civ3_base::literals::source::float_half;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::{TimerCallback, Word};
use civ3_game::map::{Map, wrap_coord};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::{GameState, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::Animator;
use crate::city_form::CityForm;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::event_sink::{TimerAt, reset_timer, set_timer};
use crate::engine::window::message_pump::game_prepare_screens;
use crate::main_screen::{MainGui, MainScreen};
use crate::preferences_screen::AudioPreferences;
use crate::state::{InterfaceState, UiCx};

/// The zoom's tile, in pixels: 0x80 wide and 0x40 high, half as much
/// zoomed out.
fn tile_width(gs: &GameState) -> i32 {
	if gs.scenario.map.zoomed(gs) {
		0x40
	} else {
		0x80
	}
}

fn tile_height(gs: &GameState) -> i32 {
	if gs.scenario.map.zoomed(gs) {
		0x20
	} else {
		0x40
	}
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainScreen {
	cx.ui.windows.part::<MainScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(id)
}

/// The map's place on the screen (map_screen_rect, the map renderer's
/// area): left, top, right and bottom.
fn map_rect(gs: &GameState) -> (i32, i32, i32, i32) {
	let r = &gs.scenario.map.renderer;
	(r.area_left, r.area_top, r.area_right, r.area_bottom)
}

impl MainScreen {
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
	) -> u8 {
		if (x ^ y) & 1 != 0 {
			return 0;
		}
		let map = &gs.scenario.map;
		let mut left = map.wrap_x(self.screen_tile_left + margin_x);
		let right = map.wrap_x(self.screen_tile_right - margin_x);
		let mut top = map.wrap_y(self.screen_tile_top + margin_y);
		let bottom = map.wrap_y(self.screen_tile_bottom - margin_y);
		let wraps = map.wrap_flags;
		let (width, height) = (map.width, map.height);
		// Where the shown tiles run across the map's edge, a tile past it is
		// counted from the edge, as the left or top one is.
		let across = |wrap: bool, first: &mut i32, last: i32, v: i32, size: i32| {
			let start = wrap_coord(*first, size, wrap);
			if start <= last {
				return v;
			}
			let mut v = v;
			if v > start && v < size {
				v -= size;
			}
			if *first > 0 {
				*first -= size;
			}
			v
		};
		let tx = across(wraps & Map::wraps_x != 0, &mut left, right, x, width);
		let ty = across(wraps & Map::wraps_y != 0, &mut top, bottom, y, height);
		u8::from(tx > left && tx < right && ty > top && ty < bottom)
	}

	/// Whether the unit's tile is shown, `margin` tiles inside the tiles
	/// shown.
	pub fn unit_on_screen(&self, gs: &GameState, u: UnitRef, margin_x: i32, margin_y: i32) -> u8 {
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		self.tile_on_screen(gs, x, y, margin_x, margin_y)
	}

	/// The tile under the point (sx, sy) of the map into `tile_x` and
	/// `tile_y`, and 1 where it is off the map (0 on it, 0x004e3d69): floor
	/// divisions of the point's two diagonals by a cell.
	pub fn tile_from_point(
		cx: &mut UiCx<'_>,
		id: WindowId,
		sx: i32,
		sy: i32,
		tile_x: &mut i32,
		tile_y: &mut i32,
	) -> u8 {
		let hh = tile_height(cx.gs) / 2;
		let hw = tile_width(cx.gs) / 2;
		let s = screen(cx, id);
		let px = (s.scroll_x + sx) * hh;
		let py = (s.scroll_y + sy) * hw;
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
		let mut x = down + across - 1;
		if map.wrap_flags & Map::wraps_x != 0 {
			x = wrap_coord(x, map.width, true);
		}
		*tile_x = x;
		let mut y = down - across - 1;
		if map.wrap_flags & Map::wraps_y != 0 {
			y = wrap_coord(y, map.height, true);
		}
		*tile_y = y;
		let tx = *tile_x;
		u8::from(!(tx >= 0 && tx < map.width && y >= 0 && y < map.height))
	}

	/// The tile shown, the map centred on it where it was not (1 then).
	pub fn show_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u8 {
		let shown = screen(cx, id).tile_on_screen(cx.gs, x, y, 4, 6);
		if shown == 0 {
			screen_mut(cx, id).blink = 0;
			MainScreen::center_on(cx, id, x, y, 0, 0, 0);
			game_prepare_screens(cx);
		}
		u8::from(shown == 0)
	}

	/// The map centred on (x, y), but under a network game's city screen
	/// unless `always`. A tile off the diagonal grid is taken for the one
	/// beside it.
	pub fn center_on(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		unread: i32,
		force: i32,
		always: u8,
	) {
		let city_form = cx.ui.city_form.id;
		if Window::shown(cx, city_form) != 0 && is_multiplayer(cx.gs) && always == 0 {
			return;
		}
		let (mut x, y) = (x, y);
		if (x & 1) != (y & 1) {
			if x & 1 != 0 {
				x -= 1;
			}
			if y & 1 != 0 {
				x += 1;
			}
		}
		let px = (x + 1) * (tile_width(cx.gs) / 2);
		let py = (y + 1) * (tile_height(cx.gs) / 2);
		let (left, top, right, bottom) = map_rect(cx.gs);
		MainScreen::scroll_to(
			cx,
			id,
			px - (right - left) / 2,
			py - (bottom - top) / 2,
			unread,
			force as u8,
		);
	}

	/// The view's top left at the pixel (px, py) of the map, its scroll
	/// (0x004df700, which stores them at 0x004df721 and 0x004df727), kept on
	/// it but under the city screen; the tiles shown set and the map redrawn
	/// where it moved, or with `force`. Its third argument is not read.
	pub fn scroll_to(cx: &mut UiCx<'_>, id: WindowId, px: i32, py: i32, unused: i32, force: u8) {
		let tw = tile_width(cx.gs);
		let th = tile_height(cx.gs);
		let city_open = {
			let form = cx.ui.city_form.id;
			cx.ui.windows.part::<CityForm>(form).is_open != 0
		};
		let map = &cx.gs.scenario.map;
		let (left, top, right, bottom) = map_rect(cx.gs);
		let (wraps, map_w, map_h) = (map.wrap_flags, map.width, map.height);
		let s = screen_mut(cx, id);
		let (old_x, old_y) = (s.scroll_x, s.scroll_y);
		s.scroll_x = px;
		s.scroll_y = py;
		// The map's size in pixels.
		let map_width = (tw / 2) * map_w;
		let map_height = (th / 2) * map_h;
		let view_height = bottom - top;
		// Kept on the map, but under the city screen: round it where it
		// wraps, else within half a tile of its edges (or, with the flag 4
		// [guess: no poles], from 0 to its edge).
		if !city_open {
			if wraps & Map::wraps_x == 0 {
				let last = left - right + map_width;
				let edge = tw / 2;
				let x = s.scroll_x;
				s.scroll_x = if last < edge || x < edge {
					edge
				} else if x > last {
					last
				} else {
					x
				};
			} else if s.scroll_x < 0 {
				s.scroll_x += map_width;
			} else if s.scroll_x > map_width {
				s.scroll_x -= map_width;
			}
			let y = s.scroll_y;
			if wraps & Map::wraps_y != 0 {
				if y < 0 {
					s.scroll_y = y + map_height;
				} else if y > map_height {
					s.scroll_y = y - map_height;
				}
			} else if wraps & 4 != 0 {
				let last = th / 2 - view_height + map_height;
				s.scroll_y = if last < 0 || y < 0 {
					0
				} else if y > last {
					last
				} else {
					y
				};
			} else {
				let last = map_height - view_height;
				let edge = th / 2;
				s.scroll_y = if last < edge || y < edge {
					edge
				} else if y > last {
					last
				} else {
					y
				};
			}
		}
		if force == 0 && old_x == s.scroll_x && old_y == s.scroll_y {
			return;
		}
		// The tiles shown, one more around, and the map to be drawn anew.
		let (x, y) = (s.scroll_x, s.scroll_y);
		s.screen_tile_left = (left + x) / (tw / 2) - 1;
		s.screen_tile_right = (right + x) / (tw / 2) + 1;
		s.animator.map_redraw = 1;
		s.screen_tile_top = (top + y) / (th / 2) - 1;
		s.screen_tile_bottom = (bottom + y) / (th / 2) + 1;
	}

	/// A scroll's step at the scroll speed and zoom: a whole tile, half or
	/// a quarter, the speed kept from 0 to 2.
	pub fn tile_size(cx: &mut UiCx<'_>, id: WindowId, width: &mut i32, height: &mut i32) {
		let (tw, th) = (tile_width(cx.gs), tile_height(cx.gs));
		let s = screen_mut(cx, id);
		let speed = s.scroll_speed.clamp(0, 2);
		s.scroll_speed = speed;
		let shift = match speed {
			2 => 0,
			1 => 1,
			_ => 2,
		};
		*width = tw >> shift;
		*height = th >> shift;
	}

	/// The turn skipped of each of `player`'s units.
	pub fn skip_units(cx: &mut UiCx<'_>, id: WindowId, player: i32) {
		for unit_id in 0..=cx.gs.unit_list.last {
			if let Some(u) = find_unit(cx.gs, unit_id)
				&& cx.gs.units[u].owner == player
			{
				Unit::skip_turn(cx.gs, u);
			}
		}
	}

	/// Whether a person plays `player` and its scenario's leader still
	/// sits out this turn (biq::Leader::skip_first_turn).
	pub fn player_sits_out(cx: &mut UiCx<'_>, id: WindowId, player: i32) -> u8 {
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
			&cx.gs.scenario.leaders,
			if race > 0 { race - 1 } else { race },
		);
		u8::from(leader.skip_first_turn > cx.gs.game.turn)
	}

	/// The units' 0x24c and the cycle's list cleared, the list's nodes
	/// deleted by their vtables' first slot.
	pub fn reset_units(cx: &mut UiCx<'_>, id: WindowId) {
		for unit_id in 0..=cx.gs.unit_list.last {
			if let Some(u) = find_unit(cx.gs, unit_id) {
				cx.gs.units[u].unknown_24c = 0;
			}
		}
		let s = screen_mut(cx, id);
		s.cycle_cursor = None;
		let list = &mut s.selectable;
		let mut node = list.first;
		while let Some(n) = node {
			let next = list.nodes[n].next;
			civ3_game::unit_id_list::UnitIdNode::delete_with(&mut list.nodes, n, 1);
			node = next;
		}
		list.first = None;
		list.last = None;
		list.count = 0;
	}

	/// The preferences screen run (AudioPreferences::run_prefs) and the
	/// interface refreshed where it is open.
	pub fn preferences(cx: &mut UiCx<'_>, id: WindowId) {
		let prefs = cx.ui.preferences_screen.id;
		AudioPreferences::run_prefs(cx, prefs);
		let gui = screen(cx, id).main_gui.id;
		if cx.ui.windows.part::<MainGui>(gui).open != 0 {
			dispatch::refresh(cx, gui);
		}
	}

	/// The map scrolled where the pointer is within 16 pixels of the map's
	/// edge on the screen, and the game's window has the focus (the
	/// original compares the focused window's module with jgl's): each way
	/// by twice the tile's size over the distance to the edge plus one,
	/// centred anew where that moved it (0x004de430).
	pub fn edge_scroll(cx: &mut UiCx<'_>, id: WindowId) {
		if !civ3_window::has_focus() {
			return;
		}
		let (mut x, mut y) = (screen(cx, id).scroll_x, screen(cx, id).scroll_y);
		let (mut px, mut py) = (0, 0);
		Window::from_pointer(cx, id, &mut px, &mut py);
		Window::to_screen(cx, id, &mut px, &mut py);
		let (left, top, right, bottom) = map_rect(cx.gs);
		let (mx, my) = (px, py);
		if mx < 0 || mx >= right - left || my < 0 || my >= bottom - top {
			return;
		}
		let (mut width, mut height) = (0, 0);
		MainScreen::tile_size(cx, id, &mut width, &mut height);
		let (w, h) = (width, height);
		let across = right - left;
		let down = bottom - top;
		if (0..0x10).contains(&mx) {
			x += -(w / (mx + 1)) * 2;
		}
		if mx >= across - 0x10 && mx < across {
			x += w / (across - mx) * 2;
		}
		if (0..0x10).contains(&my) {
			y += -(h / (my + 1)) * 2;
		}
		if my >= down - 0x10 && my < down {
			y += h / (down - my) * 2;
		}
		let s = screen(cx, id);
		if x != s.scroll_x || y != s.scroll_y {
			MainScreen::scroll_to(cx, id, x, y, 1, 0);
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
		let s = screen(cx, id);
		if s.turn_waiting != 0 && s.current_unit_holder.current_unit.is_none() && !modal_open(cx) {
			let gui = s.main_gui.id;
			blink_tick(cx, frequency, gui);
		}
		civ3_game::audio_policy::map_music_poll(&mut cx.rules());
		Animator::run(cx);
	}

	/// The main screen left for the menu: its quit's popup, and back to the
	/// menu where the game is quitting. Returns what the original leaves:
	/// the quit's flag.
	pub fn leave(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		MainScreen::cancel(cx, id);
		let quitting = cx.gs.quit_game as u32;
		if quitting != 0 {
			cx.gs.back_to_menu = 1;
		}
		quitting
	}
}

/// Whether a modal window is open (the window system's count).
fn modal_open(cx: &UiCx<'_>) -> bool {
	cx.ui.ui_defaults.modal_count != 0
}

/// The selected unit's blink flipped and the main interface `gui`
/// refreshed where half a second of the performance counter has passed
/// since its last flip (input_tick_now, input_blink_since), the counter's
/// frequency at `frequency`.
fn blink_tick(cx: &mut UiCx<'_>, frequency: i64, gui: WindowId) {
	let since = cx.ui.input_tick_now - cx.ui.input_blink_since;
	let elapsed = since as f64 / frequency as f64;
	let half = f64::from(*float_half.get());
	// fcom sets C0 for < or unordered (NaN), so !(sw & 0x0100) is >=.
	if elapsed >= half {
		dispatch::refresh(cx, gui);
		let screen = cx.ui.main_screen.id;
		let s = screen_mut(cx, screen);
		s.blink = i32::from(s.blink == 0);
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
pub fn input_tick(cx: &mut UiCx<'_>, unused: Word) -> u32 {
	if cx.gs.no_game_running != 0 || cx.gs.quit_game != 0 {
		return 0;
	}
	if is_multiplayer(cx.gs) {
		return 0;
	}
	let frequency = civ3_core::timer::frequency();
	cx.ui.input_tick_now = civ3_core::timer::counter();
	let screen = cx.ui.main_screen.id;
	let waiting = |cx: &UiCx<'_>| {
		cx.ui.windows.part::<MainScreen>(screen).turn_waiting != 0 && !modal_open(cx)
	};
	let s = cx.ui.windows.part::<MainScreen>(screen);
	if waiting(cx) && s.current_unit_holder.current_unit.is_none() {
		let gui = s.main_gui.id;
		blink_tick(cx, frequency, gui);
	}
	civ3_game::audio_policy::map_music_poll(&mut cx.rules());
	Animator::run(cx);
	if waiting(cx) {
		MainScreen::edge_scroll(cx, screen);
	}
	0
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
		TimerCallback::input_tick,
		Word::Integer(1),
		0x42,
		0x42,
	);
}

/// The map view to be drawn anew (the main screen's map view's flags' bit
/// 0).
pub fn request_redraw(ui: &mut InterfaceState) {
	let gui = ui.windows.part::<MainScreen>(ui.main_screen.id).main_gui.id;
	ui.windows.part_mut::<MainGui>(gui).navigator.laid_out |= 1;
}

/// The main screen's exit destructor: its destructor, its storage the
/// interface's.
pub fn main_screen_destroy(cx: &mut UiCx<'_>) {
	let screen = cx.ui.main_screen.id;
	MainScreen::destruct(cx, screen);
}
