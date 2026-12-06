//! What a player's turn asks of it: whether a tech can be reached, its
//! research and capital set, which units count as its enemies', its cities'
//! slot 0x4c, and the AI's picks of its best land unit, of a tech to take
//! from another, of the city an uprising's message names and of a rival's
//! city to sabotage or turn by propaganda.

use civ3_base::x86::{bit, checked_div};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::player::Player;
use crate::player::player_queries::knows;
use crate::state::{Cx, GameState, find_city, find_unit, game, map, player, scenario};
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

const none: u32 = 0xFFFF_FFFF;
// A city's order of an improvement; the improvement flag that makes
// propaganda harder [guess: a courthouse-like flag].
const order_improvement: i32 = City::improvement;
const propaganda_flag: u32 = 0x80;
// The distance below which an uprising's camp is near a city; none found.
const camp_near: i32 = 10;
const far: i32 = 9999;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

impl Unit {
	/// Whether it is military by its abilities: a nuclear weapon (ability
	/// 0x10), or a bombard of a cruise missile (3).
	pub fn has_military_ability(gs: &GameState, unit: UnitRef) -> bool {
		if Unit::has_ability(gs, unit, UnitType::nuclear as i32) {
			return true;
		}
		scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength > 0
			&& Unit::has_ability(gs, unit, UnitType::cruise_missile as i32)
	}
}

impl Player {
	/// Each of its cities' rush_unit (their slot 0x4c), the list read anew
	/// after each.
	pub fn cities_rush_unit(cx: &mut Cx<'_>, player: i32) {
		let id = id_of(cx.gs, player);
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, i)
				&& i32::from(cx.gs.cities[city].owner) == id
			{
				City::rush_unit(cx, city);
			}
			i += 1;
		}
	}

	/// A tech is reachable where it is none, known, or of an era with each of
	/// its prerequisites reachable.
	pub fn tech_reachable(gs: &mut GameState, player: i32, tech: i32) -> bool {
		if tech == -1 {
			return true;
		}
		if tech != gs.scenario.tech_count && knows(gs, bit(id_of(gs, player)), tech) {
			return true;
		}
		if scenario::tech(gs, tech).era == -1 {
			return false;
		}
		for i in 0..4 {
			let pre = scenario::tech(gs, tech).prerequisites[i];
			if !Player::tech_reachable(gs, player, pre) {
				return false;
			}
		}
		true
	}

	/// A new research starts with no bulbs and no turns; the original leaves
	/// eax the tech where it was the research already, else 0.
	pub fn set_research(&mut self, tech: i32) -> i32 {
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
	pub fn is_enemy_unit(gs: &GameState, player: i32, u: UnitRef) -> u8 {
		let p = &gs.players[player as usize];
		let id = p.id;
		let owner = gs.units[u].owner;
		if Unit::has_ability(gs, u, UnitType::hidden_nationality as i32)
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
	pub fn set_capital(cx: &mut Cx<'_>, player: i32, city: Option<CityRef>) {
		let Some(city) = city else {
			cx.gs.players[player as usize].capital = -1;
			return;
		};
		cx.gs.players[player as usize].capital = cx.gs.cities[city].id;
		TradeNet::recompute_resources(cx, false);
		for q in 1..Player::count as i32 {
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
				Player::reveal_tile(cx, q, x, y);
			}
		}
	}

	/// The land unit type it can build and has a unit of with the best of
	/// three times the attack, twice the defence and the bombard, with twice
	/// the moves added where that is above none, if that is above none; -1
	/// for none.
	pub fn best_unit(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let mut best = 0;
		let mut best_type = -1;
		for t in 0..gs.scenario.unit_type_count {
			if scenario::unit_type(gs, t).unit_class != UnitType::land {
				continue;
			}
			if !Player::can_build_unit(gs, player, t, 0, false) {
				continue;
			}
			let last = gs.unit_list.last;
			for i in 0..=last {
				let Some(u) = find_unit(gs, i) else {
					continue;
				};
				let u = &gs.units[u];
				if u.r#type != t || u.owner != id {
					continue;
				}
				let r = scenario::unit_type(gs, t);
				let mut score = (r.attack as u32 * 3 + r.defence as u32 * 2)
					.wrapping_add(r.bombard_strength as u32) as i32;
				if score > 0 {
					score = (score as u32).wrapping_add(r.movement as u32 * 2) as i32;
				}
				if score > best {
					best = score;
					best_type = t;
				}
				break;
			}
		}
		best_type
	}

	/// Its units of a type with the AI strategy on the landmass.
	pub fn strategy_units_on(gs: &mut GameState, player: i32, strategy: i32, landmass: i32) -> i32 {
		let id = id_of(gs, player);
		let mut count = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(u) = find_unit(gs, i) {
				let u = &gs.units[u];
				if u.owner == id
					&& scenario::unit_type(gs, u.r#type).ai_strategies & bit(strategy) != 0
					&& i32::from(gs.tiles[map::tile_at(gs, u.x, u.y)].get_landmass()) == landmass
				{
					count += 1;
				}
			}
			i += 1;
		}
		count
	}

	/// The tech other knows that it can research and values most (slot 0x54,
	/// as its own research's), above none; -1 for none.
	pub fn best_tech_from(gs: &mut GameState, player: i32, other: i32) -> i32 {
		let mut best = 0;
		let mut best_tech = -1;
		for t in 0..gs.scenario.tech_count {
			if !Player::can_research(gs, player, t) {
				continue;
			}
			if !Player::has_tech(gs, other, t) {
				continue;
			}
			let v = Player::tech_value(gs, player, t, false, false);
			if v > best {
				best = v;
				best_tech = t;
			}
		}
		best_tech
	}

	/// The city near a barbarian camp of the landmass (any for -1) that an
	/// uprising's message names: of the cities find_nearest_city finds for
	/// it on the camp's landmass, the nearest within 10. Its tribe into
	/// `tribe`, -1 for none.
	pub fn city_for_message(
		gs: &mut GameState,
		player: i32,
		landmass: i32,
		tribe: &mut i32,
	) -> Option<CityRef> {
		let id = id_of(gs, player);
		*tribe = -1;
		let mut best = far;
		let mut found = None;
		let tiles = u32::from(gs.scenario.map.tile_count) & 0xFFFF;
		for i in 0..tiles {
			let half = gs.scenario.map.width >> 1;
			let y = checked_div(i as i32, half, "Player::city_for_message");
			let x =
				((y & 1) as u32).wrapping_add(((i as i32 % half) as u32).wrapping_mul(2)) as i32;
			let at = |gs: &GameState| map::tile_at(gs, x, y);
			if landmass != -1 && i32::from(gs.tiles[at(gs)].get_landmass()) != landmass {
				continue;
			}
			if gs.tiles[at(gs)].has_camp(0) == 0 {
				continue;
			}
			let on = i32::from(gs.tiles[at(gs)].get_landmass());
			let city = nearest_city(
				gs,
				(x as u32 & 0xFFFF) as i32,
				(y as u32 & 0xFFFF) as i32,
				id,
				on,
				none as i32,
				none as i32,
				None,
			);
			if city.is_none()
				|| gs.nearest_city_distance >= camp_near
				|| gs.nearest_city_distance >= best
			{
				continue;
			}
			*tribe = i32::from(gs.tiles[at(gs)].get_barbarian_tribe() as i16);
			best = gs.nearest_city_distance;
			found = city;
		}
		found
	}

	/// The target's city with the most stored shields toward its order, 16
	/// times for a spaceship part and 4 times for a wonder; -1 for none
	/// above none.
	pub fn ai_sabotage_target(gs: &mut GameState, player: i32, target: i32) -> i32 {
		let mut best = 0;
		let mut found: Option<CityRef> = None;
		let mut i = 0;
		while i <= gs.city_list.last {
			if let Some(city) = find_city(gs, i)
				&& i32::from(gs.cities[city].owner) == target
			{
				let c = &gs.cities[city];
				let mut v = c.shields;
				if c.order.r#type == order_improvement {
					let b = scenario::building(gs, c.order.id);
					if b.spaceship_part != -1 {
						v = ((v as u32) << 4) as i32;
					}
					if b.characteristics & Building::wonder != 0 {
						v = ((v as u32) << 2) as i32;
					}
				}
				if v > best {
					best = v;
					found = Some(city);
				}
			}
			i += 1;
		}
		found.map_or(-1, |c| gs.cities[c].id)
	}

	/// The target's city most open to its propaganda: its citizens and
	/// those of its race, by a thousand over the distance to its nearest
	/// city; more where no unit is there and less the more units are; less
	/// for a capital, a city with an improvement of flag 0x80 and one
	/// celebrating, more for one in civil disorder. -1 for none above none.
	pub fn ai_propaganda_target(gs: &mut GameState, player: i32, target: i32) -> i32 {
		let (id, race) = (id_of(gs, player), gs.players[player as usize].race);
		let mut best = 0;
		let mut found: Option<CityRef> = None;
		let mut i = 0;
		while i <= gs.city_list.last {
			let city = find_city(gs, i);
			i += 1;
			let Some(city) = city else {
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
			let mut v = (size as u32).wrapping_add(ours as u32) as i32;
			nearest_city(gs, x, y, id, none as i32, none as i32, none as i32, None);
			v = checked_div(
				v * 1000,
				gs.nearest_city_distance,
				"Player::ai_propaganda_target",
			);
			let units = count_units_at(gs, x, y, 4, none as i32, 0, none as i32);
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
			if City::count_improvements_with_flag(gs, city, propaganda_flag) as u32 != 0 {
				v = (v * 2) / 3;
			}
			let status = gs.cities[city].status;
			if status & City::celebrating != 0 {
				v = (v * 3) / 4;
			}
			if status & City::civil_disorder != 0 {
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

fn player_of(gs: &GameState, i: i32) -> &Player {
	player(gs, i as u32)
}
