//! The handlers of the network game's received messages of cities, of a
//! player's rates and of the diplomacy screen (`net::received`).

use civ3_engine::regions::WindowId;
use civ3_game::city::City;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, scenario};

use crate::controls::window::window_redraw;
use crate::diplomacy_form::DiplomacyWindow;
use crate::engine::form::Window;
use crate::net::messages::{
	CitizenClickMessage, DiploAdjustMoodMessage, GovernorSettingsMessage, TaxChangeMessage,
};
use crate::net::received::received::player_index;
use crate::state::UiCx;

/// (0x00477330, mp_receive_tax_change) A player's rate moved by its
/// slider: the rate moved within its government's cap, and the other of
/// luxury and science and then tax taken down to keep the ten, the
/// economy recomputed at each change; the domestic advisor's sound and
/// redraw where it shows this machine's player.
pub fn receive_tax_change(cx: &mut UiCx<'_>, message: &TaxChangeMessage) {
	let Some(p) = player_index(message.player) else {
		return;
	};
	// The rate moved and the other of luxury and science, by their index
	// from luxury_rate; tax is the third.
	let (moved, other) = if message.science != 0 { (1, 0) } else { (0, 1) };
	fn rate<'a>(cx: &'a mut UiCx<'_>, player: i32, k: u32) -> &'a mut i32 {
		let pl = &mut cx.gs.players[player as usize];
		if k != 0 {
			&mut pl.science_rate
		} else {
			&mut pl.luxury_rate
		}
	}
	let government = cx.gs.players[p as usize].government;
	let cap = scenario::government(cx.gs, government).rate_cap;
	let mut change = message.change;
	let sound = if change < 1 {
		let have = *rate(cx, p, moved);
		let mut taken = change.wrapping_neg();
		if have.wrapping_neg() != change && have <= change.wrapping_neg() {
			taken = have;
		}
		*rate(cx, p, moved) = have - taken;
		Leader::all_base_compute(cx.gs, p);
		cx.gs.players[p as usize].tax_rate += taken;
		Leader::all_base_compute(cx.gs, p);
		0x1f
	} else {
		let have = *rate(cx, p, moved);
		if cap < have + change {
			change = cap - have;
		}
		*rate(cx, p, moved) = have + change;
		Leader::all_base_compute(cx.gs, p);
		if 10 < *rate(cx, p, other) + *rate(cx, p, moved) {
			let moved_rate = *rate(cx, p, moved);
			*rate(cx, p, other) = 10 - moved_rate;
			Leader::all_base_compute(cx.gs, p);
		}
		let (other_rate, moved_rate) = (*rate(cx, p, other), *rate(cx, p, moved));
		if 10 < cx.gs.players[p as usize].tax_rate + other_rate + moved_rate {
			cx.gs.players[p as usize].tax_rate = 10 - other_rate - moved_rate;
			Leader::all_base_compute(cx.gs, p);
		}
		0x20
	};
	if p != cx.ui.screen_player() {
		return;
	}
	let advisor = cx.ui.domestic_advisor.id;
	if Window::shown(cx, advisor) == 0 {
		return;
	}
	civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), sound);
	if Window::shown(cx, advisor) != 0 {
		window_redraw(cx, advisor);
	}
}

/// (0x00479be0, mp_receive_governor_settings) The governor's settings of a city
/// that its owner still has.
pub fn receive_governor_settings(cx: &mut UiCx<'_>, message: &GovernorSettingsMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	if u32::from(cx.gs.cities[city].owner) != message.owner {
		return;
	}
	let city_data = &mut cx.gs.cities[city];
	city_data.set_governor(message.governor);
	city_data.set_build_never(message.build_never);
	city_data.set_build_often(message.build_often);
}

/// (0x00477620, mp_receive_citizen_click) A citizen of a city made of a
/// worker type, content where it is no default citizen, and the city's
/// food and yields recomputed; the City View redrawn where it shows this
/// machine's player's.
pub fn receive_citizen_click(cx: &mut UiCx<'_>, message: &CitizenClickMessage) {
	let Some(city) = find_city(cx.gs, message.city) else {
		return;
	};
	let Some(citizen) = cx.gs.cities[city].citizens.object(message.citizen) else {
		return;
	};
	let r#type = message.worker_type;
	cx.gs.citizens[citizen].worker_type = r#type;
	if r#type != cx.gs.scenario.default_citizen {
		cx.gs.citizens[citizen].mood = 4;
	}
	City::base_compute(cx.gs, city);
	let home = cx.gs.citizens[citizen].city_id;
	let Some(home) = find_city(cx.gs, home) else {
		return;
	};
	if i32::from(cx.gs.cities[home].owner) != cx.ui.screen_player() {
		return;
	}
	let form = cx.ui.city_management.id;
	if Window::shown(cx, form) != 0 {
		window_redraw(cx, form);
	}
}

/// (0x00478bd0, mp_receive_diplo_adjust_mood) The other player's expression on
/// the diplomacy screen where it is shown.
pub fn receive_diplo_adjust_mood(cx: &mut UiCx<'_>, message: &DiploAdjustMoodMessage) {
	let form = cx.ui.diplomacy_window.id;
	if Window::shown(cx, form) != 0 {
		DiplomacyWindow::set_human_head(cx, form, message.expression);
	}
}

impl DiplomacyWindow {
	/// (DiplomacyWindow::set_human_head) The leader's mood of an expression:
	/// 10 for 2, 50 for 1, else 90.
	pub fn set_human_head(cx: &mut UiCx<'_>, id: WindowId, expression: i32) {
		let mood = match expression {
			2 => 10,
			1 => 50,
			_ => 90,
		};
		cx.ui
			.windows
			.part_mut::<DiplomacyWindow>(id)
			.leader
			.set_happy_percent(mood);
	}
}
