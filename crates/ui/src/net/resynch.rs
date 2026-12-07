//! A resynchronisation's saved game (`net::session`): the network object
//! reset for it, and its load, which keeps this machine's rules, screen
//! player and preferences.

use civ3_base::crt::streams::{fclose, fopen, fwrite};
use civ3_base::literals::source::str_wb;
use civ3_base::string;
use civ3_game::animation_queue::Queues;
use civ3_game::player::{TripleList, TripleNode};

use crate::main_screen::MainScreen;
use crate::map_view::MapView;
use crate::net::message::read_head;
use crate::net::setup_messages::ResynchMessage;
use crate::net::source_literals::str_resynch_save;
use crate::net::transfers::{file_bytes, scenario_load_temp, scenario_write_temp};
use crate::state::UiCx;

string!(str_temp_rules_resynch = b"TempRulesResynch.sav");

/// The network game's queues of animations and of moves
/// (`civ3_game::unit::animation_queue`), in the original's order, all but
/// the actions' other units: each array's bytes 0, or 0xff for -1.
fn clear_queues(q: &mut Queues) {
	q.started.fill(0);
	q.unit.fill(-1);
	q.kind.fill(0);
	q.player.fill(-1);
	q.played.fill(0);
	q.flag_b.fill(0);
	q.action.fill(-1);
	q.by.fill(-1);
	q.facing.fill(-1);
	q.byte_38268.fill(0);
	q.time.fill(0);
	q.move_started.fill(0);
	q.move_unit.fill(-1);
	q.move_x.fill(-1);
	q.move_y.fill(-1);
	q.move_step.fill(0);
	q.move_follow.fill(0);
	q.move_fast.fill(0);
	q.move_done.fill(0);
	q.move_time.fill(0);
}

/// A list of the pending deal's (mp_pending_deal's, at 0x1c and 0x2c: their
/// heads, the words after and before), each node destroyed through its
/// vtable's deleting destructor, and the list emptied.
pub(crate) fn clear_list(list: &mut TripleList) {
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

/// (0x00468690, mp_restart) The network object's steps, messages, turn and
/// queues reset for a resynchronisation's saved game.
pub fn mp_restart(cx: &mut UiCx<'_>) {
	let m = &mut cx.gs.mp_object;
	m.queue.clear();
	m.online_rand_noise = 0;
	m.step = 0;
	m.latency = 50;
	m.latency_step = 0;
	m.steps_since_reset = 0;
	m.deferred_popup = 0;
	m.turn_player = 0;
	m.most_idle_units = 0;
	m.most_cities = 0;
	m.weighed_step = 0;
	m.clock = 0;
	m.unknown_2128 = 0;
	m.unknown_213f = 0;
	m.game_type = 0;
	m.turn_timer = 0;
	m.game_end_running = 0;
	// The pending deal and its lists.
	let deal = &mut m.pending_deal;
	deal.open = 0;
	deal.message = -1;
	deal.arg = -1;
	deal.civ = -1;
	deal.no_audience = 0;
	deal.meeting = 0;
	deal.their_proposal = 0;
	m.fighting = 0;
	clear_list(&mut m.pending_deal.our_offers);
	clear_list(&mut m.pending_deal.their_offers);
	m.we_have_not_accepted = 1;
	m.they_have_not_accepted = 1;
	m.in_audience = 0;
	m.draw_kept.fill(0);
	for k in 0..900 {
		m.go_replied[k] = 0;
		m.draws[k] = -1;
		m.go_replied_at[k] = 0;
	}
	cx.ui.net.mp_tech_flags = [0; 0x200];
	let m = &mut cx.gs.mp_object;
	m.city_flags.fill(1);
	m.animation_queues.moves_changed = 0;
	clear_queues(&mut m.animation_queues);
	// By player (0 to 8): its turn not done, its mark, its drop and its
	// meeting cleared.
	for k in 0..civ3_game::net::mp_player::records as usize {
		m.meetings.asked[k] = 0;
		m.meetings.kinds[k] = -1;
		m.turn_done[k] = 0;
		m.player_marks[k] = 1;
		m.dropped[k] = 0;
	}
	for k in 0..32 {
		m.audience_wait[k] = 0;
		m.un_votes[k] = -1;
		m.un_voted[k] = 0;
	}
	// Its low byte alone, as the original writes it.
	let kinds = &mut m.meetings.kinds;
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
	let main = cx.ui.main_screen.id;
	let screen = cx.ui.windows.part::<MainScreen>(main).screen_player;
	scenario_write_temp(cx, Some(str_temp_rules_resynch.get()));
	let preferences = cx.gs.game.preferences;
	let save = str_resynch_save.get();
	let _ = civ3_io::file::remove(save);
	let size = read_head(message)
		.size
		.wrapping_sub(civ3_game::net::message::head_size);
	if let Some(mut stream) = fopen(save, str_wb.get()) {
		let data = file_bytes(message, ResynchMessage::data_at, size);
		fwrite(data, 1, data.len() as u32, &mut stream);
		fclose(stream);
	}
	crate::net::mp_screens::pump(cx);
	mp_restart(cx);
	let mut path = save.to_vec();
	path.push(0);
	crate::game::save::save_dialogs::load_game_dialog(cx, Some(&mut path));
	cx.gs.mp_object.resynching = 0;
	let _ = civ3_io::file::remove(save);
	let screen_state = cx.ui.windows.part_mut::<MainScreen>(main);
	screen_state.turn_waiting = 1;
	screen_state.screen_player = screen;
	scenario_load_temp(cx, Some(str_temp_rules_resynch.get()));
	cx.gs.game.preferences = preferences;
	let gui = cx.ui.main_gui();
	MapView::update(cx, gui);
	cx.gs.game.random.state = cx.ui.net.mp_setup.seed;
}
