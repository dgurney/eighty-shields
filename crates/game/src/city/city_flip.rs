//! The culture flip, a city's test each turn of whether its people go over
//! to another player, and the owner's turns of the loss of its capital
//! that make it likelier.
//!
//! neighbor_offset's offsets stay in a frame of their own (the original's
//! are 4 bytes lower, and nothing reads them after).

use civ3_base::x86::{bit, checked_div, ftol, wrapping_abs};

use crate::city::{City, CityRef};
use crate::game::Game;
use crate::map::Map;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::player::Player;
use crate::source_literals::float_1_4;
use crate::state::{Cx, GameState, find_city, player, scenario};

// The tiles around a city whose territory counts (neighbor_offset's 1 to
// 20), and how many of them count for nothing.
const area_tiles: i32 = 21;
const free_tiles: i32 = 2;
// The most a player's claim on a city counts before its multipliers, and
// the most its culture multiplies it by.
const most_claim: i32 = 10;
const most_culture: i32 = 4;
// The limit of the draw where either capital is missing, the scale of the
// distances' ratio and its bounds.
const plain_limit: i32 = 2000;
const distance_scale: i32 = 2000;
const least_limit: i32 = 500;
const most_limit: i32 = 8000;
// count_units_at's filter of the units that quell a city's people, as a
// new capital counts them [guess].
const quelling_units: u32 = 4;

/// A city's distance from another, as the original inlines it: the larger
/// of the axes' distances less half the rest, rounded up, which is about the
/// diagonal moves' count.
fn distance(gs: &GameState, a: CityRef, b: CityRef) -> i32 {
	let m: &Map = &gs.scenario.map;
	let (a, b) = (&gs.cities[a], &gs.cities[b]);
	let dx = wrapping_abs(m.distance_x(i32::from(a.x), i32::from(b.x)));
	let dy = wrapping_abs(m.distance_y(i32::from(a.y), i32::from(b.y)));
	let most = if dx > dy { dx } else { dy };
	let least = if dx < dy { dx } else { dy };
	most - ((dy + dx) / 2 - least + 1) / 2
}

impl City {
	/// The culture flip, its test each turn: its grace counted down, or with
	/// the game's cultural conversions, for a city that is not its owner's
	/// capital, each other player's claim on it (its citizens and resisters of
	/// the player's race and the player's territory around it, by its
	/// disorder or celebration, the two players' culture and the units that
	/// quell it) against a draw by the distances from the two capitals, and
	/// the city offered to the first that wins it (Player::capture_city).
	/// Whether it went over.
	pub fn culture_flip(cx: &mut Cx<'_>, city: CityRef) -> bool {
		let (mut dx, mut dy) = (0, 0);
		if cx.gs.cities[city].flip_grace > 0 {
			cx.gs.cities[city].flip_grace -= 1;
			return false;
		}
		if cx.gs.game.flags & Game::cultural_conversions == 0 {
			return false;
		}
		let capital_id = player(cx.gs, u32::from(cx.gs.cities[city].owner)).capital;
		if cx.gs.cities[city].id == capital_id {
			return false;
		}
		let capital = find_city(cx.gs, capital_id);

		for k in 1..Player::count as i32 {
			let gs = &mut *cx.gs;
			let p = player(gs, k as u32);
			if gs.game.player_bits & bit(p.id) == 0 || k == i32::from(gs.cities[city].owner) {
				continue;
			}

			// Its claim: the city's citizens of its race, those of them that
			// resist (any race's for -1, as the inlined count has it), and the
			// tiles around in its territory but two.
			let race = p.race;
			let nationals = City::count_citizens_of_race(gs, city, race);
			let resisting = City::resisting_citizens(gs, city, race);
			let mut territory = 0;
			for n in 1..area_tiles {
				neighbor_offset(n, &mut dx, &mut dy);
				let m = &gs.scenario.map;
				let c = &gs.cities[city];
				let x = m.wrap_x(i32::from(c.x) + dx);
				let y = m.wrap_y(i32::from(c.y) + dy);
				if !m.in_bounds(x, y) {
					continue;
				}
				let index = ((((m.width >> 1) as u32).wrapping_mul(y as u32))
					+ ((x as u32 & 0xffff) >> 1))
					& 0xffff;
				let t = m.tile(gs, index as i32);
				if u32::from(gs.tiles[t].get_territory()) == k as u32 {
					territory += 1;
				}
			}
			let beyond = territory - free_tiles;
			let mut claim = beyond.max(0) + resisting + nationals;
			if claim >= most_claim {
				claim = most_claim;
			} else if claim <= 0 {
				continue;
			}

			// Doubled in disorder and where its culture in the city is above
			// the owner's, scaled by the two players' culture, halved in a
			// celebration, and less the people the units there quell.
			let c = &gs.cities[city];
			let status = c.status;
			if status & City::civil_disorder != 0 {
				claim += claim;
			}
			let owner = i32::from(c.owner);
			if c.culture[k as usize] > c.culture[owner as usize] {
				claim += claim;
			}
			let ours = player(gs, owner as u32).culture.total + 1;
			let theirs = player(gs, k as u32).culture.total + 1;
			claim = if theirs > ours * most_culture {
				claim * most_culture
			} else {
				checked_div(theirs * claim, ours, "City::culture_flip")
			};
			if status & City::celebrating != 0 {
				claim /= 2;
			}
			// The original counts the units twice, for its test and for the
			// difference.
			let quelled = |gs: &mut GameState| {
				let c = &gs.cities[city];
				let level = player(gs, u32::from(c.owner)).difficulty;
				let each = scenario::difficulty(gs, level).quelled_citizens;
				let (x, y) = (i32::from(c.x), i32::from(c.y));
				count_units_at(gs, x, y, quelling_units, -1, 0, -1) * each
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
			let mut limit = plain_limit;
			let theirs_capital = find_city(gs, player(gs, k as u32).capital);
			if let (Some(capital), Some(theirs_capital)) = (capital, theirs_capital) {
				let far = distance(gs, city, theirs_capital) * distance_scale;
				limit = checked_div(far, distance(gs, city, capital), "City::culture_flip");
				if limit < least_limit {
					limit = least_limit;
				} else if limit > most_limit {
					limit = most_limit;
				}
			}
			let owner = usize::from(gs.cities[city].owner);
			if gs.players[owner].capital_loss_turns_toward(k) != 0 {
				claim = ftol(f64::from(claim) * f64::from(*float_1_4.get()));
			}
			if gs.game.random.draw(limit as u32) & 0xffff >= claim {
				continue;
			}
			Player::capture_city(cx, k, city, None, true, true);
			if i32::from(cx.gs.cities[city].owner) == k {
				return true;
			}
		}
		false
	}
}

impl Player {
	/// Its turns of the loss of its capital, which make its cities' culture
	/// flips toward `other` likelier; 0 toward itself.
	pub fn capital_loss_turns_toward(&mut self, other: i32) -> i32 {
		if other == self.id {
			0
		} else {
			self.capital_loss_turns
		}
	}
}
