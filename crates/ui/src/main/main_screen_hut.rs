//! The main screen's message of what a goody hut gave.

use civ3_engine::graphics::snippets::{text_param_int, text_param_link, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::interface::HutValue;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::scenario;

use crate::civilopedia::Civilopedia;
use crate::dispatch;
use crate::main::main_screen_revolution::{show_picture, tech_icon};
use crate::main_screen::MainScreen;
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_goody_barbarians = b"GOODY_BARBARIANS");
	civ3_base::string!(pub str_goody_city = b"GOODY_CITY");
	civ3_base::string!(pub str_goody_maps = b"GOODY_MAPS");
	civ3_base::string!(pub str_goody_mercenaries = b"GOODY_MERCENARIES");
	civ3_base::string!(pub str_goody_money = b"GOODY_MONEY");
	civ3_base::string!(pub str_goody_nothing = b"GOODY_NOTHING");
	civ3_base::string!(pub str_goody_settlers = b"GOODY_SETTLERS");
	civ3_base::string!(pub str_goody_tech = b"GOODY_TECH");
}

const none: i32 = -1;
/// The popup text's flag of a network game [guess: not modal].
const network_text: u32 = 0x4000;
/// The kinds of hut_outcome's messages.
const gold: i32 = 0;
const maps: i32 = 1;
const city: i32 = 2;
const nothing: i32 = 3;
const settlers: i32 = 4;
const mercenaries: i32 = 5;
const tech: i32 = 6;
const barbarians: i32 = 7;
/// The Civilopedia's kind of a tech.
const pedia_tech: i32 = 6;

impl MainScreen {
	/// A goody hut's outcome told to the screen's player (0x004dcaf0, cdecl
	/// with the screen first): for the screen's player alone (asked again
	/// before it is shown), the message of a hut's outcome at (x, y): its
	/// barbarian tribe's name (the barbarians' city names, by `tribe`)
	/// first, then by `kind` the gold (`value`), a mercenary's or
	/// barbarians' unit type name (`value`), the settlers with the
	/// player's government, or the tech (`value` its name, `extra` its
	/// index) with its Civilopedia link and icon on the game's popup form.
	#[allow(clippy::too_many_arguments)]
	pub fn hut_message(
		cx: &mut UiCx<'_>,
		id: WindowId,
		player: i32,
		x: i32,
		y: i32,
		tribe: i32,
		kind: i32,
		value: HutValue<'_>,
		extra: i32,
	) {
		let mine = |cx: &UiCx<'_>| player == cx.ui.windows.part::<MainScreen>(id).screen_player;
		if !mine(cx) || kind as u32 > barbarians as u32 {
			return;
		}
		let count = match value {
			HutValue::count(count) => count,
			HutValue::text(_) => 0,
		};
		let text: &[u8] = match value {
			HutValue::text(text) => text,
			HutValue::count(_) => b"",
		};
		let param = |cx: &mut UiCx<'_>, index: u32, text: &[u8]| {
			text_param_string(cx.es, index, text, none, none);
		};
		// A tribe past the barbarians' city names (of an edited scenario)
		// has no name, where the original reads on past them.
		let tribe_name = |cx: &mut UiCx<'_>| {
			let name = scenario::civilization(cx.gs, 0)
				.city_names
				.as_ref()
				.and_then(|names| names.get(tribe as u32 as usize))
				.map(|name| name.text.view().to_vec())
				.unwrap_or_default();
			param(cx, 0, &name);
		};
		let tell = |cx: &mut UiCx<'_>, key: &[u8]| {
			if mine(cx) {
				MainScreen::map_message(cx, id, x, y, key, 1);
			}
		};
		match kind {
			gold => {
				text_param_int(cx.es, 0, count as i32);
				tribe_name(cx);
				tell(cx, source_literals::str_goody_money.get());
			}
			maps => {
				tribe_name(cx);
				tell(cx, source_literals::str_goody_maps.get());
			}
			city => {
				tribe_name(cx);
				tell(cx, source_literals::str_goody_city.get());
			}
			nothing => {
				tribe_name(cx);
				tell(cx, source_literals::str_goody_nothing.get());
			}
			settlers => {
				tribe_name(cx);
				param(cx, 1, text);
				let government = cx.gs.players[player as usize].government;
				let name = scenario::government(cx.gs, government).name.view().to_vec();
				param(cx, 2, &name);
				tell(cx, source_literals::str_goody_settlers.get());
			}
			mercenaries => {
				tribe_name(cx);
				param(cx, 1, text);
				tell(cx, source_literals::str_goody_mercenaries.get());
			}
			tech => {
				tribe_name(cx);
				let pedia = cx.ui.civilopedia.id;
				let link = Civilopedia::find(cx, pedia, text, pedia_tech);
				text_param_link(cx.es, 0, text, link);
				let form = get_popup_form(cx);
				let flags = if is_multiplayer(cx.gs) {
					network_text
				} else {
					0
				};
				let script = cx.ui.script_path.view().to_vec();
				dispatch::set_script_text(
					cx,
					form,
					&script,
					source_literals::str_goody_tech.get(),
					none,
					None,
					flags,
					None,
				);
				let icon = tech_icon(cx, extra);
				show_picture(cx, form, icon, extra);
				if mine(cx) {
					Popup::show(cx, form, 0, None);
				}
			}
			_ => {
				tribe_name(cx);
				param(cx, 1, text);
				tell(cx, source_literals::str_goody_barbarians.get());
			}
		}
	}
}
