//! The setup screen's input: the mouse's hovers, the wheel, the scroll
//! bars, the rules' check boxes, the keys, the clicks and Launch, and
//! Game* Limits.

use civ3_base::crt::strings::{read_decimal, write_decimal};
use civ3_base::literals::source::str_zero;
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::net::message::{MessageHead, MessageKind, guaranteed, head_size, to_all};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;

use crate::dispatch;
use crate::engine::form::Window;
use crate::main_screen::MainScreen;
use crate::mp::mp_setup_session::mp_session_player_limit;
use crate::mp::{human_leader, inside, label, local_slot, offline, session};
use crate::mp_setup_screen::MpSession;
use crate::net::messages::Message;
use crate::net::setup_messages::SetupRecordsMessage;
use crate::picker::{Picker, PickerRef};
use crate::popup::popup::get_popup_form;
use crate::popup::{GamePopup, Popup};
use crate::source_literals::{
	mp_setup_rules, str_limit_advance, str_limit_city, str_limit_civ, str_limit_conquest,
	str_limit_domp, str_limit_domt, str_limit_elim, str_limit_goldcap, str_limit_kills,
	str_limit_turn, str_limit_vp, str_limit_vpcap, str_limit_vploc, str_limit_wonder,
	str_mp_no_load_while_loading,
};
use crate::state::UiCx;
use crate::text_field_group::TextFieldGroupState;

civ3_base::string!(str_limit_time = b"LIMIT_TIME");
civ3_base::string!(str_mp_change_session_name = b"MP_CHANGE_SESSION_NAME");
civ3_base::string!(str_mp_end_game_limits = b"MP_END_GAME_LIMITS");
civ3_base::string!(str_mp_end_game_limits_server = b"MP_END_GAME_LIMITS_SERVER");
civ3_base::string!(str_mp_no_kick_while_joining = b"MP_NO_KICK_WHILE_JOINING");
civ3_base::string!(str_mp_no_kick_while_loading = b"MP_NO_KICK_WHILE_LOADING");

/// The hover's sound, where the interface's sounds are on.
fn button_hover_sound(cx: &UiCx<'_>) {
	if civ3_engine::feedback::feedback_on(cx.es) != 0 {
		civ3_engine::feedback::feedback_play(civ3_base::literals::source::str_mouseoverleft.get());
	}
}

/// The most players: the map's, at most the civilizations less random.
fn player_limit(cx: &UiCx<'_>) -> i32 {
	let civs = cx.gs.scenario.civilization_count - 1;
	let map = cx.gs.scenario.map.civ_count;
	if map < civs { map } else { civs }
}

/// Whether the game's player `p` is in the game and not the barbarians:
/// its id's bit among `in_game`'s. A player past the last is in no game.
fn in_game_player(cx: &UiCx<'_>, in_game: u32, p: i32) -> bool {
	let Some(player) = cx.gs.players.get(p as usize) else {
		return false;
	};
	in_game & (1u32 << (player.id as u32 & 31)) != 0 && player.id != 0
}

/// A scenario leader's civilization, a leader past the scenario's taken as
/// a record of no civilization (0).
fn leader_civ(cx: &UiCx<'_>, k: i32) -> i32 {
	cx.gs
		.scenario
		.leaders
		.as_ref()
		.and_then(|leaders| leaders.get(k as u32 as usize))
		.map_or(0, |l| l.civ)
}

/// The machine's record (1 to 8, or the screen player).
fn own_record(cx: &UiCx<'_>) -> u32 {
	local_slot(cx) as u32
}

fn select(cx: &mut UiCx<'_>, picker: PickerRef, choice: i32) {
	Picker::select(cx, picker, choice);
}

/// A slot's civilization picker's choice of `civ`, random's where it is a
/// leader's random (-2 or -3); none where the slot has no picker.
fn choose_civ(cx: &mut UiCx<'_>, record: u32, picker: Option<PickerRef>, civ: i32) {
	cx.ui.net.record_mut(record).civ = civ;
	if let Some(picker) = picker {
		select(cx, picker, civ);
	}
	if civ == -2 || civ == -3 {
		let random = cx.gs.scenario.civilization_count;
		cx.ui.net.record_mut(record).civ = random;
		if let Some(picker) = picker {
			select(cx, picker, random);
		}
	}
}

/// The civilization's picker of the machine's own slot, `civs[local - 1]`:
/// the original's index past the eight runs on into the players' pickers,
/// which follow the civilizations'; slot 0's, the place before the first,
/// and those past the players' are none.
fn own_civ_picker(cx: &mut UiCx<'_>, id: WindowId, local: i32) -> Option<PickerRef> {
	let s = session(cx, id);
	match local - 1 {
		k @ 0..=7 => Some(s.civs[k as usize].picker),
		k @ 8..=15 => Some(s.players[(k - 8) as usize].picker),
		_ => None,
	}
}

impl MpSession {
	/// The mouse's move (0x0048f250): the hovers' flags set as the mouse
	/// comes over their spots (with the sound) and cleared as it leaves,
	/// the rules' hit on the host, the AI's and the people's numbers, and
	/// the game's name, whose change redraws the screen at once.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut changed = false;
		let old_rule = session(cx, id).unknown_73f44;
		let mut hover =
			|cx: &mut UiCx<'_>, flag: fn(&mut MpSession) -> &mut u8, over: bool, sound: bool| {
				let set = *flag(session(cx, id)) != 0;
				if over {
					if set {
						return;
					}
					if sound {
						button_hover_sound(cx);
					}
					*flag(session(cx, id)) = 1;
				} else {
					if !set {
						return;
					}
					*flag(session(cx, id)) = 0;
				}
				changed = true;
			};
		if !offline(cx) {
			let over = inside(&session(cx, id).own_row, x, y);
			hover(cx, |s| &mut s.unknown_62100, over, true);
		}
		let over = {
			let s = session(cx, id);
			inside(&s.unknown_rects[0], x, y) && s.from_save == 0
		};
		hover(cx, |s| &mut s.unknown_62102, over, true);
		let local = local_slot(cx);
		let number = session(cx, id).local_number_spot(local);
		hover(cx, |s| &mut s.unknown_62103, inside(&number, x, y), false);
		if is_multiplayer_host(cx.gs) {
			let rules = session(cx, id).unknown_rects[2];
			if !inside(&rules, x, y) {
				session(cx, id).unknown_73f44 = -1;
			}
			if inside(&rules, x, y) {
				MpSession::rules_hit(cx, id, x, y, 1);
			} else {
				let over = inside(&session(cx, id).unknown_rects[1], x, y);
				hover(cx, |s| &mut s.unknown_62101, over, true);
			}
			if session(cx, id).unknown_73f44 != old_rule {
				changed = true;
			}
			// The AI's and the people's numbers.
			let mut hit = false;
			for k in 0..9 {
				let kind = cx.ui.net.record(k as u32 + 1).kind;
				let spot = session(cx, id).number_spot(k);
				if (kind != mp_player::ai && kind != mp_player::person) || !inside(&spot, x, y) {
					continue;
				}
				if session(cx, id).unknown_73f50 != k {
					session(cx, id).unknown_73f50 = k;
					changed = true;
				}
				hit = true;
			}
			if !hit && session(cx, id).unknown_73f50 != -1 {
				session(cx, id).unknown_73f50 = -1;
				changed = true;
			}
		}
		// The game's name, whose change redraws the screen at once.
		let s = session(cx, id);
		let over_name = inside(&s.unknown_rects[4], x, y);
		if over_name != (s.unknown_6210f != 0) {
			s.unknown_6210f = u8::from(over_name);
			s.redraw = 1;
			return;
		}
		if changed {
			s.redraw = 1;
		}
	}

	/// The rules' hit (0x0048e450): a hover over a rule that may be changed
	/// marks it, a click turns it on or off; none hit, the game's mode is
	/// the mode picker's, or the victory's that the rules set (9 for
	/// several). With none set and no victory rule, the original's mode is
	/// the flag's whole argument (kept).
	pub fn rules_hit(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, hovering: i32) {
		let old_rule = session(cx, id).unknown_73f44;
		let scroll = session(cx, id).rules_scroll;
		let (victory_default, rules_default) = {
			let setup = &cx.gs.scenario.game_setup;
			(setup.default_victory_conditions, setup.use_default_rules)
		};
		let global = cx.ui.mp_session.id;
		for k in 0..18 {
			let rule = mp_setup_rules.get()[k as usize] as u32;
			let row = k % 9 - scroll;
			let mut editable = (victory_default != 0 && rule & 0x1001f != 0)
				|| (rules_default != 0 && rule & 0x6ffe0 != 0)
				|| cx.ui.net.mp_setup.game_kind == 3;
			if editable && rule == 0x20000 {
				editable = false;
			}
			if session(cx, global).from_save != 0 {
				editable = false;
			}
			if !(0..5).contains(&row) || !editable {
				continue;
			}
			let top = 0x1d0 + 23 * (row % 5);
			let bottom = top + 0x14;
			let left = if k < 9 { 0x17e } else { 0x2a0 };
			let right = left + 0xfc;
			if x < left || x > right || y > bottom || y < top {
				continue;
			}
			if hovering as u8 != 0 {
				if k == old_rule {
					return;
				}
				button_hover_sound(cx);
				let s = session(cx, id);
				s.unknown_73f44 = k;
				s.redraw = 1;
				return;
			}
			// The rule turned on or off.
			let rules = &mut cx.ui.net.mp_setup.rules;
			*rules = if *rules & rule != 0 {
				*rules & !rule
			} else {
				*rules | rule
			};
			session(cx, id).hosting = 1;
			play_sound_effect(&mut cx.rules(), 0xd);
			session(cx, id).redraw = 1;
			return;
		}
		let game = &mut cx.ui.net.mp_setup;
		let choice = game.game_kind;
		if choice != 0 {
			game.game_rules = choice;
		} else {
			let rules = game.rules;
			let victories = rules & 0x1001f != 0;
			let (mut mode, mut count) = (hovering, 0);
			for bit in 0..5 {
				if rules & (0x400 << bit) != 0 {
					mode = 4 + bit;
					count += 1;
				}
			}
			game.game_rules = if victories {
				match count {
					0 => 0,
					1 => mode,
					_ => 9,
				}
			} else if count == 1 {
				mode
			} else {
				9
			};
		}
		if session(cx, id).unknown_73f44 != old_rule {
			if session(cx, id).unknown_73f44 != -1 {
				button_hover_sound(cx);
			}
			session(cx, id).redraw = 1;
		}
	}

	/// The mouse's leave (0x0048f210): every hover cleared, the screen to be
	/// drawn again; it leaves 0xffffff00 in eax.
	pub fn mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		let s = session(cx, id);
		s.redraw = 1;
		s.unknown_73f44 = -1;
		s.unknown_73f50 = -1;
		s.unknown_62100 = 0;
		s.unknown_62102 = 0;
		s.unknown_62103 = 0;
		s.unknown_62101 = 0;
		s.unknown_6210f = 0;
		0xffffff00
	}

	/// A scroll bar's change (0x004931b0): `bar` 0 the messages', 1 the
	/// rules'.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) {
		if bar == 0 {
			session(cx, id).messages_scroll = position;
			let scroll = session(cx, id).messages_bar.id;
			crate::scroll_bar::ScrollBar::set_position(cx, scroll, position);
		} else if bar == 1 {
			session(cx, id).rules_scroll = position;
			let scroll = session(cx, id).rules_bar.id;
			crate::scroll_bar::ScrollBar::set_position(cx, scroll, position);
		}
		session(cx, id).redraw = 1;
	}

	/// The wheel over the rules or the messages (0x00493210).
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		let (rules, messages) = {
			let s = session(cx, id);
			(s.unknown_rects[2], s.unknown_rects[3])
		};
		if inside(&rules, x, y) {
			let bar = session(cx, id).rules_bar.id;
			let at = cx
				.ui
				.windows
				.part::<crate::scroll_bar::ScrollBar>(bar)
				.position;
			if delta < 0 {
				if at < 3 {
					dispatch::scroll_moved(cx, id, 1, at + 1);
				}
			} else if at > 0 {
				dispatch::scroll_moved(cx, id, 1, at - 1);
			}
		} else if inside(&messages, x, y) {
			let (bar, first, last) = {
				let s = session(cx, id);
				(s.messages_bar.id, s.first_message, s.last_message)
			};
			let at = cx
				.ui
				.windows
				.part::<crate::scroll_bar::ScrollBar>(bar)
				.position;
			if delta > 0 {
				if at > 0 {
					dispatch::scroll_moved(cx, id, 0, at - 1);
				}
			} else if at < (last - first + 0x100) % 256 {
				dispatch::scroll_moved(cx, id, 0, at + 1);
			}
		}
	}

	/// A key (0x0048b690): Return sends the chat's line, Escape drops this
	/// machine's player and leaves. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> u32 {
		if key == 0xd {
			MpSession::send_chat(cx, id);
		} else if key == 0x1b && {
			let local = local_slot(cx);
			session(cx, id).has_joined(local)
		} {
			// Escape: this machine's player dropped from the session, and
			// the screen left.
			let own = cx.ui.net.record(own_record(cx)).clone();
			MpSession::player_left(cx, id, own.name.view(), own.id);
			session(cx, id).result = 0;
			dispatch::end_modal(cx, id);
		}
		1
	}

	/// The left click (slot 0x74, 0x0048bdf0): the pickers closed; then, by
	/// its place, the names of this machine's player's leader, its
	/// readiness, its number, the game's name, Launch after the checks (a
	/// network game's setup and records sent to each machine, or a hotseat
	/// or e-mail game started), a rule, or an AI's or a person's number.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let in_game = cx.gs.game.player_bits;
		session(cx, id).unknown_73f3c = -1;
		let pickers = session(cx, id).pickers();
		let (settings, rows) = pickers.split_at(11);
		for &picker in settings {
			Picker::close(cx, picker);
		}
		// The original closes each slot's player's picker, then its
		// civilization's.
		for k in 0..8 {
			Picker::close(cx, rows[8 + k]);
			Picker::close(cx, rows[k]);
		}
		let own_ready = |cx: &UiCx<'_>| cx.ui.net.record(own_record(cx)).ready != 0;
		// The second button (0x7f0's): the names of this machine's player's
		// leader, who hosts it.
		let (name_rect, from_save) = {
			let s = session(cx, id);
			(s.unknown_rects[0], s.from_save)
		};
		if !own_ready(cx) && inside(&name_rect, x, y) && from_save == 0 {
			let local = local_slot(cx);
			MpSession::name_leader(cx, id, local);
			let own = own_record(cx);
			cx.ui.net.record_mut(own).kind = mp_player::remote;
		}
		// The local row's mark: ready, or not, which the others are told
		// of; not within 7 s of Launch.
		let own_row = session(cx, id).own_row;
		if !offline(cx) && inside(&own_row, x, y) {
			let (counting, began) = {
				let s = session(cx, id);
				(s.counting_down, s.countdown_began)
			};
			if counting != 0 && civ3_core::timer::milliseconds().wrapping_sub(began as u32) > 7000 {
				return;
			}
			let own = own_record(cx);
			let ready = cx.ui.net.record(own).ready;
			cx.ui.net.record_mut(own).ready = u8::from(ready == 0);
			play_sound_effect(&mut cx.rules(), 0xd);
			let local = local_slot(cx);
			MpSession::send_player(cx, id, local, 1);
		}
		// The local player's number: the next of a loaded game's players, or
		// of a scenario's leaders with its civilization.
		let local = local_slot(cx);
		let number = session(cx, id).local_number_spot(local);
		let from_save = session(cx, id).from_save != 0;
		if !own_ready(cx) && (human_leader(cx) || from_save) && inside(&number, x, y) {
			let own = own_record(cx);
			if from_save {
				let old = cx.ui.net.record(own).player;
				cx.ui.net.record_mut(own).player = next_player(old + 1);
				loop {
					let player = cx.ui.net.record(own).player;
					if in_game_player(cx, in_game, player) {
						let main = cx.ui.main_screen.id;
						cx.ui.windows.part_mut::<MainScreen>(main).screen_player = player;
						break;
					}
					if player == old {
						return;
					}
					let mut next = player + 1;
					if next == 32 {
						next = 1;
					}
					cx.ui.net.record_mut(own).player = next;
				}
			} else {
				let r = cx.ui.net.record_mut(own);
				if r.player >= player_limit_of(cx) {
					cx.ui.net.record_mut(own).player = 0;
				}
				let r = cx.ui.net.record_mut(own);
				r.player += 1;
				let player = r.player;
				let civ = leader_civ(cx, player - 1);
				let local = local_slot(cx);
				let picker = own_civ_picker(cx, id, local);
				choose_civ(cx, own, picker, civ);
			}
			let local = local_slot(cx);
			session(cx, id).set_owes_record(local as usize);
		}
		if !is_multiplayer_host(cx.gs) {
			return;
		}
		// The game's name, from a popup, its spaces made underscores.
		let name_rect = session(cx, id).unknown_rects[4];
		if inside(&name_rect, x, y) {
			let popup = get_popup_form(cx);
			let mut entered = true;
			loop {
				let script = cx.ui.script_path.view().to_vec();
				let address = cx.ui.net.mp_setup.session_address;
				Popup::set_text_key(
					cx,
					popup,
					&script,
					str_mp_change_session_name.get(),
					0x16,
					Some(address.view()),
					0x44,
				);
				if Popup::show(cx, popup, 0, None) != 0 {
					entered = false;
					break;
				}
				if cx.es.entered_text[0].size() != 0 {
					break;
				}
			}
			if entered {
				let text = &mut cx.es.entered_text[0];
				for k in 0..text.size() {
					if text.data()[k] == b' ' {
						text.data_mut()[k] = b'_';
					}
				}
				let name = cx.es.entered_text[0].view().to_vec();
				cx.ui.net.mp_setup.session_address.assign(&name);
				session(cx, id).hosting = 1;
			}
		}
		// Launch (0x188's button), where the checks pass.
		let (launch, counting) = {
			let s = session(cx, id);
			(s.unknown_rects[1], s.counting_down)
		};
		if inside(&launch, x, y) && counting == 0 {
			if MpSession::check_exit(cx, id, 0) == 0
				|| MpSession::check_ready(cx, id, 1) == 0
				|| MpSession::check_turnless_ai(cx, id) == 0
				|| MpSession::check_numbers(cx, id) == 0
				|| MpSession::check_races(cx, id) == 0
				|| MpSession::check_people(cx, id) == 0
				|| MpSession::check_player_count(cx, id) == 0
				|| MpSession::check_all_received(cx, id) == 0
			{
				return;
			}
			let main = cx.ui.main_screen.id;
			MainScreen::reset_units(cx, main);
			if !offline(cx) {
				MpSession::launch(cx, id);
			} else {
				// A hotseat or e-mail game starts at once.
				if cx.ui.net.mp_setup.game_kind == 3 {
					cx.ui.net.mp_setup.ocean_coverage = 4;
				}
				MpSession::start_game(cx, id);
				session(cx, id).result = 1;
				let popup = get_popup_form(cx);
				if Window::shown(cx, popup) != 0 {
					let popup = get_popup_form(cx);
					dispatch::close(cx, popup);
				}
				dispatch::end_modal(cx, id);
			}
		}
		let rules = session(cx, id).unknown_rects[2];
		if !own_ready(cx) && inside(&rules, x, y) {
			MpSession::rules_hit(cx, id, x, y, 0);
		}
		// The AI's and the people's numbers, in a loaded game or a scenario
		// of leaders, or a hotseat or e-mail game: the next number, and its
		// civilization. A hotseat or e-mail game without the scenario's LEAD
		// records (the default rules have none) would take it from their
		// null array: the original's click on such a row's strip faults at
		// the new number times 0x6c less 0x14 (0x0048d0f2). The click is
		// ignored instead, where no number is drawn and no game exists yet.
		let from_save = session(cx, id).from_save != 0;
		if !from_save && !human_leader(cx) && !offline(cx) {
			return;
		}
		if !from_save && cx.gs.scenario.leaders.is_none() {
			return;
		}
		if own_ready(cx) {
			return;
		}
		for k in 0..8 {
			let slot = k as u32 + 1;
			let kind = cx.ui.net.record(slot).kind;
			let spot = session(cx, id).number_spots[k];
			if (kind != mp_player::ai && kind != mp_player::person) || !inside(&spot, x, y) {
				continue;
			}
			if !from_save {
				if cx.ui.net.record(slot).player >= player_limit(cx) {
					cx.ui.net.record_mut(slot).player = 0;
				}
				cx.ui.net.record_mut(slot).player += 1;
			} else {
				if cx.ui.net.record(slot).player == player_limit(cx) {
					cx.ui.net.record_mut(slot).player = 0;
				}
				let start = cx.ui.net.record(slot).player;
				cx.ui.net.record_mut(slot).player = next_player(start + 1);
				let mut done = false;
				loop {
					let p = cx.ui.net.record(slot).player;
					if in_game_player(cx, in_game, p) {
						break;
					}
					if p == start {
						done = true;
						break;
					}
					let mut next = p + 1;
					if p + 1 == 32 {
						next = 1;
					}
					cx.ui.net.record_mut(slot).player = next;
				}
				if done {
					return;
				}
			}
			let player = cx.ui.net.record(slot).player;
			let civ = if from_save {
				cx.gs.players[player as usize].race
			} else {
				leader_civ(cx, player - 1)
			};
			let picker = session(cx, id).civs[k].picker;
			choose_civ(cx, slot, Some(picker), civ);
			session(cx, id).owes_record[k + 1] = 1;
		}
	}

	/// A network game's Launch: every machine has its files; then the
	/// players' count, the world's size for them, the setup and each
	/// machine's records sent, the setup closed, and the players told.
	fn launch(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 2..=8 {
			let s = session(cx, id);
			if s.owes_scenario[k] != 0
				|| (s.sends_scenario != 0 && s.joined[k] != 0 && s.ready[k] == 0)
			{
				let popup = get_popup_form(cx);
				let script = cx.ui.script_path.view().to_vec();
				Popup::form_set_text(
					cx,
					popup,
					&script,
					str_mp_no_load_while_loading.get(),
					-1,
					None,
					0,
					None,
				);
				Popup::show(cx, popup, 0, None);
				return;
			}
		}
		let hosts = (1..=8)
			.filter(|&k| cx.ui.net.record(k).kind == mp_player::remote)
			.count() as i32;
		cx.ui.net.mp_setup.machine_count = hosts;
		MpSession::fit_world_size(cx, id);
		MpSession::send_game_setup(cx, id, 0);
		if session(cx, id).sends_scenario != 0 && human_leader(cx) {
			// The leaders' civilizations, the original's taking the leader
			// before the one it tests (kept); a leader past the scenario's
			// tested has no civilization.
			for k in 1..=8 {
				let player = cx.ui.net.record(k).player;
				if leader_civ(cx, player) > 0 {
					let civ = leader_civ(cx, player - 1);
					cx.ui.net.record_mut(k).civ = civ;
				}
			}
		}
		for k in 1..=8 {
			if cx.ui.net.record(k).id == 0 {
				continue;
			}
			// The message's records, constructed with it, take every
			// record; the original constructs them anew before each copy and
			// ends them after each send, with an empty destructor.
			let mut state = SetupRecordsMessage::default();
			let size = SetupRecordsMessage::size();
			crate::net::message::make(cx, &mut state.head, MessageKind::setup_records, size, 0, 0);
			for (j, record) in state.records.iter_mut().enumerate() {
				*record = cx.ui.net.record(j as u32).clone();
			}
			let body = state.body();
			crate::net::layer_state::message_send(cx, k as i32, &mut state.head, &body, guaranteed);
		}
		let mut closing = MessageHead::default();
		crate::net::message::make(
			cx,
			&mut closing,
			MessageKind::setup_countdown,
			head_size,
			0,
			0,
		);
		crate::net::layer_state::message_send(cx, to_all, &mut closing, &[], guaranteed);
		for offset in [0xb4, 0xb8] {
			let text = label(cx, offset);
			cx.es.temp_str.data_mut()[0] = 0;
			cx.es.temp_str.assign(&text);
			let black = civ3_engine::graphics::drawing_helpers::color_from_rgb(0, 0, 0);
			let line = cx.es.temp_str.view().to_vec();
			MpSession::add_line(cx, id, &line, black);
			session(cx, id).redraw = 1;
		}
		let s = session(cx, id);
		s.counting_down = 1;
		s.countdown_began = civ3_core::timer::milliseconds() as i32;
	}

	/// The right click (slot 0x80, 0x0048d200): the local player's number,
	/// or an AI's or a person's, back by one.
	pub fn on_right_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let in_game = cx.gs.game.player_bits;
		let own_ready = |cx: &UiCx<'_>| cx.ui.net.record(own_record(cx)).ready != 0;
		// The local player's number back by one: the previous of a loaded
		// game's players, or of a scenario's leaders with its civilization.
		let local = local_slot(cx);
		let number = session(cx, id).local_number_spot(local);
		let from_save = session(cx, id).from_save != 0;
		if !own_ready(cx) && (human_leader(cx) || from_save) && inside(&number, x, y) {
			let own = own_record(cx);
			let old = cx.ui.net.record(own).player;
			let player = if old > 1 {
				old - 1
			} else if from_save {
				31
			} else {
				player_limit(cx)
			};
			cx.ui.net.record_mut(own).player = player;
			let mut done = true;
			if from_save {
				loop {
					let player = cx.ui.net.record(own).player;
					if in_game_player(cx, in_game, player) {
						let main = cx.ui.main_screen.id;
						cx.ui.windows.part_mut::<MainScreen>(main).screen_player = player;
						break;
					}
					if player == old {
						done = false;
						break;
					}
					let mut previous = player - 1;
					if previous == 0 {
						previous = 31;
					}
					cx.ui.net.record_mut(own).player = previous;
				}
			} else {
				let civ = leader_civ(cx, player - 1);
				let local = local_slot(cx);
				let picker = own_civ_picker(cx, id, local);
				choose_civ(cx, own, picker, civ);
			}
			if !done {
				return;
			}
			let local = local_slot(cx);
			session(cx, id).set_owes_record(local as usize);
		}
		if !is_multiplayer_host(cx.gs) {
			return;
		}
		if !human_leader(cx) && !offline(cx) && !from_save {
			return;
		}
		let local = crate::net::layer_state::local_player_slot(cx);
		if cx.ui.net.record(local as u32).ready != 0 {
			return;
		}
		// Without LEAD records the original reads their null array here too
		// (0x0048db34) and faults; the click is ignored, as the left
		// click's.
		if !from_save && cx.gs.scenario.leaders.is_none() {
			return;
		}
		// The AI's and the people's numbers back by one, with their
		// civilizations.
		for k in 0..8 {
			let slot = k as u32 + 1;
			let kind = cx.ui.net.record(slot).kind;
			let spot = session(cx, id).number_spots[k];
			if (kind != mp_player::ai && kind != mp_player::person) || !inside(&spot, x, y) {
				continue;
			}
			if cx.ui.net.record(slot).player <= 1 {
				let limit = mp_session_player_limit(cx);
				cx.ui.net.record_mut(slot).player = limit + 1;
			}
			cx.ui.net.record_mut(slot).player -= 1;
			let player = cx.ui.net.record(slot).player;
			let civ = if from_save {
				cx.gs.players[player as usize].race
			} else {
				leader_civ(cx, player - 1)
			};
			let picker = session(cx, id).civs[k].picker;
			choose_civ(cx, slot, Some(picker), civ);
			session(cx, id).owes_record[k + 1] = 1;
		}
	}

	/// A button's command (slot 0xd4, 0x00491db0): Game Limits (0x10), the
	/// close box (0x11), which drops this machine's player and leaves, or
	/// the host's kick of the player in a row (0 to 7).
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0x10 {
			command_limits(cx, id);
		} else if button == 0x11 {
			// The close box, where this machine's player has joined: the
			// player dropped from the session, and the screen left.
			let local = local_slot(cx);
			if !session(cx, id).has_joined(local) {
				return;
			}
			let own = cx.ui.net.record(own_record(cx)).clone();
			MpSession::player_left(cx, id, own.name.view(), own.id);
			session(cx, id).result = 0;
			play_sound_effect(&mut cx.rules(), 1);
			dispatch::end_modal(cx, id);
		} else if button >= 0 {
			// The host's kick of the player in row `button`: where the
			// player has joined and every other machine is ready (or the
			// setup neither loads a game nor sends a scenario), unless more
			// than 7 s have passed since Launch; or more than 10 s after the
			// player joined. Otherwise a popup says why not.
			if !is_multiplayer_host(cx.gs) {
				return;
			}
			let k = (button + 1) as usize;
			let s = session(cx, id);
			let mut all = true;
			for m in 2..=8 {
				if all && s.ready[m] == 0 && (s.from_save != 0 || s.sends_scenario != 0) {
					all = false;
				}
			}
			let now = civ3_core::timer::milliseconds;
			let late = s.counting_down != 0 && now().wrapping_sub(s.countdown_began as u32) > 7000;
			let player_joined = s.has_joined(k as i32);
			let joined_at = if k < s.joined_at.len() {
				s.joined_at[k]
			} else {
				0
			};
			let kicks = (!late && all && player_joined)
				|| (joined_at > 0 && now().wrapping_sub(joined_at as u32) > 10000);
			if kicks {
				let record = cx.ui.net.record(k as u32).clone();
				MpSession::player_left(cx, id, record.name.view(), record.id);
				play_sound_effect(&mut cx.rules(), 0x25);
				return;
			}
			let popup = get_popup_form(cx);
			let script = cx.ui.script_path.view().to_vec();
			let key = if player_joined {
				str_mp_no_kick_while_loading.get()
			} else {
				str_mp_no_kick_while_joining.get()
			};
			dispatch::set_script_text(cx, popup, &script, key, -1, None, 0, None);
			Popup::show(cx, popup, 0, None);
		}
	}
}

/// The next player of a loaded game's numbers: one past the last (32) taken
/// as the first, where the original reads the player past the array and
/// runs on.
fn next_player(p: i32) -> i32 {
	if p >= 32 { 1 } else { p }
}

fn player_limit_of(cx: &UiCx<'_>) -> i32 {
	player_limit(cx)
}

/// A victory condition's limit: its key in the script, its entry's label,
/// and the least and most it takes.
struct Limit {
	key: &'static [u8],
	label: u32,
	least: i32,
	most: i32,
}

/// Game* Limits, unless this machine's player is ready: the limits' popup,
/// shown until it is closed. Only the host picks one to change (and only
/// with the default rules and victory conditions, or in game mode 3), in a
/// popup of its own: the turn limit 0 to 1000, the time and the points any
/// number from 0, the victory conditions kept in their ranges; 0 only as
/// "0", nothing below 0, and the turn limit unchanged out of its range. A
/// victory condition at -1 ends the popup instead. The settings are then
/// sent again (hosting). The entry's popup, a game popup, its key and its
/// label are in the frame, where the original has them.
fn command_limits(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.ui.net.record(own_record(cx)).ready != 0 {
		return;
	}
	let entry = cx.ui.windows.make::<GamePopup>(cx.es).id;
	GamePopup::construct(cx, entry);
	limits_body(cx, id, entry);
	GamePopup::destruct(cx, entry);
	cx.ui.windows.free(cx.es, entry);
}

fn limits_body(cx: &mut UiCx<'_>, id: WindowId, entry: WindowId) {
	let mut key_at = civ3_base::FixedString::<0x104>::new();
	let mut label_at = civ3_base::FixedString::<0x104>::new();
	let form = get_popup_form(cx);
	let limits: [Limit; 12] = [
		Limit {
			key: str_limit_elim.get(),
			label: 0xca0,
			least: 1,
			most: 10,
		},
		Limit {
			key: str_limit_city.get(),
			label: 0xca4,
			least: 2000,
			most: 50000,
		},
		Limit {
			key: str_limit_civ.get(),
			label: 0xca8,
			least: 5000,
			most: 500000,
		},
		Limit {
			key: str_limit_domt.get(),
			label: 0xcac,
			least: 15,
			most: 100,
		},
		Limit {
			key: str_limit_domp.get(),
			label: 0xcb0,
			least: 15,
			most: 100,
		},
		Limit {
			key: str_limit_wonder.get(),
			label: 0xcb4,
			least: 0,
			most: 100,
		},
		Limit {
			key: str_limit_kills.get(),
			label: 0xcb8,
			least: 0,
			most: 100,
		},
		Limit {
			key: str_limit_advance.get(),
			label: 0xcbc,
			least: 0,
			most: 100,
		},
		Limit {
			key: str_limit_conquest.get(),
			label: 0xcc0,
			least: 0,
			most: 1000,
		},
		Limit {
			key: str_limit_vploc.get(),
			label: 0xcc4,
			least: 0,
			most: 100,
		},
		Limit {
			key: str_limit_vpcap.get(),
			label: 0xcc8,
			least: 0,
			most: 10000,
		},
		Limit {
			key: str_limit_goldcap.get(),
			label: 0xccc,
			least: 0,
			most: 10000,
		},
	];
	// The victory conditions, the popup's choices 3 to 14: the eleven and
	// the gold for capture.
	let victory = |cx: &mut UiCx<'_>, k: usize| -> i32 {
		let game = &cx.ui.net.mp_setup;
		if k < 11 {
			game.victory[k]
		} else {
			game.gold_for_capture
		}
	};
	let set_victory = |cx: &mut UiCx<'_>, k: usize, v: i32| {
		let game = &mut cx.ui.net.mp_setup;
		if k < 11 {
			game.victory[k] = v;
		} else {
			game.gold_for_capture = v;
		}
	};
	// An entered number, where it is one: 0 only as "0", none below 0.
	let entered = |cx: &UiCx<'_>| -> Option<i32> {
		let text = &cx.es.entered_text[0];
		let n = read_decimal(text.data());
		let ok = if n == 0 {
			text.view() == str_zero.get()
		} else {
			n > 0
		};
		ok.then_some(n)
	};
	let script = cx.ui.script_path.view().to_vec();
	// The turn limit, the time and the points: the entry's key set by the
	// popup's own function or its virtual slot, the value in the screen's
	// text.
	let ask = |cx: &mut UiCx<'_>,
	           key: &[u8],
	           virtual_text: bool,
	           label_offset: u32,
	           value: i32,
	           most: i32|
	 -> i32 {
		if virtual_text {
			dispatch::set_script_text(cx, entry, &script, key, -1, None, Popup::cancel | 0x4, None);
		} else {
			Popup::form_set_text(cx, entry, &script, key, -1, None, Popup::cancel | 0x4, None);
		}
		let s = session(cx, id);
		s.text.data_mut()[0] = 0;
		write_decimal(s.text.data_mut(), value);
		let text = s.text.view().to_vec();
		let name = label(cx, label_offset);
		let choices = Popup::choices(cx, entry);
		TextFieldGroupState::add(cx, choices, Some(&name), Some(&text), 0x14);
		if Popup::show(cx, entry, 0, None) != 0 {
			return value;
		}
		match entered(cx) {
			Some(n) if n <= most => n,
			_ => value,
		}
	};
	loop {
		let game = cx.ui.net.mp_setup.clone();
		for k in 0..15u32 {
			let v = match k {
				0 => game.turn_limit,
				1 => game.victory_points,
				2 => game.time_limit,
				_ => victory(cx, (k - 3) as usize),
			};
			civ3_engine::graphics::snippets::text_param_int(cx.es, k, v);
		}
		let (victory_default, rules_default) = {
			let setup = &cx.gs.scenario.game_setup;
			(setup.default_victory_conditions, setup.use_default_rules)
		};
		let own = is_multiplayer_host(cx.gs)
			&& ((victory_default != 0 && rules_default != 0) || game.game_kind == 3);
		let key = if own {
			str_mp_end_game_limits_server.get()
		} else {
			str_mp_end_game_limits.get()
		};
		Popup::form_set_text(cx, form, &script, key, -1, None, Popup::cancel, None);
		let preset = if own { 0 } else { -1 };
		cx.ui.windows.part_mut::<Popup>(form).preset = preset;
		let host = is_multiplayer_host(cx.gs);
		let mut picked = Popup::show(cx, form, 0, None);
		if !host || preset == -1 {
			picked = -1;
		}
		if !is_multiplayer_host(cx.gs) {
			break;
		}
		match picked {
			0 => {
				let value = cx.ui.net.mp_setup.turn_limit;
				let value = ask(cx, str_limit_turn.get(), false, 0x758, value, 1000);
				cx.ui.net.mp_setup.turn_limit = value;
			}
			1 => {
				let value = cx.ui.net.mp_setup.time_limit;
				let value = ask(cx, str_limit_time.get(), false, 0x90, value, i32::MAX);
				cx.ui.net.mp_setup.time_limit = value;
			}
			2 => {
				let value = cx.ui.net.mp_setup.victory_points;
				let value = ask(cx, str_limit_vp.get(), true, 0x74c, value, i32::MAX);
				cx.ui.net.mp_setup.victory_points = value;
			}
			3..=14 => {
				let k = (picked - 3) as usize;
				let limit = &limits[k];
				key_at.assign(limit.key);
				label_at.assign(&label(cx, limit.label));
				let value = victory(cx, k);
				if value == -1 {
					break;
				}
				dispatch::set_script_text(
					cx,
					entry,
					&script,
					key_at.view(),
					-1,
					None,
					Popup::cancel | 0x4,
					None,
				);
				cx.es.temp_str.data_mut()[0] = 0;
				write_decimal(cx.es.temp_str.data_mut(), value);
				let text = cx.es.temp_str.view().to_vec();
				let choices = Popup::choices(cx, entry);
				TextFieldGroupState::add(cx, choices, Some(label_at.view()), Some(&text), 0x14);
				if Popup::show(cx, entry, 0, None) != 0 {
					continue;
				}
				let Some(n) = entered(cx) else {
					continue;
				};
				set_victory(cx, k, n.clamp(limit.least, limit.most));
			}
			_ => break,
		}
	}
	session(cx, id).hosting = 1;
}
