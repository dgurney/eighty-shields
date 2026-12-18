//! What a player can build and what it costs: the cost factor of its
//! difficulty, improvements' and units' costs, and the rules of the
//! improvements and unit types it may build, which the cities' own
//! (city_queries) add to.

use civ3_base::x86::{bit, divide_error};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::player::Leader;
use crate::player::player_queries::{array_at, cities_of, knows};
use crate::state::{GameState, scenario};

// A person's cost factor, which `full` asks for an AI too; the game's flag
// of accelerated production, which halves it.
const PERSON_FACTOR: i32 = 10;
const ACCELERATED: u32 = 0x200;
// Victory conditions that enable their respective wonders.
const SPACE_RACE: u32 = 0x2;
const DIPLOMATIC_VICTORY: u32 = 0x4;
const NEEDS_CITIES: u32 = 0x20;
const SPACESHIP_WONDER: u32 = 0x10;
/// A trait whose characteristic halves an improvement's cost.
struct Halving {
	r#trait: u32,
	characteristic: u32,
}
// The traits whose characteristics halve an improvement's cost, in the
// order the original asks them.
const HALVINGS: [Halving; 5] = [
	Halving {
		r#trait: 0,
		characteristic: 0x2,
	},
	Halving {
		r#trait: 4,
		characteristic: 0x100,
	},
	Halving {
		r#trait: 6,
		characteristic: 0x400,
	},
	Halving {
		r#trait: 7,
		characteristic: 0x800,
	},
	Halving {
		r#trait: 3,
		characteristic: 0x20,
	},
];
// The scaling of the palace's cost by the cities against the optimal
// number: 6 times the cities over it, from 3 to 10.
const SCALE_PER_CITY: i32 = 6;
const SCALE_LEAST: i32 = 3;
const SCALE_MOST: i32 = 10;
// A city's order of an improvement.
const ORDER_IMPROVEMENT: i32 = City::IMPROVEMENT;

fn optimal_cities(gs: &GameState) -> i32 {
	let size = gs.scenario.map.world.world_size;
	scenario::record(gs.scenario.world_sizes.as_deref(), size).optimal_cities
}

/// Whether it knows a tech of a record's: none, yes; the tech count, never.
fn knows_tech(gs: &GameState, leader: &Leader, tech: i32) -> bool {
	if tech == -1 {
		return true;
	}
	if tech == gs.scenario.tech_count {
		return false;
	}
	knows(gs, bit(leader.id), tech)
}

fn wonder_built(gs: &GameState, building_id: i32) -> bool {
	gs.game.has_wonder_been_built(building_id) != 0
}

/// How many of a city's queued orders are of the improvement. A count past
/// the queue's nine, from an edited save, reads no rows past them.
fn queued_count(gs: &GameState, city: CityRef, building_id: i32) -> usize {
	let city_data = &gs.cities[city];
	let queued = usize::try_from(city_data.queue_count).unwrap_or(0);
	city_data
		.queue
		.iter()
		.take(queued)
		.filter(|order| order.r#type == ORDER_IMPROVEMENT && order.id == building_id)
		.count()
}

/// The cost factor, which the costs inline.
fn factor(gs: &GameState, leader: &Leader, full: bool) -> i32 {
	let game = &gs.game;
	let mut f = if game.human_players & bit(leader.id) != 0 || full {
		PERSON_FACTOR
	} else {
		scenario::difficulty(gs, game.difficulty).cost_factor
	};
	if game.flags & ACCELERATED != 0 {
		f /= 2;
	}
	f.max(1)
}

impl Leader {
	/// What it can build and what it costs: the
	/// cost factor of its difficulty (a person's, or `full`'s, 10), halved
	/// under accelerated production, at least 1, which food boxes take too.
	pub fn food_cost_factor(gs: &GameState, player: i32, full: bool) -> i32 {
		factor(gs, &gs.players[player as usize], full)
	}

	/// The owner's Leader::canAddShields only consults the building record.
	/// The palace, capitalization, and spaceship parts are ineligible even
	/// when they have neither wonder flag.
	pub fn can_add_shields(gs: &GameState, building_id: i32) -> bool {
		let building = scenario::building(gs, building_id);
		if building.flags & Building::CENTER_OF_EMPIRE != 0 {
			return false;
		}
		if !building.is_regular_improvement() {
			return false;
		}
		building.flags & Building::CAPITALIZATION == 0 && building.spaceship_part == -1
	}

	/// Its cost by the factor, halved where one of the civilization's traits
	/// favours an improvement's characteristic, and the palace's by its
	/// cities; at least 1.
	pub fn improvement_cost(gs: &GameState, player: i32, building_id: i32, full: bool) -> i32 {
		let leader = &gs.players[player as usize];
		let mut cost = factor(gs, leader, full) * scenario::building(gs, building_id).cost;
		if scenario::building(gs, building_id).is_regular_improvement() {
			for h in &HALVINGS {
				if scenario::civilization(gs, leader.race).has_civ_bonus(h.r#trait as i32)
					&& scenario::building(gs, building_id).characteristics & h.characteristic
						== h.characteristic
				{
					cost /= 2;
					break;
				}
			}
		}
		if scenario::building(gs, building_id).flags & Building::CENTER_OF_EMPIRE != 0 {
			let optimal = optimal_cities(gs);
			let n = leader.city_count * SCALE_PER_CITY;
			if optimal == 0 || (n == i32::MIN && optimal == -1) {
				divide_error("Leader::improvement_cost");
			}
			cost *= (n / optimal).clamp(SCALE_LEAST, SCALE_MOST);
		}
		cost.max(1)
	}

	/// Its shields by the factor, in tenths; at least 1.
	pub fn unit_cost(gs: &GameState, player: i32, r#type: i32, full: bool) -> i32 {
		let leader = &gs.players[player as usize];
		let cost = (factor(gs, leader, full) * scenario::unit_type(gs, r#type).shield_cost) / 10;
		cost.max(1)
	}

	/// Whether its civilization may build the type (0 or 1).
	pub fn may_build_unit_type(gs: &GameState, player: i32, r#type: i32) -> bool {
		let race = gs.players[player as usize].race;
		gs.unit_available_to(r#type, race)
	}

	/// Whether the player meets the improvement's prerequisites, including
	/// victory conditions for the United Nations and spaceship parts.
	/// `strict` also checks competing orders for unique buildings and parts.
	///
	/// A required building, small wonder or spaceship part past the
	/// player's arrays (or the arrays absent) counts none and is in no
	/// city; a spaceship part past the RULE's needs none.
	pub fn can_build_improvement(
		gs: &GameState,
		player: i32,
		building_id: i32,
		strict: bool,
	) -> bool {
		let leader = &gs.players[player as usize];
		if !knows_tech(
			gs,
			leader,
			scenario::building(gs, building_id).required_tech,
		) {
			return false;
		}
		let req = scenario::building(gs, building_id).required_building;
		if req != -1 {
			let count = scenario::building(gs, building_id).required_building_count;
			if count > 1
				&& i32::from(array_at(leader.building_counts.as_deref(), req).unwrap_or(0)) < count
			{
				return false;
			}
		}
		let gov = scenario::building(gs, building_id).required_government;
		if gov != -1 && leader.government != gov {
			return false;
		}
		let game = &gs.game;
		if strict {
			let building = scenario::building(gs, building_id);
			let one_of_a_kind = building.flags & Building::CENTER_OF_EMPIRE != 0
				|| !building.is_regular_improvement()
				|| (building.flags & Building::CAPITALIZATION == 0
					&& building.spaceship_part != -1);
			if one_of_a_kind && building.flags & Building::CAPITALIZATION == 0 {
				let mut r#type = 0;
				let mut id = 0;
				let building_it = cities_of(gs, leader.id).any(|city| {
					(r#type, id) = (gs.cities[city].order.r#type, gs.cities[city].order.id);
					(r#type == ORDER_IMPROVEMENT && id == building_id)
						|| queued_count(gs, city, building_id) != 0
				});
				if building_it {
					return false;
				}
			}
			let part = scenario::building(gs, building_id).spaceship_part;
			if part != -1 {
				let mut count =
					i32::from(array_at(leader.spaceship_parts.as_deref(), part).unwrap_or(0));
				for j in 0..gs.scenario.building_count {
					if scenario::building(gs, j).spaceship_part != part {
						continue;
					}
					for city in cities_of(gs, leader.id) {
						let order = &gs.cities[city].order;
						if order.r#type == ORDER_IMPROVEMENT && order.id == j {
							count += 1;
						}
						count += queued_count(gs, city, j) as i32;
					}
				}
				if count == rules_part(gs, part) {
					return false;
				}
			}
		}
		let part = scenario::building(gs, building_id).spaceship_part;
		if part != -1 {
			if game.flags & SPACE_RACE == 0 {
				return false;
			}
			if Leader::count_wonders_with_small_flag(gs, player, SPACESHIP_WONDER, None) == 0 {
				return false;
			}
			if i32::from(array_at(leader.spaceship_parts.as_deref(), part).unwrap_or(0))
				== rules_part(gs, part)
			{
				return false;
			}
		}
		if scenario::building(gs, building_id).characteristics & Building::WONDER != 0
			&& wonder_built(gs, building_id)
		{
			return false;
		}
		let building = scenario::building(gs, building_id);
		let united_nations = building.wonder_flags & Building::UNITED_NATIONS != 0;
		if united_nations && game.flags & DIPLOMATIC_VICTORY == 0 {
			return false;
		}
		if building.characteristics & Building::SMALL_WONDER != 0
			&& array_at(leader.small_wonder_cities.as_deref(), building_id).unwrap_or(-1) != -1
		{
			return false;
		}
		let small = building.small_wonder_flags;
		if small & Building::REQUIRES_VICTORIOUS_ARMY != 0
			&& leader.flags & Leader::VICTORIOUS_ARMY == 0
		{
			return false;
		}
		if small & Building::REQUIRES_VICTORIOUS_ELITE_SHIP != 0
			&& leader.flags & Leader::VICTORIOUS_ELITE_SHIP == 0
		{
			return false;
		}
		if i32::from(leader.army_count) < building.armies_required {
			return false;
		}
		if small & NEEDS_CITIES != 0 && leader.city_count < optimal_cities(gs) / 2 {
			return false;
		}
		if leader.mobilized == 1
			&& building.characteristics & 0x2 == 0
			&& building.flags & Building::CAPITALIZATION == 0
			&& !united_nations
			&& building.spaceship_part == -1
		{
			return false;
		}
		!leader.hash.look_up(building_id, None)
	}

	/// The type's base type of none for a person; a king only with
	/// `allow_kings`; its civilization's and tech; not the rules' unit of a
	/// battle; an army within the cities per army. Nuclear units require a
	/// wonder that enables nuclear weapons, built anywhere for a great wonder
	/// or by this player for a small wonder.
	pub fn can_build_unit(gs: &GameState, player: i32, r#type: i32, allow_kings: bool) -> bool {
		let leader = &gs.players[player as usize];
		let prototype = scenario::unit_type(gs, r#type);
		if gs.game.human_players & bit(leader.id) != 0 && prototype.base_type != -1 {
			return false;
		}
		if !allow_kings && prototype.has_ability(UnitPrototype::KING as i32) {
			return false;
		}
		if !gs.unit_available_to(r#type, leader.race) {
			return false;
		}
		if !knows_tech(gs, leader, prototype.required_tech) {
			return false;
		}
		if r#type == gs.scenario.rules.battle_created_unit {
			return false;
		}
		if prototype.has_ability(UnitPrototype::ARMY as i32)
			&& (i32::from(leader.army_count) + 1) * gs.scenario.rules.cities_per_army
				> leader.city_count
		{
			return false;
		}
		if !prototype.has_ability(UnitPrototype::NUCLEAR as i32) {
			return true;
		}
		(0..gs.scenario.building_count).any(|j| {
			let building = scenario::building(gs, j);
			if building.wonder_flags & Building::ALLOWS_NUCLEAR_WEAPONS == 0 {
				false
			} else if building.characteristics & Building::WONDER != 0 {
				wonder_built(gs, j)
			} else if building.characteristics & Building::SMALL_WONDER != 0 {
				cities_of(gs, leader.id).any(|city| City::has_improvement(gs, city, j, true))
			} else {
				false
			}
		})
	}
}

/// The RULE's count of a spaceship part; none for a part past its parts,
/// where the original reads past them.
fn rules_part(gs: &GameState, part: i32) -> i32 {
	array_at(gs.scenario.rules.spaceship_parts.as_deref(), part).unwrap_or(0)
}
