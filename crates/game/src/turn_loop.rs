//! The loop that orders a turn: the turn between the players'
//! (perform_interturn), with each AI's start of turn and units' turns, the
//! production phases and the world's turn; a player's units' start of
//! turn; the two most cultured cities marked; the history book's years;
//! and a turn's date. perform_interturn's frame is kept without ebp, and
//! ends in a tail jump.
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
	str_city_net_update, str_mp_enter_password, str_mp_invalid_password, str_mp_retrieve_password,
	str_none,
};
use civ3_base::text::cstr;
use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;
use civ3_window::input;

use crate::audio_policy::{game_cleanup, map_music_next_track, map_music_poll};
use crate::biq::building::Building;
use crate::biq::resource::Resource;
use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::engine::graphics::unit_art::{
	UnitArtRules, player_fortify_unit_animations, player_reset_unit_animations,
};
use crate::game::{Date, Game};
use crate::game_start::game_start_single;
use crate::id_list::deferred_deletions_flush;
use crate::interface::{Popup, PopupEnd, PopupKind, Screen};
use crate::list_classes::triple_node_vtable;
use crate::map::Map;
use crate::net::multiplayer::is_multiplayer;
use crate::new_game;
use crate::player::{Player, TripleList, TripleNode};
use crate::save::save::{autosave, save_game_dialog};
use crate::score::History;
use crate::state::{Cx, GameState, find_city, labels, map, scenario};
use crate::trade_net::TradeNet;
use crate::unit::Unit;
use crate::victory;

mod source_literals {
	civ3_base::string!(pub str_movement_phase = b"MOVEMENT_PHASE");
	civ3_base::string!(pub str_mp_enter_admin_password = b"MP_ENTER_ADMIN_PASSWORD");
	civ3_base::string!(pub str_mp_pbem_question = b"MP_PBEM_QUESTION");
}
use source_literals::*;

const none: u32 = 0xFFFF_FFFF;
// The wait cursor.
const idc_wait: u32 = input::cursor::WAIT;
// A city's status bit of the two most cultured [guess: their culture's
// display], and the culture a turn above which a city counts.
const culture_leader: u32 = 8;
const least_culture_income: i32 = 2;
// The people's turns: the popup's flags of the passwords, and the text
// field's length.
const popup_flags_password: u32 = 0x44;
const password_size: i32 = 0xe4;
// The game loop's mode of a loaded game with none to load [guess].
const loaded_none: i32 = 0x521;
// The labels of the password popups' text and field.
const password_text_label: u32 = 0x38;
const password_field_label: u32 = 0x34;

// The power ranking's points: of a city's strategic and luxury resources,
// of a nuclear weapon (ability 0x10), and of an improvement
// player_has_wonder gives it but a great wonder [sic].
const strategic_points: i32 = 20;
const luxury_points: i32 = 10;
const nuclear_points: i32 = 100;
const building_points: i32 = 200;

fn quitting(gs: &GameState) -> bool {
	gs.quit_game != 0
}

/// A label's text, or none where the labels' table does not hold it
/// (check_ptr's null).
fn label(cx: &Cx<'_>, offset: u32) -> Option<Vec<u8>> {
	labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// A player's units of a type.
fn type_count(p: &Player, t: i32) -> i32 {
	i32::from(
		p.unit_type_counts
			.as_ref()
			.expect("a player's counts of the scenario's unit types")[t as usize],
	)
}

impl Player {
	/// Each of its units' start of turn, but those the network holds in a
	/// network game [guess]: in a network game, a unit the network holds has
	/// none.
	pub fn begin_unit_turns(cx: &mut Cx<'_>, player: i32) {
		let id = cx.gs.players[player as usize].id;
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(u) = cx.gs.unit_list.object(i) {
				let unit = &cx.gs.units[u];
				if unit.owner == id && !(is_multiplayer(cx.gs) && unit.unknown_22c != 0) {
					Unit::start_turn(cx, u);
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
pub fn mark_culture_leaders(gs: &mut GameState) {
	let mut i = 0;
	while i <= gs.city_list.last {
		if let Some(city) = find_city(gs, i) {
			gs.cities[city].status &= !culture_leader;
		}
		i += 1;
	}
	let culture = |gs: &GameState, city| {
		let c: &City = &gs.cities[city];
		c.culture[usize::from(c.owner)]
	};
	let mut first = None;
	let mut second = None;
	let mut i = 0;
	while i <= gs.city_list.last {
		let id = i;
		i += 1;
		let Some(city) = find_city(gs, id) else {
			continue;
		};
		if gs.cities[city].culture_income <= least_culture_income {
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
		gs.cities[f].status |= culture_leader;
	}
	if let Some(s) = second {
		gs.cities[s].status |= culture_leader;
	}
}

/// The turn between the players', with the wait cursor: from player 31 down,
/// each AI in the game (and in a network or play-by-email game each person)
/// has its start of turn (with its units' animations reset first outside a
/// hotseat game, and fortified [guess] after), and but a person outside a
/// hotseat game its units' turns, the main screen's units refreshed around
/// each run of their orders; then each player's production phase (a
/// hotseat game's people's elsewhere) and the AIs' diplomacy; then the
/// world's turn, the history book now and then, the trade network, the
/// power ranking, the scores, the next turn, and the screen refreshed. The
/// quit flag stops it between players.
pub fn interturn(cx: &mut Cx<'_>) {
	cx.ui.refresh(cx.gs, cx.es, Screen::main_gui);
	let cursor = input::cursor();
	input::set_cursor(idc_wait);
	let done = |cx: &mut Cx<'_>| {
		input::set_cursor(cursor);
		// From the entry esp, as the original's tail jump to it.
		cx.ui.pump_messages(cx.gs, cx.es);
	};
	let human = |gs: &GameState, id: i32| gs.game.human_players & bit(id) != 0;
	let offline_mp = |gs: &GameState| gs.game.is_offline_mp != 0;
	if !quitting(cx.gs) {
		let mut q = Player::count as i32 - 1;
		while q >= 0 {
			let id = cx.gs.players[q as usize].id;
			if !human(cx.gs, id) || cx.gs.game.is_pbem != 0 || is_multiplayer(cx.gs) {
				let id = cx.gs.players[q as usize].id;
				if cx.gs.game.player_bits & bit(id) != 0 {
					if offline_mp(cx.gs) || !human(cx.gs, cx.gs.players[q as usize].id) {
						player_reset_unit_animations(cx, q);
					}
					Player::begin_turn(cx, q);
					Player::review_units(cx, q);
					if offline_mp(cx.gs) || !human(cx.gs, cx.gs.players[q as usize].id) {
						Player::begin_unit_turns(cx, q);
						for pass in 0..2 {
							cx.ui.skip_if_sitting_out(cx.gs, cx.es, q);
							Player::run_unit_orders(cx, q, pass != 0);
						}
						player_fortify_unit_animations(cx, q);
						cx.ui.pump_messages(cx.gs, cx.es);
					}
				}
			}
			if quitting(cx.gs) {
				break;
			}
			q -= 1;
		}
	}
	if !quitting(cx.gs) {
		for q in 0..Player::count as i32 {
			let id = cx.gs.players[q as usize].id;
			if cx.gs.game.player_bits & bit(id) != 0 && !(offline_mp(cx.gs) && human(cx.gs, id)) {
				Player::do_production_phase(cx, q);
				cx.ui.pump_messages(cx.gs, cx.es);
			}
			if quitting(cx.gs) {
				break;
			}
		}
		if !quitting(cx.gs) {
			Game::ai_diplomacy(cx);
		}
	}
	cx.ui.pump_messages(cx.gs, cx.es);
	if quitting(cx.gs) {
		return done(cx);
	}
	crate::world_turn::plague(cx);
	crate::world_turn::climate(cx);
	crate::world_turn::resource_upkeep(cx);
	mark_culture_leaders(cx.gs);
	if !is_multiplayer(cx.gs) {
		let screen = cx.ui.screen_player();
		let era = cx.gs.players[screen as usize].era;
		cx.ui.history_book(cx.gs, cx.es, era);
	}
	civ3_core::process::debug_output(str_city_net_update.get());
	TradeNet::recompute_city_connections(cx, 1);
	Game::power_ranking(cx.gs);
	Game::update_averages(cx.gs);
	cx.gs.game.turn += 1;
	History::record_turn(cx.gs);
	cx.ui.refresh(cx.gs, cx.es, Screen::main_gui);
	cx.ui.redraw_map();
	<UnitArt as UnitArtRules>::refresh(cx.es);
	deferred_deletions_flush(cx);
	done(cx);
}

impl Game {
	/// The power ranking [guess: its use]: the best attack, defence and
	/// bombard of the unit types that some player in the game has, by land,
	/// sea and air (at least 1); then each player in the game's points, from
	/// its treasury by its cities, its cities, its culture's 0x24 [guess:
	/// what it is], its techs × its cities, its cities' resources, each of
	/// its unit types' strengths against the best of their kind × its units
	/// of it, its leaders [guess] and its improvements; its rank (unknown_24,
	/// 31 for the most) and points (unknown_28) by them, the first among
	/// equals ahead, and the game's table of players by rank (Game+0xbc).
	/// The original reads the game's fields at their addresses, not through
	/// `this`.
	pub fn power_ranking(gs: &mut GameState) {
		let types = gs.scenario.unit_type_count;
		let mut best_attack = [1i32; 3];
		let mut best_defence = [1i32; 3];
		let mut best_bombard = [1i32; 3];
		for t in 0..types {
			let mut held = false;
			let mut q = 1;
			while q < Player::count as i32 && !held {
				let p = &gs.players[q as usize];
				held = gs.game.player_bits & bit(p.id) != 0 && type_count(p, t) > 0;
				q += 1;
			}
			if !held {
				continue;
			}
			let r#type = scenario::unit_type(gs, t);
			let k = r#type.unit_class;
			if !(0..=2).contains(&k) {
				continue;
			}
			let k = k as usize;
			if r#type.attack > best_attack[k] {
				best_attack[k] = r#type.attack;
			}
			if r#type.defence > best_defence[k] {
				best_defence[k] = r#type.defence;
			}
			if r#type.bombard_strength > best_bombard[k] {
				best_bombard[k] = r#type.bombard_strength;
			}
		}
		let mut points = [0i32; Player::count as usize];
		for q in 1..Player::count as i32 {
			let p = &mut gs.players[q as usize];
			p.unknown_24 = 0;
			p.unknown_28 = 0;
			if gs.game.player_bits & bit(p.id) == 0 {
				continue;
			}
			let cities = p.city_count;
			let mut v = checked_div(p.gold_key + p.gold_rest, cities + 1, "Game::power_ranking")
				+ cities * 200
				+ 1;
			let culture = p.culture.per_turn;
			v = v + if culture < 0 { 0 } else { culture } + p.tech_count * cities * 10;
			let mut i = 0;
			while i <= gs.city_list.last {
				let id = i;
				i += 1;
				let Some(city) = find_city(gs, id) else {
					continue;
				};
				if i32::from(gs.cities[city].owner) != q {
					continue;
				}
				for g in 0..gs.scenario.resource_count {
					if !City::has_resource(gs, city, g) {
						continue;
					}
					let kind = scenario::resource(gs, g).r#type;
					if kind == Resource::strategic {
						v += strategic_points;
					} else if kind == Resource::luxury {
						v += luxury_points;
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
				let worth =
					checked_div(
						r#type.bombard_strength * 20,
						best_bombard[k],
						"Game::power_ranking",
					) + checked_div(r#type.attack * 40, best_attack[k], "Game::power_ranking")
						+ checked_div(r#type.defence * 40, best_defence[k], "Game::power_ranking");
				v += worth * type_count(&gs.players[q as usize], t);
			}
			let mut i = 0;
			while i <= gs.unit_list.last {
				if let Some(u) = gs.unit_list.object(i)
					&& gs.units[u].owner == q
					&& Unit::has_ability(gs, u, UnitType::nuclear as i32)
				{
					v += nuclear_points;
				}
				i += 1;
			}
			let buildings = gs.scenario.building_count;
			for b in 0..buildings {
				if scenario::building(gs, b).characteristics & Building::wonder != 0 {
					continue;
				}
				if Player::has_wonder(gs, q, b) {
					v += building_points;
				}
			}
			points[q as usize] = v;
		}
		let mut rank = Player::count as i32 - 1;
		while rank > 0 {
			let mut most = 0;
			let mut at = 0;
			for q in 1..Player::count as usize {
				if points[q] > most {
					most = points[q];
					at = q;
				}
			}
			points[at] = -1;
			gs.players[at].unknown_24 = rank;
			gs.players[at].unknown_28 = most;
			rank -= 1;
		}
		gs.game.players_by_rank = [0; Player::count as usize];
		for q in 1..Player::count as usize {
			let p = &gs.players[q];
			if gs.game.player_bits & bit(p.id) != 0 {
				let at = p.unknown_24 as usize;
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
	id.is_some_and(|id| gs.game.player_bits & bit(id) != 0)
}

fn human(gs: &GameState, id: Option<i32>) -> bool {
	id.is_some_and(|id| gs.game.human_players & bit(id) != 0)
}

fn quit(gs: &mut GameState) {
	gs.quit_game = 1;
	gs.back_to_menu = 1;
}

fn name_param(cx: &mut Cx<'_>, i: u32, k: i32) {
	let name = Player::civ_formal_name(cx, k);
	text_param_string(cx.es, i, &name, -1, -1);
}

/// A password's text field: MP_ENTER_PASSWORD's or the master's. The text
/// of a label the labels do not hold is none, which the popup's add_text
/// takes as nothing to add; the field's label is then empty, where the
/// original passes the null on.
fn password_field(cx: &mut Cx<'_>, popup: &mut Popup) {
	if let Some(text) = label(cx, password_text_label) {
		popup.add_text(cx, &text, false);
	}
	let field = label(cx, password_field_label).unwrap_or_default();
	popup.add_field(cx, &field, str_none.get(), password_size);
}

/// A copy of a list of offers that lives in the game's state, for the
/// diplomacy screen, which reads it while the state stays lent to the
/// screen.
fn copied(l: &TripleList) -> TripleList {
	let mut copy = TripleList {
		vtable: l.vtable,
		..TripleList::default()
	};
	let mut node = l.head;
	while let Some(n) = node.and_then(|n| l.nodes.get(n)) {
		let at = copy.nodes.insert(TripleNode {
			vtable: triple_node_vtable,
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
	copy.count = l.count;
	copy
}

/// MP_ENTER_PASSWORD with its text field: the password given, or none.
fn enter_password(cx: &mut Cx<'_>, popup: &mut Popup) {
	let screen = cx.ui.screen_player();
	name_param(cx, 1, screen);
	popup.text(
		cx,
		str_mp_enter_password.get(),
		none as i32,
		None,
		popup_flags_password,
	);
	password_field(cx, popup);
	let r = popup.show(cx);
	let password = if r == 0 {
		popup.entered(cx)
	} else {
		str_none.get().to_vec()
	};
	let screen = cx.ui.screen_player();
	cx.gs.players[screen as usize]
		.password
		.assign(cstr::view(&password));
}

/// The hotseat's password and the start of the person's turn; false where
/// it ended the game.
fn hotseat(cx: &mut Cx<'_>, slot: i32) -> bool {
	let mut popup = Popup::new(cx, PopupKind::shared);
	let started = hotseat_turn(cx, &mut popup, slot);
	popup.release(cx);
	started
}

fn hotseat_turn(cx: &mut Cx<'_>, popup: &mut Popup, slot: i32) -> bool {
	cx.ui.hide_main(cx.gs, cx.es);
	cx.ui.end_messages();
	let screen = cx.ui.screen_player();
	let none_set = cx.gs.players[screen as usize].password.view() == str_none.get();
	if cx.gs.game.turn == 0 && none_set {
		enter_password(cx, popup);
	} else if !none_set {
		loop {
			let screen = cx.ui.screen_player();
			name_param(cx, 1, screen);
			popup.text(
				cx,
				str_mp_retrieve_password.get(),
				password_size,
				Some(str_none.get()),
				popup_flags_password,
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
			popup.text(cx, str_mp_invalid_password.get(), -1, None, 0);
			popup.show(cx);
		}
	}
	if quitting(cx.gs) {
		return false;
	}
	let q = slot;
	cx.gs.game.unknown_158 = q;
	let mut phase = Popup::new(cx, PopupKind::shared);
	let leader = cx.gs.players[q as usize].custom_leader_name;
	text_param_string(cx.es, 0, leader.view(), none as i32, none as i32);
	text_param_int(cx.es, 0, q);
	phase.text(cx, str_movement_phase.get(), -1, None, 0);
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
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(u) = cx.gs.unit_list.object(i)
				&& cx.gs.units[u].owner == cx.ui.screen_player()
			{
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				cx.ui.center_on(cx.gs, cx.es, x, y, 0, false);
				break;
			}
			i += 1;
		}
	}
	cx.ui.show_turn_screens(cx.gs, cx.es);
	// The AIs' greetings and proposals [guess], and the trade.
	for r in 0..Player::count as i32 {
		let ai = |gs: &GameState, id: i32| in_game(gs, Some(id)) && id != 0 && !human(gs, Some(id));
		let screen = cx.ui.screen_player();
		if r != screen {
			let id = cx.gs.players[r as usize].id;
			if ai(cx.gs, id) && cx.gs.players[screen as usize].contact_waiting[r as usize] != 0 {
				Player::ai_greet(cx, screen, r);
			}
			let screen = cx.ui.screen_player();
			let id = cx.gs.players[r as usize].id;
			if r != screen
				&& ai(cx.gs, id)
				&& cx.gs.players[screen as usize].deal_waiting[r as usize] != 0
			{
				Player::ai_propose(cx, screen, r);
			}
		}
		let id = cx.gs.players[r as usize].id;
		let screen = cx.ui.screen_player();
		if id == 0 || !in_game(cx.gs, Some(id)) || r == screen {
			continue;
		}
		let (r_at, screen_at) = (r as usize, screen as usize);
		if cx.gs.players[r_at].hotseat_offers[screen_at].head.is_some()
			|| cx.gs.players[screen_at].hotseat_offers[r_at].head.is_some()
		{
			// The offers live in the players; the screen, which only reads
			// them, is given copies, so that the state stays lent to it.
			let mut theirs = copied(&cx.gs.players[r_at].hotseat_offers[screen_at]);
			let mut ours = copied(&cx.gs.players[screen_at].hotseat_offers[r_at]);
			cx.ui.diplomacy(
				cx.gs,
				cx.es,
				none as i32,
				0,
				r,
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

/// The people's turns: in a hotseat game from its player on (Game+0x158),
/// else the screen player's alone (the only person). Each person in the
/// game becomes the screen player; in a hotseat game but the barbarians'
/// [sic] its password asked (MP_ENTER_PASSWORD on its first turn, else
/// MP_RETRIEVE_PASSWORD until it or the master password is given, the
/// master's letting it set its own; cancelled, the game ends to the menu),
/// MOVEMENT_PHASE, the map at its capital or first unit, the windows anew,
/// the AIs' greetings and proposals [guess] and the trade between it and
/// each other player [guess: deals] (DiploForm_do_diplomacy), then its
/// production phase and the United Nations' vote; its start of turn
/// (unless loading says it had it), on its first turn of a new
/// single-player game civ3remaster.ini's starting rates, and autosave; its
/// turn on the main screen [guess]; and in a play-by-email game the next
/// person's offer (MP_PBEM_QUESTION), whose acceptance runs the turn
/// between the players' where it wraps round and saves the game. The original keeps the player
/// in a local 4 below the entry esp; the hotseat player is cleared at the
/// end.
pub fn people_turns(cx: &mut Cx<'_>) {
	let mut slot = if cx.gs.game.is_offline_mp != 0 {
		cx.gs.game.unknown_158
	} else {
		cx.gs.game.human_players = bit(cx.ui.screen_player());
		0
	};
	while slot < Player::count as i32 {
		if quitting(cx.gs) {
			break;
		}
		let q = slot;
		slot += 1;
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
				Player::do_production_phase(cx, screen);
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
			Player::begin_turn(cx, screen);
			let screen = cx.ui.screen_player();
			Player::review_units(cx, screen);
			let screen = cx.ui.screen_player();
			Player::begin_unit_turns(cx, screen);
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
		let mut popup = Popup::new(cx, PopupKind::shared);
		let bits = cx.gs.game.player_bits;
		let mut next = q + 1;
		let mut wrapped = false;
		if next == Player::count as i32 {
			next = 0;
			wrapped = true;
		}
		for _ in 0..Player::count {
			let nid = id_of(cx.gs, next);
			if nid.is_some_and(|nid| bits & bit(nid) != 0) && human(cx.gs, nid) {
				break;
			}
			next += 1;
			if next == Player::count as i32 {
				next = 0;
				wrapped = true;
			}
		}
		cx.gs.game.unknown_158 = next;
		name_param(cx, 0, next);
		popup.text(cx, str_mp_pbem_question.get(), -1, None, 0);
		let r = popup.show(cx);
		if r == 0 {
			if wrapped {
				interturn(cx);
			}
			save_game_dialog(cx);
			quit(cx.gs);
		} else if r == 1 {
			cx.ui.redraw_map();
		}
		popup.release(cx);
	}
	cx.gs.game.unknown_158 = 0;
}

/// The game: a new game's (mode 0) main screen set up, a loaded one's start
/// (0x521 for none); then the game started (game_start, with whether it was
/// loaded), and while it ends back to the menu, again. Each start: the
/// screens, the history, the map at the screen player's selected unit or
/// start, and but after a person's interrupted turn (loading) the map's
/// turn and reveal, the debug screen, the cursor, the units on water that
/// the original moves into a transport, and in a hotseat game the master
/// password (on a popup of its own), else the single game's start [guess];
/// the timer, and the turns: the people's (while loading), the turn between
/// the players', and the victory's check, until the quit flag or a game's
/// end. In a network game the network runs it [guess].
pub fn game_loop(cx: &mut Cx<'_>, mode: i32) {
	// The master password's popup: one frame slot of the original's for
	// every game this loop starts, each popup built over what the last left.
	let mut popup = Popup::new(cx, PopupKind::own_slot);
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
	} else if mode == loaded_none {
		mode = 0;
	}
	let start = |cx: &mut Cx<'_>, loaded: u8| cx.ui.front_end(cx.gs, cx.es, loaded != 0) != 0;
	prepare(cx);
	let loaded = u8::from(mode != 0);
	let mut done = start(cx, loaded);
	while !done {
		cx.ui.game_running(cx.gs, cx.es);
		if !is_multiplayer(cx.gs) {
			cx.ui.start_turns(cx.gs, cx.es);
			cx.ui.lay_out_advisor_map(cx.gs, cx.es);
		}
		if !cx.ui.loading() {
			History::record_turn(cx.gs);
		}
		cx.ui.history_book_start(cx.gs, cx.es);
		if !is_multiplayer(cx.gs) {
			let map = &cx.gs.scenario.map;
			let t = map.start_locations[cx.ui.screen_player() as usize] & 0xFFFF;
			let half = map.width >> 1;
			let y = checked_div(t, half, "game_loop");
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
				Map::place_scenario_things(cx);
			}
			let visible = cx.gs.scenario.game_setup.map_visible != 0;
			Map::reveal(cx, visible);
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
				let Some(u) = cx.gs.unit_list.object(id) else {
					continue;
				};
				let (r#type, x, y) = (cx.gs.units[u].r#type, cx.gs.units[u].x, cx.gs.units[u].y);
				if scenario::unit_type(cx.gs, r#type).unit_class == UnitType::sea {
					continue;
				}
				let t = map::tile_at(cx.gs, x, y);
				if cx.gs.tiles[t].is_water() == 0 {
					continue;
				}
				if let Some(transport) = Unit::select_transport(cx, u, x, y, false) {
					Unit::load(cx, u, transport);
				}
			}
			if !is_multiplayer(cx.gs) {
				if cx.gs.game.is_offline_mp != 0 {
					popup.open(cx);
					cx.ui.pause_input(cx.gs, cx.es);
					cx.ui.hide_main(cx.gs, cx.es);
					popup.text(
						cx,
						str_mp_enter_admin_password.get(),
						-1,
						None,
						popup_flags_password,
					);
					password_field(cx, popup);
					let cancelled = popup.show(cx) as u32 != 0;
					let password = if cancelled {
						str_none.get().to_vec()
					} else {
						popup.entered(cx)
					};
					cx.gs.game.password.assign(cstr::view(&password));
					cx.ui.resume_input(cx.gs, cx.es);
					popup.end(cx, PopupEnd::destruct);
				} else {
					game_start_single(cx);
				}
			}
		}
		cx.ui.end_busy(cx.gs, cx.es);
		cx.ui.start_turn_timer(cx.gs, cx.es);
		map_music_next_track(cx);
		if is_multiplayer(cx.gs) {
			cx.ui.run_game(cx.gs, cx.es);
			if is_multiplayer(cx.gs) {
				cx.ui.host_end(cx.gs, cx.es);
			}
		} else {
			while cx.gs.quit_game == 0 {
				people_turns(cx);
				if cx.gs.quit_game != 0 {
					break;
				}
				if cx.ui.loading() {
					continue;
				}
				let ended = cx.gs.game.end_kind;
				interturn(cx);
				if ended == -1 && cx.gs.game.end_kind != -1 {
					cx.gs.quit_game = 1;
					cx.gs.back_to_menu = 1;
				} else if victory::check(cx, false) {
					break;
				}
				cx.ui.pump_messages_idle(cx.gs, cx.es);
			}
			deferred_deletions_flush(cx);
		}
		cx.ui.leave_main(cx.gs, cx.es);
		map_music_poll(cx);
		new_game::reset(cx);
		if cx.gs.back_to_menu == 0 {
			break;
		}
		prepare(cx);
		done = start(cx, loaded);
	}
	game_cleanup(cx);
	cx.ui.pause_input(cx.gs, cx.es);
}

impl Date {
	/// The turns of each of the GAME's seven parts of the time scale count
	/// its time units a turn (unsigned, as the original compares them); those
	/// past the last count one each. In years the date's year is the start's
	/// plus them; in months and weeks, from the start's month or week, the
	/// year and the month or week of it. Another unit leaves the date. The
	/// original reads time units through two aliases of the same GAME array
	/// (0x009c4130).
	pub fn set_turn(&mut self, gs: &GameState, turn: i32) {
		let units = self.units_at_turn(gs, turn as u32) as u32;
		let setup = &gs.scenario.game_setup;
		let split = |start: i32, per_year: i32| {
			let i = units.wrapping_add(start as u32).wrapping_sub(1) as i32;
			let year = ((i / per_year) as u32).wrapping_add(setup.start_year as u32) as i32;
			(year, i % per_year)
		};
		match self.unit {
			Date::years => self.year = units.wrapping_add(setup.start_year as u32) as i32,
			Date::months => (self.year, self.month) = split(setup.start_month, 12),
			Date::weeks => (self.year, self.week) = split(setup.start_week, 52),
			_ => {}
		}
	}
}

/// A game's start made ready (cdecl), where one is pending (start_pending):
/// the input resumed, and the game's rules the new game's.
pub fn game_prepare_start(cx: &mut Cx<'_>) -> u32 {
	cx.ui.resume_input(cx.gs, cx.es);
	cx.gs.game.flags = cx.gs.new_game.rules;
	cx.gs.game.flags
}

#[cfg(test)]
mod tests;
