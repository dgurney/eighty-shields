//! The handlers of the network game's election of the United Nations
//! (`net::received`): the ballot and the votes.

use civ3_base::literals::source::{
	STR_CARET, STR_DIPLO_VICTORY_VOTE, STR_DIPLO_VICTORY_VOTE_RESULTS, STR_GAME_OVER_MAN,
	STR_NO_DIPLO_VICTORY, STR_PERIOD_SPACES, STR_SPACE,
};
use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_game::labels;
use civ3_game::net::message::{GUARANTEED, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;

use crate::main::main_screen::frame_popup;
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::messages::{CallDiploVoteMessage, Message};
use crate::net::received::{CastDiploVoteMessage, player_at};
use crate::net::senders::kind_sent_before_start;
use crate::popup::{BasePopup, Dialogs};
use crate::state::UiCx;

/// The players of the election: all but the barbarians.
const FIRST_PLAYER: usize = 1;
const PLAYERS: usize = 32;

fn in_game(cx: &UiCx<'_>, player_index: usize) -> bool {
	cx.gs.game.active_players & bit(cx.gs.players[player_index].id) != 0
}

fn human(cx: &UiCx<'_>, player_index: usize) -> bool {
	cx.gs.game.human_players & bit(cx.gs.players[player_index].id) != 0
}

/// The popup's text (its slot 0x170): the script's section `key`.
fn set_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], flags: u32) {
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::start_popup(cx, popup, &script, key, -1, None, flags, None);
}

fn show(cx: &mut UiCx<'_>, popup: WindowId) -> i32 {
	BasePopup::exec(cx, popup, 0, None)
}

/// A label's text, empty where the labels have none.
fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

// The election handler's frame: the vote's message 0x26f8 and the ballot's
// popup 0x26c0 below the entry esp (its _chkstk of 0x26f0, its exception
// frame and four pushes). The vote handler's: the results' popup 0x4d74 and
// the end's 0x26c0 below.

/// (0x00478fe0, mp_receive_call_diplo_vote) The ballot shown to this machine's
/// person: "Abstain" and the candidates in the game; their vote sent to
/// every player.
pub fn receive_call_diplo_vote(cx: &mut UiCx<'_>, message: &CallDiploVoteMessage) {
	frame_popup(cx, |cx, popup| {
		// The ballot, which the original's text sets through the popup
		// class's vtable (0x00479062) rather than the popup's, which holds
		// it.
		set_text(cx, popup, STR_DIPLO_VICTORY_VOTE, 0);
		let choices = cx.ui.windows.part::<BasePopup>(popup).choices_id();
		let abstain = label(cx, labels::ABSTAIN);
		Dialogs::add_choice(cx, choices, Some(&abstain), 0);
		cx.gs.mp_peer.un_candidates[0] = 0;
		for p in FIRST_PLAYER..PLAYERS {
			let candidate = message.candidates[p];
			cx.gs.mp_peer.un_candidates[p] = candidate;
			if in_game(cx, p) && message.candidates[p] != 0 {
				let name = Leader::leader_name(&mut cx.rules(), p as i32);
				Dialogs::add_choice(cx, choices, Some(&name), p as i32);
			}
		}
		let choice = show(cx, popup);
		let voter = cx.ui.screen_player();
		let mut vote = CastDiploVoteMessage::default();
		make(
			cx,
			&mut vote.head,
			MessageKind::CastDiploVote,
			CastDiploVoteMessage::size(),
			0,
			0,
		);
		vote.voter = voter;
		vote.choice = choice;
		if cx.gs.mp_peer.started() || kind_sent_before_start(vote.head.kind) {
			let body = vote.body();
			message_send(cx, TO_ALL, &mut vote.head, &body, GUARANTEED);
		}
	});
}

/// (0x00479370, mp_receive_cast_diplo_vote) A person's vote kept; once every person
/// has voted, the AI's votes, the results shown, and the election won by a
/// candidate of more than half the players in the game: the game's end, or
/// else the popup that no one won. A voter past the 32, or a choice past
/// them (another machine's message), votes nothing.
pub fn receive_cast_diplo_vote(cx: &mut UiCx<'_>, message: &CastDiploVoteMessage) {
	let Some(voter) = player_at(message.voter) else {
		return;
	};
	if message.choice >= PLAYERS as i32 {
		return;
	}
	frame_popup(cx, |cx, popup| {
		vote_received(cx, popup, voter, message.choice)
	});
}

fn vote_received(cx: &mut UiCx<'_>, popup: WindowId, voter: usize, choice: i32) {
	cx.gs.mp_peer.un_votes[voter] = choice;
	cx.gs.mp_peer.un_voted[voter] = 1;
	let voted = (0..PLAYERS)
		.filter(|&p| cx.gs.mp_peer.un_voted[p] != 0)
		.count();
	let people = (FIRST_PLAYER..PLAYERS)
		.filter(|&p| in_game(cx, p) && human(cx, p))
		.count();
	if voted < people {
		return;
	}
	for p in FIRST_PLAYER..PLAYERS {
		if in_game(cx, p) && !human(cx, p) {
			let mut candidates = cx.gs.mp_peer.un_candidates;
			let mut votes = cx.gs.mp_peer.un_votes;
			Leader::ai_diplo_vote(cx.gs, p as i32, &mut candidates, &mut votes);
			cx.gs.mp_peer.un_candidates = candidates;
			cx.gs.mp_peer.un_votes = votes;
		}
	}
	set_text(cx, popup, STR_DIPLO_VICTORY_VOTE_RESULTS, 0);
	for p in FIRST_PLAYER..PLAYERS {
		if !in_game(cx, p) {
			continue;
		}
		cx.es.temp_str.chars[0] = 0;
		cx.es.temp_append(STR_CARET);
		let name = Leader::leader_name(&mut cx.rules(), p as i32);
		cx.es.temp_append(&name);
		cx.es.temp_append(STR_SPACE.get());
		let vote = cx.gs.mp_peer.un_votes[p];
		if vote > 0 {
			let text = label(cx, labels::VOTES_FOR);
			cx.es.temp_append(&text);
			cx.es.temp_append(STR_SPACE.get());
			let name = match player_at(vote) {
				Some(v) => Leader::leader_name(&mut cx.rules(), v as i32),
				None => Vec::new(),
			};
			cx.es.temp_append(&name);
		} else {
			let text = label(cx, labels::ABSTAINS);
			cx.es.temp_append(&text);
		}
		cx.es.temp_append(STR_PERIOD_SPACES);
		let text = cx.es.temp_str.view().to_vec();
		BasePopup::add_text(cx, popup, Some(&text), false);
	}
	show(cx, popup);
	for p in FIRST_PLAYER..PLAYERS {
		if !in_game(cx, p) || cx.gs.mp_peer.un_candidates[p] == 0 {
			continue;
		}
		let n = (FIRST_PLAYER..PLAYERS)
			.filter(|&q| in_game(cx, q) && cx.gs.mp_peer.un_votes[q] == p as i32)
			.count() as i32;
		let bits = civ3_game::city::city_queries::count_bits(cx.gs.game.active_players) as i32;
		if n > (bits - 1) / 2 {
			cx.gs.game.end_kind = Game::END_DIPLOMATIC;
			cx.gs.game.winner = p as i32;
			break;
		}
	}
	if cx.gs.game.end_kind == -1 {
		let form = crate::popup::popup::popup_form(cx);
		let flags = if is_multiplayer(cx.gs) {
			BasePopup::NONBLOCKING
		} else {
			0
		};
		set_text(cx, form, STR_NO_DIPLO_VICTORY, flags);
		show(cx, form);
	} else {
		let (kind, winner) = (cx.gs.game.end_kind, cx.gs.game.winner);
		civ3_game::victory_end::end_sequence(&mut cx.rules(), kind, winner);
		if is_multiplayer(cx.gs) {
			cx.gs.back_to_menu = 1;
			cx.gs.quit_game = 1;
		} else {
			frame_popup(cx, |cx, over| {
				set_text(cx, over, STR_GAME_OVER_MAN, 0);
				if show(cx, over) == 0 {
					cx.gs.back_to_menu = 1;
					cx.gs.quit_game = 1;
				}
			});
		}
	}
}
