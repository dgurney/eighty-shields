//! The game's end: its popup of the result and its screens' show, and the
//! retirement that the Retire command ends a game with.

use civ3_core::timer::milliseconds;
use civ3_engine::audio::SoundProxy;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::engine::dataio::BlockOwner;
use crate::game::{Date, Game};
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::source_literals::float_minus_1;
use crate::state::Cx;
use crate::state::game::{player_in_game, player_is_human};

mod source_literals {
	civ3_base::string!(pub str_end_game_loss = b"END_GAME_LOSS");
	civ3_base::string!(pub str_end_game_win = b"END_GAME_WIN");
	civ3_base::string!(pub str_time_taken_suffix = b"_TT");
	civ3_base::string!(pub str_turn_limit_suffix = b"2");
}
use source_literals::*;

const none: u32 = 0xFFFF_FFFF;
const player_count: i32 = Player::count as i32;
const prefs_credits_music: u32 = 0x8;
const debug_no_score: u32 = 0x4;
const debug_network_bits: u32 = 0xc;
const victory_label: [i32; 9] = [0, 3, 4, 2, 1, 0, 3, 5, 6];
const defeat_label: [i32; 9] = [1, 4, 5, 3, 2, 7, 0, 6, 8];
const other_victory_label: i32 = 3;
const other_defeat_label: i32 = 0;
const ms_per_second: i32 = 1000;
const sixty: i32 = 60;

fn units_at(gs: &crate::state::GameState, date: &mut Date, turn: i32) -> i32 {
	date.units_at_turn(gs, turn as u32)
}

fn add_bonus(cx: &mut Cx<'_>, date: &mut Date, winner: i32) {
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
	cx.es.temp_append(str_time_taken_suffix.get());
	let now = milliseconds();
	let game = &mut cx.gs.game;
	let last = game.ticks_at_save;
	game.play_time = game.play_time.wrapping_add(if now > last {
		now.wrapping_sub(last)
	} else {
		now.wrapping_sub(last).wrapping_sub(1)
	});
	game.ticks_at_save = milliseconds();
	let seconds = game.play_time as i32 / ms_per_second;
	text_param_int(cx.es, 0, seconds / sixty / sixty);
	text_param_int(cx.es, 1, seconds / sixty % sixty);
	text_param_int(cx.es, 2, seconds % sixty);
}

/// A label's text as a text parameter; one the labels' table does not hold
/// (check_ptr's null) leaves the parameter as it was, as text_param_string
/// given null does.
fn label_param(cx: &mut Cx<'_>, index: u32, offset: u32) {
	if let Some(text) = crate::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec) {
		text_param_string(cx.es, index, &text, none as i32, none as i32);
	}
}

fn show_end_popup(cx: &mut Cx<'_>, date: &mut Date, form: &mut Popup, kind: i32, winner: i32) {
	let won = winner == cx.ui.screen_player() && kind != Game::end_retirement;
	if kind != Game::end_retirement && kind != Game::end_score {
		add_bonus(cx, date, winner);
	}
	let known = (kind as u32) < victory_label.len() as u32;
	cx.es.temp_str[0] = 0;
	if won {
		cx.es.temp_append(str_end_game_win.get());
		if kind == Game::end_score {
			cx.es.temp_append(str_turn_limit_suffix.get());
		}
		let k = if known {
			victory_label[kind as usize]
		} else {
			other_victory_label
		};
		label_param(cx, 0, labels::victories + 4 * k as u32);
		let name = Player::leader_name(cx, winner);
		text_param_string(cx.es, 1, &name, none as i32, none as i32);
	} else {
		cx.es.temp_append(str_end_game_loss.get());
		let k = if known {
			defeat_label[kind as usize]
		} else {
			other_defeat_label
		};
		let humiliating = cx.es.rand.rand() as i32 % 2 != 0;
		let first = if humiliating {
			labels::humiliating_losses
		} else {
			labels::embarrassing_defeats
		};
		label_param(cx, 0, first + 4 * k as u32);
	}
	time_taken(cx);
	let key = cx.es.temp_str.view().to_vec();
	form.text(cx, &key, none as i32, None, 0);
	form.show(cx);
}

fn show_end_screens(cx: &mut Cx<'_>, kind: i32, winner: i32) {
	let mut clear = cx.gs.scenario.game_setup.debug_mode != 0;
	if !clear {
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !debug_network_bits;
		}
		clear = cx.gs.game.debug_bits & debug_no_score != 0;
	}
	if clear {
		let screen = cx.ui.screen_player();
		cx.gs.players[screen as usize].score.set(0.0);
	}
	cx.ui.end_screens(cx.gs, cx.es, kind, winner);
}

fn stop_map_music(cx: &mut Cx<'_>) {
	if let Some(music) = cx.gs.map_music {
		SoundProxy::stop(cx.es, music);
	}
}

pub fn end(cx: &mut Cx<'_>, kind: i32, winner: i32) {
	let mut date = Date::new(cx.gs, BlockOwner::Frame, 0);
	if is_multiplayer(cx.gs) {
		if cx.gs.mp_object.game_end_running != 0 {
			return;
		}
		cx.gs.mp_object.game_end_running = 1;
	}
	cx.ui.close_popups(cx.gs, cx.es, true);
	let mut form = Popup::new(cx, PopupKind::shared);
	if cx.gs.game.is_offline_mp != 0
		&& kind != Game::end_retirement
		&& player_is_human(cx.gs, cx.gs.players[winner as usize].id)
		&& winner != cx.ui.screen_player()
	{
		cx.ui.set_screen_player(winner);
	}
	let counted = cx.gs.history.players;
	if counted & counted.wrapping_sub(1) != 0 {
		cx.ui.stop_turn_timer(cx.gs, cx.es);
		stop_map_music(cx);
		if cx.gs.new_game.preferences & prefs_credits_music != 0 {
			let credits = cx.gs.credits_music;
			SoundProxy::wave_play(cx.es, credits);
		}
		show_end_popup(cx, &mut date, &mut form, kind, winner);
		show_end_screens(cx, kind, winner);
	}
	if is_multiplayer(cx.gs) {
		cx.gs.mp_object.game_end_running = 0;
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
		for k in 1..player_count {
			let id = cx.gs.players[k as usize].id;
			if k != cx.ui.screen_player() && player_is_human(cx.gs, id) && player_in_game(cx.gs, id)
			{
				cx.gs.quit_game = 0;
				cx.gs.back_to_menu = 0;
			}
		}
	}
	let mut winner = -1;
	let mut best = f64::from(*float_minus_1.get());
	let mut k = player_count - 1;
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
	cx.gs.game.end_kind = Game::end_retirement;
	cx.gs.game.winner = winner;
	if was == Game::end_none {
		if is_multiplayer(cx.gs) {
			cx.ui.close(cx.gs, cx.es);
		}
		end(cx, Game::end_retirement, winner);
	}
	if cx.gs.quit_game == 0 {
		cx.ui.set_turn_waiting(false);
		let screen = cx.ui.screen_player();
		Player::check_elimination(cx, screen, -1, 0, true);
		cx.gs.game.end_kind = Game::end_none;
	}
}
