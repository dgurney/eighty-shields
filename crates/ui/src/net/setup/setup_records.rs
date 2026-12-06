//! The records' and the setup's changes that the setup's handler and the
//! setup screen share (`net::session`): the scenario's leaders, rules and
//! difficulty taken into them, a saved game's players matched, a slot
//! emptied, and the log's lines.

use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::biq::leader::Leader;
use civ3_game::net::mp_player;
use civ3_game::player::Player;
use civ3_game::state::GameState;

use crate::mp_setup_screen::MpSession;
use crate::net::mp_session::{host_left, kicked};
use crate::net::mp_setup::{Spill, spill_text};
use crate::picker::Picker;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

/// The scenario's leader `k`, where it has one.
fn leader(gs: &GameState, k: i32) -> Option<&Leader> {
	gs.scenario.leaders.as_ref()?.get(usize::try_from(k).ok()?)
}

/// The staging screen.
fn session<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MpSession {
	cx.ui.windows.part::<MpSession>(id)
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MpSession {
	cx.ui.windows.part_mut::<MpSession>(id)
}

/// A slot's entry of one of the screen's arrays by slot (0 to 8), where the
/// slot is one of them: this machine's slot is the screen player's where
/// the network object finds no machine's, and another machine's message
/// names one, either of which can be past them, where the original writes
/// past the array.
pub(crate) fn at_slot<T>(array: &mut [T], slot: i32) -> Option<&mut T> {
	usize::try_from(slot).ok().and_then(|k| array.get_mut(k))
}

/// This machine's record's slot (mp_local_player_slot, 0x00495ab0).
pub(crate) fn local_slot(cx: &UiCx<'_>) -> i32 {
	crate::net::state::local_slot(cx.gs, cx.ui)
}

impl MpSession {
	/// (MpSession::close_setup_pickers) Settings first, then
	/// each player's slot and civilization, in the order both received
	/// game's paths close their pickers.
	pub fn close_setup_pickers(cx: &mut UiCx<'_>, id: WindowId) {
		let (settings, players, civs) = {
			let s = session(cx, id);
			(
				s.settings.iter().map(|p| p.picker).collect::<Vec<_>>(),
				s.players.iter().map(|p| p.picker).collect::<Vec<_>>(),
				s.civs.iter().map(|p| p.picker).collect::<Vec<_>>(),
			)
		};
		for picker in settings {
			Picker::close(cx, picker);
		}
		for i in 0..mp_player::machines as usize {
			Picker::close(cx, players[i]);
			Picker::close(cx, civs[i]);
		}
	}
}

/// (0x00493e10, mp_records_take_leaders) Each LEAD record's name, where it
/// has one, and gender into the record of its player (1 on). A leader past
/// the 33 records (an edited scenario's) is taken into none, where the
/// original writes past them.
pub fn records_take_leaders(cx: &mut UiCx<'_>) {
	let n = cx.gs.scenario.leader_count;
	for k in 0..n {
		// The original tests the dword 0x70 bytes into the record, the next
		// record's custom_civ_data (0x00493e2e); past the last record that
		// reads out-of-bounds heap memory, so treat it as 0.
		if k + 1 >= n || leader(cx.gs, k + 1).is_none_or(|l| l.custom_civ_data == 0) {
			continue;
		}
		let Some(l) = leader(cx.gs, k) else {
			continue;
		};
		let (name, gender) = (l.name, l.gender);
		if (k + 1) as u32 >= mp_player::count {
			continue;
		}
		let r = cx.ui.net.record_mut((k + 1) as u32);
		if !name.view().is_empty() {
			r.name.assign(name.view());
		}
		r.gender = gender;
	}
}

impl MpSession {
	/// (0x00493ea0, mp_session_take_leader_civs) Each slot's civilization
	/// (1 to the civilizations less one and the map's count) from its
	/// leader where a person or the AI plays it, its picker chosen so, and
	/// this machine's record due. A record whose leader the scenario has
	/// not (another machine's record) takes none.
	pub fn take_leader_civs(cx: &mut UiCx<'_>, id: WindowId) {
		let mut k = 1u32;
		loop {
			let civs = cx.gs.scenario.civilization_count - 1;
			let map_civs = cx.gs.scenario.map.civ_count;
			if k as i32 > map_civs.min(civs) {
				break;
			}
			let at = k;
			k += 1;
			if at >= mp_player::count {
				continue;
			}
			let r = cx.ui.net.record(at);
			let kind = r.kind;
			if kind != mp_player::remote && kind != mp_player::ai && kind != mp_player::person {
				continue;
			}
			// The record's leader counts from 1 (0x00493eef: [leaders + 0x6c *
			// player - 0x14], the civ of the one before).
			let Some(civ) = leader(cx.gs, r.player.wrapping_sub(1)).map(|l| l.civ) else {
				continue;
			};
			let record_id = r.id;
			cx.ui.net.record_mut(at).civ = civ;
			if let Some(picker) = session(cx, id)
				.civs
				.get((at - 1) as usize)
				.map(|p| p.picker)
			{
				Picker::select(cx, picker, civ);
			}
			if record_id == cx.ui.net.mp_local_id
				&& let Some(owes) = at_slot(&mut session_mut(cx, id).owes_record, at as i32)
			{
				*owes = 1;
			}
		}
	}
}

/// (0x00493f40, mp_setup_take_game_rules) The scenario's GAME record's
/// limits and victory conditions into the setup.
pub fn setup_take_game_rules(cx: &mut UiCx<'_>) {
	let g = &cx.gs.scenario.game_setup;
	let s = &mut cx.ui.net.mp_setup;
	if g.use_time_limit != 0 {
		s.turn_limit = g.turn_limit;
		s.time_limit = g.minute_time_limit;
	}
	s.victory_points = g.victory_point_limit;
	// The GAME record's conditions from the cities' elimination count to the
	// special unit's points, then the gold for its capture.
	s.victory = [
		g.city_elimination_count,
		g.one_city_culture_win_limit,
		g.all_cities_culture_win_limit,
		g.domination_terrain_percent,
		g.domination_population_percent,
		g.wonder_vp,
		g.defeating_unit_vp,
		g.advancement_vp,
		g.city_conquest_vp,
		g.victory_location_vp,
		g.capture_special_unit_vp,
	];
	s.gold_for_capture = g.gold_for_capture;
}

impl MpSession {
	/// (0x00494000, mp_setup_take_rules_flags) The setup's rules from the
	/// GAME record's, unless it keeps the default rules and victory
	/// conditions; and every rule on for a saved game's start.
	pub fn take_rules_flags(cx: &mut UiCx<'_>, id: WindowId) {
		let g = &cx.gs.scenario.game_setup;
		let default_rules = g.use_default_rules != 0;
		if !(g.default_victory_conditions != 0 && default_rules) {
			// The victory conditions' bits (0x1001f) are the record's unless
			// it keeps the default conditions, the other rules' (0x6ffe0)
			// unless it keeps the default rules.
			let victory = (if g.default_victory_conditions != 0 {
				0
			} else {
				g.rules
			}) & 0x1001f;
			let others = (if default_rules { victory } else { g.rules }) & 0x6ffe0;
			cx.ui.net.mp_setup.rules = victory | others;
		}
		if session(cx, id).from_save != 0 {
			cx.gs.game.flags |= 0x3ffff;
		}
	}
}

/// (0x00494050, mp_setup_take_difficulty) The human leader's difficulty into
/// the setup, where it has one.
pub fn setup_take_difficulty(cx: &mut UiCx<'_>) {
	let first = cx.gs.scenario.first_human_player;
	let Some(d) = leader(cx.gs, first).map(|l| l.difficulty) else {
		return;
	};
	if d != Leader::default_difficulty {
		cx.ui.net.mp_setup.difficulty = d;
	}
}

impl MpSession {
	/// (0x00494070, mp_records_take_save_players) For a saved game's start,
	/// this machine's record takes the saved game's player whose leader's
	/// name is its own, and is due.
	pub fn take_save_players(cx: &mut UiCx<'_>, id: WindowId) {
		if session(cx, id).from_save == 0 {
			return;
		}
		let mut any = false;
		let bits = cx.gs.game.player_bits;
		let local = local_slot(cx);
		for p in 1..Player::count {
			let player_id = cx.gs.players[p as usize].id;
			if bits & bit(player_id) == 0 || player_id == 0 {
				continue;
			}
			let name = Player::leader_name(&mut cx.rules(), p as i32);
			let Some(record) = usize::try_from(local)
				.ok()
				.filter(|&k| k < mp_player::count as usize)
			else {
				continue;
			};
			if name.as_slice() != cx.ui.net.record(record as u32).name.view() {
				continue;
			}
			any = true;
			cx.ui.net.record_mut(record as u32).player = p as i32;
		}
		if any && let Some(owes) = at_slot(&mut session_mut(cx, id).owes_record, local) {
			*owes = 1;
		}
	}

	/// (0x00491590, mp_session_remove_player) The record of `slot` emptied
	/// and its widget closed; the screen ended where it is this machine's
	/// (kicked) or the host's (host_left, every record emptied). A slot
	/// past the setup's (another machine's message) empties nothing.
	pub fn remove_player(cx: &mut UiCx<'_>, id: WindowId, slot: i32) {
		if !(0..=mp_player::machines as i32).contains(&slot) {
			return;
		}
		let k = slot as usize;
		{
			let s = session_mut(cx, id);
			s.joined[k] = 0;
			s.joined_at[k] = !0;
		}
		crate::popup::popup::get_popup_form(cx);
		if slot < 1 {
			return;
		}
		if slot == local_slot(cx) && slot != 1 {
			let s = session_mut(cx, id);
			s.leaving = 1;
			s.result = kicked;
			crate::dispatch::end_modal(cx, id);
		}
		cx.ui.net.mp_setup.machine_count -= 1;
		cx.ui.net.record_mut(k as u32).reset();
		let widget = session(cx, id).slot_widget(k as u32);
		crate::dispatch::close(cx, widget);
		if slot == 1 {
			// The host gone: every record emptied, the setup's type reset.
			{
				let s = session_mut(cx, id);
				s.leaving = 1;
				s.joined[1] = 0;
				s.joined_at[1] = !0;
			}
			for r in 0..mp_player::records {
				cx.ui.net.record_mut(r).reset();
			}
			crate::net::setup_resets::game_type_reset(cx, true);
			session_mut(cx, id).result = host_left;
			crate::dispatch::end_modal(cx, id);
			return;
		}
		let s = session_mut(cx, id);
		s.hosting = 1;
		if s.leaving == 0 {
			s.redraw = 1;
		}
	}

	/// (0x00491460, mp_session_add_line) `text` added to the log's ring in
	/// `colour`, and the log's scroll bar shown to its end, or hidden while
	/// the lines shown are fewer than five.
	pub fn add_line(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], colour: u32) {
		// The ring's indices wrap as the original's `% 256` of a signed int.
		let wrap = |v: i32| v % 0x100;
		let s = session_mut(cx, id);
		let at = s.last_message as u32;
		// strcpy: a line past the field's 0x103 characters (a name's line of a
		// name of 0x104 bytes) runs on into the ring's next line, and from the
		// last over its padding (pad_72525, 0x72525, 3 bytes, which nothing
		// reads) into message_colors.
		let line = civ3_base::text::cstr::view(text);
		if at + 1 < MpSession::messages_count {
			let (first, rest) = s.messages.split_at_mut(at as usize + 1);
			spill_text(
				line,
				&mut [
					Spill::Bytes(&mut first[at as usize].chars),
					Spill::Bytes(&mut rest[0].chars),
				],
			);
		} else {
			let mut colors = [0u8; 0x400];
			for (k, colour) in s.message_colors.iter().enumerate() {
				colors[4 * k..4 * k + 4].copy_from_slice(&colour.to_le_bytes());
			}
			let last = &mut s.messages[at as usize].chars;
			spill_text(
				line,
				&mut [
					Spill::Bytes(last),
					Spill::Skip(s.pad_72525.len()),
					Spill::Bytes(&mut colors),
				],
			);
			for (k, colour) in s.message_colors.iter_mut().enumerate() {
				*colour =
					i32::from_le_bytes(colors[4 * k..4 * k + 4].try_into().expect("four bytes"));
			}
		}
		s.message_colors[at as usize] = colour as i32;
		s.message_lines[at as usize] = -1;
		let count = s.messages_scroll + 1;
		s.last_message = wrap(s.last_message + 1);
		s.messages_scroll = if count > 0xff { 0xff } else { count };
		let shown = wrap(s.last_message - s.first_message + 0x100);
		let bar = s.messages_bar.id;
		let scroll = s.messages_scroll;
		if shown < 5 {
			crate::dispatch::close(cx, bar);
			return;
		}
		// The original goes on to drop the first line shown where 0x100 or more
		// are (0x0049151f), which a count modulo 0x100 never is.
		ScrollBar::set_range(cx, bar, 0, shown);
		ScrollBar::set_position(cx, bar, scroll);
		crate::dispatch::open(cx, bar, 0);
		session_mut(cx, id).redraw = 1;
	}
}
