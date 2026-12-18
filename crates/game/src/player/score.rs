//! The score and its history. The record of a turn tail-jumps to the
//! turn's addition.

use civ3_base::x86::ftol;
use civ3_base::{F32, vtable};

use crate::city::{Citizen, City};
use crate::game::{Game, GameDate};
use crate::map::occupancy::{count_units_at, occupier_at};
use crate::object_lifetimes::{frame_place, heap_array};
use crate::player::Leader;
use crate::player::player_queries::array_at_mut as at;
use crate::replay::ReplaySystem;
use crate::score::{Histograph, HistographItem};
use crate::state::GameState;
use crate::tile::MapBuildingRef;

// Game::flags: victory points (victory locations, kills, advances and the
// rest of the score's 0x26000), and the victory locations' points alone.
const POINT_GAMES: u32 = 0x26000;
const LOCATION_GAMES: u32 = 0x2000;
// The terrain type of a lake, which counts as land.
const LAKE: i32 = 0xb;
// Points per turn for holding a victory location.
const LOCATION_POINTS: usize = 9;
// The kinds of replay entries of a victory location: taken and lost.
const REPLAY_LOCATION_TAKEN: u8 = 0xb;
const REPLAY_LOCATION_LOST: u8 = 0xc;
// The players' loops of the history, all 32 slots.
const PLAYER_SLOTS: u32 = Leader::COUNT;
// The alliances' entries of a turn, by the scenario's alliances.
const ALLIANCE_SLOTS: usize = 5;

/// Where the victories go to alliances: the scenario has alliances and an
/// alliance_victory_type.
fn alliance_victories(gs: &GameState) -> bool {
	gs.scenario.game_setup.has_alliances() && gs.scenario.game_setup.alliance_victory_type != 0
}

/// The alliance of a player's civilization, as the turn's entries count it.
/// The original indexes its frame's five entries by it unchecked; an
/// alliance past them (an edited scenario's) is none here, so that each of
/// its members has an entry of its own.
fn alliance_of(gs: &GameState, leader: &Leader) -> usize {
	let a = gs.scenario.game_setup.civ_alliance(leader.race);
	if (0..ALLIANCE_SLOTS as i32).contains(&a) {
		a as usize
	} else {
		0
	}
}

fn in_game(gs: &GameState, leader: &Leader) -> bool {
	gs.game.active_players & (1u32 << (leader.id as u32 & 31)) != 0
}

/// The score, truncated by ftol.
fn truncated_score(leader: &Leader) -> i32 {
	ftol(f64::from(leader.score.get()))
}

/// A running average, (old * turn + value) / (turn + 1), stored as a float.
fn average(avg: &mut F32, value: i32, turn: f64, next_turn: f64) {
	*avg = F32::new(((f64::from(avg.get()) * turn + f64::from(value)) / next_turn) as f32);
}

fn replay(gs: &mut GameState, kind: u8, player: i32, place: MapBuildingRef) {
	let b = &gs.map_buildings[place];
	let (x, y) = (i32::from(b.x()), i32::from(b.y()));
	ReplaySystem::log_replay_event(gs, kind, player, x, y, None, 0);
}

/// The victory location's turn: its holder is the occupier of its tile
/// where a unit stands there, with replay entries of the holders lost and
/// taken, and the holder earns its points; a tile without units loses its
/// holder. The barbarians (occupier 0) hold none.
fn hold_location(gs: &mut GameState, place: MapBuildingRef) {
	let b = &gs.map_buildings[place];
	let (x, y) = (i32::from(b.x()), i32::from(b.y()));
	let map = &gs.scenario.map;
	let tile = map.tile(gs, map.tile_index(x, y));
	let water = gs.tiles[tile].is_water();
	let holder = i32::from(b.holder());
	if count_units_at(gs, x, y, 6, -1, i32::from(water), -1) <= 0 {
		if holder == -1 {
			return;
		}
		replay(gs, REPLAY_LOCATION_LOST, holder, place);
		gs.map_buildings[place].owner_word = -1;
		return;
	}
	let occupier = occupier_at(gs, x, y, -1, true);
	if occupier == 0 {
		if holder != -1 {
			replay(gs, REPLAY_LOCATION_LOST, holder, place);
		}
		gs.map_buildings[place].owner_word = -1;
		return;
	}
	if occupier != holder {
		if holder != -1 {
			replay(gs, REPLAY_LOCATION_LOST, holder, place);
		}
		replay(gs, REPLAY_LOCATION_TAKEN, occupier, place);
		gs.map_buildings[place].owner_word = i32::from(occupier as i16);
	}
	let points = gs.game.victory_conditions[LOCATION_POINTS];
	let leader = &mut gs.players[occupier as usize];
	leader.victory_points[0] += points;
	leader.victory_points[2] += points;
}

impl Game {
	/// Game::computeScores updates the running averages of each component and the
	/// score, and the victory locations' holders where they count.
	pub fn compute_scores(gs: &mut GameState) {
		let mut i = 1;
		while i <= gs.game.last_player {
			let player = i;
			i += 1;
			let (score, parts) = compute_score(gs, player);
			let turn = gs.game.turn;
			let leader = &mut gs.players[player as usize];
			if turn == 0 {
				for k in 0..4 {
					leader.score_parts[k] = F32::new(f64::from(parts[k]) as f32);
				}
				leader.score = F32::new(f64::from(score) as f32);
				continue;
			}
			let (turn_d, next_d) = (f64::from(turn), f64::from(turn + 1));
			for k in 0..4 {
				average(&mut leader.score_parts[k], parts[k], turn_d, next_d);
			}
			average(&mut leader.score, score, turn_d, next_d);
		}
		if gs.game.flags & LOCATION_GAMES == 0 {
			return;
		}
		let mut id = 0;
		while id <= gs.victory_location_list.last {
			if let Some(place) = gs.victory_location_list.object(id) {
				hold_location(gs, place);
			}
			id += 1;
		}
	}

	/// Game::getLimitCultCivForMap uses the scenario threshold directly. Other games scale it
	/// by half the map's width plus height as a percentage, rounded to
	/// thousands, from 5000 to 500000. The original sums the two the other
	/// way round, which an exact integer sum does not see. Its factors are
	/// the image's floats 0.01f and -0.5f.
	pub fn civ_culture_limit_for_map(gs: &mut GameState) -> i32 {
		let culture = gs.game.victory_conditions[2];
		if gs.scenario.game_setup.is_scenario != 0 {
			return culture;
		}
		let map = &gs.scenario.map;
		let size = f64::from(map.width) + f64::from(map.height);
		let pct = f64::from(culture) * f64::from(0.01f32);
		let half = ftol((size * pct) * f64::from(-0.5f32));
		let needed = (499 - half) / 1000 * 1000;
		if needed < 5000 {
			return 5000;
		}
		if needed > 500000 { 500000 } else { needed }
	}
}

impl HistographItem {
	/// A turn's entry of the players in the game, `player_count` of them: an
	/// entry per player in the game but the barbarians; where the victories
	/// go to alliances, an alliance's first player's entry takes its later
	/// members' sums but for their index.
	pub fn new_turn(gs: &mut GameState, of_turn: i32, of_year: i32, player_count: i32) -> Self {
		let mut entries = [-1i32; ALLIANCE_SLOTS];
		let new_array = || heap_array::<i32>(player_count as u32, 4);
		let mut t = HistographItem {
			vtable: vtable!(HISTOGRAPH_ITEM_VTABLE),
			next: None,
			count: player_count,
			turn: of_turn,
			year: of_year,
			players: new_array(),
			power: new_array(),
			scores: new_array(),
			cultures: new_array(),
			victory_points: if gs.game.flags & POINT_GAMES != 0 {
				new_array()
			} else {
				None
			},
		};
		let alliances = alliance_victories(gs);
		let points = gs.game.flags & POINT_GAMES != 0;
		// The entries are as many as add_item counted the players, which it
		// counts as this does.
		let mut n = 0;
		for i in 0..PLAYER_SLOTS {
			let leader = &gs.players[i as usize];
			if !in_game(gs, leader) || leader.id == 0 {
				continue;
			}
			if alliances {
				let a = alliance_of(gs, leader);
				if a != 0 {
					let e = entries[a];
					if e != -1 {
						if let Some(v) = at(t.power.as_deref_mut(), e) {
							*v += leader.power;
						}
						if let Some(v) = at(t.scores.as_deref_mut(), e) {
							*v += truncated_score(leader);
						}
						if let Some(v) = at(t.cultures.as_deref_mut(), e) {
							*v += leader.culture.total;
						}
						if points && let Some(v) = at(t.victory_points.as_deref_mut(), e) {
							*v += leader.victory_points[0];
						}
						continue;
					}
					entries[a] = n;
				}
			}
			if let Some(v) = at(t.players.as_deref_mut(), n) {
				*v = i as i32;
			}
			if let Some(v) = at(t.power.as_deref_mut(), n) {
				*v = leader.power;
			}
			if let Some(v) = at(t.scores.as_deref_mut(), n) {
				*v = truncated_score(leader);
			}
			if let Some(v) = at(t.cultures.as_deref_mut(), n) {
				*v = leader.culture.total;
			}
			if points && let Some(v) = at(t.victory_points.as_deref_mut(), n) {
				*v = leader.victory_points[0];
			}
			n += 1;
		}
		t
	}
}

impl Histograph {
	/// The turn's record: the cities ranked, then the turn added.
	pub fn update(gs: &mut GameState) {
		Histograph::update_cities(gs);
		Histograph::add_item(gs);
	}

	/// The five cities of the most culture of their owners, by the city
	/// list's order among equals: a city above one of the list's goes before
	/// it, the rest moving down. A listed id is of a city this pass found.
	pub fn update_cities(gs: &mut GameState) {
		let mut top = [-1i32; 5];
		let mut id = 0;
		while id <= gs.city_list.last {
			let city = gs.city_list.object(id);
			let this = id;
			id += 1;
			let Some(city) = city else {
				continue;
			};
			let city_data = &gs.cities[city];
			let mine = city_data.culture[usize::from(city_data.owner)];
			let mut k = 0;
			while k < 5 {
				let listed = top[k];
				if listed == -1 {
					break;
				}
				let other = gs
					.city_list
					.object(listed)
					.expect("a ranked city of this pass");
				let other_city = &gs.cities[other];
				if mine > other_city.culture[usize::from(other_city.owner)] {
					break;
				}
				k += 1;
			}
			if k == 5 {
				continue;
			}
			if top[k] != -1 {
				let mut j = 4;
				while j > k {
					top[j] = top[j - 1];
					j -= 1;
				}
			}
			top[k] = this;
		}
		gs.history.top_cities = top;
	}

	/// The turn's entry added: the players of this turn counted (an
	/// alliance's once where the victories go to alliances) and their bits
	/// kept, and the entry of the turn's date, its year 1 for year 0. The
	/// turn's date and the alliances' counts are locals of the frame.
	pub fn add_item(gs: &mut GameState) {
		let now = GameDate::new_at_turn(gs, frame_place(), gs.game.turn);
		let mut counts = [0i32; ALLIANCE_SLOTS];
		let mut count = 0;
		let alliances = alliance_victories(gs);
		for i in 0..PLAYER_SLOTS {
			let leader = &gs.players[i as usize];
			if !in_game(gs, leader) || leader.id == 0 {
				continue;
			}
			if alliances {
				let a = alliance_of(gs, leader);
				counts[a] += 1;
				if a != 0 && counts[a] > 1 {
					continue;
				}
			}
			gs.history.players |= 1u32 << i;
			count += 1;
		}
		gs.history.turn_count += 1;
		let year = now.year;
		let turn = gs.game.turn;
		let entry = HistographItem::new_turn(gs, turn, if year != 0 { year } else { 1 }, count);
		let added = gs.history.turns.insert(entry);
		let h = &mut gs.history;
		if h.first.is_none() {
			h.first = Some(added);
		} else if let Some(last) = h.last {
			h.turns[last].next = Some(added);
		}
		h.last = Some(added);
	}
}

/// A player's score of a turn: its cities' citizens, less the unhappy and
/// resisting and more the happy; its land and lakes; and its future techs;
/// all by one more than the difficulty; with its four parts: the happy
/// citizens, the content, the territory and the future techs.
pub fn compute_score(gs: &mut GameState, player: i32) -> (i32, [i32; 4]) {
	let (mut happy, mut content, mut territory) = (0, 0, 0);
	let mut score = 0;
	let mut id = 0;
	while id <= gs.city_list.last {
		if let Some(city) = gs.city_list.object(id)
			&& u32::from(gs.cities[city].owner) == player as u32
		{
			let citizens = gs.cities[city].population.size;
			let resisting = City::citizens_in_mood(gs, city, Citizen::RESISTING);
			let unhappy = City::citizens_in_mood(gs, city, Citizen::UNHAPPY);
			let glad = City::citizens_in_mood(gs, city, Citizen::HAPPY);
			score = score + citizens - resisting - unhappy + glad;
			happy += glad;
			content += citizens - resisting - unhappy - glad;
		}
		id += 1;
	}
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let tile = &gs.tiles[gs.scenario.map.tile(gs, i)];
		if tile.is_water() && tile.terrain_type() != LAKE {
			continue;
		}
		if u32::from(tile.territory()) & 0xFF != player as u32 {
			continue;
		}
		score += 1;
		territory += 1;
	}
	let future = gs.players[player as usize].future_techs;
	score += future;
	let score = ((gs.game.difficulty as u32).wrapping_add(1)).wrapping_mul(score as u32) as i32;
	(score, [happy, content, territory, future])
}
