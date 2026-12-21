//! A resynchronisation's saved game (`net::session`): the network object
//! reset for it, and its load, which keeps this machine's rules, screen
//! player and preferences.

use civ3_base::crt::streams::{fclose, fopen, fwrite};
use civ3_base::literals::source::STR_WB;
use civ3_game::animation_queue::Queues;
use civ3_game::player::{OfferList, OfferNode};

use crate::main_screen::Console;
use crate::map_view::MiniMap;
use crate::net::message::read_head;
use crate::net::mp_setup;
use crate::net::setup_messages::ResynchMessage;
use crate::net::source_literals::STR_RESYNCH_SAVE;
use crate::net::transfers::{file_bytes, scenario_load_temp, scenario_write_temp};
use crate::state::UiCx;

const STR_TEMP_RULES_RESYNCH: &[u8] = b"TempRulesResynch.sav";

/// The network game's queues of animations and of moves
/// (`civ3_game::unit::animation_queue`), in the original's order, all but
/// the actions' other units: each array's bytes 0, or 0xff for -1.
fn clear_queues(queues: &mut Queues) {
	queues.started.fill(0);
	queues.unit.fill(-1);
	queues.kind.fill(0);
	queues.player.fill(-1);
	queues.played.fill(0);
	queues.reset_or_interceptor_won.fill(0);
	queues.action.fill(-1);
	queues.by.fill(-1);
	queues.facing.fill(-1);
	queues.auto_bombard.fill(0);
	queues.time.fill(0);
	queues.move_started.fill(0);
	queues.move_unit.fill(-1);
	queues.move_x.fill(-1);
	queues.move_y.fill(-1);
	queues.move_step.fill(0);
	queues.move_follow.fill(0);
	queues.move_fast.fill(0);
	queues.move_done.fill(0);
	queues.move_time.fill(0);
}

/// A list of the pending deal's (mp_pending_deal's, at 0x1c and 0x2c: their
/// heads, the words after and before), each node destroyed through its
/// vtable's deleting destructor, and the list emptied.
pub(crate) fn clear_list(list: &mut OfferList) {
	let mut node = list.head;
	while let Some(item) = node {
		let next = list.nodes[item].next;
		OfferNode::delete_with(&mut list.nodes, item, true);
		node = next;
	}
	list.head = None;
	list.tail = None;
	list.count = 0;
}

/// (0x00468690, mp_restart) The network object's steps, messages, turn and
/// queues reset for a resynchronisation's saved game.
pub fn mp_restart(cx: &mut UiCx<'_>) {
	let peer = &mut cx.gs.mp_peer;
	peer.queue.clear_all();
	peer.online_rand_noise = 0;
	peer.turn_slice = 0;
	peer.turn_slice_ms = 50;
	peer.last_metering_slice = 0;
	peer.turn_slices_since_reset = 0;
	peer.deferred_popup = 0;
	peer.turn_player = 0;
	peer.most_idle_units = 0;
	peer.most_cities = 0;
	peer.weighed_step = 0;
	peer.clock = 0;
	peer.deferred_popup_checked = 0;
	peer.un_vote_prompt_pending = 0;
	peer.game_type = mp_setup::SIMULTANEOUS_MOVES;
	peer.turn_timer = 0;
	peer.game_end_running = 0;
	// The pending deal and its lists.
	let deal = &mut peer.pending_deal;
	deal.open = 0;
	deal.message = -1;
	deal.arg = -1;
	deal.civ = -1;
	deal.no_audience = 0;
	deal.meeting = 0;
	deal.their_proposal = 0;
	peer.fighting = 0;
	clear_list(&mut peer.pending_deal.our_offers);
	clear_list(&mut peer.pending_deal.their_offers);
	peer.we_have_not_accepted = 1;
	peer.they_have_not_accepted = 1;
	peer.in_audience = 0;
	peer.draw_kept.fill(0);
	for k in 0..900 {
		peer.checked_in[k] = 0;
		peer.draws[k] = -1;
		peer.checked_in_at[k] = 0;
	}
	cx.ui.net.mp_tech_flags = [0; 0x200];
	crate::net::civ3_peer::reset_turn_status(cx);
	let peer = &mut cx.gs.mp_peer;
	peer.city_flags.fill(1);
	peer.animation_queues.moves_changed = 0;
	clear_queues(&mut peer.animation_queues);
	// By player (0 to 8): its turn not done, its mark, its drop and its
	// meeting cleared.
	for k in 0..civ3_game::net::mp_player::RECORDS as usize {
		peer.meetings.asked[k] = 0;
		peer.meetings.kinds[k] = -1;
		peer.player_marks[k] = 1;
		peer.dropped[k] = 0;
	}
	for k in 0..32 {
		peer.audience_wait[k] = 0;
		peer.un_votes[k] = -1;
		peer.un_voted[k] = 0;
	}
	// Its low byte alone, as the original writes it.
	let kinds = &mut peer.meetings.kinds;
	kinds[9] = ((kinds[9] as u32) & !0xff) as i32;
}

/// (0x00478eb0, mp_apply_resynch) A resynchronisation's saved game loaded,
/// this machine's rules, screen player and preferences kept around it: the
/// message's bytes, the head's size less the head, written to
/// Saves\resynch.sav and loaded. A file that cannot be made is not written,
/// where the original writes through its null stream.
pub fn apply_resynch(cx: &mut UiCx<'_>, message: &[u8]) {
	// The compressor's temporary file, which nothing names, so that its
	// destructor removes nothing: where the original's frame has it.
	let main = cx.ui.console.id;
	let screen = cx.ui.windows.part::<Console>(main).screen_player;
	scenario_write_temp(cx, Some(STR_TEMP_RULES_RESYNCH));
	let preferences = cx.gs.game.preferences;
	let save = STR_RESYNCH_SAVE;
	let _ = civ3_io::file::remove(save);
	let size = read_head(message)
		.size
		.wrapping_sub(civ3_game::net::message::HEAD_SIZE);
	if let Some(mut stream) = fopen(save, STR_WB) {
		let data = file_bytes(message, ResynchMessage::DATA_AT, size);
		fwrite(data, 1, data.len() as u32, &mut stream);
		fclose(stream);
	}
	crate::net::mp_screens::pump(cx);
	mp_restart(cx);
	let mut path = save.to_vec();
	path.push(0);
	crate::game::save::save_dialogs::load_game_dialog(cx, Some(&mut path));
	cx.gs.mp_peer.resynching = 0;
	let _ = civ3_io::file::remove(save);
	let screen_state = cx.ui.windows.part_mut::<Console>(main);
	screen_state.turn_waiting = 1;
	screen_state.screen_player = screen;
	scenario_load_temp(cx, Some(STR_TEMP_RULES_RESYNCH));
	cx.gs.game.preferences = preferences;
	let gui = cx.ui.game_interface();
	MiniMap::map_update(cx, gui);
	cx.gs.game.random.state = cx.ui.net.mp_setup.seed;
}
