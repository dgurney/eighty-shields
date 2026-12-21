//! The network game's poll, what mp_poll does each time the game polls in
//! a network game, the host's part of it, and the per-step work on the
//! network object that the messages' kinds and the steps start.
//!
//! The messages these functions make are made where the original's frames
//! make them, and sent as their heads and bodies.

use civ3_base::FixedString;
use civ3_base::literals::source as literals;
use civ3_engine::regions::UiRect;
use civ3_game::interface::Interface;
use civ3_game::net::meetings::MeetingKind;
use civ3_game::net::message::{
	GUARANTEED, HEAD_SIZE, MessageKind, TO_ALL, TO_HOST, TO_SELF, sent_before_start,
};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::object_lifetimes::save_load;
use civ3_game::player::Leader;
use civ3_game::scenario::Scenario;
use civ3_game::state::{find_city, player};
use civ3_game::unit::Unit;

use crate::animator_state::ConsoleRender;
use crate::controls::FlatButton;
use crate::controls::window::window_show;
use crate::engine::form::{GraphicWindow, Window};
use crate::main_screen::{Console, GameInterface};
use crate::mp_waiting::LinkLossWindow;
use crate::net::messages::{FactionUpkeepMessage, Message};
use crate::net::mp_setup;
use crate::net::session_messages::{
	DialogMessage, DropPlayerMessage, EndTurnMessage, MeteringMessage, TurnBeginMessage,
	TurnDoneMessage,
};
use crate::popup::BasePopup;
use crate::state::UiCx;

const STR_GO_RECEIVED: &[u8] = b"Go received by host.\n";
const STR_MP_CLIENT_RESYNCH: &[u8] = b"MP_CLIENT_RESYNCH";
const STR_MP_RESYNCH: &[u8] = b"MP_RESYNCH";
const STR_MP_TURN_BEGIN: &[u8] = b"MP_TURN_BEGIN";

/// The players' side of the network game's steps
/// (`globals::host`, the 0x2c bytes before the network object):
/// on the host, the GO messages received in this step, and in a game of kind
/// 1 the player whose turn it is.
#[derive(Clone, Debug, Default, civ3_base::Fields)]
#[save(none)]
pub struct Civ3Host {
	/// 0x00, the gos received since the step began (0x00467f00)
	pub go_count: i32,
	/// 0x04, Civ3Host::Initialize writes [-1, -1, 0]. Neither multiplayer
	/// implementation uses these words after initialization.
	pub reserved: [i32; 3],
	/// 0x10, timeGetTime's as the host's start of the game sends its first
	/// step (0x00495292)
	pub started_at: u32,
	/// 0x14, in turn-based play, the player whose turn
	/// the host has begun (0x00467e54), and the one it began last
	/// (0x00467e57): the host's poll begins the next player's once the
	/// turn's end has moved the first on (0x00468093). Past the last
	/// player, the step's message sets it back to 0 (0x00467e87).
	pub turn_player: i32,
	/// 0x18
	pub turn_begun: i32,
	/// 0x1c, in simultaneous play, by player (0 to 8), whether its turn's end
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
	crate::net::message::make(cx, m.head(), kind, M::size(), 0, TO_ALL);
	m
}

/// The message sent to `to` with the flag that every sender passes.
pub(crate) fn send_to<M: Message>(cx: &mut UiCx<'_>, to: i32, m: &mut M) {
	let body = m.body();
	crate::net::layer_state::message_send(cx, to, m.head(), &body, GUARANTEED);
}

/// (Civ3Peer::send_message_to_all) The message sent to every player once
/// the game's first steps have run, or at once where its kind is one of the
/// session's: the test that every sender inlines after making its message
/// (`crate::net::senders`'s send_to_all), which the poll's own sends inline
/// as well.
pub fn send_message_to_all<M: Message>(cx: &mut UiCx<'_>, m: &mut M) {
	let kind = m.head().kind;
	if cx.gs.mp_peer.started() || sent_kind_before_start(kind) {
		send_to(cx, TO_ALL, m);
	}
}

/// Whether a head's kind is one that goes out before the game's first
/// steps (`net::sent_before_start`); a kind no sender makes, none.
pub(crate) fn sent_kind_before_start(kind: u32) -> bool {
	message_kind(kind).is_some_and(sent_before_start)
}

/// The kind of a head's word, where it is one.
pub(crate) fn message_kind(kind: u32) -> Option<MessageKind> {
	const KINDS: [MessageKind; 0x73] = {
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
			Go,
			TurnDone,
			BuildCity,
			FactionUpkeep,
			MoveUnit,
			UnitUpkeep,
			CityProduction,
			UnitAction,
			AiAction,
			EndTurn,
			TurnBegin,
			TechQueueChange,
			CityMinimapClicked,
			UnitActivate,
			GoTo,
			TaxChange,
			CityQueueChange,
			CityRename,
			ChangeOrder,
			HurryProduction,
			Metering,
			CitizenClick,
			Dialog,
			ContactCiv,
			DiplomacyResponse,
			DiploExit,
			AcceptTrade,
			TradeUpdate,
			NewDeal,
			EspionageMission,
			ConstructTo,
			Bombard,
			SaveGame,
			Revolution,
			NewGovernment,
			FixDisorder,
			RightClickCitizen,
			CityUpkeep,
			UpgradeAll,
			MobilizationLevel,
			StackMovement,
			StackRemove,
			ChangeGovernor,
			CursorAction,
			CursorAction,
			SetMemory,
			CancelPeace,
			DeclareWar,
			ReturnUnits,
			CreateUnit,
			Animation,
			WhoseTurn,
			KillUnit,
			AbandonCity,
			FortifyAll,
			WakeAll,
			RenameUnit,
			SetRallyPoint,
			ScrapImprovement,
			BombardDefend,
			NukeDetonate,
			CruiseCleanup,
			CruiseDetonate,
			Interception,
			AirAttack,
			BombingRun,
			Airdrop,
			RulesFile,
			ScenarioFile,
			AppendQueue,
			DiploAdjustMood,
			DeleteQueueAll,
			Ignored,
			Pause,
			BuildLastUnit,
			Resynch,
			CallDiploVote,
			CastDiploVote,
			WakeTransported,
			MoveAutomatedUnits,
			GovernorSettings,
			TurnSlices,
			SetResearching,
			MoveIgnoreBlitz,
			TechAchieved,
			EndDeals,
			EliminatePlayer,
			SetHistory,
			CompleteBombard,
			PalaceUpgrade,
			Promote,
			SetFlags,
			SpaceshipPopup,
			AddUnitBattle,
			StopDeal,
			DropPlayer,
			SetupReady,
			SetupRecords,
			EndOfGame,
			AcquireCity,
			UpdateFlags,
			Teleport,
			SaveQuery,
			SaveReply,
			SetContinentRallyPoint,
			LockedAlliancePeace,
			LoadTransport,
		]
	};
	// 0x35 has no kind: its place holds CursorAction again, which the
	// check below refuses.
	let k = KINDS.get((kind as usize).wrapping_sub(1))?;
	(*k as u32 == kind).then_some(*k)
}

// ---------------------------------------------------------------- the host's poll

/// The step's message (kind 0x0c, a head alone) to every player, made where
/// the host's poll makes it.
fn send_faction_upkeep_to_all(cx: &mut UiCx<'_>) {
	let mut message = made::<FactionUpkeepMessage>(cx, MessageKind::FactionUpkeep);
	message.head.size = HEAD_SIZE;
	send_to(cx, TO_ALL, &mut message);
}

/// The steps' interval of the rules' times (biq::ScenarioGameInfo's mp_base_time,
/// mp_unit_time and mp_city_time) for the most idle units and cities of a
/// player: doubled where the setup's timer is 0 and three quarters where
/// it is 2, then doubled again, and halved in a Turnless game (type 2).
fn interval_of(cx: &UiCx<'_>) -> i32 {
	let rules = &cx.gs.scenario.game_setup;
	let mp = &cx.gs.mp_peer;
	let mut v = rules.mp_base_time
		+ rules.mp_unit_time * mp.most_idle_units
		+ rules.mp_city_time * mp.most_cities;
	if turn_timer(cx) == 0 {
		v *= 2;
	} else if turn_timer(cx) == 2 {
		v = v / 4 * 3;
	}
	v *= 2;
	if game_type(cx) == mp_setup::TURNLESS {
		v /= 2;
	}
	v
}

/// The animator's moves played (0x00468051..0x0046806f): the units'
/// animations set, then the animator's end of its moves, its units
/// collected and run.
fn play_moves(cx: &mut UiCx<'_>) {
	civ3_game::engine::graphics::unit_art::init_unit_animations(&mut cx.rules());
	ConsoleRender::update_moving_units(cx);
	ConsoleRender::update_visible_units(cx);
	ConsoleRender::update_states(cx);
}

/// The step's end: its clock begins again, the step and the steps since
/// the reset move on, and its battles are to be fought.
fn end_step(cx: &mut UiCx<'_>) {
	let mp = &mut cx.gs.mp_peer;
	mp.turn_slice_started_at = civ3_core::timer::milliseconds();
	mp.turn_slice += 1;
	mp.turn_slices_since_reset += 1;
	mp.fought = 0;
}

/// The label of the wait dialog's button, "Drop Player".
const LABEL_DROP_PLAYER: u32 = 0x28;

fn paused(cx: &UiCx<'_>) -> bool {
	cx.gs.mp_peer.paused != 0
}

fn waiting(cx: &UiCx<'_>) -> bool {
	cx.gs.mp_peer.waiting != 0
}

fn game_ending(cx: &UiCx<'_>) -> bool {
	cx.gs.mp_peer.game_end_running != 0
}

/// The dialog that waits for a machine that has not replied (0x0047db00),
/// shown, and closed.
fn wait_dialog_shown(cx: &mut UiCx<'_>) -> bool {
	let dialog = cx.ui.link_loss_window.id;
	Window::shown(cx, dialog) != 0
}

fn close_wait_dialog(cx: &mut UiCx<'_>) {
	wait_dialog_close(cx);
}

/// This machine's go reply of the step, made where the poll makes its
/// messages and sent to every player as mp_send_to_all sends it (inlined).
fn send_turn_done(cx: &mut UiCx<'_>) {
	let (player, step) = (screen_player(cx), cx.gs.mp_peer.turn_slice);
	let mut message = made::<TurnDoneMessage>(cx, MessageKind::TurnDone);
	message.player = player;
	message.step = step;
	message.draw = cx.gs.game.random.draw(0x400) & 0xffff;
	send_message_to_all(cx, &mut message);
}

/// The turn's end of the screen player, to the host (0x00469328).
fn send_turn_end(cx: &mut UiCx<'_>) {
	cx.gs.mp_peer.turn_begun = 0;
	let player = screen_player(cx);
	let mut message = made::<EndTurnMessage>(cx, MessageKind::EndTurn);
	message.player = player;
	send_to(cx, TO_HOST, &mut message);
	cx.gs.mp_peer.end_turn_slice = cx.gs.mp_peer.turn_slice;
}

/// A client's go (kind 9): the game runs, its step's clock starts, its go
/// reply goes out, and the step begins as the host's (on_host_go) does.
fn client_go(cx: &mut UiCx<'_>) {
	let mp = &mut cx.gs.mp_peer;
	mp.running = 1;
	mp.go_at = civ3_core::timer::milliseconds();
	mp.turn_slice_started_at = civ3_core::timer::milliseconds();
	if !waiting(cx) {
		send_turn_done(cx);
	}
	cx.gs.mp_peer.clock_started = civ3_core::timer::milliseconds();
	if cx.gs.mp_peer.turn_slice < 2 {
		crate::net::senders::send_faction_upkeep(cx, 0);
	}
	if game_type(cx) == mp_setup::TURNLESS {
		cx.gs.mp_peer.queue.clear_all();
		send_world(cx);
	} else if cx.gs.mp_peer.queue.head.is_some() {
		cx.gs.mp_peer.queue.clear_all();
	}
	weigh_players(cx);
	let mut interval = interval_of(cx);
	cx.gs.mp_peer.turn_slices_between_faction_upkeep = interval;
	if turn_timer(cx) == -1 {
		interval = -1;
	}
	let mp = &mut cx.gs.mp_peer;
	mp.progress_to = mp.turn_slice + interval * 2;
	play_moves(cx);
	cx.gs.mp_peer.turn_slice += 1;
}

/// A go's reply (kind 10): the player's reply of its step marked with the
/// time it came, its draw checked against the step's, and on the host its
/// latency answered.
fn turn_done_received(cx: &mut UiCx<'_>, m: &TurnDoneMessage) {
	let at = (m.step % 100) * 9 + m.player;
	let now = civ3_core::timer::milliseconds();
	let mp = &mut cx.gs.mp_peer;
	reply_set(mp, at, 1);
	let at_time = m.player + (m.step % 100) * 9;
	reply_time_set(mp, at_time, now);
	if mp.resynching == 0 {
		check_draws(cx, m.step, m.draw, m.player);
	}
	if is_multiplayer_host(cx.gs) {
		send_metering(cx, m);
	}
}

/// The latency (kind 0x1d): its ms added to the steps' delay, kept within
/// 50 to 500 ms.
fn metering_received(cx: &mut UiCx<'_>, m: &MeteringMessage) {
	let mp = &mut cx.gs.mp_peer;
	let mut latency = mp.turn_slice_ms + m.ms;
	mp.turn_slice_ms = latency;
	if latency >= 500 {
		latency = 500;
	}
	mp.turn_slice_ms = latency;
	if latency <= 50 {
		latency = 50;
	}
	mp.turn_slice_ms = latency;
	mp.last_metering_slice = mp.turn_slice;
}

/// The turn's begin (kind 0x13): MP_TURN_BEGIN shown.
fn turn_begin_received(cx: &mut UiCx<'_>) {
	cx.gs.mp_peer.turn_begun = 1;
	let form = crate::popup::popup::popup_form(cx);
	let flags = cx.gs.game.preferences >> 15 & 0x4000;
	let script = cx.ui.script_path.view().to_vec();
	BasePopup::form_set_text(cx, form, &script, STR_MP_TURN_BEGIN, -1, None, flags, None);
	BasePopup::exec(cx, form, 0, None);
}

/// A slot joined (kind 0x68): the name of the record's player copied into
/// the setup's first free slot, with its id, and the layer's receive run;
/// then a shown wait dialog closed.
fn drop_player_received(cx: &mut UiCx<'_>, m: &DropPlayerMessage) {
	// A slot of the records that another machine's message names past
	// them is no machine's.
	let record = usize::try_from(m.slot)
		.ok()
		.and_then(|k| cx.ui.net.mp_player_record_base.get(k))
		.map(|record| (record.name, record.id));
	if let Some((name, id)) = record
		&& id != 0
	{
		for k in 0..crate::net::mp_setup::SLOTS {
			if cx.ui.net.mp_slot_words[0][k as usize] != 0 {
				continue;
			}
			crate::net::state::slot_name_set(&mut cx.ui.net, k, name.view());
			cx.ui.net.mp_slot_words[0][k as usize] = id;
			cx.ui.net.mp_slot_words[1][k as usize] = 1;
			break;
		}
		crate::net::departures::check_for_link_loss(cx);
	}
	if wait_dialog_shown(cx) {
		close_wait_dialog(cx);
	}
}

/// A latency of `ms` to `to`, or to every player as mp_send_to_all sends
/// it (inlined) where `to` is none.
fn send_metering_of(cx: &mut UiCx<'_>, ms: i32, to: Option<i32>) {
	let mut message = made::<MeteringMessage>(cx, MessageKind::Metering);
	message.ms = ms;
	message.reserved = -1;
	match to {
		Some(to) => send_to(cx, to, &mut message),
		None => send_message_to_all(cx, &mut message),
	}
}

// ---------------------------------------------------------------- the steps' replies

// The network object's arrays of the steps' replies, by the step modulo 100
// and the player (`(step % 100) * 9 + player`). The original indexes them
// with what the messages carry, which another machine's message can put
// past them; the rewrite reads nothing there and writes nothing.
fn reply_at(mp: &civ3_game::net::civ3_peer::Civ3Peer, at: i32) -> bool {
	usize::try_from(at)
		.ok()
		.and_then(|at| mp.checked_in.get(at))
		.is_some_and(|&replied| replied != 0)
}

fn reply_set(mp: &mut civ3_game::net::civ3_peer::Civ3Peer, at: i32, value: u8) {
	if let Some(slot) = usize::try_from(at)
		.ok()
		.and_then(|at| mp.checked_in.get_mut(at))
	{
		*slot = value;
	}
}

fn reply_time(mp: &civ3_game::net::civ3_peer::Civ3Peer, at: i32) -> u32 {
	usize::try_from(at)
		.ok()
		.and_then(|at| mp.checked_in_at.get(at))
		.copied()
		.unwrap_or(0)
}

fn reply_time_set(mp: &mut civ3_game::net::civ3_peer::Civ3Peer, at: i32, value: u32) {
	if let Some(slot) = usize::try_from(at)
		.ok()
		.and_then(|at| mp.checked_in_at.get_mut(at))
	{
		*slot = value;
	}
}

/// The step of this machine's latest go reply that has come, searching
/// back from five steps on through the hundred kept, or -1: the original
/// adds the step's hundreds to its index modulo 100 (0x0046ed1e), not
/// their steps.
fn latest_reply(cx: &UiCx<'_>) -> i32 {
	let mp = &cx.gs.mp_peer;
	let (step, player) = (mp.turn_slice, screen_player(cx));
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

/// (0x0046ec40, mp_send_metering) On the host, at a go reply: the steps'
/// delay of the machines evened out, by where the replying machine's step
/// is against this machine's latest reply; and the delay brought down by
/// 10 ms every eight steps while it is above its least.
pub fn send_metering(cx: &mut UiCx<'_>, reply: &TurnDoneMessage) {
	if reply.player != screen_player(cx) && latest_reply(cx) != -1 {
		let to = reply.player;
		if reply.step > latest_reply(cx) {
			// The other machine is ahead: it waits 10 ms more where the
			// steps' delay is at its least, else every machine 10 ms less
			// and it 20.
			if cx.gs.mp_peer.turn_slice_ms <= 50 {
				send_metering_of(cx, 10, Some(to));
			} else {
				send_metering_of(cx, -10, None);
				cx.gs.mp_peer.last_metering_slice = cx.gs.mp_peer.turn_slice;
				send_metering_of(cx, 20, Some(to));
			}
			cx.gs.mp_peer.last_metering_slice = cx.gs.mp_peer.turn_slice;
		} else if reply.step < latest_reply(cx) {
			// It is behind: every machine 10 ms less, this one 10 more.
			send_metering_of(cx, -10, None);
			send_metering_of(cx, 10, Some(TO_SELF));
			cx.gs.mp_peer.last_metering_slice = cx.gs.mp_peer.turn_slice;
		}
	}
	let mp = &cx.gs.mp_peer;
	if mp.turn_slice_ms > 50 && mp.turn_slice - mp.last_metering_slice > 8 {
		send_metering_of(cx, -10, None);
		cx.gs.mp_peer.last_metering_slice = cx.gs.mp_peer.turn_slice;
	}
}

/// (0x0046e8f0, mp_check_replies) Whether every machine's go reply of the
/// step before last has come; where a machine's has not for five seconds,
/// its player marked dropped and, past the game's first steps and unless
/// it is the screen player's, the wait dialog opened for it (or for every
/// one where more than one is missing).
pub fn check_replies(cx: &mut UiCx<'_>) -> bool {
	let id_of = |cx: &UiCx<'_>, k: i32| cx.ui.net.id_of(k);
	let before = (cx.gs.mp_peer.turn_slice + 98) % 100;
	let (mut missing, mut came) = (0, 0);
	for k in 1..=8 {
		if !reply_at(&cx.gs.mp_peer, before * 9 + k) && id_of(cx, k) != 0 {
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
		let step = cx.gs.mp_peer.turn_slice;
		if reply_at(&cx.gs.mp_peer, ((step + 98) % 100) * 9 + player) {
			cx.gs.mp_peer.dropped[slot as usize] = 0;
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
		if player_id == 0 || waiting(cx) || cx.gs.mp_peer.turn_slices_since_reset <= 4 {
			continue;
		}
		let silent = |cx: &UiCx<'_>| {
			let mp = &cx.gs.mp_peer;
			let at = player + ((mp.turn_slice + 97) % 100) * 9;
			civ3_core::timer::milliseconds().wrapping_sub(reply_time(mp, at))
		};
		if silent(cx) <= 5000 {
			continue;
		}
		// The player's byte of the dropped flags, which a player past them
		// does not have.
		if let Some(dropped) = cx.gs.mp_peer.dropped.get_mut(player as u32 as usize) {
			*dropped = 1;
		}
		if slot == screen_player(cx) {
			continue;
		}
		let mp = &cx.gs.mp_peer;
		if mp.turn_slice - mp.progress_from <= 2 && silent(cx) <= 60000 {
			continue;
		}
		let due = |cx: &UiCx<'_>| cx.gs.mp_peer.turn_slice - cx.gs.mp_peer.elimination_slice > 4;
		let dialog = cx.ui.link_loss_window.id;
		let dialog_player = |cx: &UiCx<'_>| cx.ui.windows.part::<LinkLossWindow>(dialog).player;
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

/// (0x0047db00, mp_wait_dialog_open) The wait dialog (`link_loss_window`) for
/// the player (-1 for every one), built (0x0047d940) and opened.
pub fn wait_dialog_open(cx: &mut UiCx<'_>, player: i32) {
	let dialog = cx.ui.link_loss_window.id;
	cx.ui.windows.part_mut::<LinkLossWindow>(dialog).player = player;
	wait_dialog_build(cx);
	window_show(cx, dialog, 0);
	crate::dispatch::set_modal(cx, dialog, 0, None, None);
}

/// (0x0047de70, mp_wait_dialog_close) The wait dialog's slots 0x08 and
/// 0x114.
pub fn wait_dialog_close(cx: &mut UiCx<'_>) {
	let dialog = cx.ui.link_loss_window.id;
	crate::dispatch::hide(cx, dialog);
	// The original's tail jump.
	crate::dispatch::release_modal(cx, dialog);
}

/// (0x0047d940, mp_wait_dialog_build) The wait dialog's window placed (50,
/// 500 to 350, 580 on the main screen), its button's pictures cut from the
/// Civilopedia's description box, and where it waits for one player its
/// Drop Player button made, centred above its bottom, and drawn; then its
/// time of opening.
pub fn wait_dialog_build(cx: &mut UiCx<'_>) {
	let dialog = cx.ui.link_loss_window.id;
	let mut rect = UiRect {
		left: 0x32,
		top: 0x1f4,
		right: 0x15e,
		bottom: 0x244,
	};
	cx.ui.windows.part_mut::<LinkLossWindow>(dialog).rect = rect;
	let main_screen = cx.ui.console.id;
	GraphicWindow::set_rect(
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
	let mut surface = civ3_engine::pcx::Buffer::new(cx);
	let path = Scenario::resolve(
		&mut cx.rules(),
		literals::STR_CIVILOPEDIA_DESCRIPTION_BOX,
		true,
	)
	.to_vec();
	surface.load_pcx(cx, &path, None, 0, 0x100, 1);
	// The button's three pictures, each 0x66 by 0x11 from x 1, a column of
	// 0x67 apart.
	let sprites = cx.ui.windows.part::<LinkLossWindow>(dialog).drop_sprites;
	let (mut k, mut x) = (0usize, 1);
	while x < 0x136 {
		let held = sprites[k].0;
		let mut sprite = std::mem::take(&mut cx.es.sprites[held]);
		sprite.extract_private_palette(cx.es, Some(&mut surface), x, 1, 0x66, 0x11, 1, 1);
		cx.es.sprites[held] = sprite;
		k += 1;
		x += 0x67;
	}
	surface.close(cx.es);
	surface.destruct(cx);
	if cx.ui.windows.part::<LinkLossWindow>(dialog).player != -1 {
		let text =
			civ3_game::state::labels::get(cx.gs, cx.es, LABEL_DROP_PLAYER).map(<[u8]>::to_vec);
		let normal = sprites[0].0;
		let (w, h) = (cx.es.sprites[normal].width, cx.es.sprites[normal].height);
		let drop = cx.ui.windows.part::<LinkLossWindow>(dialog).drop_button.id;
		FlatButton::create_button(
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
			cx.ui.windows.part_mut::<FlatButton>(drop).images[k] = Some(sprite.0);
		}
		let font = crate::controls::ui_styles::font_get(cx, 0xe, 0);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(drop)
			.surface
			.set_font(cx.es, font, None, None, None);
		crate::dispatch::redraw(cx, drop);
		crate::dispatch::hide(cx, drop);
	}
	let shown = cx.ui.windows.part_mut::<LinkLossWindow>(dialog);
	shown.seconds = 0;
	shown.started = civ3_core::timer::milliseconds();
}

// ---------------------------------------------------------------- the game's poll

/// (0x00468b70, Civ3Peer::DoPeerTasks) The game's poll in a network game: the
/// messages that came, each acted on at once (the session's kinds) or held
/// until its step; then the battles and the animations, the deferred
/// popup, the meetings and pending deal, the players' panel; then, once
/// every machine's reply of the step has come, the held messages due
/// handled and the step's battles fought; and the step ended where its
/// time has come, with this machine's go reply and, at the turn's last
/// step, its turn's end.
pub fn do_peer_tasks(cx: &mut UiCx<'_>) {
	if cx.gs.quit_game != 0 || cx.gs.mp_peer.resynching != 0 {
		return;
	}
	while let Some(packet) = crate::net::layer_state::message_next(cx, 0) {
		let kind: u32 = save_load(&packet, 0x04);
		// A turn completion from another machine closes the wait dialog
		// (mp_local_id, 0x0049a340's, inlined).
		let sender_id: u32 = save_load(&packet, 0x1c);
		if wait_dialog_shown(cx)
			&& kind == MessageKind::TurnDone as u32
			&& sender_id != cx.ui.net.mp_local_id
		{
			close_wait_dialog(cx);
		}
		match message_kind(kind) {
			Some(MessageKind::Go) => {
				if game_type(cx) == mp_setup::TURN_BASED {
					cx.gs.mp_peer.turn_player = 1;
				}
				if is_multiplayer_host(cx.gs) {
					on_host_go(cx);
				} else {
					client_go(cx);
				}
			}
			Some(MessageKind::TurnDone) => {
				turn_done_received(cx, &TurnDoneMessage::from_bytes(&packet))
			}
			Some(MessageKind::EndTurn) => {
				on_player_done(cx, Some(&EndTurnMessage::from_bytes(&packet)));
			}
			Some(MessageKind::TurnBegin) => turn_begin_received(cx),
			Some(MessageKind::Metering) => {
				metering_received(cx, &MeteringMessage::from_bytes(&packet))
			}
			Some(MessageKind::Dialog) => {
				let chat = DialogMessage::from_bytes(&packet);
				let gui = cx.ui.game_interface();
				GameInterface::add_chat(cx, gui, chat.text.view(), chat.player);
			}
			Some(MessageKind::ContactCiv) => {
				crate::net::received::session_received::contact_civ_received(
					cx,
					&crate::net::session_messages::ContactCivMessage::from_bytes(&packet),
				)
			}
			Some(MessageKind::DiplomacyResponse) => {
				crate::net::received::session_received::diplomacy_response_received(
					cx,
					&crate::net::session_messages::DiplomacyResponseMessage::from_bytes(&packet),
				)
			}
			Some(MessageKind::Ignored) => {}
			Some(MessageKind::Pause) => crate::net::received::session_received::pause_received(
				cx,
				&crate::net::session_messages::PauseMessage::from_bytes(&packet),
			),
			Some(MessageKind::Resynch) => {
				crate::net::resynch::apply_resynch(cx, &packet);
				cx.ui.set_turn_waiting(true);
			}
			Some(MessageKind::DropPlayer) => {
				drop_player_received(cx, &DropPlayerMessage::from_bytes(&packet));
			}
			_ => {
				// Only fixed-size commands wait for their turn. A new deal is
				// the largest. File transfers are handled immediately.
				if ((kind >= 9 && !paused(cx))
					|| kind == MessageKind::FactionUpkeep as u32
					|| kind == MessageKind::EliminatePlayer as u32)
					&& packet.len() <= crate::net::messages::NewDealMessage::size() as usize
					&& cx.gs.mp_peer.queue.nodes.len() < civ3_net::MAX_QUEUED_MESSAGES
				{
					// Stale commands can be discarded without executing.
					crate::net::layer::free_message(cx, &packet);
					cx.gs.mp_peer.queue.add(packet);
					continue;
				}
			}
		}
		if is_multiplayer(cx.gs) {
			crate::net::layer::free_message(cx, &packet);
		}
	}
	if game_ending(cx) || cx.gs.mp_peer.fighting != 0 {
		return;
	}
	crate::net::battles::do_animations(cx);
	if game_ending(cx) || cx.gs.mp_peer.animating != 0 {
		return;
	}
	crate::net::deferred_popup::check_for_ai_popups(cx);
	cx.gs.mp_peer.deferred_popup_checked = 0;
	if cx.gs.mp_peer.resynching != 0 {
		return;
	}
	if game_type(cx) != mp_setup::TURNLESS {
		hold_meetings(cx);
		do_ai_diplomacy(cx);
	}
	crate::phone::show_upkeep_notice(cx);
	let gui = cx.ui.game_interface();
	if cx.ui.windows.part::<GameInterface>(gui).open != 0 {
		GameInterface::draw_players_panel(cx, gui);
	}
	if paused(cx) {
		return;
	}
	if check_replies(cx) && !waiting(cx) {
		loop {
			let step = cx.gs.mp_peer.turn_slice as u32;
			let Some(m) = cx.gs.mp_peer.queue.get(step) else {
				break;
			};
			if !is_multiplayer(cx.gs) {
				continue;
			}
			crate::net::received::received::execute_command(cx, &m);
			if game_ending(cx) {
				return;
			}
		}
		if is_multiplayer(cx.gs) && cx.gs.mp_peer.fought == 0 {
			crate::net::battles::fight_attacks(cx, false);
		}
	}
	let running = |cx: &UiCx<'_>| cx.gs.mp_peer.running != 0;
	if !running(cx) || !is_multiplayer(cx.gs) || !running(cx) || waiting(cx) {
		return;
	}
	if !check_replies(cx) && cx.gs.mp_peer.turn_slices_since_reset >= 2 {
		return;
	}
	let mp = &cx.gs.mp_peer;
	let elapsed = civ3_core::timer::milliseconds().wrapping_sub(mp.turn_slice_started_at) as i32;
	if elapsed < mp.turn_slice_ms {
		return;
	}
	// The step 90 on, which comes round again: its draws and replies
	// cleared. Its index is the original's idiv's, below 0 for a step below
	// -90, which reaches before the arrays, where the rewrite writes
	// nothing.
	let mp = &mut cx.gs.mp_peer;
	let round = (mp.turn_slice + 90) % 100;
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
		send_turn_done(cx);
	}
	let mode = game_type(cx);
	// Send the turn end at the last step, only after the first turn and
	// at least three steps after the previous end.
	let may_end = |cx: &UiCx<'_>| {
		if cx.gs.game.turn == 0 || !is_multiplayer(cx.gs) {
			return false;
		}
		let mp = &cx.gs.mp_peer;
		if !(game_type(cx) != mp_setup::TURNLESS && mp.turn_begun != 0)
			&& game_type(cx) != mp_setup::SIMULTANEOUS_MOVES
		{
			return false;
		}
		!waiting(cx) && mp.turn_slice - mp.end_turn_slice > 2
	};
	let me = screen_player(cx);
	let mp = &cx.gs.mp_peer;
	if mode == mp_setup::TURN_BASED {
		if mp.turn_begun == 0
			|| mp.turn_player != me
			|| mp.turn_slice != mp.progress_to
			|| !may_end(cx)
		{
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
		if mode != mp_setup::SIMULTANEOUS_MOVES
			|| mp.turn_slice != mp.progress_to
			|| done
			|| !may_end(cx)
		{
			end_step(cx);
			return;
		}
		send_turn_end(cx);
	}
	if game_type(cx) == mp_setup::TURN_BASED {
		let screen = cx.ui.console.id;
		Console::set_active_unit(cx, screen, None, 0);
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
	for k in 1..=mp_player::MACHINES {
		let asked = cx.gs.mp_peer.meetings.asked[k as usize];
		if humans >> (player(cx.gs, k).id as u32 & 31) & 1 != 0 || asked == 0 {
			continue;
		}
		cx.gs.mp_peer.meetings.asked[k as usize] = 0;
		let me = screen_player(cx);
		match cx.gs.mp_peer.meetings.kinds[k as usize] {
			k_ if k_ == MeetingKind::Meeting as i32 => {
				Leader::ai_first_contact(&mut cx.rules(), k as i32, me, true)
			}
			k_ if k_ == MeetingKind::Threat as i32 => {
				Leader::ai_border_war(&mut cx.rules(), k as i32, me)
			}
			k_ if k_ == MeetingKind::Warning as i32 => {
				Leader::ai_border_warning(&mut cx.rules(), k as i32, me)
			}
			_ => {}
		}
		return;
	}
}

/// (0x0046eb30, mp_do_ai_diplomacy) The AI's deal that waits for this
/// machine's person shown on the diplomacy screen once the screens are
/// free, and the pending deal emptied.
pub fn do_ai_diplomacy(cx: &mut UiCx<'_>) {
	let mp = &cx.gs.mp_peer;
	if mp.deferred_popup & civ3_game::net::civ3_peer::Civ3Peer::DEFERRED_DIPLOMACY != 0 {
		return;
	}
	if mp.pending_deal.open == 0 || !crate::net::mp_screens::screens_free(cx, true, true) {
		return;
	}
	// The deal's lists lent to the screen, as the rules lend them.
	let deal = &mut cx.gs.mp_peer.pending_deal;
	let mut theirs = std::mem::take(&mut deal.their_offers);
	let mut ours = std::mem::take(&mut deal.our_offers);
	let (message, arg, civ) = (deal.message, deal.arg, deal.civ);
	let (no_audience, meeting, their_proposal) =
		(deal.no_audience, deal.meeting, deal.their_proposal);
	let (has_theirs, has_ours) = (theirs.head.is_some(), ours.head.is_some());
	let form = cx.ui.diplomacy_window.id;
	crate::diplomacy_form::DiplomacyWindow::start_diplomacy(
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
	let deal = &mut cx.gs.mp_peer.pending_deal;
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
			.and_then(|i| cx.gs.mp_peer.draws.get(i))
			.copied()
			.unwrap_or(-1)
	};
	let set_draw = |cx: &mut UiCx<'_>, k: i32, value: i32| {
		if let Some(slot) = usize::try_from(at * 9 + k)
			.ok()
			.and_then(|i| cx.gs.mp_peer.draws.get_mut(i))
		{
			*slot = value;
		}
	};
	let kept = usize::try_from(at)
		.ok()
		.and_then(|i| cx.gs.mp_peer.draw_kept.get(i))
		.copied();
	if kept == Some(0) {
		set_draw(cx, player, draw);
		cx.gs.mp_peer.draw_kept[at as usize] = 1;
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
		cx.gs.mp_peer.resynching = 1;
		if is_multiplayer_host(cx.gs) {
			let folder = civ3_io::vfs::current_directory();
			if folder.len() < 0x104 {
				path.assign(&folder);
			}
			path.append(literals::STR_BACKSLASH);
			path.append(crate::net::source_literals::STR_RESYNCH_SAVE);
			crate::net::mp_screens::pump(cx);
			civ3_game::save::save::save_game(&mut cx.rules(), path.view(), true, None);
			cx.gs.mp_peer.resynching = 0;
			cx.ui.set_turn_waiting(true);
			cx.gs.mp_peer.game_end_running = 1;
			crate::main::main_screen::frame_popup(cx, |cx, popup| {
				crate::net::popup_text::set_base_script_text(cx, popup, STR_MP_RESYNCH, 0);
				BasePopup::exec(cx, popup, 0, None);
			});
			cx.gs.quit_game = 1;
			cx.gs.back_to_menu = 1;
		} else {
			cx.gs.mp_peer.game_end_running = 1;
			crate::main::main_screen::frame_popup(cx, |cx, popup| {
				crate::net::popup_text::set_base_script_text(cx, popup, STR_MP_CLIENT_RESYNCH, 0);
				BasePopup::exec(cx, popup, 0, None);
			});
			cx.gs.quit_game = 1;
			cx.gs.back_to_menu = 1;
		}
	}
	set_draw(cx, player, draw);
}

/// (0x00495a70, mp_poll) In a network game: the layer's receive, the
/// host's part (do_host_tasks) and the messages (do_peer_tasks), then a step of the
/// message pump.
pub fn poll(cx: &mut UiCx<'_>) {
	if !is_multiplayer(cx.gs) {
		return;
	}
	crate::net::departures::check_for_link_loss(cx);
	if is_multiplayer_host(cx.gs) {
		do_host_tasks(cx);
	}
	do_peer_tasks(cx);
	crate::engine::window::message_pump::pump_messages_step(cx);
}

/// In turn-based play the host starts each human player's turn in order.
/// In simultaneous play it waits for every machine to finish before it
/// advances the step (Civ3Host::DoHostTasks, 0x00467d50).
pub fn do_host_tasks(cx: &mut UiCx<'_>) {
	if !is_multiplayer_host(cx.gs) {
		return;
	}
	if game_type(cx) == mp_setup::TURN_BASED {
		let mut i = cx.ui.net.host.turn_player;
		if cx.ui.net.host.turn_begun == i || cx.gs.mp_peer.running == 0 {
			return;
		}
		if i < 1 {
			i = 0;
		}
		while i <= 8 {
			let slot = slot_of(cx, i);
			if !human(cx, i) || !machine_at(cx, slot) || cx.gs.mp_peer.turn_slice <= 0 {
				i += 1;
				continue;
			}
			// The turn's begin, due a step later than a message's: the step
			// after the next two (0x00467e29).
			let step = cx.gs.mp_peer.turn_slice;
			let mut message = made::<TurnBeginMessage>(cx, MessageKind::TurnBegin);
			message.player = i;
			message.head.due_turn_slice = (step + 3) as u32;
			let to = slot_of(cx, i);
			send_to(cx, to, &mut message);
			crate::net::senders::send_whose_turn(cx, i);
			cx.ui.net.host.turn_player = i;
			cx.ui.net.host.turn_begun = i;
			break;
		}
		if i == 9 && cx.gs.mp_peer.turn_slice > 0 {
			send_faction_upkeep_to_all(cx);
			cx.ui.net.host.turn_player = 0;
		}
		return;
	}
	if game_type(cx) != mp_setup::SIMULTANEOUS_MOVES || cx.gs.mp_peer.running == 0 {
		return;
	}
	let mut ended = 0;
	for k in 0..9 {
		if cx.ui.net.host.turn_ended[k] != 0
			|| (cx.gs.mp_peer.turn_done[k] != 0 && machine_count(cx) != 1 && k != 1)
		{
			ended += 1;
		}
	}
	if machine_count(cx) != ended {
		return;
	}
	send_faction_upkeep_to_all(cx);
	// The host clears the acknowledgements as it sends upkeep. The
	// next turn cannot be played until that message takes effect.
	if let Some(phone) = &mut cx.ui.phone {
		phone.players.awaiting_upkeep = true;
	}
	for k in 0..9 {
		cx.ui.net.host.turn_ended[k] = 0;
		cx.gs.mp_peer.turn_done[k] = 0;
	}
}

/// (0x00467f00, Civ3Host::on_NM_GO) A go received by the host: once every
/// machine's has come, the host's own go reply, the step started and its
/// interval weighed; then the animator's moves played.
pub fn on_host_go(cx: &mut UiCx<'_>) {
	civ3_core::process::debug_output(STR_GO_RECEIVED);
	cx.ui.net.host.go_count += 1;
	if cx.ui.net.host.go_count == machine_count(cx) {
		let (step, player) = (cx.gs.mp_peer.turn_slice, screen_player(cx));
		let mut message = made::<TurnDoneMessage>(cx, MessageKind::TurnDone);
		message.player = player;
		message.step = step;
		message.draw = cx.gs.game.random.draw(0x400) & 0xffff;
		send_message_to_all(cx, &mut message);
		cx.gs.mp_peer.clock_started = civ3_core::timer::milliseconds();
		if cx.gs.mp_peer.turn_slice < 2 {
			crate::net::senders::send_faction_upkeep(cx, 0);
		}
		if game_type(cx) == mp_setup::TURNLESS {
			cx.gs.mp_peer.queue.clear_all();
			send_world(cx);
		} else if cx.gs.mp_peer.queue.head.is_some() {
			cx.gs.mp_peer.queue.clear_all();
		}
		weigh_players(cx);
		cx.gs.mp_peer.turn_slices_between_faction_upkeep = interval_of(cx);
		let now = cx.gs.mp_peer.turn_slice;
		cx.gs.mp_peer.progress_to = now + 2 * turn_slices_between_faction_upkeep(cx);
		cx.gs.mp_peer.turn_slice += 1;
	}
	play_moves(cx);
}

/// A turn end advances to the next player in turn-based play, including
/// when a player departs without a message. Simultaneous play records
/// who finished and sends the delay unless diplomacy is in progress
/// (Civ3Host::on_NM_PLAYER_DONE, 0x00468080).
pub fn on_player_done(cx: &mut UiCx<'_>, message: Option<&EndTurnMessage>) {
	if cx.gs.mp_peer.paused != 0 {
		return;
	}
	if game_type(cx) == mp_setup::TURN_BASED {
		if message.is_some_and(|m| m.player != cx.ui.net.host.turn_player) {
			return;
		}
		cx.ui.net.host.turn_player += 1;
		return;
	}
	if game_type(cx) != mp_setup::SIMULTANEOUS_MOVES {
		return;
	}
	let player = message.map_or(0, |m| m.player);
	// The player's byte, past the nine where the original's index takes it;
	// the rewrite marks nothing past them.
	let Some(ended) = cx.ui.net.host.turn_ended.get_mut(player as u32 as usize) else {
		return;
	};
	if *ended != 0 {
		return;
	}
	*ended = 1;
	// The original's tail jump to the delay's send, its argument the player.
	crate::net::senders::send_whose_turn(cx, player);
}

/// (0x0046f6d0, mp_weigh_players) Once a step: the most units without
/// orders and the most cities of any player that has either.
pub fn weigh_players(cx: &mut UiCx<'_>) {
	let mp = &mut cx.gs.mp_peer;
	if mp.weighed_step == mp.turn_slice {
		return;
	}
	mp.weighed_step = mp.turn_slice;
	let (mut units, mut cities) = ([0i32; 32], [0i32; 32]);
	for i in 0..=cx.gs.unit_list.last {
		if let Some(unit) = civ3_game::state::find_unit(cx.gs, i) {
			let unit = &cx.gs.units[unit];
			if unit.orders == Unit::NO_ORDERS {
				units[(unit.owner as u32 & 31) as usize] += 1;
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
	cx.gs.mp_peer.most_idle_units = most_units;
	cx.gs.mp_peer.most_cities = most_cities;
}

/// (0x0046f7b0, mp_turn_slices_between_faction_upkeep) The steps' interval, -1 without the
/// setup's timer. Its argument is not read.
pub fn turn_slices_between_faction_upkeep(cx: &mut UiCx<'_>) -> i32 {
	if turn_timer(cx) == -1 {
		-1
	} else {
		cx.gs.mp_peer.turn_slices_between_faction_upkeep
	}
}

/// (0x0046f7f0, mp_send_world) In a Turnless game, the go's world: a step
/// sent where the held messages hold none, then every person's unit as
/// moved (where it has no orders) or as made, and every person's city.
pub fn send_world(cx: &mut UiCx<'_>) {
	let q = &mut cx.gs.mp_peer.queue;
	q.cursor = q.head;
	let mut has_step = false;
	if q.peek().is_some() {
		loop {
			if has_step {
				break;
			}
			if let Some(m) = q.peek()
				&& save_load::<u32>(m, 0x04) == MessageKind::FactionUpkeep as u32
			{
				has_step = true;
			}
			q.search(MessageKind::FactionUpkeep);
			if q.peek().is_none() {
				break;
			}
		}
	}
	if !has_step {
		crate::net::senders::send_faction_upkeep(cx, 0);
	}
	for i in 0..=cx.gs.unit_list.last {
		let Some(unit) = civ3_game::state::find_unit(cx.gs, i) else {
			continue;
		};
		// And not the unit of 0x0046f7d0, which holds none (it answers 0).
		let (owner, orders) = (cx.gs.units[unit].owner, cx.gs.units[unit].orders);
		if !human(cx, owner) {
			continue;
		}
		if orders == Unit::NO_ORDERS {
			crate::net::senders::send_unit_upkeep(cx, unit, 0);
		} else {
			crate::net::senders::send_ai_action(cx, unit, 0);
		}
	}
	for i in 0..=cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, i) {
			let (owner, id) = (cx.gs.cities[city].owner, cx.gs.cities[city].id);
			if human(cx, i32::from(owner)) {
				crate::net::senders::send_city_upkeep(cx, id);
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
		assert!(sent_kind_before_start(MessageKind::Dialog as u32));
		assert!(!sent_kind_before_start(MessageKind::HurryProduction as u32));
		assert!(!sent_kind_before_start(0x35));
	}
}
