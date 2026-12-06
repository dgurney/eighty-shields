//! The handlers of the network game's election of the United Nations
//! (`net::received`): the ballot and the votes.

use civ3_base::literals::source::{
	str_caret, str_diplo_victory_vote, str_diplo_victory_vote_results, str_game_over_man,
	str_no_diplo_victory, str_period_spaces, str_space,
};
use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_game::labels;
use civ3_game::net::message::{MessageKind, guaranteed, to_all};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;

use crate::main::main_screen::frame_popup;
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::messages::{Message, UnElectionMessage};
use crate::net::received::{UnVoteMessage, player_at};
use crate::net::senders::kind_sent_before_start;
use crate::popup::{Popup, PopupChoices};
use crate::state::UiCx;

/// The players of the election: all but the barbarians.
const first_player: usize = 1;
const players: usize = 32;

fn in_game(cx: &UiCx<'_>, p: usize) -> bool {
	cx.gs.game.player_bits & bit(cx.gs.players[p].id) != 0
}

fn human(cx: &UiCx<'_>, p: usize) -> bool {
	cx.gs.game.human_players & bit(cx.gs.players[p].id) != 0
}

/// The popup's text (its slot 0x170): the script's section `key`.
fn set_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], flags: u32) {
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::set_script_text(cx, popup, &script, key, -1, None, flags, None);
}

fn show(cx: &mut UiCx<'_>, popup: WindowId) -> i32 {
	Popup::show(cx, popup, 0, None)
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

/// (0x00478fe0, mp_receive_un_election) The ballot shown to this machine's
/// person: "Abstain" and the candidates in the game; their vote sent to
/// every player.
pub fn receive_un_election(cx: &mut UiCx<'_>, message: &UnElectionMessage) {
	frame_popup(cx, |cx, popup| {
		// The ballot, which the original's text sets through the popup
		// class's vtable (0x00479062) rather than the popup's, which holds
		// it.
		set_text(cx, popup, str_diplo_victory_vote.get(), 0);
		let choices = cx.ui.windows.part::<Popup>(popup).choices_id();
		let abstain = label(cx, labels::abstain);
		PopupChoices::add_choice(cx, choices, Some(&abstain), 0);
		cx.gs.mp_object.un_candidates[0] = 0;
		for p in first_player..players {
			let candidate = message.candidates[p];
			cx.gs.mp_object.un_candidates[p] = candidate;
			if in_game(cx, p) && message.candidates[p] != 0 {
				let name = Player::leader_name(&mut cx.rules(), p as i32);
				PopupChoices::add_choice(cx, choices, Some(&name), p as i32);
			}
		}
		let choice = show(cx, popup);
		let voter = cx.ui.screen_player();
		let mut vote = UnVoteMessage::default();
		make(
			cx,
			&mut vote.head,
			MessageKind::un_vote,
			UnVoteMessage::size(),
			0,
			0,
		);
		vote.voter = voter;
		vote.choice = choice;
		if cx.gs.mp_object.started() || kind_sent_before_start(vote.head.kind) {
			let body = vote.body();
			message_send(cx, to_all, &mut vote.head, &body, guaranteed);
		}
	});
}

/// (0x00479370, mp_receive_un_vote) A person's vote kept; once every person
/// has voted, the AI's votes, the results shown, and the election won by a
/// candidate of more than half the players in the game: the game's end, or
/// else the popup that no one won. A voter past the 32, or a choice past
/// them (another machine's message), votes nothing.
pub fn receive_un_vote(cx: &mut UiCx<'_>, message: &UnVoteMessage) {
	let Some(voter) = player_at(message.voter) else {
		return;
	};
	if message.choice >= players as i32 {
		return;
	}
	frame_popup(cx, |cx, popup| {
		vote_received(cx, popup, voter, message.choice)
	});
}

fn vote_received(cx: &mut UiCx<'_>, popup: WindowId, voter: usize, choice: i32) {
	cx.gs.mp_object.un_votes[voter] = choice;
	cx.gs.mp_object.un_voted[voter] = 1;
	let voted = (0..players)
		.filter(|&p| cx.gs.mp_object.un_voted[p] != 0)
		.count();
	let people = (first_player..players)
		.filter(|&p| in_game(cx, p) && human(cx, p))
		.count();
	if voted < people {
		return;
	}
	for p in first_player..players {
		if in_game(cx, p) && !human(cx, p) {
			let mut candidates = cx.gs.mp_object.un_candidates;
			let mut votes = cx.gs.mp_object.un_votes;
			Player::vote(cx.gs, p as i32, &mut candidates, &mut votes);
			cx.gs.mp_object.un_candidates = candidates;
			cx.gs.mp_object.un_votes = votes;
		}
	}
	set_text(cx, popup, str_diplo_victory_vote_results.get(), 0);
	for p in first_player..players {
		if !in_game(cx, p) {
			continue;
		}
		cx.es.temp_str.chars[0] = 0;
		cx.es.temp_append(str_caret.get());
		let name = Player::leader_name(&mut cx.rules(), p as i32);
		cx.es.temp_append(&name);
		cx.es.temp_append(str_space.get());
		let vote = cx.gs.mp_object.un_votes[p];
		if vote > 0 {
			let text = label(cx, labels::votes_for);
			cx.es.temp_append(&text);
			cx.es.temp_append(str_space.get());
			let name = match player_at(vote) {
				Some(v) => Player::leader_name(&mut cx.rules(), v as i32),
				None => Vec::new(),
			};
			cx.es.temp_append(&name);
		} else {
			let text = label(cx, labels::abstains);
			cx.es.temp_append(&text);
		}
		cx.es.temp_append(str_period_spaces.get());
		let text = cx.es.temp_str.view().to_vec();
		Popup::add_text(cx, popup, Some(&text), false);
	}
	show(cx, popup);
	for p in first_player..players {
		if !in_game(cx, p) || cx.gs.mp_object.un_candidates[p] == 0 {
			continue;
		}
		let n = (first_player..players)
			.filter(|&q| in_game(cx, q) && cx.gs.mp_object.un_votes[q] == p as i32)
			.count() as i32;
		let bits = civ3_game::city::city_queries::count_bits(cx.gs.game.player_bits) as i32;
		if n > (bits - 1) / 2 {
			cx.gs.game.end_kind = Game::end_diplomatic;
			cx.gs.game.winner = p as i32;
			break;
		}
	}
	if cx.gs.game.end_kind == -1 {
		let form = crate::popup::popup::get_popup_form(cx);
		let flags = if is_multiplayer(cx.gs) {
			Popup::not_now
		} else {
			0
		};
		set_text(cx, form, str_no_diplo_victory.get(), flags);
		show(cx, form);
	} else {
		let (kind, winner) = (cx.gs.game.end_kind, cx.gs.game.winner);
		civ3_game::victory_end::end(&mut cx.rules(), kind, winner);
		if is_multiplayer(cx.gs) {
			cx.gs.back_to_menu = 1;
			cx.gs.quit_game = 1;
		} else {
			frame_popup(cx, |cx, over| {
				set_text(cx, over, str_game_over_man.get(), 0);
				if show(cx, over) == 0 {
					cx.gs.back_to_menu = 1;
					cx.gs.quit_game = 1;
				}
			});
		}
	}
}
