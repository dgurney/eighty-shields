//! What a player's turn asks of it: whether a tech can be reached, its
//! research and capital set, which units count as its enemies', its cities'
//! slot 0x4c, and the AI's picks of its best land unit, of a tech to take
//! from another, of the city an uprising's message names and of a rival's
//! city to sabotage or turn by propaganda.

use civ3_base::x86::{bit, checked_div};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::player::player_queries::knows;
use crate::state::{Cx, GameState, find_city, find_unit, game, map, player, scenario};
use crate::unit::{Unit, UnitRef};

const NONE: u32 = 0xFFFF_FFFF;
const ORDER_IMPROVEMENT: i32 = City::IMPROVEMENT;
// The distance below which an uprising's camp is near a city; none found.
const CAMP_NEAR: i32 = 10;
const FAR: i32 = 9999;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

impl Unit {
	/// Whether it is military by its abilities: a nuclear weapon (ability
	/// 0x10), or a bombard of a cruise missile (3).
	pub fn has_military_ability(gs: &GameState, unit: UnitRef) -> bool {
		if Unit::has_ability(gs, unit, UnitPrototype::NUCLEAR as i32) {
			return true;
		}
		scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength > 0
			&& Unit::has_ability(gs, unit, UnitPrototype::CRUISE_MISSILE as i32)
	}
}

impl Leader {
	/// Each of its cities' ai_prepare_for_war (their slot 0x4c), the list read anew
	/// after each.
	pub fn ai_prepare_for_war(cx: &mut Cx<'_>, player: i32) {
		let id = id_of(cx.gs, player);
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, i)
				&& i32::from(cx.gs.cities[city].owner) == id
			{
				City::ai_prepare_for_war(cx, city);
			}
			i += 1;
		}
	}

	/// A tech is reachable where it is none, known, or of an era with each of
	/// its prerequisites reachable.
	pub fn can_get_tech(gs: &GameState, player: i32, tech: i32) -> bool {
		if tech == -1 {
			return true;
		}
		if tech != gs.scenario.tech_count && knows(gs, bit(id_of(gs, player)), tech) {
			return true;
		}
		let record = scenario::tech(gs, tech);
		record.era != -1
			&& record
				.prerequisites
				.iter()
				.all(|&pre| Leader::can_get_tech(gs, player, pre))
	}

	/// A new research starts with no bulbs and no turns; the original leaves
	/// eax the tech where it was the research already, else 0.
	pub fn set_researching(&mut self, tech: i32) -> i32 {
		if tech == self.research {
			return tech;
		}
		self.research = tech;
		self.research_bulbs = 0;
		self.research_turns = 0;
		0
	}

	/// Its at_war byte toward the unit's owner, or toward the barbarians for
	/// a unit of hidden nationality where it is a civilization other than the
	/// owner.
	pub fn at_war_with_unit(gs: &GameState, player: i32, u: UnitRef) -> u8 {
		let p = &gs.players[player as usize];
		let id = p.id;
		let owner = gs.units[u].owner;
		if Unit::has_ability(gs, u, UnitPrototype::HIDDEN_NATIONALITY as i32)
			&& id != -1
			&& id != 0
			&& id != owner
		{
			return p.at_war[0];
		}
		p.at_war[owner as usize]
	}

	/// The capital set, or none; with one, the trade network's resources
	/// recomputed and the players in the game with an embassy or a spy with
	/// it shown its tile.
	pub fn move_capital_city(cx: &mut Cx<'_>, player: i32, city: Option<CityRef>) {
		let Some(city) = city else {
			cx.gs.players[player as usize].capital = -1;
			return;
		};
		cx.gs.players[player as usize].capital = cx.gs.cities[city].id;
		PathManager::recompute_all_trade(cx, false);
		for q in 1..Leader::COUNT as i32 {
			let p = &cx.gs.players[player as usize];
			if q == p.id {
				continue;
			}
			if !game::player_in_game(cx.gs, id_of(cx.gs, q)) {
				continue;
			}
			let p = &cx.gs.players[player as usize];
			if p.embassy[q as usize] != 0 || p.spy[q as usize] != 0 {
				let c = &cx.gs.cities[city];
				let (x, y) = (i32::from(c.x), i32::from(c.y));
				Leader::reveal_tile(cx, q, x, y);
			}
		}
	}

	/// The land unit type it can build and has a unit of with the best of
	/// three times the attack, twice the defence and the bombard, with twice
	/// the moves added where that is above none, if that is above none; -1
	/// for none.
	pub fn ai_best_military_land_unit(gs: &GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let mut best = 0;
		let mut best_type = -1;
		for t in 0..gs.scenario.unit_type_count {
			if scenario::unit_type(gs, t).unit_class != UnitPrototype::LAND
				|| !Leader::can_build_unit(gs, player, t, false)
			{
				continue;
			}
			let has_one = (0..=gs.unit_list.last)
				.filter_map(|i| find_unit(gs, i))
				.any(|u| gs.units[u].r#type == t && gs.units[u].owner == id);
			if !has_one {
				continue;
			}
			let r = scenario::unit_type(gs, t);
			let mut score = r.attack * 3 + r.defence * 2 + r.bombard_strength;
			if score > 0 {
				score += r.movement * 2;
			}
			if score > best {
				best = score;
				best_type = t;
			}
		}
		best_type
	}

	/// Its units of a type with the AI strategy on the landmass.
	pub fn ai_num_units_with_plan_on_continent(
		gs: &GameState,
		player: i32,
		strategy: i32,
		landmass: i32,
	) -> i32 {
		let id = id_of(gs, player);
		(0..=gs.unit_list.last)
			.filter_map(|i| find_unit(gs, i))
			.filter(|&u| {
				let u = &gs.units[u];
				u.owner == id
					&& scenario::unit_type(gs, u.r#type).ai_strategies & bit(strategy) != 0
					&& i32::from(gs.tiles[map::tile_at(gs, u.x, u.y)].continent()) == landmass
			})
			.count() as i32
	}

	/// The tech other knows that it can research and values most (slot 0x54,
	/// as its own research's), above none; -1 for none.
	pub fn ai_pick_tech_to_steal(gs: &mut GameState, player: i32, other: i32) -> i32 {
		let mut best = 0;
		let mut best_tech = -1;
		for t in 0..gs.scenario.tech_count {
			if !Leader::tech_available(gs, player, t) {
				continue;
			}
			if !Leader::has_tech(gs, other, t) {
				continue;
			}
			let v = Leader::ai_tech_value(gs, player, t, false, false);
			if v > best {
				best = v;
				best_tech = t;
			}
		}
		best_tech
	}

	/// The city near a barbarian camp of the landmass (any for -1) that an
	/// uprising's message names: of the cities find_nearest_city finds for
	/// it on the camp's landmass, the nearest within 10, with the camp's
	/// tribe.
	pub fn city_for_message(
		gs: &mut GameState,
		player: i32,
		landmass: i32,
	) -> Option<(CityRef, i32)> {
		Self::city_near_camps(gs, player, landmass, &Self::camp_tiles(gs))
	}

	pub(crate) fn camp_tiles(gs: &GameState) -> Vec<i32> {
		let map = &gs.scenario.map;
		let scan = || {
			(0..i32::from(map.tile_count))
				.filter(|&i| gs.tiles[map.tile_unchecked(i)].has_barbarian_camp(0))
				.collect()
		};
		match &gs.upkeep_camps {
			Some(camps) => camps.get_or_init(scan).clone(),
			None => scan(),
		}
	}

	pub(crate) fn city_near_camps(
		gs: &mut GameState,
		player: i32,
		landmass: i32,
		camps: &[i32],
	) -> Option<(CityRef, i32)> {
		let id = id_of(gs, player);
		let mut best = FAR;
		let mut found = None;
		for &i in camps {
			let at = gs.scenario.map.tile_unchecked(i);
			// A new camp invalidates the list. A captured or destroyed
			// one only needs to be skipped, in the original map order.
			if !gs.tiles[at].has_barbarian_camp(0) {
				continue;
			}
			let on = i32::from(gs.tiles[at].continent());
			if landmass != -1 && on != landmass {
				continue;
			}
			let p = gs.scenario.map.tile_coords(i, "Leader::city_for_message");
			let city = nearest_city(
				gs,
				p.x & 0xFFFF,
				p.y & 0xFFFF,
				id,
				on,
				NONE as i32,
				NONE as i32,
				None,
			);
			if city.is_none()
				|| gs.nearest_city_distance >= CAMP_NEAR
				|| gs.nearest_city_distance >= best
			{
				continue;
			}
			let tribe = i32::from(gs.tiles[at].barbarian_camp_id() as i16);
			best = gs.nearest_city_distance;
			found = city.map(|city| (city, tribe));
		}
		found
	}

	/// The target's city with the most stored shields toward its order, 16
	/// times for a spaceship part and 4 times for a wonder; -1 for none
	/// above none.
	pub fn ai_pick_city_to_sabotage_production(gs: &GameState, target: i32) -> i32 {
		let mut best = 0;
		let mut found: Option<CityRef> = None;
		for i in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, i) else {
				continue;
			};
			let c = &gs.cities[city];
			if i32::from(c.owner) != target {
				continue;
			}
			let mut v = c.shields;
			if c.order.r#type == ORDER_IMPROVEMENT {
				let b = scenario::building(gs, c.order.id);
				if b.spaceship_part != -1 {
					v <<= 4;
				}
				if b.characteristics & Building::WONDER != 0 {
					v <<= 2;
				}
			}
			if v > best {
				best = v;
				found = Some(city);
			}
		}
		found.map_or(-1, |c| gs.cities[c].id)
	}

	/// The target's city most open to its propaganda: its citizens and
	/// those of its race, by a thousand over the distance to its nearest
	/// city; more where no unit is there and less the more units are; less
	/// for a capital, a city with an improvement of flag 0x80 and one
	/// celebrating, more for one in civil disorder. -1 for none above none.
	pub fn ai_pick_city_to_initiate_propaganda(
		gs: &mut GameState,
		player: i32,
		target: i32,
	) -> i32 {
		let (id, race) = (id_of(gs, player), gs.players[player as usize].race);
		let mut best = 0;
		let mut found: Option<CityRef> = None;
		// Only the nearest city's distance changes in the loop, not the
		// city list.
		for i in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, i) else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != target {
				continue;
			}
			let ours = City::count_citizens_of_race(gs, city, race);
			let (size, x, y) = {
				let c = &gs.cities[city];
				(c.population.size, i32::from(c.x), i32::from(c.y))
			};
			nearest_city(gs, x, y, id, NONE as i32, NONE as i32, NONE as i32, None);
			let mut v = checked_div(
				(size + ours) * 1000,
				gs.nearest_city_distance,
				"Leader::ai_pick_city_to_initiate_propaganda",
			);
			let units = count_units_at(gs, x, y, 4, NONE as i32, 0, NONE as i32);
			if units == 0 {
				v = (v * 3) / 2;
			} else if units == 2 {
				v = (v * 3) / 4;
			} else if units == 3 {
				v = (v * 2) / 3;
			} else if units >= 4 {
				v /= 2;
			}
			let c = &gs.cities[city];
			if c.id == player_of(gs, i32::from(c.owner)).capital {
				v /= 2;
			}
			if City::count_improvements_with_flag(gs, city, Building::RESISTS_PROPAGANDA) != 0 {
				v = (v * 2) / 3;
			}
			let status = gs.cities[city].status;
			if status & City::CELEBRATING != 0 {
				v = (v * 3) / 4;
			}
			if status & City::CIVIL_DISORDER != 0 {
				v = (v * 3) / 2;
			}
			if v > best {
				best = v;
				found = Some(city);
			}
		}
		found.map_or(-1, |c| gs.cities[c].id)
	}
}

fn player_of(gs: &GameState, i: i32) -> &Leader {
	player(gs, i as u32)
}
