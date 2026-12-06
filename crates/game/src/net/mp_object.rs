//! The multiplayer object's data and life: the multiplayer state that the
//! senders and the session poll (0x00468b70) read, a record of network
//! saves ("PEER"). Its senders, handlers, battles and screens are the
//! network game's, in the interface's crate; the rules reach those they
//! call through `Network`.

use civ3_base::layout::SavedRange;
use civ3_base::{Fields, fourcc, saved, vtable};

use crate::animation_queue::Queues;
use crate::engine::dataio::{self, DataIOBase};
use crate::game_statics::{Destroyer, at_exit};
use crate::list_classes::unit_ids_vtable;
use crate::net::meetings::{MpMeetings, MpPendingDeal};
use crate::net::net_queue::NetQueue;
use crate::object_lifetimes::{destruct_dataio, global_place, set_block_at};
use crate::player::{TripleList, TripleNode};
use crate::state::Array;
use crate::state::Cx;
use crate::state::GameState;
use crate::unit_id_list::{UnitIdList, UnitIdNode};

/// The multiplayer object (its PEER record), as the key of its `DataIO`
/// slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheMpObject;

/// Its block is the steps' fields, 0x20 to 0x37 (the constructor,
/// 0x00468100). Declared in its layout's order.
#[derive(Default, Fields)]
pub struct MpObject {
	/// 0x00, "PEER"
	pub io: DataIOBase,
	/// 0x1c, whether mp_local_player_slot (0x00495ab0) finds this machine's
	/// player by its DirectPlay id among the players' records rather than
	/// taking the screen player [what: who sets it; mp_setup_screen clears
	/// it, 0x00494f22]
	pub unknown_1c: u8,
	/// 0x20, the game's step, which the poll moves on by one at the end of
	/// each (0x00469436) and a client at the host's go (0x00468b70, kind 9);
	/// a message is handled from the step its head names, two after its
	/// sender's (0x0046f640, MessageHead::make). The players' panel's bar
	/// shows it between `progress_from` and `progress_to`
	/// (MainGui::draw_players_panel).
	#[save(at = 0x20)]
	pub step: i32,
	/// 0x24, the game's clock in ms, which the panel adds the time since
	/// `clock_started` to as it draws.
	#[save(at = 0x24)]
	pub clock: i32,
	/// 0x28, the network game's type, which the setup copies to
	/// `mp_game_type` (0x004856df..0x004856ea, 0x00486722) and a load turns
	/// from 2 to 0 (0x004695d0); the constructor sets it to -1, and the
	/// reset and the resynchronisation's reset (mp_restart) clear it.
	#[save(at = 0x28)]
	pub game_type: i32,
	/// 0x2c, copied to and from the setup's turn timer (mp_setup_run)
	#[save(at = 0x2c)]
	pub turn_timer: i32,
	/// 0x30
	#[save(at = 0x30)]
	pub progress_from: i32,
	/// 0x34
	#[save(at = 0x34)]
	pub progress_to: i32,
	/// 0x38, set on a client by the host's go (0x00468d67, kind 9), and 0 in
	/// the static object: whether the game runs, which the game popups' poll
	/// tests to poll the game's messages rather than the setup's.
	pub running: u8,
	/// 0x39, set by the turn's begin (0x004690ac, kind 0x13) and cleared
	/// where the step sends the turn's end to the host (0x0046932e,
	/// 0x004693d9); the panel marks the screen player's row in a game of
	/// kind 1 while it is set.
	pub turn_begun: u8,
	/// 0x3a, whether this step's battles have been fought (mp_fight sets
	/// it, the step's end clears it, 0x0046943f): the poll fights them once a
	/// step (0x00469142).
	pub fought: u8,
	/// 0x3b, by the step modulo 100 and the player (`(step % 100) * 9 +
	/// player`): whether the player's go reply (kind 10) of that step has
	/// come, which the poll marks (0x00468f0c) and clears (0x00469200), and
	/// timeGetTime's when it came (0x00468f2f).
	pub go_replied: Array<u8, 900>,
	/// 0x3bf, by the step modulo 100: whether a go reply's draw of the step
	/// has been kept (0x0046f020), which the step clears for the step 90 on
	/// (0x004691cc).
	pub draw_kept: Array<u8, 100>,
	/// 0x423, set while the diplomacy screen is open for an audience that
	/// this machine's person asked for or granted (0x004779f1, 0x00477aa5),
	/// and cleared where the asked refused (0x00477c46) [what: who reads it].
	pub in_audience: u8,
	/// 0x424, by player (1 to 8): the panel writes its name in red [guess:
	/// dropped from the game]
	pub dropped: [u8; 9],
	/// 0x430
	pub go_replied_at: Array<u32, 900>,
	/// 0x1240, by the step modulo 100 and the player, as go_replied: the
	/// draw of the player's go reply of the step, -1 for none (0x004691e7),
	/// which the replies of the step are checked against (0x0046f020).
	pub draws: Array<i32, 900>,
	/// 0x2050, timeGetTime's at the host's go on a client (0x00468d6d)
	pub go_at: u32,
	/// 0x2054, when the step began (0x00468d75 at the go, 0x00469428 at the
	/// step's end), from which a message's head takes its time (0x0046f650).
	pub step_began: u32,
	/// 0x2058, the ms that the latency messages (kind 0x1d) add up, kept
	/// within 50 to 500 (0x0046901a..0x00469049) [guess: the steps' delay]
	pub latency: i32,
	/// 0x205c, the step of the last
	pub latency_step: i32,
	/// 0x2060, the steps since the game's reset: cleared by mp_reset
	/// (0x00468330) and 0x00468690, and counted with `step` at each step's
	/// end (0x00469439).
	pub steps_since_reset: i32,
	/// 0x2064, the popup that waits for the screens to be free
	/// (`mp_deferred_popup`): its kind's bit, which mp_show_deferred_popup
	/// shows and clears
	pub deferred_popup: u32,
	/// 0x2068, four dwords of what it shows, by kind
	pub deferred_args: [i32; 4],
	/// 0x2078, timeGetTime's when the clock last ran on, or 0 while it
	/// stands
	pub clock_started: u32,
	/// 0x207c, `mp_turn_player`
	pub turn_player: i32,
	/// 0x2080, the most units without orders and the most cities that any
	/// player has, which mp_weigh_players counts once a step (`weighed_step`)
	/// and the go weighs with the rules' times of a unit and a city
	/// (biq::GameSetup's mp_unit_time and mp_city_time) into `interval`
	/// (0x00468e63..0x00468eb1).
	pub most_idle_units: i32,
	/// 0x2084
	pub most_cities: i32,
	/// 0x2088
	pub weighed_step: i32,
	/// 0x208c, the pauses left, by a player's era (Player::era, 0x00474f7e),
	/// which a pause takes one of where more than one person plays
	/// (mp_send_pause, 0x00474fc7), and which mp_reset sets to 3 each
	/// (0x004683ae..0x004683c3) [guess: by the era is how the original
	/// indexes a count of each player's].
	pub pauses: [i32; 4],
	/// 0x209c, by player: the turns before the player may ask this
	/// machine's person for an audience again, which the person's refusal
	/// for twenty turns sets (0x004778f6); while it is not 0 the audience is
	/// refused at once (0x004777db) [what: who counts it down].
	pub audience_wait: [i32; 32],
	/// 0x211c, in steps [guess]; the go reads it as -1 where the setup's
	/// 0x009905c4 is -1 (0x0046f7b0)
	pub interval: i32,
	/// 0x2120, the step at which a check_elimination message last came for a
	/// player in the game (0x00479cf6); the wait dialog opens only five
	/// steps past it (0x0046eaab).
	pub elimination_step: i32,
	/// 0x2124, the step at which the step last sent the turn's end to the
	/// host (0x00469358, 0x00469403)
	pub end_turn_step: i32,
	/// 0x2128, set as the poll's deferred popup's turn comes, once the
	/// screens are free (mp_show_deferred_popup, 0x0046cf92), whether one
	/// waits or not, so that it comes once a poll; the poll clears it after
	/// (0x00468c63).
	pub unknown_2128: u8,
	/// 0x2129, `mp_turn_done`, by player: 0 from the reset
	pub turn_done: [u8; 9],
	/// 0x2132, `mp_player_marks`, by player: 1 from the reset
	pub player_marks: [u8; 9],
	/// 0x213b, `online_rand_noise`
	pub online_rand_noise: u8,
	/// 0x213d, whether the game is paused (`mp_paused`): the pause's message
	/// toggles it (0x00478e71).
	#[layout(offset = 0x213d)]
	pub paused: u8,
	/// 0x213e, while a resynchronisation by saved game runs (0x0046f020):
	/// the poll takes no message (0x00468b86).
	pub resynching: u8,
	/// 0x213f, cleared by mp_restart [what: not known]
	pub unknown_213f: u8,
	/// 0x2140, `game_end_running`
	pub game_end_running: u8,
	/// 0x2141, by player: whether the run of its unit orders has been asked
	/// of the others since the reset (mp_run_game, 0x004696f6), which
	/// mp_reset clears.
	pub run_sent: [u8; 32],
	/// 0x2164, a byte by pair of tiles of the map (half its width by its
	/// height), which mp_fight clears and marks where a battle of its
	/// queue's has been fought this round, so that only one battle a tile is
	/// fought (0x00469bc7); the game's start makes it anew (mp_setup_screen,
	/// 0x00495121..0x0049514b).
	#[hash(presence)]
	pub battle_tiles: Option<Vec<u8>>,
	/// 0x2168, while the poll's battles (mp_fight) run, which the poll does
	/// not start again meanwhile (0x00468c25)
	pub fighting: u8,
	/// 0x2169, while its animations (0x0046bf10) run (0x00468c48)
	pub animating: u8,
	/// 0x216a, whether this machine waits for the others (`mp_waiting`),
	/// which keeps it from ending its turn (mp_send_end_turn, 0x0047171b).
	pub waiting: u8,
	/// 0x216b, set by the first request_end message, whose handler runs the
	/// victory check once for it (0x0047a51c).
	pub end_requested: u8,
	/// 0x216c, the messages held until their step; a client's go clears it
	/// where it holds any (0x00468e41).
	pub queue: NetQueue,
	/// 0x2190, the units whose attacks the other players' messages have
	/// queued (`mp_attacks`), which mp_fight fights.
	pub attacks: UnitIdList,
	/// 0x21a0, `mp_we_have_not_accepted`
	pub we_have_not_accepted: i32,
	/// 0x21a4, `mp_they_have_not_accepted`
	pub they_have_not_accepted: i32,
	/// 0x21a8, a network game's election of the United Nations: by player,
	/// its vote (a candidate, or 0 to abstain; -1 from mp_restart), which the
	/// un_vote messages give (0x004793ec)
	pub un_votes: [i32; 32],
	/// 0x2228, and whether it has come (cleared by mp_restart, 0x004793f6)
	pub un_voted: [u8; 32],
	/// 0x2248, the candidates, which the un_election message gives
	/// (0x004790a9)
	pub un_candidates: [u8; 32],
	/// 0x2268, `mp_animation_queues`
	pub animation_queues: Queues,
	/// 0x7a26c, `mp_meetings`
	pub meetings: MpMeetings,
	/// 0x7a3a0, `mp_pending_deal`
	#[layout(offset = 0x7a3a0)]
	pub pending_deal: MpPendingDeal,
	/// 0x7bdd4, `mp_city_flags`: the bytes by city of a capture on the host
	#[layout(offset = 0x7bdd4)]
	pub city_flags: Array<u8, 0x200>,
}

impl MpObject {
	/// Its parts far past its layout's, which the globals name too: what the
	/// start of an AI's turn leaves for this machine's person (`mp_meetings`,
	/// `mp_pending_deal`) and the bytes by city of a capture on the host
	/// (`mp_city_flags`).
	pub const meetings_at: u32 = 0x7a26c;
	pub const pending_deal_at: u32 = 0x7a3a0;
	pub const city_flags_at: u32 = 0x7bdd4;

	/// Whether the game's first steps have run since its reset, after which
	/// every kind of message goes out; before them only the session's kinds
	/// do (net::sent_before_start). Every sender tests `steps_since_reset >
	/// 2` (mp_send_hurry's at 0x004722c7).
	pub const start_steps: i32 = 2;
	/// The kinds of deferred_popup that keep an AI's pending deal from
	/// opening the diplomacy screen (0x0046eb3a) [what: which popup].
	pub const deferred_400: u32 = 0x400;

	pub fn started(&self) -> bool {
		self.steps_since_reset > Self::start_steps
	}
}

/// Its record's block, the steps' fields (0x20 to 0x37).
pub const mp_object_block: SavedRange = saved!(MpObject, "step", "progress_to");

/// A list's nodes deleted by their vtable's slot 0 (the scalar deleting
/// destructor, with 1), each one's next read first, and the list emptied,
/// as the destructor and the reset inline it.
fn empty_list(list: &mut TripleList) {
	let mut node = list.head;
	while let Some(item) = node {
		let next = list.nodes[item].next;
		TripleNode::delete_with(&mut list.nodes, item, 1);
		node = next;
	}
	list.head = None;
	list.tail = None;
	list.count = 0;
}

fn empty_unit_ids(list: &mut UnitIdList) {
	let mut node = list.first;
	while let Some(item) = node {
		let next = list.nodes[item].next;
		UnitIdNode::delete_with(&mut list.nodes, item, 1);
		node = next;
	}
	list.first = None;
	list.last = None;
	list.count = 0;
}

impl MpObject {
	/// (0x00468100, mp_object_construct) The DataIO "PEER" with the steps'
	/// fields as its block (0x20 to 0x37), the held messages' list, the
	/// attacks' and the pending deal's lists empty, the clock's fields clear
	/// but 0x2c, -1, and no block at 0x2164.
	pub fn new() -> Self {
		let mut m = MpObject {
			io: DataIOBase::new(),
			queue: NetQueue::new(),
			..MpObject::default()
		};
		m.attacks.vtable = unit_ids_vtable;
		m.pending_deal.our_offers = TripleList::new();
		m.pending_deal.their_offers = TripleList::new();
		m.io.vtable = vtable!(mp_object_vtable);

		let attacks = &mut m.attacks;
		attacks.first = None;
		attacks.last = None;
		attacks.count = 0;
		for list in [
			&mut m.pending_deal.our_offers,
			&mut m.pending_deal.their_offers,
		] {
			list.head = None;
			list.tail = None;
			list.count = 0;
		}
		m.step = 0;
		m.clock = 0;
		m.game_type = 0;
		m.turn_timer = -1;
		m.progress_from = 0;
		m.progress_to = 0;
		m.io.fourcc = fourcc(b"PEER");
		set_block_at(
			&mut m.io,
			global_place(civ3_base::symbols::globals::mp_object),
			&mp_object_block,
		);
		m.battle_tiles = None;
		m
	}

	/// (0x00468210, mp_object_destruct) The block at 0x2164 freed, the pending
	/// deal's and the attacks' lists' nodes deleted, the held messages' list's
	/// end and the DataIO's.
	pub fn destruct(&mut self) {
		if self.battle_tiles.is_some() {
			self.battle_tiles = None;
		}
		empty_list(&mut self.pending_deal.their_offers);
		empty_list(&mut self.pending_deal.our_offers);
		empty_unit_ids(&mut self.attacks);
		self.pending_deal.their_offers.destruct();
		self.pending_deal.our_offers.destruct();
		destruct_dataio(&mut self.queue.io);
		destruct_dataio(&mut self.io);
	}

	/// (0x004681f0, mp_object_delete) The destructor, then the object freed
	/// where bit 0 of `flags` says so; the vtable's slot 0. The object is a
	/// global, freed with the game.
	pub fn delete_object(&mut self, flags: u32) {
		self.destruct();
	}

	/// (0x004695d0, mp_object_read) The record read as DataIO's read reads it,
	/// with a game of type 2 turned to type 0; its result is the read's. The
	/// original's slot passes the record's bytes on as a file's pointer, which
	/// this reads as the record they are.
	pub fn read_file(cx: &mut Cx<'_>, bytes: &[u8]) -> i32 {
		// Reading a Turnless game (type 2) restores it as Simultaneous (type 0).
		const unkept_type: i32 = 2;
		let result = dataio::read(&mut TheMpObject, cx, bytes) as i32;
		if cx.gs.mp_object.game_type == unkept_type {
			cx.gs.mp_object.game_type = 0;
		}
		result
	}
}

/// (0x004680d0, mp_object_init) The static object's construction, with its
/// end (mp_object_end) given atexit; returns atexit's result.
pub fn init(gs: &mut GameState) -> i32 {
	*gs.mp_object = MpObject::new();
	at_exit(gs, Destroyer::mp_object_end) as i32
}

/// (0x004680f0, mp_object_end) The static object's destructor.
pub fn end(gs: &mut GameState) {
	gs.mp_object.destruct();
}

/// The cities whose abandonment the abandon_city messages ask (the global
/// mp_abandons, the network object's from 0x7a3d4, which the network
/// game's state keeps): a city's id or -1, the steps left before the turn's
/// step abandons it (0x00476330), and the player that asked.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MpAbandons {
	pub city: [i32; 0x200],
	/// 0x0800
	pub steps: [i32; 0x200],
	/// 0x1000
	pub player: [i32; 0x200],
}

impl MpAbandons {
	pub const count: u32 = 0x200;
}

impl Default for MpAbandons {
	fn default() -> Self {
		Self {
			city: [0; 0x200],
			steps: [0; 0x200],
			player: [0; 0x200],
		}
	}
}

#[cfg(test)]
mod abandons_tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(civ3_base::original_offset!(MpAbandons, "steps"), 0x800);
		assert_eq!(MpAbandons::LAYOUT.size, 0x1800);
	}
}
