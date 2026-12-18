//! The AI's choice of a city's production (the improvement or unit type of
//! the highest worth by what it counts of its owner's units, cities and the
//! land and sea around it), the cheapest and best units of a kind it can
//! build, the defenders it wants and lacks, a unit type's worth to it, and
//! the players' counts that the choice asks for.

use std::collections::BTreeMap;

use civ3_base::x86::{bit, checked_div, ftol};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityOrder, CityRef};
use crate::game::{Game, clamp_int};
use crate::map::map::neighbor_offset;
use crate::map::map_queries::nearest_from;
use crate::map::occupancy::{count_units_at, count_units_in_stack};
use crate::map::{Civ3World, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::player::player_queries::cities_of;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_city, find_unit, scenario};
use crate::unit::{Unit, UnitRef};
use civ3_base::literals::source as base_literals;

use super::ai_movement::strategy;
use super::player_ai::{game_entry, landmass_count};

const FLOAT_0_3_B: f32 = f32::from_bits(0x3e99_999a);
const FLOAT_16: f32 = 16.0;
const FLOAT_1_B: f32 = 1.0;
const FLOAT_4_B: f32 = 4.0;

// The AI strategies (PRTO ai_strategies, a bit each) that the choice counts
// units and wants by.
const STRATEGIES: usize = 20;

fn tile_at(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}

fn city_xy(gs: &GameState, city: CityRef) -> (i32, i32) {
	let city_data = &gs.cities[city];
	(i32::from(city_data.x), i32::from(city_data.y))
}

/// An entry of a player's arrays by building or unit type, which the
/// player's set-up makes of the scenario's counts; 0 where it has none.
fn type_count(array: Option<&[i16]>, i: i32) -> i32 {
	array
		.and_then(|a| a.get(i as u32 as usize))
		.map_or(0, |&n| i32::from(n))
}

/// The tiles of a landmass, by its record.
fn tiles_of(gs: &GameState, l: i32) -> i32 {
	gs.continents[gs.scenario.map.continent(l)].tile_count
}

/// The enemy scan whose found unit no caller asks for.
fn enemy_near(gs: &mut GameState, player: i32, x: i32, y: i32) -> bool {
	let mut found = 0;
	Leader::ai_check_for_enemy(
		gs, player, x as u32, y as u32, true, true, false, false, false, 0x31, &mut found,
	) as u8
		!= 0
}

/// Choosing the initial orders changes what other cities have on order,
/// but leaves the camps, units, visibility and city locations fixed.
#[derive(Default)]
struct ProductionSurvey {
	camps: Option<Vec<i32>>,
	foreign_ports: BTreeMap<(i32, i32), i32>,
	raiders: [Option<AirThreat>; Leader::COUNT as usize],
}

#[derive(Default)]
struct AirThreat {
	count: i32,
	/// The last nearest-city search leaves both distances in game state.
	last_search: Option<(i32, i32)>,
}

// The choice's state: what it counts of the owner's units, cities and the
// land and sea around the city before it values each improvement and unit
// type it can build. The original keeps it in locals.
struct Choice {
	city: CityRef,
	own: i32,
	/// The owner, by its place among the players.
	owner: usize,

	// neighbor_offset's offsets, and the order of a city that get_order
	// gives.
	dx: i32,
	dy: i32,
	order_type: i32,
	order_id: i32,
	// A city with captured flags may need defenders or transports.
	flag_count: i32,
	needs_flag_defenders: u8,
	needs_flag_transports: u8,

	/// The landmass of the city's tile.
	land: i16,
	/// city_largest_adjacent_sea, or -1.
	sea: i32,
	/// The owner's GOVT record.
	government: i32,
	/// city_requires_improvement_to_grow.
	grow_needs: i32,
	contacts: i32,
	wars: i32,
	income: i32,
	spare_support: i32,
	research_turns: i32,
	/// The best worker tile when no worker has been selected.
	worker_tile: i32,
	/// The best defender the city can build, or -1.
	best_defender_type: i32,
	/// players::ai_num_enemy_bombing_units.
	raiders: i32,
	/// These counts use the escort filter in ai_num_unprotected_units_with_plan_on_continent and exclude orders.
	settlers_on_land: i32,
	transports_at_sea: i32,
	carriers_at_sea: i32,
	/// Maximum among human rivals, including orders. Infinite range separates the two groups.
	rival_tactical_nukes: i32,
	rival_icbms: i32,
	exploring_on_land: i32,
	defenders_short: i32,
	defenders_wanted: i32,
	/// Twice players::optimal_city_count.
	optimal_twice: i32,
	/// A site for a city on the landmass.
	site: bool,
	/// The owner's city for messages on the landmass is this.
	message_city: bool,
	enemy_near: bool,
	can_build_warship: bool,
	needs_flag_units: bool,
	/// The AI adds one to both counts before taking their ratio.
	telepads_plus_one: i32,
	teleporters_plus_one: i32,
	best_production: i32,
	best_maintenance: i32,
	best_pollution: i32,
	/// Of its 20, in another's territory.
	foreign_tiles: i32,
	/// Of the 25 to 80 around it, its landmass's land without feature 17.
	land_ring: i32,
	/// Of its 20.
	water_tiles: i32,
	rivals_on_land: i32,
	foreign_on_sea: i32,
	colonies: i32,
	airbases: i32,
	radars: i32,
	/// Units outside cities plus the surplus over each city's needs, including orders.
	spare_defenders: i32,
	spare_artillery: i32,
	spare_air_defenders: i32,
	capacity_spare: i32,
	capacity_some: i32,
	/// The distance of the owner's nearest other city.
	nearest: i32,
	water_cities: i32,
	here: [i32; STRATEGIES],
	on_land: [i32; STRATEGIES],
	on_sea: [i32; STRATEGIES],
	all: [i32; STRATEGIES],
	wanted: [i32; STRATEGIES],
	// The best attack, defence and bombard strength of the unit types it
	// can build, of strategies 0 to 2, of 8, 10, 11 and 17, and of 6, 7 and
	// 9.
	best_land_attack: i32,
	best_land_defence: i32,
	best_land_bombard: i32,
	best_sea_attack: i32,
	best_sea_defence: i32,
	best_sea_bombard: i32,
	best_air_attack: i32,
	best_air_defence: i32,
	best_air_bombard: i32,
}

// The flavour bits of a trait: an improvement whose characteristics have
// them is worth more to a civilization of the trait.
fn trait_flavours(r#trait: i32) -> u32 {
	const FLAVOURS: [u32; 8] = [2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800];
	if (r#trait as u32) < 8 {
		FLAVOURS[r#trait as usize]
	} else {
		0
	}
}

// Each AI strategy values the unit's special actions differently.
const CHARM_WEIGHTS: [i32; STRATEGIES] =
	[4, 2, 8, 0, 4, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1];
const STEALTH_ATTACK_WEIGHTS: [i32; STRATEGIES] =
	[3, 4, 1, 2, 4, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1];
const STEALTH_ATTACK_DIVISOR: i32 = 2;
const ENSLAVE_WEIGHTS: [i32; STRATEGIES] =
	[3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1];
const ENSLAVE_DIVISOR: i32 = 3;
const TELEPAD_WEIGHTS: [i32; STRATEGIES] =
	[8, 8, 8, 8, 8, 1, 1, 1, 1, 1, 1, 1, 4, 8, 2, 1, 1, 1, 1, 1];
const TELEPORT_WEIGHTS: [i32; STRATEGIES] =
	[4, 3, 2, 4, 4, 1, 1, 1, 1, 1, 1, 1, 4, 4, 2, 1, 1, 1, 1, 1];

impl Choice {
	fn new(gs: &GameState, city: CityRef) -> Self {
		let own = i32::from(gs.cities[city].owner);
		Choice {
			city,
			own,
			owner: own as usize,
			dx: 0,
			dy: 0,
			order_type: 0,
			order_id: 0,
			flag_count: 0,
			needs_flag_defenders: 0,
			needs_flag_transports: 0,
			land: 0,
			sea: 0,
			government: 0,
			grow_needs: 0,
			contacts: 0,
			wars: 0,
			income: 0,
			spare_support: 0,
			research_turns: 0,
			worker_tile: 0,
			best_defender_type: 0,
			raiders: 0,
			settlers_on_land: 0,
			transports_at_sea: 0,
			carriers_at_sea: 0,
			rival_tactical_nukes: 0,
			rival_icbms: 0,
			exploring_on_land: 0,
			defenders_short: 0,
			defenders_wanted: 0,
			optimal_twice: 0,
			site: false,
			message_city: false,
			enemy_near: false,
			can_build_warship: false,
			needs_flag_units: false,
			telepads_plus_one: 1,
			teleporters_plus_one: 1,
			best_production: 0,
			best_maintenance: 0,
			best_pollution: 0,
			foreign_tiles: 0,
			land_ring: 0,
			water_tiles: 0,
			rivals_on_land: 0,
			foreign_on_sea: 0,
			colonies: 0,
			airbases: 0,
			radars: 0,
			spare_defenders: 0,
			spare_artillery: 0,
			spare_air_defenders: 0,
			capacity_spare: 0,
			capacity_some: 0,
			nearest: 9999,
			water_cities: 0,
			here: [0; STRATEGIES],
			on_land: [0; STRATEGIES],
			on_sea: [0; STRATEGIES],
			all: [0; STRATEGIES],
			wanted: [0; STRATEGIES],
			best_land_attack: 1,
			best_land_defence: 1,
			best_land_bombard: 1,
			best_sea_attack: 1,
			best_sea_defence: 1,
			best_sea_bombard: 1,
			best_air_attack: 1,
			best_air_defence: 1,
			best_air_bombard: 1,
		}
	}

	fn owner<'a>(&self, gs: &'a GameState) -> &'a Leader {
		&gs.players[self.owner]
	}
	fn count_flag(&self, gs: &GameState, flag: u32) -> i32 {
		City::count_improvements_with_flag(gs, self.city, flag)
	}
	fn on_landmass(&self, gs: &GameState, l: i32) -> i32 {
		landmass_count(
			gs.players[self.own as usize].cities_on_landmass.as_deref(),
			l,
		)
	}
	/// The owner's flags of the city's landmass (`landmass_flags`).
	fn flags(&self, gs: &GameState) -> i32 {
		landmass_count(
			self.owner(gs).landmass_flags.as_deref(),
			i32::from(self.land),
		)
	}
	/// The city's owner's cities on the landmass.
	fn mine(&self, gs: &GameState) -> i32 {
		let owner = gs.cities[self.city].owner as usize;
		landmass_count(
			gs.players[owner].cities_on_landmass.as_deref(),
			i32::from(self.land),
		)
	}
	/// The city's owner's city count.
	fn owner_cities(&self, gs: &GameState) -> i32 {
		gs.players[gs.cities[self.city].owner as usize].city_count
	}
	/// neighbor_offset's n-th tile around the city, wrapped, where it is on
	/// the map.
	fn around(&mut self, gs: &GameState, n: i32) -> Option<(i32, i32)> {
		(self.dx, self.dy) = neighbor_offset(n);
		let (cx, cy) = city_xy(gs, self.city);
		let map = &gs.scenario.map;
		let x = map.wrap_x(cx + self.dx);
		let y = map.wrap_y(cy + self.dy);
		map.in_bounds(x, y).then_some((x, y))
	}

	/// What it counts before it values anything (in 0x0042c8a0).
	fn count(&mut self, cx: &mut Cx<'_>, survey: &mut ProductionSurvey) {
		let city = self.city;
		let owner = self.owner as i32;
		let own = self.own as usize;
		let (city_x, city_y) = city_xy(cx.gs, city);
		self.land = cx.gs.tiles[tile_at(cx.gs, city_x, city_y)].continent();
		let land = i32::from(self.land);
		self.sea = City::largest_adjacent_sea(cx.gs, city);
		self.government = cx.gs.players[self.owner].government;
		self.grow_needs = City::requires_improvement_to_grow(cx.gs, city);
		self.contacts = Leader::num_known_civs(cx.gs, owner);
		self.wars = Leader::num_civs_at_war_with(cx.gs, owner, true);
		self.income = Leader::net_gold_per_turn(cx.gs, owner);
		self.spare_support = Leader::extra_free_units(cx.gs, owner, cx.gs.players[own].government);
		self.research_turns =
			Leader::tech_turns_left(cx.gs, owner, cx.gs.players[own].research, false);
		{
			let id = cx.gs.players[own].id;
			let exact = (id as u32 & 0xffff_ff00) | u32::from(!player_is_human(cx.gs, id));
			self.worker_tile = City::ai_base_terraform(cx, city, None, exact);
		}
		let gs = &mut *cx.gs;
		self.best_defender_type = City::ai_best_defensive_land_unit(gs, city, false, false);
		let threat = survey.raiders[own].get_or_insert_with(|| Leader::air_threat(gs, owner));
		if let Some(distances) = threat.last_search {
			(gs.nearest_city_distance, gs.nearest_city_steps) = distances;
		}
		self.raiders = threat.count;
		self.rival_tactical_nukes = Leader::ai_max_human_rival_nukes(gs, owner, 0);
		self.rival_icbms = Leader::ai_max_human_rival_nukes(gs, owner, 1);
		self.defenders_short = City::defenders_short(gs, city, self.best_defender_type);
		self.defenders_wanted = City::ai_min_defenders(gs, city);
		self.optimal_twice = Leader::optimal_city_count(gs, owner) * 2;
		self.site = Leader::ai_is_city_site_on_continent(gs, owner, land);
		Leader::capital_landmass(gs, owner);
		let camps = survey.camps.get_or_insert_with(|| Leader::camp_tiles(gs));
		self.message_city =
			Leader::city_near_camps(gs, owner, land, camps).is_some_and(|(found, _)| found == city);
		self.enemy_near = enemy_near(gs, owner, city_x, city_y);
		for unit_type in 0..gs.scenario.unit_type_count {
			if strategy(gs, unit_type, 8) && City::can_build_unit(gs, city, unit_type, true, false)
			{
				self.can_build_warship = true;
				break;
			}
		}
		self.flag_count = 0;
		self.needs_flag_defenders = 0;
		self.needs_flag_transports = 0;
		self.needs_flag_units = City::ai_needs_treasure_guards(
			gs,
			city,
			&mut self.flag_count,
			&mut self.needs_flag_defenders,
			&mut self.needs_flag_transports,
		);

		for building_id in 0..gs.scenario.building_count {
			let building = scenario::building(gs, building_id);
			let (flags, production, maintenance, pollution) = (
				building.flags,
				building.production,
				building.maintenance,
				building.pollution,
			);
			if flags & 0x2000 == 0
				|| !City::has_improvement(gs, city, building_id, true)
				|| City::improvement_obsolete(gs, city, building_id)
			{
				continue;
			}
			if production > self.best_production
				|| (production == self.best_production
					&& (maintenance < self.best_maintenance
						|| (maintenance == self.best_maintenance
							&& pollution < self.best_pollution)))
			{
				self.best_production = production;
				self.best_maintenance = maintenance;
				self.best_pollution = pollution;
			}
		}
		for n in 1..21 {
			if let Some((x, y)) = self.around(gs, n) {
				let t = u32::from(gs.tiles[tile_at(gs, x, y)].territory());
				if t != 0 && t != self.own as u32 {
					self.foreign_tiles += 1;
				}
			}
		}
		for n in 25..81 {
			if let Some((x, y)) = self.around(gs, n) {
				let tile = &gs.tiles[tile_at(gs, x, y)];
				if tile.continent() != self.land || tile.is_water() {
					continue;
				}
				if tile.features() & (1 << 17) == 0 {
					self.land_ring += 1;
				}
			}
		}
		for n in 1..21 {
			if let Some((x, y)) = self.around(gs, n)
				&& gs.tiles[tile_at(gs, x, y)].is_water()
			{
				self.water_tiles += 1;
			}
		}
		self.rivals_on_land = Leader::rivals_on_landmass(gs, owner, land);
		self.foreign_on_sea = *survey
			.foreign_ports
			.entry((owner, self.sea))
			.or_insert_with(|| Leader::foreign_cities_on(gs, owner, self.sea));
		self.colonies = Leader::colonies_on_landmass(gs, owner, land);
		self.airbases = Leader::airbases_on_landmass(gs, owner, land);
		self.radars = Leader::radar_towers_on_landmass(gs, owner, land);

		// The escort and exploration counts use the player's id. The
		// production totals below compare the owner's slot instead.
		let id = gs.players[self.owner].id;
		for i in 0..=gs.unit_list.last {
			let Some(unit_ref) = find_unit(gs, i) else {
				continue;
			};
			let unit = &gs.units[unit_ref];
			if unit.owner != self.own && unit.owner != id {
				continue;
			}
			let (ux, uy, utype) = (unit.x, unit.y, unit.r#type);
			let r#where = i32::from(gs.tiles[tile_at(gs, ux, uy)].continent());
			let prototype = scenario::unit_type(gs, utype).ai_strategies;
			if unit.owner == id {
				if r#where == land && unit.orders == Unit::EXPLORE {
					self.exploring_on_land += 1;
				}
				if prototype & (bit(13) | bit(10) | bit(11)) != 0 && unprotected(gs, unit_ref, id) {
					self.settlers_on_land += i32::from(r#where == land && prototype & bit(13) != 0);
					self.transports_at_sea +=
						i32::from(r#where == self.sea && prototype & bit(10) != 0);
					self.carriers_at_sea +=
						i32::from(r#where == self.sea && prototype & bit(11) != 0);
				}
			}
			if gs.units[unit_ref].owner != self.own {
				continue;
			}
			let actions = scenario::unit_type(gs, utype).actions[1];
			if actions & UnitPrototype::TELEPAD_ACTION != 0 {
				self.telepads_plus_one += 1;
			}
			if actions & UnitPrototype::TELEPORT_ACTION != 0 {
				self.teleporters_plus_one += 1;
			}
			for k in 0..STRATEGIES {
				if prototype & bit(k as i32) == 0 {
					continue;
				}
				if r#where == land {
					if ux == city_x && uy == city_y {
						self.here[k] += 1;
					}
					self.on_land[k] += 1;
				} else if r#where == self.sea {
					self.on_sea[k] += 1;
				}
				self.all[k] += 1;
			}
			let out_of_city = |gs: &GameState| !gs.tiles[tile_at(gs, ux, uy)].has_city();
			if r#where == land {
				if prototype & bit(1) != 0 && out_of_city(gs) {
					self.spare_defenders += 1;
				}
				if strategy(gs, utype, 2) && out_of_city(gs) {
					self.spare_artillery += 1;
				}
			}
			if strategy(gs, utype, 7) && out_of_city(gs) {
				self.spare_air_defenders += 1;
			}
			if r#where != land || !strategy(gs, utype, 4) {
				continue;
			}
			// Its capacity, one more with ability 0x12 where its owner has
			// a wonder of small flag 4, as the original computes it each
			// time.
			let capacity = |gs: &GameState| {
				let base = scenario::unit_type(gs, utype).capacity;
				if Unit::has_ability(gs, unit_ref, 0x12)
					&& Leader::count_wonders_with_small_flag(gs, gs.units[unit_ref].owner, 4, None)
						> 0
				{
					return base + 1;
				}
				scenario::unit_type(gs, utype).capacity
			};
			self.capacity_spare += if capacity(gs) - 1 < 0 {
				0
			} else {
				capacity(gs) - 1
			};
			self.capacity_some += if capacity(gs) > 1 { 1 } else { capacity(gs) };
		}

		for i in 0..=gs.city_list.last {
			let found = find_city(gs, i);
			let Some(other_city) = found else {
				continue;
			};
			if gs.cities[other_city].owner != gs.cities[city].owner {
				continue;
			}
			let (ox, oy) = city_xy(gs, other_city);
			let map = &gs.scenario.map;
			if other_city != city && map.distance(city_x, city_y, ox, oy) <= self.nearest {
				self.nearest = map.distance(city_x, city_y, ox, oy);
			}
			let r#where = i32::from(gs.tiles[tile_at(gs, ox, oy)].continent());
			(self.order_type, self.order_id) = (
				gs.cities[other_city].order.r#type,
				gs.cities[other_city].order.id,
			);
			let unit_order = self.order_type == 2;
			let id = self.order_id;
			let sea = self.sea;
			let on_sea_of = |gs: &GameState| City::on_sea(gs, other_city, sea);
			if unit_order {
				for k in 0..STRATEGIES {
					if !strategy(gs, id, k as i32) {
						continue;
					}
					if r#where == land {
						if other_city == city {
							self.here[k] += 1;
						}
						self.on_land[k] += 1;
					}
					if on_sea_of(gs) {
						self.on_sea[k] += 1;
					}
					self.all[k] += 1;
				}
			}
			let ordered = |gs: &GameState, k: i32| i32::from(unit_order && strategy(gs, id, k));
			// What the city lacks of a strategy's units: the order counts,
			// its slot's want does not, and those at the city do.
			let lacking =
				|gs: &mut GameState, k: i32, wanted: fn(&mut GameState, CityRef) -> i32| {
					let v = ordered(gs, k) - wanted(gs, other_city);
					v + count_units_at(gs, ox, oy, 2, k, -1, -1)
				};
			let defenders: fn(&mut GameState, CityRef) -> i32 = City::ai_min_defenders;
			let metropolis: fn(&mut GameState, CityRef) -> i32 =
				|gs, c| City::ai_min_artillery(gs, c) as i32;
			let larger: fn(&mut GameState, CityRef) -> i32 =
				|gs, c| City::ai_min_air_defense(gs, c) as i32;
			if r#where == land {
				self.spare_defenders += if lacking(gs, 1, defenders) < 0 {
					0
				} else {
					lacking(gs, 1, defenders)
				};
				self.spare_artillery += if lacking(gs, 2, metropolis) < 0 {
					0
				} else {
					lacking(gs, 2, metropolis)
				};
			}
			self.spare_air_defenders += if lacking(gs, 7, larger) < 0 {
				0
			} else {
				lacking(gs, 7, larger)
			};
			if !on_sea_of(gs) {
				continue;
			}
			let at = |k: i32| count_units_at(gs, ox, oy, 2, k, -1, -1);
			self.on_sea[8] += at(8);
			self.on_sea[10] += at(10);
			self.on_sea[11] += at(11);
			self.on_sea[17] += at(17);
			if r#where != land {
				continue;
			}
			if City::can_trade_via_water(gs, other_city)
				|| (self.order_type == 1 && scenario::building(gs, id).flags & 0x10_0000 != 0)
			{
				self.water_cities += 1;
			}
		}

		for unit_type in 0..gs.scenario.unit_type_count {
			if !City::can_build_unit(gs, city, unit_type, true, false) {
				continue;
			}
			let r = scenario::unit_type(gs, unit_type);
			let s = r.ai_strategies;
			let most = |attack: &mut i32, defence: &mut i32, bombard: &mut i32| {
				*attack = if r.attack > *attack {
					r.attack
				} else {
					*attack
				};
				*defence = if r.defence > *defence {
					r.defence
				} else {
					*defence
				};
				*bombard = if r.bombard_strength > *bombard {
					r.bombard_strength
				} else {
					*bombard
				};
			};
			if s & (bit(0) | bit(1) | bit(2)) != 0 {
				most(
					&mut self.best_land_attack,
					&mut self.best_land_defence,
					&mut self.best_land_bombard,
				);
			} else if s & (bit(8) | bit(10) | bit(11) | bit(17)) != 0 {
				most(
					&mut self.best_sea_attack,
					&mut self.best_sea_defence,
					&mut self.best_sea_bombard,
				);
			} else if s & (bit(6) | bit(7) | bit(9)) != 0 {
				most(
					&mut self.best_air_attack,
					&mut self.best_air_defence,
					&mut self.best_air_bombard,
				);
			}
		}
	}

	/// How many units of each strategy it wants (0x0042f95b to 0x00430e95):
	/// against those at the city, on its landmass, on its sea or anywhere,
	/// by what it counted. Where the original takes the larger of two values
	/// it computes the one it keeps again, calls included.
	fn want(&mut self, cx: &mut Cx<'_>) {
		let gs = &mut *cx.gs;
		let city = self.city;
		let land = i32::from(self.land);
		let has_transport = i32::from(self.here[10] > 0);
		let enemy = i32::from(self.enemy_near);
		{
			let f = self.flags(gs) as u32;
			let cities_with_target = if f & 2 != 0 {
				self.on_landmass(gs, land)
			} else {
				0
			};
			let threatened_cities = if f & 1 != 0 {
				self.on_landmass(gs, land)
			} else {
				0
			};
			let none = if self.best_defender_type == -1 {
				self.on_landmass(gs, land) + self.on_land[13] + 1
			} else {
				0
			};
			let cities = self.on_landmass(gs, land);
			let mut v = i32::from(self.count_flag(gs, 2) > 0);
			v += cities / (i32::from(self.rivals_on_land <= 0) + 1);
			v += i32::from(self.message_city);
			v -= self.on_land[0];
			self.wanted[0] = v
				+ none
				+ threatened_cities
				+ cities_with_target
				+ self.capacity_spare
				+ enemy
				+ has_transport;
		}
		let capped_deficit = if self.defenders_short < 2 {
			self.defenders_short
		} else {
			2
		};
		let airbases_twice = self.airbases * 2;
		let defence_want = |this: &Choice, gs: &GameState| {
			let f = this.flags(gs) as u32;
			let half_cities_with_target = if f & 2 != 0 {
				this.on_landmass(gs, land) / 2
			} else {
				0
			};
			let half_threatened_cities = if f & 1 != 0 {
				this.on_landmass(gs, land) / 2
			} else {
				0
			};
			let frontier = i32::from(
				this.exploring_on_land == 0
					&& landmass_count(this.owner(gs).exploration_flags.as_deref(), land) == 0
					&& tiles_of(gs, land) >= 0x4b
					&& gs.players[this.own as usize].city_count > 1,
			);
			let g = gs.game.flags;
			let mut v = i32::from(this.count_flag(gs, 2) > 0);
			// The original tests (flags & 0x4000) | 0x20000, which is never 0.
			v += this.on_land[18];
			if g & 0x1800 != 0 {
				v += this.on_land[19];
			}
			v = v - this.spare_defenders + this.on_land[4];
			v = v + frontier + half_threatened_cities + half_cities_with_target + this.on_land[13];
			v = v + this.capacity_some + this.spare_artillery + this.radars + this.colonies;
			v + airbases_twice + this.settlers_on_land + enemy + has_transport
		};
		{
			let b = defence_want(self, gs);
			let a = capped_deficit - self.here[1] + self.defenders_wanted;
			self.wanted[1] = if a > b {
				capped_deficit - self.here[1] + self.defenders_wanted
			} else {
				defence_want(self, gs)
			};
		}
		let transports_and_orders = self.on_sea[10];
		if self.here[1] > 1 {
			let third_with_target = |this: &Choice, gs: &GameState| {
				if this.flags(gs) & 2 != 0 {
					this.on_landmass(gs, land) / 3
				} else {
					0
				}
			};
			let third_rivals = |this: &Choice, gs: &GameState| {
				if this.rivals_on_land > 0 {
					this.on_landmass(gs, land) / 3
				} else {
					0
				}
			};
			{
				let rivals = third_rivals(self, gs);
				let mine = third_with_target(self, gs);
				let a = City::ai_min_artillery(gs, city) as i32 - self.here[2];
				if a > mine - self.spare_artillery + rivals {
					self.wanted[2] = City::ai_min_artillery(gs, city) as i32 - self.here[2];
				} else {
					let r = third_rivals(self, gs);
					self.wanted[2] = third_with_target(self, gs) - self.spare_artillery + r;
				}
			}
			let owner_id = gs.players[self.own as usize].id;
			if !player_is_human(gs, owner_id)
				&& self.exploring_on_land == 0
				&& landmass_count(
					gs.players[gs.cities[city].owner as usize]
						.exploration_flags
						.as_deref(),
					land,
				) == 0
				&& tiles_of(gs, land) >= 0x4b
			{
				self.wanted[3] = i32::from(self.mine(gs) > 2) - self.on_land[3];
			}
			if self.rivals_on_land > 0
				&& self.mine(gs) < self.on_land[0]
				&& self.mine(gs) < self.on_land[1]
			{
				self.wanted[4] = 2;
			}
			if City::size_level(gs, city) == 2 {
				let owner = gs.cities[city].owner as usize;
				let capital = i32::from(gs.cities[city].id == gs.players[owner].capital);
				let level = City::size_level(gs, city);
				self.wanted[5] =
					capital + i32::from(level > 1) + i32::from(self.foreign_on_sea > 0)
						- self.here[5];
			}
			{
				let half = self.owner_cities(gs) / 2;
				self.wanted[6] = half + i32::from(self.count_flag(gs, 0x4_0000) > 0) - self.all[6];
			}
			{
				let b = i32::from(self.count_flag(gs, 0x4_0000) > 0) - self.spare_air_defenders
					+ self.raiders;
				if City::ai_min_air_defense(gs, city) as i32 - self.here[7] > b {
					self.wanted[7] = City::ai_min_air_defense(gs, city) as i32 - self.here[7];
				} else {
					self.wanted[7] = i32::from(self.count_flag(gs, 0x4_0000) > 0)
						- self.spare_air_defenders
						+ self.raiders;
				}
			}
			if self.sea != -1 && self.foreign_on_sea > 0 && self.count_flag(gs, 0x2_0000) > 0 {
				let k = (if tiles_of(gs, self.sea) < 0x4b { 8 } else { 1 })
					* (if self.wars != 0 { 1 } else { 2 });
				let mut v = self.owner_cities(gs) / k;
				if self.can_build_warship {
					v = v
						+ self.on_sea[11]
						+ self.on_sea[10]
						+ self.carriers_at_sea
						+ self.transports_at_sea;
				}
				self.wanted[8] = v - self.on_sea[8] + 1;
			}
			{
				let sixteenth = self.owner_cities(gs) / 16;
				self.wanted[9] =
					sixteenth + i32::from(self.count_flag(gs, 0x4_0000) > 0) - self.all[9];
			}
		}
		{
			let needed =
				i32::from(self.wars != 0 || transports_and_orders != 0 || self.land_ring >= 14);
			if self.here[1] > needed && self.sea != -1 && tiles_of(gs, self.sea) >= 0x4b {
				if self.sea == gs.scenario.map.largest_sea {
					let harbours = if self.count_flag(gs, 0x2_0000) > 0 {
						self.owner_cities(gs) / 4 + 1
					} else {
						1
					};
					let owner = gs.cities[city].owner as usize;
					let more = if self.owner_cities(gs) < self.optimal_twice
						&& gs.players[owner].flags & 4 != 0
					{
						2
					} else {
						0
					};
					let base = if transports_and_orders == 0 {
						self.owner_cities(gs)
					} else {
						0
					};
					self.wanted[10] = base - transports_and_orders + more + harbours;
				} else {
					self.wanted[10] =
						i32::from(self.count_flag(gs, 0x2_0000) > 0) - transports_and_orders;
				}
			}
		}
		if self.needs_flag_units
			&& self.needs_flag_defenders == 0
			&& self.needs_flag_transports != 0
		{
			self.wanted[10] += 4;
			if self.wanted[10] <= 4 {
				self.wanted[10] = 4;
			}
		}
		if self.here[1] > 1
			&& self.sea != -1
			&& tiles_of(gs, self.sea) >= 0x4b
			&& self.foreign_on_sea > 0
			&& self.count_flag(gs, 0x2_0000) > 0
			&& self.all[7] + self.all[6] > self.all[11] * 4
		{
			let n = self.owner_cities(gs);
			let largest = gs.scenario.map.largest_sea;
			let v = n / if self.sea != largest { 16 } else { 8 };
			self.wanted[11] = v + i32::from(self.sea == largest) - self.on_sea[11];
		}
		if (if self.wars != 0 { 0 } else { self.here[0] }) + self.here[1] > 0
			&& self.worker_tile != 0
			&& self.here[12] == 0
			&& (self.owner_cities(gs) > 1 || self.all[12] == 0)
		{
			let owner = gs.cities[city].owner as usize;
			let ships = i32::from(gs.players[owner].units_in_production[12]);
			if ships <= self.owner_cities(gs) / 8 && !self.enemy_near {
				(self.dx, self.dy) = neighbor_offset(self.worker_tile);
				let far = i32::from(!City::reaches_capital(gs, city) && self.mine(gs) > 1);
				let (city_x, city_y) = city_xy(gs, city);
				let map = &gs.scenario.map;
				let y = wrap_coord(
					city_y + self.dy,
					map.height,
					map.wrap_flags & Civ3World::WRAPS_Y != 0,
				);
				let x = wrap_coord(
					city_x + self.dx,
					map.width,
					map.wrap_flags & Civ3World::WRAPS_X != 0,
				);
				let in_area = i32::from(gs.tiles[tile_at(gs, x, y)].city_area != -1);
				let many = (self.mine(gs) * 5) / 4;
				self.wanted[12] = in_area + many + (if self.on_land[12] == 0 { 2 } else { 0 })
					- self.on_land[12]
					+ far;
			}
		}
		let owner = gs.cities[city].owner as usize;
		if self.here[1]
			+ (if self.wars == 0 && self.site {
				self.here[0]
			} else {
				0
			})
			> 0
			&& self.owner_cities(gs) + self.all[13] < self.optimal_twice
			&& gs.players[owner].flags & 4 != 0
		{
			let settlers = self.on_land[13];
			#[allow(clippy::never_loop)]
			loop {
				if settlers > self.mine(gs) {
					break;
				}
				if self.on_land[1] + self.on_land[0]
					< self.mine(gs) + settlers - i32::from(self.wars == 0)
				{
					break;
				}
				let mut most = if self.wars != 0 { 1 } else { 3 };
				if most <= self.owner_cities(gs) / 2 {
					most = self.owner_cities(gs) / 2;
				}
				if i32::from(gs.players[owner].units_in_production[13]) >= most {
					break;
				}
				if self.here[13] > i32::from(self.wars == 0 && self.site) {
					break;
				}
				if self.wars != 0 && self.settlers_on_land > 1 {
					break;
				}
				if self.enemy_near
					&& (self.here[1] < self.defenders_wanted || self.on_land[0] < self.mine(gs))
				{
					break;
				}
				if tiles_of(gs, land) <= 10 {
					break;
				}
				let base = if self.site {
					if self.wars != 0 { 3 } else { 6 }
				} else {
					1
				};
				self.wanted[13] = i32::from(self.land_ring >= 28) + i32::from(self.land_ring >= 7)
					- settlers
					+ base
					+ has_transport;
				break;
			}
		}
		if self.here[1] > 1 {
			self.wanted[14] = 1;
			let tactical_nukes_at_sea = self.on_sea[15];
			if self.sea != -1
				&& tiles_of(gs, self.sea) >= 0x4b
				&& self.foreign_on_sea > 0
				&& self.here[15] == 0
			{
				let v = if self.sea == gs.scenario.map.largest_sea {
					let n = self.owner_cities(gs);
					let at_least = if self.rival_tactical_nukes > n / 8 + 1 {
						self.rival_tactical_nukes
					} else {
						n / 8 + 1
					};
					if n < at_least { n } else { at_least }
				} else {
					i32::from(self.rival_tactical_nukes > 1)
				};
				self.wanted[15] = v - tactical_nukes_at_sea;
			}
			if self.all[16] * 2 >= self.owner_cities(gs) * self.here[16] {
				let n = self.owner_cities(gs);
				let at_least = if self.rival_icbms > n / 8 + 1 {
					self.rival_icbms
				} else {
					n / 8 + 1
				};
				self.wanted[16] = (if n < at_least { n } else { at_least }) - self.all[16];
			}
			if self.count_flag(gs, 0x2_0000) > 0 {
				self.wanted[17] = self.on_sea[15] - self.on_sea[17];
			}
			self.wanted[18] = 1;
			self.wanted[19] = 1;
		}
		if !self.can_build_warship {
			let low = |v: i32| if v > 0 { 0 } else { v };
			let add = self.wanted[8] / 4
				+ low(self.wanted[17])
				+ low(self.wanted[11])
				+ low(self.wanted[10]);
			self.wanted[10] += add;
			self.wanted[11] += add;
			self.wanted[17] += add;
		}
		let most = if self.wanted[0] > self.wanted[1] {
			self.wanted[0]
		} else {
			self.wanted[1]
		};
		if most > 1 {
			// Of all but strategies 10, 12 and 13.
			for (k, wanted) in self.wanted.iter_mut().enumerate().skip(2) {
				if k != 10 && k != 12 && k != 13 && *wanted >= most {
					*wanted = most;
				}
			}
		} else if most < 1 {
			if gs.game.random.draw(2) & 0xffff == 0 {
				self.wanted[0] = 1;
			} else {
				self.wanted[1] = 1;
			}
		}
	}

	/// Whether the owner researches more than it taxes, its research taking
	/// longer than the rules' least.
	fn researching(&self, gs: &mut GameState) -> bool {
		let owner = self.owner(gs);
		let (research, science, tax) = (owner.research, owner.science_rate, owner.tax_rate);
		research != gs.scenario.tech_count
			&& science < tax
			&& gs.scenario.rules.min_research_turns
				< Leader::tech_turns_left(gs, self.owner as i32, research, false)
	}

	/// What the improvement's happiness and unhappiness are worth, with a
	/// draw of 2 to 18 added where they are worth anything (0x00431dc4 to
	/// 0x00432229). `effective` is the improvement whose record it reads.
	fn happiness_value(&self, gs: &mut GameState, mut value: i32, effective: i32) -> i32 {
		let city = self.city;
		let owner = self.owner as i32;
		let land = i32::from(self.land);
		let doubled = |gs: &GameState| {
			if Leader::has_wonder_doubling_happiness_of(gs, owner, effective) {
				2
			} else {
				1
			}
		};
		let reach = |gs: &GameState, building: &Building| {
			if building.characteristics & 0x10 == 0x10 {
				landmass_count(
					gs.players[owner as usize].cities_on_landmass.as_deref(),
					land,
				)
			} else {
				gs.players[owner as usize].city_count
			}
		};
		let entertainer = City::best_specialist_for(gs, city, 0);
		if City::num_specialists_of_type(gs, city, entertainer) > 0 {
			value += doubled(gs) * scenario::building(gs, effective).happy * 8;
		}
		{
			let d = doubled(gs);
			let improvement = scenario::building(gs, effective);
			value += d * reach(gs, improvement) * improvement.happy_all_cities * 8;
		}
		let doubles = scenario::building(gs, effective).doubles_happiness_of;
		let counts = |gs: &GameState| {
			type_count(
				gs.players[owner as usize].building_counts.as_deref(),
				doubles,
			)
		};
		if doubles != -1 {
			let other_building = scenario::building(gs, doubles);
			value += counts(gs) * other_building.happy * 8;
			value += counts(gs)
				* gs.players[owner as usize].city_count
				* other_building.happy_all_cities
				* 8;
		}
		value -= doubled(gs) * scenario::building(gs, effective).unhappy * 8;
		{
			let d = doubled(gs);
			let improvement = scenario::building(gs, effective);
			value -= d * reach(gs, improvement) * improvement.unhappy_all_cities * 8;
		}
		if doubles != -1 {
			let other_building = scenario::building(gs, doubles);
			value -= counts(gs) * other_building.unhappy * 8;
			value -= counts(gs)
				* gs.players[owner as usize].city_count
				* other_building.unhappy_all_cities
				* 8;
		}
		if value <= 0 {
			return 0;
		}
		let first = gs.game.random.draw(9) & 0xffff;
		let second = gs.game.random.draw(9) & 0xffff;
		second + value + first + 1
	}

	/// The worth of an improvement it can build (0x00430ebf to 0x00432a87):
	/// by the effects of its flags, wonder and small wonder flags and fields
	/// (those of the improvement it gains in every city or on the
	/// continent, where it does), what it lacks to build it, the governor's
	/// wishes and the unit it makes; i32::MIN for one the governor forbids,
	/// none for one it skips before valuing it.
	fn improvement_value(&self, gs: &mut GameState, building_id: i32) -> Option<i32> {
		let city = self.city;
		let owner = self.owner as i32;
		let land = i32::from(self.land);
		let building = scenario::building(gs, building_id).clone();
		let governed = |gs: &GameState, m: u32| gs.cities[city].governor & m == m;
		let ch = building.characteristics;
		let wonder = ch & 4 == 4;
		let small_wonder = ch & 8 == 8;
		if governed(gs, 0x20) && wonder {
			return None;
		}
		if governed(gs, 0x40) && small_wonder {
			return None;
		}
		if wonder {
			let needs = building.required_government;
			if needs != -1 && needs != self.owner(gs).government {
				return None;
			}
			if building.obsolete_by != -1 && Leader::has_tech(gs, owner, building.obsolete_by) {
				return None;
			}
		}
		if wonder && Leader::tech_available(gs, owner, building.obsolete_by) {
			return None;
		}
		let effective = if building.gain_in_every_city != -1 {
			building.gain_in_every_city
		} else if building.gain_on_continent != -1 {
			building.gain_on_continent
		} else {
			building_id
		};
		let effective_building = scenario::building(gs, effective).clone();
		let flags = effective_building.flags;
		if flags & 1 != 0 {
			return None;
		}
		let city_data = &gs.cities[city];
		let size = city_data.population.size;
		let commerce = city_data.tile_yields[2] - city_data.yields[City::CORRUPTION as usize];
		let mut score = 0;
		if flags & 2 != 0 {
			score = if self.rivals_on_land > 0 { size + 8 } else { 1 };
			let war = if self.wars > 0 { size + 8 } else { 1 };
			score = score + (size + 8) * self.defenders_short + war;
			match City::size_level(gs, city) {
				0 => score += size * 2,
				1 => score += size * 3,
				2 => score += size * 4,
				_ => {}
			}
		}
		let tech_count = gs.scenario.tech_count;
		if flags & 4 != 0
			&& self.owner(gs).science_rate > 0
			&& self.owner(gs).research != tech_count
		{
			if self.research_turns > gs.scenario.rules.min_research_turns {
				score += commerce * 2;
			} else {
				score += commerce / 2;
			}
		}
		if flags & 8 != 0 {
			score += (self.owner(gs).luxury_rate * commerce + 5) / 10;
		}
		if flags & 0x10 != 0 && self.owner(gs).tax_rate > 0 {
			score += if self.researching(gs) {
				commerce * 4
			} else {
				commerce
			};
		}
		if flags & 0x20 != 0 {
			let p = City::population_pollution_probability(gs, city);
			if p > 1 {
				score += p;
			}
		}
		if flags & 0x40 != 0 {
			let p = City::building_pollution_probability(gs, city);
			if p > 1 {
				score += p;
			}
		}
		let yields = gs.cities[city].yields;
		if flags & 0x80 != 0 {
			score += size / 4;
		}
		if flags & 0x100 != 0 {
			score += (yields[City::CORRUPTION as usize] + yields[City::SHIELD_WASTE as usize]) * 2;
		}
		if flags & 0x200 != 0 && self.grow_needs == -1 && yields[City::FOOD_SURPLUS as usize] > 0 {
			score += if yields[City::FOOD_SURPLUS as usize] == 1 {
				0x10
			} else {
				4
			};
		}
		if flags & 0x400 != 0 {
			let with = City::luxury_faces(gs, city, true);
			score += (with - City::luxury_faces(gs, city, false)) * 4;
		}
		if flags & 0x800 != 0 && self.grow_needs != -1 {
			score += 0x80;
		}
		if flags & 0x1000 != 0 && self.grow_needs != -1 {
			score += 0x80;
		}
		if flags & 0x1_0000 != 0 {
			score -= size / 2;
		}
		if flags & 0x2_0000 != 0 && self.foreign_on_sea > 0 {
			score += 2;
		}
		if flags & 0x4_0000 != 0 {
			score += 2;
		}
		if flags & 0x8_0000 != 0 {
			if self.income < 0
				&& self.researching(gs)
				&& type_count(self.owner(gs).improvements_ordered.as_deref(), effective) + 1
					< self.owner(gs).city_count / 4
			{
				score += 0x20;
			} else {
				score += 1;
			}
		}
		let connected = |gs: &GameState| {
			let city_data = &gs.cities[city];
			City::reaches_capital(gs, city)
				&& city_data.id != gs.players[city_data.owner as usize].capital
		};
		if flags & 0x10_0000 != 0 {
			score += if connected(gs) && self.water_cities != 0 {
				8
			} else {
				0x20
			};
		}
		if flags & 0x20_0000 != 0 {
			score += if connected(gs) { 8 } else { 0x20 };
		}
		let weariness = scenario::government(gs, self.government).war_weariness;
		if flags & 0x40_0000 != 0 && weariness != 0 {
			score += size / 4 * 4;
		}
		if flags & 0x80_0000 != 0 {
			score += self.water_tiles;
		}
		if flags & 0x100_0000 != 0 && self.grow_needs == -1 {
			score += self.water_tiles * 2;
		}
		if flags & 0x200_0000 != 0 {
			score += self.water_tiles;
		}

		let w = effective_building.wonder_flags;
		let navies = self.all[11] + self.all[17] + self.all[8] + self.all[10];
		if w & 1 != 0 {
			score = score + navies + 0x10;
			let mine = landmass_count(self.owner(gs).cities_on_landmass.as_deref(), land);
			if self.owner(gs).city_count == mine && tiles_of(gs, land) < mine * 21 {
				score += 0x20;
			}
		}
		if w & 2 != 0 && self.contacts >= 2 {
			score += if self.researching(gs) {
				self.contacts * 32
			} else {
				self.contacts * 16
			};
		}
		if w & 4 != 0 {
			score += 1;
		}
		if w & (8 | 0x4000) != 0 {
			score += navies;
		}
		if w & 0x10 != 0 {
			score += (self.owner(gs).science_rate * commerce + 5) / 10;
		}
		if w & 0x20 != 0 {
			score += size;
		}
		if w & 0x40 != 0 {
			score += self.owner(gs).military_unit_count / 2;
		}
		if w & 0x80 != 0 {
			let gov = self.owner(gs).government;
			score += Leader::city_maintenance_cost(gs, owner, gov) / 2;
		}
		if w & 0x100 != 0 {
			score += 1;
		}
		if w & 0x200 != 0 {
			score += 4;
		}
		if w & 0x400 != 0 {
			score += 2;
		}
		if w & 0x800 != 0 && weariness != 0 {
			score = score + self.owner(gs).city_count + 8;
		}
		if w & 0x1000 != 0 && City::is_walled_town(gs, city) {
			score += 1;
		}
		let safe = self.wars == 0 && self.here[1] > 1;
		if w & 0x2000 != 0 {
			score += if safe { 0x100 } else { 0x80 };
		}

		let sw = effective_building.small_wonder_flags;
		if sw & 1 != 0 {
			score += self.owner(gs).military_unit_count / 8;
		}
		if sw & 2 != 0 && tiles_of(gs, land) >= 0x4b {
			score += checked_div(
				self.owner(gs).city_count,
				gs.scenario.rules.cities_per_army,
				"City::ai_base_build",
			) * 8;
		}
		if sw & 4 != 0 {
			if Leader::count_wonders_with_small_flag(gs, owner, 2, None) > 0 {
				score += 4;
			}
			score += i32::from(self.owner(gs).units_by_strategy[4]) * 4;
		}
		if sw & 8 != 0 {
			let gold = (self.owner(gs).gold_key + self.owner(gs).gold_rest) / 20;
			score = score + 0x32 + if gold > 0x32 { 0x32 } else { gold };
		}
		if sw & 0x10 != 0 {
			score += if safe { 0x80 } else { 0x40 };
		}
		if sw & 0x20 != 0
			&& self.nearest < 8
			&& let Some(capital) = find_city(gs, self.owner(gs).capital)
		{
			let map = &gs.scenario.map;
			let (cx, cy) = city_xy(gs, city);
			let (kx, ky) = city_xy(gs, capital);
			let d = map.distance(cx, cy, kx, ky);
			let over = d - ((map.height + map.width) / 4) / 10;
			if over > 0 {
				score = score + over * 8 + 0x20;
			} else if self.owner(gs).city_count < self.optimal_twice {
				score += over * 4;
			} else {
				score += 0x20;
			}
		}
		if sw & 0x40 != 0 {
			score +=
				(self.owner(gs).city_count / 4 + self.rival_icbms + self.rival_tactical_nukes + 1)
					* 16;
		}
		if sw & 0x80 != 0 {
			score += 2;
		}
		if sw & 0x100 != 0 {
			score += self.owner(gs).military_unit_count / 2;
		}

		if effective_building.spaceship_part != -1 {
			score += if safe { 0x80 } else { 0x40 };
		}
		let capital_city = {
			let city_data = &gs.cities[city];
			city_data.id == gs.players[city_data.owner as usize].capital
		};
		if effective_building.bombard_defence > 0 && self.here[1] > 1 {
			score += if capital_city { 4 } else { 2 };
		}
		if effective_building.defence_bonus > 0
			&& effective_building.bombard_defence <= 0
			&& self.here[1] > 1
		{
			score += if capital_city { 0x20 } else { 0x10 };
		}
		if effective_building.naval_bombard_defence > 0 {
			score += 1;
		}
		if effective_building.naval_power > 0 && effective_building.naval_bombard_defence <= 0 {
			score += 4;
		}
		if effective_building.air_power > 0 {
			score = score
				+ (if self.raiders > 0x10 {
					0x10
				} else {
					self.raiders
				})
				+ 8;
		}
		{
			let rivalry = if self.rivals_on_land != 0 && self.wars != 0 {
				1
			} else {
				2
			};
			let mut k = if self.flags(gs) & 3 != 0 { 1 } else { 2 };
			k *= if gs.cities[city].status & 8 == 8 {
				2
			} else {
				1
			};
			k = k * effective_building.culture * (if self.here[1] > 1 { 2 } else { 1 }) * rivalry;
			score += k * 4;
		}
		if effective_building.culture > 0 {
			score += self.foreign_tiles;
		}
		let city_data = &gs.cities[city];
		score += (city_data.tile_yields[1] - city_data.yields[City::SHIELD_WASTE as usize])
			* effective_building.production
			* 2;
		score = self.happiness_value(gs, score, effective);
		if player_is_human(gs, self.owner(gs).id) {
			score += checked_div(
				type_count(self.owner(gs).improvement_weights.as_deref(), effective),
				self.owner(gs).city_count * 2,
				"City::ai_base_build",
			);
		}

		if building.gain_in_every_city != -1 {
			let half = self.owner(gs).city_count / 2;
			score *= if half < 1 { 1 } else { half };
		} else if building.gain_on_continent != -1 {
			let half = landmass_count(self.owner(gs).cities_on_landmass.as_deref(), land) / 2;
			score *= if half < 1 { 1 } else { half };
		}
		let improvement = !wonder && !small_wonder;
		if improvement
			&& building.culture > 0
			&& gs.cities[city].culture_income == 0
			&& self.here[usize::from(self.best_defender_type != -1)] > 0
		{
			score += if self.rivals_on_land != 0 && self.wars != 0 {
				8
			} else {
				0x40
			};
		}
		let mut costed = true;
		if !improvement
			&& capital_city
			&& self.owner(gs).city_count >= 3
			&& self.here[1] >= 2
			&& self.flags(gs) & 3 == 0
		{
			costed = false;
			if self.wars == 0 && self.here[1] > 1 {
				score *= 2;
			}
		}
		if costed {
			let left = |gs: &mut GameState| {
				let l = Leader::improvement_cost(gs, owner, building_id, false)
					- gs.cities[city].shields;
				if l < 0 {
					0
				} else {
					Leader::improvement_cost(gs, owner, building_id, false)
						- gs.cities[city].shields
				}
			};
			let net = |gs: &GameState| {
				let n = gs.cities[city].yields[City::SHIELDS_NET as usize];
				if n < 1 { 1 } else { n }
			};
			let turns = left(gs) / (net(gs) * 2);
			if score - turns < 0 {
				score = 0;
			} else {
				score += left(gs) / -(net(gs) * 2);
			}
		}
		if self.flags(gs) & 3 == 0 {
			if building.gain_in_every_city == effective || building.gain_on_continent == effective {
				if flags & 2 != 0 {
					score = score + score;
				}
				if flags & 0x200 != 0 {
					score = score + score;
				}
				score = ((effective_building.production + 2) * score) / 2;
			}
			if wonder {
				if building.obsolete_by == -1 {
					score = (score * 3) / 2;
				}
				if self.owner(gs).golden_age_end == -1
					&& self.owner(gs).city_count > 2
					&& self.here[1] > 1
				{
					for t in 0..8 {
						let civ = scenario::civilization(gs, self.owner(gs).race);
						if !civ.has_civ_bonus(t) {
							continue;
						}
						let m = trait_flavours(t);
						if building.characteristics & m == m {
							score = (score * 3) / 2;
						}
					}
				}
			}
		}
		if building.flags & 0x2000 != 0 && building.pollution == 0 {
			score = (score * 3) / 2;
		}
		if self.defenders_short > 0
			&& building.flags & 2 != 0
			&& self.here[1] >= self.defenders_wanted
		{
			score = score + score;
		}
		if gs.cities[city].build_never & 2 == 0 {
			if self.here[1] == 0 {
				score = 0;
			} else if self.here[1] == 1 {
				score /= 2;
			}
		}
		let yields = gs.cities[city].yields;
		if !improvement {
			if self.defenders_short == self.defenders_wanted {
				score = 0;
			}
			if gs.cities[city].population.size == 1 && yields[City::FOOD_SURPLUS as usize] < 2 {
				score = 0;
			}
			if yields[City::SHIELDS_NET as usize] < 2 {
				score = 0;
			}
		}
		if self.owner(gs).city_count == 1
			&& self.all[13] == 0
			&& building.flags & 0x8_0000 == 0
			&& (building.flags & 0x200 == 0
				|| gs.cities[city].culture_level == 1
				|| yields[City::FOOD_SURPLUS as usize] > 1)
		{
			score = 0;
		}
		if building.flags & 0x2000 != 0
			&& !City::improvement_beats(
				gs,
				city,
				building_id,
				self.best_production,
				self.best_maintenance,
				self.best_pollution,
			) {
			score = 0;
		}
		let (build_often, build_never) = (gs.cities[city].build_often, gs.cities[city].build_never);
		if build_often != 0
			&& game_entry(
				gs.game.building_governor_flags_often.as_deref(),
				building_id,
			) as u32
				& build_often
				!= 0
		{
			score = if self.owner(gs).city_count > 2 {
				score + score
			} else {
				(score * 5) / 4
			};
		}
		if build_never != 0 {
			let m = game_entry(gs.game.building_governor_flags.as_deref(), building_id) as u32;
			if build_never & m == m {
				score = i32::MIN;
			}
		}
		if building.flags & 0x4000_0000 != 0 {
			let unit = building.unit_produced;
			if unit != -1 {
				let every = if building.unit_frequency > 1 {
					building.unit_frequency
				} else {
					1
				};
				let worth = City::base_build_value_for_unit(gs, city, unit);
				let mut has = true;
				let mut k = 0;
				while k < 2 && has {
					let res = building.required_resources[k];
					if res != -1 && !City::has_resource(gs, city, res) {
						has = false;
					}
					k += 1;
				}
				score += checked_div(
					if has { worth * 8 } else { worth },
					every,
					"City::ai_base_build",
				);
			}
		}
		Some(score)
	}

	/// The worth of a unit type it can build (0x00432ac0 to 0x00435730): for
	/// each strategy of the type of which it wants units, the type's
	/// strengths against the best it can build of its kind, its moves,
	/// abilities and actions, times the want; then two draws of 0 to 8, what
	/// it lacks to build it, the defender it lacks, the settlers and telepads it
	/// has, the population it costs, the money, the governor's wishes and
	/// the city's need for flag defenders or transports; i32::MIN for one the governor forbids.
	fn unit_value(&self, gs: &mut GameState, unit_type: i32) -> i32 {
		let city = self.city;
		let own = self.own;
		let prototype = scenario::unit_type(gs, unit_type).clone();
		let has = |ability: i32| prototype.has_ability(ability);
		let action = |action_id: u32| prototype.has_action(action_id);
		let yes = |b: bool| i32::from(b);
		let strat = |k: i32| prototype.ai_strategies & bit(k) != 0;
		let acts = |m: u32| prototype.actions[1] & m != 0;
		// Its moves over the road's rate, which an ability 4 type's are not.
		let moves = |gs: &GameState| {
			let per = if has(4) {
				1
			} else {
				gs.scenario.rules.road_movement_rate
			};
			checked_div(
				prototype.max_move_points(gs, own),
				per,
				"City::ai_base_build",
			)
		};
		let road_moves = |gs: &GameState| {
			let points = prototype.max_move_points(gs, own);
			checked_div(
				points,
				gs.scenario.rules.road_movement_rate,
				"City::ai_base_build",
			)
		};
		let per = |num: i32, of: i32, best: i32| checked_div(num * of, best, "City::ai_base_build");
		let biggest = || {
			if prototype.attack > prototype.movement {
				prototype.attack
			} else {
				prototype.movement
			}
		};
		let special_action_score = |k: usize, weight: i32| {
			let mut score = 0;
			if acts(UnitPrototype::CHARM_ACTION) {
				score += prototype.bombard_strength * weight * CHARM_WEIGHTS[k];
			}
			if acts(UnitPrototype::STEALTH_ATTACK_ACTION) {
				score += (prototype.attack * STEALTH_ATTACK_WEIGHTS[k]) / STEALTH_ATTACK_DIVISOR
					* weight;
			}
			if acts(UnitPrototype::ENSLAVE_ACTION) {
				score += (prototype.attack * ENSLAVE_WEIGHTS[k]) / ENSLAVE_DIVISOR * weight;
			}
			if acts(UnitPrototype::TELEPAD_ACTION) {
				score += biggest() * weight * TELEPAD_WEIGHTS[k];
			}
			if acts(UnitPrototype::TELEPORT_ACTION) {
				score += biggest() * weight * TELEPORT_WEIGHTS[k];
			}
			score
		};
		let artillery = || i32::from(has(0x1b) || has(0x1c));
		let special = || i32::from(self.here[10] > 0 && has(6));
		let mut score = 0;
		let mut add = |term: i32, weight: i32| score += term * weight;
		let wanted = &self.wanted;

		if (strat(0) || acts(UnitPrototype::TELEPAD_ACTION)) && wanted[0] > 0 {
			let w = wanted[0];
			add(
				per(prototype.defence, 3, self.best_land_defence)
					+ per(prototype.attack, 7, self.best_land_attack),
				w,
			);
			add(moves(gs), w);
			add(prototype.operational_range / 3 + 1, w);
			add(yes(prototype.zone_of_control != 0), w);
			add(yes(has(5)), w);
			let sp = special();
			add((if has(7) { 9 } else { 0 }) + sp + 2, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 3 } else { 0 }, w);
			let air_transport_bonus = i32::from(
				self.count_flag(gs, 0x4_0000) > 0
					&& (action(UnitPrototype::AIRLIFT_ACTION)
						|| action(UnitPrototype::AIRDROP_ACTION)),
			);
			add(prototype.hit_point_bonus + air_transport_bonus + 1, w);
			add(special_action_score(0, w), 1);
		}
		if (strat(1) || acts(UnitPrototype::TELEPAD_ACTION)) && wanted[1] > 0 {
			let w = wanted[1];
			add(
				per(prototype.defence, 7, self.best_land_defence)
					+ per(prototype.attack, 3, self.best_land_attack),
				w,
			);
			add(moves(gs) + 2, w);
			add(yes(prototype.zone_of_control != 0), w);
			add(yes(has(5)), w);
			let sp = special();
			add((if has(7) { 9 } else { 0 }) + sp + 2, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 3 } else { 0 }, w);
			let air_transport_bonus = i32::from(
				self.count_flag(gs, 0x4_0000) > 0 && action(UnitPrototype::AIRLIFT_ACTION),
			);
			add(prototype.hit_point_bonus + air_transport_bonus + 1, w);
			add(special_action_score(1, w), 1);
		}
		if strat(2) && wanted[2] > 0 {
			let w = wanted[2];
			add(
				per(prototype.bombard_strength, 7, self.best_land_bombard)
					+ per(prototype.defence, 3, self.best_land_defence),
				w,
			);
			add(moves(gs), w);
			add(prototype.bombard_range, w);
			add(prototype.rate_of_fire, w);
			add(yes(prototype.zone_of_control != 0), w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			let a = artillery();
			add(prototype.hit_point_bonus + a, w);
			add(special_action_score(2, w), 1);
		}
		if strat(3) && wanted[3] > 0 {
			let w = wanted[3];
			add(
				per(prototype.defence, 7, self.best_land_defence)
					+ per(prototype.attack, 3, self.best_land_attack),
				w,
			);
			add(moves(gs) + 2, w);
			add(yes(prototype.zone_of_control != 0), w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 13 } else { 4 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			add(prototype.hit_point_bonus, w);
			add(special_action_score(3, w), 1);
		}
		if strat(4) && wanted[4] > 0 {
			let w = wanted[4];
			add(10, w);
			add(moves(gs) + 3, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			add(special_action_score(4, w), 1);
		}
		if strat(5) && wanted[5] > 0 {
			let w = wanted[5];
			add(
				per(prototype.bombard_strength, 8, self.best_land_bombard)
					+ per(prototype.defence, 2, self.best_land_defence),
				w,
			);
			add(moves(gs), w);
			add(prototype.bombard_range, w);
			add(prototype.rate_of_fire + 1, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			add(prototype.hit_point_bonus, w);
		}
		if strat(6) && wanted[6] > 0 {
			let w = wanted[6];
			add(
				per(prototype.bombard_strength, 7, self.best_air_bombard)
					+ per(prototype.defence, 3, self.best_air_defence),
				w,
			);
			add(road_moves(gs), w);
			add(prototype.operational_range, w);
			add(prototype.rate_of_fire + 1, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(yes(has(0x11)), w);
			add(yes(has(0x15)), w);
			add(if has(0x16) { 4 } else { 1 }, w);
			add(yes(action(UnitPrototype::PRECISION_STRIKE_MISSION)), w);
			let a = artillery();
			add(prototype.hit_point_bonus + a, w);
		}
		if strat(7) && wanted[7] > 0 {
			let w = wanted[7];
			add(
				per(prototype.defence, 2, self.best_air_defence)
					+ per(prototype.attack, 7, self.best_air_attack)
					+ per(prototype.bombard_strength, 1, self.best_air_bombard),
				w,
			);
			add(road_moves(gs), w);
			add(prototype.operational_range, w);
			add(prototype.rate_of_fire + 1, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(yes(has(0x11)), w);
			add(yes(has(0x15)), w);
			add(if has(0x16) { 5 } else { 2 }, w);
			let a = artillery();
			add(prototype.hit_point_bonus + a, w);
		}
		if strat(8) && wanted[8] > 0 {
			let w = wanted[8];
			add(
				per(prototype.bombard_strength, 3, self.best_sea_bombard)
					+ per(prototype.defence, 3, self.best_sea_defence)
					+ per(prototype.attack, 4, self.best_sea_attack),
				w,
			);
			add(road_moves(gs), w);
			add(prototype.bombard_range, w);
			add(prototype.rate_of_fire, w);
			add(yes(prototype.zone_of_control != 0), w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 9 } else { 0 }, w);
			add(i32::from(!has(0xb)), w);
			add(i32::from(!has(0xc)), w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			let a = artillery();
			add(prototype.hit_point_bonus + a, w);
			if acts(UnitPrototype::ENSLAVE_ACTION) {
				add((prototype.attack * ENSLAVE_WEIGHTS[0]) / ENSLAVE_DIVISOR, w);
			}
		}
		if strat(9) && wanted[9] > 0 {
			let w = wanted[9];
			add(per(prototype.defence, 10, self.best_air_defence), w);
			add(road_moves(gs), w);
			add(prototype.operational_range + 2, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 12 } else { 3 }, w);
			add(yes(has(0x15)), w);
			add(if has(0x16) { 5 } else { 2 }, w);
			add(prototype.hit_point_bonus, w);
		}
		// Transports and carriers also get credit for Enslave.
		let ship = |add: &mut dyn FnMut(i32, i32), k: usize, include_enslave: bool| {
			let w = wanted[k];
			add(
				per(prototype.defence, 7, self.best_sea_defence)
					+ per(prototype.attack, 2, self.best_sea_attack)
					+ per(prototype.bombard_strength, 1, self.best_sea_bombard),
				w,
			);
			add(road_moves(gs), w);
			add(prototype.bombard_range, w);
			add(prototype.rate_of_fire, w);
			add(yes(prototype.zone_of_control != 0), w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 9 } else { 0 }, w);
			add(i32::from(!has(0xb)), w);
			add(if has(0xc) { 2 } else { 3 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			let a = artillery();
			add(prototype.hit_point_bonus + a, w);
			if acts(UnitPrototype::ENSLAVE_ACTION) && include_enslave {
				add((prototype.attack * ENSLAVE_WEIGHTS[0]) / ENSLAVE_DIVISOR, w);
			}
		};
		if strat(10) && wanted[10] > 0 {
			ship(&mut add, 10, true);
		}
		if strat(11) && wanted[11] > 0 {
			ship(&mut add, 11, true);
		}
		// Workers and settlers also get credit for teleportation.
		let support = |add: &mut dyn FnMut(i32, i32), k: usize, include_teleportation: bool| {
			let w = wanted[k];
			add(10, w);
			add(moves(gs) + 3, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 13 } else { 4 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
			if !include_teleportation {
				return;
			}
			if acts(UnitPrototype::TELEPAD_ACTION) {
				add(biggest() * TELEPAD_WEIGHTS[k], w);
			}
			if acts(UnitPrototype::TELEPORT_ACTION) {
				add(biggest() * TELEPORT_WEIGHTS[k], w);
			}
		};
		if strat(12) && wanted[12] > 0 {
			support(&mut add, 12, true);
		}
		if strat(13) && wanted[13] > 0 {
			support(&mut add, 13, true);
		}
		if strat(14) && wanted[14] > 0 {
			support(&mut add, 14, false);
		}
		if strat(15) && wanted[15] > 0 {
			let w = wanted[15];
			add(10, w);
			add(moves(gs), w);
			add(prototype.bombard_range + 2, w);
			add(if has(5) { 2 } else { 1 }, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
		}
		if strat(16) && wanted[16] > 0 {
			let w = wanted[16];
			add(10, w);
			add(moves(gs) + 0x16e, w);
			add(if has(7) { 11 } else { 2 }, w);
			add(if has(0x11) { 2 } else { 1 }, w);
			add(if has(0x16) { 5 } else { 2 }, w);
		}
		if strat(17) && wanted[17] > 0 {
			ship(&mut add, 17, false);
		}
		if strat(18) && wanted[18] > 0 {
			support(&mut add, 18, false);
		}
		if strat(19) && wanted[19] > 0 {
			support(&mut add, 19, false);
		}

		if score > 0 {
			let first = gs.game.random.draw(9) & 0xffff;
			let second = gs.game.random.draw(9) & 0xffff;
			score = second + score + first + 1;
		} else {
			score = 0;
		}
		let owner = self.owner as i32;
		if player_is_human(gs, self.owner(gs).id) && !is_multiplayer(gs) {
			score += checked_div(
				type_count(self.owner(gs).unit_weights.as_deref(), unit_type),
				self.owner(gs).city_count * 2,
				"City::ai_base_build",
			);
		}
		{
			let left = |gs: &mut GameState| {
				let l = Leader::unit_cost(gs, owner, unit_type, false) - gs.cities[city].shields;
				if l < 0 {
					0
				} else {
					Leader::unit_cost(gs, owner, unit_type, false) - gs.cities[city].shields
				}
			};
			let net = |gs: &GameState| {
				let n = gs.cities[city].yields[City::SHIELDS_NET as usize];
				if n < 1 { 1 } else { n }
			};
			let turns = left(gs) / (net(gs) * 2);
			if score - turns < 0 {
				score = 0;
			} else {
				score += left(gs) / -(net(gs) * 2);
			}
		}
		let city_count = self.owner(gs).city_count;
		let rich = self.contacts > 0 && city_count > 2;
		if unit_type == self.best_defender_type {
			if self.here[1] == 0 {
				score = if rich { score * 4 } else { score + score };
			} else if self.here[1] == 1 {
				if rich {
					let city_data = &gs.cities[city];
					score = if city_data.id == gs.players[city_data.owner as usize].capital {
						score * 3
					} else {
						score + score
					};
				} else {
					score = (score * 3) / 2;
				}
			} else if self.defenders_short == self.defenders_wanted {
				score = if rich {
					(score * 3) / 2
				} else {
					(score * 5) / 4
				};
			}
		}
		if strat(13) && gs.game.flags & 0x400 == 0 && self.site {
			let settlers = city_count + self.all[13];
			if settlers <= i32::from(city_count > 1) + 2 || self.here[1] > 0 {
				score = score + score;
			}
		}
		if acts(UnitPrototype::TELEPAD_ACTION) {
			let ratio = f64::from(self.teleporters_plus_one)
				/ (f64::from(self.telepads_plus_one) * f64::from(FLOAT_16));
			let scale = ratio + f64::from(FLOAT_1_B) * f64::from(base_literals::FLOAT_HALF);
			score = ftol(scale * f64::from(score));
		}
		if self.owner(gs).golden_age_end == -1
			&& city_count > 2
			&& (self.here[1] > 1 || strat(1))
			&& has(0xf)
			&& type_count(self.owner(gs).unit_type_counts.as_deref(), unit_type)
				< (city_count + 1) / 2
		{
			score = (score * 5) / 4;
		}
		let city_data = &gs.cities[city];
		let (size, culture_level, food_surplus) = (
			city_data.population.size,
			city_data.culture_level,
			city_data.yields[City::FOOD_SURPLUS as usize],
		);
		if size <= prototype.population_cost {
			let needed = if self.count_flag(gs, 0x200) > 0 || culture_level == 1 {
				1
			} else {
				2
			};
			if food_surplus < needed {
				score = 0;
			} else if size < prototype.population_cost {
				score = (score * 3) / 4;
			} else {
				score = (score * 7) / 8;
			}
		}
		if !strat(0) && !strat(1) && !strat(13) && self.income < 0 && self.spare_support == 0 {
			let researching = self.researching(gs);
			if researching {
				score = 0;
			}
		}
		let (build_often, build_never) = (gs.cities[city].build_often, gs.cities[city].build_never);
		if build_often != 0
			&& game_entry(gs.game.unit_governor_flags_often.as_deref(), unit_type) as u32
				& build_often
				!= 0
		{
			score = if city_count > 2 {
				score + score
			} else {
				(score * 5) / 4
			};
		}
		if build_never != 0 {
			let m = game_entry(gs.game.unit_governor_flags.as_deref(), unit_type) as u32;
			if build_never & m == m {
				score = i32::MIN;
			}
		}
		if self.needs_flag_units {
			let asked = if prototype.unit_class != 0 {
				self.needs_flag_transports
			} else {
				self.needs_flag_defenders
			};
			if asked != 0 && City::ai_good_for_treasure_watch(gs, None, unit_type) {
				score = ftol(f64::from(score) * f64::from(FLOAT_4_B));
			}
		}
		score
	}
}

impl City {
	/// The city's next build (CityAI::AI_baseBuild),
	/// into `out`: the improvement or unit type of the highest worth, the
	/// last of equal ones, by Choice. `out`'s type is 0 where it can build
	/// nothing.
	pub fn ai_base_build(cx: &mut Cx<'_>, city: CityRef, out: &mut CityOrder) {
		Self::choose_order(cx, city, out, &mut ProductionSurvey::default());
	}

	fn choose_order(
		cx: &mut Cx<'_>,
		city: CityRef,
		out: &mut CityOrder,
		survey: &mut ProductionSurvey,
	) {
		let mut choice = Choice::new(cx.gs, city);
		choice.count(cx, survey);
		choice.want(cx);
		let gs = &mut *cx.gs;
		out.r#type = City::NOTHING;
		let mut best = i32::MIN;
		for building_id in 0..gs.scenario.building_count {
			if City::can_build_improvement(gs, city, building_id, true)
				&& let Some(v) = choice.improvement_value(gs, building_id)
				&& v >= best
			{
				best = v;
				out.r#type = City::IMPROVEMENT;
				out.id = building_id;
			}
		}
		for unit_type in 0..gs.scenario.unit_type_count {
			if City::can_build_unit(gs, city, unit_type, true, false) {
				let v = choice.unit_value(gs, unit_type);
				if v >= best {
					best = v;
					out.r#type = City::UNIT;
					out.id = unit_type;
				}
			}
		}
	}

	/// The cheapest unit for its owner that the city can build (as the AI's
	/// choice asks, those it may upgrade too), of the defenders (strategy
	/// bit 1) and, cheaper still, of the attackers (bit 0), into `out`,
	/// which takes no order without one.
	pub fn ai_base_build_cheapest_defender(gs: &mut GameState, city: CityRef, out: &mut CityOrder) {
		out.r#type = City::NOTHING;
		let mut cheapest = 99999;
		for s in [1, 0] {
			for unit_type in 0..gs.scenario.unit_type_count {
				if City::can_build_unit(gs, city, unit_type, true, false)
					&& strategy(gs, unit_type, s)
				{
					let owner = i32::from(gs.cities[city].owner);
					let cost = Leader::unit_cost(gs, owner, unit_type, false);
					if cost < cheapest {
						cheapest = cost;
						out.r#type = City::UNIT;
						out.id = unit_type;
					}
				}
			}
		}
	}

	/// The luxuries it has (at most 11), and with an improvement that makes
	/// them make more faces happy (one whose obsolete_by tech its owner
	/// lacks), or by `marketplace`, the faces they make there.
	pub fn luxury_faces(gs: &mut GameState, city: CityRef, marketplace: bool) -> i32 {
		let mut luxuries = 0;
		for i in 0..gs.scenario.resource_count {
			if !City::has_resource(gs, city, i) {
				continue;
			}
			if scenario::resource(gs, i).is_luxury() && luxuries < 11 {
				luxuries += 1;
			}
		}
		let mut markets = 0;
		for building_id in 0..gs.scenario.building_count {
			if !City::has_improvement(gs, city, building_id, true) {
				continue;
			}
			let tech = scenario::building(gs, building_id).obsolete_by;
			if tech >= 0 && Leader::has_tech(gs, i32::from(gs.cities[city].owner), tech) {
				continue;
			}
			if scenario::building(gs, building_id).flags & Building::INCREASES_LUXURY_TRADE != 0 {
				markets += 1;
			}
		}
		if markets <= 0 && !marketplace {
			return luxuries;
		}
		base_literals::MARKETPLACE_LUXURY_FACES[luxuries as usize]
	}

	/// The defenders the city lacks (slot 0x5c's want less those on its tile
	/// of the type's kind, strategy 1 for one of it, else 0, as strong as
	/// the type's defence), or 0; -1 for any type. The walk of its tile's
	/// units keeps its `next` in the argument's slot, as the original's
	/// does.
	pub fn defenders_short(gs: &mut GameState, city: CityRef, r#type: i32) -> i32 {
		let mut type_slot_storage = r#type;
		let kind = i32::from(r#type != -1 && strategy(gs, r#type, 1));
		let (x, y) = city_xy(gs, city);
		let mut n = 0;
		let map = &gs.scenario.map;
		if x >= 0 && x < map.width && y >= 0 && y < map.height {
			let mut walk = crate::state::units::Stack {
				next: &mut type_slot_storage,
			};
			let mut id = walk.first(gs, tile_at(gs, x, y));
			while id != -1 {
				if let Some(unit) = find_unit(gs, id)
					&& scenario::unit_type(gs, gs.units[unit].r#type).ai_strategies & bit(kind) != 0
					&& (r#type == -1
						|| scenario::unit_type(gs, r#type).defence
							<= Unit::defence_strength(gs, unit))
				{
					n += 1;
				}
				id = walk.after(gs);
			}
		}
		if City::ai_min_defenders(gs, city) - n < 0 {
			return 0;
		}
		City::ai_min_defenders(gs, city) - n
	}

	/// What a unit type is worth to the city (0x0042c030): its strengths and
	/// abilities, and its cost against the owner's treasury (on the x87).
	pub fn base_build_value_for_unit(gs: &mut GameState, city: CityRef, r#type: i32) -> i32 {
		let prototype = scenario::unit_type(gs, r#type);
		let attack = prototype.attack;
		let defence = prototype.defence;
		let mut moves = prototype.movement;
		if prototype.has_ability(4) {
			moves *= 3;
		}
		let range = prototype.operational_range;
		let zone = prototype.zone_of_control;
		let radar = prototype.has_ability(UnitPrototype::RADAR as i32);
		let invisible = prototype.has_ability(UnitPrototype::INVISIBLE as i32);
		let hidden_nationality = prototype.has_ability(UnitPrototype::HIDDEN_NATIONALITY as i32);
		let detects_invisible = prototype.has_ability(UnitPrototype::DETECTS_INVISIBLE as i32);
		let acts = prototype.actions[1];
		let s = prototype.ai_strategies;
		let mut v =
			range / 3 + i32::from(radar) + i32::from(zone != 0) + (moves + attack + defence) * 5;
		v = v
			+ (if invisible { 9 } else { 0 })
			+ i32::from(hidden_nationality)
			+ (if detects_invisible { 3 } else { 0 });
		v += if acts & UnitPrototype::TELEPAD_ACTION != 0 {
			2
		} else {
			0
		};
		v += (((s >> 13) & 1) as i32 + ((s >> 12) & 1) as i32) * 4;
		v =
			v + (if acts & UnitPrototype::ENSLAVE_ACTION != 0 {
				4
			} else {
				0
			}) + (if acts & UnitPrototype::STEALTH_ATTACK_ACTION != 0 {
				4
			} else {
				0
			}) + (if acts & UnitPrototype::CHARM_ACTION != 0 {
				2
			} else {
				0
			}) + (if acts & UnitPrototype::TELEPORT_ACTION != 0 {
				2
			} else {
				0
			});
		v += prototype.hit_point_bonus;
		let cost = prototype.shield_cost / 10;
		let owner = &gs.players[gs.cities[city].owner as usize];
		let mut gold = owner.gold_rest + owner.gold_key;
		if gold < 1 {
			gold = 1;
		}
		let ratio = f64::from(cost) / f64::from(gold);
		if ratio >= f64::from(base_literals::FLOAT_1) {
			return cost * 10 + v;
		}
		if ratio < f64::from(FLOAT_0_3_B) {
			cost + v
		} else {
			cost * 5 + v
		}
	}

	/// The AI's choice of the city's production, its slot 0x58: its queue
	/// cleared, the unit it builds kept where the screen's player has chosen
	/// to repeat it (in a network game, from the owner's received
	/// preference) and the governor lets it, the cheapest defender where
	/// `ask` and no unit of filter 6 defends it (or one does a young city of
	/// a small peaceful empire) and the governor does not forbid it, else
	/// ai_base_build's.
	pub fn ai_base_reset(cx: &mut Cx<'_>, city: CityRef, ask: bool) {
		Self::reset_order(cx, city, ask, &mut ProductionSurvey::default());
	}

	pub(crate) fn choose_scenario_orders(cx: &mut Cx<'_>) {
		let mut survey = ProductionSurvey::default();
		for i in 0..=cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, i) {
				Self::reset_order(cx, city, true, &mut survey);
			}
		}
	}

	fn reset_order(cx: &mut Cx<'_>, city: CityRef, ask: bool, survey: &mut ProductionSurvey) {
		let mut chosen = CityOrder::default();
		let CityOrder {
			r#type: was_type,
			id: was_id,
		} = cx.gs.cities[city].order;
		let unit = if was_type == 2 { was_id } else { -1 };
		City::set_production(cx, city, 0, -1, 0);
		let city_data = &mut cx.gs.cities[city];
		city_data.queue_count = clamp_int(0, 0, 9);
		for order in &mut city_data.queue {
			order.r#type = 0;
			order.id = -1;
		}
		let (x, y) = city_xy(cx.gs, city);
		let defenders = count_units_at(cx.gs, x, y, 6, -1, 0, -1);
		let keep = |gs: &mut GameState, chosen: &mut CityOrder| {
			if unit == -1 || !City::can_build_unit(gs, city, unit, true, false) {
				return false;
			}
			chosen.r#type = City::UNIT;
			chosen.id = unit;
			true
		};
		let cheapest = |gs: &mut GameState, chosen: &mut CityOrder| {
			let city_data = &gs.cities[city];
			if !ask || city_data.build_never & 3 != 0 {
				return false;
			}
			if defenders != 0 {
				let owner = i32::from(city_data.owner);
				if defenders != 1
					|| gs.players[owner as usize].city_count >= 3
					|| city_data.population.size != 1
					|| city_data.food != 0
					|| city_data.yields[City::SHIELDS_NET as usize] <= 1
					|| Leader::num_civs_at_war_with(gs, owner, true) != 0
				{
					return false;
				}
			}
			City::ai_base_build_cheapest_defender(gs, city, chosen);
			true
		};
		let owner = i32::from(cx.gs.cities[city].owner);
		let networked =
			is_multiplayer(cx.gs) && player_is_human(cx.gs, cx.gs.players[owner as usize].id);
		let governs =
			cx.gs.cities[city].governor & City::MANAGE_PRODUCTION == City::MANAGE_PRODUCTION;
		let done = if !networked {
			(owner == cx.ui.screen_player()
				&& !governs
				&& cx.gs.game.preferences & Game::REPEAT_UNIT_PRODUCTION != 0
				&& keep(cx.gs, &mut chosen))
				|| cheapest(cx.gs, &mut chosen)
		} else {
			(cx.gs.players[owner as usize].repeat_unit_production != 0
				&& !governs
				&& keep(cx.gs, &mut chosen))
				|| cheapest(cx.gs, &mut chosen)
		};
		if !done {
			City::choose_order(cx, city, &mut chosen, survey);
		}
		City::set_production(cx, city, chosen.r#type, chosen.id, 0);
	}

	/// The defenders it wants, its slot 0x5c: 2 to 4 by its size's level,
	/// one more for each wonder it has that its owner's government and techs
	/// let work, half as many again in a capital of three cities or more,
	/// the foreign tiles of its area where it has culture_level above 1, and
	/// by the game's rules (flags 0x400, 0x800, 0x1000, 0x2000, 0x24000) with
	/// units of filters 0x12 and 0x13 there.
	pub fn ai_min_defenders(gs: &mut GameState, city: CityRef) -> i32 {
		let size = gs.cities[city].population.size;
		let max_size = gs.scenario.rules.city_level_max_size;
		let level = if size > max_size[1] {
			2
		} else {
			i32::from(size > max_size[0])
		};
		let mut n = level + 2;
		let own = i32::from(gs.cities[city].owner);
		for building_id in 0..gs.scenario.building_count {
			let building = scenario::building(gs, building_id);
			if building.characteristics & 4 != 4
				|| !City::has_improvement(gs, city, building_id, false)
			{
				continue;
			}
			let leader = &gs.players[own as usize];
			if building.required_government != -1
				&& building.required_government != leader.government
			{
				continue;
			}
			if building.obsolete_by != -1 && Leader::has_tech(gs, own, building.obsolete_by) {
				continue;
			}
			n += 1;
		}
		let owner = &gs.players[own as usize];
		if gs.cities[city].id == owner.capital && owner.city_count >= 3 {
			n = (n * 3) / 2;
		}
		let (city_x, city_y) = city_xy(gs, city);
		if gs.cities[city].culture_level > 1 {
			let mut foreign = 0;
			let map = &gs.scenario.map;
			for k in 1..21 {
				let (dx, dy) = neighbor_offset(k);
				let x = map.wrap_x(city_x + dx);
				let y = map.wrap_y(city_y + dy);
				if x < 0 || x >= map.width || y < 0 || y >= map.height {
					continue;
				}
				let t = gs.tiles[tile_at(gs, x, y)].territory();
				if t != gs.cities[city].owner && t != 0 {
					foreign += 1;
				}
			}
			if n <= foreign {
				n = foreign;
			}
		}
		let rules = gs.game.flags;
		if rules & 0x400 != 0 {
			n *= 2;
		}
		let at = |filter: u32| count_units_at(gs, city_x, city_y, filter, -1, -1, -1);
		if rules & 0x800 != 0 {
			if at(0x12) > 0 {
				n *= 2;
			}
		} else if rules & 0x1000 != 0 {
			n = ((at(0x12) + 2) * n) / 2;
		}
		if rules & 0x2000 != 0 && gs.tiles[tile_at(gs, city_x, city_y)].has_victory_location() {
			n *= 2;
		}
		if rules & 0x2_4000 != 0 && count_units_at(gs, city_x, city_y, 0x13, -1, -1, -1) > 0 {
			return n * 2;
		}
		n
	}

	/// Its slot 0x50: the costliest improvement or unit type it can build
	/// (of improvements, none of flag 1, small wonder flag 0x20 or, in the
	/// capital, flag 0x100), the last of equal ones. With none, the order's
	/// type and id are both 0 (the original leaves the id local unset).
	pub fn ai_base_change_longest(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		let mut best = 0;
		let mut r#type = 0;
		let mut id = 0;
		let city_owner = i32::from(gs.cities[city].owner);
		for building_id in 0..gs.scenario.building_count {
			if City::can_build_improvement(gs, city, building_id, true) {
				let building = scenario::building(gs, building_id);
				let capital = gs.cities[city].id == gs.players[city_owner as usize].capital;
				if building.flags & 1 == 0
					&& building.small_wonder_flags & 0x20 == 0
					&& !(capital && building.flags & 0x100 != 0)
				{
					let cost = Leader::improvement_cost(gs, city_owner, building_id, false);
					if best <= cost {
						best = cost;
						r#type = City::IMPROVEMENT;
						id = building_id;
					}
				}
			}
		}
		for unit_type in 0..gs.scenario.unit_type_count {
			if City::can_build_unit(gs, city, unit_type, true, false) {
				let cost = Leader::unit_cost(gs, city_owner, unit_type, false);
				if best <= cost {
					best = cost;
					r#type = City::UNIT;
					id = unit_type;
				}
			}
		}
		City::set_production(cx, city, r#type, id, 0);
	}

	/// The cheapest unit type of the best of a kind it can build (-1 for
	/// none): its slot 0x1c, of strategy 0 by attack.
	pub fn ai_best_offensive_land_unit(gs: &mut GameState, city: CityRef) -> i32 {
		let count = gs.scenario.unit_type_count;
		let mut most = 0;
		for unit_type in 0..count {
			if City::can_build_unit(gs, city, unit_type, true, false)
				&& strategy(gs, unit_type, 0)
				&& scenario::unit_type(gs, unit_type).attack > most
			{
				most = scenario::unit_type(gs, unit_type).attack;
			}
		}
		let mut cheapest = i32::MAX;
		let mut best = -1;
		for unit_type in 0..count {
			if !City::can_build_unit(gs, city, unit_type, true, false)
				|| !strategy(gs, unit_type, 0)
				|| scenario::unit_type(gs, unit_type).attack != most
			{
				continue;
			}
			let cost = Leader::unit_cost(gs, i32::from(gs.cities[city].owner), unit_type, false);
			if cost < cheapest {
				cheapest = cost;
				best = unit_type;
			}
		}
		best
	}

	/// Its slot 0x20: of draftable ones for `draftable` (of any strategy for
	/// a person's), else of strategy 1 or, with `offence`, strategy 0 too,
	/// by defence, a defender winning a tie of cost with `offence`.
	pub fn ai_best_defensive_land_unit(
		gs: &mut GameState,
		city: CityRef,
		draftable: bool,
		offence: bool,
	) -> i32 {
		let fits = |gs: &mut GameState, unit_type: i32| {
			if draftable
				&& !scenario::unit_type(gs, unit_type).has_ability(UnitPrototype::DRAFTABLE as i32)
			{
				return false;
			}
			if !City::can_build_unit(gs, city, unit_type, true, false) {
				return false;
			}
			let owner = gs.cities[city].owner as usize;
			if draftable && player_is_human(gs, gs.players[owner].id) {
				return true;
			}
			strategy(gs, unit_type, 1) || (offence && strategy(gs, unit_type, 0))
		};
		let count = gs.scenario.unit_type_count;
		let mut most = 0;
		for unit_type in 0..count {
			if fits(gs, unit_type) && scenario::unit_type(gs, unit_type).defence > most {
				most = scenario::unit_type(gs, unit_type).defence;
			}
		}
		let mut cheapest = i32::MAX;
		let mut best = -1;
		for unit_type in 0..count {
			if !fits(gs, unit_type) || scenario::unit_type(gs, unit_type).defence != most {
				continue;
			}
			let cost = Leader::unit_cost(gs, i32::from(gs.cities[city].owner), unit_type, false);
			if cost < cheapest || (offence && cost == cheapest && strategy(gs, unit_type, 1)) {
				cheapest = cost;
				best = unit_type;
			}
		}
		best
	}

	/// Its slot 0x24: of strategy 8 by attack and defence.
	pub fn ai_best_naval_power_unit(gs: &mut GameState, city: CityRef) -> i32 {
		let count = gs.scenario.unit_type_count;
		let power = |gs: &GameState, unit_type: i32| {
			scenario::unit_type(gs, unit_type).defence + scenario::unit_type(gs, unit_type).attack
		};
		let mut most = 0;
		for unit_type in 0..count {
			if City::can_build_unit(gs, city, unit_type, true, false)
				&& strategy(gs, unit_type, 8)
				&& most < power(gs, unit_type)
			{
				most = power(gs, unit_type);
			}
		}
		let mut cheapest = i32::MAX;
		let mut best = -1;
		for unit_type in 0..count {
			if !City::can_build_unit(gs, city, unit_type, true, false)
				|| !strategy(gs, unit_type, 8)
				|| power(gs, unit_type) != most
			{
				continue;
			}
			let cost = Leader::unit_cost(gs, i32::from(gs.cities[city].owner), unit_type, false);
			if cost < cheapest {
				cheapest = cost;
				best = unit_type;
			}
		}
		best
	}
}

/// In a network game a person's units count only when every unit
/// in their stack can defend. Otherwise only the escort flag matters.
fn unprotected(gs: &mut GameState, unit: UnitRef, id: i32) -> bool {
	if is_multiplayer(gs) && player_is_human(gs, id) {
		let defenders = count_units_in_stack(gs, Some(unit), 6, -1, -1, -1);
		let units = count_units_in_stack(gs, Some(unit), 0, -1, -1, -1);
		units <= defenders
	} else {
		!gs.units[unit].has_protectors()
	}
}

impl Leader {
	/// The enemies' air units with a bombard strength that the player sees
	/// and that its nearest city is within their range of (0x00449db0).
	pub fn ai_num_enemy_bombing_units(gs: &mut GameState, player: i32) -> i32 {
		Self::air_threat(gs, player).count
	}

	fn air_threat(gs: &mut GameState, player: i32) -> AirThreat {
		let player_index = player as usize;
		let mut threat = AirThreat::default();
		let id = gs.players[player_index].id;
		let mut cities = None;
		let mut i = 0;
		while i <= gs.unit_list.last {
			let found = find_unit(gs, i);
			i += 1;
			let Some(unit) = found else {
				continue;
			};
			let prototype = scenario::unit_type(gs, gs.units[unit].r#type);
			if prototype.unit_class != UnitPrototype::AIR
				|| prototype.bombard_strength <= 0
				|| Leader::at_war_with_unit(gs, player, unit) == 0
			{
				continue;
			}
			if !Unit::is_visible_to(gs, unit, gs.players[player_index].id, 1) {
				continue;
			}
			let (x, y) = (gs.units[unit].x, gs.units[unit].y);
			let owned = cities.get_or_insert_with(|| cities_of(gs, id).collect::<Vec<_>>());
			let mut candidates = owned.iter().copied();
			nearest_from(gs, x, y, |_| candidates.next());
			threat.last_search = Some((gs.nearest_city_distance, gs.nearest_city_steps));
			if gs.nearest_city_steps
				<= scenario::unit_type(gs, gs.units[unit].r#type).operational_range
			{
				threat.count += 1;
			}
		}
		threat
	}

	/// The player's units of an AI strategy on the landmass, but for those
	/// that escort others; in a network game, a person's count those that
	/// escort too, and not those on a tile with more units of filter 0 than
	/// of 6.
	pub fn ai_num_unprotected_units_with_plan_on_continent(
		gs: &mut GameState,
		player: i32,
		strategy: i32,
		landmass: i32,
	) -> i32 {
		let player_index = player as usize;
		let mut n = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			let found = find_unit(gs, i);
			i += 1;
			let Some(unit) = found else {
				continue;
			};
			if gs.units[unit].owner != gs.players[player_index].id
				|| scenario::unit_type(gs, gs.units[unit].r#type).ai_strategies & bit(strategy) == 0
			{
				continue;
			}
			if !unprotected(gs, unit, gs.players[player_index].id) {
				continue;
			}
			let (x, y) = (gs.units[unit].x, gs.units[unit].y);
			if i32::from(gs.tiles[tile_at(gs, x, y)].continent()) == landmass {
				n += 1;
			}
		}
		n
	}

	/// The largest count of nuclear units owned or ordered by any one human rival.
	/// The AI divides them by the Infinite Bombard Range flag.
	pub fn ai_max_human_rival_nukes(gs: &mut GameState, player: i32, infinite_range: u32) -> i32 {
		let mut most = 0;
		for other in 1..32 {
			let r = &gs.players[other];
			let b = bit(r.id);
			if gs.game.active_players & b == 0
				|| other as i32 == gs.players[player as usize].id
				|| gs.game.human_players & b == 0
			{
				continue;
			}
			let mut n = 0;
			for unit_type in 0..gs.scenario.unit_type_count {
				let r#type = scenario::unit_type(gs, unit_type);
				if !r#type.has_ability(UnitPrototype::NUCLEAR as i32) {
					continue;
				}
				if i32::from(infinite_range as u8)
					!= i32::from(r#type.has_ability(UnitPrototype::INFINITE_BOMBARD_RANGE as i32))
				{
					continue;
				}
				n = type_count(r.unit_type_counts.as_deref(), unit_type)
					+ n
					+ type_count(r.units_ordered.as_deref(), unit_type);
			}
			if most < n {
				most = n;
			}
		}
		most
	}
}

#[cfg(test)]
mod tests {
	use civ3_engine::state::EngineState;

	use super::*;

	/// Expected `City::base_build_value_for_unit` results across treasury cost-share branches
	/// for unit types sampled from the committed saves: each row gives movement,
	/// attack, defence, operational range, zone of control, abilities,
	/// actions[1], AI strategies, hit point bonus, shield cost, owner gold_rest
	/// and gold_key, and the expected value.
	const UNIT_VALUES: [[i64; 13]; 24] = [
		[2, 3, 1, 0, 0, 33587200, 781, 1, 0, 30, 12348, -12329, 33],
		[1, 3, 3, 0, 0, 32770, 781, 2, 0, 30, 12350, -12338, 38],
		[2, 2, 1, 0, 0, 33587201, 781, 1, 0, 20, 12431, -12311, 27],
		[1, 6, 6, 0, 0, 514, 781, 1, 0, 90, 13018, -12018, 74],
		[2, 4, 4, 0, 0, 32770, 781, 1, 0, 70, 12431, -12291, 57],
		[
			5, 8, 4, 0, 0, 54526080, 65538, 131072, 0, 140, 13026, -9338, 115,
		],
		[
			4, 1, 2, 0, 0, 100667392, 258, 1024, 0, 40, 12382, -11773, 39,
		],
		[
			5, 2, 1, 0, 0, 100794368, 262144, 256, 0, 50, 12348, -12329, 50,
		],
		[2, 3, 2, 0, 0, 32770, 781, 1, 0, 40, 12349, -12339, 55],
		[4, 2, 2, 0, 0, 100696064, 258, 256, 0, 40, 12348, -12342, 60],
		[2, 4, 3, 0, 0, 32768, 781, 1, 1, 70, 12366, -12343, 81],
		[2, 1, 6, 0, 0, 0, 517, 2, 0, 100, 12358, -12345, 95],
		[1, 0, 2, 6, 0, 17408, 34, 512, 0, 100, 12348, -12329, 67],
		[2, 3, 2, 0, 1, 33587216, 781, 8, 0, 70, 12357, -12335, 91],
		[
			7, 1, 8, 0, 0, 1107296544, 2, 2048, 0, 180, 12353, -12328, 171,
		],
		[
			2, 12, 18, 0, 1, 33554944, 525, 2, 0, 110, 12358, -12345, 216,
		],
		[
			1, 8, 4, 9, 0, 402686976, 65537, 64, 0, 100, 12348, -12339, 172,
		],
		[1, 0, 2, 10, 0, 402654208, 1, 64, 0, 100, 19721, -19721, 118],
		[
			6, 1, 2, 0, 0, 1107296256, 2, 1024, 0, 100, 19721, -19721, 145,
		],
		[1, 12, 6, 0, 0, 33554498, 525, 1, 0, 120, 26995, -26995, 215],
		[2, 4, 2, 0, 1, 33587200, 781, 1, 0, 60, -5815, 5815, 101],
		[
			1, 0, 5, 16, 0, 404751360, 65537, 64, 0, 240, 12366, -12343, 279,
		],
		[
			6, 15, 10, 0, 0, 33554464, 272, 256, 0, 160, 12355, -12345, 316,
		],
		[2, 0, 0, 0, 0, 16, 9, 8, 0, 20, 26995, -26995, 50],
	];

	#[test]
	fn unit_values_match_expected() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let city = gs.cities.insert(City::default());
		gs.cities[city].owner = 1;
		for row in UNIT_VALUES {
			let mut t = UnitPrototype::new();
			t.movement = row[0] as i32;
			t.attack = row[1] as i32;
			t.defence = row[2] as i32;
			t.operational_range = row[3] as i32;
			t.zone_of_control = row[4] as i32;
			t.abilities = row[5] as u32;
			t.actions[1] = row[6] as u32;
			t.ai_strategies = row[7] as u32;
			t.hit_point_bonus = row[8] as i32;
			t.shield_cost = row[9] as i32;
			gs.scenario.unit_types = Some(vec![t]);
			gs.players[1].gold_rest = row[10] as i32;
			gs.players[1].gold_key = row[11] as i32;
			assert_eq!(
				City::base_build_value_for_unit(&mut gs, city, 0),
				row[12] as i32,
				"{row:?}"
			);
		}
	}
}
