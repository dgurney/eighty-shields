//! The interface's part of the multiplayer object: the network object's
//! reset, which reads the setup screens, the layer and the network popup.

use civ3_game::net::civ3_peer::MpAbandons;
use civ3_game::unit::animation_queue as mp;

use crate::net::mp_setup;
use crate::net::resynch::clear_list;
use crate::net::senders::{game_type, setup_timer};
use crate::state::UiCx;

pub(super) fn reset_turn_status(cx: &mut UiCx<'_>) {
	cx.gs.mp_peer.turn_done.fill(0);
	if let Some(phone) = &mut cx.ui.phone {
		phone.players.awaiting_upkeep = false;
	}
}

/// (0x00468330, mp_reset) A new game's network object: its queue emptied,
/// its steps, latency, pauses, deals, replies and flags as a game starts with
/// them, and the network popup forgotten.
pub fn initialize(cx: &mut UiCx<'_>) {
	// The latency that a game starts from (Civ3Peer::turn_slice_ms's floor is 50
	// too), the end of the turn's step before any, the pauses a player has,
	// the elimination step's start and the turn timer's slow and fast.
	const START_LATENCY: i32 = 0x32;
	const NO_END_TURN_STEP: i32 = -2;
	const START_PAUSES: i32 = 3;
	const START_ELIMINATION_STEP: i32 = -100;
	const TIMER_SLOW: i32 = 0;
	const TIMER_FAST: i32 = 2;
	cx.gs.mp_peer.queue.clear_all();
	cx.ui.mp_popup = None;
	let peer = &mut cx.gs.mp_peer;
	peer.use_network_player_id = 1;
	peer.turn_begun = 0;
	peer.running = 0;
	peer.fought = 0;
	peer.online_rand_noise = 0;
	peer.turn_slice = 0;
	peer.turn_slice_ms = START_LATENCY;
	peer.progress_from = 0;
	peer.last_metering_slice = 0;
	peer.turn_slices_since_reset = 0;
	peer.deferred_popup = 0;
	peer.turn_player = 0;
	peer.most_idle_units = 0;
	peer.most_cities = 0;
	peer.weighed_step = 0;
	peer.clock = 0;
	peer.clock_started = 0;
	peer.end_turn_slice = NO_END_TURN_STEP;
	peer.pauses = [START_PAUSES; 4];
	peer.deferred_popup_checked = 0;
	peer.paused = 0;
	peer.resynching = 0;
	peer.un_vote_prompt_pending = 0;
	peer.game_type = mp_setup::SIMULTANEOUS_MOVES;
	peer.turn_timer = 0;
	peer.game_end_running = 0;
	peer.end_requested = 0;
	peer.elimination_slice = START_ELIMINATION_STEP;
	let deal = &mut peer.pending_deal;
	deal.open = 0;
	deal.message = -1;
	deal.arg = -1;
	deal.civ = -1;
	deal.no_audience = 0;
	deal.meeting = 0;
	deal.their_proposal = 0;
	peer.fighting = 0;
	peer.animating = 0;
	peer.waiting = 0;
	clear_list(&mut peer.pending_deal.our_offers);
	clear_list(&mut peer.pending_deal.their_offers);
	// The turn's time where the game starts from a saved game (0x0046848f),
	// else 0: the setup's base time and its times by the most cities and the
	// most units of a player (0x0046f670 counts them unless it has this
	// step, which the reset has just made it), twice that or three quarters
	// as the setup's timer is slow or fast, doubled, and halved for turnless play.
	let mut interval = 0i32;
	if cx.ui.net.mp_setup.game_kind == mp_setup::SAVED_GAME {
		let base = cx.gs.scenario.game_setup.mp_base_time;
		crate::net::poll::weigh_players(cx);
		let setup = &cx.gs.scenario.game_setup;
		let peer = &cx.gs.mp_peer;
		interval = (peer.most_cities as u32)
			.wrapping_mul(setup.mp_city_time as u32)
			.wrapping_add(base as u32)
			.wrapping_add((peer.most_idle_units as u32).wrapping_mul(setup.mp_unit_time as u32))
			as i32;
		if setup_timer(cx) == TIMER_SLOW {
			interval = (interval as u32).wrapping_mul(2) as i32;
		} else if setup_timer(cx) == TIMER_FAST {
			interval = ((interval / 4) as u32).wrapping_mul(3) as i32;
		}
		interval = (interval as u32).wrapping_mul(2) as i32;
		if game_type(cx) == mp_setup::TURNLESS {
			interval /= 2;
		}
	}
	let peer = &mut cx.gs.mp_peer;
	peer.turn_slices_between_faction_upkeep = interval;
	peer.we_have_not_accepted = 1;
	peer.they_have_not_accepted = 1;
	peer.in_audience = 0;
	// By the step modulo 100 and the player, as `checked_in`.
	const STEPS: usize = 100;
	const PLAYERS: usize = 9;
	for s in 0..STEPS {
		peer.draw_kept[s] = 0;
		for p in 0..PLAYERS {
			peer.checked_in[s * PLAYERS + p] = 0;
			peer.draws[s * PLAYERS + p] = -1;
			peer.checked_in_at[s * PLAYERS + p] = 0;
		}
	}
	// The bytes by tech and by city (globals::mp_tech_flags, mp_city_flags).
	cx.ui.net.mp_tech_flags = [0; 0x200];
	cx.gs.mp_peer.city_flags.fill(1);
	mp::reset_queues(cx.gs);
	reset_turn_status(cx);
	let peer = &mut cx.gs.mp_peer;
	for p in 0..PLAYERS {
		peer.meetings.asked[p] = 0;
		peer.meetings.kinds[p] = -1;
		peer.player_marks[p] = 1;
		peer.dropped[p] = 0;
	}
	for p in 0..peer.run_sent.len() {
		peer.audience_wait[p] = 0;
		peer.un_votes[p] = -1;
		peer.un_voted[p] = 0;
		peer.run_sent[p] = 0;
	}
	let abandons = &mut cx.ui.net.mp_abandons;
	for k in 0..MpAbandons::COUNT as usize {
		abandons.city[k] = -1;
		abandons.steps[k] = -1;
		abandons.player[k] = -1;
	}
	// The low byte of the meetings' tenth kind (0x0074af60 + 0x7a29c), which
	// the reset clears alone.
	let kinds = &mut cx.gs.mp_peer.meetings.kinds;
	kinds[9] = ((kinds[9] as u32) & !0xff) as i32;
}
