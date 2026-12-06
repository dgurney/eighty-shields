//! The steps of a city's happiness that City::recompute_happiness
//! (city_yields.rs) takes: its citizens' first moods, the content faces of
//! a war that others started, the unhappy faces of war weariness and of
//! citizens of an enemy's nation, the moods changed, and its owner's cities
//! on its landmass with a building.

use crate::biq::building::Building;
use crate::city::{Citizen, CitizenRef, City, CityRef, nation_of};
use crate::player::Player;
use crate::state::game::player_in_game;
use crate::state::{GameState, player, scenario};

const player_count: i32 = 32;
// The war weariness toward a player (Player's unknown_cb0) past which its
// unhappiness is doubled, whole and halved.
const doubled_past: i32 = 120;
const whole_past: i32 = 60;
const halved_past: i32 = 30;
// A government whose war weariness is its city's whole size, not half
// (GOVT war_weariness 2, a democracy's).
const whole_weariness: i32 = 2;
// The wonder flag of a wonder that reduces war weariness in all its
// owner's cities.
const wonder_reduces_weariness: u32 = 1 << 11;

fn weariness(gs: &GameState, p: i32, other: i32) -> i32 {
	player(gs, p as u32).unknown_cb0[other as usize]
}

/// A citizen that neither resists nor is a specialist: one whose mood
/// counts.
fn has_mood(gs: &GameState, z: CitizenRef) -> bool {
	gs.citizens[z].status == 0 && !Citizen::is_specialist(gs, z)
}

fn city_landmass(gs: &GameState, city: CityRef) -> i16 {
	let c = &gs.cities[city];
	gs.tiles[gs.scenario.map.tile_at(gs, i32::from(c.x), i32::from(c.y))].get_landmass()
}

impl City {
	/// Its citizens' unhappiness cleared, and each that neither resists nor
	/// is a specialist content up to its owner's difficulty's content
	/// citizens, the others unhappy, whom crowding counts.
	pub fn set_base_moods(gs: &mut GameState, city: CityRef) {
		gs.cities[city].unhappiness = [0; City::unhappy_causes as usize];
		let level = player(gs, u32::from(gs.cities[city].owner)).difficulty;
		let limit = scenario::difficulty(gs, level).content_citizens;
		let (mut content, mut unhappy) = (0, 0);
		let mut i = 0;
		while i <= gs.cities[city].citizens.last {
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& has_mood(gs, z)
			{
				if content < limit {
					gs.citizens[z].mood = Citizen::content;
					content += 1;
				} else {
					gs.citizens[z].mood = Citizen::unhappy;
					unhappy += 1;
				}
			}
			i += 1;
		}
		let cause = &mut gs.cities[city].unhappiness[City::unhappy_crowding as usize];
		*cause = cause.wrapping_add(unhappy as u8);
	}

	/// A quarter of its size for each player in the game it is at war with
	/// whose war weariness toward its owner is below 0, at most its size, to
	/// `happy` (the second count).
	pub fn add_war_happiness(gs: &mut GameState, city: CityRef, unused: &mut i32, happy: &mut i32) {
		let owner = i32::from(gs.cities[city].owner);
		let mut faces = 0;
		for j in 1..player_count {
			if !player_in_game(gs, player(gs, j as u32).id)
				|| !player(gs, owner as u32).is_at_war_with(j as u32)
				|| weariness(gs, owner, j) >= 0
			{
				continue;
			}
			faces += gs.cities[city].population.size / 4;
		}
		let size = gs.cities[city].population.size;
		*happy += if size < faces { size } else { faces };
	}

	/// Of a government with war weariness, for each player in the game it is
	/// at war with: its size (half of it but under a government of whole
	/// weariness), doubled, whole or halved by the weariness toward that
	/// player, none at 30 or below. Less a quarter of its size for each
	/// building it has that reduces it and one for each such wonder of its
	/// owner's, at least 0 and at most its size, taken from `happy` and
	/// counted as the war's.
	pub fn add_war_weariness(gs: &mut GameState, city: CityRef, unused: &mut i32, happy: &mut i32) {
		let owner = i32::from(gs.cities[city].owner);
		let kind = scenario::government(gs, player(gs, owner as u32).government).war_weariness;
		if kind == 0 {
			return;
		}
		let mut faces = 0;
		for j in 1..player_count {
			if !player_in_game(gs, player(gs, j as u32).id)
				|| !player(gs, owner as u32).is_at_war_with(j as u32)
			{
				continue;
			}
			let w = weariness(gs, owner, j);
			let mut v = 0;
			if w > 0 {
				let size = gs.cities[city].population.size;
				v = if kind == whole_weariness {
					size
				} else {
					size / 2
				};
				if w > doubled_past {
					v += v;
				} else if w <= whole_past {
					v = if w > halved_past { v / 2 } else { 0 };
				}
			}
			faces += v;
		}
		let mut police = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) {
				let tech = scenario::building(gs, b).obsolete_by;
				if !(tech >= 0 && Player::has_tech(gs, owner, tech))
					&& scenario::building(gs, b).flags & Building::reduces_war_weariness != 0
				{
					police += 1;
				}
			}
			b += 1;
		}
		let reduced =
			((gs.cities[city].population.size / 4) as u32).wrapping_mul(police as u32) as i32;
		if reduced > 0 {
			faces = (faces - reduced).max(0);
		}
		let wonders = Player::count_wonders_with_flag(gs, owner, wonder_reduces_weariness, None);
		if wonders > 0 {
			faces = (faces - wonders).max(0);
		}
		let size = gs.cities[city].population.size;
		if size < faces {
			faces = size;
		}
		*happy -= faces;
		let cause = &mut gs.cities[city].unhappiness[City::unhappy_war_weariness as usize];
		*cause = cause.wrapping_add(faces as u8);
	}

	/// One for each citizen that does not resist, of another race than its
	/// owner's, whose race a player in the game plays that its owner is at
	/// war with, taken from `happy` and counted as aggression's.
	pub fn add_nationality_unhappiness(
		gs: &mut GameState,
		city: CityRef,
		unused: &mut i32,
		happy: &mut i32,
	) {
		let owner = i32::from(gs.cities[city].owner);
		let mut faces = 0;
		let mut i = 0;
		while i <= gs.cities[city].citizens.last {
			let at = i;
			i += 1;
			let Some(z) = gs.cities[city].citizens.object(at) else {
				continue;
			};
			if gs.citizens[z].status != 0 {
				continue;
			}
			let race = gs.citizens[z].race;
			if race == player(gs, owner as u32).race {
				continue;
			}
			let nation = nation_of(gs, race);
			if nation == -1
				|| !player_in_game(gs, player(gs, nation as u32).id)
				|| !player(gs, owner as u32).is_at_war_with(nation as u32)
			{
				continue;
			}
			faces += 1;
		}
		*happy -= faces;
		let cause = &mut gs.cities[city].unhappiness[City::unhappy_aggression as usize];
		*cause = cause.wrapping_add(faces as u8);
	}

	/// Up to `n` citizens in mood `from` put in `to`, neither resisting nor of
	/// the moods 3 and 4: first, up to the city's count of aggression's
	/// faces, citizens of another race where they become unhappy, its
	/// owner's where they stop being unhappy; then any. The number changed.
	pub fn change_moods(gs: &mut GameState, city: CityRef, mut n: i32, from: i32, to: i32) -> i32 {
		if from == Citizen::specialist || to == Citizen::specialist {
			return 0;
		}
		if from == Citizen::resisting || to == Citizen::resisting {
			return 0;
		}
		let race = player(gs, u32::from(gs.cities[city].owner)).race;
		let mut changed = 0;
		let mut i = 0;
		while i <= gs.cities[city].citizens.last {
			if n == 0
				|| changed
					>= i32::from(gs.cities[city].unhappiness[City::unhappy_aggression as usize])
			{
				break;
			}
			let at = i;
			i += 1;
			let Some(z) = gs.cities[city].citizens.object(at) else {
				continue;
			};
			let foreign = gs.citizens[z].race != race;
			if !(if foreign {
				to == Citizen::unhappy
			} else {
				from == Citizen::unhappy
			}) {
				continue;
			}
			if !has_mood(gs, z) || gs.citizens[z].mood != from {
				continue;
			}
			gs.citizens[z].mood = to;
			n -= 1;
			changed += 1;
		}
		let mut i = 0;
		while i <= gs.cities[city].citizens.last && n != 0 {
			let at = i;
			i += 1;
			let Some(z) = gs.cities[city].citizens.object(at) else {
				continue;
			};
			if !has_mood(gs, z) || gs.citizens[z].mood != from {
				continue;
			}
			gs.citizens[z].mood = to;
			n -= 1;
			changed += 1;
		}
		changed
	}

	/// The other cities of its owner whose tile is on its own tile's
	/// landmass that have the building.
	pub fn count_on_continent(gs: &GameState, city: CityRef, b: i32) -> i32 {
		let mut count = 0;
		let mut i = 0;
		while i <= gs.city_list.last {
			let at = i;
			i += 1;
			let Some(other) = gs.city_list.object(at) else {
				continue;
			};
			if gs.cities[other].owner != gs.cities[city].owner
				|| gs.cities[other].id == gs.cities[city].id
			{
				continue;
			}
			if city_landmass(gs, other) != city_landmass(gs, city) {
				continue;
			}
			if City::has_improvement(gs, other, b, true) {
				count += 1;
			}
		}
		count
	}
}
