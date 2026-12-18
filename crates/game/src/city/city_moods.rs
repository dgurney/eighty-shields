//! The steps of a city's happiness that City::recompute_happiness
//! (city_yields.rs) takes: its citizens' first moods, the content faces of
//! a war that others started, the unhappy faces of war weariness and of
//! citizens of an enemy's nation, the moods changed, and its owner's cities
//! on its landmass with a building.

use crate::biq::building::Building;
use crate::city::{Citizen, CitizenRef, City, CityRef, nation_of};
use crate::player::Leader;
use crate::state::game::player_in_game;
use crate::state::{GameState, player, scenario};

const PLAYER_COUNT: i32 = 32;
// The war weariness toward a player (Player's war_weariness_by_player) past which its
// unhappiness is doubled, whole and halved.
const DOUBLED_PAST: i32 = 120;
const WHOLE_PAST: i32 = 60;
const HALVED_PAST: i32 = 30;
// A government whose war weariness is its city's whole size, not half
// (GOVT war_weariness 2, a democracy's).
const WHOLE_WEARINESS: i32 = 2;
// The wonder flag of a wonder that reduces war weariness in all its
// owner's cities.
const WONDER_REDUCES_WEARINESS: u32 = 1 << 11;

fn weariness(gs: &GameState, player_slot: i32, other: i32) -> i32 {
	player(gs, player_slot as u32).war_weariness_by_player[other as usize]
}

/// A citizen that neither resists nor is a specialist: one whose mood
/// counts.
fn has_mood(gs: &GameState, citizen: CitizenRef) -> bool {
	gs.citizens[citizen].status == 0 && !Citizen::is_specialist(gs, citizen)
}

fn city_landmass(gs: &GameState, city: CityRef) -> i16 {
	let city_data = &gs.cities[city];
	gs.tiles[gs
		.scenario
		.map
		.tile_at(gs, i32::from(city_data.x), i32::from(city_data.y))]
	.continent()
}

impl City {
	/// Its citizens' unhappiness cleared, and each that neither resists nor
	/// is a specialist content up to its owner's difficulty's content
	/// citizens, the others unhappy, whom crowding counts. Returns whether
	/// anyone's mood can change or an unhappy citizen needs a cause.
	pub fn set_base_moods(gs: &mut GameState, city: CityRef) -> bool {
		gs.cities[city].unhappiness = [0; City::UNHAPPY_CAUSES as usize];
		let level = player(gs, u32::from(gs.cities[city].owner)).difficulty;
		let limit = scenario::difficulty(gs, level).content_citizens;
		let (mut content, mut unhappy) = (0, 0);
		let mut already_unhappy = false;
		for i in 0..=gs.cities[city].citizens.last {
			let Some(z) = gs.cities[city].citizens.object(i) else {
				continue;
			};
			if !has_mood(gs, z) {
				already_unhappy |= gs.citizens[z].mood == Citizen::UNHAPPY;
			} else if content < limit {
				gs.citizens[z].mood = Citizen::CONTENT;
				content += 1;
			} else {
				gs.citizens[z].mood = Citizen::UNHAPPY;
				unhappy += 1;
			}
		}
		let cause = &mut gs.cities[city].unhappiness[City::UNHAPPY_CROWDING as usize];
		*cause = cause.wrapping_add(unhappy as u8);
		already_unhappy || content + unhappy != 0
	}

	/// The happy faces of war: a quarter of its size for each player in the
	/// game it is at war with whose war weariness toward its owner is below
	/// 0, at most its size.
	pub fn war_happiness(gs: &GameState, city: CityRef) -> i32 {
		let owner = i32::from(gs.cities[city].owner);
		let mut faces = 0;
		for j in 1..PLAYER_COUNT {
			if !player_in_game(gs, player(gs, j as u32).id)
				|| !player(gs, owner as u32).is_at_war_with(j as u32)
				|| weariness(gs, owner, j) >= 0
			{
				continue;
			}
			faces += gs.cities[city].population.size / 4;
		}
		faces.min(gs.cities[city].population.size)
	}

	/// Of a government with war weariness, for each player in the game it is
	/// at war with: its size (half of it but under a government of whole
	/// weariness), doubled, whole or halved by the weariness toward that
	/// player, none at 30 or below. Less a quarter of its size for each
	/// building it has that reduces it and one for each such wonder of its
	/// owner's, at least 0 and at most its size, counted as the war's: the
	/// faces it takes from the happy ones.
	pub fn add_war_weariness(gs: &mut GameState, city: CityRef) -> i32 {
		let owner = i32::from(gs.cities[city].owner);
		let kind = scenario::government(gs, player(gs, owner as u32).government).war_weariness;
		if kind == 0 {
			return 0;
		}
		let mut faces = 0;
		for j in 1..PLAYER_COUNT {
			if !player_in_game(gs, player(gs, j as u32).id)
				|| !player(gs, owner as u32).is_at_war_with(j as u32)
			{
				continue;
			}
			let w = weariness(gs, owner, j);
			if w <= 0 {
				continue;
			}
			let size = gs.cities[city].population.size;
			let mut v = if kind == WHOLE_WEARINESS {
				size
			} else {
				size / 2
			};
			if w > DOUBLED_PAST {
				v += v;
			} else if w <= WHOLE_PAST {
				v = if w > HALVED_PAST { v / 2 } else { 0 };
			}
			faces += v;
		}
		let police = (0..gs.scenario.building_count)
			.filter(|&b| {
				if !City::has_improvement(gs, city, b, true) {
					return false;
				}
				let tech = scenario::building(gs, b).obsolete_by;
				!(tech >= 0 && Leader::has_tech(gs, owner, tech))
					&& scenario::building(gs, b).flags & Building::REDUCES_WAR_WEARINESS != 0
			})
			.count();
		let reduced =
			((gs.cities[city].population.size / 4) as u32).wrapping_mul(police as u32) as i32;
		if reduced > 0 {
			faces = (faces - reduced).max(0);
		}
		let wonders = Leader::count_wonders_with_flag(gs, owner, WONDER_REDUCES_WEARINESS, None);
		if wonders > 0 {
			faces = (faces - wonders).max(0);
		}
		faces = faces.min(gs.cities[city].population.size);
		let cause = &mut gs.cities[city].unhappiness[City::UNHAPPY_WAR_WEARINESS as usize];
		*cause = cause.wrapping_add(faces as u8);
		faces
	}

	/// One for each citizen that does not resist, of another race than its
	/// owner's, whose race a player in the game plays that its owner is at
	/// war with, counted as aggression's: the faces it takes from the happy
	/// ones.
	pub fn add_nationality_unhappiness(gs: &mut GameState, city: CityRef) -> i32 {
		let owner = player(gs, u32::from(gs.cities[city].owner));
		let zs = &gs.cities[city].citizens;
		let faces = (0..=zs.last)
			.filter_map(|i| zs.object(i))
			.filter(|&z| {
				let z = &gs.citizens[z];
				z.status == 0
					&& z.race != owner.race
					&& nation_of(gs, z.race).is_some_and(|nation| {
						player_in_game(gs, player(gs, nation as u32).id)
							&& owner.is_at_war_with(nation as u32)
					})
			})
			.count() as i32;
		let cause = &mut gs.cities[city].unhappiness[City::UNHAPPY_AGGRESSION as usize];
		*cause = cause.wrapping_add(faces as u8);
		faces
	}

	/// Up to `n` citizens in mood `from` put in `to`, neither resisting nor of
	/// the moods 3 and 4: first, up to the city's count of aggression's
	/// faces, citizens of another race where they become unhappy, its
	/// owner's where they stop being unhappy; then any. The number changed.
	pub fn alter_citizen_moods(
		gs: &mut GameState,
		city: CityRef,
		mut n: i32,
		from: i32,
		to: i32,
	) -> i32 {
		if from == Citizen::SPECIALIST || to == Citizen::SPECIALIST {
			return 0;
		}
		if from == Citizen::RESISTING || to == Citizen::RESISTING {
			return 0;
		}
		let race = player(gs, u32::from(gs.cities[city].owner)).race;
		let mut changed = 0;
		for i in 0..=gs.cities[city].citizens.last {
			if n == 0
				|| changed
					>= i32::from(gs.cities[city].unhappiness[City::UNHAPPY_AGGRESSION as usize])
			{
				break;
			}
			let Some(z) = gs.cities[city].citizens.object(i) else {
				continue;
			};
			let wanted = if gs.citizens[z].race != race {
				to == Citizen::UNHAPPY
			} else {
				from == Citizen::UNHAPPY
			};
			if !wanted || !has_mood(gs, z) || gs.citizens[z].mood != from {
				continue;
			}
			gs.citizens[z].mood = to;
			n -= 1;
			changed += 1;
		}
		for i in 0..=gs.cities[city].citizens.last {
			if n == 0 {
				break;
			}
			let Some(z) = gs.cities[city].citizens.object(i) else {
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
		let city_data = &gs.cities[city];
		(0..=gs.city_list.last)
			.filter_map(|i| gs.city_list.object(i))
			.filter(|&other| {
				let other_city = &gs.cities[other];
				other_city.owner == city_data.owner
					&& other_city.id != city_data.id
					&& city_landmass(gs, other) == city_landmass(gs, city)
					&& City::has_improvement(gs, other, b, true)
			})
			.count() as i32
	}
}
