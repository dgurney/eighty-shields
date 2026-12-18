//! The culture flip, a city's test each turn of whether its people go over
//! to another player, and the owner's turns of the loss of its capital
//! that make it likelier.
//!
//! neighbor_offset's offsets stay in a frame of their own (the original's
//! are 4 bytes lower, and nothing reads them after).

use civ3_base::x86::{bit, checked_div, ftol, wrapping_abs};

use crate::city::{City, CityRef};
use crate::game::Game;
use crate::map::Civ3World;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::player::Leader;
use crate::source_literals::FLOAT_1_4;
use crate::state::{Cx, GameState, find_city, player, scenario};

// The tiles around a city whose territory counts (neighbor_offset's 1 to
// 20), and how many of them count for nothing.
const AREA_TILES: i32 = 21;
const FREE_TILES: i32 = 2;
// The most a player's claim on a city counts before its multipliers, and
// the most its culture multiplies it by.
const MOST_CLAIM: i32 = 10;
const MOST_CULTURE: i32 = 4;
// The limit of the draw where either capital is missing, the scale of the
// distances' ratio and its bounds.
const PLAIN_LIMIT: i32 = 2000;
const DISTANCE_SCALE: i32 = 2000;
const LEAST_LIMIT: i32 = 500;
const MOST_LIMIT: i32 = 8000;
// count_units_at's filter of the units that quell a city's people, as a
// new capital counts them [guess].
const QUELLING_UNITS: u32 = 4;

/// A city's distance from another, as the original inlines it: the larger
/// of the axes' distances less half the rest, rounded up, which is about the
/// diagonal moves' count.
fn distance(gs: &GameState, a: CityRef, b: CityRef) -> i32 {
	let world: &Civ3World = &gs.scenario.map;
	let (a, b) = (&gs.cities[a], &gs.cities[b]);
	let dx = wrapping_abs(world.distance_x(i32::from(a.x), i32::from(b.x)));
	let dy = wrapping_abs(world.distance_y(i32::from(a.y), i32::from(b.y)));
	dx.max(dy) - ((dy + dx) / 2 - dx.min(dy) + 1) / 2
}

impl City {
	/// The culture flip, its test each turn: its grace counted down, or with
	/// the game's cultural conversions, for a city that is not its owner's
	/// capital, each other player's claim on it (its citizens and resisters of
	/// the player's race and the player's territory around it, by its
	/// disorder or celebration, the two players' culture and the units that
	/// quell it) against a draw by the distances from the two capitals, and
	/// the city offered to the first that wins it (Leader::acquire_city).
	/// Whether it went over.
	pub fn conversion_check(cx: &mut Cx<'_>, city: CityRef) -> bool {
		if cx.gs.cities[city].flip_grace > 0 {
			cx.gs.cities[city].flip_grace -= 1;
			return false;
		}
		if cx.gs.game.flags & Game::CULTURAL_CONVERSIONS == 0 {
			return false;
		}
		let capital_id = player(cx.gs, u32::from(cx.gs.cities[city].owner)).capital;
		if cx.gs.cities[city].id == capital_id {
			return false;
		}
		let capital = find_city(cx.gs, capital_id);

		for candidate_player in 1..Leader::COUNT as i32 {
			let gs = &mut *cx.gs;
			let leader = player(gs, candidate_player as u32);
			if gs.game.active_players & bit(leader.id) == 0
				|| candidate_player == i32::from(gs.cities[city].owner)
			{
				continue;
			}

			// Its claim: the city's citizens of its race, those of them that
			// resist (any race's for -1, as the inlined count has it), and the
			// tiles around in its territory but two.
			let race = leader.race;
			let nationals = City::count_citizens_of_race(gs, city, race);
			let resisting = City::num_resisters(gs, city, race);
			let territory = (1..AREA_TILES)
				.filter(|&n| {
					let (dx, dy) = neighbor_offset(n);
					let map = &gs.scenario.map;
					let city_data = &gs.cities[city];
					let x = map.wrap_x(i32::from(city_data.x) + dx);
					let y = map.wrap_y(i32::from(city_data.y) + dy);
					if !map.in_bounds(x, y) {
						return false;
					}
					let index = ((((map.width >> 1) as u32).wrapping_mul(y as u32))
						+ ((x as u32 & 0xffff) >> 1))
						& 0xffff;
					let t = map.tile(gs, index as i32);
					u32::from(gs.tiles[t].territory()) == candidate_player as u32
				})
				.count() as i32;
			let beyond = territory - FREE_TILES;
			let mut claim = beyond.max(0) + resisting + nationals;
			if claim >= MOST_CLAIM {
				claim = MOST_CLAIM;
			} else if claim <= 0 {
				continue;
			}

			// Doubled in disorder and where its culture in the city is above
			// the owner's, scaled by the two players' culture, halved in a
			// celebration, and less the people the units there quell.
			let city_data = &gs.cities[city];
			let status = city_data.status;
			if status & City::CIVIL_DISORDER != 0 {
				claim += claim;
			}
			let owner = i32::from(city_data.owner);
			if city_data.culture[candidate_player as usize] > city_data.culture[owner as usize] {
				claim += claim;
			}
			let ours = player(gs, owner as u32).culture.total + 1;
			let theirs = player(gs, candidate_player as u32).culture.total + 1;
			claim = if theirs > ours * MOST_CULTURE {
				claim * MOST_CULTURE
			} else {
				checked_div(theirs * claim, ours, "City::conversion_check")
			};
			if status & City::CELEBRATING != 0 {
				claim /= 2;
			}
			// The original counts the units twice, for its test and for the
			// difference.
			let quelled = |gs: &mut GameState| {
				let city_data = &gs.cities[city];
				let level = player(gs, u32::from(city_data.owner)).difficulty;
				let each = scenario::difficulty(gs, level).quelled_citizens;
				let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
				count_units_at(gs, x, y, QUELLING_UNITS, -1, 0, -1) * each
			};
			if claim - quelled(gs) < 0 {
				continue;
			}
			claim -= quelled(gs);
			if claim <= 0 {
				continue;
			}

			// The draw's limit: by the distances from its capital and the
			// owner's where both have one, the city the likelier to go the
			// nearer it is to its capital than to the owner's. The claim is
			// 1.4 times as much (truncated) while the owner's turns of the loss
			// of its capital last.
			let theirs_capital = find_city(gs, player(gs, candidate_player as u32).capital);
			let limit = if let (Some(capital), Some(theirs_capital)) = (capital, theirs_capital) {
				let far = distance(gs, city, theirs_capital) * DISTANCE_SCALE;
				checked_div(far, distance(gs, city, capital), "City::conversion_check")
					.clamp(LEAST_LIMIT, MOST_LIMIT)
			} else {
				PLAIN_LIMIT
			};
			let owner = usize::from(gs.cities[city].owner);
			if gs.players[owner].capital_loss_turns_toward(candidate_player) != 0 {
				claim = ftol(f64::from(claim) * f64::from(FLOAT_1_4));
			}
			if gs.game.random.draw(limit as u32) & 0xffff >= claim {
				continue;
			}
			Leader::acquire_city(cx, candidate_player, city, None, true, true);
			if i32::from(cx.gs.cities[city].owner) == candidate_player {
				return true;
			}
		}
		false
	}
}

impl Leader {
	/// Its turns of the loss of its capital, which make its cities' culture
	/// flips toward `other` likelier; 0 toward itself.
	pub fn capital_loss_turns_toward(&self, other: i32) -> i32 {
		if other == self.id {
			0
		} else {
			self.capital_loss_turns
		}
	}
}
