//! The network game's poll, what mp_poll does each time the game polls in
//! a network game, the host's part of it, and the per-step work on the
//! network object that the messages' kinds and the steps start.
//!
//! The messages these functions make are made where the original's frames
//! make them, and sent as their heads and bodies.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_base::string;
use civ3_engine::regions::UiRect;
use civ3_game::interface::Interface;
use civ3_game::net::meetings::MeetingKind;
use civ3_game::net::message::{
	MessageKind, guaranteed, head_size, sent_before_start, to_all, to_host, to_self,
};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::object_lifetimes::save_load;
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::{find_city, player};

use crate::animator_state::Animator;
use crate::controls::Button;
use crate::controls::window::window_open;
use crate::engine::form::{Form, Window};
use crate::main_screen::{MainGui, MainScreen};
use crate::mp_waiting::MpWaiting;
use crate::net::messages::{Message, StepMessage};
use crate::net::session_messages::{
	ChatMessage, EndTurnMessage, GoReplyMessage, LatencyMessage, SlotJoinedMessage,
	TurnBeginMessage,
};
use crate::popup::Popup;
use crate::state::UiCx;

string!(str_go_received = b"Go received by host.\n");
string!(str_mp_client_resynch = b"MP_CLIENT_RESYNCH");
string!(str_mp_resynch = b"MP_RESYNCH");
string!(str_mp_turn_begin = b"MP_TURN_BEGIN");

/// The players' side of the network game's steps
/// (`globals::mp_players_state`, the 0x2c bytes before the network object):
/// on the host, the gos that have come in this step, and in a game of kind
/// 1 the player whose turn it is.
#[derive(Clone, Debug, Default, civ3_base::Fields)]
#[save(none)]
pub struct MpPlayers {
	/// 0x00, the gos received since the step began (0x00467f00)
	pub gos: i32,
	/// 0x04, set by the reset alone (-1, -1, 0), which no code reads
	pub unknown_04: i32,
	/// 0x08
	pub unknown_08: i32,
	/// 0x0c
	pub unknown_0c: i32,
	/// 0x10, timeGetTime's as the host's start of the game sends its first
	/// step (0x00495292)
	pub started_at: u32,
	/// 0x14, in a game of kind 1 (`mp_game_type`), the player whose turn
	/// the host has begun (0x00467e54), and the one it began last
	/// (0x00467e57): the host's poll begins the next player's once the
	/// turn's end has moved the first on (0x00468093). Past the last
	/// player, the step's message sets it back to 0 (0x00467e87).
	pub turn_player: i32,
	/// 0x18
	pub turn_begun: i32,
	/// 0x1c, in a game of kind 0, by player (0 to 8): whether its turn's end
	/// has come (0x004680ad), which the host's poll clears once all have
	/// (0x00467ee8).
	pub turn_ended: [u8; 9],
}

// ---------------------------------------------------------------- the network object's reads

fn machine_count(cx: &UiCx<'_>) -> i32 {
	cx.ui.net.mp_setup.machine_count
}

fn turn_timer(cx: &UiCx<'_>) -> i32 {
	cx.ui.net.mp_setup.turn_timer
}

/// The network game's type (`mp_game_type`), as the setup chooses it
/// (`crate::net::senders`'s `game_type`).
pub(crate) fn game_type(cx: &UiCx<'_>) -> i32 {
	cx.ui.net.mp_setup.game_type
}

/// Whether the player of the index (0 to 31) is played by a person: its
/// id's bit of the game's human players.
pub(crate) fn human(cx: &UiCx<'_>, player_index: i32) -> bool {
	let id = cx.gs.players[player_index as usize].id;
	(cx.gs.game.human_players >> (id as u32 & 31)) & 1 != 0
}

/// The slot (1 to 8) of the machine that plays the player
/// (mp_slot_of_player, on the network object).
fn slot_of(cx: &mut UiCx<'_>, player: i32) -> i32 {
	crate::net::mp_queries::slot_of_player(cx, player)
}

/// Whether a machine plays the record (1 to 8): its DirectPlay id, before
/// it.
fn machine_at(cx: &UiCx<'_>, slot: i32) -> bool {
	cx.ui.net.id_of(slot) != 0
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

/// A message of `M`'s kind (or `kind`) made, as `crate::net::senders`'s
/// make_message makes it in its frame: its head for its size, to every
/// player.
pub(crate) fn made<M: Message>(cx: &mut UiCx<'_>, kind: MessageKind) -> M {
	let mut m = M::default();
	crate::net::message::make(cx, m.head(), kind, M::size(), 0, to_all);
	m
}

/// The message sent to `to` with the flag that every sender passes.
pub(crate) fn send_to<M: Message>(cx: &mut UiCx<'_>, to: i32, m: &mut M) {
	let body = m.body();
	crate::net::layer_state::message_send(cx, to, m.head(), &body, guaranteed);
}

/// (MpObject::send_message_to_all) The message sent to every player once
/// the game's first steps have run, or at once where its kind is one of the
/// session's: the test that every sender inlines after making its message
/// (`crate::net::senders`'s send_to_all), which the poll's own sends inline
/// as well.
pub fn send_message_to_all<M: Message>(cx: &mut UiCx<'_>, m: &mut M) {
	let kind = m.head().kind;
	if cx.gs.mp_object.started() || sent_kind_before_start(kind) {
		send_to(cx, to_all, m);
	}
}

/// Whether a head's kind is one that goes out before the game's first
/// steps (`net::sent_before_start`); a kind no sender makes, none.
pub(crate) fn sent_kind_before_start(kind: u32) -> bool {
	message_kind(kind).is_some_and(sent_before_start)
}

/// The kind of a head's word, where it is one.
pub(crate) fn message_kind(kind: u32) -> Option<MessageKind> {
	const kinds: [MessageKind; 0x73] = {
		use MessageKind::*;
		[
			setup_player,
			setup_game,
			setup_countdown,
			setup_chat,
			setup_leave,
			setup_save,
			setup_ignored,
			setup_full,
			go,
			go_reply,
			build_city,
			step,
			battle,
			unit_moved,
			production,
			unit_command,
			unit,
			end_turn,
			turn_begin,
			goals,
			work_tile,
			unit_wake,
			go_to,
			rate_change,
			queue_set,
			city_name,
			unit_set_state,
			hurry,
			latency,
			specialist_type,
			chat,
			audience,
			audience_reply,
			end_audience,
			accept_deal,
			offer,
			deal,
			espionage,
			unit_target,
			unit_order,
			save_game,
			start_revolution,
			government,
			city_restore_order,
			city_citizens,
			city,
			upgrade_all,
			mobilization,
			join,
			leave_group,
			governor,
			air_action,
			air_action,
			relation,
			end_deals,
			war,
			bounce_trespassers,
			create_unit,
			unit_action,
			step_delay,
			despawn,
			abandon_city,
			fortify_all,
			wake_all,
			unit_name,
			city_rally,
			sell_improvement,
			defensive_bombard,
			nuke,
			missile_tile,
			missile_bombard,
			interception,
			intercepted,
			air_bombard,
			airdrop,
			rules_file,
			scenario_file,
			queue_add,
			expression,
			clear_queue,
			kind_51,
			pause,
			preferences,
			resynch,
			un_election,
			un_vote,
			wake_transported,
			run_game,
			city_owner,
			interval,
			research,
			capture,
			unlock_technology,
			clear_deal,
			check_elimination,
			diplomacy,
			pillage,
			palace,
			unit_experience,
			unit_status,
			spaceship_choice,
			attack,
			end_deal_item,
			slot_joined,
			setup_ready,
			setup_records,
			request_end,
			capture_city,
			contacts,
			teleport,
			save_query,
			save_reply,
			landmass_rally,
			alliance_peace,
			rebase,
		]
	};
	// 0x35 has no kind: its place holds air_action's again, which the
	// check below refuses.
	let k = kinds.get((kind as usize).wrapping_sub(1))?;
	(*k as u32 == kind).then_some(*k)
}

// ---------------------------------------------------------------- the host's poll

/// The step's message (kind 0x0c, a head alone) to every player, made where
/// the host's poll makes it.
fn send_step_to_all(cx: &mut UiCx<'_>) {
	let mut m = made::<StepMessage>(cx, MessageKind::step);
	m.head.size = head_size;
	send_to(cx, to_all, &mut m);
}

/// The steps' interval of the rules' times (biq::GameSetup's mp_base_time,
/// mp_unit_time and mp_city_time) for the most idle units and cities of a
/// player: doubled where the setup's timer is 0 and three quarters where
/// it is 2, then doubled again, and halved in a Turnless game (type 2).
fn interval_of(cx: &UiCx<'_>) -> i32 {
	let rules = &cx.gs.scenario.game_setup;
	let mp = &cx.gs.mp_object;
	let mut v = rules.mp_base_time
		+ rules.mp_unit_time * mp.most_idle_units
		+ rules.mp_city_time * mp.most_cities;
	if turn_timer(cx) == 0 {
		v *= 2;
	} else if turn_timer(cx) == 2 {
		v = v / 4 * 3;
	}
	v *= 2;
	if game_type(cx) == 2 {
		v /= 2;
	}
	v
}

/// The animator's moves played (0x00468051..0x0046806f): the units'
/// animations set, then the animator's end of its moves, its units
/// collected and run.
fn play_moves(cx: &mut UiCx<'_>) {
	civ3_game::engine::graphics::unit_art::units_set_animations(&mut cx.rules());
	Animator::end_moves(cx);
	Animator::collect_units(cx);
	Animator::run(cx);
}

/// The step's end: its clock begins again, the step and the steps since
/// the reset move on, and its battles are to be fought.
fn end_step(cx: &mut UiCx<'_>) {
	let mp = &mut cx.gs.mp_object;
	mp.step_began = civ3_core::timer::milliseconds();
	mp.step += 1;
	mp.steps_since_reset += 1;
	mp.fought = 0;
}

/// The label of the wait dialog's button, "Drop Player".
const label_drop_player: u32 = 0x28;

fn paused(cx: &UiCx<'_>) -> bool {
	cx.gs.mp_object.paused != 0
}

fn waiting(cx: &UiCx<'_>) -> bool {
	cx.gs.mp_object.waiting != 0
}

fn game_ending(cx: &UiCx<'_>) -> bool {
	cx.gs.mp_object.game_end_running != 0
}

/// The dialog that waits for a machine that has not replied (0x0047db00),
/// shown, and closed.
fn wait_dialog_shown(cx: &mut UiCx<'_>) -> bool {
	let dialog = cx.ui.mp_wait_dialog.id;
	Window::shown(cx, dialog) != 0
}

fn close_wait_dialog(cx: &mut UiCx<'_>) {
	wait_dialog_close(cx);
}

/// This machine's go reply of the step, made where the poll makes its
/// messages and sent to every player as mp_send_to_all sends it (inlined).
fn send_go_reply(cx: &mut UiCx<'_>) {
	let (player, step) = (screen_player(cx), cx.gs.mp_object.step);
	let mut m = made::<GoReplyMessage>(cx, MessageKind::go_reply);
	m.player = player;
	m.step = step;
	m.draw = cx.gs.game.random.draw(0x400) & 0xffff;
	send_message_to_all(cx, &mut m);
}

/// The turn's end of the screen player, to the host (0x00469328).
fn send_turn_end(cx: &mut UiCx<'_>) {
	cx.gs.mp_object.turn_begun = 0;
	let player = screen_player(cx);
	let mut m = made::<EndTurnMessage>(cx, MessageKind::end_turn);
	m.player = player;
	send_to(cx, to_host, &mut m);
	cx.gs.mp_object.end_turn_step = cx.gs.mp_object.step;
}

/// A client's go (kind 9): the game runs, its step's clock starts, its go
/// reply goes out, and the step begins as the host's (host_go) does.
fn client_go(cx: &mut UiCx<'_>) {
	let mp = &mut cx.gs.mp_object;
	mp.running = 1;
	mp.go_at = civ3_core::timer::milliseconds();
	mp.step_began = civ3_core::timer::milliseconds();
	if !waiting(cx) {
		send_go_reply(cx);
	}
	cx.gs.mp_object.clock_started = civ3_core::timer::milliseconds();
	if cx.gs.mp_object.step < 2 {
		crate::net::senders::send_step(cx, 0);
	}
	if game_type(cx) == 2 {
		cx.gs.mp_object.queue.clear();
		send_world(cx);
	} else if cx.gs.mp_object.queue.head.is_some() {
		cx.gs.mp_object.queue.clear();
	}
	weigh_players(cx);
	let mut interval = interval_of(cx);
	cx.gs.mp_object.interval = interval;
	if turn_timer(cx) == -1 {
		interval = -1;
	}
	let mp = &mut cx.gs.mp_object;
	mp.progress_to = mp.step + interval * 2;
	play_moves(cx);
	cx.gs.mp_object.step += 1;
}

/// A go's reply (kind 10): the player's reply of its step marked with the
/// time it came, its draw checked against the step's, and on the host its
/// latency answered.
fn go_reply_received(cx: &mut UiCx<'_>, m: &GoReplyMessage) {
	let at = (m.step % 100) * 9 + m.player;
	let now = civ3_core::timer::milliseconds();
	let mp = &mut cx.gs.mp_object;
	reply_set(mp, at, 1);
	let at_time = m.player + (m.step % 100) * 9;
	reply_time_set(mp, at_time, now);
	if mp.resynching == 0 {
		check_draws(cx, m.step, m.draw, m.player);
	}
	if is_multiplayer_host(cx.gs) {
		send_latency(cx, m);
	}
}

/// The latency (kind 0x1d): its ms added to the steps' delay, kept within
/// 50 to 500 ms.
fn latency_received(cx: &mut UiCx<'_>, m: &LatencyMessage) {
	let mp = &mut cx.gs.mp_object;
	let mut latency = mp.latency + m.ms;
	mp.latency = latency;
	if latency >= 500 {
		latency = 500;
	}
	mp.latency = latency;
	if latency <= 50 {
		latency = 50;
	}
	mp.latency = latency;
	mp.latency_step = mp.step;
}

/// The turn's begin (kind 0x13): MP_TURN_BEGIN shown.
fn turn_begin_received(cx: &mut UiCx<'_>) {
	cx.gs.mp_object.turn_begun = 1;
	let form = crate::popup::popup::get_popup_form(cx);
	let flags = cx.gs.game.preferences >> 15 & 0x4000;
	let script = cx.ui.script_path.view().to_vec();
	Popup::form_set_text(
		cx,
		form,
		&script,
		str_mp_turn_begin.get(),
		-1,
		None,
		flags,
		None,
	);
	Popup::show(cx, form, 0, None);
}

/// A slot joined (kind 0x68): the name of the record's player copied into
/// the setup's first free slot, with its id, and the layer's receive run;
/// then a shown wait dialog closed.
fn slot_joined_received(cx: &mut UiCx<'_>, m: &SlotJoinedMessage) {
	// A slot of the records that another machine's message names past
	// them is no machine's.
	let record = usize::try_from(m.slot)
		.ok()
		.and_then(|k| cx.ui.net.mp_player_record_base.get(k))
		.map(|record| (record.name, record.id));
	if let Some((name, id)) = record
		&& id != 0
	{
		for k in 0..crate::net::mp_setup::slots {
			if cx.ui.net.mp_slot_words[0][k as usize] != 0 {
				continue;
			}
			crate::net::state::slot_name_set(&mut cx.ui.net, k, name.view());
			cx.ui.net.mp_slot_words[0][k as usize] = id;
			cx.ui.net.mp_slot_words[1][k as usize] = 1;
			break;
		}
		crate::net::departures::departures_handle(cx);
	}
	if wait_dialog_shown(cx) {
		close_wait_dialog(cx);
	}
}

/// A latency of `ms` to `to`, or to every player as mp_send_to_all sends
/// it (inlined) where `to` is none.
fn send_latency_of(cx: &mut UiCx<'_>, ms: i32, to: Option<i32>) {
	let mut m = made::<LatencyMessage>(cx, MessageKind::latency);
	m.ms = ms;
	m.unknown_34 = -1;
	match to {
		Some(to) => send_to(cx, to, &mut m),
		None => send_message_to_all(cx, &mut m),
	}
}

// ---------------------------------------------------------------- the steps' replies

// The network object's arrays of the steps' replies, by the step modulo 100
// and the player (`(step % 100) * 9 + player`). The original indexes them
// with what the messages carry, which another machine's message can put
// past them; the rewrite reads nothing there and writes nothing.
fn reply_at(mp: &civ3_game::net::mp_object::MpObject, at: i32) -> bool {
	usize::try_from(at)
		.ok()
		.and_then(|at| mp.go_replied.get(at))
		.is_some_and(|&replied| replied != 0)
}

fn reply_set(mp: &mut civ3_game::net::mp_object::MpObject, at: i32, value: u8) {
	if let Some(slot) = usize::try_from(at)
		.ok()
		.and_then(|at| mp.go_replied.get_mut(at))
	{
		*slot = value;
	}
}

fn reply_time(mp: &civ3_game::net::mp_object::MpObject, at: i32) -> u32 {
	usize::try_from(at)
		.ok()
		.and_then(|at| mp.go_replied_at.get(at))
		.copied()
		.unwrap_or(0)
}

fn reply_time_set(mp: &mut civ3_game::net::mp_object::MpObject, at: i32, value: u32) {
	if let Some(slot) = usize::try_from(at)
		.ok()
		.and_then(|at| mp.go_replied_at.get_mut(at))
	{
		*slot = value;
	}
}

/// The step of this machine's latest go reply that has come, searching
/// back from five steps on through the hundred kept, or -1: the original
/// adds the step's hundreds to its index modulo 100 (0x0046ed1e), not
/// their steps.
fn latest_reply(cx: &UiCx<'_>) -> i32 {
	let mp = &cx.gs.mp_object;
	let (step, player) = (mp.step, screen_player(cx));
	let (from, to) = ((step + 5) % 100, (step + 6) % 100);
	let mut i = from;
	while i != to {
		if reply_at(mp, i * 9 + player) {
			return step / 100 + i;
		}
		if i == 0 {
			i = 100;
		}
		i = (i - 1) % 100;
	}
	-1
}

/// (0x0046ec40, mp_send_latency) On the host, at a go reply: the steps'
/// delay of the machines evened out, by where the replying machine's step
/// is against this machine's latest reply; and the delay brought down by
/// 10 ms every eight steps while it is above its least.
pub fn send_latency(cx: &mut UiCx<'_>, reply: &GoReplyMessage) {
	if reply.player != screen_player(cx) && latest_reply(cx) != -1 {
		let to = reply.player;
		if reply.step > latest_reply(cx) {
			// The other machine is ahead: it waits 10 ms more where the
			// steps' delay is at its least, else every machine 10 ms less
			// and it 20.
			if cx.gs.mp_object.latency <= 50 {
				send_latency_of(cx, 10, Some(to));
			} else {
				send_latency_of(cx, -10, None);
				cx.gs.mp_object.latency_step = cx.gs.mp_object.step;
				send_latency_of(cx, 20, Some(to));
			}
			cx.gs.mp_object.latency_step = cx.gs.mp_object.step;
		} else if reply.step < latest_reply(cx) {
			// It is behind: every machine 10 ms less, this one 10 more.
			send_latency_of(cx, -10, None);
			send_latency_of(cx, 10, Some(to_self));
			cx.gs.mp_object.latency_step = cx.gs.mp_object.step;
		}
	}
	let mp = &cx.gs.mp_object;
	if mp.latency > 50 && mp.step - mp.latency_step > 8 {
		send_latency_of(cx, -10, None);
		cx.gs.mp_object.latency_step = cx.gs.mp_object.step;
	}
}

/// (0x0046e8f0, mp_check_replies) Whether every machine's go reply of the
/// step before last has come; where a machine's has not for five seconds,
/// its player marked dropped and, past the game's first steps and unless
/// it is the screen player's, the wait dialog opened for it (or for every
/// one where more than one is missing).
pub fn check_replies(cx: &mut UiCx<'_>) -> bool {
	let id_of = |cx: &UiCx<'_>, k: i32| cx.ui.net.id_of(k);
	let before = (cx.gs.mp_object.step + 98) % 100;
	let (mut missing, mut came) = (0, 0);
	for k in 1..=8 {
		if !reply_at(&cx.gs.mp_object, before * 9 + k) && id_of(cx, k) != 0 {
			missing += 1;
		}
	}
	for slot in 1..=8 {
		// The record of the slot.
		let mut k = 1;
		while k <= 8 && !(cx.ui.net.slot_of(k) == slot && id_of(cx, k) != 0) {
			k += 1;
		}
		if k > 8 {
			continue;
		}
		let player = cx.ui.net.player_of(k);
		if player == -1 {
			continue;
		}
		let step = cx.gs.mp_object.step;
		if reply_at(&cx.gs.mp_object, ((step + 98) % 100) * 9 + player) {
			cx.gs.mp_object.dropped[slot as usize] = 0;
			came += 1;
			continue;
		}
		// A player past the records reads no machine's id.
		let player_id = cx
			.ui
			.net
			.mp_player_record_base
			.get(player as u32 as usize)
			.map_or(0, |r| r.id);
		if player_id == 0 || waiting(cx) || cx.gs.mp_object.steps_since_reset <= 4 {
			continue;
		}
		let silent = |cx: &UiCx<'_>| {
			let mp = &cx.gs.mp_object;
			let at = player + ((mp.step + 97) % 100) * 9;
			civ3_core::timer::milliseconds().wrapping_sub(reply_time(mp, at))
		};
		if silent(cx) <= 5000 {
			continue;
		}
		// The player's byte of the dropped flags, which a player past them
		// does not have.
		if let Some(dropped) = cx.gs.mp_object.dropped.get_mut(player as u32 as usize) {
			*dropped = 1;
		}
		if slot == screen_player(cx) {
			continue;
		}
		let mp = &cx.gs.mp_object;
		if mp.step - mp.progress_from <= 2 && silent(cx) <= 60000 {
			continue;
		}
		let due = |cx: &UiCx<'_>| cx.gs.mp_object.step - cx.gs.mp_object.elimination_step > 4;
		let dialog = cx.ui.mp_wait_dialog.id;
		let dialog_player = |cx: &UiCx<'_>| cx.ui.windows.part::<MpWaiting>(dialog).player;
		if missing > 1 {
			if wait_dialog_shown(cx) && dialog_player(cx) != -1 && due(cx) {
				close_wait_dialog(cx);
				wait_dialog_open(cx, -1);
			} else if !wait_dialog_shown(cx) && due(cx) {
				wait_dialog_open(cx, -1);
			}
		} else if !wait_dialog_shown(cx) && due(cx) {
			wait_dialog_open(cx, player);
		}
	}
	came >= machine_count(cx)
}

// ---------------------------------------------------------------- the wait dialog

/// (0x0047db00, mp_wait_dialog_open) The wait dialog (`mp_wait_dialog`) for
/// the player (-1 for every one), built (0x0047d940) and opened.
pub fn wait_dialog_open(cx: &mut UiCx<'_>, player: i32) {
	let dialog = cx.ui.mp_wait_dialog.id;
	cx.ui.windows.part_mut::<MpWaiting>(dialog).player = player;
	wait_dialog_build(cx);
	window_open(cx, dialog, 0);
	crate::dispatch::run(cx, dialog, 0, None, None);
}

/// (0x0047de70, mp_wait_dialog_close) The wait dialog's slots 0x08 and
/// 0x114.
pub fn wait_dialog_close(cx: &mut UiCx<'_>) {
	let dialog = cx.ui.mp_wait_dialog.id;
	crate::dispatch::close(cx, dialog);
	// The original's tail jump.
	crate::dispatch::end_modal(cx, dialog);
}

/// (0x0047d940, mp_wait_dialog_build) The wait dialog's window placed (50,
/// 500 to 350, 580 on the main screen), its button's pictures cut from the
/// Civilopedia's description box, and where it waits for one player its
/// Drop Player button made, centred above its bottom, and drawn; then its
/// time of opening.
pub fn wait_dialog_build(cx: &mut UiCx<'_>) {
	let dialog = cx.ui.mp_wait_dialog.id;
	let mut rect = UiRect {
		left: 0x32,
		top: 0x1f4,
		right: 0x15e,
		bottom: 0x244,
	};
	cx.ui.windows.part_mut::<MpWaiting>(dialog).rect = rect;
	let main_screen = cx.ui.main_screen.id;
	Form::set_rect(
		cx,
		dialog,
		Some(&mut rect),
		None,
		0x100_0020,
		Some(main_screen),
		None,
		None,
	);
	// The surface of the pictures, where the original's frame has it.
	let mut surface = civ3_engine::pcx::Surface::new(cx);
	let path = Scenario::resolve(
		&mut cx.rules(),
		literals::str_civilopedia_description_box.get(),
		true,
	)
	.to_vec();
	surface.read_pcx(cx, &path, None, 0, 0x100, 1);
	// The button's three pictures, each 0x66 by 0x11 from x 1, a column of
	// 0x67 apart.
	let sprites = cx.ui.windows.part::<MpWaiting>(dialog).drop_sprites;
	let (mut k, mut x) = (0usize, 1);
	while x < 0x136 {
		let held = sprites[k].0;
		let mut sprite = std::mem::take(&mut cx.es.sprites[held]);
		sprite.copy_surface(cx.es, Some(&mut surface), x, 1, 0x66, 0x11, 1, 1);
		cx.es.sprites[held] = sprite;
		k += 1;
		x += 0x67;
	}
	surface.release_surface(cx.es);
	surface.destruct(cx);
	if cx.ui.windows.part::<MpWaiting>(dialog).player != -1 {
		let text =
			civ3_game::state::labels::get(cx.gs, cx.es, label_drop_player).map(<[u8]>::to_vec);
		let normal = sprites[0].0;
		let (w, h) = (cx.es.sprites[normal].width, cx.es.sprites[normal].height);
		let drop = cx.ui.windows.part::<MpWaiting>(dialog).drop_button.id;
		Button::create_button(
			cx,
			drop,
			text.as_deref(),
			0,
			(300 - w) / 2,
			0x46 - h,
			w,
			h,
			Some(dialog),
			0,
		);
		for (k, sprite) in sprites.iter().enumerate() {
			cx.ui.windows.part_mut::<Button>(drop).images[k] = Some(sprite.0);
		}
		let font = crate::controls::ui_styles::font_get(cx, 0xe, 0);
		cx.ui
			.windows
			.part_mut::<Form>(drop)
			.surface
			.set_font(cx.es, font, None, None, None);
		crate::dispatch::refresh(cx, drop);
		crate::dispatch::close(cx, drop);
	}
	let shown = cx.ui.windows.part_mut::<MpWaiting>(dialog);
	shown.seconds = 0;
	shown.started = civ3_core::timer::milliseconds();
}

// ---------------------------------------------------------------- the game's poll

/// (0x00468b70, mp_game_poll) The game's poll in a network game: the
/// messages that came, each acted on at once (the session's kinds) or held
/// until its step; then the battles and the animations, the deferred
/// popup, the meetings and pending deal, the players' panel; then, once
/// every machine's reply of the step has come, the held messages due
/// handled and the step's battles fought; and the step ended where its
/// time has come, with this machine's go reply and, at the turn's last
/// step, its turn's end.
pub fn game_poll(cx: &mut UiCx<'_>) {
	if cx.gs.quit_game != 0 || cx.gs.mp_object.resynching != 0 {
		return;
	}
	while let Some(m) = crate::net::layer_state::message_next(cx, 0) {
		let kind: u32 = save_load(&m, 0x04);
		// A go reply not to this machine closes the wait dialog
		// (mp_local_id, 0x0049a340's, inlined).
		let to_id: u32 = save_load(&m, 0x1c);
		if wait_dialog_shown(cx)
			&& kind == MessageKind::go_reply as u32
			&& to_id != cx.ui.net.mp_local_id
		{
			close_wait_dialog(cx);
		}
		match message_kind(kind) {
			Some(MessageKind::go) => {
				if game_type(cx) == 1 {
					cx.gs.mp_object.turn_player = 1;
				}
				if is_multiplayer_host(cx.gs) {
					host_go(cx);
				} else {
					client_go(cx);
				}
			}
			Some(MessageKind::go_reply) => go_reply_received(cx, &GoReplyMessage::from_bytes(&m)),
			Some(MessageKind::end_turn) => {
				turn_end_received(cx, Some(&EndTurnMessage::from_bytes(&m)));
			}
			Some(MessageKind::turn_begin) => turn_begin_received(cx),
			Some(MessageKind::latency) => latency_received(cx, &LatencyMessage::from_bytes(&m)),
			Some(MessageKind::chat) => {
				let chat = ChatMessage::from_bytes(&m);
				let gui = cx.ui.main_gui();
				MainGui::log_add_chat(cx, gui, chat.text.view(), chat.player);
			}
			Some(MessageKind::audience) => {
				crate::net::received::session_received::audience_received(
					cx,
					&crate::net::session_messages::AudienceMessage::from_bytes(&m),
				)
			}
			Some(MessageKind::audience_reply) => {
				crate::net::received::session_received::audience_reply_received(
					cx,
					&crate::net::session_messages::AudienceReplyMessage::from_bytes(&m),
				)
			}
			Some(MessageKind::kind_51) => {}
			Some(MessageKind::pause) => crate::net::received::session_received::pause_received(
				cx,
				&crate::net::session_messages::PauseMessage::from_bytes(&m),
			),
			Some(MessageKind::resynch) => {
				crate::net::resynch::apply_resynch(cx, &m);
				cx.ui.set_turn_waiting(true);
			}
			Some(MessageKind::slot_joined) => {
				slot_joined_received(cx, &SlotJoinedMessage::from_bytes(&m));
			}
			_ => {
				// Held until its step: of a kind past the setup's while not
				// paused, and the step's and a player's elimination's
				// whatever.
				if (kind >= 9 && !paused(cx))
					|| kind == MessageKind::step as u32
					|| kind == MessageKind::check_elimination as u32
				{
					cx.gs.mp_object.queue.add(m);
					continue;
				}
			}
		}
		if is_multiplayer(cx.gs) {
			crate::net::layer::give_back(cx, &m);
		}
	}
	if game_ending(cx) || cx.gs.mp_object.fighting != 0 {
		return;
	}
	crate::net::battles::play_animations(cx);
	if game_ending(cx) || cx.gs.mp_object.animating != 0 {
		return;
	}
	crate::net::deferred_popup::show_deferred_popup(cx);
	cx.gs.mp_object.unknown_2128 = 0;
	if cx.gs.mp_object.resynching != 0 {
		return;
	}
	if game_type(cx) != 2 {
		hold_meetings(cx);
		open_pending_diplomacy(cx);
	}
	let gui = cx.ui.main_gui();
	if cx.ui.windows.part::<MainGui>(gui).open != 0 {
		MainGui::draw_players_panel(cx, gui);
	}
	if paused(cx) {
		return;
	}
	if check_replies(cx) && !waiting(cx) {
		loop {
			let step = cx.gs.mp_object.step as u32;
			let Some(m) = cx.gs.mp_object.queue.take(step) else {
				break;
			};
			if !is_multiplayer(cx.gs) {
				continue;
			}
			crate::net::received::received::handle_message(cx, &m);
			if game_ending(cx) {
				return;
			}
			if !is_multiplayer(cx.gs) {
				continue;
			}
			// A block of the queue's own read from a save holds no buffer of
			// the layer's (0x00468d1a), and is freed with its bytes.
			let buffer: u32 = save_load(&m, 0x20);
			if buffer != 0 {
				crate::net::layer::give_back(cx, &m);
			}
		}
		if is_multiplayer(cx.gs) && cx.gs.mp_object.fought == 0 {
			crate::net::battles::fight_attacks(cx, false);
		}
	}
	let running = |cx: &UiCx<'_>| cx.gs.mp_object.running != 0;
	if !running(cx) || !is_multiplayer(cx.gs) || !running(cx) || waiting(cx) {
		return;
	}
	if !check_replies(cx) && cx.gs.mp_object.steps_since_reset >= 2 {
		return;
	}
	let mp = &cx.gs.mp_object;
	let elapsed = civ3_core::timer::milliseconds().wrapping_sub(mp.step_began) as i32;
	if elapsed < mp.latency {
		return;
	}
	// The step 90 on, which comes round again: its draws and replies
	// cleared. Its index is the original's idiv's, below 0 for a step below
	// -90, which reaches before the arrays, where the rewrite writes
	// nothing.
	let mp = &mut cx.gs.mp_object;
	let round = (mp.step + 90) % 100;
	if let Some(kept) = usize::try_from(round)
		.ok()
		.and_then(|at| mp.draw_kept.get_mut(at))
	{
		*kept = 0;
	}
	for k in 0..=8 {
		let at = k + round * 9;
		if let Some(draw) = usize::try_from(at).ok().and_then(|at| mp.draws.get_mut(at)) {
			*draw = -1;
		}
		reply_set(mp, at, 0);
	}
	if !waiting(cx) && is_multiplayer(cx.gs) {
		send_go_reply(cx);
	}
	let r#type = game_type(cx);
	// The turn's end goes to the host once the step reaches the turn's
	// last: in a game of kind 1 once this player's turn has begun, in one
	// of kind 0 where it has not ended yet; in either after the game's first
	// turn and three steps after the last end.
	let may_end = |cx: &UiCx<'_>| {
		if cx.gs.game.turn == 0 || !is_multiplayer(cx.gs) {
			return false;
		}
		let mp = &cx.gs.mp_object;
		if !(game_type(cx) != 2 && mp.turn_begun != 0) && game_type(cx) != 0 {
			return false;
		}
		!waiting(cx) && mp.step - mp.end_turn_step > 2
	};
	let me = screen_player(cx);
	let mp = &cx.gs.mp_object;
	if r#type == 1 {
		if mp.turn_begun == 0 || mp.turn_player != me || mp.step != mp.progress_to || !may_end(cx) {
			end_step(cx);
			return;
		}
		send_turn_end(cx);
	} else {
		// The screen player's byte of the turns done, which a player past
		// them does not have.
		let done = mp
			.turn_done
			.get(me as u32 as usize)
			.is_some_and(|&done| done != 0);
		if r#type != 0 || mp.step != mp.progress_to || done || !may_end(cx) {
			end_step(cx);
			return;
		}
		send_turn_end(cx);
	}
	if game_type(cx) == 1 {
		let screen = cx.ui.main_screen.id;
		MainScreen::select_unit(cx, screen, None, 0);
	}
	end_step(cx);
}

/// (0x0046ead0, mp_hold_meetings) Where the screens are free, the first AI
/// of players 1 to 8 that asked for a meeting with this machine's person
/// holds it: a meeting, a threat or a warning.
pub fn hold_meetings(cx: &mut UiCx<'_>) {
	if !crate::net::mp_screens::screens_free(cx, true, true) {
		return;
	}
	let humans = cx.gs.game.human_players;
	for k in 1..=mp_player::machines {
		let asked = cx.gs.mp_object.meetings.asked[k as usize];
		if humans >> (player(cx.gs, k).id as u32 & 31) & 1 != 0 || asked == 0 {
			continue;
		}
		cx.gs.mp_object.meetings.asked[k as usize] = 0;
		let me = screen_player(cx);
		match cx.gs.mp_object.meetings.kinds[k as usize] {
			k_ if k_ == MeetingKind::meeting as i32 => {
				Player::hold_meeting(&mut cx.rules(), k as i32, me, true)
			}
			k_ if k_ == MeetingKind::threat as i32 => {
				Player::threaten_intruder(&mut cx.rules(), k as i32, me)
			}
			k_ if k_ == MeetingKind::warning as i32 => {
				Player::warn_intruder(&mut cx.rules(), k as i32, me)
			}
			_ => {}
		}
		return;
	}
}

/// (0x0046eb30, mp_open_pending_diplomacy) The AI's deal that waits for this
/// machine's person shown on the diplomacy screen once the screens are
/// free, and the pending deal emptied.
pub fn open_pending_diplomacy(cx: &mut UiCx<'_>) {
	let mp = &cx.gs.mp_object;
	if mp.deferred_popup & civ3_game::net::mp_object::MpObject::deferred_400 != 0 {
		return;
	}
	if mp.pending_deal.open == 0 || !crate::net::mp_screens::screens_free(cx, true, true) {
		return;
	}
	// The deal's lists lent to the screen, as the rules lend them.
	let deal = &mut cx.gs.mp_object.pending_deal;
	let mut theirs = std::mem::take(&mut deal.their_offers);
	let mut ours = std::mem::take(&mut deal.our_offers);
	let (message, arg, civ) = (deal.message, deal.arg, deal.civ);
	let (no_audience, meeting, their_proposal) =
		(deal.no_audience, deal.meeting, deal.their_proposal);
	let (has_theirs, has_ours) = (theirs.head.is_some(), ours.head.is_some());
	let form = cx.ui.diplomacy_form.id;
	crate::diplomacy_form::DiplomacyForm::do_diplomacy(
		cx,
		form,
		message,
		arg,
		civ,
		no_audience,
		meeting,
		their_proposal,
		has_ours.then_some(&mut ours),
		has_theirs.then_some(&mut theirs),
	);
	let deal = &mut cx.gs.mp_object.pending_deal;
	deal.their_offers = theirs;
	deal.our_offers = ours;
	deal.open = 0;
	deal.message = -1;
	deal.arg = -1;
	deal.civ = -1;
	deal.no_audience = 0;
	deal.meeting = 0;
	deal.their_proposal = 0;
}

/// (0x0046f020, mp_check_draws) A player's draw of a step checked against
/// the other machines': the first kept, the next compared; where two
/// differ, the game's run ends: the host saves the game for the others to
/// load (MP_RESYNCH), a client waits for it (MP_CLIENT_RESYNCH).
pub fn check_draws(cx: &mut UiCx<'_>, step: i32, draw: i32, player: i32) {
	// Its 0x104 bytes and 0x12 more: the current folder (0x103 characters
	// at most), '\' and "Saves\resynch.sav" pass the 0x104 bytes where the
	// folder is over about 0xee characters, and the original writes the
	// rest over the popup above, before the popup is made.
	let mut path = FixedString::<{ 0x104 + 0x12 }>::new();
	// A player past the records has no machine's id.
	let id = cx
		.ui
		.net
		.mp_player_record_base
		.get(player as u32 as usize)
		.map_or(0, |r| r.id);
	if id == 0 {
		return;
	}
	let at = step % 100;
	// A draw past the arrays is none, and a write there goes nowhere.
	let draw_of = |cx: &UiCx<'_>, k: i32| {
		usize::try_from(at * 9 + k)
			.ok()
			.and_then(|i| cx.gs.mp_object.draws.get(i))
			.copied()
			.unwrap_or(-1)
	};
	let set_draw = |cx: &mut UiCx<'_>, k: i32, value: i32| {
		if let Some(slot) = usize::try_from(at * 9 + k)
			.ok()
			.and_then(|i| cx.gs.mp_object.draws.get_mut(i))
		{
			*slot = value;
		}
	};
	let kept = usize::try_from(at)
		.ok()
		.and_then(|i| cx.gs.mp_object.draw_kept.get(i))
		.copied();
	if kept == Some(0) {
		set_draw(cx, player, draw);
		cx.gs.mp_object.draw_kept[at as usize] = 1;
		return;
	}
	for k in 1..=8 {
		if k == player {
			continue;
		}
		let theirs = draw_of(cx, k);
		if theirs == -1 || theirs == draw {
			continue;
		}
		// The draws of a step differ: the host saves the game for the
		// others to load (MP_RESYNCH), a client waits for it
		// (MP_CLIENT_RESYNCH); either ends its game's run.
		cx.gs.mp_object.resynching = 1;
		if is_multiplayer_host(cx.gs) {
			let folder = civ3_io::vfs::current_directory();
			if folder.len() < 0x104 {
				path.assign(&folder);
			}
			path.append(literals::str_backslash.get());
			path.append(crate::net::source_literals::str_resynch_save.get());
			crate::net::mp_screens::pump(cx);
			civ3_game::save::save::save_game(&mut cx.rules(), path.view(), true, None);
			cx.gs.mp_object.resynching = 0;
			cx.ui.set_turn_waiting(true);
			cx.gs.mp_object.game_end_running = 1;
			crate::main::main_screen::frame_popup(cx, |cx, popup| {
				crate::net::popup_text::set_base_script_text(cx, popup, str_mp_resynch.get(), 0);
				Popup::show(cx, popup, 0, None);
			});
			cx.gs.quit_game = 1;
			cx.gs.back_to_menu = 1;
		} else {
			cx.gs.mp_object.game_end_running = 1;
			crate::main::main_screen::frame_popup(cx, |cx, popup| {
				crate::net::popup_text::set_base_script_text(
					cx,
					popup,
					str_mp_client_resynch.get(),
					0,
				);
				Popup::show(cx, popup, 0, None);
			});
			cx.gs.quit_game = 1;
			cx.gs.back_to_menu = 1;
		}
	}
	set_draw(cx, player, draw);
}

/// (0x00495a70, mp_poll) In a network game: the layer's receive, the
/// host's part (host_poll) and the messages (game_poll), then a step of the
/// message pump.
pub fn poll(cx: &mut UiCx<'_>) {
	if !is_multiplayer(cx.gs) {
		return;
	}
	crate::net::departures::departures_handle(cx);
	if is_multiplayer_host(cx.gs) {
		host_poll(cx);
	}
	game_poll(cx);
	crate::engine::window::message_pump::pump_messages_step(cx);
}

/// (0x00467d50, mp_host_poll) On the host, while the game runs: in a game
/// of kind 1, the next human player's turn begun (a turn's begin to its
/// machine) and past the last the step; in a game of kind 0, the step once
/// every machine's turn has ended.
pub fn host_poll(cx: &mut UiCx<'_>) {
	if !is_multiplayer_host(cx.gs) {
		return;
	}
	if game_type(cx) == 1 {
		let mut i = cx.ui.net.mp_players_state.turn_player;
		if cx.ui.net.mp_players_state.turn_begun == i || cx.gs.mp_object.running == 0 {
			return;
		}
		if i < 1 {
			i = 0;
		}
		while i <= 8 {
			let slot = slot_of(cx, i);
			if !human(cx, i) || !machine_at(cx, slot) || cx.gs.mp_object.step <= 0 {
				i += 1;
				continue;
			}
			// The turn's begin, due a step later than a message's: the step
			// after the next two (0x00467e29).
			let step = cx.gs.mp_object.step;
			let mut m = made::<TurnBeginMessage>(cx, MessageKind::turn_begin);
			m.player = i;
			m.head.due_step = (step + 3) as u32;
			let to = slot_of(cx, i);
			send_to(cx, to, &mut m);
			crate::net::senders::send_step_delay(cx, i);
			cx.ui.net.mp_players_state.turn_player = i;
			cx.ui.net.mp_players_state.turn_begun = i;
			break;
		}
		if i == 9 && cx.gs.mp_object.step > 0 {
			send_step_to_all(cx);
			cx.ui.net.mp_players_state.turn_player = 0;
		}
		return;
	}
	if game_type(cx) != 0 || cx.gs.mp_object.running == 0 {
		return;
	}
	let mut ended = 0;
	for k in 0..9 {
		if cx.ui.net.mp_players_state.turn_ended[k] != 0
			|| (cx.gs.mp_object.turn_done[k] != 0 && machine_count(cx) != 1 && k != 1)
		{
			ended += 1;
		}
	}
	if machine_count(cx) != ended {
		return;
	}
	send_step_to_all(cx);
	for k in 0..9 {
		cx.ui.net.mp_players_state.turn_ended[k] = 0;
		cx.gs.mp_object.turn_done[k] = 0;
	}
}

/// (0x00467f00, mp_host_go) A go received by the host: once every
/// machine's has come, the host's own go reply, the step started and its
/// interval weighed; then the animator's moves played.
pub fn host_go(cx: &mut UiCx<'_>) {
	civ3_core::process::debug_output(str_go_received.get());
	cx.ui.net.mp_players_state.gos += 1;
	if cx.ui.net.mp_players_state.gos == machine_count(cx) {
		let (step, player) = (cx.gs.mp_object.step, screen_player(cx));
		let mut m = made::<GoReplyMessage>(cx, MessageKind::go_reply);
		m.player = player;
		m.step = step;
		m.draw = cx.gs.game.random.draw(0x400) & 0xffff;
		send_message_to_all(cx, &mut m);
		cx.gs.mp_object.clock_started = civ3_core::timer::milliseconds();
		if cx.gs.mp_object.step < 2 {
			crate::net::senders::send_step(cx, 0);
		}
		if game_type(cx) == 2 {
			cx.gs.mp_object.queue.clear();
			send_world(cx);
		} else if cx.gs.mp_object.queue.head.is_some() {
			cx.gs.mp_object.queue.clear();
		}
		weigh_players(cx);
		cx.gs.mp_object.interval = interval_of(cx);
		let now = cx.gs.mp_object.step;
		cx.gs.mp_object.progress_to = now + 2 * step_interval(cx, 0);
		cx.gs.mp_object.step += 1;
	}
	play_moves(cx);
}

/// (0x00468080, mp_turn_end_received) A turn's end received: in a game of
/// kind 1 the next player's turn, in one of kind 0 the player's end marked
/// and its delay sent, unless a diplomacy is under way. The departures
/// call it with no message, in a game of kind 1 alone.
pub fn turn_end_received(cx: &mut UiCx<'_>, message: Option<&EndTurnMessage>) {
	if cx.gs.mp_object.paused != 0 {
		return;
	}
	if game_type(cx) == 1 {
		cx.ui.net.mp_players_state.turn_player += 1;
		return;
	}
	if game_type(cx) != 0 {
		return;
	}
	let player = message.map_or(0, |m| m.player);
	// The player's byte, past the nine where the original's index takes it;
	// the rewrite marks nothing past them.
	let Some(ended) = cx
		.ui
		.net
		.mp_players_state
		.turn_ended
		.get_mut(player as u32 as usize)
	else {
		return;
	};
	if *ended != 0 {
		return;
	}
	*ended = 1;
	// The original's tail jump to the delay's send, its argument the player.
	crate::net::senders::send_step_delay(cx, player);
}

/// (0x0046f6d0, mp_weigh_players) Once a step: the most units without
/// orders and the most cities of any player that has either.
pub fn weigh_players(cx: &mut UiCx<'_>) {
	let mp = &mut cx.gs.mp_object;
	if mp.weighed_step == mp.step {
		return;
	}
	mp.weighed_step = mp.step;
	let (mut units, mut cities) = ([0i32; 32], [0i32; 32]);
	for i in 0..=cx.gs.unit_list.last {
		if let Some(u) = civ3_game::state::find_unit(cx.gs, i) {
			let u = &cx.gs.units[u];
			if u.state == 0 {
				units[(u.owner as u32 & 31) as usize] += 1;
			}
		}
	}
	for i in 0..=cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, i) {
			cities[usize::from(cx.gs.cities[city].owner)] += 1;
		}
	}
	let (mut most_units, mut most_cities) = (0, 0);
	for p in 0..32 {
		if units[p] == 0 && cities[p] == 0 {
			continue;
		}
		if most_units < units[p] {
			most_units = units[p];
		}
		if most_cities < cities[p] {
			most_cities = cities[p];
		}
	}
	cx.gs.mp_object.most_idle_units = most_units;
	cx.gs.mp_object.most_cities = most_cities;
}

/// (0x0046f7b0, mp_step_interval) The steps' interval, -1 without the
/// setup's timer. Its argument is not read.
pub fn step_interval(cx: &mut UiCx<'_>, _unused: i32) -> i32 {
	if turn_timer(cx) == -1 {
		-1
	} else {
		cx.gs.mp_object.interval
	}
}

/// (0x0046f7f0, mp_send_world) In a Turnless game, the go's world: a step
/// sent where the held messages hold none, then every person's unit as
/// moved (where it has no orders) or as made, and every person's city.
pub fn send_world(cx: &mut UiCx<'_>) {
	let q = &mut cx.gs.mp_object.queue;
	q.cursor = q.head;
	let mut has_step = false;
	if q.current().is_some() {
		loop {
			if has_step {
				break;
			}
			if let Some(m) = q.current()
				&& save_load::<u32>(m, 0x04) == MessageKind::step as u32
			{
				has_step = true;
			}
			q.next_of_kind(MessageKind::step);
			if q.current().is_none() {
				break;
			}
		}
	}
	if !has_step {
		crate::net::senders::send_step(cx, 0);
	}
	for i in 0..=cx.gs.unit_list.last {
		let Some(u) = civ3_game::state::find_unit(cx.gs, i) else {
			continue;
		};
		// And not the unit of 0x0046f7d0, which holds none (it answers 0).
		let (owner, state) = (cx.gs.units[u].owner, cx.gs.units[u].state);
		if !human(cx, owner) {
			continue;
		}
		if state == 0 {
			crate::net::senders::send_unit_moved(cx, u, 0);
		} else {
			crate::net::senders::send_unit(cx, u, 0);
		}
	}
	for i in 0..=cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, i) {
			let (owner, id) = (cx.gs.cities[city].owner, cx.gs.cities[city].id);
			if human(cx, i32::from(owner)) {
				crate::net::senders::send_city(cx, id, 0);
			}
		}
	}
}

/// (0x0056af00, player_upgrade_all) Every unit of the player's of `type`
/// that can upgrade upgraded: session_received's, which the handler of
/// kind upgrade_all and the main screen's upgrade of all of a type call.
pub fn player_upgrade_all(cx: &mut UiCx<'_>, player: i32, r#type: i32) {
	crate::net::received::session_received::player_upgrade_all(cx, player, r#type);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn message_kinds() {
		for k in 1..=0x73u32 {
			match message_kind(k) {
				Some(kind) => assert_eq!(kind as u32, k),
				None => assert_eq!(k, 0x35),
			}
		}
		assert_eq!(message_kind(0), None);
		assert_eq!(message_kind(0x74), None);
		assert!(sent_kind_before_start(MessageKind::chat as u32));
		assert!(!sent_kind_before_start(MessageKind::hurry as u32));
		assert!(!sent_kind_before_start(0x35));
	}
}
