//! The game's end: its popup of the result and its screens' show, and the
//! retirement that the Retire command ends a game with.

use civ3_core::timer::milliseconds;
use civ3_engine::audio::{Sound, SoundProxy};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::engine::dataio::BlockOwner;
use crate::game::{Game, GameDate};
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::source_literals::FLOAT_MINUS_1;
use crate::state::Cx;
use crate::state::game::{player_in_game, player_is_human};

mod source_literals {
	pub const STR_END_GAME_LOSS: &[u8] = b"END_GAME_LOSS";
	pub const STR_END_GAME_WIN: &[u8] = b"END_GAME_WIN";
	pub const STR_TIME_TAKEN_SUFFIX: &[u8] = b"_TT";
	pub const STR_TURN_LIMIT_SUFFIX: &[u8] = b"2";
}
use source_literals::*;

const NONE: u32 = 0xFFFF_FFFF;
const PLAYER_COUNT: i32 = Leader::COUNT as i32;
const DEBUG_NO_SCORE: u32 = 0x4;
const DEBUG_NETWORK_BITS: u32 = 0xc;
const VICTORY_LABEL: [i32; 9] = [0, 3, 4, 2, 1, 0, 3, 5, 6];
const DEFEAT_LABEL: [i32; 9] = [1, 4, 5, 3, 2, 7, 0, 6, 8];
const OTHER_VICTORY_LABEL: i32 = 3;
const OTHER_DEFEAT_LABEL: i32 = 0;
const MS_PER_SECOND: i32 = 1000;
const SIXTY: i32 = 60;

fn units_at(gs: &crate::state::GameState, date: &mut GameDate, turn: i32) -> i32 {
	date.elapsed_time(gs, turn as u32)
}

fn add_bonus(cx: &mut Cx<'_>, date: &mut GameDate, winner: i32) {
	let before = cx.gs.players[winner as usize].score.get();
	let now = units_at(cx.gs, date, cx.gs.game.turn);
	let limit = units_at(cx.gs, date, cx.gs.game.turn_limit);
	let bonus = ((limit - now) as u32).wrapping_mul((cx.gs.game.difficulty + 1) as u32) as i32;
	let score = (f64::from(bonus) + f64::from(before)) as f32;
	cx.gs.players[winner as usize].score.set(score);
}

fn time_taken(cx: &mut Cx<'_>) {
	if is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0 || cx.gs.save_minor < 5 {
		return;
	}
	cx.es.temp_append(STR_TIME_TAKEN_SUFFIX);
	let now = milliseconds();
	let game = &mut cx.gs.game;
	let last = game.elapsed_time_start_ms;
	game.elapsed_time_ms = game.elapsed_time_ms.wrapping_add(if now > last {
		now.wrapping_sub(last)
	} else {
		now.wrapping_sub(last).wrapping_sub(1)
	});
	game.elapsed_time_start_ms = milliseconds();
	let seconds = game.elapsed_time_ms as i32 / MS_PER_SECOND;
	text_param_int(cx.es, 0, seconds / SIXTY / SIXTY);
	text_param_int(cx.es, 1, seconds / SIXTY % SIXTY);
	text_param_int(cx.es, 2, seconds % SIXTY);
}

/// A label's text as a text parameter; one the labels' table does not hold
/// (check_ptr's null) leaves the parameter as it was, as text_param_string
/// given null does.
fn label_param(cx: &mut Cx<'_>, index: u32, offset: u32) {
	if let Some(text) = crate::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec) {
		text_param_string(cx.es, index, &text, NONE as i32, NONE as i32);
	}
}

fn show_end_popup(cx: &mut Cx<'_>, date: &mut GameDate, form: &mut Popup, kind: i32, winner: i32) {
	let won = winner == cx.ui.screen_player() && kind != Game::END_RETIREMENT;
	if kind != Game::END_RETIREMENT && kind != Game::END_SCORE {
		add_bonus(cx, date, winner);
	}
	let known = (kind as u32) < VICTORY_LABEL.len() as u32;
	cx.es.temp_str[0] = 0;
	if won {
		cx.es.temp_append(STR_END_GAME_WIN);
		if kind == Game::END_SCORE {
			cx.es.temp_append(STR_TURN_LIMIT_SUFFIX);
		}
		let k = if known {
			VICTORY_LABEL[kind as usize]
		} else {
			OTHER_VICTORY_LABEL
		};
		label_param(cx, 0, labels::VICTORIES + 4 * k as u32);
		let name = Leader::leader_name(cx, winner);
		text_param_string(cx.es, 1, &name, NONE as i32, NONE as i32);
	} else {
		cx.es.temp_append(STR_END_GAME_LOSS);
		let k = if known {
			DEFEAT_LABEL[kind as usize]
		} else {
			OTHER_DEFEAT_LABEL
		};
		let humiliating = cx.es.rand.rand() as i32 % 2 != 0;
		let first = if humiliating {
			labels::HUMILIATING_LOSSES
		} else {
			labels::EMBARRASSING_DEFEATS
		};
		label_param(cx, 0, first + 4 * k as u32);
	}
	time_taken(cx);
	let key = cx.es.temp_str.view().to_vec();
	form.text(cx, &key, NONE as i32, None, 0);
	form.show(cx);
}

fn show_end_screens(cx: &mut Cx<'_>, kind: i32, winner: i32) {
	let mut clear = cx.gs.scenario.game_setup.debug_mode != 0;
	if !clear {
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !DEBUG_NETWORK_BITS;
		}
		clear = cx.gs.game.debug_bits & DEBUG_NO_SCORE != 0;
	}
	if clear {
		let screen = cx.ui.screen_player();
		cx.gs.players[screen as usize].score.set(0.0);
	}
	cx.ui.end_screens(cx.gs, cx.es, kind, winner);
}

fn stop_map_music(cx: &mut Cx<'_>) {
	if let Some(music) = cx.gs.build_music {
		Sound::stop(cx.es, music);
	}
}

pub fn end_sequence(cx: &mut Cx<'_>, kind: i32, winner: i32) {
	let mut date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
	if is_multiplayer(cx.gs) {
		if cx.gs.mp_peer.game_end_running != 0 {
			return;
		}
		cx.gs.mp_peer.game_end_running = 1;
	}
	cx.ui.close_popups(cx.gs, cx.es, true);
	let mut form = Popup::new(cx, PopupKind::Shared);
	if cx.gs.game.is_offline_mp != 0
		&& kind != Game::END_RETIREMENT
		&& player_is_human(cx.gs, cx.gs.players[winner as usize].id)
		&& winner != cx.ui.screen_player()
	{
		cx.ui.set_screen_player(winner);
	}
	let counted = cx.gs.history.players;
	if counted & counted.wrapping_sub(1) != 0 {
		cx.ui.stop_turn_timer(cx.gs, cx.es);
		stop_map_music(cx);
		if cx.gs.new_game.preferences & Game::MUSIC_ON != 0 {
			let credits = cx.gs.credits_music;
			SoundProxy::wave_play(cx.es, credits);
		}
		show_end_popup(cx, &mut date, &mut form, kind, winner);
		show_end_screens(cx, kind, winner);
	}
	if is_multiplayer(cx.gs) {
		cx.gs.mp_peer.game_end_running = 0;
	}
	form.release(cx);
}

/// The game ended in a retirement that the player agreed to: won by the
/// player of the best score, and where others play at this machine, the
/// game goes on for them.
pub fn retire(cx: &mut Cx<'_>) {
	cx.gs.back_to_menu = 1;
	cx.gs.quit_game = 1;
	if cx.gs.game.is_offline_mp != 0 {
		for k in 1..PLAYER_COUNT {
			let id = cx.gs.players[k as usize].id;
			if k != cx.ui.screen_player() && player_is_human(cx.gs, id) && player_in_game(cx.gs, id)
			{
				cx.gs.quit_game = 0;
				cx.gs.back_to_menu = 0;
			}
		}
	}
	let mut winner = -1;
	let mut best = f64::from(FLOAT_MINUS_1);
	let mut k = PLAYER_COUNT - 1;
	while k >= 1 {
		let at = k;
		k -= 1;
		if at > cx.gs.game.last_player {
			continue;
		}
		let s = f64::from(cx.gs.players[at as usize].score.get());
		if !(best < s) {
			continue;
		}
		best = s;
		winner = at;
	}
	cx.ui.stop_turn_timer(cx.gs, cx.es);
	stop_map_music(cx);
	let was = cx.gs.game.end_kind;
	cx.gs.game.end_kind = Game::END_RETIREMENT;
	cx.gs.game.winner = winner;
	if was == Game::END_NONE {
		if is_multiplayer(cx.gs) {
			cx.ui.close(cx.gs, cx.es);
		}
		end_sequence(cx, Game::END_RETIREMENT, winner);
	}
	if cx.gs.quit_game == 0 {
		cx.ui.set_turn_waiting(false);
		let screen = cx.ui.screen_player();
		Leader::check_elimination(cx, screen, -1, 0, true);
		cx.gs.game.end_kind = Game::END_NONE;
	}
}
