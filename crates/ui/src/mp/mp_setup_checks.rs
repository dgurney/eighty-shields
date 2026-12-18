//! The checks before Launch, each a popup of the script's key where the
//! slots do not allow the game, and whether they do; and the world's size
//! made large enough for the players.

use civ3_engine::regions::WindowId;
use civ3_game::net::mp_player;

use crate::mp::{human_leader, offline, session};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer_state::layer_local_id;
use crate::net::mp_setup;
use crate::popup::BasePopup;
use crate::popup::popup::popup_form;
use crate::state::UiCx;

const STR_MP_HOTSEAT_PLAYER_IN_NORMAL_GAME: &[u8] = b"MP_HOTSEAT_PLAYER_IN_NORMAL_GAME";
const STR_MP_NO_AI_IN_TURNLESS: &[u8] = b"MP_NO_AI_IN_TURNLESS";
const STR_MP_NO_EXIT: &[u8] = b"MP_NO_EXIT";
const STR_MP_NO_SAME_RACES: &[u8] = b"MP_NO_SAME_RACES";
const STR_MP_NOT_EVERYONE_READY: &[u8] = b"MP_NOT_EVERYONE_READY";
const STR_MP_OTHER_PLAYERS_CONNECTED: &[u8] = b"MP_OTHER_PLAYERS_CONNECTED";
const STR_MP_TOO_MANY_PLAYERS: &[u8] = b"MP_TOO_MANY_PLAYERS";
const STR_MP_TWO_PLAYERS_WITH_SAME_NUMBER: &[u8] = b"MP_TWO_PLAYERS_WITH_SAME_NUMBER";

/// The script's popup of `key` shown on `popup`.
fn refuse_on(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8]) {
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::start_popup(cx, popup, &script, key, -1, None, 0, None);
	BasePopup::exec(cx, popup, 0, None);
}

/// The same on the game's popup form.
fn refuse(cx: &mut UiCx<'_>, key: &[u8]) {
	let popup = popup_form(cx);
	refuse_on(cx, popup, key);
}

fn plays(kind: i32) -> bool {
	kind == mp_player::REMOTE || kind == mp_player::AI || kind == mp_player::PERSON
}

/// Whether Launch's countdown has run more than 7 s.
fn launch_timed_out(s: &NetSetupWindow) -> bool {
	s.counting_down != 0
		&& civ3_core::timer::milliseconds().wrapping_sub(s.countdown_began as u32) > 7000
}

fn kind(cx: &UiCx<'_>, k: i32) -> i32 {
	cx.ui.net.record(k as u32).kind
}

impl NetSetupWindow {
	/// (0x00496610) Every machine's setup received, not in a scenario or a
	/// loaded game, nor within 7 s of Launch (MP_NO_EXIT where `tell`).
	pub fn can_exit(cx: &mut UiCx<'_>, id: WindowId, tell: u8) -> u8 {
		let session_data = session(cx, id);
		let mut ok = true;
		let mut k = 2;
		while k <= 8 && ok {
			if session_data.ready[k] == 0
				&& (session_data.from_save != 0 || session_data.sends_scenario != 0)
			{
				ok = false;
			}
			k += 1;
		}
		if launch_timed_out(session_data) {
			ok = false;
		} else if ok {
			return 1;
		}
		if tell != 0 {
			refuse(cx, STR_MP_NO_EXIT);
		}
		u8::from(ok)
	}

	/// (0x00493140) Every host ready (MP_NOT_EVERYONE_READY where `tell`).
	pub fn check_all_ready(cx: &mut UiCx<'_>, tell: u8) -> bool {
		if offline(cx) {
			return true;
		}
		for k in 1..=8 {
			let record = cx.ui.net.record(k);
			if record.kind == mp_player::REMOTE && record.ready == 0 {
				if tell != 0 {
					refuse(cx, STR_MP_NOT_EVERYONE_READY);
				}
				return false;
			}
		}
		true
	}

	/// (0x00493c60) No AI in a turnless game (MP_NO_AI_IN_TURNLESS).
	pub fn check_valid_ai(cx: &mut UiCx<'_>) -> bool {
		if cx.ui.net.mp_setup.game_type != mp_setup::TURNLESS {
			return true;
		}
		for k in 2..=8 {
			if kind(cx, k) == mp_player::AI {
				refuse(cx, STR_MP_NO_AI_IN_TURNLESS);
				return false;
			}
		}
		true
	}

	/// (0x00493d80) No two players of the same number.
	pub fn check_valid_player_numbers(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		if !human_leader(cx) && session(cx, id).from_save == 0 {
			return true;
		}
		let mut taken = 0u32;
		for k in 1..=8 {
			let record = cx.ui.net.record(k);
			if record.kind != mp_player::REMOTE && record.kind != mp_player::AI {
				continue;
			}
			let p = record.player;
			let bit = 1u32 << (p as u32 & 31);
			if p > 0 && taken & bit != 0 {
				refuse(cx, STR_MP_TWO_PLAYERS_WITH_SAME_NUMBER);
				return false;
			}
			taken |= bit;
		}
		true
	}

	/// (0x00493cc0) No two players of the same civilization
	/// (MP_NO_SAME_RACES).
	pub fn check_valid_races(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		if session(cx, id).from_save != 0 {
			return true;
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
					refuse(cx, STR_MP_NO_SAME_RACES);
					return false;
				}
			}
		}
		true
	}

	/// (0x0048dc10) No person's slot in a network game
	/// (MP_HOTSEAT_PLAYER_IN_NORMAL_GAME), and no other machine in a hotseat
	/// or e-mail game (MP_OTHER_PLAYERS_CONNECTED).
	pub fn check_hotseat_players(cx: &mut UiCx<'_>) -> bool {
		let popup = popup_form(cx);
		if !offline(cx) {
			for k in 1..=8 {
				if kind(cx, k) == mp_player::PERSON {
					refuse_on(cx, popup, STR_MP_HOTSEAT_PLAYER_IN_NORMAL_GAME);
					return false;
				}
			}
			return true;
		}
		for k in 1..=8 {
			let mut local = cx.ui.screen_player();
			if cx.gs.mp_peer.use_network_player_id != 0 {
				local = 0;
				let mine = layer_local_id(cx);
				let mut m = 1;
				while m <= mp_player::MACHINES as i32 && local == 0 {
					if cx.ui.net.record(m as u32).id == mine {
						local = m;
					}
					m += 1;
				}
			}
			if k == local {
				continue;
			}
			let record = cx.ui.net.record(k as u32);
			if record.id != 0 || record.kind == mp_player::REMOTE {
				refuse_on(cx, popup, STR_MP_OTHER_PLAYERS_CONNECTED);
				return false;
			}
		}
		true
	}

	/// (0x0048dba0) Not more players than the scenario's leaders or eight
	/// (MP_TOO_MANY_PLAYERS).
	pub fn check_player_count(cx: &mut UiCx<'_>) -> bool {
		let count = (1..=8)
			.filter(|&k| {
				let kind = kind(cx, k);
				kind != mp_player::OPEN && kind != mp_player::CLOSED
			})
			.count() as i32;
		let most = if human_leader(cx) {
			cx.gs.scenario.leader_count
		} else {
			8
		};
		if count <= most {
			return true;
		}
		refuse(cx, STR_MP_TOO_MANY_PLAYERS);
		false
	}

	/// (0x004965a0) Every machine's setup received but by e-mail
	/// (MP_NO_EXIT).
	pub fn check_load_complete(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if cx.ui.net.mp_setup.game_type == mp_setup::EMAIL {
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
			refuse(cx, STR_MP_NO_EXIT);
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
				kind != mp_player::CLOSED && kind != mp_player::OPEN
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
