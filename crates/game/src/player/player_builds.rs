//! What a player can build and what it costs: the cost factor of its
//! difficulty, improvements' and units' costs, and the rules of the
//! improvements and unit types it may build, which the cities' own
//! (city_queries) add to.

use civ3_base::x86::{bit, divide_error};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::player::Player;
use crate::player::player_queries::{array_at, cities_of, knows};
use crate::state::{GameState, scenario};

// A person's cost factor, which `full` asks for an AI too; the game's flag
// of accelerated production, which halves it.
const PERSON_FACTOR: i32 = 10;
const ACCELERATED: u32 = 0x200;
// The game's flags of the space race and of the wonder flag 0x2000's
// buildings [guess: victory conditions].
const SPACE_RACE: u32 = 0x2;
const FLAG_2000_ALLOWED: u32 = 0x4;
// A Building's flag of the improvements a city doesn't build (wealth), the
// small wonder flags that need the player's flags 1 and 0x100 and half the
// optimal cities; the wonder flag that the space race needs.
const NOT_BUILT: u32 = 0x80000;
const NEEDS_FLAG_1: u32 = 0x400;
const NEEDS_FLAG_100: u32 = 0x800;
const NEEDS_CITIES: u32 = 0x20;
const WONDER_FLAG_2000: u32 = 0x2000;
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
// The wonder flag that a nuclear weapon's type needs built [guess: the
// Manhattan Project's].
const WONDER_FLAG_100: u32 = 0x100;
// A city's order of an improvement.
const ORDER_IMPROVEMENT: i32 = City::IMPROVEMENT;

fn optimal_cities(gs: &GameState) -> i32 {
	let size = gs.scenario.map.world.world_size;
	scenario::record(&gs.scenario.world_sizes, size).optimal_cities
}

/// Whether it knows a tech of a record's: none, yes; the tech count, never.
fn knows_tech(gs: &GameState, p: &Player, tech: i32) -> bool {
	if tech == -1 {
		return true;
	}
	if tech == gs.scenario.tech_count {
		return false;
	}
	knows(gs, bit(p.id), tech)
}

fn wonder_built(gs: &GameState, b: i32) -> bool {
	gs.game.wonder_built(b) != 0
}

/// How many of a city's queued orders are of the improvement. A count past
/// the queue's nine, from an edited save, reads no rows past them.
fn queued_count(gs: &GameState, city: CityRef, b: i32) -> usize {
	let c = &gs.cities[city];
	let queued = usize::try_from(c.queue_count).unwrap_or(0);
	c.queue
		.iter()
		.take(queued)
		.filter(|order| order.r#type == ORDER_IMPROVEMENT && order.id == b)
		.count()
}

/// Whether the table of the improvements its cities have without building
/// them has `key`: from the bucket its mask gives (PlayerHash::bucket_for),
/// each in turn round to it.
fn auto_has(p: &Player, key: i32) -> bool {
	let h = &p.hash;
	let Some(buckets) = h.buckets.as_ref() else {
		return false;
	};
	let start = h.mask & key as u32;
	let mut i = start;
	loop {
		if buckets[i as usize].key == key {
			return true;
		}
		i = if ((i + 1) as i32) < h.bucket_count {
			i + 1
		} else {
			0
		};
		if i == start {
			return false;
		}
	}
}

/// The cost factor, which the costs inline.
fn factor(gs: &GameState, p: &Player, full: bool) -> i32 {
	let game = &gs.game;
	let mut f = if game.human_players & bit(p.id) != 0 || full {
		PERSON_FACTOR
	} else {
		scenario::difficulty(gs, game.difficulty).cost_factor
	};
	if game.flags & ACCELERATED != 0 {
		f /= 2;
	}
	f.max(1)
}

impl Player {
	/// What it can build and what it costs: the
	/// cost factor of its difficulty (a person's, or `full`'s, 10), halved
	/// under accelerated production, at least 1, which food boxes take too.
	pub fn food_cost_factor(gs: &GameState, player: i32, full: bool) -> i32 {
		factor(gs, &gs.players[player as usize], full)
	}

	/// Neither the palace, a wonder, a small wonder, an improvement not built
	/// nor a spaceship part. Its `this` is unread.
	pub fn improvement_is_plain(gs: &GameState, player: i32, b: i32) -> bool {
		let r = scenario::building(gs, b);
		if r.flags & Building::CENTER_OF_EMPIRE != 0 {
			return false;
		}
		if r.characteristics & (Building::WONDER | Building::SMALL_WONDER) != 0 {
			return false;
		}
		r.flags & NOT_BUILT == 0 && r.spaceship_part == -1
	}

	/// Its cost by the factor, halved where one of the civilization's traits
	/// favours an improvement's characteristic, and the palace's by its
	/// cities; at least 1.
	pub fn improvement_cost(gs: &GameState, player: i32, b: i32, full: bool) -> i32 {
		let p = &gs.players[player as usize];
		let mut cost = factor(gs, p, full) * scenario::building(gs, b).cost;
		if scenario::building(gs, b).characteristics & (Building::WONDER | Building::SMALL_WONDER)
			== 0
		{
			for h in &HALVINGS {
				if scenario::civilization(gs, p.race).has_trait(h.r#trait as i32) != 0
					&& scenario::building(gs, b).characteristics & h.characteristic
						== h.characteristic
				{
					cost /= 2;
					break;
				}
			}
		}
		if scenario::building(gs, b).flags & Building::CENTER_OF_EMPIRE != 0 {
			let optimal = optimal_cities(gs);
			let n = p.city_count * SCALE_PER_CITY;
			if optimal == 0 || (n == i32::MIN && optimal == -1) {
				divide_error("Player::improvement_cost");
			}
			cost *= (n / optimal).clamp(SCALE_LEAST, SCALE_MOST);
		}
		cost.max(1)
	}

	/// Its shields by the factor, in tenths; at least 1.
	pub fn unit_cost(gs: &GameState, player: i32, r#type: i32, full: bool) -> i32 {
		let p = &gs.players[player as usize];
		let cost = (factor(gs, p, full) * scenario::unit_type(gs, r#type).shield_cost) / 10;
		cost.max(1)
	}

	/// Whether its civilization may build the type (0 or 1); the second
	/// argument is unread.
	pub fn may_build_unit_type(gs: &GameState, player: i32, r#type: i32, unread: i32) -> i32 {
		let race = gs.players[player as usize].race;
		i32::from(bit(race) & scenario::unit_type(gs, r#type).available_to != 0)
	}

	/// The improvement's tech, required buildings and government; with
	/// `strict`, none of its cities building or queueing a wonder, small
	/// wonder or the palace, and the spaceship's parts short of the rules';
	/// the space race on with its wonder for a part; a wonder not built; the
	/// game's flag for one of wonder flag 0x2000; a small wonder it has not;
	/// its own flags, armies and cities for small wonder flags; under
	/// mobilization only buildings of characteristic 2 or not plain; and none
	/// its cities have without building.
	///
	/// A required building, small wonder or spaceship part past the
	/// player's arrays (or the arrays absent) counts none and is in no
	/// city; a spaceship part past the RULE's needs none.
	pub fn can_build_improvement(gs: &GameState, player: i32, b: i32, strict: bool) -> bool {
		let p = &gs.players[player as usize];
		if !knows_tech(gs, p, scenario::building(gs, b).required_tech) {
			return false;
		}
		let req = scenario::building(gs, b).required_building;
		if req != -1 {
			let count = scenario::building(gs, b).required_building_count;
			if count > 1
				&& i32::from(array_at(p.building_counts.as_deref(), req).unwrap_or(0)) < count
			{
				return false;
			}
		}
		let gov = scenario::building(gs, b).required_government;
		if gov != -1 && p.government != gov {
			return false;
		}
		let game = &gs.game;
		if strict {
			let r = scenario::building(gs, b);
			let one_of_a_kind = r.flags & Building::CENTER_OF_EMPIRE != 0
				|| r.characteristics & (Building::WONDER | Building::SMALL_WONDER) != 0
				|| (r.flags & NOT_BUILT == 0 && r.spaceship_part != -1);
			if one_of_a_kind && r.flags & NOT_BUILT == 0 {
				let mut r#type = 0;
				let mut id = 0;
				let building_it = cities_of(gs, p.id).any(|city| {
					gs.cities[city].get_order(Some(&mut r#type), Some(&mut id));
					(r#type == ORDER_IMPROVEMENT && id == b) || queued_count(gs, city, b) != 0
				});
				if building_it {
					return false;
				}
			}
			let part = scenario::building(gs, b).spaceship_part;
			if part != -1 {
				let mut count =
					i32::from(array_at(p.spaceship_parts.as_deref(), part).unwrap_or(0));
				for j in 0..gs.scenario.building_count {
					if scenario::building(gs, j).spaceship_part != part {
						continue;
					}
					for city in cities_of(gs, p.id) {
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
		let part = scenario::building(gs, b).spaceship_part;
		if part != -1 {
			if game.flags & SPACE_RACE == 0 {
				return false;
			}
			if Player::count_wonders_with_small_flag(gs, player, SPACESHIP_WONDER, None) == 0 {
				return false;
			}
			if i32::from(array_at(p.spaceship_parts.as_deref(), part).unwrap_or(0))
				== rules_part(gs, part)
			{
				return false;
			}
		}
		if scenario::building(gs, b).characteristics & Building::WONDER != 0 && wonder_built(gs, b)
		{
			return false;
		}
		let r = scenario::building(gs, b);
		let flag_2000 = r.wonder_flags & WONDER_FLAG_2000 != 0;
		if flag_2000 && game.flags & FLAG_2000_ALLOWED == 0 {
			return false;
		}
		if r.characteristics & Building::SMALL_WONDER != 0
			&& array_at(p.small_wonder_cities.as_deref(), b).unwrap_or(-1) != -1
		{
			return false;
		}
		let small = r.small_wonder_flags;
		if small & NEEDS_FLAG_1 != 0 && p.flags & 0x1 == 0 {
			return false;
		}
		if small & NEEDS_FLAG_100 != 0 && p.flags & 0x100 == 0 {
			return false;
		}
		if i32::from(p.army_count) < r.armies_required {
			return false;
		}
		if small & NEEDS_CITIES != 0 && p.city_count < optimal_cities(gs) / 2 {
			return false;
		}
		if p.mobilized == 1
			&& r.characteristics & 0x2 == 0
			&& r.flags & NOT_BUILT == 0
			&& !flag_2000
			&& r.spaceship_part == -1
		{
			return false;
		}
		!auto_has(p, b)
	}

	/// The type's base type of none for a person; a king only with
	/// `allow_kings`; its civilization's and tech; not the rules' unit of a
	/// battle; an army within the cities per army; and for a unit that needs
	/// a wonder of flag 0x100, that wonder built, or the small wonder in one
	/// of its cities. The third argument is unread.
	pub fn can_build_unit(
		gs: &GameState,
		player: i32,
		r#type: i32,
		unread: i32,
		allow_kings: bool,
	) -> bool {
		let p = &gs.players[player as usize];
		let t = scenario::unit_type(gs, r#type);
		if gs.game.human_players & bit(p.id) != 0 && t.base_type != -1 {
			return false;
		}
		if !allow_kings && t.has_ability(UnitType::KING as i32) {
			return false;
		}
		if t.available_to & bit(p.race) == 0 {
			return false;
		}
		if !knows_tech(gs, p, t.required_tech) {
			return false;
		}
		if r#type == gs.scenario.rules.battle_created_unit {
			return false;
		}
		if t.has_ability(UnitType::ARMY as i32)
			&& (i32::from(p.army_count) + 1) * gs.scenario.rules.cities_per_army > p.city_count
		{
			return false;
		}
		if !t.has_ability(UnitType::NUCLEAR as i32) {
			return true;
		}
		(0..gs.scenario.building_count).any(|j| {
			let r = scenario::building(gs, j);
			if r.wonder_flags & WONDER_FLAG_100 == 0 {
				false
			} else if r.characteristics & Building::WONDER != 0 {
				wonder_built(gs, j)
			} else if r.characteristics & Building::SMALL_WONDER != 0 {
				cities_of(gs, p.id).any(|city| City::has_improvement(gs, city, j, true))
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
