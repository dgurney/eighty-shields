//! Victory condition evaluation and United Nations elections.

use civ3_base::literals::source::{
	str_caret, str_diplo_victory_vote, str_diplo_victory_vote_option,
	str_diplo_victory_vote_results, str_game_over_man, str_no_diplo_victory, str_period_spaces,
	str_space,
};
use civ3_base::x86::ftol;
use civ3_core::timer::milliseconds;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::dates::date_format;
use crate::engine::dataio::BlockOwner;
use crate::game::{Date, Game};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::labels;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Player;
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, find_city, scenario};
use crate::victory_end::end;

mod source_literals {
	civ3_base::string!(pub str_retire_warning = b"RETIREWARNING");
}
use source_literals::str_retire_warning;

const none: u32 = 0xFFFF_FFFF;
const player_count: i32 = Player::count as i32;

const allows_domination: u32 = 0x1;
const allows_space_race: u32 = 0x2;
const allows_diplomatic: u32 = 0x4;
const allows_conquest: u32 = 0x8;
const allows_culture: u32 = 0x10;
const allows_wonders: u32 = 0x10000;
const point_games: u32 = 0x26000;
const alliance_count: usize = 5;
const lake: i32 = 0xb;
const city_culture_to_win: usize = 1;
const domination_land: usize = 3;
const domination_population: usize = 4;
const united_nations_flag: u32 = 0x2000;
const election_turns: i32 = 10;
const warning_turns: i32 = 20;
const pending_un_vote: u32 = 0x200;

fn percent_of(percent: i32, total: i32) -> i32 {
	((percent as u32).wrapping_mul(total as u32) as i32) / 100
}

/// Half of non-barbarian players in the game, truncated toward zero.
fn majority(bits: u32) -> i32 {
	(bits.count_ones() as i32 - 1) / 2
}

fn alliance_of_race(gs: &GameState, race: i32) -> i32 {
	gs.scenario.game_setup.civ_alliance(race)
}
fn alliance_of(gs: &GameState, p: i32) -> i32 {
	alliance_of_race(gs, gs.players[p as usize].race)
}
fn allied(gs: &GameState, alliances: bool, p: i32) -> bool {
	alliances && player_in_game(gs, gs.players[p as usize].id) && alliance_of(gs, p) != 0
}
fn in_game(gs: &GameState, p: i32) -> bool {
	player_in_game(gs, gs.players[p as usize].id)
}

#[derive(Default)]
struct AllianceSums {
	sum: [i32; alliance_count],
	winner: [i32; alliance_count],
}

impl AllianceSums {
	fn add(&mut self, screen: i32, a: usize, p: i32) {
		if p == screen {
			self.winner[a] = p;
		} else if self.winner[a] == 0 {
			self.winner[a] = p;
		}
	}
}

fn add_score(sum: i32, gs: &GameState, p: i32) -> i32 {
	ftol(f64::from(sum) + f64::from(gs.players[p as usize].score.get()))
}

fn set_text(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8], flags: u32) {
	popup.text(cx, key, none as i32, None, flags);
}

/// A label's text, empty where the labels' table does not hold it
/// (check_ptr's null), which the original passes on.
fn label(cx: &Cx<'_>, offset: u32) -> Vec<u8> {
	crate::state::labels::get(cx.gs, cx.es, offset)
		.map(<[u8]>::to_vec)
		.unwrap_or_default()
}

/// GAMEOVERMAN on a popup of its own, ended by its destructor after the
/// answer: whether the player leaves the game.
fn ask_game_over(cx: &mut Cx<'_>) -> bool {
	let mut popup = Popup::new(cx, PopupKind::own);
	set_text(cx, &mut popup, str_game_over_man.get(), 0);
	let over = popup.show(cx) == 0;
	if over {
		cx.gs.back_to_menu = 1;
		cx.gs.quit_game = 1;
	}
	popup.end(cx, PopupEnd::destruct);
	popup.release(cx);
	over
}

fn show_results(cx: &mut Cx<'_>, popup: &mut Popup, votes: &[i32]) {
	set_text(cx, popup, str_diplo_victory_vote_results.get(), 0);
	for p in 1..player_count {
		if !in_game(cx.gs, p) {
			continue;
		}
		cx.es.temp_str[0] = 0;
		cx.es.temp_append(str_caret.get());
		let name = Player::leader_name(cx, p);
		cx.es.temp_append(&name);
		cx.es.temp_append(str_space.get());
		let choice = votes[p as usize];
		if choice == 0 {
			let abstains = label(cx, labels::abstains);
			cx.es.temp_append(&abstains);
		} else {
			let votes_for = label(cx, labels::votes_for);
			cx.es.temp_append(&votes_for);
			cx.es.temp_append(str_space.get());
			let name = Player::leader_name(cx, choice);
			cx.es.temp_append(&name);
		}
		cx.es.temp_append(str_period_spaces.get());
		let text = cx.es.temp_str.view().to_vec();
		popup.add_text(cx, &text, false);
	}
	popup.show(cx);
}

fn count_votes(gs: &mut GameState, candidates: &[u8], votes: &[i32]) {
	for p in 1..player_count {
		if !in_game(gs, p) || candidates[p as usize] == 0 {
			continue;
		}
		let mut n = 0;
		for q in 1..player_count {
			if in_game(gs, q) && votes[q as usize] == p {
				n += 1;
			}
		}
		if n > majority(gs.game.player_bits) {
			gs.game.end_kind = Game::end_diplomatic;
			gs.game.winner = p;
			return;
		}
	}
}

fn tell_no_winner(cx: &mut Cx<'_>, popup: &mut Popup) {
	let flags = if is_multiplayer(cx.gs) {
		Popup::not_now
	} else {
		0
	};
	set_text(cx, popup, str_no_diplo_victory.get(), flags);
	popup.show(cx);
}

fn add_ballot(cx: &mut Cx<'_>, popup: &mut Popup, candidates: &[u8]) {
	let abstain = label(cx, labels::abstain);
	popup.add_choice(cx, &abstain, 0);
	for q in 1..player_count {
		if in_game(cx.gs, q) && candidates[q as usize] != 0 {
			let name = Player::leader_name(cx, q);
			popup.add_choice(cx, &name, q);
		}
	}
}

/// The check's counts: the territory's tiles of land (and lakes) by owner
/// and the citizens by owner, in one buffer as the original lays them out,
/// the people first and the land from 0x40, so that a territory byte
/// indexes land[0..255] and an owner past 0x40 counts in the land.
struct Counts {
	counts: [i32; 0x40 + 0x100],
}

impl Counts {
	fn people(&self, p: i32) -> i32 {
		self.counts[p as usize]
	}
	fn land(&self, p: i32) -> i32 {
		self.counts[0x40 + p as usize]
	}
}

struct Check {
	alliances: bool,
	counts: Counts,
	total_land: i32,
	total_people: i32,
}

impl Check {
	fn open(gs: &GameState) -> bool {
		gs.game.end_kind == Game::end_none
	}
	fn end(gs: &mut GameState, kind: i32, winner: i32) {
		gs.game.end_kind = kind;
		gs.game.winner = winner;
	}

	fn victory_points(&self, cx: &mut Cx<'_>) {
		let limit = cx.gs.game.victory_point_limit;
		if self.alliances {
			let mut s = AllianceSums::default();
			for p in 1..player_count {
				if !in_game(cx.gs, p) {
					continue;
				}
				let a = alliance_of(cx.gs, p) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] += cx.gs.players[p as usize].victory_points[0];
				s.add(cx.ui.screen_player(), a, p);
			}
			for a in 1..alliance_count {
				if s.sum[a] >= limit {
					Check::end(cx.gs, Game::end_victory_points, s.winner[a]);
					break;
				}
			}
		}
		for p in 0..player_count {
			if allied(cx.gs, self.alliances, p) {
				continue;
			}
			if cx.gs.players[p as usize].victory_points[0] >= limit {
				Check::end(cx.gs, Game::end_victory_points, p);
				return;
			}
		}
	}

	fn conquest(&self, cx: &mut Cx<'_>) {
		let bits = cx.gs.game.player_bits;
		if bits.count_ones() == 2 {
			for p in 1..player_count {
				if in_game(cx.gs, p) {
					Check::end(cx.gs, Game::end_conquest, p);
					return;
				}
			}
			return;
		}
		if !cx.gs.scenario.game_setup.has_alliances() {
			return;
		}
		let mut only = -1;
		let mut last = 0;
		for p in 1..player_count {
			if !in_game(cx.gs, p) {
				continue;
			}
			let a = alliance_of(cx.gs, p);
			last = p;
			if a == 0 {
				return;
			}
			if only == -1 {
				only = a;
			} else if a != only {
				return;
			}
		}
		if only <= 0 {
			return;
		}
		let screen = cx.ui.screen_player();
		let winner = if in_game(cx.gs, screen) { screen } else { last };
		Check::end(cx.gs, Game::end_conquest, winner);
	}

	fn space_race(&self, gs: &mut GameState) {
		let parts = gs.scenario.rules.spaceship_part_count;
		if parts <= 0 {
			return;
		}
		for p in 1..player_count {
			if !in_game(gs, p) {
				continue;
			}
			let needed = gs
				.scenario
				.rules
				.spaceship_parts
				.as_ref()
				.expect("the rules' spaceship parts, of their count");
			let have = gs.players[p as usize]
				.spaceship_parts
				.as_ref()
				.expect("a player's spaceship parts, of the rules' count");
			let mut j = 0;
			while j < parts {
				if i32::from(have[j as usize]) < needed[j as usize] {
					break;
				}
				j += 1;
			}
			if j == parts {
				Check::end(gs, Game::end_space_race, p);
				return;
			}
		}
	}

	fn wonders(&self, cx: &mut Cx<'_>) {
		let mut all: u8 = 1;
		for b in 0..cx.gs.scenario.building_count {
			if scenario::building(cx.gs, b).characteristics & Building::wonder != 0 {
				all &= cx.gs.game.wonder_built(b);
			}
		}
		if all == 0 {
			return;
		}
		let mut winner = 0;
		let mut best: f32 = 0.0;
		let points = |gs: &GameState| gs.game.flags & point_games != 0;
		if self.alliances {
			let mut s = AllianceSums::default();
			for p in 1..player_count {
				if !in_game(cx.gs, p) {
					continue;
				}
				let a = alliance_of(cx.gs, p) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] = if points(cx.gs) {
					s.sum[a] + cx.gs.players[p as usize].victory_points[0]
				} else {
					add_score(s.sum[a], cx.gs, p)
				};
				s.add(cx.ui.screen_player(), a, p);
			}
			for a in 1..alliance_count {
				if f64::from(s.sum[a]) > f64::from(best) {
					best = f64::from(s.sum[a]) as f32;
					winner = s.winner[a];
				}
			}
		}
		for p in 1..player_count {
			if allied(cx.gs, self.alliances, p) || !in_game(cx.gs, p) {
				continue;
			}
			if points(cx.gs) {
				let vp = cx.gs.players[p as usize].victory_points[0];
				if !(f64::from(vp) > f64::from(best)) {
					continue;
				}
				best = f64::from(vp) as f32;
			} else {
				let sc = cx.gs.players[p as usize].score.get();
				if !(f64::from(sc) > f64::from(best)) {
					continue;
				}
				best = sc;
			}
			winner = p;
		}
		Check::end(cx.gs, Game::end_wonders, winner);
	}

	fn domination(&self, cx: &mut Cx<'_>) {
		let land_limit =
			|gs: &GameState| percent_of(gs.game.unknown_340[domination_land], self.total_land);
		let people_limit = |gs: &GameState| {
			percent_of(
				gs.game.unknown_340[domination_population],
				self.total_people,
			)
		};
		if self.alliances {
			let mut lands = AllianceSums::default();
			let mut peoples = AllianceSums::default();
			for p in 1..player_count {
				if !in_game(cx.gs, p) {
					continue;
				}
				let a = alliance_of(cx.gs, p) as usize;
				if a == 0 {
					continue;
				}
				lands.sum[a] += self.counts.land(p);
				peoples.sum[a] += self.counts.people(p);
				lands.add(cx.ui.screen_player(), a, p);
			}
			for a in 1..alliance_count {
				if lands.sum[a] <= land_limit(cx.gs) || peoples.sum[a] <= people_limit(cx.gs) {
					continue;
				}
				let screen = cx.ui.screen_player();
				let race = cx.gs.players[screen as usize].race;
				if alliance_of_race(cx.gs, race) == a as i32 {
					lands.winner[a] = cx.ui.screen_player();
				}
				Check::end(cx.gs, Game::end_domination, lands.winner[a]);
				break;
			}
		}
		if !Check::open(cx.gs) {
			return;
		}
		for p in 1..player_count {
			if allied(cx.gs, self.alliances, p) || !in_game(cx.gs, p) {
				continue;
			}
			if self.counts.land(p) > land_limit(cx.gs)
				&& self.counts.people(p) > people_limit(cx.gs)
			{
				Check::end(cx.gs, Game::end_domination, p);
				return;
			}
		}
	}

	fn culture(&self, cx: &mut Cx<'_>) {
		let needed = cx.gs.game.unknown_340[city_culture_to_win];
		let mut id = 0;
		while id <= cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, id) {
				let c = &cx.gs.cities[city];
				let owner = c.owner;
				if c.culture[usize::from(owner)] >= needed {
					Check::end(cx.gs, Game::end_culture, i32::from(owner));
					break;
				}
			}
			id += 1;
		}
		if !Check::open(cx.gs) {
			return;
		}
		let to_win = |gs: &mut GameState| Game::culture_to_win(gs);
		if self.alliances {
			let mut s = AllianceSums::default();
			for p in 1..player_count {
				if !in_game(cx.gs, p) {
					continue;
				}
				let a = alliance_of(cx.gs, p) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] += cx.gs.players[p as usize].culture.total;
				s.add(cx.ui.screen_player(), a, p);
			}
			for a in 1..alliance_count {
				let mine = s.sum[a];
				if mine < to_win(cx.gs) {
					continue;
				}
				let mut twice = true;
				for b in 1..alliance_count {
					if b != a && s.sum[b] > mine / 2 {
						twice = false;
					}
				}
				if twice {
					Check::end(cx.gs, Game::end_culture, s.winner[a]);
					break;
				}
			}
		}
		for p in 1..player_count {
			if !in_game(cx.gs, p) || allied(cx.gs, self.alliances, p) {
				continue;
			}
			let mine = cx.gs.players[p as usize].culture.total;
			if mine < to_win(cx.gs) {
				continue;
			}
			let mut twice = true;
			for q in 1..player_count {
				if in_game(cx.gs, q) && q != p && cx.gs.players[q as usize].culture.total > mine / 2
				{
					twice = false;
				}
			}
			if twice {
				Check::end(cx.gs, Game::end_culture, p);
				return;
			}
		}
	}

	fn united_nations(&self, cx: &mut Cx<'_>) {
		let mut candidates = [0u8; Player::count as usize];
		let mut votes = [0i32; Player::count as usize];
		let mut owner = -1;
		let mut count = 0;
		for p in 1..player_count {
			if !in_game(cx.gs, p) {
				continue;
			}
			if Player::count_wonders_with_flag(cx.gs, p, united_nations_flag, None) != 0 {
				owner = p;
			} else if self.counts.land(p) <= self.total_land / 4
				&& self.counts.people(p) <= self.total_people / 4
			{
				continue;
			}
			candidates[p as usize] = 1;
			count += 1;
			cx.gs.game.un_candidates[p as usize] = 1;
		}
		if owner == -1 {
			return;
		}
		if cx.gs.game.un_countdown > 0 {
			if is_multiplayer(cx.gs) {
				if cx.gs.un_last_turn == cx.gs.game.turn {
					return;
				}
				cx.gs.un_last_turn = cx.gs.game.turn;
			}
			cx.gs.game.un_countdown -= 1;
			return;
		}
		cx.gs.game.un_countdown = election_turns;
		// The owner's question and the vote are built in one frame slot of
		// the original's, the vote over what the question left.
		let mut popup = Popup::new(cx, PopupKind::own_slot);
		self.election(cx, &mut popup, owner, count, &mut candidates, &mut votes);
		popup.release(cx);
	}

	fn election(
		&self,
		cx: &mut Cx<'_>,
		popup: &mut Popup,
		owner: i32,
		count: i32,
		candidates: &mut [u8; Player::count as usize],
		votes: &mut [i32; Player::count as usize],
	) {
		let mut accepted;
		if player_is_human(cx.gs, cx.gs.players[owner as usize].id) {
			if owner == cx.ui.screen_player() {
				if is_multiplayer(cx.gs) {
					let deferred_owner = &mut cx.gs.mp_object;
					deferred_owner.deferred_popup = pending_un_vote;
					for k in 1..5 {
						deferred_owner.deferred_args[k - 1] = none as i32;
					}
					cx.gs.mp_object.unknown_213f = 1;
					accepted = false;
				} else {
					popup.open(cx);
					set_text(cx, popup, str_diplo_victory_vote_option.get(), 0);
					accepted = popup.show(cx) == 0;
					popup.end(cx, PopupEnd::destroy);
				}
			} else {
				accepted = !is_multiplayer(cx.gs) && cx.gs.game.is_offline_mp == 0;
			}
		} else {
			accepted = Player::accepts_election(cx.gs, owner);
		}
		cx.gs.game.un_accepted = u8::from(accepted);
		cx.gs.game.un_owner = owner;
		if cx.gs.game.is_offline_mp != 0 {
			let screen = cx.ui.screen_player();
			hotseat_vote(cx, screen);
			accepted = false;
		}
		if is_multiplayer(cx.gs) {
			if accepted
				&& !player_is_human(cx.gs, cx.gs.players[owner as usize].id)
				&& is_multiplayer_host(cx.gs)
			{
				cx.ui.un_election(cx.gs, cx.es);
			}
			return;
		}
		if !accepted {
			return;
		}
		popup.open(cx);
		if count == 1 {
			let mut most = 0;
			let mut other = -1;
			for p in 1..player_count {
				if in_game(cx.gs, p) && candidates[p as usize] == 0 && self.counts.people(p) > most
				{
					most = self.counts.people(p);
					other = p;
				}
			}
			if other != -1 {
				candidates[other as usize] = 1;
				cx.gs.game.un_candidates[other as usize] = 1;
			}
		}
		for p in 1..player_count {
			if !in_game(cx.gs, p) {
				continue;
			}
			if p != cx.ui.screen_player() {
				Player::vote(cx.gs, p, candidates, votes);
				continue;
			}
			cx.ui.popup_player_list(6);
			set_text(cx, popup, str_diplo_victory_vote.get(), 0);
			add_ballot(cx, popup, candidates);
			let choice = popup.show(cx);
			votes[p as usize] = choice;
			cx.gs.game.un_votes[p as usize] = choice;
			cx.ui.popup_player_list(0);
			let screen = cx.ui.screen_player();
			cx.gs.game.un_voted[screen as usize] = 1;
		}
		show_results(cx, popup, votes);
		count_votes(cx.gs, candidates, votes);
		if Check::open(cx.gs) {
			tell_no_winner(cx, popup);
		}
		popup.end(cx, PopupEnd::destruct);
	}

	fn warn_of_turn_limit(&self, cx: &mut Cx<'_>, form: &mut Popup) {
		let limit = cx.gs.game.turn_limit;
		if cx.gs.turn_limit_warned != 0 || cx.gs.game.turn != limit - warning_turns {
			return;
		}
		cx.es.temp_str[0] = 0;
		let mut date = Date::new(cx.gs, BlockOwner::Frame, 0);
		date.set_turn(cx.gs, limit);
		let mut out = *cx.es.temp_str;
		date_format(cx, out.data_mut(), &mut date);
		*cx.es.temp_str = out;
		let text = cx.es.temp_str.view().to_vec();
		text_param_string(cx.es, 0, &text, none as i32, none as i32);
		let flags = if is_multiplayer(cx.gs) {
			Popup::not_now
		} else {
			0
		};
		set_text(cx, form, str_retire_warning.get(), flags);
		form.show(cx);
		cx.gs.turn_limit_warned = 1;
	}

	fn score(&self, cx: &mut Cx<'_>) -> bool {
		let gs = &mut *cx.gs;
		if gs.game.turn != gs.game.turn_limit {
			if !is_multiplayer(gs) || gs.game.time_limit == 0 {
				return false;
			}
			let mp = &mut gs.mp_object;
			if mp.clock_started != 0 {
				if mp.paused == 0 {
					let now = milliseconds();
					mp.clock += now.wrapping_sub(mp.clock_started) as i32;
				}
				mp.clock_started = milliseconds();
			}
			if (mp.clock as u32) < gs.game.time_limit {
				return false;
			}
		}
		if is_multiplayer(cx.gs) && cx.gs.mp_object.end_requested == 0 {
			if is_multiplayer(cx.gs) {
				cx.ui.request_end(cx.gs, cx.es);
			}
			return false;
		}
		let gs = &mut *cx.gs;
		let mut best: f32 = 0.0;
		let mut by_score = 0;
		let mut by_points = 0;
		let mut most = 0;
		let mut tied: u32 = 0;
		if self.alliances {
			let mut s = AllianceSums::default();
			let points = gs.game.flags & point_games != 0;
			for p in 1..player_count {
				if !in_game(gs, p) {
					continue;
				}
				let a = alliance_of(gs, p) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] = if points {
					s.sum[a] + gs.players[p as usize].victory_points[0]
				} else {
					add_score(s.sum[a], gs, p)
				};
				s.add(cx.ui.screen_player(), a, p);
			}
			for a in 1..alliance_count {
				if points {
					if s.sum[a] > most {
						most = s.sum[a];
						by_points = s.winner[a];
					}
					continue;
				}
				if f64::from(s.sum[a]) > f64::from(best) {
					best = f64::from(s.sum[a]) as f32;
					by_score = s.winner[a];
				}
			}
		}
		for p in 1..player_count {
			if allied(gs, self.alliances, p) || !in_game(gs, p) {
				continue;
			}
			let sc = gs.players[p as usize].score.get();
			if f64::from(sc) > f64::from(best) {
				by_score = p;
				best = sc;
			}
			let vp = gs.players[p as usize].victory_points[0];
			if most > 0 && vp == most {
				tied |= 1 << p as u32;
			} else if vp > most {
				most = vp;
				by_points = p;
				tied = 1 << p as u32;
			}
		}
		gs.game.end_kind = Game::end_score;
		if most <= 0 {
			gs.game.winner = by_score;
		} else if tied & tied.wrapping_sub(1) == 0 {
			gs.game.winner = by_points;
		} else {
			let mut winner = 0;
			let mut best_tied = 0.0f64;
			for p in 1..player_count {
				if !in_game(gs, p) || tied & (1 << p as u32) == 0 {
					continue;
				}
				let s = f64::from(gs.players[p as usize].score.get());
				if !(best_tied < s) {
					continue;
				}
				best_tied = s;
				winner = p;
			}
			gs.game.winner = winner;
		}
		true
	}
}

/// Checks victory conditions after each turn; returns true if the game ends without continuing.
pub fn check(cx: &mut Cx<'_>, from_network: bool) -> bool {
	let network_game = is_multiplayer(cx.gs);
	if is_multiplayer(cx.gs) && cx.gs.mp_object.unknown_213f != 0 && !from_network {
		return false;
	}
	let mut form = Popup::new(cx, PopupKind::shared);
	let ended = check_with(cx, &mut form, network_game);
	form.release(cx);
	ended
}

fn check_with(cx: &mut Cx<'_>, form: &mut Popup, network_game: bool) -> bool {
	if cx.gs.quit_game != 0 {
		return true;
	}
	if cx.gs.game.end_kind != Game::end_none {
		return false;
	}
	let mut counts = Counts {
		counts: [0; 0x40 + 0x100],
	};
	let mut total_land = 0;
	let mut total_people = 0;
	let gs = &*cx.gs;
	let map = &gs.scenario.map;
	for i in 0..i32::from(map.tile_count) {
		let t = &gs.tiles[map.tile(gs, i)];
		if t.is_water() != 0 && t.terrain_type() != lake {
			continue;
		}
		counts.counts[0x40 + usize::from(t.get_territory())] += 1;
		total_land += 1;
	}
	let mut id = 0;
	while id <= gs.city_list.last {
		if let Some(city) = find_city(gs, id) {
			let c = &gs.cities[city];
			let citizens = c.population.size;
			let owner = usize::from(c.owner);
			counts.counts[owner] += citizens;
			total_people += citizens;
		}
		id += 1;
	}
	let alliances =
		gs.scenario.game_setup.has_alliances() && gs.scenario.game_setup.alliance_victory_type != 0;
	let k = Check {
		alliances,
		counts,
		total_land,
		total_people,
	};

	let flags = |gs: &GameState| gs.game.flags;
	if flags(cx.gs) & point_games != 0 && Check::open(cx.gs) {
		k.victory_points(cx);
	}
	if flags(cx.gs) & allows_conquest != 0 && Check::open(cx.gs) {
		k.conquest(cx);
	}
	if flags(cx.gs) & allows_space_race != 0 && Check::open(cx.gs) {
		k.space_race(cx.gs);
	}
	if flags(cx.gs) & allows_wonders != 0 && Check::open(cx.gs) {
		k.wonders(cx);
	}
	if flags(cx.gs) & allows_domination != 0 && Check::open(cx.gs) {
		k.domination(cx);
	}
	if flags(cx.gs) & allows_culture != 0 && Check::open(cx.gs) {
		k.culture(cx);
	}
	if flags(cx.gs) & allows_diplomatic != 0
		&& !(is_multiplayer(cx.gs) && cx.gs.mp_object.unknown_213f != 0)
		&& Check::open(cx.gs)
	{
		k.united_nations(cx);
	}
	if Check::open(cx.gs) {
		k.warn_of_turn_limit(cx, form);
		if Check::open(cx.gs) && !k.score(cx) {
			return false;
		}
	}
	if Check::open(cx.gs) {
		return false;
	}

	let kind = cx.gs.game.end_kind;
	if kind == Game::end_space_race
		&& cx.gs.game.winner == cx.ui.screen_player()
		&& !is_multiplayer(cx.gs)
	{
		cx.ui.spaceship_changed(cx.gs, cx.es, true);
		cx.ui.victory_movie(cx.gs, cx.es, true);
	}
	if is_multiplayer(cx.gs) {
		cx.ui.close(cx.gs, cx.es);
	}
	let (kind, winner) = (cx.gs.game.end_kind, cx.gs.game.winner);
	end(cx, kind, winner);
	cx.gs.turn_limit_warned = 0;
	if is_multiplayer(cx.gs) || network_game {
		cx.gs.back_to_menu = 1;
		cx.gs.quit_game = 1;
		return true;
	}
	ask_game_over(cx)
}

pub fn hotseat_vote(cx: &mut Cx<'_>, player: i32) {
	let mut popup = Popup::new(cx, PopupKind::own);
	hotseat_ballot(cx, &mut popup, player);
	popup.release(cx);
}

fn hotseat_ballot(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let g = &cx.gs.game;
	if !player_is_human(cx.gs, cx.gs.players[player as usize].id)
		|| g.un_accepted == 0
		|| g.is_offline_mp == 0
		|| g.un_voted[player as usize] != 0
	{
		popup.end(cx, PopupEnd::destroy);
		return;
	}
	let screen = cx.ui.screen_player();
	for q in 1..player_count {
		if !in_game(cx.gs, q) || q != screen {
			continue;
		}
		cx.ui.popup_player_list(6);
		set_text(cx, popup, str_diplo_victory_vote.get(), 0);
		let candidates = cx.gs.game.un_candidates;
		add_ballot(cx, popup, &candidates);
		let before = cx.gs.game.un_votes[q as usize];
		let choice = popup.show(cx);
		cx.ui.popup_player_list(0);
		cx.gs.game.un_votes[q as usize] = choice + before;
		let screen = cx.ui.screen_player();
		cx.gs.game.un_voted[screen as usize] = 1;
	}

	let mut candidates = cx.gs.game.un_candidates;
	let mut votes = cx.gs.game.un_votes;
	let mut voted = 0;
	let mut people = 0;
	for k in 0..Player::count as usize {
		if cx.gs.game.un_voted[k] != 0 {
			voted += 1;
		}
		let id = cx.gs.players[k].id;
		if player_in_game(cx.gs, id) && player_is_human(cx.gs, id) {
			people += 1;
		}
	}
	if voted >= people {
		for q in 1..player_count {
			let id = cx.gs.players[q as usize].id;
			if player_in_game(cx.gs, id) && !player_is_human(cx.gs, id) {
				Player::vote(cx.gs, q, &mut candidates, &mut votes);
			}
		}
		show_results(cx, popup, &votes);
		count_votes(cx.gs, &candidates, &votes);
		if cx.gs.game.end_kind == Game::end_none {
			tell_no_winner(cx, popup);
		}
		if cx.gs.game.end_kind != Game::end_none {
			let (kind, winner) = (cx.gs.game.end_kind, cx.gs.game.winner);
			end(cx, kind, winner);
			ask_game_over(cx);
		}
	}
	popup.end(cx, PopupEnd::destruct);
}

impl Player {
	pub fn accepts_election(gs: &mut GameState, player: i32) -> bool {
		let id = gs.players[player as usize].id;
		let mut friends = 1;
		for q in 1..player_count {
			if !in_game(gs, q) || q == id {
				continue;
			}
			if Player::mood_toward(gs, q, id, 1) == 0 {
				friends += 1;
			}
		}
		friends > majority(gs.game.player_bits)
	}

	pub fn vote(gs: &mut GameState, player: i32, candidates: &mut [u8], votes: &mut [i32]) {
		let id = gs.players[player as usize].id;
		let mut lowest = 0;
		let mut choice = 0;
		for q in 1..player_count {
			if !in_game(gs, q) || candidates[q as usize] == 0 {
				continue;
			}
			if q == id {
				votes[id as usize] = q;
				return;
			}
			let attitude = Player::attitude_toward(gs, player, q, 1);
			if attitude < lowest {
				lowest = attitude;
				choice = q;
			}
		}
		votes[id as usize] = choice;
	}
}

#[cfg(test)]
pub(crate) mod tests;
