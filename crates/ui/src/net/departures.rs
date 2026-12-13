//! What the game does when a player has gone (`net::layer`,
//! mp_check_for_link_loss): the setup's slots that the layer's handler fills
//! with each departed player's name and id (mp_slot_add), matched with the
//! players' records, in the setup or in a game.

use civ3_base::literals::source as literals;

use crate::main_screen::GameInterface;
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::mp_setup;
use crate::state::UiCx;

const SLOTS: u32 = mp_setup::SLOTS;
/// The game's records that a game's departure is looked for in: from 1, as
/// many as the 0x63c-byte steps from record 1's id that stay below
/// 0x0091bd88 (0x00495b93), 31.
const GAME_RECORDS: i32 = 31;
/// The label after a departed player's name in the log, "has left the
/// game." [guess: its text], the labels' 0x70.
const LABEL_LEFT_OFFSET: u32 = 0x70;
/// The steps whose replies the network object keeps
/// (`Civ3Peer::checked_in`).
const REPLY_STEPS: u32 = 100;
const REPLY_PLAYERS: u32 = 9;

fn slot_id(cx: &UiCx<'_>, k: u32) -> u32 {
	cx.ui.net.mp_slot_words[0][k as usize]
}

/// The first slot whose id is `id` emptied: its name, its id and its word
/// (0x00495e9c, 0x00495ec2).
fn clear_first(cx: &mut UiCx<'_>, id: u32) {
	for k in 0..SLOTS as usize {
		let net = &mut cx.ui.net;
		if net.mp_slot_words[0][k] != id {
			continue;
		}
		net.mp_slot_names[k].data_mut()[0] = 0;
		net.mp_slot_words[0][k] = 0;
		net.mp_slot_words[1][k] = 0;
		return;
	}
}

/// The replies of a step and a player emptied, at `at` of the network
/// object's arrays by the step and the player: none come, the draw none,
/// and no time. One past the arrays' last, which a record of no machine's
/// player gives at the last step, the original writes the next fields, and
/// so does this: the step's draw kept (draw_kept's first), the time of
/// the host's go (go_at, after the draws) and the first draw (after the
/// times).
fn clear_reply(mp: &mut civ3_game::net::civ3_peer::Civ3Peer, at: usize) {
	if at < mp.checked_in.len() {
		mp.checked_in[at] = 0;
	} else if at == mp.checked_in.len() {
		mp.draw_kept[0] = 0;
	}
	if at < mp.draws.len() {
		mp.draws[at] = -1;
	} else if at == mp.draws.len() {
		mp.go_at = -1i32 as u32;
	}
	if at < mp.checked_in_at.len() {
		mp.checked_in_at[at] = 0;
	} else if at == mp.checked_in_at.len() {
		mp.draws[0] = 0;
	}
}

/// A game's departure of the player of record `r` (0x00495c49); false where
/// it was this machine's player, whose game ends, its slot left as it is.
fn left_game(cx: &mut UiCx<'_>, r: i32) -> bool {
	let setup = &mut cx.ui.net.mp_setup;
	setup.machine_count -= 1;
	if crate::net::layer_state::layer_is_host(cx.gs)
		&& cx.ui.net.mp_setup.game_type == mp_setup::TURN_BASED
		&& cx.gs.mp_peer.turn_player == r
	{
		crate::net::poll::on_player_done(cx, None);
	}
	let record_player = cx.ui.net.record(r as u32).player;
	// A record's player past the players, which a crafted record of another
	// machine's gives, is none in the game.
	let in_game = cx
		.gs
		.players
		.get(record_player as u32 as usize)
		.is_some_and(|p| cx.gs.game.active_players & (1u32 << (p.id & 0x1f)) != 0);
	if in_game {
		crate::net::senders::send_eliminate_player(cx, record_player);
	}
	if record_player == cx.ui.screen_player() {
		cx.gs.quit_game = 1;
		cx.gs.back_to_menu = 1;
		return false;
	}
	let name = cx.ui.net.record(r as u32).name;
	let label = civ3_game::state::labels::get(cx.gs, cx.es, LABEL_LEFT_OFFSET).map(<[u8]>::to_vec);
	let temp = &mut cx.es.temp_str;
	temp.data_mut()[0] = 0;
	temp.append(name.view());
	temp.append(literals::STR_SPACE.get());
	temp.append(label.as_deref().unwrap_or_default());
	let line = temp.view().to_vec();
	let gui = cx.ui.game_interface();
	GameInterface::add_message(cx, gui, &line, 0, 0);
	cx.ui.net.record_mut(r as u32).reset();
	// The record was just reset, so no machine has the player and its slot
	// is the one past the last (9): the last step's replies are then one
	// past each array, as the original's, the first of draw_kept, the go
	// time and the first of the draws, and its dropped flag the padding
	// after.
	let p = crate::net::mp_queries::slot_of_player(cx, r) as u32;
	let mp = &mut cx.gs.mp_peer;
	for step in 0..REPLY_STEPS {
		clear_reply(mp, (step * REPLY_PLAYERS).wrapping_add(p) as usize);
	}
	if let Some(dropped) = mp.dropped.get_mut(p as usize) {
		*dropped = 0;
	}
	true
}

/// (0x00495b00, mp_check_for_link_loss) The first of the setup's slots that
/// names a player gone whose record is found handled: in the setup, the
/// record's slot emptied (mp_session_remove_player); in a game, the
/// player's machine counted out, the turn's wait ended where it was the
/// player's, its civilization dropped where it is in the game, and either
/// the game left where it was this machine's player, or "<name> <label>"
/// in the log and the record and the network object's replies of the
/// player emptied; then the slot emptied. Where no slot's player is found,
/// every slot emptied. Whether one was handled.
pub fn check_for_link_loss(cx: &mut UiCx<'_>) -> u8 {
	for k in 0..SLOTS {
		let id = slot_id(cx, k);
		if id == 0 {
			continue;
		}
		if cx.gs.mp_peer.running == 0 {
			// The setup's: the record with the id, or record 1 where it has
			// none (the host's, whose machine left first).
			for r in 1..=civ3_game::net::mp_player::MACHINES as i32 {
				if cx.ui.net.id_of(r) != id && !(r == 1 && cx.ui.net.id_of(1) == 0) {
					continue;
				}
				let session = cx.ui.net_setup_window.id;
				NetSetupWindow::remove_player(cx, session, r);
				let id = slot_id(cx, k);
				clear_first(cx, id);
				return 1;
			}
			continue;
		}
		let name = cx.ui.net.mp_slot_names[k as usize];
		for r in 1..=GAME_RECORDS {
			let record = cx.ui.net.record(r as u32);
			if record.name.view() != name.view() && record.id != id {
				continue;
			}
			if left_game(cx, r) {
				let id = slot_id(cx, k);
				clear_first(cx, id);
			}
			return 1;
		}
	}
	// No slot's player was found: every slot emptied.
	for k in 0..SLOTS {
		let id = slot_id(cx, k);
		if id != 0 {
			clear_first(cx, id);
		}
	}
	0
}
