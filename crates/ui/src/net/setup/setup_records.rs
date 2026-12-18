//! The records' and the setup's changes that the setup's handler and the
//! setup screen share (`net::session`): the scenario's leaders, rules and
//! difficulty taken into them, a saved game's players matched, a slot
//! emptied, and the log's lines.

use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::biq::leader::LeaderInfo;
use civ3_game::net::mp_player;
use civ3_game::player::Leader;
use civ3_game::state::GameState;

use crate::mp_setup_screen::NetSetupWindow;
use crate::net::mp_session::{HOST_LEFT, KICKED};
use crate::picker::ComboBox;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

/// The scenario's leader `k`, where it has one.
fn leader(gs: &GameState, k: i32) -> Option<&LeaderInfo> {
	gs.scenario.leaders.as_ref()?.get(usize::try_from(k).ok()?)
}

/// The staging screen.
fn session<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a NetSetupWindow {
	cx.ui.windows.part::<NetSetupWindow>(id)
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetSetupWindow {
	cx.ui.windows.part_mut::<NetSetupWindow>(id)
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

impl NetSetupWindow {
	/// (NetSetupWindow::close_setup_pickers) Settings first, then
	/// each player's slot and civilization, in the order both received
	/// game's paths close their pickers.
	pub fn close_setup_pickers(cx: &mut UiCx<'_>, id: WindowId) {
		let (settings, players, civs) = {
			let session_data = session(cx, id);
			(
				session_data
					.settings
					.iter()
					.map(|p| p.picker)
					.collect::<Vec<_>>(),
				session_data
					.players
					.iter()
					.map(|p| p.picker)
					.collect::<Vec<_>>(),
				session_data
					.civs
					.iter()
					.map(|p| p.picker)
					.collect::<Vec<_>>(),
			)
		};
		for picker in settings {
			ComboBox::hide_list_box(cx, picker);
		}
		for i in 0..mp_player::MACHINES as usize {
			ComboBox::hide_list_box(cx, players[i]);
			ComboBox::hide_list_box(cx, civs[i]);
		}
	}
}

/// (0x00493e10, mp_records_take_leaders) Each LEAD record's name, where it
/// has one, and gender into the record of its player (1 on). A leader past
/// the 33 records (an edited scenario's) is taken into none, where the
/// original writes past them.
pub fn setup_scenario_leader_info(cx: &mut UiCx<'_>) {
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
		if (k + 1) as u32 >= mp_player::COUNT {
			continue;
		}
		let record = cx.ui.net.record_mut((k + 1) as u32);
		if !name.view().is_empty() {
			record.name.assign(name.view());
		}
		record.gender = gender;
	}
}

impl NetSetupWindow {
	/// (0x00493ea0, mp_session_take_leader_civs) Each slot's civilization
	/// (1 to the civilizations less one and the map's count) from its
	/// leader where a person or the AI plays it, its picker chosen so, and
	/// this machine's record due. A record whose leader the scenario has
	/// not (another machine's record) takes none.
	pub fn setup_scenario_players(cx: &mut UiCx<'_>, id: WindowId) {
		let mut k = 1u32;
		loop {
			let civs = cx.gs.scenario.civilization_count - 1;
			let map_civs = cx.gs.scenario.map.civ_count;
			if k as i32 > map_civs.min(civs) {
				break;
			}
			let at = k;
			k += 1;
			if at >= mp_player::COUNT {
				continue;
			}
			let record = cx.ui.net.record(at);
			let kind = record.kind;
			if kind != mp_player::REMOTE && kind != mp_player::AI && kind != mp_player::PERSON {
				continue;
			}
			// The record's leader counts from 1 (0x00493eef: [leaders + 0x6c *
			// player - 0x14], the civ of the one before).
			let Some(civ) = leader(cx.gs, record.player.wrapping_sub(1)).map(|l| l.civ) else {
				continue;
			};
			let record_id = record.id;
			cx.ui.net.record_mut(at).civ = civ;
			if let Some(picker) = session(cx, id)
				.civs
				.get((at - 1) as usize)
				.map(|p| p.picker)
			{
				ComboBox::set_selected_id(cx, picker, civ);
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
pub fn setup_scenario_game_rules(cx: &mut UiCx<'_>) {
	let game_setup = &cx.gs.scenario.game_setup;
	let setup = &mut cx.ui.net.mp_setup;
	if game_setup.use_time_limit != 0 {
		setup.turn_limit = game_setup.turn_limit;
		setup.time_limit = game_setup.minute_time_limit;
	}
	setup.victory_points = game_setup.victory_point_limit;
	// The GAME record's conditions from the cities' elimination count to the
	// special unit's points, then the gold for its capture.
	setup.victory = [
		game_setup.city_elimination_count,
		game_setup.one_city_culture_win_limit,
		game_setup.all_cities_culture_win_limit,
		game_setup.domination_terrain_percent,
		game_setup.domination_population_percent,
		game_setup.wonder_vp,
		game_setup.defeating_unit_vp,
		game_setup.advancement_vp,
		game_setup.city_conquest_vp,
		game_setup.victory_location_vp,
		game_setup.capture_special_unit_vp,
	];
	setup.gold_for_capture = game_setup.gold_for_capture;
}

impl NetSetupWindow {
	/// (0x00494000, mp_setup_take_rules_flags) The setup's rules from the
	/// GAME record's, unless it keeps the default rules and victory
	/// conditions; and every rule on for a saved game's start.
	pub fn take_rules_flags(cx: &mut UiCx<'_>, id: WindowId) {
		let game_setup = &cx.gs.scenario.game_setup;
		let default_rules = game_setup.use_default_rules != 0;
		if !(game_setup.default_victory_conditions != 0 && default_rules) {
			// The victory conditions' bits (0x1001f) are the record's unless
			// it keeps the default conditions, the other rules' (0x6ffe0)
			// unless it keeps the default rules.
			let victory = (if game_setup.default_victory_conditions != 0 {
				0
			} else {
				game_setup.rules
			}) & 0x1001f;
			let others = (if default_rules {
				victory
			} else {
				game_setup.rules
			}) & 0x6ffe0;
			cx.ui.net.mp_setup.rules = victory | others;
		}
		if session(cx, id).from_save != 0 {
			cx.gs.game.flags |= 0x3ffff;
		}
	}
}

/// (0x00494050, mp_setup_take_difficulty) The human leader's difficulty into
/// the setup, where it has one.
pub fn setup_scenario_difficulty(cx: &mut UiCx<'_>) {
	let first = cx.gs.scenario.first_human_player;
	let Some(d) = leader(cx.gs, first).map(|l| l.difficulty) else {
		return;
	};
	if d != LeaderInfo::DEFAULT_DIFFICULTY {
		cx.ui.net.mp_setup.difficulty = d;
	}
}

impl NetSetupWindow {
	/// (0x00494070, mp_records_take_save_players) For a saved game's start,
	/// this machine's record takes the saved game's player whose leader's
	/// name is its own, and is due.
	pub fn take_save_players(cx: &mut UiCx<'_>, id: WindowId) {
		if session(cx, id).from_save == 0 {
			return;
		}
		let mut any = false;
		let bits = cx.gs.game.active_players;
		let local = local_slot(cx);
		for p in 1..Leader::COUNT {
			let player_id = cx.gs.players[p as usize].id;
			if bits & bit(player_id) == 0 || player_id == 0 {
				continue;
			}
			let name = Leader::leader_name(&mut cx.rules(), p as i32);
			let Some(record) = usize::try_from(local)
				.ok()
				.filter(|&k| k < mp_player::COUNT as usize)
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
		if !(0..=mp_player::MACHINES as i32).contains(&slot) {
			return;
		}
		let k = slot as usize;
		{
			let session_data = session_mut(cx, id);
			session_data.joined[k] = 0;
			session_data.joined_at[k] = !0;
		}
		crate::popup::popup::popup_form(cx);
		if slot < 1 {
			return;
		}
		if slot == local_slot(cx) && slot != 1 {
			let session_data = session_mut(cx, id);
			session_data.leaving = 1;
			session_data.result = KICKED;
			crate::dispatch::release_modal(cx, id);
		}
		cx.ui.net.mp_setup.machine_count -= 1;
		cx.ui.net.record_mut(k as u32).reset();
		let widget = session(cx, id).slot_widget(k as u32);
		crate::dispatch::hide(cx, widget);
		if slot == 1 {
			// The host gone: every record emptied, the setup's type reset.
			{
				let session_data = session_mut(cx, id);
				session_data.leaving = 1;
				session_data.joined[1] = 0;
				session_data.joined_at[1] = !0;
			}
			for r in 0..mp_player::RECORDS {
				cx.ui.net.record_mut(r).reset();
			}
			crate::net::setup_resets::game_type_reset(cx, true);
			session_mut(cx, id).result = HOST_LEFT;
			crate::dispatch::release_modal(cx, id);
			return;
		}
		let session_data = session_mut(cx, id);
		session_data.hosting = 1;
		if session_data.leaving == 0 {
			session_data.redraw = 1;
		}
	}

	/// (0x00491460, mp_session_add_line) `text` added to the log's ring in
	/// `colour`, and the log's scroll bar shown to its end, or hidden while
	/// the lines shown are fewer than five.
	pub fn add_chat(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], colour: u32) {
		// The ring's indices wrap as the original's `% 256` of a signed int.
		let wrap = |v: i32| v % 0x100;
		let session = session_mut(cx, id);
		let at = session.last_message as u32;
		session.messages[at as usize].assign_truncated(text);
		session.message_colors[at as usize] = colour as i32;
		session.message_lines[at as usize] = -1;
		let count = session.messages_scroll + 1;
		session.last_message = wrap(session.last_message + 1);
		session.messages_scroll = if count > 0xff { 0xff } else { count };
		let shown = wrap(session.last_message - session.first_message + 0x100);
		let bar = session.messages_bar.id;
		let scroll = session.messages_scroll;
		if shown < 5 {
			crate::dispatch::hide(cx, bar);
			return;
		}
		// The original goes on to drop the first line shown where 0x100 or more
		// are (0x0049151f), which a count modulo 0x100 never is.
		ScrollBar::set_range(cx, bar, 0, shown);
		ScrollBar::set_position(cx, bar, scroll);
		crate::dispatch::show(cx, bar, 0);
		session_mut(cx, id).redraw = 1;
	}
}
