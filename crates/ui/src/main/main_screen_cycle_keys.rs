//! The keys that cycle and the like: the next (or with `back` the previous)
//! of the screen player's cities, any or (filter 1) in disorder, from the
//! one the key went to last or the nearest to the middle of the screen, the
//! map centred on it; the next of the player's units that can move, any or
//! (filter 1) of the selected one's type, selected; the group's move of a
//! unit (with Ctrl: J or X), its command's result; the quit's popup (Esc),
//! and the mobilization's (M).

use civ3_engine::audio::Sound;
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::map::map_queries::nearest_city;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::main::main_screen::frame_popup;
use crate::main_screen::Console;
use crate::popup::popup_reset::close_popups;
use crate::popup::{BasePopup, GamePopup};
use crate::state::UiCx;

mod source_literals {
	pub const STR_CHANGEMOBILIZATION: &[u8] = b"CHANGEMOBILIZATION";
	pub const STR_REALLYQUIT: &[u8] = b"REALLYQUIT";
}

const NONE: i32 = -1;

fn next_index(i: i32, last: i32, back: bool) -> i32 {
	if !back {
		return if i == last { 0 } else { i + 1 };
	}
	if i == 0 { last } else { i - 1 }
}

/// The game popup's own slot, called explicitly rather than virtually.
fn set_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], choice: i32) {
	let script = cx.ui.script_path.view().to_vec();
	GamePopup::start_popup(cx, popup, &script, key, choice, None, 0, None);
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

/// The player whose screen the main screen is.
fn screen_player(cx: &UiCx<'_>) -> i32 {
	screen(cx, cx.ui.console.id).screen_player
}

impl Console {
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
		let mut i = if let Some(city) = last_city
			&& i32::from(cx.gs.cities[city].owner) == screen_player(cx)
		{
			next_index(start, cx.gs.city_list.last, back)
		} else {
			let (x, y) = screen(cx, id).middle_tile();
			let player = screen_player(cx);
			found = nearest_city(cx.gs, x, y, player, -1, -1, -1, None);
			let Some(nearest) = found else {
				return;
			};
			start = cx.gs.cities[nearest].id;
			cx.ui.zoom_city = start;
			from_nearest = true;
			start
		};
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
				let city_data = &cx.gs.cities[city];
				if i32::from(city_data.owner) == screen_player(cx)
					&& (filter == 0 || (filter == 1 && city_data.status & 1 != 0))
				{
					let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
					Console::center_on(cx, id, x, y, 0, 0);
					cx.ui.zoom_city = i;
					cx.ui.windows.part_mut::<Console>(id).render.map_redraw = 1;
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
			if let Some(unit) = find_unit(cx.gs, i)
				&& cx.gs.units[unit].owner == screen_player(cx)
				&& Unit::can_move(cx.gs, unit)
			{
				let current = screen(cx, id)
					.current_unit_holder
					.current_unit
					.expect("the selected unit");
				if filter == 0
					|| (filter == 1 && cx.gs.units[unit].r#type == cx.gs.units[current].r#type)
				{
					Console::set_active_unit(cx, id, Some(unit), 0);
					return;
				}
			}
			i = next_index(i, cx.gs.unit_list.last, back);
		}
	}

	/// The group's move of `unit` (with Ctrl, `ctrl`: J or X), its command's
	/// result: an air unit's rebase, else its go-to.
	pub fn group_move(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef, ctrl: u8) -> u8 {
		let unit_class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		let console = cx.ui.windows.part_mut::<Console>(id);
		console.joining = 1;
		console.joining_ctrl = ctrl;
		let command = if unit_class == UnitPrototype::AIR {
			UnitPrototype::REBASE_MISSION
		} else {
			0x10
		};
		let done = Console::issue_command(cx, id, command, Some(unit));
		cx.ui.windows.part_mut::<Console>(id).joining = 0;
		done
	}

	/// The quit's popup (Esc), REALLYQUIT on the stack: where it is
	/// agreed, the popups closed, the game quitting, the turn's timer
	/// stopped and the map's music stopped.
	pub fn cancel(cx: &mut UiCx<'_>, id: WindowId) {
		frame_popup(cx, |cx, popup| {
			set_text(cx, popup, source_literals::STR_REALLYQUIT, NONE);
			if BasePopup::exec(cx, popup, 0, None) != 0 {
				close_popups(cx, false);
				cx.gs.quit_game = 1;
				cx.engine(|calls, ui| {
					let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
					ui.windows
						.part_mut::<Console>(id)
						.turn_timer
						.stop(graphics, calls);
				});
				if let Some(music) = cx.gs.build_music {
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
		let leader = &cx.gs.players[player as usize];
		if leader.government == cx.gs.scenario.transition_government || leader.mobilized == 1 {
			return;
		}
		if !Leader::has_tech_flag(cx.gs, player, 0x20) {
			return;
		}
		frame_popup(cx, |cx, popup| {
			let mobilized = cx.gs.players[player as usize].mobilized;
			set_text(
				cx,
				popup,
				source_literals::STR_CHANGEMOBILIZATION,
				mobilized,
			);
			let chosen = BasePopup::exec(cx, popup, 0, None);
			if chosen == 0 {
				return;
			}
			if is_multiplayer(cx.gs) {
				crate::net::senders::send_mobilization_level(cx, player, chosen);
			} else {
				cx.gs.players[player as usize].mobilized = chosen;
				Leader::all_city_yield(cx.gs, player);
			}
		});
	}
}
