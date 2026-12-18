//! control_game runs the local console and upkeep phases. Network games
//! call the same upkeep routines from their message handlers.
//!
//! The original reads other players' fields at addresses of their own (the
//! players_ globals) where it indexes them by a player, and through the
//! player's address where it has one; the hand-written code does the same,
//! as the tester keeps the two apart.
//!
//! The loops pump the window system's messages through the interface
//! (`Interface::pump_messages`) at the original's points, and add no
//! pacing of their own.

use civ3_base::literals::source::{
	STR_CITY_NET_UPDATE, STR_MP_ENTER_PASSWORD, STR_MP_INVALID_PASSWORD, STR_MP_RETRIEVE_PASSWORD,
	STR_NONE,
};
use civ3_base::text::cstr;
use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;
use civ3_window::input;

use crate::audio_policy::{auto_update_build_music, unload_all_music, update_build_music};
use crate::biq::building::Building;
use crate::biq::resource::Resource;
use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::engine::graphics::unit_art::{
	UnitArtRules, clear_ai_fortification, update_ai_fortification,
};
use crate::game::{Game, GameDate};
use crate::game_start::show_game_introduction;
use crate::interface::{Popup, PopupEnd, PopupKind, Screen};
use crate::list_classes::OFFER_NODE_VTABLE;
use crate::map::Civ3World;
use crate::net::multiplayer::is_multiplayer;
use crate::new_game;
use crate::path_manager::PathManager;
use crate::player::{Leader, OfferList, OfferNode};
use crate::save::save::{autosave, save_game_dialog};
use crate::score::Histograph;
use crate::state::{Cx, GameState, find_city, labels, map, scenario};
use crate::trash_array::deferred_deletions_flush;
use crate::unit::Unit;
use crate::victory;

mod source_literals {
	pub const STR_MOVEMENT_PHASE: &[u8] = b"MOVEMENT_PHASE";
	pub const STR_MP_ENTER_ADMIN_PASSWORD: &[u8] = b"MP_ENTER_ADMIN_PASSWORD";
	pub const STR_MP_PBEM_QUESTION: &[u8] = b"MP_PBEM_QUESTION";
}
use source_literals::*;

// The wait cursor.
const IDC_WAIT: u32 = input::cursor::WAIT;
// culturalCenterUpkeep marks at most two cities, each with a different
// owner. A city's culture income must exceed the threshold to qualify.
const CULTURAL_CENTER: u32 = 8;
const LEAST_CULTURE_INCOME: i32 = 2;
// The people's turns: the popup's flags of the passwords, and the text
// field's length.
const POPUP_FLAGS_PASSWORD: u32 = 0x44;
const PASSWORD_SIZE: i32 = 0xe4;
// This QuickStart value skips Console::new_game but still enters the
// front end with the loaded flag clear.
const QUICK_START_SKIP_NEW_GAME: i32 = 0x521;
// The labels of the password popups' text and field.
const PASSWORD_TEXT_LABEL: u32 = 0x38;
const PASSWORD_FIELD_LABEL: u32 = 0x34;

// The power ranking's points: of a city's strategic and luxury resources,
// of a nuclear weapon (ability 0x10), and of an improvement
// player_has_wonder gives it but a great wonder [sic].
const STRATEGIC_POINTS: i32 = 20;
const LUXURY_POINTS: i32 = 10;
const NUCLEAR_POINTS: i32 = 100;
const BUILDING_POINTS: i32 = 200;

fn quitting(gs: &GameState) -> bool {
	gs.quit_game != 0
}

/// A label's text, or none where the labels' table does not hold it
/// (check_ptr's null).
fn label(cx: &Cx<'_>, offset: u32) -> Option<Vec<u8>> {
	labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// A player's units of a type.
fn type_count(leader: &Leader, unit_type: i32) -> i32 {
	i32::from(
		leader
			.unit_type_counts
			.as_ref()
			.expect("a player's counts of the scenario's unit types")[unit_type as usize],
	)
}

impl Leader {
	/// Network actions still in progress keep their units out of upkeep.
	pub fn units_upkeep(cx: &mut Cx<'_>, player: i32) {
		let id = cx.gs.players[player as usize].id;
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(unit_ref) = cx.gs.unit_list.object(i) {
				let unit = &cx.gs.units[unit_ref];
				if unit.owner == id
					&& !(is_multiplayer(cx.gs) && unit.battle.network_action_lock != 0)
				{
					Unit::upkeep(cx, unit_ref);
				}
			}
			i += 1;
		}
	}
}

/// The cities' status bit 8 cleared, then set in the city of most culture
/// toward its owner (City::culture by its owner) among those of a culture a
/// turn above 2, and in the next of another owner, as the original keeps
/// the second: replaced only by a city of another owner than the first's.
pub fn cultural_center_upkeep(gs: &mut GameState) {
	for id in 0..=gs.city_list.last {
		if let Some(city) = find_city(gs, id) {
			gs.cities[city].status &= !CULTURAL_CENTER;
		}
	}
	let culture = |gs: &GameState, city| {
		let c: &City = &gs.cities[city];
		c.culture[usize::from(c.owner)]
	};
	let mut first = None;
	let mut second = None;
	for id in 0..=gs.city_list.last {
		let Some(city) = find_city(gs, id) else {
			continue;
		};
		if gs.cities[city].culture_income <= LEAST_CULTURE_INCOME {
			continue;
		}
		let Some(f) = first else {
			first = Some(city);
			continue;
		};
		let v = culture(gs, city);
		let owner = gs.cities[city].owner;
		if v > culture(gs, f) {
			if owner != gs.cities[f].owner {
				second = first;
			}
			first = Some(city);
		} else if owner != gs.cities[f].owner && second.is_none_or(|s| v > culture(gs, s)) {
			second = Some(city);
		}
	}
	if let Some(f) = first {
		gs.cities[f].status |= CULTURAL_CENTER;
	}
	if let Some(s) = second {
		gs.cities[s].status |= CULTURAL_CENTER;
	}
}

/// Building, capturing, and upgrading units repeatedly looks up their art
/// even with animations off. Share the file indexes for this turn.
pub fn game_upkeep(cx: &mut Cx<'_>) {
	cx.gs.upkeep_camps = Some(Default::default());
	cx.with_asset_indexes(process_upkeep);
	cx.gs.upkeep_camps = None;
}

/// Process units in descending player order, then factions in ascending
/// order. Hotseat human players get their faction upkeep in console_turn.
/// Quitting between players skips the rest of the turn.
fn process_upkeep(cx: &mut Cx<'_>) {
	cx.ui.refresh(cx.gs, cx.es, Screen::GameInterface);
	let cursor = input::cursor();
	input::set_cursor(IDC_WAIT);
	let done = |cx: &mut Cx<'_>| {
		input::set_cursor(cursor);
		// From the entry esp, as the original's tail jump to it.
		cx.ui.pump_messages(cx.gs, cx.es);
	};
	let human = |gs: &GameState, id: i32| gs.game.human_players & bit(id) != 0;
	let offline_mp = |gs: &GameState| gs.game.is_offline_mp != 0;
	if !quitting(cx.gs) {
		for q in (0..Leader::COUNT as i32).rev() {
			let id = cx.gs.players[q as usize].id;
			if (!human(cx.gs, id) || cx.gs.game.is_pbem != 0 || is_multiplayer(cx.gs))
				&& cx.gs.game.active_players & bit(id) != 0
			{
				if offline_mp(cx.gs) || !human(cx.gs, cx.gs.players[q as usize].id) {
					clear_ai_fortification(cx, q);
				}
				Leader::ai_diplomacy_upkeep(cx, q);
				Leader::ai_units_upkeep(cx, q);
				if offline_mp(cx.gs) || !human(cx.gs, cx.gs.players[q as usize].id) {
					Leader::units_upkeep(cx, q);
					// The standing orders, then the workers' jobs.
					for jobs in [false, true] {
						cx.ui.skip_if_sitting_out(cx.gs, cx.es, q);
						Leader::ai_move_units(cx, q, jobs);
					}
					update_ai_fortification(cx, q);
					cx.ui.pump_messages(cx.gs, cx.es);
				}
			}
			if quitting(cx.gs) {
				break;
			}
		}
	}
	if !quitting(cx.gs) {
		for other in 0..Leader::COUNT as i32 {
			let id = cx.gs.players[other as usize].id;
			if cx.gs.game.active_players & bit(id) != 0 && !(offline_mp(cx.gs) && human(cx.gs, id))
			{
				Leader::faction_upkeep(cx, other);
				cx.ui.pump_messages(cx.gs, cx.es);
			}
			if quitting(cx.gs) {
				break;
			}
		}
		if !quitting(cx.gs) {
			Game::ai_trade_upkeep(cx);
		}
	}
	cx.ui.pump_messages(cx.gs, cx.es);
	if quitting(cx.gs) {
		return done(cx);
	}
	turn_upkeep(cx);
	done(cx);
}

/// World upkeep (0x004f5160) runs once after faction upkeep. In turnless
/// games ExecuteFactionUpkeep calls it directly, bypassing game_upkeep.
pub fn turn_upkeep(cx: &mut Cx<'_>) {
	crate::world_turn::plague(cx);
	crate::world_turn::global_warming_upkeep(cx);
	crate::world_turn::resource_upkeep(cx);
	cultural_center_upkeep(cx.gs);
	if !is_multiplayer(cx.gs) {
		let screen = cx.ui.screen_player();
		let era = cx.gs.players[screen as usize].era;
		cx.ui.history_book(cx.gs, cx.es, era);
	}
	civ3_core::process::debug_output(STR_CITY_NET_UPDATE);
	PathManager::modify_sea_air_net(cx, 1);
	Game::ai_power_rankings(cx.gs);
	Game::compute_scores(cx.gs);
	cx.gs.game.turn += 1;
	Histograph::update(cx.gs);
	cx.ui.refresh(cx.gs, cx.es, Screen::GameInterface);
	cx.ui.redraw_map();
	<UnitArt as UnitArtRules>::refresh(cx.es);
	deferred_deletions_flush(cx);
}

impl Game {
	/// GameAI::AI_powerRankings compares unit strengths with the best
	/// attack, defence, and bombardment in each domain. It also counts
	/// treasury, cities, culture per turn, technology, resources, nuclear
	/// units, and qualifying improvements. The strongest player gets rank
	/// 31 and the first player in a tie ranks higher.
	pub fn ai_power_rankings(gs: &mut GameState) {
		let types = gs.scenario.unit_type_count;
		let mut best_attack = [1i32; 3];
		let mut best_defence = [1i32; 3];
		let mut best_bombard = [1i32; 3];
		for t in 0..types {
			let held = gs.players[1..]
				.iter()
				.any(|p| gs.game.active_players & bit(p.id) != 0 && type_count(p, t) > 0);
			if !held {
				continue;
			}
			let r#type = scenario::unit_type(gs, t);
			let k = r#type.unit_class;
			if !(0..=2).contains(&k) {
				continue;
			}
			let k = k as usize;
			best_attack[k] = best_attack[k].max(r#type.attack);
			best_defence[k] = best_defence[k].max(r#type.defence);
			best_bombard[k] = best_bombard[k].max(r#type.bombard_strength);
		}
		let mut points = [0i32; Leader::COUNT as usize];
		for other in 1..Leader::COUNT as i32 {
			let leader = &mut gs.players[other as usize];
			leader.power_rank = 0;
			leader.power = 0;
			if gs.game.active_players & bit(leader.id) == 0 {
				continue;
			}
			let cities = leader.city_count;
			let mut v = checked_div(
				leader.gold_key + leader.gold_rest,
				cities + 1,
				"Game::ai_power_rankings",
			) + cities * 200
				+ 1;
			v += leader.culture.per_turn.max(0) + leader.tech_count * cities * 10;
			for id in 0..=gs.city_list.last {
				let Some(city) = find_city(gs, id) else {
					continue;
				};
				if i32::from(gs.cities[city].owner) != other {
					continue;
				}
				for g in 0..gs.scenario.resource_count {
					if !City::has_resource(gs, city, g) {
						continue;
					}
					let kind = scenario::resource(gs, g).r#type;
					if kind == Resource::STRATEGIC {
						v += STRATEGIC_POINTS;
					} else if kind == Resource::LUXURY {
						v += LUXURY_POINTS;
					}
				}
			}
			for t in 0..types {
				let r#type = scenario::unit_type(gs, t);
				let k = r#type.unit_class;
				if !(0..=2).contains(&k) {
					continue;
				}
				let k = k as usize;
				let worth = checked_div(
					r#type.bombard_strength * 20,
					best_bombard[k],
					"Game::ai_power_rankings",
				) + checked_div(
					r#type.attack * 40,
					best_attack[k],
					"Game::ai_power_rankings",
				) + checked_div(
					r#type.defence * 40,
					best_defence[k],
					"Game::ai_power_rankings",
				);
				v += worth * type_count(&gs.players[other as usize], t);
			}
			for id in 0..=gs.unit_list.last {
				if let Some(u) = gs.unit_list.object(id)
					&& gs.units[u].owner == other
					&& Unit::has_ability(gs, u, UnitPrototype::NUCLEAR as i32)
				{
					v += NUCLEAR_POINTS;
				}
			}
			let buildings = gs.scenario.building_count;
			for b in 0..buildings {
				if scenario::building(gs, b).characteristics & Building::WONDER != 0 {
					continue;
				}
				if Leader::has_wonder(gs, other, b) {
					v += BUILDING_POINTS;
				}
			}
			points[other as usize] = v;
		}
		for rank in (1..Leader::COUNT as i32).rev() {
			// The first of the most points above 0, else player 0.
			let mut most = 0;
			let mut at = 0;
			for (q, &v) in points.iter().enumerate().skip(1) {
				if v > most {
					most = v;
					at = q;
				}
			}
			points[at] = -1;
			gs.players[at].power_rank = rank;
			gs.players[at].power = most;
		}
		gs.game.players_by_rank = [0; Leader::COUNT as usize];
		for (q, p) in gs.players.iter().enumerate().skip(1) {
			if gs.game.active_players & bit(p.id) != 0 {
				let at = p.power_rank as usize;
				gs.game.players_by_rank[at] = q as i32;
			}
		}
	}
}

/// A player's id by index, or none outside the 32: a hotseat game's player
/// that a corrupt save gives, or the play-by-email offer's player after the
/// last.
fn id_of(gs: &GameState, k: i32) -> Option<i32> {
	gs.players.get(usize::try_from(k).ok()?).map(|p| p.id)
}

fn in_game(gs: &GameState, id: Option<i32>) -> bool {
	id.is_some_and(|id| gs.game.active_players & bit(id) != 0)
}

fn human(gs: &GameState, id: Option<i32>) -> bool {
	id.is_some_and(|id| gs.game.human_players & bit(id) != 0)
}

fn quit(gs: &mut GameState) {
	gs.quit_game = 1;
	gs.back_to_menu = 1;
}

fn name_param(cx: &mut Cx<'_>, i: u32, k: i32) {
	let name = Leader::civ_formal_name(cx, k);
	text_param_string(cx.es, i, &name, -1, -1);
}

/// A password's text field: MP_ENTER_PASSWORD's or the master's. The text
/// of a label the labels do not hold is none, which the popup's add_text
/// takes as nothing to add; the field's label is then empty, where the
/// original passes the null on.
fn password_field(cx: &mut Cx<'_>, popup: &mut Popup) {
	if let Some(text) = label(cx, PASSWORD_TEXT_LABEL) {
		popup.add_text(cx, &text, false);
	}
	let field = label(cx, PASSWORD_FIELD_LABEL).unwrap_or_default();
	popup.add_field(cx, &field, STR_NONE, PASSWORD_SIZE);
}

/// A copy of a list of offers that lives in the game's state, for the
/// diplomacy screen, which reads it while the state stays lent to the
/// screen.
fn copied(offers: &OfferList) -> OfferList {
	let mut copy = OfferList {
		vtable: offers.vtable,
		..OfferList::default()
	};
	let mut node = offers.head;
	while let Some(n) = node.and_then(|n| offers.nodes.get(n)) {
		let at = copy.nodes.insert(OfferNode {
			vtable: OFFER_NODE_VTABLE,
			item: n.item,
			next: None,
			prev: copy.tail,
		});
		match copy.tail {
			Some(tail) => copy.nodes[tail].next = Some(at),
			None => copy.head = Some(at),
		}
		copy.tail = Some(at);
		node = n.next;
	}
	copy.count = offers.count;
	copy
}

/// MP_ENTER_PASSWORD with its text field: the password given, or none.
fn enter_password(cx: &mut Cx<'_>, popup: &mut Popup) {
	let screen = cx.ui.screen_player();
	name_param(cx, 1, screen);
	popup.text(cx, STR_MP_ENTER_PASSWORD, -1, None, POPUP_FLAGS_PASSWORD);
	password_field(cx, popup);
	let r = popup.show(cx);
	let password = if r == 0 {
		popup.entered(cx)
	} else {
		STR_NONE.to_vec()
	};
	let screen = cx.ui.screen_player();
	cx.gs.players[screen as usize]
		.password
		.assign(cstr::view(&password));
}

/// The hotseat's password and the start of the person's turn; false where
/// it ended the game.
fn hotseat(cx: &mut Cx<'_>, slot: i32) -> bool {
	let mut popup = Popup::new(cx, PopupKind::Shared);
	let started = hotseat_turn(cx, &mut popup, slot);
	popup.release(cx);
	started
}

fn hotseat_turn(cx: &mut Cx<'_>, popup: &mut Popup, slot: i32) -> bool {
	cx.ui.hide_main(cx.gs, cx.es);
	cx.ui.end_messages();
	let screen = cx.ui.screen_player();
	let none_set = cx.gs.players[screen as usize].password.view() == STR_NONE;
	if cx.gs.game.turn == 0 && none_set {
		enter_password(cx, popup);
	} else if !none_set {
		loop {
			let screen = cx.ui.screen_player();
			name_param(cx, 1, screen);
			popup.text(
				cx,
				STR_MP_RETRIEVE_PASSWORD,
				PASSWORD_SIZE,
				Some(STR_NONE),
				POPUP_FLAGS_PASSWORD,
			);
			if popup.show(cx) != 0 {
				quit(cx.gs);
				return false;
			}
			let entered = popup.entered(cx);
			let screen = cx.ui.screen_player();
			if cstr::view(&entered) == cx.gs.players[screen as usize].password.view() {
				break;
			}
			let entered = popup.entered(cx);
			if cstr::view(&entered) == cx.gs.game.password.view() {
				enter_password(cx, popup);
				break;
			}
			popup.text(cx, STR_MP_INVALID_PASSWORD, -1, None, 0);
			popup.show(cx);
		}
	}
	if quitting(cx.gs) {
		return false;
	}
	let q = slot;
	cx.gs.game.offline_mp_player = q;
	let mut phase = Popup::new(cx, PopupKind::Shared);
	let leader = cx.gs.players[q as usize].custom_leader_name;
	text_param_string(cx.es, 0, leader.view(), -1, -1);
	text_param_int(cx.es, 0, q);
	phase.text(cx, STR_MOVEMENT_PHASE, -1, None, 0);
	phase.show(cx);
	// The map at its capital, else at its first unit.
	let capital = cx.gs.players[q as usize].capital;
	if let Some(city) = find_city(cx.gs, capital) {
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		cx.ui.center_on(cx.gs, cx.es, x, y, 0, false);
	} else {
		let first = (0..=cx.gs.unit_list.last).find_map(|id| {
			cx.gs
				.unit_list
				.object(id)
				.filter(|&u| cx.gs.units[u].owner == cx.ui.screen_player())
		});
		if let Some(u) = first {
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			cx.ui.center_on(cx.gs, cx.es, x, y, 0, false);
		}
	}
	cx.ui.show_turn_screens(cx.gs, cx.es);
	// Deliver queued AI contacts and proposals before hotseat trades.
	for third_player in 0..Leader::COUNT as i32 {
		let ai = |gs: &GameState, id: i32| in_game(gs, Some(id)) && id != 0 && !human(gs, Some(id));
		let screen = cx.ui.screen_player();
		if third_player != screen {
			let id = cx.gs.players[third_player as usize].id;
			if ai(cx.gs, id)
				&& cx.gs.players[screen as usize].contact_waiting[third_player as usize] != 0
			{
				Leader::handle_queued_ai_contact(cx, screen, third_player);
			}
			let screen = cx.ui.screen_player();
			let id = cx.gs.players[third_player as usize].id;
			if third_player != screen
				&& ai(cx.gs, id)
				&& cx.gs.players[screen as usize].deal_waiting[third_player as usize] != 0
			{
				Leader::handle_queued_ai_diplomacy(cx, screen, third_player);
			}
		}
		let id = cx.gs.players[third_player as usize].id;
		let screen = cx.ui.screen_player();
		if id == 0 || !in_game(cx.gs, Some(id)) || third_player == screen {
			continue;
		}
		let (r_at, screen_at) = (third_player as usize, screen as usize);
		if cx.gs.players[r_at].hotseat_their_offers[screen_at]
			.head
			.is_some()
			|| cx.gs.players[screen_at].hotseat_their_offers[r_at]
				.head
				.is_some()
		{
			// The offers live in the players; the screen, which only reads
			// them, is given copies, so that the state stays lent to it.
			let mut theirs = copied(&cx.gs.players[r_at].hotseat_their_offers[screen_at]);
			let mut ours = copied(&cx.gs.players[screen_at].hotseat_their_offers[r_at]);
			cx.ui.diplomacy(
				cx.gs,
				cx.es,
				-1,
				0,
				third_player,
				1,
				0,
				0,
				Some(&mut theirs),
				Some(&mut ours),
			);
		}
	}
	phase.release(cx);
	true
}

/// Hotseat play resumes at the saved player. Each incoming player sees
/// the password prompt, pending AI contacts, and trade offers before
/// taking a turn. In play by email, accepting the handoff saves the game
/// and runs upkeep first when the player order wraps.
pub fn console_turn(cx: &mut Cx<'_>) {
	let first = if cx.gs.game.is_offline_mp != 0 {
		cx.gs.game.offline_mp_player
	} else {
		cx.gs.game.human_players = bit(cx.ui.screen_player());
		0
	};
	let count = Leader::COUNT as i32;
	for q in first..count {
		if quitting(cx.gs) {
			break;
		}
		let id = id_of(cx.gs, q);
		if !in_game(cx.gs, id) || !human(cx.gs, id) {
			continue;
		}
		cx.ui.set_screen_player(q);
		if cx.gs.game.is_offline_mp != 0 && id != Some(0) && !hotseat(cx, q) {
			break;
		}
		let screen_id = |cx: &Cx<'_>| id_of(cx.gs, cx.ui.screen_player());
		if cx.gs.game.is_offline_mp != 0 {
			if human(cx.gs, screen_id(cx)) && (!cx.ui.loading() || cx.gs.game.is_pbem != 0) {
				let screen = cx.ui.screen_player();
				Leader::faction_upkeep(cx, screen);
				cx.ui.pump_messages(cx.gs, cx.es);
			}
			if cx.gs.game.is_offline_mp != 0
				&& human(cx.gs, screen_id(cx))
				&& in_game(cx.gs, screen_id(cx))
			{
				victory::check(cx, false);
				let screen = cx.ui.screen_player();
				victory::hotseat_vote(cx, screen);
			}
		}
		if !cx.ui.loading() {
			let screen = cx.ui.screen_player();
			Leader::ai_diplomacy_upkeep(cx, screen);
			let screen = cx.ui.screen_player();
			Leader::ai_units_upkeep(cx, screen);
			let screen = cx.ui.screen_player();
			Leader::units_upkeep(cx, screen);
			// Before the autosave, so that the saved first turn has them.
			cx.ui.take_start_rates(cx.gs, cx.es);
			autosave(cx);
		}
		cx.ui.set_loading(false);
		cx.ui.end_human_turn(cx.gs, cx.es);
		if cx.gs.game.is_pbem == 0 || screen_id(cx) == Some(0) {
			continue;
		}
		// The next person's offer, round from the first where none follows.
		// After the last player the original reads on past the players
		// without wrapping; here it wraps round at once.
		let mut popup = Popup::new(cx, PopupKind::Shared);
		let bits = cx.gs.game.active_players;
		let person = |gs: &GameState, k: i32| {
			let id = id_of(gs, k % count);
			id.is_some_and(|id| bits & bit(id) != 0) && human(gs, id)
		};
		// Each player after it once, then it again: with none, the one after.
		let (next, wrapped) = match (q + 1..=q + count).find(|&k| person(cx.gs, k)) {
			Some(k) => (k % count, k >= count),
			None => ((q + 1) % count, true),
		};
		cx.gs.game.offline_mp_player = next;
		name_param(cx, 0, next);
		popup.text(cx, STR_MP_PBEM_QUESTION, -1, None, 0);
		let r = popup.show(cx);
		if r == 0 {
			if wrapped {
				game_upkeep(cx);
			}
			save_game_dialog(cx);
			quit(cx.gs);
		} else if r == 1 {
			cx.ui.redraw_map();
		}
		popup.release(cx);
	}
	cx.gs.game.offline_mp_player = 0;
}

/// QuickStart sets the initial front-end mode. Each game starts its turn
/// timer after setup. Network games hand control to the peer. Local games
/// alternate console_turn and game_upkeep until the victory check, a
/// return to the menu, or a request to quit.
pub fn control_game(cx: &mut Cx<'_>, mode: i32) {
	// The master password's popup: one frame slot of the original's for
	// every game this loop starts, each popup built over what the last left.
	let mut popup = Popup::new(cx, PopupKind::OwnSlot);
	run_games(cx, &mut popup, mode);
	popup.release(cx);
}

fn prepare(cx: &mut Cx<'_>) {
	cx.gs.quit_game = 0;
	cx.gs.back_to_menu = 0;
	cx.ui.flush_paint_messages(cx.gs, cx.es);
	game_prepare_start(cx);
	cx.ui.game_prepare_screens(cx.gs, cx.es);
}

fn run_games(cx: &mut Cx<'_>, popup: &mut Popup, mut mode: i32) {
	if mode == 0 {
		cx.ui.new_game(cx.gs, cx.es);
	} else if mode == QUICK_START_SKIP_NEW_GAME {
		mode = 0;
	}
	let loaded = mode != 0;
	let start = |cx: &mut Cx<'_>| cx.ui.front_end(cx.gs, cx.es, loaded) != 0;
	prepare(cx);
	let mut done = start(cx);
	while !done {
		cx.ui.game_running(cx.gs, cx.es);
		if !is_multiplayer(cx.gs) {
			cx.ui.start_turns(cx.gs, cx.es);
			cx.ui.lay_out_advisor_map(cx.gs, cx.es);
		}
		if !cx.ui.loading() {
			Histograph::update(cx.gs);
		}
		cx.ui.history_book_start(cx.gs, cx.es);
		if !is_multiplayer(cx.gs) {
			let map = &cx.gs.scenario.map;
			let t = map.start_locations[cx.ui.screen_player() as usize] & 0xFFFF;
			let half = map.width >> 1;
			let y = checked_div(t, half, "control_game");
			let x = (y & 1) + (t % half) * 2;
			cx.ui.show_main_screen(
				cx.gs,
				cx.es,
				(x as u32 & 0xFFFF) as i32,
				(y as u32 & 0xFFFF) as i32,
			);
		}
		if !cx.ui.loading() {
			if cx.gs.scenario.sections_loaded[1] != 0 && !is_multiplayer(cx.gs) {
				Civ3World::place_map_objects(cx);
			}
			let visible = cx.gs.scenario.game_setup.map_visible != 0;
			Civ3World::set_map_explored(cx, visible);
			if cx.gs.scenario.game_setup.debug_mode != 0 && !is_multiplayer(cx.gs) {
				cx.ui.debug_start(cx.gs, cx.es);
			}
			cx.ui.progress(cx.gs, cx.es, 1, &[]);
			cx.ui.end_busy(cx.gs, cx.es);
			// The land units at sea into a transport, where one takes them.
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let id = i;
				i += 1;
				let Some(unit) = cx.gs.unit_list.object(id) else {
					continue;
				};
				let (r#type, x, y) = (
					cx.gs.units[unit].r#type,
					cx.gs.units[unit].x,
					cx.gs.units[unit].y,
				);
				if scenario::unit_type(cx.gs, r#type).unit_class == UnitPrototype::SEA {
					continue;
				}
				let t = map::tile_at(cx.gs, x, y);
				if !cx.gs.tiles[t].is_water() {
					continue;
				}
				if let Some(transport) = Unit::transport_available(cx, unit, x, y, false) {
					Unit::board_transport(cx, unit, transport);
				}
			}
			if !is_multiplayer(cx.gs) {
				if cx.gs.game.is_offline_mp != 0 {
					popup.open(cx);
					cx.ui.pause_input(cx.gs, cx.es);
					cx.ui.hide_main(cx.gs, cx.es);
					popup.text(
						cx,
						STR_MP_ENTER_ADMIN_PASSWORD,
						-1,
						None,
						POPUP_FLAGS_PASSWORD,
					);
					password_field(cx, popup);
					let password = if popup.show(cx) != 0 {
						STR_NONE.to_vec()
					} else {
						popup.entered(cx)
					};
					cx.gs.game.password.assign(cstr::view(&password));
					cx.ui.resume_input(cx.gs, cx.es);
					popup.end(cx, PopupEnd::Destruct);
				} else {
					show_game_introduction(cx);
				}
			}
		}
		cx.ui.end_busy(cx.gs, cx.es);
		cx.ui.start_turn_timer(cx.gs, cx.es);
		update_build_music(cx);
		if is_multiplayer(cx.gs) {
			cx.ui.control_turn(cx.gs, cx.es);
			if is_multiplayer(cx.gs) {
				cx.ui.host_end(cx.gs, cx.es);
			}
		} else {
			while cx.gs.quit_game == 0 {
				console_turn(cx);
				if cx.gs.quit_game != 0 {
					break;
				}
				if cx.ui.loading() {
					continue;
				}
				let ended = cx.gs.game.end_kind;
				game_upkeep(cx);
				if ended == -1 && cx.gs.game.end_kind != -1 {
					cx.gs.quit_game = 1;
					cx.gs.back_to_menu = 1;
				} else if victory::check(cx, false) {
					break;
				}
				cx.ui.do_all_tasks(cx.gs, cx.es);
			}
			deferred_deletions_flush(cx);
		}
		cx.ui.leave_main(cx.gs, cx.es);
		auto_update_build_music(cx);
		new_game::reset_game(cx);
		if cx.gs.back_to_menu == 0 {
			break;
		}
		prepare(cx);
		done = start(cx);
	}
	unload_all_music(cx);
	cx.ui.pause_input(cx.gs, cx.es);
}

impl GameDate {
	/// The turns of each of the GAME's seven parts of the time scale count
	/// its time units a turn (unsigned, as the original compares them); those
	/// past the last count one each. In years the date's year is the start's
	/// plus them; in months and weeks, from the start's month or week, the
	/// year and the month or week of it. Another unit leaves the date. The
	/// original reads time units through two aliases of the same GAME array
	/// (0x009c4130).
	pub fn set_turn(&mut self, gs: &GameState, turn: i32) {
		let units = self.elapsed_time(gs, turn as u32) as u32;
		let setup = &gs.scenario.game_setup;
		let split = |start: i32, per_year: i32| {
			let i = units.wrapping_add(start as u32).wrapping_sub(1) as i32;
			let year = ((i / per_year) as u32).wrapping_add(setup.start_year as u32) as i32;
			(year, i % per_year)
		};
		match self.unit {
			GameDate::YEARS => self.year = units.wrapping_add(setup.start_year as u32) as i32,
			GameDate::MONTHS => (self.year, self.month) = split(setup.start_month, 12),
			GameDate::WEEKS => (self.year, self.week) = split(setup.start_week, 52),
			_ => {}
		}
	}
}

/// A game's start made ready, where one is pending (start_pending): the
/// input resumed, and the game's rules the new game's.
pub fn game_prepare_start(cx: &mut Cx<'_>) {
	cx.ui.resume_input(cx.gs, cx.es);
	cx.gs.game.flags = cx.gs.new_game.rules;
}

#[cfg(test)]
mod tests;
