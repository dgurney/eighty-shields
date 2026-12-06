//! The keys that cycle and the like: the next (or with `back` the previous)
//! of the screen player's cities, any or (filter 1) in disorder, from the
//! one the key went to last or the nearest to the middle of the screen, the
//! map centred on it; the next of the player's units that can move, any or
//! (filter 1) of the selected one's type, selected; the group's move of a
//! unit (with Ctrl: J or X), its command's result; the quit's popup (Esc),
//! and the mobilization's (M).

use civ3_engine::audio::Sound;
use civ3_engine::regions::WindowId;
use civ3_game::map::map_queries::nearest_city;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::main::main_screen::frame_popup;
use crate::main_screen::MainScreen;
use crate::popup::popup_reset::close_popups;
use crate::popup::{GamePopup, Popup};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_changemobilization = b"CHANGEMOBILIZATION");
	civ3_base::string!(pub str_reallyquit = b"REALLYQUIT");
}

const none: i32 = -1;

fn next_index(i: i32, last: i32, back: bool) -> i32 {
	if !back {
		return if i == last { 0 } else { i + 1 };
	}
	if i == 0 { last } else { i - 1 }
}

/// The game popup's own slot, called explicitly rather than virtually.
fn set_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], choice: i32) {
	let script = cx.ui.script_path.view().to_vec();
	GamePopup::set_script_text(cx, popup, &script, key, choice, None, 0, None);
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainScreen {
	cx.ui.windows.part::<MainScreen>(id)
}

/// The player whose screen the main screen is.
fn screen_player(cx: &UiCx<'_>) -> i32 {
	screen(cx, cx.ui.main_screen.id).screen_player
}

impl MainScreen {
	/// The next (or previous) of the screen player's cities, the map
	/// centred on it: after the last zoomed city if it is still the
	/// player's, else from the nearest city to the middle of the screen.
	/// Filter 0: any owned city; filter 1: cities in disorder.
	pub fn zoom_key(cx: &mut UiCx<'_>, id: WindowId, back: u32, filter: i32) {
		let back = back != 0;
		let mut start = cx.ui.zoom_city;
		let mut from_nearest = false;
		let mut found = None;
		let last_city = if start != -1 {
			find_city(cx.gs, start)
		} else {
			None
		};
		let mut i;
		if let Some(city) = last_city
			&& i32::from(cx.gs.cities[city].owner) == screen_player(cx)
		{
			i = next_index(start, cx.gs.city_list.last, back);
		} else {
			let s = screen(cx, id);
			let mut x = (s.screen_tile_left + s.screen_tile_right) / 2;
			let y = (s.screen_tile_top + s.screen_tile_bottom) / 2;
			if (x & 1) != (y & 1) {
				if x & 1 != 0 {
					x -= 1;
				}
				if y & 1 != 0 {
					x += 1;
				}
			}
			let player = screen_player(cx);
			found = nearest_city(cx.gs, x, y, player, -1, -1, -1, None);
			let Some(nearest) = found else {
				return;
			};
			start = cx.gs.cities[nearest].id;
			cx.ui.zoom_city = start;
			from_nearest = true;
			i = start;
		}
		if i < 0 {
			return;
		}
		loop {
			let city = if i == start {
				if !from_nearest {
					return;
				}
				from_nearest = false;
				found
			} else {
				find_city(cx.gs, i)
			};
			if let Some(city) = city {
				let c = &cx.gs.cities[city];
				if i32::from(c.owner) == screen_player(cx)
					&& (filter == 0 || (filter == 1 && c.status & 1 != 0))
				{
					let (x, y) = (i32::from(c.x), i32::from(c.y));
					MainScreen::center_on(cx, id, x, y, 0, 0, 0);
					cx.ui.zoom_city = i;
					cx.ui.windows.part_mut::<MainScreen>(id).animator.map_redraw = 1;
					return;
				}
			}
			i = next_index(i, cx.gs.city_list.last, back);
			if i < 0 {
				return;
			}
		}
	}

	/// The next (or previous) of the player's units that can move,
	/// selected. Filter 0: any movable owned unit; filter 1: of the
	/// selected one's type.
	pub fn bracket_key(cx: &mut UiCx<'_>, id: WindowId, back: u32, filter: i32) {
		let back = back != 0;
		let Some(current) = screen(cx, id).current_unit_holder.current_unit else {
			return;
		};
		let start = cx.gs.units[current].id;
		let mut i = next_index(start, cx.gs.unit_list.last, back);
		while i != start {
			if let Some(u) = find_unit(cx.gs, i)
				&& cx.gs.units[u].owner == screen_player(cx)
				&& Unit::can_move(cx.gs, u)
			{
				let current = screen(cx, id)
					.current_unit_holder
					.current_unit
					.expect("the selected unit");
				if filter == 0
					|| (filter == 1 && cx.gs.units[u].r#type == cx.gs.units[current].r#type)
				{
					MainScreen::select_unit(cx, id, Some(u), 0);
					return;
				}
			}
			i = next_index(i, cx.gs.unit_list.last, back);
		}
	}

	/// The group's move of `u` (with Ctrl, `ctrl`: J or X), its command's
	/// result: an air unit's rebase, else its go-to.
	pub fn group_move(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef, ctrl: u8) -> u8 {
		let unit_class = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class;
		let s = cx.ui.windows.part_mut::<MainScreen>(id);
		s.joining = 1;
		s.joining_ctrl = ctrl;
		let command = if unit_class == 2 { 0x3000_0008 } else { 0x10 };
		let done = MainScreen::issue_command(cx, id, command, Some(u));
		cx.ui.windows.part_mut::<MainScreen>(id).joining = 0;
		done
	}

	/// The quit's popup (Esc), REALLYQUIT on the stack: where it is
	/// agreed, the popups closed, the game quitting, the turn's timer
	/// stopped and the map's music stopped.
	pub fn cancel(cx: &mut UiCx<'_>, id: WindowId) {
		frame_popup(cx, |cx, popup| {
			set_text(cx, popup, source_literals::str_reallyquit.get(), none);
			if Popup::show(cx, popup, 0, None) as u32 != 0 {
				close_popups(cx, false);
				cx.gs.quit_game = 1;
				cx.engine(|calls, ui| {
					let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
					ui.windows
						.part_mut::<MainScreen>(id)
						.turn_timer
						.stop(graphics, calls);
				});
				if let Some(music) = cx.gs.map_music {
					Sound::stop(cx.es, music);
				}
			}
		});
	}

	/// The mobilization's popup (M), its choice the player's mobilization
	/// (sent in a network game). Mobilization requires a tech with flag
	/// 0x20 and is disallowed in anarchy or when already mobilized.
	pub fn m_key(cx: &mut UiCx<'_>, id: WindowId) {
		let player = screen(cx, id).screen_player;
		let p = &cx.gs.players[player as usize];
		if p.government == cx.gs.scenario.transition_government || p.mobilized == 1 {
			return;
		}
		if !Player::knows_tech_with_flags(cx.gs, player, 0x20) {
			return;
		}
		frame_popup(cx, |cx, popup| {
			let mobilized = cx.gs.players[player as usize].mobilized;
			set_text(
				cx,
				popup,
				source_literals::str_changemobilization.get(),
				mobilized,
			);
			let chosen = Popup::show(cx, popup, 0, None);
			if is_multiplayer(cx.gs) {
				if chosen != 0 {
					crate::net::senders::send_mobilization(cx, player, chosen);
				}
			} else if chosen != 0 {
				cx.gs.players[player as usize].mobilized = chosen;
				Player::recompute_gains(cx.gs, player);
			}
		});
	}
}
