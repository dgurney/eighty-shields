//! The handler of the setup's messages (`net::session`,
//! `net::setup_messages`): the records and the setup from the host, the
//! log's lines, the files, and the countdown.

use civ3_base::literals::source::{version_major, version_minor};
use civ3_base::string;
use civ3_engine::regions::WindowId;
use civ3_game::biq::leader::Leader;
use civ3_game::game::{Game, clamp_int};
use civ3_game::labels;
use civ3_game::net::message::{MessageKind, guaranteed, to_all, to_host};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::scenario::Scenario;

use crate::mp_setup_screen::MpSession;
use crate::net::layer_state::message_send;
use crate::net::message::{make, read_head};
use crate::net::messages::Message;
use crate::net::mp_session::{bad_version, full};
use crate::net::mp_setup;
use crate::net::senders::make_message;
use crate::net::setup::setup_records::{at_slot, local_slot};
use crate::net::setup_messages::{
	RulesFileMessage, SaveQueryMessage, SaveReplyMessage, ScenarioFileMessage, SetupChatMessage,
	SetupGameMessage, SetupLeaveMessage, SetupPlayerMessage, SetupReadyMessage,
	SetupRecordsMessage, SetupSaveMessage,
};
use crate::net::transfers::file_bytes;
use crate::popup::Popup;
use crate::state::UiCx;

string!(str_close_window_received = b"Close Window Received\n");
string!(str_load_tournament_error = b"LOAD_TOURNAMENT_ERROR");

fn session<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MpSession {
	cx.ui.windows.part::<MpSession>(id)
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MpSession {
	cx.ui.windows.part_mut::<MpSession>(id)
}

/// A message's text at `at`, to its NUL, as the original reads it on past
/// its field into the message's fields after it; another machine's message
/// with no NUL after it ends at its last byte, where the original reads on
/// past its block.
fn text_at(message: &[u8], at: usize) -> &[u8] {
	civ3_base::text::cstr::view(message.get(at..).unwrap_or_default())
}

/// The game's popup closed where it is shown.
fn close_popup(cx: &mut UiCx<'_>) {
	let popup = crate::popup::popup::get_popup_form(cx);
	if crate::engine::form::Window::shown(cx, popup) != 0 {
		crate::dispatch::close(cx, popup);
	}
}

/// The machines of the records that have one not ready again.
fn unready(cx: &mut UiCx<'_>, id: WindowId) {
	for k in 0..mp_player::records {
		if cx.ui.net.record(k).id != 0 {
			session_mut(cx, id).ready[k as usize] = 0;
		}
	}
}

/// This machine's repeat-production preference sent where its own record
/// has not arrived since it joined.
fn own_record_due(cx: &mut UiCx<'_>, id: WindowId) {
	let repeat = cx.gs.game.preferences & Game::repeat_unit_production != 0;
	let local = local_slot(cx);
	if let Some(record) = u32::try_from(local).ok().filter(|&k| k < mp_player::count) {
		cx.ui.net.record_mut(record).repeat_unit_production = u8::from(repeat);
	}
	if let Some(owes) = at_slot(&mut session_mut(cx, id).owes_record, local) {
		*owes = 1;
	}
}

/// That this machine has the game's files, to every machine (kind 0x69).
fn send_ready(cx: &mut UiCx<'_>) {
	let mut message = SetupReadyMessage::default();
	make_message(cx, &mut message);
	message.slot = local_slot(cx);
	let body = message.body();
	message_send(cx, to_all, &mut message.head, &body, guaranteed);
}

/// A machine's record, put in the slot it names. A slot past the records
/// (another machine's message) is put nowhere.
fn take_player(cx: &mut UiCx<'_>, id: WindowId, m: &SetupPlayerMessage) {
	let slot = m.record.slot;
	let Some(record) = u32::try_from(slot).ok().filter(|&k| k < mp_player::count) else {
		return;
	};
	*cx.ui.net.record_mut(record) = m.record.clone();
	session_mut(cx, id).redraw = 1;
	let joined = |cx: &UiCx<'_>| {
		session(cx, id)
			.joined
			.get(slot as usize)
			.copied()
			.unwrap_or(0)
			!= 0
	};
	if m.head.from == slot {
		// The machine's own record.
		if !joined(cx) {
			own_record_due(cx, id);
		}
		let s = session_mut(cx, id);
		if let Some(joined) = at_slot(&mut s.joined, slot) {
			*joined = 1;
		}
		if let Some(at) = at_slot(&mut s.joined_at, slot) {
			*at = civ3_core::timer::milliseconds() as i32;
		}
		s.redraw = 1;
	} else if slot == local_slot(cx) && !joined(cx) {
		own_record_due(cx, id);
	}
}

/// The host's setup, on a machine that does not host.
fn take_game(cx: &mut UiCx<'_>, id: WindowId, m: &SetupGameMessage) {
	if is_multiplayer_host(cx.gs) {
		return;
	}
	let input = &m.setup;
	let s_type = cx.ui.net.mp_setup.game_type;
	// A hotseat or e-mail game that is so no more: this machine's record a
	// machine's, the host's machine ready, and the people at the host's
	// machine its machines' or the AI.
	let local_only = |t: i32| t == mp_setup::hotseat || t == mp_setup::email;
	if s_type != input.game_type && local_only(s_type) && !local_only(input.game_type) {
		let local = local_slot(cx);
		if let Some(record) = u32::try_from(local).ok().filter(|&k| k < mp_player::count) {
			cx.ui.net.record_mut(record).kind = mp_player::remote;
		}
		MpSession::send_player(cx, id, local, 0);
		session_mut(cx, id).ready[1] = 1;
		for k in 1..=mp_player::machines {
			let r = cx.ui.net.record_mut(k);
			if r.kind == mp_player::person {
				r.kind = if r.id != 0 {
					mp_player::remote
				} else {
					mp_player::ai
				};
			}
		}
	}
	if cx.ui.net.mp_setup.game_kind != input.game_kind {
		match input.game_kind {
			mp_setup::saved_game => {
				MpSession::close_setup_pickers(cx, id);
				let s = session_mut(cx, id);
				s.sends_scenario = 0;
				s.setup_changed = 0;
				unready(cx, id);
			}
			mp_setup::new_map => {
				let s = session_mut(cx, id);
				s.from_save = 0;
				s.sends_scenario = 0;
				s.setup_changed = 0;
				Scenario::load_default(&mut cx.rules(), false);
				civ3_game::new_game::reset(&mut cx.rules());
				crate::net::mp_object::reset(cx);
				cx.gs.scenario.map.civ_count = clamp_int(8, 1, 0x1f);
				unready(cx, id);
				send_ready(cx);
			}
			mp_setup::tournament => {
				crate::net::mp_object::reset(cx);
				if !crate::net::transfers::scenario_file_is_tournament() {
					let popup = crate::popup::popup::get_popup_form(cx);
					let script = cx.ui.script_path.view().to_vec();
					crate::dispatch::set_script_text(
						cx,
						popup,
						&script,
						str_load_tournament_error.get(),
						-1,
						None,
						0,
						None,
					);
					Popup::show(cx, popup, 0, None);
				}
			}
			_ => {
				crate::net::mp_object::reset(cx);
				let s = session_mut(cx, id);
				s.from_save = 0;
				s.sends_scenario = 1;
				s.setup_changed = 1;
				unready(cx, id);
			}
		}
	}
	// A scenario's (or, before the change, a tournament's) saved game that
	// changed.
	let scenario_kind = |cx: &UiCx<'_>| {
		input.game_kind == mp_setup::scenario
			|| cx.ui.net.mp_setup.game_kind == mp_setup::tournament
	};
	if scenario_kind(cx) && session(cx, id).setup_load_path.view() != input.load_path.view() {
		let s = session_mut(cx, id);
		s.setup_changed = 1;
		s.setup_load_path.assign(input.load_path.view());
	}
	if scenario_kind(cx) && session(cx, id).setup_changed != 0 {
		let s = session_mut(cx, id);
		s.setup_changed = 0;
		s.unknown_ccd = 0;
		s.from_save = 0;
		s.sends_scenario = 1;
		unready(cx, id);
	}
	cx.ui.net.mp_setup = input.clone();
	MpSession::make_speed_picker(cx, id);
	session_mut(cx, id).redraw = 1;
	if input.version_major == *version_major.get() && input.version_minor == *version_minor.get() {
		return;
	}
	// Another version: this machine leaves.
	let local = crate::net::layer_state::local_player_slot(cx);
	let (player, name) = match u32::try_from(local).ok().filter(|&k| k < mp_player::count) {
		Some(k) => (
			cx.ui.net.record(k).id,
			cx.ui.net.record(k).name.view().to_vec(),
		),
		None => (0, Vec::new()),
	};
	MpSession::player_left(cx, id, &name, player);
	session_mut(cx, id).result = bad_version;
	crate::dispatch::close(cx, id);
	crate::dispatch::end_modal(cx, id);
}

/// The countdown started by the host, on a machine that is shown and does
/// not host.
fn countdown(cx: &mut UiCx<'_>, id: WindowId) {
	civ3_core::process::debug_output(str_close_window_received.get());
	close_popup(cx);
	if crate::engine::form::Window::shown(cx, id) == 0 || local_slot(cx) == 1 {
		return;
	}
	for label in [labels::begins_in_10, labels::cancel_countdown] {
		cx.es.temp_str.chars[0] = 0;
		let line = civ3_game::state::labels::get(cx.gs, cx.es, label)
			.unwrap_or_default()
			.to_vec();
		cx.es.temp_str.append(&line);
		let black = civ3_engine::graphics::drawing_helpers::color_from_rgb(0, 0, 0);
		let text = cx.es.temp_str.view().to_vec();
		MpSession::add_line(cx, id, &text, black);
		session_mut(cx, id).redraw = 1;
	}
	let s = session_mut(cx, id);
	s.counting_down = 1;
	s.countdown_began = civ3_core::timer::milliseconds() as i32;
	s.redraw = 1;
}

/// The setup's saved game: on a machine that does not host, loaded and its
/// players matched; then this machine ready.
fn take_save(cx: &mut UiCx<'_>, id: WindowId, message: &[u8]) {
	if !is_multiplayer_host(cx.gs) {
		let size = read_head(message)
			.size
			.wrapping_sub(civ3_game::net::message::head_size);
		let data = file_bytes(message, SetupSaveMessage::data_at, size).to_vec();
		MpSession::receive_save_file(cx, id, &data);
		session_mut(cx, id).from_save = 1;
		MpSession::take_save_players(cx, id);
	}
	send_ready(cx);
}

/// The host's question whether this machine has the setup's saved game: the
/// game loaded where it has, and the answer to the host.
fn query_save(cx: &mut UiCx<'_>, id: WindowId, message: &[u8], m: &SaveQueryMessage) {
	if is_multiplayer_host(cx.gs) {
		return;
	}
	// The GUID to look for, in the frame (save_present_with_guid reads it
	// there).
	let guid = m.guid;
	let path = text_at(message, 0x30);
	let present = civ3_game::save::save::save_present_with_guid(path, &guid);
	if present {
		let mut path = path.to_vec();
		path.push(0);
		crate::game::save::save_dialogs::load_game_dialog(cx, Some(&mut path));
		session_mut(cx, id).from_save = 1;
		MpSession::take_save_players(cx, id);
	}
	let mut reply = SaveReplyMessage::default();
	make(
		cx,
		&mut reply.head,
		MessageKind::save_reply,
		SaveReplyMessage::size(),
		0,
		to_all,
	);
	reply.slot = local_slot(cx);
	reply.missing = u8::from(!present);
	let body = reply.body();
	message_send(cx, to_host, &mut reply.head, &body, guaranteed);
	if present {
		send_ready(cx);
	}
}

/// The machine's answer, on the host: the saved game sent where it lacks it,
/// and every record of this machine's or not another machine's.
fn answer_save(cx: &mut UiCx<'_>, id: WindowId, m: &SaveReplyMessage) {
	if !is_multiplayer_host(cx.gs) {
		return;
	}
	if m.missing != 0 {
		let path = cx.ui.net.mp_setup.load_path.view().to_vec();
		MpSession::send_save_file(cx, id, m.slot, &path);
	}
	for k in 1..=mp_player::machines {
		if k as i32 == local_slot(cx) || cx.ui.net.record(k).kind != mp_player::remote {
			MpSession::send_player(cx, id, k as i32, 0);
		}
	}
}

/// The rules or the scenario's records' leaders, rules and difficulty taken
/// into the records and the setup: the difficulty by its function, or as
/// the scenario's handler inlines it (0x00490f09).
fn take_scenario_setup(cx: &mut UiCx<'_>, id: WindowId, inline_difficulty: bool) {
	session_mut(cx, id).unknown_73fc0 = 0;
	if cx.gs.scenario.leader_count > 0 && cx.gs.scenario.first_human_player >= 0 {
		crate::net::setup::setup_records::records_take_leaders(cx);
		MpSession::take_leader_civs(cx, id);
		if !inline_difficulty {
			crate::net::setup::setup_records::setup_take_difficulty(cx);
		} else {
			let human = cx.gs.scenario.first_human_player;
			let difficulty = cx
				.gs
				.scenario
				.leaders
				.as_ref()
				.and_then(|leaders| leaders.get(human as usize))
				.map(|l| l.difficulty);
			if let Some(d) = difficulty
				&& d != Leader::default_difficulty
			{
				cx.ui.net.mp_setup.difficulty = d;
			}
		}
	}
	crate::net::setup::setup_records::setup_take_game_rules(cx);
	MpSession::take_rules_flags(cx, id);
}

impl MpSession {
	/// (0x00490400, mp_session_handle) A setup message, its bytes head first,
	/// acted on.
	pub fn handle(cx: &mut UiCx<'_>, id: WindowId, message: &[u8]) {
		let kind = read_head(message).kind;
		let is = |k: MessageKind| kind == k as u32;
		if is(MessageKind::setup_player) {
			take_player(cx, id, &SetupPlayerMessage::from_bytes(message));
		} else if is(MessageKind::setup_game) {
			take_game(cx, id, &SetupGameMessage::from_bytes(message));
		} else if is(MessageKind::setup_countdown) {
			countdown(cx, id);
		} else if is(MessageKind::setup_chat) {
			let m = SetupChatMessage::from_bytes(message);
			// The text to its NUL, which a line of the field's whole 0x104
			// bytes (a long name's, its senders' copy cut there) finds in the
			// colour after it.
			MpSession::add_line(cx, id, text_at(message, 0x30), m.colour);
			session_mut(cx, id).redraw = 1;
		} else if is(MessageKind::setup_leave) {
			close_popup(cx);
			let slot = SetupLeaveMessage::from_bytes(message).slot;
			MpSession::remove_player(cx, id, slot);
		} else if is(MessageKind::setup_save) {
			take_save(cx, id, message);
		} else if is(MessageKind::setup_full) {
			session_mut(cx, id).result = full;
			crate::dispatch::end_modal(cx, id);
		} else if is(MessageKind::rules_file) {
			if is_multiplayer_host(cx.gs) {
				return;
			}
			let m = RulesFileMessage::from_bytes(message);
			let data = file_bytes(message, RulesFileMessage::data_at, m.size).to_vec();
			MpSession::receive_rules_file(cx, id, &data, m.defaults);
			if m.defaults == 0 {
				take_scenario_setup(cx, id, false);
			}
			send_ready(cx);
			session_mut(cx, id).redraw = 1;
		} else if is(MessageKind::scenario_file) {
			if !is_multiplayer_host(cx.gs) {
				let m = ScenarioFileMessage::from_bytes(message);
				session_mut(cx, id).sends_scenario = 1;
				let local = local_slot(cx);
				if local > 1 {
					if let Some(record) =
						u32::try_from(local).ok().filter(|&k| k < mp_player::count)
					{
						cx.ui.net.record_mut(record).ready = 0;
					}
					MpSession::send_player(cx, id, local, 0);
				}
				let data = file_bytes(message, ScenarioFileMessage::data_at, m.size).to_vec();
				MpSession::receive_scenario_file(cx, id, &data, text_at(message, 0x30));
				take_scenario_setup(cx, id, true);
				session_mut(cx, id).redraw = 1;
			}
			send_ready(cx);
		} else if is(MessageKind::setup_ready) {
			let slot = SetupReadyMessage::from_bytes(message).slot;
			let s = session_mut(cx, id);
			if slot == 0 {
				s.ready = [1; mp_player::records as usize];
			}
			// A slot past the eight (another machine's message) marks those
			// there are.
			let mut k = slot;
			while k > 0 {
				if let Some(ready) = at_slot(&mut s.ready, k) {
					*ready = 1;
				}
				k -= 1;
			}
			s.redraw = 1;
		} else if is(MessageKind::setup_records) {
			if !is_multiplayer_host(cx.gs) {
				// Each record through a copy in the frame
				// (SetupRecordsMessage::copy_record).
				let m = SetupRecordsMessage::from_bytes(message);
				for k in 0..mp_player::records {
					*cx.ui.net.record_mut(k) = m.copy_record(k as i32);
				}
				let local = local_slot(cx);
				let s = session_mut(cx, id);
				if s.joined.get(local as usize).is_some_and(|&j| j == 0)
					&& let Some(owes) = at_slot(&mut s.owes_record, local)
				{
					*owes = 1;
				}
			}
			session_mut(cx, id).redraw = 1;
		} else if is(MessageKind::save_query) {
			query_save(cx, id, message, &SaveQueryMessage::from_bytes(message));
		} else if is(MessageKind::save_reply) {
			answer_save(cx, id, &SaveReplyMessage::from_bytes(message));
		}
	}
}
