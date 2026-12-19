//! The staging screen's poll (`net::session`): what it sends every five
//! seconds, the setup's messages it hands to their handler, and the
//! countdown to the game's start.

use civ3_engine::graphics::drawing_helpers::rect_set;
use civ3_engine::regions::WindowId;
use civ3_game::labels;
use civ3_game::net::message::{GUARANTEED, MessageKind};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;

use crate::engine::form::{SurfaceAt, Window};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer_state::message_send;
use crate::net::message::read_head;
use crate::net::messages::Message;
use crate::net::mp_session::STARTED;
use crate::net::mp_setup;
use crate::net::senders::make_message;
use crate::net::setup::setup_records::local_slot;
use crate::net::setup_messages::SaveQueryMessage;
use crate::state::UiCx;

const STR_RECEIVING_SETUP_MESSAGE: &[u8] = b"Receiving setup message.\n";

fn now() -> u32 {
	civ3_core::timer::milliseconds()
}

// The sounds of the countdown: its first and its fifth second, and each.
const SOUND_COUNTDOWN_MARK: u32 = 0x19;
const SOUND_COUNTDOWN_TICK: u32 = 0x30;
// The countdown's length, and its line at half of it.
pub(crate) const COUNTDOWN_MS: u32 = 10000;
const COUNTDOWN_HALF_MS: u32 = 5000;
// How often the poll sends what is due, and how often it draws the screen.
const SEND_MS: u32 = 5000;
const REDRAW_PERIOD_MS: u32 = 6000;
const REDRAW_HALF_MS: u32 = 3000;

fn session<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a NetSetupWindow {
	cx.ui.windows.part::<NetSetupWindow>(id)
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetSetupWindow {
	cx.ui.windows.part_mut::<NetSetupWindow>(id)
}

/// Whether a message of the kind is the setup's, which the poll hands to
/// its handler.
fn setup_kind(kind: u32) -> bool {
	use MessageKind::*;
	[
		SetupPlayer,
		SetupGame,
		SetupCountdown,
		SetupChat,
		SetupLeave,
		SetupSave,
		SetupIgnored,
		SetupFull,
		RulesFile,
		ScenarioFile,
		SetupReady,
		SetupRecords,
		SaveQuery,
		SaveReply,
	]
	.into_iter()
	.any(|k| k as u32 == kind)
}

/// A label's line in the log, in the session's black.
fn log_label(cx: &mut UiCx<'_>, id: WindowId, offset: u32) {
	let text = civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec();
	let session = session_mut(cx, id);
	session.text.chars[0] = 0;
	session.text.append(&text);
	let line = session.text.view().to_vec();
	NetSetupWindow::add_chat(cx, id, &line, NetSetupWindow::LOG_BLACK);
	session_mut(cx, id).redraw = 1;
}

/// Every five seconds: each record that is due, or on the host each
/// machine's whose record has not come since it joined; the scenarios due;
/// the setup; the saved game's queries; then the records to all, where they
/// are due.
fn send_due(cx: &mut UiCx<'_>, id: WindowId) {
	for k in 0..mp_player::RECORDS as usize {
		let owes = session(cx, id).owes_record[k] != 0;
		if owes
			|| (is_multiplayer_host(cx.gs)
				&& cx.ui.net.record(k as u32).id != 0
				&& session(cx, id).joined[k] == 0)
		{
			NetSetupWindow::send_player(cx, k as i32);
			session_mut(cx, id).owes_record[k] = 0;
		}
		if session(cx, id).owes_scenario[k] != 0 {
			NetSetupWindow::send_scenario_file(cx, id, k as i32);
			session_mut(cx, id).owes_scenario[k] = 0;
		}
	}
	if session(cx, id).hosting != 0 {
		NetSetupWindow::send_game_setup(cx);
		session_mut(cx, id).hosting = 0;
	}
	for k in 0..mp_player::RECORDS as usize {
		if session(cx, id).owes_save_query[k] == 0 {
			continue;
		}
		let mut message = SaveQueryMessage::default();
		make_message(cx, &mut message);
		message.path.assign(cx.ui.net.mp_setup.load_path.view());
		message.guid = cx.gs.save_guid;
		let body = message.body();
		message_send(cx, k as i32, &mut message.head, &body, GUARANTEED);
		session_mut(cx, id).owes_save_query[k] = 0;
	}
	session_mut(cx, id).opened_at = now();
	NetSetupWindow::update_all(cx, id, 1);
}

/// The countdown's end: the game starts.
fn start(cx: &mut UiCx<'_>, id: WindowId) {
	session_mut(cx, id).result = STARTED;
	let popup = crate::popup::popup::popup_form(cx);
	if Window::shown(cx, popup) != 0 {
		crate::dispatch::hide(cx, popup);
	}
	let setup = &mut cx.ui.net.mp_setup;
	cx.gs.game.ai_patrol = setup.ai_patrol as u8;
	if setup.game_type != mp_setup::HOTSEAT && setup.game_type != mp_setup::EMAIL {
		cx.gs.game.is_offline_mp = 0;
		cx.gs.game.is_pbem = 0;
	}
	if setup.game_kind == mp_setup::TOURNAMENT {
		setup.ocean_coverage = 4;
	}
	crate::dispatch::release_modal(cx, id);
}

/// The countdown: cancelled by a person at a machine who is not ready, else
/// started after ten seconds, with a line at five and a sound each second.
fn count_down(cx: &mut UiCx<'_>, id: WindowId) {
	let r#type = cx.ui.net.mp_setup.game_type;
	if r#type != mp_setup::HOTSEAT && r#type != mp_setup::EMAIL {
		for k in 1..=mp_player::MACHINES {
			let record = cx.ui.net.record(k);
			if record.kind == mp_player::REMOTE && record.ready == 0 {
				let session_data = session_mut(cx, id);
				session_data.countdown_began = !0;
				session_data.countdown_seconds = -1;
				session_data.counting_down = 0;
				log_label(cx, id, labels::COUNTDOWN_CANCELLED);
				return;
			}
		}
	}
	if now().wrapping_sub(session(cx, id).countdown_began as u32) > COUNTDOWN_MS {
		start(cx, id);
	} else {
		let began = session(cx, id).countdown_began as u32;
		if now().wrapping_sub(began) > COUNTDOWN_HALF_MS
			&& (session(cx, id).last_poll as u32).wrapping_sub(began) as i32
				<= COUNTDOWN_HALF_MS as i32
		{
			log_label(cx, id, labels::BEGINS_IN_5);
		}
	}
	let began = session(cx, id).countdown_began as u32;
	if (now().wrapping_sub(began) as i32) / 1000 > session(cx, id).countdown_seconds {
		let seconds = now().wrapping_sub(session(cx, id).countdown_began as u32) / 1000;
		session_mut(cx, id).countdown_seconds = seconds as i32;
		if seconds == 0 || seconds == 5 {
			civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), SOUND_COUNTDOWN_MARK);
		}
		civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), SOUND_COUNTDOWN_TICK);
	}
}

impl NetSetupWindow {
	/// (0x0048b7e0, mp_session_poll) The staging screen's tick while no game
	/// runs (GamePopup::poll): the network's messages taken in (the layer's
	/// receive, 0x00495b00, which ends the tick where it says so), the
	/// slots' widgets of the machines gone closed, the screen drawn again
	/// every three seconds, and every five what is due to each machine sent
	/// (records, scenarios, the setup, the saved game's queries) with the
	/// records to all; then one of the setup's messages handled, and the
	/// countdown's lines, sounds and end. Always 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		// The time of the last poll's check of the three seconds, which the
		// first poll takes from the clock (a static local's guard).
		if cx.ui.net.mp_session_poll_once & 1 == 0 {
			cx.ui.net.mp_session_poll_once |= 1;
			cx.ui.net.mp_session_poll_ticks = now();
		}
		cx.with_surface(SurfaceAt::Form(id), |calls, s| s.clear_links(calls));
		if crate::net::departures::check_for_link_loss(cx) != 0 {
			return 1;
		}
		// The widgets of the slots from 2 that a machine holds, shown again
		// on the host.
		for k in 2..=mp_player::MACHINES {
			let widget = session(cx, id).slot_widget(k);
			if cx.ui.net.record(k).id == 0
				|| Window::shown(cx, widget) != 0
				|| !is_multiplayer_host(cx.gs)
			{
				continue;
			}
			crate::dispatch::show(cx, widget, 0);
			crate::dispatch::redraw(cx, widget);
		}
		// The screen drawn as the clock passes each half of six seconds.
		let last_check = cx.ui.net.mp_session_poll_ticks;
		if (now() % REDRAW_PERIOD_MS < REDRAW_HALF_MS
			&& last_check % REDRAW_PERIOD_MS >= REDRAW_HALF_MS)
			|| (now() % REDRAW_PERIOD_MS > REDRAW_HALF_MS
				&& last_check % REDRAW_PERIOD_MS <= REDRAW_HALF_MS)
		{
			session_mut(cx, id).redraw = 1;
		}
		cx.ui.net.mp_session_poll_ticks = now();
		if session(cx, id).redraw != 0 && Window::shown(cx, id) != 0 {
			session_mut(cx, id).redraw = 0;
			crate::dispatch::redraw(cx, id);
		}
		if now().wrapping_sub(session(cx, id).opened_at) > SEND_MS {
			send_due(cx, id);
		}
		if local_slot(cx) > 0 {
			let slot = crate::net::layer_state::local_player_slot(cx);
			let row = &mut session_mut(cx, id).own_row;
			rect_set(row, 0x3c9, (0x23 * slot + 0x56) as u32, 0x18, 0x17);
		}
		if let Some(m) = crate::net::layer_state::message_next(cx, 1)
			&& setup_kind(read_head(&m).kind)
		{
			crate::net::layer_state::message_next(cx, 0);
			NetSetupWindow::receive_message(cx, id, &m);
			crate::net::layer::free_message(cx, &m);
			civ3_core::process::debug_output(STR_RECEIVING_SETUP_MESSAGE);
		}
		if session(cx, id).counting_down != 0 {
			count_down(cx, id);
		}
		session_mut(cx, id).last_poll = now() as i32;
		1
	}
}
