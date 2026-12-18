//! The popup that a network game shows once the screens are free
//! (`Civ3Peer::check_for_ai_popups`).
//!
//! The original makes its game popup at 0x26c0 below its entry esp and its
//! messages at 0x2700, with its calls below 0x272c; here the popup is a
//! frame popup (`main::main_screen::frame_popup`) and the messages are
//! made and sent as their heads and bodies.

use civ3_base::Fields;
use civ3_base::literals::source as literals;
use civ3_engine::graphics::snippets::{text_param_int, text_param_link, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::city::{Citizen, City, CityRef};
use civ3_game::game::Game;
use civ3_game::net::civ3_peer::Civ3Peer;
use civ3_game::net::message::{MessageHead, MessageKind};
use civ3_game::player::Leader;
use civ3_game::state::{find_city, scenario};

use crate::advisor_espionage::EspionageWindow;
use crate::civilopedia::Civilopedia;
use crate::net::messages::messages;
use crate::net::poll::{made, send_message_to_all};
use crate::popup::{BasePopup, Dialogs};
use crate::state::UiCx;

const NONE: i32 = -1;

// The deferred popup's kinds (`Civ3Peer::deferred_popup`), by bit, as
// their requesters set them, in the order the original tests them.
/// Offer to open the espionage screen after learning Writing.
const ESPIONAGE: u32 = 0x1;
/// the revolution's choice of government
const CHANGE_GOVERNMENT: u32 = 0x2;
/// the screen player's flag 0x10, for a city of the list [what]
const CITY_FLAG: u32 = 0x4;
/// a city's meltdown (city_disasters)
const MELTDOWN: u32 = 0x8;
/// a city's wonder built elsewhere
const WONDER_CHANGE: u32 = 0x10;
/// a building sold for want of gold (city_raze)
const MAINTENANCE_SHORT: u32 = 0x20;
/// a government that a tech makes available
const NEW_GOVERNMENT: u32 = 0x40;
/// a city's disorder (Console::disorder_report)
const DISORDER: u32 = 0x80;
/// a city's growth that needs a building (Console::warn_population_limit)
const POPULATION_LIMIT: u32 = 0x100;
/// the United Nations' vote
const UN_VOTE: u32 = 0x200;
/// a city that converts to the screen player
const CONVERT_CITY: u32 = 0x800;
const CONVERT_CITY_WONDER: u32 = 0x1000;

/// The production order's kinds (City::OrderType): an improvement's and a
/// unit's.
const ORDER_BUILDING: i32 = 1;
const ORDER_UNIT: i32 = 2;
/// The civilopedia's kinds of a government and a unit type.
const LINK_GOVERNMENT: i32 = 4;
const LINK_UNIT_TYPE: i32 = 9;

/// A message of a player's dword (kinds 0x2a, 0x2b, 0x2c): the layout that
/// its handler reads.
#[derive(Clone, Debug, Default, Fields)]
pub struct OneMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub value: i32,
}

/// A message of two dwords (kinds 0x2b, 0x6c).
#[derive(Clone, Debug, Default, Fields)]
pub struct TwoMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub first: i32,
	/// 0x34
	pub second: i32,
}

/// A message of four dwords (kinds 0x0f, 0x36, 0x4e).
#[derive(Clone, Debug, Default, Fields)]
pub struct FourMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub values: [i32; 4],
}

// Their kinds are given as they are made; the trait's is the first maker's.
messages! {
	OneMessage => Revolution,
	TwoMessage => NewGovernment,
	FourMessage => CityProduction,
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

fn city(cx: &UiCx<'_>, id: i32) -> Option<CityRef> {
	find_city(cx.gs, id)
}

fn args(cx: &UiCx<'_>) -> [i32; 4] {
	cx.gs.mp_peer.deferred_args
}

/// What the shows share: the frame's popup.
struct Shower {
	popup: WindowId,
}

impl Shower {
	fn param(cx: &mut UiCx<'_>, i: u32, text: &[u8]) {
		text_param_string(cx.es, i, text, NONE, NONE);
	}

	fn link(cx: &mut UiCx<'_>, i: u32, text: &[u8], link: i32) {
		text_param_link(cx.es, i, text, link);
	}

	/// The text of the script's key, through the popup's vtable's slot.
	fn text(&self, cx: &mut UiCx<'_>, key: &[u8], flags: u32) {
		let script = cx.ui.script_path.view().to_vec();
		crate::dispatch::start_popup(cx, self.popup, &script, key, NONE, None, flags, None);
	}

	/// The text of the script's key, as the popup form's own.
	fn form_text(&self, cx: &mut UiCx<'_>, key: &[u8], flags: u32) {
		let script = cx.ui.script_path.view().to_vec();
		BasePopup::form_set_text(cx, self.popup, &script, key, -1, None, flags, None);
	}

	fn show(&self, cx: &mut UiCx<'_>) -> i32 {
		BasePopup::exec(cx, self.popup, 0, None)
	}

	/// The leader's title of a player's government.
	fn title(cx: &mut UiCx<'_>, i: u32, player_index: i32) {
		let government = cx.gs.players[player_index as u32 as usize].government;
		let gender = Leader::leader_gender(cx.gs, player_index);
		let title =
			civ3_game::player::player_names::leader_title(&mut cx.rules(), government, gender)
				.to_vec();
		Shower::param(cx, i, &title);
	}

	fn building_name(cx: &UiCx<'_>, building_id: i32) -> Vec<u8> {
		scenario::building(cx.gs, building_id).name.view().to_vec()
	}

	fn unit_type_name(cx: &UiCx<'_>, unit_type: i32) -> Vec<u8> {
		scenario::unit_type(cx.gs, unit_type).name.view().to_vec()
	}

	fn building_link(cx: &mut UiCx<'_>, building_id: i32) -> i32 {
		let kind = civ3_game::biq::building::civilopedia_kind(cx.gs, building_id as u32) as i32;
		let pedia = cx.ui.civilopedia.id;
		Civilopedia::entry_index(cx.ui, pedia, building_id, kind)
	}

	fn show_espionage(&self, cx: &mut UiCx<'_>) {
		self.form_text(cx, literals::STR_WRITING, 0);
		if self.show(cx) == 0 {
			let screen = cx.ui.espionage_window.id;
			EspionageWindow::open_on(cx, screen, -1);
		}
	}

	fn show_change_government(&self, cx: &mut UiCx<'_>) {
		self.form_text(cx, literals::STR_CHANGE_GOVERNMENT, 0x40);
		let mut offered = 0;
		for g in 0..cx.gs.scenario.government_count {
			if g == cx.gs.scenario.transition_government {
				continue;
			}
			let required = scenario::government(cx.gs, g).required_tech;
			if !Leader::has_tech(cx.gs, screen_player(cx), required) {
				continue;
			}
			let name = scenario::government(cx.gs, g).name.view().to_vec();
			let choices = BasePopup::choices(cx, self.popup);
			Dialogs::add_choice(cx, choices, Some(&name), g);
			offered += 1;
		}
		if offered == 0 {
			return;
		}
		let chosen = self.show(cx);
		if chosen < 0 {
			return;
		}
		let mut message = made::<TwoMessage>(cx, MessageKind::NewGovernment);
		message.first = screen_player(cx);
		message.second = chosen;
		send_message_to_all(cx, &mut message);
	}

	fn show_meltdown(&self, cx: &mut UiCx<'_>, city: CityRef) {
		let name = cx.gs.cities[city].name.view().to_vec();
		Shower::param(cx, 0, &name);
		self.text(cx, literals::STR_MELTDOWN, 0);
		if self.show(cx) == 1 {
			City::zoom_to(&mut cx.rules(), city, 0);
		}
	}

	fn show_wonder_change(&self, cx: &mut UiCx<'_>) {
		let [was, kind, wonder, at] = args(cx);
		let Some(city) = city(cx, at) else {
			return;
		};
		let name = cx.gs.cities[city].name.view().to_vec();
		Shower::param(cx, 0, &name);
		let wonder_name = Shower::building_name(cx, wonder);
		let link = Shower::building_link(cx, wonder);
		Shower::link(cx, 0, &wonder_name, link);
		if kind == ORDER_BUILDING {
			let was_name = Shower::building_name(cx, was);
			let link = Shower::building_link(cx, was);
			Shower::link(cx, 1, &was_name, link);
		} else if kind == ORDER_UNIT {
			let was_name = Shower::unit_type_name(cx, was);
			let pedia = cx.ui.civilopedia.id;
			let link = Civilopedia::entry_index(cx.ui, pedia, was, LINK_UNIT_TYPE);
			Shower::link(cx, 1, &was_name, link);
		}
		self.text(cx, literals::STR_WONDERCHANGE, 0);
		if self.show(cx) == 0 {
			City::zoom_to(&mut cx.rules(), city, 0);
		}
	}

	fn show_maintenance_short(&self, cx: &mut UiCx<'_>) {
		let [building, at, ..] = args(cx);
		let Some(city) = city(cx, at) else {
			return;
		};
		let building_name = Shower::building_name(cx, building);
		Shower::param(cx, 0, &building_name);
		let name = cx.gs.cities[city].name.view().to_vec();
		Shower::param(cx, 1, &name);
		self.text(cx, literals::STR_MAINTSHORT, 0);
		if self.show(cx) == 1 {
			let pedia = cx.ui.civilopedia.id;
			Civilopedia::view_entry_by_key(cx, pedia, literals::STR_GCON_TREASURY, true);
		}
	}

	/// Each government that the tech makes available, a popup of its own.
	fn show_new_governments(&self, cx: &mut UiCx<'_>) {
		let tech = args(cx)[0];
		for g in 0..cx.gs.scenario.government_count {
			if scenario::government(cx.gs, g).required_tech != tech {
				continue;
			}
			let me = screen_player(cx);
			Shower::title(cx, 0, me);
			let current = cx.gs.players[screen_player(cx) as usize].government;
			let current_name = scenario::government(cx.gs, current).name.view().to_vec();
			Shower::param(cx, 2, &current_name);
			let name = scenario::government(cx.gs, g).name.view().to_vec();
			let pedia = cx.ui.civilopedia.id;
			let link = Civilopedia::entry_index(cx.ui, pedia, g, LINK_GOVERNMENT);
			Shower::link(cx, 0, &name, link);
			self.text(cx, literals::STR_NEW_GOVERNMENT_AVAILABLE, 0);
			// The popup's picture: the tech's icon, kept unless it has one
			// of its own.
			let icon = crate::main::main_screen_revolution::tech_icon(cx, tech);
			crate::main::main_screen_revolution::show_picture(cx, self.popup, icon, tech);
			let answer = self.show(cx);
			if answer == 0 {
				let entry = scenario::government(cx.gs, g).civilopedia.view().to_vec();
				Civilopedia::view_entry_by_key(cx, pedia, &entry, true);
			} else if answer == 1 {
				let screen = screen_player(cx);
				let mut message = made::<OneMessage>(cx, MessageKind::Revolution);
				message.value = screen;
				send_message_to_all(cx, &mut message);
			}
		}
	}

	fn show_disorder(&self, cx: &mut UiCx<'_>) {
		let Some(city) = city(cx, args(cx)[1]) else {
			return;
		};
		let me = screen_player(cx);
		Shower::title(cx, 0, me);
		let name = cx.gs.cities[city].name.view().to_vec();
		Shower::param(cx, 1, &name);
		let entertainers = City::can_make_specialists(cx.gs, city, false);
		// The script's key of a disorder's report, as
		// Console::disorder_report builds it in temp_str.
		let temp = &mut cx.es.temp_str;
		temp.data_mut()[0] = 0;
		temp.append(if entertainers {
			b"DISORDER_REPORT_ENTERTAINERS".as_slice()
		} else {
			b"DISORDER_REPORT".as_slice()
		});
		let unhappiness = &cx.gs.cities[city].unhappiness;
		let war = i32::from(unhappiness[City::UNHAPPY_AGGRESSION as usize])
			+ i32::from(unhappiness[City::UNHAPPY_WAR_WEARINESS as usize]);
		if war > 0 && war >= City::citizens_in_mood(cx.gs, city, Citizen::UNHAPPY) / 2 {
			cx.es.temp_str.append(b"_WAR");
		}
		let key = cx.es.temp_str.view().to_vec();
		self.text(cx, &key, 0);
		match self.show(cx) {
			1 => {
				let id = cx.gs.cities[city].id;
				let mut message = made::<OneMessage>(cx, MessageKind::FixDisorder);
				message.value = id;
				send_message_to_all(cx, &mut message);
			}
			2 => City::zoom_to(&mut cx.rules(), city, 0),
			_ => {}
		}
	}

	fn show_population_limit(&self, cx: &mut UiCx<'_>) {
		let [building, at, ..] = args(cx);
		let Some(city) = city(cx, at) else {
			return;
		};
		if !City::can_build_improvement(cx.gs, city, building, true) {
			return;
		}
		let order = cx.gs.cities[city].order;
		let (order_id, kind) = (order.id, order.r#type);
		if cx.gs.cities[city].queue_has(ORDER_BUILDING, building) {
			return;
		}
		if kind == ORDER_BUILDING && order_id == building {
			return;
		}
		let me = screen_player(cx);
		Shower::title(cx, 0, me);
		let name = cx.gs.cities[city].name.view().to_vec();
		Shower::param(cx, 1, &name);
		let building_name = Shower::building_name(cx, building);
		Shower::param(cx, 2, &building_name);
		if kind == ORDER_BUILDING {
			let order_name = Shower::building_name(cx, order_id);
			Shower::param(cx, 3, &order_name);
		} else if kind == ORDER_UNIT {
			let order_name = Shower::unit_type_name(cx, order_id);
			Shower::param(cx, 3, &order_name);
		}
		self.text(cx, literals::STR_POPULATION_LIMIT, 0);
		match self.show(cx) {
			0 => {
				if City::confirm_production_switch(&mut cx.rules(), city, ORDER_BUILDING, building)
				{
					let (owner, id) = (cx.gs.cities[city].owner, cx.gs.cities[city].id);
					let mut message = made::<FourMessage>(cx, MessageKind::CityProduction);
					message.values[0] = i32::from(owner);
					message.values[3] = 1;
					message.values[1] = building;
					message.values[2] = id;
					send_message_to_all(cx, &mut message);
				}
			}
			1 => {
				let id = cx.gs.cities[city].id;
				let mut message = made::<FourMessage>(cx, MessageKind::AppendQueue);
				message.values[0] = id;
				message.values[3] = 1;
				message.values[2] = building;
				message.values[1] = 0;
				send_message_to_all(cx, &mut message);
			}
			3 => {
				cx.gs.game.preferences |= Game::DISABLE_POPULATION_LIMIT_WARNINGS;
				civ3_game::prefs::write_setup(&mut cx.rules());
			}
			_ => {}
		}
	}

	fn show_un_vote(&self, cx: &mut UiCx<'_>) {
		// The popup vtable's slot, called directly.
		crate::net::popup_text::set_base_script_text(
			cx,
			self.popup,
			literals::STR_DIPLO_VICTORY_VOTE_OPTION,
			0,
		);
		if self.show(cx) == 0 {
			crate::net::senders::send_call_diplo_vote(cx);
		}
		cx.gs.mp_peer.un_vote_prompt_pending = 0;
	}

	fn show_diplomacy(&self, cx: &mut UiCx<'_>) {
		let other = args(cx)[2];
		let noun = Leader::civ_noun(&mut cx.rules(), other);
		Shower::param(cx, 0, &noun);
		let me = screen_player(cx);
		let formal = Leader::civ_formal_name(&mut cx.rules(), me);
		Shower::param(cx, 1, &formal);
		text_param_int(cx.es, 0, me);
		self.text(cx, literals::STR_CONFIRM_DIPLOMACY, 0);
		if self.show(cx) == 0 {
			crate::net::poll::do_ai_diplomacy(cx);
		}
	}

	/// A city that converts to the screen player, with a wonder or not: its
	/// relation raised, or the city captured.
	fn show_convert_city(&self, cx: &mut UiCx<'_>, wonder: bool, city: CityRef) {
		let [_, from, to, _] = args(cx);
		Shower::title(cx, 0, from);
		let name = cx.gs.cities[city].name.view().to_vec();
		Shower::param(cx, 1, &name);
		self.text(
			cx,
			if wonder {
				literals::STR_WE_CONVERT_CITY_WITH_WONDER
			} else {
				literals::STR_WE_CONVERT_CITY
			},
			0,
		);
		if self.show(cx) == 1 {
			let relation = cx.gs.players[to as u32 as usize].relations[from as u32 as usize]
				[Leader::CITY_CONVERSIONS_REFUSED as usize];
			let mut message = made::<FourMessage>(cx, MessageKind::SetMemory);
			message.values[0] = to;
			message.values[1] = from;
			message.values[2] = Leader::CITY_CONVERSIONS_REFUSED as i32;
			message.values[3] = (relation as u32).wrapping_add(1) as i32;
			send_message_to_all(cx, &mut message);
		} else {
			let (id, screen) = (cx.gs.cities[city].id, screen_player(cx));
			let mut message = made::<TwoMessage>(cx, MessageKind::AcquireCity);
			message.first = screen;
			message.second = id;
			send_message_to_all(cx, &mut message);
		}
	}
}

/// (0x0046cf40, mp_check_for_ai_popups) Once a poll, where the screens are
/// free, the deferred popup of the first of its kinds shown on a popup of
/// the frame, and the kinds cleared.
pub fn check_for_ai_popups(cx: &mut UiCx<'_>) {
	if cx.gs.mp_peer.deferred_popup_checked != 0 {
		return;
	}
	if !crate::net::mp_screens::screens_free(cx, true, true) {
		return;
	}
	cx.gs.mp_peer.deferred_popup_checked = 1;
	if cx.gs.mp_peer.deferred_popup == 0 {
		cx.gs.mp_peer.deferred_popup = 0;
		return;
	}
	// The popup, made in the frame where the original has it, ends before
	// the deferred kinds are cleared; the kinds whose city is gone return
	// with it ended, as the original's early returns do. Whether one did.
	let returned = crate::main::main_screen::frame_popup(cx, |cx, popup| {
		let shower = Shower { popup };
		let kinds = cx.gs.mp_peer.deferred_popup;
		let deferred_city = |cx: &UiCx<'_>| city(cx, args(cx)[0]);
		if kinds & ESPIONAGE != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_espionage(cx);
		} else if kinds & CHANGE_GOVERNMENT != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_change_government(cx);
		} else if kinds & CITY_FLAG != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			if deferred_city(cx).is_none() {
				return true;
			}
			let me = screen_player(cx) as u32 as usize;
			cx.gs.players[me].flags |= 0x10;
		} else if kinds & MELTDOWN != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			let Some(city) = deferred_city(cx) else {
				return true;
			};
			shower.show_meltdown(cx, city);
		} else if kinds & WONDER_CHANGE != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_wonder_change(cx);
		} else if kinds & MAINTENANCE_SHORT != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_maintenance_short(cx);
		} else if kinds & NEW_GOVERNMENT != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_new_governments(cx);
		} else if kinds & DISORDER != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_disorder(cx);
		} else if kinds & POPULATION_LIMIT != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_population_limit(cx);
		} else if kinds & UN_VOTE != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_un_vote(cx);
		} else if kinds & Civ3Peer::DEFERRED_DIPLOMACY != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			shower.show_diplomacy(cx);
		} else if kinds & CONVERT_CITY_WONDER != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			if let Some(city) = deferred_city(cx) {
				shower.show_convert_city(cx, true, city);
			}
		} else if kinds & CONVERT_CITY != 0 {
			cx.gs.mp_peer.deferred_popup = 0;
			if let Some(city) = deferred_city(cx) {
				shower.show_convert_city(cx, false, city);
			}
		}
		false
	});
	if !returned {
		cx.gs.mp_peer.deferred_popup = 0;
	}
}
