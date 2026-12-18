//! Victory condition evaluation and United Nations elections.

use civ3_base::literals::source::{
	STR_CARET, STR_DIPLO_VICTORY_VOTE, STR_DIPLO_VICTORY_VOTE_OPTION,
	STR_DIPLO_VICTORY_VOTE_RESULTS, STR_GAME_OVER_MAN, STR_NO_DIPLO_VICTORY, STR_PERIOD_SPACES,
	STR_SPACE,
};
use civ3_base::x86::ftol;
use civ3_core::timer::milliseconds;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::dates::say_date;
use crate::engine::dataio::BlockOwner;
use crate::game::{Game, GameDate};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::labels;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, find_city, scenario};
use crate::victory_end::end_sequence;

mod source_literals {
	pub const STR_RETIRE_WARNING: &[u8] = b"RETIREWARNING";
}
use source_literals::STR_RETIRE_WARNING;

const NONE: u32 = 0xFFFF_FFFF;
const PLAYER_COUNT: i32 = Leader::COUNT as i32;

const ALLOWS_DOMINATION: u32 = 0x1;
const ALLOWS_SPACE_RACE: u32 = 0x2;
const ALLOWS_DIPLOMATIC: u32 = 0x4;
const ALLOWS_CONQUEST: u32 = 0x8;
const ALLOWS_CULTURE: u32 = 0x10;
const ALLOWS_WONDERS: u32 = 0x10000;
const POINT_GAMES: u32 = 0x26000;
const ALLIANCE_COUNT: usize = 5;
const LAKE: i32 = 0xb;
const CITY_CULTURE_TO_WIN: usize = 1;
const DOMINATION_LAND: usize = 3;
const DOMINATION_POPULATION: usize = 4;
const ELECTION_TURNS: i32 = 10;
const WARNING_TURNS: i32 = 20;
const PENDING_UN_VOTE: u32 = 0x200;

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
fn alliance_of(gs: &GameState, player: i32) -> i32 {
	alliance_of_race(gs, gs.players[player as usize].race)
}
fn allied(gs: &GameState, alliances: bool, player: i32) -> bool {
	alliances && player_in_game(gs, gs.players[player as usize].id) && alliance_of(gs, player) != 0
}
fn in_game(gs: &GameState, player: i32) -> bool {
	player_in_game(gs, gs.players[player as usize].id)
}

#[derive(Default)]
struct AllianceSums {
	sum: [i32; ALLIANCE_COUNT],
	winner: [i32; ALLIANCE_COUNT],
}

impl AllianceSums {
	fn add(&mut self, screen: i32, a: usize, player: i32) {
		if player == screen {
			self.winner[a] = player;
		} else if self.winner[a] == 0 {
			self.winner[a] = player;
		}
	}
}

fn add_score(sum: i32, gs: &GameState, player: i32) -> i32 {
	ftol(f64::from(sum) + f64::from(gs.players[player as usize].score.get()))
}

fn set_text(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8], flags: u32) {
	popup.text(cx, key, NONE as i32, None, flags);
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
	let mut popup = Popup::new(cx, PopupKind::Own);
	set_text(cx, &mut popup, STR_GAME_OVER_MAN, 0);
	let over = popup.show(cx) == 0;
	if over {
		cx.gs.back_to_menu = 1;
		cx.gs.quit_game = 1;
	}
	popup.end(cx, PopupEnd::Destruct);
	popup.release(cx);
	over
}

fn show_results(cx: &mut Cx<'_>, popup: &mut Popup, votes: &[i32]) {
	set_text(cx, popup, STR_DIPLO_VICTORY_VOTE_RESULTS, 0);
	for player in 1..PLAYER_COUNT {
		if !in_game(cx.gs, player) {
			continue;
		}
		cx.es.temp_str[0] = 0;
		cx.es.temp_append(STR_CARET);
		let name = Leader::leader_name(cx, player);
		cx.es.temp_append(&name);
		cx.es.temp_append(STR_SPACE.get());
		let choice = votes[player as usize];
		if choice == 0 {
			let abstains = label(cx, labels::ABSTAINS);
			cx.es.temp_append(&abstains);
		} else {
			let votes_for = label(cx, labels::VOTES_FOR);
			cx.es.temp_append(&votes_for);
			cx.es.temp_append(STR_SPACE.get());
			let name = Leader::leader_name(cx, choice);
			cx.es.temp_append(&name);
		}
		cx.es.temp_append(STR_PERIOD_SPACES);
		let text = cx.es.temp_str.view().to_vec();
		popup.add_text(cx, &text, false);
	}
	popup.show(cx);
}

fn count_votes(gs: &mut GameState, candidates: &[u8], votes: &[i32]) {
	for player in 1..PLAYER_COUNT {
		if !in_game(gs, player) || candidates[player as usize] == 0 {
			continue;
		}
		let mut n = 0;
		for other in 1..PLAYER_COUNT {
			if in_game(gs, other) && votes[other as usize] == player {
				n += 1;
			}
		}
		if n > majority(gs.game.active_players) {
			gs.game.end_kind = Game::END_DIPLOMATIC;
			gs.game.winner = player;
			return;
		}
	}
}

fn tell_no_winner(cx: &mut Cx<'_>, popup: &mut Popup) {
	let flags = if is_multiplayer(cx.gs) {
		Popup::NONBLOCKING
	} else {
		0
	};
	set_text(cx, popup, STR_NO_DIPLO_VICTORY, flags);
	popup.show(cx);
}

fn add_ballot(cx: &mut Cx<'_>, popup: &mut Popup, candidates: &[u8]) {
	let abstain = label(cx, labels::ABSTAIN);
	popup.add_choice(cx, &abstain, 0);
	for other in 1..PLAYER_COUNT {
		if in_game(cx.gs, other) && candidates[other as usize] != 0 {
			let name = Leader::leader_name(cx, other);
			popup.add_choice(cx, &name, other);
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
	fn people(&self, player: i32) -> i32 {
		self.counts[player as usize]
	}
	fn land(&self, player: i32) -> i32 {
		self.counts[0x40 + player as usize]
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
		gs.game.end_kind == Game::END_NONE
	}
	fn end(gs: &mut GameState, kind: i32, winner: i32) {
		gs.game.end_kind = kind;
		gs.game.winner = winner;
	}

	fn victory_points(&self, cx: &mut Cx<'_>) {
		let limit = cx.gs.game.victory_point_limit;
		if self.alliances {
			let mut s = AllianceSums::default();
			for player in 1..PLAYER_COUNT {
				if !in_game(cx.gs, player) {
					continue;
				}
				let a = alliance_of(cx.gs, player) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] += cx.gs.players[player as usize].victory_points[0];
				s.add(cx.ui.screen_player(), a, player);
			}
			for a in 1..ALLIANCE_COUNT {
				if s.sum[a] >= limit {
					Check::end(cx.gs, Game::END_VICTORY_POINTS, s.winner[a]);
					break;
				}
			}
		}
		for player in 0..PLAYER_COUNT {
			if allied(cx.gs, self.alliances, player) {
				continue;
			}
			if cx.gs.players[player as usize].victory_points[0] >= limit {
				Check::end(cx.gs, Game::END_VICTORY_POINTS, player);
				return;
			}
		}
	}

	fn conquest(&self, cx: &mut Cx<'_>) {
		let bits = cx.gs.game.active_players;
		if bits.count_ones() == 2 {
			for player in 1..PLAYER_COUNT {
				if in_game(cx.gs, player) {
					Check::end(cx.gs, Game::END_CONQUEST, player);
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
		for player in 1..PLAYER_COUNT {
			if !in_game(cx.gs, player) {
				continue;
			}
			let a = alliance_of(cx.gs, player);
			last = player;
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
		Check::end(cx.gs, Game::END_CONQUEST, winner);
	}

	fn space_race(&self, gs: &mut GameState) {
		let parts = gs.scenario.rules.spaceship_part_count;
		if parts <= 0 {
			return;
		}
		for player in 1..PLAYER_COUNT {
			if !in_game(gs, player) {
				continue;
			}
			let needed = gs
				.scenario
				.rules
				.spaceship_parts
				.as_ref()
				.expect("the rules' spaceship parts, of their count");
			let have = gs.players[player as usize]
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
				Check::end(gs, Game::END_SPACE_RACE, player);
				return;
			}
		}
	}

	fn wonders(&self, cx: &mut Cx<'_>) {
		let mut all: u8 = 1;
		for building_id in 0..cx.gs.scenario.building_count {
			if scenario::building(cx.gs, building_id).characteristics & Building::WONDER != 0 {
				all &= cx.gs.game.has_wonder_been_built(building_id);
			}
		}
		if all == 0 {
			return;
		}
		let mut winner = 0;
		let mut best: f32 = 0.0;
		let points = |gs: &GameState| gs.game.flags & POINT_GAMES != 0;
		if self.alliances {
			let mut s = AllianceSums::default();
			for player in 1..PLAYER_COUNT {
				if !in_game(cx.gs, player) {
					continue;
				}
				let a = alliance_of(cx.gs, player) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] = if points(cx.gs) {
					s.sum[a] + cx.gs.players[player as usize].victory_points[0]
				} else {
					add_score(s.sum[a], cx.gs, player)
				};
				s.add(cx.ui.screen_player(), a, player);
			}
			for a in 1..ALLIANCE_COUNT {
				if f64::from(s.sum[a]) > f64::from(best) {
					best = f64::from(s.sum[a]) as f32;
					winner = s.winner[a];
				}
			}
		}
		for player in 1..PLAYER_COUNT {
			if allied(cx.gs, self.alliances, player) || !in_game(cx.gs, player) {
				continue;
			}
			if points(cx.gs) {
				let vp = cx.gs.players[player as usize].victory_points[0];
				if !(f64::from(vp) > f64::from(best)) {
					continue;
				}
				best = f64::from(vp) as f32;
			} else {
				let sc = cx.gs.players[player as usize].score.get();
				if !(f64::from(sc) > f64::from(best)) {
					continue;
				}
				best = sc;
			}
			winner = player;
		}
		Check::end(cx.gs, Game::END_WONDERS, winner);
	}

	fn domination(&self, cx: &mut Cx<'_>) {
		let land_limit = |gs: &GameState| {
			percent_of(gs.game.victory_conditions[DOMINATION_LAND], self.total_land)
		};
		let people_limit = |gs: &GameState| {
			percent_of(
				gs.game.victory_conditions[DOMINATION_POPULATION],
				self.total_people,
			)
		};
		if self.alliances {
			let mut lands = AllianceSums::default();
			let mut peoples = AllianceSums::default();
			for player in 1..PLAYER_COUNT {
				if !in_game(cx.gs, player) {
					continue;
				}
				let a = alliance_of(cx.gs, player) as usize;
				if a == 0 {
					continue;
				}
				lands.sum[a] += self.counts.land(player);
				peoples.sum[a] += self.counts.people(player);
				lands.add(cx.ui.screen_player(), a, player);
			}
			for a in 1..ALLIANCE_COUNT {
				if lands.sum[a] <= land_limit(cx.gs) || peoples.sum[a] <= people_limit(cx.gs) {
					continue;
				}
				let screen = cx.ui.screen_player();
				let race = cx.gs.players[screen as usize].race;
				if alliance_of_race(cx.gs, race) == a as i32 {
					lands.winner[a] = cx.ui.screen_player();
				}
				Check::end(cx.gs, Game::END_DOMINATION, lands.winner[a]);
				break;
			}
		}
		if !Check::open(cx.gs) {
			return;
		}
		for player in 1..PLAYER_COUNT {
			if allied(cx.gs, self.alliances, player) || !in_game(cx.gs, player) {
				continue;
			}
			if self.counts.land(player) > land_limit(cx.gs)
				&& self.counts.people(player) > people_limit(cx.gs)
			{
				Check::end(cx.gs, Game::END_DOMINATION, player);
				return;
			}
		}
	}

	fn culture(&self, cx: &mut Cx<'_>) {
		let needed = cx.gs.game.victory_conditions[CITY_CULTURE_TO_WIN];
		let mut id = 0;
		while id <= cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, id) {
				let city_data = &cx.gs.cities[city];
				let owner = city_data.owner;
				if city_data.culture[usize::from(owner)] >= needed {
					Check::end(cx.gs, Game::END_CULTURE, i32::from(owner));
					break;
				}
			}
			id += 1;
		}
		if !Check::open(cx.gs) {
			return;
		}
		let to_win = |gs: &mut GameState| Game::civ_culture_limit_for_map(gs);
		if self.alliances {
			let mut s = AllianceSums::default();
			for player in 1..PLAYER_COUNT {
				if !in_game(cx.gs, player) {
					continue;
				}
				let a = alliance_of(cx.gs, player) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] += cx.gs.players[player as usize].culture.total;
				s.add(cx.ui.screen_player(), a, player);
			}
			for a in 1..ALLIANCE_COUNT {
				let mine = s.sum[a];
				if mine < to_win(cx.gs) {
					continue;
				}
				let mut twice = true;
				for b in 1..ALLIANCE_COUNT {
					if b != a && s.sum[b] > mine / 2 {
						twice = false;
					}
				}
				if twice {
					Check::end(cx.gs, Game::END_CULTURE, s.winner[a]);
					break;
				}
			}
		}
		for player in 1..PLAYER_COUNT {
			if !in_game(cx.gs, player) || allied(cx.gs, self.alliances, player) {
				continue;
			}
			let mine = cx.gs.players[player as usize].culture.total;
			if mine < to_win(cx.gs) {
				continue;
			}
			let mut twice = true;
			for other in 1..PLAYER_COUNT {
				if in_game(cx.gs, other)
					&& other != player
					&& cx.gs.players[other as usize].culture.total > mine / 2
				{
					twice = false;
				}
			}
			if twice {
				Check::end(cx.gs, Game::END_CULTURE, player);
				return;
			}
		}
	}

	fn united_nations(&self, cx: &mut Cx<'_>) {
		let mut candidates = [0u8; Leader::COUNT as usize];
		let mut votes = [0i32; Leader::COUNT as usize];
		let mut owner = -1;
		let mut count = 0;
		for player in 1..PLAYER_COUNT {
			if !in_game(cx.gs, player) {
				continue;
			}
			if Leader::count_wonders_with_flag(cx.gs, player, Building::UNITED_NATIONS, None) != 0 {
				owner = player;
			} else if self.counts.land(player) <= self.total_land / 4
				&& self.counts.people(player) <= self.total_people / 4
			{
				continue;
			}
			candidates[player as usize] = 1;
			count += 1;
			cx.gs.game.un_candidates[player as usize] = 1;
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
		cx.gs.game.un_countdown = ELECTION_TURNS;
		// The owner's question and the vote are built in one frame slot of
		// the original's, the vote over what the question left.
		let mut popup = Popup::new(cx, PopupKind::OwnSlot);
		self.election(cx, &mut popup, owner, count, &mut candidates, &mut votes);
		popup.release(cx);
	}

	fn election(
		&self,
		cx: &mut Cx<'_>,
		popup: &mut Popup,
		owner: i32,
		count: i32,
		candidates: &mut [u8; Leader::COUNT as usize],
		votes: &mut [i32; Leader::COUNT as usize],
	) {
		let mut accepted;
		if player_is_human(cx.gs, cx.gs.players[owner as usize].id) {
			if owner == cx.ui.screen_player() {
				if is_multiplayer(cx.gs) {
					let deferred_owner = &mut cx.gs.mp_peer;
					deferred_owner.deferred_popup = PENDING_UN_VOTE;
					for k in 1..5 {
						deferred_owner.deferred_args[k - 1] = NONE as i32;
					}
					cx.gs.mp_peer.un_vote_prompt_pending = 1;
					accepted = false;
				} else {
					popup.open(cx);
					set_text(cx, popup, STR_DIPLO_VICTORY_VOTE_OPTION, 0);
					accepted = popup.show(cx) == 0;
					popup.end(cx, PopupEnd::Destroy);
				}
			} else {
				accepted = !is_multiplayer(cx.gs) && cx.gs.game.is_offline_mp == 0;
			}
		} else {
			accepted = Leader::ai_hold_diplo_vote(cx.gs, owner);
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
				cx.ui.send_call_diplo_vote(cx.gs, cx.es);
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
			for player in 1..PLAYER_COUNT {
				if in_game(cx.gs, player)
					&& candidates[player as usize] == 0
					&& self.counts.people(player) > most
				{
					most = self.counts.people(player);
					other = player;
				}
			}
			if other != -1 {
				candidates[other as usize] = 1;
				cx.gs.game.un_candidates[other as usize] = 1;
			}
		}
		for player in 1..PLAYER_COUNT {
			if !in_game(cx.gs, player) {
				continue;
			}
			if player != cx.ui.screen_player() {
				Leader::ai_diplo_vote(cx.gs, player, candidates, votes);
				continue;
			}
			cx.ui.popup_player_list(6);
			set_text(cx, popup, STR_DIPLO_VICTORY_VOTE, 0);
			add_ballot(cx, popup, candidates);
			let choice = popup.show(cx);
			votes[player as usize] = choice;
			cx.gs.game.un_votes[player as usize] = choice;
			cx.ui.popup_player_list(0);
			let screen = cx.ui.screen_player();
			cx.gs.game.un_voted[screen as usize] = 1;
		}
		show_results(cx, popup, votes);
		count_votes(cx.gs, candidates, votes);
		if Check::open(cx.gs) {
			tell_no_winner(cx, popup);
		}
		popup.end(cx, PopupEnd::Destruct);
	}

	fn warn_of_turn_limit(&self, cx: &mut Cx<'_>, form: &mut Popup) {
		let limit = cx.gs.game.turn_limit;
		if cx.gs.turn_limit_warned != 0 || cx.gs.game.turn != limit - WARNING_TURNS {
			return;
		}
		cx.es.temp_str[0] = 0;
		let mut date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
		date.set_turn(cx.gs, limit);
		let mut out = *cx.es.temp_str;
		say_date(cx, out.data_mut(), &mut date);
		*cx.es.temp_str = out;
		let text = cx.es.temp_str.view().to_vec();
		text_param_string(cx.es, 0, &text, NONE as i32, NONE as i32);
		let flags = if is_multiplayer(cx.gs) {
			Popup::NONBLOCKING
		} else {
			0
		};
		set_text(cx, form, STR_RETIRE_WARNING, flags);
		form.show(cx);
		cx.gs.turn_limit_warned = 1;
	}

	fn score(&self, cx: &mut Cx<'_>) -> bool {
		let gs = &mut *cx.gs;
		if gs.game.turn != gs.game.turn_limit {
			if !is_multiplayer(gs) || gs.game.time_limit == 0 {
				return false;
			}
			let mp = &mut gs.mp_peer;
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
		if is_multiplayer(cx.gs) && cx.gs.mp_peer.end_requested == 0 {
			if is_multiplayer(cx.gs) {
				cx.ui.send_end_of_game(cx.gs, cx.es);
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
			let points = gs.game.flags & POINT_GAMES != 0;
			for player in 1..PLAYER_COUNT {
				if !in_game(gs, player) {
					continue;
				}
				let a = alliance_of(gs, player) as usize;
				if a == 0 {
					continue;
				}
				s.sum[a] = if points {
					s.sum[a] + gs.players[player as usize].victory_points[0]
				} else {
					add_score(s.sum[a], gs, player)
				};
				s.add(cx.ui.screen_player(), a, player);
			}
			for a in 1..ALLIANCE_COUNT {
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
		for player in 1..PLAYER_COUNT {
			if allied(gs, self.alliances, player) || !in_game(gs, player) {
				continue;
			}
			let sc = gs.players[player as usize].score.get();
			if f64::from(sc) > f64::from(best) {
				by_score = player;
				best = sc;
			}
			let vp = gs.players[player as usize].victory_points[0];
			if most > 0 && vp == most {
				tied |= 1 << player as u32;
			} else if vp > most {
				most = vp;
				by_points = player;
				tied = 1 << player as u32;
			}
		}
		gs.game.end_kind = Game::END_SCORE;
		if most <= 0 {
			gs.game.winner = by_score;
		} else if tied & tied.wrapping_sub(1) == 0 {
			gs.game.winner = by_points;
		} else {
			let mut winner = 0;
			let mut best_tied = 0.0f64;
			for player in 1..PLAYER_COUNT {
				if !in_game(gs, player) || tied & (1 << player as u32) == 0 {
					continue;
				}
				let s = f64::from(gs.players[player as usize].score.get());
				if !(best_tied < s) {
					continue;
				}
				best_tied = s;
				winner = player;
			}
			gs.game.winner = winner;
		}
		true
	}
}

/// Checks victory conditions after each turn; returns true if the game ends without continuing.
pub fn check(cx: &mut Cx<'_>, from_network: bool) -> bool {
	let network_game = is_multiplayer(cx.gs);
	if is_multiplayer(cx.gs) && cx.gs.mp_peer.un_vote_prompt_pending != 0 && !from_network {
		return false;
	}
	let mut form = Popup::new(cx, PopupKind::Shared);
	let ended = check_with(cx, &mut form, network_game);
	form.release(cx);
	ended
}

fn check_with(cx: &mut Cx<'_>, form: &mut Popup, network_game: bool) -> bool {
	if cx.gs.quit_game != 0 {
		return true;
	}
	if cx.gs.game.end_kind != Game::END_NONE {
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
		let tile = &gs.tiles[map.tile(gs, i)];
		if tile.is_water() && tile.terrain_type() != LAKE {
			continue;
		}
		counts.counts[0x40 + usize::from(tile.territory())] += 1;
		total_land += 1;
	}
	for id in 0..=gs.city_list.last {
		if let Some(city) = find_city(gs, id) {
			let city_data = &gs.cities[city];
			let citizens = city_data.population.size;
			let owner = usize::from(city_data.owner);
			counts.counts[owner] += citizens;
			total_people += citizens;
		}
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
	if flags(cx.gs) & POINT_GAMES != 0 && Check::open(cx.gs) {
		k.victory_points(cx);
	}
	if flags(cx.gs) & ALLOWS_CONQUEST != 0 && Check::open(cx.gs) {
		k.conquest(cx);
	}
	if flags(cx.gs) & ALLOWS_SPACE_RACE != 0 && Check::open(cx.gs) {
		k.space_race(cx.gs);
	}
	if flags(cx.gs) & ALLOWS_WONDERS != 0 && Check::open(cx.gs) {
		k.wonders(cx);
	}
	if flags(cx.gs) & ALLOWS_DOMINATION != 0 && Check::open(cx.gs) {
		k.domination(cx);
	}
	if flags(cx.gs) & ALLOWS_CULTURE != 0 && Check::open(cx.gs) {
		k.culture(cx);
	}
	if flags(cx.gs) & ALLOWS_DIPLOMATIC != 0
		&& !(is_multiplayer(cx.gs) && cx.gs.mp_peer.un_vote_prompt_pending != 0)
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
	if kind == Game::END_SPACE_RACE
		&& cx.gs.game.winner == cx.ui.screen_player()
		&& !is_multiplayer(cx.gs)
	{
		cx.ui.spaceship_changed(cx.gs, cx.es, true);
		cx.ui.play_end(cx.gs, cx.es, true);
	}
	if is_multiplayer(cx.gs) {
		cx.ui.close(cx.gs, cx.es);
	}
	let (kind, winner) = (cx.gs.game.end_kind, cx.gs.game.winner);
	end_sequence(cx, kind, winner);
	cx.gs.turn_limit_warned = 0;
	if is_multiplayer(cx.gs) || network_game {
		cx.gs.back_to_menu = 1;
		cx.gs.quit_game = 1;
		return true;
	}
	ask_game_over(cx)
}

pub fn hotseat_vote(cx: &mut Cx<'_>, player: i32) {
	let mut popup = Popup::new(cx, PopupKind::Own);
	hotseat_ballot(cx, &mut popup, player);
	popup.release(cx);
}

fn hotseat_ballot(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let game = &cx.gs.game;
	if !player_is_human(cx.gs, cx.gs.players[player as usize].id)
		|| game.un_accepted == 0
		|| game.is_offline_mp == 0
		|| game.un_voted[player as usize] != 0
	{
		popup.end(cx, PopupEnd::Destroy);
		return;
	}
	let screen = cx.ui.screen_player();
	for other in 1..PLAYER_COUNT {
		if !in_game(cx.gs, other) || other != screen {
			continue;
		}
		cx.ui.popup_player_list(6);
		set_text(cx, popup, STR_DIPLO_VICTORY_VOTE, 0);
		let candidates = cx.gs.game.un_candidates;
		add_ballot(cx, popup, &candidates);
		let before = cx.gs.game.un_votes[other as usize];
		let choice = popup.show(cx);
		cx.ui.popup_player_list(0);
		cx.gs.game.un_votes[other as usize] = choice + before;
		let screen = cx.ui.screen_player();
		cx.gs.game.un_voted[screen as usize] = 1;
	}

	let mut candidates = cx.gs.game.un_candidates;
	let mut votes = cx.gs.game.un_votes;
	let mut voted = 0;
	let mut people = 0;
	for k in 0..Leader::COUNT as usize {
		if cx.gs.game.un_voted[k] != 0 {
			voted += 1;
		}
		let id = cx.gs.players[k].id;
		if player_in_game(cx.gs, id) && player_is_human(cx.gs, id) {
			people += 1;
		}
	}
	if voted >= people {
		for other in 1..PLAYER_COUNT {
			let id = cx.gs.players[other as usize].id;
			if player_in_game(cx.gs, id) && !player_is_human(cx.gs, id) {
				Leader::ai_diplo_vote(cx.gs, other, &mut candidates, &mut votes);
			}
		}
		show_results(cx, popup, &votes);
		count_votes(cx.gs, &candidates, &votes);
		if cx.gs.game.end_kind == Game::END_NONE {
			tell_no_winner(cx, popup);
		}
		if cx.gs.game.end_kind != Game::END_NONE {
			let (kind, winner) = (cx.gs.game.end_kind, cx.gs.game.winner);
			end_sequence(cx, kind, winner);
			ask_game_over(cx);
		}
	}
	popup.end(cx, PopupEnd::Destruct);
}

impl Leader {
	pub fn ai_hold_diplo_vote(gs: &mut GameState, player: i32) -> bool {
		let id = gs.players[player as usize].id;
		let mut friends = 1;
		for other in 1..PLAYER_COUNT {
			if !in_game(gs, other) || other == id {
				continue;
			}
			if Leader::ai_anger_at_level(gs, other, id, true) == 0 {
				friends += 1;
			}
		}
		friends > majority(gs.game.active_players)
	}

	pub fn ai_diplo_vote(
		gs: &mut GameState,
		player: i32,
		candidates: &mut [u8],
		votes: &mut [i32],
	) {
		let id = gs.players[player as usize].id;
		let mut lowest = 0;
		let mut choice = 0;
		for other in 1..PLAYER_COUNT {
			if !in_game(gs, other) || candidates[other as usize] == 0 {
				continue;
			}
			if other == id {
				votes[id as usize] = other;
				return;
			}
			let attitude = Leader::ai_anger_at(gs, player, other, true);
			if attitude < lowest {
				lowest = attitude;
				choice = other;
			}
		}
		votes[id as usize] = choice;
	}
}

#[cfg(test)]
mod tests;
