//! The checks before Launch, each a popup of the script's key where the
//! slots do not allow the game, and whether they do; and the world's size
//! made large enough for the players.

use civ3_engine::regions::WindowId;
use civ3_game::net::mp_player;

use crate::mp::{human_leader, offline, session};
use crate::mp_setup_screen::MpSession;
use crate::net::layer_state::layer_local_id;
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::state::UiCx;

civ3_base::string!(str_mp_hotseat_player_in_normal_game = b"MP_HOTSEAT_PLAYER_IN_NORMAL_GAME");
civ3_base::string!(str_mp_no_ai_in_turnless = b"MP_NO_AI_IN_TURNLESS");
civ3_base::string!(str_mp_no_exit = b"MP_NO_EXIT");
civ3_base::string!(str_mp_no_same_races = b"MP_NO_SAME_RACES");
civ3_base::string!(str_mp_not_everyone_ready = b"MP_NOT_EVERYONE_READY");
civ3_base::string!(str_mp_other_players_connected = b"MP_OTHER_PLAYERS_CONNECTED");
civ3_base::string!(str_mp_too_many_players = b"MP_TOO_MANY_PLAYERS");
civ3_base::string!(str_mp_two_players_with_same_number = b"MP_TWO_PLAYERS_WITH_SAME_NUMBER");

/// The script's popup of `key` shown on `popup`.
fn refuse_on(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8]) {
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::set_script_text(cx, popup, &script, key, -1, None, 0, None);
	Popup::show(cx, popup, 0, None);
}

/// The same on the game's popup form.
fn refuse(cx: &mut UiCx<'_>, key: &[u8]) {
	let popup = get_popup_form(cx);
	refuse_on(cx, popup, key);
}

fn plays(kind: i32) -> bool {
	kind == mp_player::remote || kind == mp_player::ai || kind == mp_player::person
}

/// Whether Launch's countdown has run more than 7 s.
fn launch_timed_out(s: &MpSession) -> bool {
	s.counting_down != 0
		&& civ3_core::timer::milliseconds().wrapping_sub(s.countdown_began as u32) > 7000
}

fn kind(cx: &UiCx<'_>, k: i32) -> i32 {
	cx.ui.net.record(k as u32).kind
}

impl MpSession {
	/// (0x00496610) Every machine's setup received, not in a scenario or a
	/// loaded game, nor within 7 s of Launch (MP_NO_EXIT where `tell`).
	pub fn check_exit(cx: &mut UiCx<'_>, id: WindowId, tell: u8) -> u8 {
		let s = session(cx, id);
		let mut ok = true;
		let mut k = 2;
		while k <= 8 && ok {
			if s.ready[k] == 0 && (s.from_save != 0 || s.sends_scenario != 0) {
				ok = false;
			}
			k += 1;
		}
		if launch_timed_out(s) {
			ok = false;
		} else if ok {
			return 1;
		}
		if tell != 0 {
			refuse(cx, str_mp_no_exit.get());
		}
		u8::from(ok)
	}

	/// (0x00493140) Every host ready (MP_NOT_EVERYONE_READY where `tell`).
	pub fn check_ready(cx: &mut UiCx<'_>, id: WindowId, tell: u8) -> u8 {
		if offline(cx) {
			return 1;
		}
		for k in 1..=8 {
			let r = cx.ui.net.record(k);
			if r.kind == mp_player::remote && r.ready == 0 {
				if tell != 0 {
					refuse(cx, str_mp_not_everyone_ready.get());
				}
				return 0;
			}
		}
		1
	}

	/// (0x00493c60) No AI in a game of type 2 (MP_NO_AI_IN_TURNLESS).
	pub fn check_turnless_ai(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if cx.ui.net.mp_setup.game_type != 2 {
			return 1;
		}
		for k in 2..=8 {
			if kind(cx, k) == mp_player::ai {
				refuse(cx, str_mp_no_ai_in_turnless.get());
				return 0;
			}
		}
		1
	}

	/// (0x00493d80) No two players of the same number.
	pub fn check_numbers(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if !human_leader(cx) && session(cx, id).from_save == 0 {
			return 1;
		}
		let mut taken = 0u32;
		for k in 1..=8 {
			let r = cx.ui.net.record(k);
			if r.kind != mp_player::remote && r.kind != mp_player::ai {
				continue;
			}
			let p = r.player;
			let bit = 1u32 << (p as u32 & 31);
			if p > 0 && taken & bit != 0 {
				refuse(cx, str_mp_two_players_with_same_number.get());
				return 0;
			}
			taken |= bit;
		}
		1
	}

	/// (0x00493cc0) No two players of the same civilization
	/// (MP_NO_SAME_RACES).
	pub fn check_races(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if session(cx, id).from_save != 0 {
			return 1;
		}
		let count = cx.gs.scenario.civilization_count;
		for i in 1..=8 {
			let a = cx.ui.net.record(i as u32).clone();
			if !plays(a.kind) || i + 1 > 8 {
				continue;
			}
			for j in i + 1..=8 {
				let b = cx.ui.net.record(j as u32);
				if plays(b.kind) && a.civ == b.civ && a.civ < count {
					refuse(cx, str_mp_no_same_races.get());
					return 0;
				}
			}
		}
		1
	}

	/// (0x0048dc10) No person's slot in a network game
	/// (MP_HOTSEAT_PLAYER_IN_NORMAL_GAME), and no other machine in a hotseat
	/// or e-mail game (MP_OTHER_PLAYERS_CONNECTED).
	pub fn check_people(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let popup = get_popup_form(cx);
		if !offline(cx) {
			for k in 1..=8 {
				if kind(cx, k) == mp_player::person {
					refuse_on(cx, popup, str_mp_hotseat_player_in_normal_game.get());
					return 0;
				}
			}
			return 1;
		}
		for k in 1..=8 {
			let mut local = cx.ui.screen_player();
			if cx.gs.mp_object.unknown_1c != 0 {
				local = 0;
				let mine = layer_local_id(cx);
				let mut m = 1;
				while m <= mp_player::machines as i32 && local == 0 {
					if cx.ui.net.record(m as u32).id == mine {
						local = m;
					}
					m += 1;
				}
			}
			if k == local {
				continue;
			}
			let r = cx.ui.net.record(k as u32);
			if r.id != 0 || r.kind == mp_player::remote {
				refuse_on(cx, popup, str_mp_other_players_connected.get());
				return 0;
			}
		}
		1
	}

	/// (0x0048dba0) Not more players than the scenario's leaders or eight
	/// (MP_TOO_MANY_PLAYERS).
	pub fn check_player_count(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		let count = (1..=8)
			.filter(|&k| {
				let kind = kind(cx, k);
				kind != mp_player::open && kind != mp_player::closed
			})
			.count() as i32;
		let most = if human_leader(cx) {
			cx.gs.scenario.leader_count
		} else {
			8
		};
		if count <= most {
			return 1;
		}
		refuse(cx, str_mp_too_many_players.get());
		0
	}

	/// (0x004965a0) Every machine's setup received but by e-mail
	/// (MP_NO_EXIT).
	pub fn check_all_received(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if cx.ui.net.mp_setup.game_type == 4 {
			return 1;
		}
		let s = session(cx, id);
		let mut ok = true;
		let mut k = 2;
		while k <= 8 && ok {
			if s.ready[k] == 0 {
				ok = false;
			}
			k += 1;
		}
		if !ok {
			refuse(cx, str_mp_no_exit.get());
		}
		u8::from(ok)
	}

	/// (0x00495f00) The world's size made large enough for the players: at
	/// least the second for more than four, the third for more than six.
	pub fn fit_world_size(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.gs.scenario.sections_loaded[1] != 0
			|| session(cx, id).from_save != 0
			|| cx.ui.net.mp_setup.game_kind == 3
		{
			return;
		}
		let count = (1..=8)
			.filter(|&k| {
				let kind = kind(cx, k);
				kind != mp_player::closed && kind != mp_player::open
			})
			.count();
		let size = &mut cx.ui.net.mp_setup.world_size;
		let mut s = *size;
		if count > 4 {
			if s <= 1 {
				s = 1;
			}
			*size = s;
		}
		if count > 6 {
			if s <= 2 {
				s = 2;
			}
			*size = s;
		}
	}
}
