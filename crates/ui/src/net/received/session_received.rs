//! The handlers of the session's messages that the game poll acts on at
//! once (`net::poll`): an audience asked for and its reply, a pause, and a
//! player's upgrade of all its units of a type.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::STR_SPACE;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::net::message::{GUARANTEED, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::player::player_names::leader_title;
use civ3_game::state::labels;
use civ3_game::unit::Unit;

use crate::diplomacy_form::DiplomacyWindow;
use crate::main_screen::Console;
use crate::main_screen::GameInterface;
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::messages::Message;
use crate::net::received::player_at;
use crate::net::session_messages::{
	AudienceAnswer, ContactCivMessage, DiploExitMessage, DiplomacyResponseMessage, PauseMessage,
};
use crate::popup::BasePopup;
use crate::state::UiCx;

const STR_MP_DIPLO_BUSY: &[u8] = b"MP_DIPLO_BUSY";
const STR_MP_DIPLOCONTACT: &[u8] = b"MP_DIPLOCONTACT";
const STR_MP_DIPLOREJECT_BUSY: &[u8] = b"MP_DIPLOREJECT_BUSY";
const STR_MP_DIPLOREJECT_TWENTY_TURNS: &[u8] = b"MP_DIPLOREJECT_TWENTY_TURNS";

const NONE: i32 = -1;

/// Whether the diplomacy screen is open (the global diplomacy_form_is_open).
pub(crate) fn diplomacy_open(cx: &UiCx<'_>) -> bool {
	cx.ui
		.windows
		.part::<DiplomacyWindow>(cx.ui.diplomacy_window.id)
		.is_open
		!= 0
}

/// The text's parameters of an audience's popups: the screen player's
/// leader's title, and the other's civilization's formal name.
pub(crate) fn audience_params(cx: &mut UiCx<'_>, other: i32) {
	let screen = cx.ui.screen_player();
	let government = cx.gs.players[screen as usize].government;
	let gender = Leader::leader_gender(cx.gs, screen);
	let title = leader_title(&mut cx.rules(), government, gender).to_vec();
	text_param_string(cx.es, 0, &title, NONE, NONE);
	let name = Leader::civ_formal_name(&mut cx.rules(), other);
	text_param_string(cx.es, 1, &name, NONE, NONE);
}

/// The diplomacy screen opened with `civ` for an audience.
fn open_audience(cx: &mut UiCx<'_>, civ: i32) {
	cx.gs.mp_peer.in_audience = 1;
	let form = cx.ui.diplomacy_window.id;
	DiplomacyWindow::start_diplomacy(cx, form, -1, 0, civ, 0, 0, 0, None, None);
}

/// The pause's labels: the pause of a resynchronisation, a player's resume,
/// the pauses left and a player's pause.
const LABEL_RESYNCH_PAUSE: u32 = 0x60;
const LABEL_RESUMED: u32 = 0x74;
const LABEL_PAUSES_REMAIN: u32 = 0x78;
const LABEL_PAUSED: u32 = 0x7c;

/// A label's text, empty where the labels have none.
fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// The text of a script's key in a popup (its slot 0x170).
fn set_script_text(
	cx: &mut UiCx<'_>,
	popup: civ3_engine::regions::WindowId,
	key: &[u8],
	flags: u32,
) {
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::start_popup(cx, popup, &script, key, NONE, None, flags, None);
}

/// (0x00477740, mp_audience_received) An audience asked of this machine's
/// person: refused at once where the diplomacy screen is open, the screens
/// are busy or the asker must wait; else asked of the person, whose third
/// choice also makes the asker wait twenty turns. The answer goes to the
/// asker's machine, and a met audience opens the diplomacy screen. A player
/// past the 32 (another machine's message) asks nothing.
pub fn contact_civ_received(cx: &mut UiCx<'_>, message: &ContactCivMessage) {
	// The reply sits 0x26fc below the entry esp and the popup 0x26c0 below
	// it (0x00477753's frame), the calls under both.
	let (Some(asker), Some(asked)) = (player_at(message.asker), player_at(message.asked)) else {
		return;
	};
	if cx.gs.players[asker].id == 0 || cx.gs.players[asked].id == 0 {
		return;
	}
	let unavailable = |cx: &mut UiCx<'_>| {
		if diplomacy_open(cx) {
			return AudienceAnswer::InDiplomacy as i32;
		}
		if !crate::net::mp_screens::screens_free(cx, true, true) {
			return AudienceAnswer::Busy as i32;
		}
		AudienceAnswer::Met as i32
	};
	let mut answer = unavailable(cx);
	if answer == AudienceAnswer::Met as i32 {
		if cx.gs.mp_peer.audience_wait[asker] != 0 {
			answer = AudienceAnswer::Refused as i32;
		} else {
			// The question's popup, made in the frame, ends before the
			// answer is checked again.
			answer = crate::main::main_screen::frame_popup(cx, |cx, popup| {
				audience_params(cx, message.asker);
				set_script_text(cx, popup, STR_MP_DIPLOCONTACT, 0);
				let mut chosen = BasePopup::exec(cx, popup, 0, None);
				if chosen < 0 {
					chosen = AudienceAnswer::Refused as i32;
				} else if chosen == AudienceAnswer::TwentyTurns as i32 {
					cx.gs.mp_peer.audience_wait[asker] = 0x14;
				}
				chosen
			});
			if answer == AudienceAnswer::Met as i32 {
				answer = unavailable(cx);
			}
		}
	}
	let record = cx.ui.net.machine_of(message.asker);
	let mut reply = DiplomacyResponseMessage::default();
	make(
		cx,
		&mut reply.head,
		DiplomacyResponseMessage::KIND,
		DiplomacyResponseMessage::size(),
		0,
		TO_ALL,
	);
	reply.asker = message.asker;
	reply.asked = message.asked;
	reply.answer = answer;
	let body = reply.body();
	message_send(cx, record, &mut reply.head, &body, GUARANTEED);
	if answer != AudienceAnswer::Met as i32 {
		return;
	}
	let id = cx.gs.players[asker].id;
	if cx.gs.game.active_players & bit(id) == 0 || id == 0 {
		return;
	}
	open_audience(cx, message.asker);
}

/// (0x00477a30, mp_audience_reply_received) The answer to this machine's
/// audience: a met audience opens the diplomacy screen where the screens
/// are free, else ends it on the asked player's machine; a refusal's text
/// shown. A player past the 32 (another machine's message) answers nothing.
pub fn diplomacy_response_received(cx: &mut UiCx<'_>, message: &DiplomacyResponseMessage) {
	// The audience's end sits 0x34 below the entry esp (0x00477a30's frame).
	let (Some(asker), Some(asked)) = (player_at(message.asker), player_at(message.asked)) else {
		return;
	};
	if cx.gs.players[asked].id == 0 || cx.gs.players[asker].id == 0 {
		return;
	}
	if message.answer == AudienceAnswer::Met as i32 {
		if !diplomacy_open(cx) && crate::net::mp_screens::screens_free(cx, true, false) {
			open_audience(cx, message.asked);
			return;
		}
		if !crate::net::mp_screens::screens_free(cx, true, false) {
			cx.gs.mp_peer.in_audience = 0;
		}
		// The record whose slot is the asked player (0x00477aef), or 9 past
		// them.
		let mut record = 1;
		while record <= civ3_game::net::mp_player::MACHINES as i32 {
			if cx.ui.net.slot_of(record) == message.asked && cx.ui.net.id_of(record) != 0 {
				break;
			}
			record += 1;
		}
		let mut end = DiploExitMessage::default();
		make(
			cx,
			&mut end.head,
			DiploExitMessage::KIND,
			DiploExitMessage::size(),
			0,
			TO_ALL,
		);
		end.player = record;
		let slot = crate::net::mp_queries::slot_of_player(cx, record);
		let body = end.body();
		message_send(cx, slot, &mut end.head, &body, GUARANTEED);
		return;
	}
	audience_params(cx, message.asked);
	let form = crate::popup::popup::popup_form(cx);
	let key = match message.answer {
		1 => Some(crate::net::source_literals::STR_MP_DIPLOREJECT),
		2 => Some(STR_MP_DIPLOREJECT_TWENTY_TURNS),
		3 => Some(STR_MP_DIPLOREJECT_BUSY),
		4 => Some(STR_MP_DIPLO_BUSY),
		_ => None,
	};
	if let Some(key) = key {
		set_script_text(cx, form, key, 0x4000);
	}
	BasePopup::exec(cx, form, 0, None);
	cx.gs.mp_peer.in_audience = 0;
}

/// (0x00478c60, mp_pause_received) The game paused or resumed: the clock
/// stood or run on, and who did it in the message log, with the pauses the
/// player has left where two or more persons play. A player past the 32
/// (another machine's message) logs nothing.
pub fn pause_received(cx: &mut UiCx<'_>, message: &PauseMessage) {
	let player = if message.player == -1 {
		None
	} else {
		let Some(player) = player_at(message.player) else {
			return;
		};
		Some(player)
	};
	let mp = &mut cx.gs.mp_peer;
	if mp.clock_started != 0 {
		if mp.paused == 0 {
			mp.clock = mp.clock.wrapping_add(
				civ3_core::timer::milliseconds().wrapping_sub(mp.clock_started) as i32,
			);
		}
		mp.clock_started = civ3_core::timer::milliseconds();
	}
	cx.es.temp_str.chars[0] = 0;
	let paused = cx.gs.mp_peer.paused != 0;
	let log = |cx: &mut UiCx<'_>| {
		let text = cx.es.temp_str.view().to_vec();
		let gui = cx.ui.game_interface();
		GameInterface::add_message(cx, gui, &text, -1, -1);
		let mp = &mut cx.gs.mp_peer;
		mp.paused = u8::from(mp.paused == 0);
	};
	let Some(player) = player else {
		let text = label(cx, LABEL_RESYNCH_PAUSE);
		cx.es.temp_str.append(&text);
		log(cx);
		return;
	};
	let name = Leader::leader_name(&mut cx.rules(), player as i32);
	cx.es.temp_str.append(&name);
	cx.es.temp_str.append(STR_SPACE.get());
	if paused {
		let text = label(cx, LABEL_RESUMED);
		cx.es.temp_str.append(&text);
		log(cx);
		return;
	}
	let text = label(cx, LABEL_PAUSED);
	cx.es.temp_str.append(&text);
	// The players in the game whom persons play: their pauses are counted
	// only where there are two or more (0x00474f20's count too).
	let game = &cx.gs.game;
	let persons = (0..Leader::COUNT as usize)
		.filter(|&p| {
			let b = bit(cx.gs.players[p].id);
			game.active_players & b != 0 && game.human_players & b != 0
		})
		.count();
	if persons > 1 {
		cx.es.temp_str.append(STR_SPACE.get());
		let digits = sprintf(b"%d", &[Arg::Int(message.pauses_left as u32)]);
		cx.es.temp_str.append(&digits);
		cx.es.temp_str.append(STR_SPACE.get());
		let text = label(cx, LABEL_PAUSES_REMAIN);
		cx.es.temp_str.append(&text);
	}
	log(cx);
}

/// (0x0056af00, player_upgrade_all) Each of the player's units of `type`
/// that can be upgraded upgraded, the screen player's selected unit
/// selected again as its upgrade outside a network game. The units are the
/// player's by its id, as the original compares a unit's owner with it.
pub fn player_upgrade_all(cx: &mut UiCx<'_>, player: i32, r#type: i32) {
	let Some(player) = player_at(player) else {
		return;
	};
	let self_id = cx.gs.players[player].id;
	let mut i = 0;
	while i <= cx.gs.unit_list.last {
		let k = i;
		i += 1;
		let Some(unit) = cx.gs.unit_list.object(k) else {
			continue;
		};
		if cx.gs.units[unit].owner != self_id || cx.gs.units[unit].r#type != r#type {
			continue;
		}
		if !Unit::can_perform_action(&mut cx.rules(), unit, UnitPrototype::UPGRADE_ACTION) {
			continue;
		}
		let main = cx.ui.console.id;
		let current = cx
			.ui
			.windows
			.part::<Console>(main)
			.current_unit_holder
			.current_unit;
		if current == Some(unit) && self_id == cx.ui.screen_player() && !is_multiplayer(cx.gs) {
			let upgraded = Unit::upgrade(&mut cx.rules(), unit, false);
			Console::set_active_unit(cx, main, upgraded, 0);
		} else {
			Unit::upgrade(&mut cx.rules(), unit, false);
		}
	}
}
