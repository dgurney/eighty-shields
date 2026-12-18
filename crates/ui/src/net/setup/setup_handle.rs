//! The handler of the setup's messages (`net::session`,
//! `net::setup_messages`): the records and the setup from the host, the
//! log's lines, the files, and the countdown.

use civ3_base::literals::source::{VERSION_MAJOR, VERSION_MINOR};
use civ3_engine::regions::WindowId;
use civ3_game::biq::leader::LeaderInfo;
use civ3_game::game::{Game, clamp_int};
use civ3_game::labels;
use civ3_game::net::message::{GUARANTEED, MessageKind, TO_ALL, TO_HOST};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::scenario::Scenario;

use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer_state::message_send;
use crate::net::message::{make, read_head};
use crate::net::messages::Message;
use crate::net::mp_session::{BAD_VERSION, FULL};
use crate::net::mp_setup;
use crate::net::senders::make_message;
use crate::net::setup::setup_records::{at_slot, local_slot};
use crate::net::setup_messages::{
	RulesFileMessage, SaveQueryMessage, SaveReplyMessage, ScenarioFileMessage, SetupChatMessage,
	SetupGameMessage, SetupLeaveMessage, SetupPlayerMessage, SetupReadyMessage,
	SetupRecordsMessage, SetupSaveMessage,
};
use crate::net::transfers::file_bytes;
use crate::popup::BasePopup;
use crate::state::UiCx;

const STR_CLOSE_WINDOW_RECEIVED: &[u8] = b"Close Window Received\n";
const STR_LOAD_TOURNAMENT_ERROR: &[u8] = b"LOAD_TOURNAMENT_ERROR";

fn session<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a NetSetupWindow {
	cx.ui.windows.part::<NetSetupWindow>(id)
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetSetupWindow {
	cx.ui.windows.part_mut::<NetSetupWindow>(id)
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
	let popup = crate::popup::popup::popup_form(cx);
	if crate::engine::form::Window::shown(cx, popup) != 0 {
		crate::dispatch::hide(cx, popup);
	}
}

/// The machines of the records that have one not ready again.
fn unready(cx: &mut UiCx<'_>, id: WindowId) {
	for k in 0..mp_player::RECORDS {
		if cx.ui.net.record(k).id != 0 {
			session_mut(cx, id).ready[k as usize] = 0;
		}
	}
}

/// This machine's repeat-production preference sent where its own record
/// has not arrived since it joined.
fn own_record_due(cx: &mut UiCx<'_>, id: WindowId) {
	let repeat = cx.gs.game.preferences & Game::REPEAT_UNIT_PRODUCTION != 0;
	let local = local_slot(cx);
	if let Some(record) = u32::try_from(local).ok().filter(|&k| k < mp_player::COUNT) {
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
	message_send(cx, TO_ALL, &mut message.head, &body, GUARANTEED);
}

/// A machine's record, put in the slot it names. A slot past the records
/// (another machine's message) is put nowhere.
fn take_player(cx: &mut UiCx<'_>, id: WindowId, m: &SetupPlayerMessage) {
	let slot = m.record.slot;
	let Some(record) = u32::try_from(slot).ok().filter(|&k| k < mp_player::COUNT) else {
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
		let session_data = session_mut(cx, id);
		if let Some(joined) = at_slot(&mut session_data.joined, slot) {
			*joined = 1;
		}
		if let Some(at) = at_slot(&mut session_data.joined_at, slot) {
			*at = civ3_core::timer::milliseconds() as i32;
		}
		session_data.redraw = 1;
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
	let local_only = |t: i32| t == mp_setup::HOTSEAT || t == mp_setup::EMAIL;
	if s_type != input.game_type && local_only(s_type) && !local_only(input.game_type) {
		let local = local_slot(cx);
		if let Some(record) = u32::try_from(local).ok().filter(|&k| k < mp_player::COUNT) {
			cx.ui.net.record_mut(record).kind = mp_player::REMOTE;
		}
		NetSetupWindow::send_player(cx, local);
		session_mut(cx, id).ready[1] = 1;
		for k in 1..=mp_player::MACHINES {
			let r = cx.ui.net.record_mut(k);
			if r.kind == mp_player::PERSON {
				r.kind = if r.id != 0 {
					mp_player::REMOTE
				} else {
					mp_player::AI
				};
			}
		}
	}
	if cx.ui.net.mp_setup.game_kind != input.game_kind {
		match input.game_kind {
			mp_setup::SAVED_GAME => {
				NetSetupWindow::close_setup_pickers(cx, id);
				let session_data = session_mut(cx, id);
				session_data.sends_scenario = 0;
				session_data.setup_changed = 0;
				unready(cx, id);
			}
			mp_setup::NEW_MAP => {
				let session_data = session_mut(cx, id);
				session_data.from_save = 0;
				session_data.sends_scenario = 0;
				session_data.setup_changed = 0;
				let previous = cx.gs.scenario.civilization_count;
				Scenario::load_default(&mut cx.rules(), false);
				NetSetupWindow::change_roster(cx, id, previous);
				civ3_game::new_game::reset_game(&mut cx.rules());
				crate::net::civ3_peer::initialize(cx);
				cx.gs.scenario.map.civ_count = clamp_int(8, 1, 0x1f);
				unready(cx, id);
				send_ready(cx);
			}
			mp_setup::TOURNAMENT => {
				crate::net::civ3_peer::initialize(cx);
				if !crate::net::transfers::has_valid_tournament_checksum() {
					let popup = crate::popup::popup::popup_form(cx);
					let script = cx.ui.script_path.view().to_vec();
					crate::dispatch::start_popup(
						cx,
						popup,
						&script,
						STR_LOAD_TOURNAMENT_ERROR,
						-1,
						None,
						0,
						None,
					);
					BasePopup::exec(cx, popup, 0, None);
				}
			}
			_ => {
				crate::net::civ3_peer::initialize(cx);
				let session_data = session_mut(cx, id);
				session_data.from_save = 0;
				session_data.sends_scenario = 1;
				session_data.setup_changed = 1;
				unready(cx, id);
			}
		}
	}
	// A scenario's (or, before the change, a tournament's) saved game that
	// changed.
	let scenario_kind = |cx: &UiCx<'_>| {
		input.game_kind == mp_setup::SCENARIO
			|| cx.ui.net.mp_setup.game_kind == mp_setup::TOURNAMENT
	};
	if scenario_kind(cx) && session(cx, id).setup_load_path.view() != input.load_path.view() {
		let session_data = session_mut(cx, id);
		session_data.setup_changed = 1;
		session_data.setup_load_path.assign(input.load_path.view());
	}
	if scenario_kind(cx) && session(cx, id).setup_changed != 0 {
		let session_data = session_mut(cx, id);
		session_data.setup_changed = 0;
		session_data.use_random_map = 0;
		session_data.from_save = 0;
		session_data.sends_scenario = 1;
		unready(cx, id);
	}
	cx.ui.net.mp_setup = input.clone();
	NetSetupWindow::initialize_speed_combo_box(cx, id);
	session_mut(cx, id).redraw = 1;
	if input.version_major == *VERSION_MAJOR.get() && input.version_minor == VERSION_MINOR {
		return;
	}
	// Another version: this machine leaves.
	let local = crate::net::layer_state::local_player_slot(cx);
	let (player, _name) = match u32::try_from(local).ok().filter(|&k| k < mp_player::COUNT) {
		Some(k) => (
			cx.ui.net.record(k).id,
			cx.ui.net.record(k).name.view().to_vec(),
		),
		None => (0, Vec::new()),
	};
	NetSetupWindow::player_left(cx, id, player);
	session_mut(cx, id).result = BAD_VERSION;
	crate::dispatch::hide(cx, id);
	crate::dispatch::release_modal(cx, id);
}

/// The countdown started by the host, on a machine that is shown and does
/// not host.
fn countdown(cx: &mut UiCx<'_>, id: WindowId) {
	civ3_core::process::debug_output(STR_CLOSE_WINDOW_RECEIVED);
	close_popup(cx);
	if crate::engine::form::Window::shown(cx, id) == 0 || local_slot(cx) == 1 {
		return;
	}
	for label in [labels::BEGINS_IN_10, labels::CANCEL_COUNTDOWN] {
		cx.es.temp_str.chars[0] = 0;
		let line = civ3_game::state::labels::get(cx.gs, cx.es, label)
			.unwrap_or_default()
			.to_vec();
		cx.es.temp_str.append(&line);
		let black = civ3_engine::graphics::drawing_helpers::color_from_rgb(0, 0, 0);
		let text = cx.es.temp_str.view().to_vec();
		NetSetupWindow::add_chat(cx, id, &text, black);
		session_mut(cx, id).redraw = 1;
	}
	let session = session_mut(cx, id);
	session.counting_down = 1;
	session.countdown_began = civ3_core::timer::milliseconds() as i32;
	session.redraw = 1;
}

/// The setup's saved game: on a machine that does not host, loaded and its
/// players matched; then this machine ready.
fn take_save(cx: &mut UiCx<'_>, id: WindowId, message: &[u8]) {
	if !is_multiplayer_host(cx.gs) {
		let size = read_head(message)
			.size
			.wrapping_sub(civ3_game::net::message::HEAD_SIZE);
		let data = file_bytes(message, SetupSaveMessage::DATA_AT, size).to_vec();
		NetSetupWindow::receive_save_file(cx, id, &data);
		session_mut(cx, id).from_save = 1;
		NetSetupWindow::take_save_players(cx, id);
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
		NetSetupWindow::take_save_players(cx, id);
	}
	let mut reply = SaveReplyMessage::default();
	make(
		cx,
		&mut reply.head,
		MessageKind::SaveReply,
		SaveReplyMessage::size(),
		0,
		TO_ALL,
	);
	reply.slot = local_slot(cx);
	reply.missing = u8::from(!present);
	let body = reply.body();
	message_send(cx, TO_HOST, &mut reply.head, &body, GUARANTEED);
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
		NetSetupWindow::send_save_file(cx, id, m.slot, &path);
	}
	for k in 1..=mp_player::MACHINES {
		if k as i32 == local_slot(cx) || cx.ui.net.record(k).kind != mp_player::REMOTE {
			NetSetupWindow::send_player(cx, k as i32);
		}
	}
}

/// The rules or the scenario's records' leaders, rules and difficulty taken
/// into the records and the setup: the difficulty by its function, or as
/// the scenario's handler inlines it (0x00490f09).
fn initialize_scenario_data(cx: &mut UiCx<'_>, id: WindowId, inline_difficulty: bool) {
	session_mut(cx, id).unused_scenario_state = 0;
	if cx.gs.scenario.leader_count > 0 && cx.gs.scenario.first_human_player >= 0 {
		crate::net::setup::setup_records::setup_scenario_leader_info(cx);
		NetSetupWindow::setup_scenario_players(cx, id);
		if !inline_difficulty {
			crate::net::setup::setup_records::setup_scenario_difficulty(cx);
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
				&& d != LeaderInfo::DEFAULT_DIFFICULTY
			{
				cx.ui.net.mp_setup.difficulty = d;
			}
		}
	}
	crate::net::setup::setup_records::setup_scenario_game_rules(cx);
	NetSetupWindow::take_rules_flags(cx, id);
}

impl NetSetupWindow {
	/// (0x00490400, mp_session_handle) A setup message, its bytes head first,
	/// acted on.
	pub fn receive_message(cx: &mut UiCx<'_>, id: WindowId, message: &[u8]) {
		let kind = read_head(message).kind;
		let is = |k: MessageKind| kind == k as u32;
		if is(MessageKind::SetupPlayer) {
			take_player(cx, id, &SetupPlayerMessage::from_bytes(message));
		} else if is(MessageKind::SetupGame) {
			take_game(cx, id, &SetupGameMessage::from_bytes(message));
		} else if is(MessageKind::SetupCountdown) {
			countdown(cx, id);
		} else if is(MessageKind::SetupChat) {
			let m = SetupChatMessage::from_bytes(message);
			// The text to its NUL, which a line of the field's whole 0x104
			// bytes (a long name's, its senders' copy cut there) finds in the
			// colour after it.
			NetSetupWindow::add_chat(cx, id, text_at(message, 0x30), m.colour);
			session_mut(cx, id).redraw = 1;
		} else if is(MessageKind::SetupLeave) {
			close_popup(cx);
			let slot = SetupLeaveMessage::from_bytes(message).slot;
			NetSetupWindow::remove_player(cx, id, slot);
		} else if is(MessageKind::SetupSave) {
			take_save(cx, id, message);
		} else if is(MessageKind::SetupFull) {
			session_mut(cx, id).result = FULL;
			crate::dispatch::release_modal(cx, id);
		} else if is(MessageKind::RulesFile) {
			if is_multiplayer_host(cx.gs) {
				return;
			}
			let m = RulesFileMessage::from_bytes(message);
			let data = file_bytes(message, RulesFileMessage::DATA_AT, m.size).to_vec();
			NetSetupWindow::receive_rules_file(cx, id, &data, m.defaults);
			if m.defaults == 0 {
				initialize_scenario_data(cx, id, false);
			}
			send_ready(cx);
			session_mut(cx, id).redraw = 1;
		} else if is(MessageKind::ScenarioFile) {
			if !is_multiplayer_host(cx.gs) {
				let m = ScenarioFileMessage::from_bytes(message);
				session_mut(cx, id).sends_scenario = 1;
				let local = local_slot(cx);
				// Translate Random before announcing this slot to the host.
				let data = file_bytes(message, ScenarioFileMessage::DATA_AT, m.size).to_vec();
				let previous = cx.gs.scenario.civilization_count;
				NetSetupWindow::receive_scenario_file(cx, id, &data, text_at(message, 0x30));
				NetSetupWindow::change_roster(cx, id, previous);
				if local > 1 {
					if let Some(record) =
						u32::try_from(local).ok().filter(|&k| k < mp_player::COUNT)
					{
						cx.ui.net.record_mut(record).ready = 0;
					}
					NetSetupWindow::send_player(cx, local);
				}
				initialize_scenario_data(cx, id, true);
				session_mut(cx, id).redraw = 1;
			}
			send_ready(cx);
		} else if is(MessageKind::SetupReady) {
			let slot = SetupReadyMessage::from_bytes(message).slot;
			let session = session_mut(cx, id);
			if slot == 0 {
				session.ready = [1; mp_player::RECORDS as usize];
			}
			// A slot past the eight (another machine's message) marks those
			// there are.
			let mut k = slot;
			while k > 0 {
				if let Some(ready) = at_slot(&mut session.ready, k) {
					*ready = 1;
				}
				k -= 1;
			}
			session.redraw = 1;
		} else if is(MessageKind::SetupRecords) {
			if !is_multiplayer_host(cx.gs) {
				// Each record through a copy in the frame
				// (SetupRecordsMessage::copy_record).
				let m = SetupRecordsMessage::from_bytes(message);
				for k in 0..mp_player::RECORDS {
					*cx.ui.net.record_mut(k) = m.copy_record(k as i32);
				}
				let local = local_slot(cx);
				let session = session_mut(cx, id);
				if session.joined.get(local as usize).is_some_and(|&j| j == 0)
					&& let Some(owes) = at_slot(&mut session.owes_record, local)
				{
					*owes = 1;
				}
			}
			session_mut(cx, id).redraw = 1;
		} else if is(MessageKind::SaveQuery) {
			query_save(cx, id, message, &SaveQueryMessage::from_bytes(message));
		} else if is(MessageKind::SaveReply) {
			answer_save(cx, id, &SaveReplyMessage::from_bytes(message));
		}
	}
}
