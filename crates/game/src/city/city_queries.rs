//! The cities' queries, the improvements a city has and can build, its
//! resources, trade, maintenance, commerce and growth, the tiles it
//! controls, the unit types it can build, and the defence bonus of its
//! buildings and of the buildings at a place.
//!
//! The original inlines the look-ups of the owner's improvements without
//! building them, of the city list and of the tiles around a city. Where
//! the original passes the address of a local or of an argument slot
//! (neighbor_offset's offsets, the walk's next slot), it stays a local
//! here; what else it keeps in its frame and its argument slots, which its
//! `ret` pops, nothing reads.

use civ3_base::x86::{checked_div, ftol};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{Bitmap, BuildingInfo, City, CityRef, TradeBenefit};
use crate::constants::FLOAT_1_25;
use crate::game::GameDate;
use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, Tile, wrap_coord};
use crate::object_lifetimes::frame_place;
use crate::player::{Culture, Espionage, Leader};
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario, units};
use crate::unit::{Unit, UnitRef};

// The tiles a city works, neighbor_offset's first 21, and the sizes of a
// sea that is no lake.
const CITY_TILES: i32 = 21;
const LAKE_SIZE: i32 = 20;
// The commercial buildings' maintenance that a wonder pays: the flag that
// count_wonders_with_flag looks for.
const PAYS_TRADE_MAINTENANCE: u32 = Building::PAYS_TRADE_MAINTENANCE;
// The bonus a tile that one of the player's radar towers covers adds.
const RADAR_BONUS: i32 = 25;
// Technology flags for obtaining shields from sales and doubling wealth output.
const SALE_INTO_ORDER: u32 = 0x40;
const HALVES_WEALTH_COST: u32 = 0x1000;

fn city_level_max_size(gs: &GameState, level: usize) -> i32 {
	gs.scenario.rules.city_level_max_size[level]
}

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

fn granted_by_wonder(gs: &GameState, city: CityRef, building_id: i32) -> bool {
	let hash = &player(gs, u32::from(gs.cities[city].owner)).hash;
	hash.count != 0
		&& (hash.look_up(building_id, None)
			|| hash.look_up(landmass_key(gs, city, building_id), None))
}

/// The key of a building on the landmass of the city's tile.
fn landmass_key(gs: &GameState, city: CityRef, building_id: i32) -> i32 {
	let city_data = &gs.cities[city];
	let tile = crate::state::map::tile_at(gs, i32::from(city_data.x), i32::from(city_data.y));
	let landmass = i32::from(gs.tiles[tile].landmass_of());
	((landmass as u32 + 1)
		.wrapping_mul(gs.scenario.building_count as u32)
		.wrapping_add(building_id as u32)) as i32
}

/// Whether the owner knows the tech that makes a building obsolete, which
/// none below 0 does.
fn obsolete(gs: &GameState, city: CityRef, building_id: i32) -> bool {
	let tech = scenario::building(gs, building_id).obsolete_by;
	tech >= 0 && Leader::has_tech(gs, owner_of(gs, city), tech)
}

fn working_improvement(gs: &GameState, city: CityRef, building_id: i32) -> bool {
	City::has_improvement(gs, city, building_id, true) && !obsolete(gs, city, building_id)
}

/// Few buildings have a given flag. Only those need a check for ownership,
/// including improvements granted by a wonder on the city's continent.
fn improvements_with_flag(gs: &GameState, city: CityRef, flag: u32) -> impl Iterator<Item = i32> {
	(0..gs.scenario.building_count).filter(move |&b| {
		scenario::building(gs, b).flags & flag != 0 && working_improvement(gs, city, b)
	})
}

/// The first building with a flag, or -1.
fn first_with(gs: &GameState, flag: u32) -> i32 {
	for building_id in 0..gs.scenario.building_count {
		if scenario::building(gs, building_id).flags & flag != 0 {
			return building_id;
		}
	}
	-1
}

/// Whether the sea a city is on has more than 20 tiles: `sea` is the
/// landmass, or -1 for none.
fn on_large_sea(gs: &GameState, sea: i32) -> bool {
	sea != -1 && continent_tiles(gs, sea) > LAKE_SIZE
}

/// The tiles of the map's landmass `sea` (`Civ3World::continents[sea]`). A
/// landmass past the map's, a tile's from an edited save, has none, where
/// the original reads past them.
pub(crate) fn continent_tiles(gs: &GameState, sea: i32) -> i32 {
	gs.scenario
		.map
		.continents
		.as_deref()
		.and_then(|c| c.get(sea as u32 as usize))
		.map_or(0, |&c| gs.continents[c].tile_count)
}

/// Whether the city is a town: no larger than both the town's and the
/// city's largest size, which the original compares in that order.
fn larger_than_town(gs: &GameState, city: CityRef) -> bool {
	let size = gs.cities[city].population.size;
	size > city_level_max_size(gs, 1) || size > city_level_max_size(gs, 0)
}

/// What an improvement costs the city's owner.
fn improvement_cost(gs: &mut GameState, city: CityRef, building_id: i32) -> i32 {
	let owner = owner_of(gs, city);
	Leader::improvement_cost(gs, owner, building_id, false)
}

/// Whether a bombardment can destroy a building: no wonder, small wonder,
/// palace, aqueduct or hospital.
fn destructible(gs: &GameState, building_id: i32) -> bool {
	let bldg = scenario::building(gs, building_id);
	if !bldg.is_regular_improvement() {
		return false;
	}
	bldg.flags
		& (Building::CENTER_OF_EMPIRE
			| Building::ALLOWS_CITY_LEVEL_2
			| Building::ALLOWS_CITY_LEVEL_3)
		== 0
}

/// The n-th tile around the city, by neighbor_offset, wrapped as the
/// original inlines it.
fn around(gs: &GameState, n: i32, city: CityRef) -> (i32, i32) {
	let (dx, dy) = neighbor_offset(n);
	let map = &gs.scenario.map;
	let city_data = &gs.cities[city];
	let x = wrap_coord(
		i32::from(city_data.x) + dx,
		map.width,
		map.wrap_flags & Civ3World::WRAPS_X != 0,
	);
	let y = wrap_coord(
		i32::from(city_data.y) + dy,
		map.height,
		map.wrap_flags & Civ3World::WRAPS_Y != 0,
	);
	(x, y)
}

/// The science age bonus is truncated separately when either group is
/// queried on its own.
fn aged_commerce(
	gs: &mut GameState,
	city: CityRef,
	kind: TradeBenefit,
	science_age: bool,
	first: u32,
) -> i32 {
	let v = gs.cities[city].yields[first as usize + kind as usize];
	let owner = owner_of(gs, city);
	if kind != TradeBenefit::Science || !science_age || !Leader::is_age_of_science_active(gs, owner)
	{
		return v;
	}
	ftol(f64::from(v) * f64::from(FLOAT_1_25))
}

impl Bitmap {
	/// Whether bit i is set. A bit past the 256 the bits hold (a scenario
	/// of more buildings) or below 0 is clear, where the original reads the
	/// byte at i >> 3 past the bits.
	pub fn contains(&self, i: i32) -> bool {
		let Some(&byte) = self.bits.get((i >> 3) as u32 as usize) else {
			return false;
		};
		byte & (1u32 << (i & 7)) as u8 != 0
	}

	/// Its counts for `count` bits, and with `clear` its bits cleared.
	pub fn init(&mut self, count: i32, clear: bool) {
		self.bit_count = count;
		self.byte_count = (count as u32).wrapping_add(7) as i32 / 8;
		if clear {
			self.bits = [0; 32];
		}
	}

	/// Bit i set or cleared. A bit past the 256 or below 0 is neither,
	/// where the original writes the byte at i >> 3 past the bits.
	pub fn set(&mut self, i: i32, on: bool) {
		let at = (i >> 3) as u32;
		let mask = (1u32 << (i & 7)) as u8;
		let Some(byte) = self.bits.get_mut(at as i32 as u32 as usize) else {
			return;
		};
		*byte = if on { *byte | mask } else { *byte & !mask };
	}
}

impl City {
	/// Whether it has an improvement: -1, none, it has.
	pub fn has_improvement(
		gs: &GameState,
		city: CityRef,
		building_id: i32,
		include_auto: bool,
	) -> bool {
		if building_id == -1 {
			return true;
		}
		let required = scenario::building(gs, building_id).required_government;
		if required != -1 && required != player(gs, u32::from(gs.cities[city].owner)).government {
			return false;
		}
		gs.cities[city].improvements.contains(building_id)
			|| (include_auto && granted_by_wonder(gs, city, building_id))
	}

	/// Whether the improvement is obsolete for its owner.
	pub fn improvement_obsolete(gs: &mut GameState, city: CityRef, building_id: i32) -> bool {
		obsolete(gs, city, building_id)
	}

	/// Whether an improvement beats the best so far: more production (none
	/// once obsolete), then less maintenance, then less pollution.
	pub fn improvement_beats(
		gs: &mut GameState,
		city: CityRef,
		building_id: i32,
		production: i32,
		maintenance: i32,
		pollution: i32,
	) -> bool {
		let own = if City::improvement_obsolete(gs, city, building_id) {
			0
		} else {
			scenario::building(gs, building_id).production
		};
		if own != production {
			return own > production;
		}
		let building = scenario::building(gs, building_id);
		if building.maintenance != maintenance {
			return building.maintenance < maintenance;
		}
		building.pollution < pollution
	}

	/// Whether it has a resource (a GOOD record's index): the city's own where
	/// its owner has no capital or it has no trade route to it, else one the
	/// owner imports or the city's own of an owner in the game. The capital is
	/// the city list's, inlined. The count of the offers is called, and not
	/// used.
	pub fn has_resource(gs: &mut GameState, city: CityRef, r: i32) -> bool {
		if r == -1 || r >= gs.scenario.resource_count {
			return false;
		}
		let own = |gs: &GameState| gs.cities[city].resources & (1u32 << (r & 31)) != 0;
		let owner = owner_of(gs, city);
		let capital = player(gs, owner as u32).capital;
		if capital == -1 {
			return own(gs);
		}
		let at = find_city(gs, capital);
		if !gs
			.path_manager
			.are_cities_connected(gs, Some(city), at, owner)
		{
			return own(gs);
		}
		if Leader::has_resource(gs, owner, r) {
			return true;
		}
		let id = player(gs, owner as u32).id;
		if gs.game.active_players & (1u32 << (id & 31)) == 0 || !own(gs) {
			return false;
		}
		Leader::count_resource_exports(gs, owner, r);
		false
	}

	/// Whether one of its improvements that are not obsolete allows trade by
	/// air (an airport) or by water (a harbour).
	pub fn can_trade_via_air(gs: &GameState, city: CityRef) -> bool {
		working_with_flag(gs, city, Building::ALLOWS_AIR_TRADE)
	}

	pub fn can_trade_via_water(gs: &GameState, city: CityRef) -> bool {
		working_with_flag(gs, city, Building::ALLOWS_WATER_TRADE)
	}

	/// A network rebuild asks both questions of every city. Usually only
	/// two types of improvement can affect the answers.
	pub(crate) fn trade_facilities(gs: &GameState) -> impl Fn(CityRef) -> (bool, bool) + '_ {
		let types: Vec<_> = (0..gs.scenario.building_count)
			.filter(|&b| {
				scenario::building(gs, b).flags
					& (Building::ALLOWS_AIR_TRADE | Building::ALLOWS_WATER_TRADE)
					!= 0
			})
			.collect();
		move |city| {
			let mut flags = 0;
			for &b in &types {
				if working_improvement(gs, city, b) {
					flags |= scenario::building(gs, b).flags;
				}
			}
			(
				flags & Building::ALLOWS_AIR_TRADE != 0,
				flags & Building::ALLOWS_WATER_TRADE != 0,
			)
		}
	}

	/// What an improvement costs it a turn: nothing for one its owner's
	/// cities have without building it, or for a commercial one where the
	/// owner has a wonder that pays for them, else its maintenance.
	pub fn improvement_maintenance(gs: &mut GameState, city: CityRef, building_id: i32) -> i32 {
		let owner = owner_of(gs, city);
		if granted_by_wonder(gs, city, building_id) {
			return 0;
		}
		if Leader::count_wonders_with_flag(gs, owner, PAYS_TRADE_MAINTENANCE, None) > 0
			&& scenario::building(gs, building_id).characteristics & Building::COMMERCIAL != 0
		{
			return 0;
		}
		scenario::building(gs, building_id).maintenance
	}

	/// City::getCommerceBenefit sums both yields before applying the science
	/// age bonus, so two separate calculations can give a different result.
	pub fn commerce_benefit(
		gs: &mut GameState,
		city: CityRef,
		kind: TradeBenefit,
		science_age: bool,
	) -> i32 {
		let yields = &gs.cities[city].yields;
		let sum = yields[City::LUXURY as usize + kind as usize]
			+ yields[City::SPECIALIST_LUXURY as usize + kind as usize];
		let owner = owner_of(gs, city);
		if kind != TradeBenefit::Science
			|| !science_age
			|| !Leader::is_age_of_science_active(gs, owner)
		{
			return sum;
		}
		ftol(f64::from(sum) * f64::from(FLOAT_1_25))
	}

	/// Whether it works or controls the n-th tile around it (neighbor_offset's
	/// n, below 21): its own, one on the map in its owner's territory, and
	/// with `consider_enemies` none with a unit there that can attack or
	/// defend, that its owner takes for an enemy's and that is visible
	/// (is_visible_to for no player in particular, -1). The walk's next slot
	/// is n's argument slot.
	pub fn controls_tile(
		gs: &mut GameState,
		city: CityRef,
		n: i32,
		consider_enemies: bool,
	) -> bool {
		let mut n_slot = n;
		if n == 0 {
			return true;
		}
		if n >= CITY_TILES {
			return false;
		}
		let (dx, dy) = neighbor_offset(n);
		let map = &gs.scenario.map;
		let city_data = &gs.cities[city];
		let x = map.wrap_x(i32::from(city_data.x) + dx);
		let y = wrap_coord(
			i32::from(city_data.y) + dy,
			map.height,
			map.wrap_flags & Civ3World::WRAPS_Y != 0,
		);
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return false;
		}
		let owner = city_data.owner;
		let tile = crate::state::map::tile_at(gs, x, y);
		if gs.tiles[tile].territory() != owner {
			return false;
		}
		if !consider_enemies || !gs.scenario.map.in_bounds(x, y) {
			return true;
		}
		let mut slot = units::Stack { next: &mut n_slot }.first(gs, tile);
		while slot != -1 {
			if let Some(unit) = find_unit(gs, slot)
				&& (Unit::attack_strength(gs, unit) > 0 || Unit::defence_strength(gs, unit) > 0)
				&& Leader::at_war_with_unit(gs, i32::from(owner), unit) != 0
				&& Unit::is_visible_to(gs, unit, -1, 1)
			{
				return false;
			}
			slot = units::Stack { next: &mut n_slot }.after(gs);
		}
		true
	}

	/// The improvement it needs to grow past its size, or -1: from the town's
	/// largest size an aqueduct, unless it has one that is not obsolete or
	/// fresh water, from the city's a hospital, unless it has one.
	pub fn requires_improvement_to_grow(gs: &mut GameState, city: CityRef) -> i32 {
		let size = gs.cities[city].population.size;
		let (x, y) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
		if size >= city_level_max_size(gs, 0)
			&& !working_with_flag(gs, city, Building::ALLOWS_CITY_LEVEL_2)
			&& !Civ3World::on_lake_or_river(gs, x, y)
		{
			let b = first_with(gs, Building::ALLOWS_CITY_LEVEL_2);
			if b != -1 {
				return b;
			}
		}
		if gs.cities[city].population.size >= city_level_max_size(gs, 1)
			&& !working_with_flag(gs, city, Building::ALLOWS_CITY_LEVEL_3)
		{
			return first_with(gs, Building::ALLOWS_CITY_LEVEL_3);
		}
		-1
	}

	/// Whether it can build a unit type: its owner can (with `allow_kings`),
	/// with `exclude_upgradable` not one whose upgrade it can build (but a
	/// type that starts a golden age before its owner has had one), a sea
	/// unit on a sea of more than 20 tiles, with its resources, and an army
	/// with a wonder that builds them without a leader. The recursion over
	/// the upgrades passes `exclude_upgradable` as false.
	pub fn can_build_unit(
		gs: &mut GameState,
		city: CityRef,
		r#type: i32,
		exclude_upgradable: bool,
		allow_kings: bool,
	) -> bool {
		let owner = owner_of(gs, city);
		if !Leader::can_build_unit(gs, owner, r#type, allow_kings) {
			return false;
		}
		if exclude_upgradable
			&& !(scenario::unit_type(gs, r#type)
				.has_ability(UnitPrototype::STARTS_GOLDEN_AGE as i32)
				&& player(gs, owner as u32).golden_age_end == -1)
		{
			let mut up = scenario::unit_type(gs, r#type).upgrade_to;
			while up != -1 {
				if City::can_build_unit(gs, city, up, false, allow_kings) {
					return false;
				}
				up = scenario::unit_type(gs, up).upgrade_to;
			}
		}
		if scenario::unit_type(gs, r#type).unit_class == UnitPrototype::SEA {
			let (x, y) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
			if !on_large_sea(gs, Civ3World::largest_adjacent_sea(gs, x, y)) {
				return false;
			}
		}
		for i in 0..3 {
			let prototype = scenario::unit_type(gs, r#type).required_resources[i];
			if prototype != -1 && !City::has_resource(gs, city, prototype) {
				return false;
			}
		}
		!scenario::unit_type(gs, r#type).has_ability(UnitPrototype::ARMY as i32)
			|| Leader::count_wonders_with_small_flag(
				gs,
				owner,
				Building::BUILDS_ARMIES_WITHOUT_LEADER,
				Some(city),
			) != 0
	}

	/// Whether it can build an improvement: its owner can (with `strict`), one
	/// it does not have and that is not obsolete, with its resources (where
	/// flags say so on its own tiles) and the place, size and buildings it
	/// needs. Strict checks keep shields from outside the city's normal
	/// production from being transferred to a wonder.
	pub fn can_build_improvement(
		gs: &mut GameState,
		city: CityRef,
		building_id: i32,
		strict: bool,
	) -> bool {
		let owner = owner_of(gs, city);
		if !Leader::can_build_improvement(gs, owner, building_id, strict) {
			return false;
		}
		if City::has_improvement(gs, city, building_id, true) || obsolete(gs, city, building_id) {
			return false;
		}
		for i in 0..2 {
			let building = scenario::building(gs, building_id).required_resources[i];
			if building != -1 && !City::has_resource(gs, city, building) {
				return false;
			}
		}
		if scenario::building(gs, building_id).characteristics & Building::COASTAL_INSTALLATION != 0
		{
			let sea = City::largest_adjacent_sea(gs, city);
			if !on_large_sea(gs, sea) {
				return false;
			}
		}
		let bldg = scenario::building(gs, building_id);
		let (required, required_count) = (bldg.required_building, bldg.required_building_count);
		if required > -1 && required_count == 1 && !City::has_improvement(gs, city, required, true)
		{
			return false;
		}
		let city_data = &gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		let bldg = scenario::building(gs, building_id);
		let (flags, small_wonder_flags, bombard_defence) =
			(bldg.flags, bldg.small_wonder_flags, bldg.bombard_defence);
		if flags & Building::ALLOWS_CITY_LEVEL_2 != 0 && Civ3World::on_lake_or_river(gs, x, y) {
			return false;
		}
		if flags & Building::ALLOWS_CITY_LEVEL_3 != 0 && !larger_than_town(gs, city) {
			return false;
		}
		if flags & Building::MUST_BE_NEAR_RIVER != 0
			&& !Civ3World::is_river_in_radius(gs, x, y, CITY_TILES)
		{
			return false;
		}
		if flags & Building::MUST_BE_NEAR_WATER != 0
			&& !Civ3World::is_river_in_radius(gs, x, y, CITY_TILES)
			&& !Civ3World::is_lake_in_radius(gs, x, y, CITY_TILES)
		{
			return false;
		}
		if bombard_defence > 0 && larger_than_town(gs, city) {
			return false;
		}
		let city_data = &gs.cities[city];
		if strict
			&& city_data.status & City::OUTSIDE_SHIELDS != 0
			&& city_data.shields > 1
			&& !Leader::can_add_shields(gs, building_id)
			&& flags & Building::CAPITALIZATION == 0
		{
			return false;
		}
		if small_wonder_flags & Building::REDUCES_CORRUPTION != 0
			&& gs.cities[city].id == player(gs, owner as u32).capital
		{
			return false;
		}
		if flags & Building::REQUIRED_RESOURCES_IN_RADIUS != 0 {
			// The radius's offsets are locals of the frame.
			for i in 0..2 {
				let building = scenario::building(gs, building_id).required_resources[i];
				if building == -1 {
					continue;
				}
				let mut n = 0;
				loop {
					if n >= CITY_TILES {
						return false;
					}
					let (x, y) = around(gs, n, city);
					let map = &gs.scenario.map;
					n += 1;
					if x < 0 || x >= map.width || y < 0 || y >= map.height {
						continue;
					}
					let tile = crate::state::map::tile_at(gs, x, y);
					if i32::from(gs.tiles[tile].territory()) != owner {
						continue;
					}
					let seen = gs.tiles[tile].resource_visible_to(gs, owner) as u32;
					if seen as i32 == building {
						break;
					}
				}
			}
		}
		!gs.players[owner as usize]
			.hash
			.look_up(landmass_key(gs, city, building_id), None)
	}

	/// The defence bonus of its improvements: the largest of those that are
	/// not obsolete, twice that of one with a bombard_defence where the owner
	/// has a wonder that doubles them, and of those only in a town.
	pub fn building_defence_bonus(gs: &GameState, city: CityRef) -> i32 {
		let mut best = 0;
		let owner = owner_of(gs, city);
		for building_id in 0..gs.scenario.building_count {
			let building = scenario::building(gs, building_id);
			let bombard = building.bombard_defence;
			if building.defence_bonus == 0
				|| (bombard != 0 && larger_than_town(gs, city))
				|| !working_improvement(gs, city, building_id)
			{
				continue;
			}
			let doubled = bombard > 0
				&& Leader::count_wonders_with_flag(
					gs,
					owner,
					Building::DOUBLES_CITY_DEFENCES,
					None,
				) != 0;
			let bonus = if doubled {
				building.defence_bonus * 2
			} else {
				building.defence_bonus
			};
			best = best.max(bonus);
		}
		best
	}

	/// Of the improvements it has that are not obsolete for its owner: the
	/// sum of their naval power (a zone of control's against ships).
	pub fn naval_power(gs: &mut GameState, city: CityRef) -> i32 {
		let mut sum = 0i32;
		each_working(gs, city, true, |_, b| {
			sum = (sum as u32).wrapping_add(b.naval_power as u32) as i32;
			false
		});
		sum
	}

	/// An active Charm Barrier makes the city eligible for Charm bombardment.
	pub fn has_charm_barrier(gs: &GameState, city: CityRef) -> bool {
		working_with_flag(gs, city, Building::CHARM_BARRIER)
	}

	/// Whether one stops a stealth attack's choice of target in it.
	pub fn stops_stealth_attack(gs: &GameState, city: CityRef) -> bool {
		working_with_flag(gs, city, Building::STOPS_STEALTH_ATTACK)
	}

	/// Whether a unit can teleport from it: by an improvement it has, not
	/// obsolete for its owner, that the unit's type lists as a telepad
	/// (Building::unit_telepad), once a turn (City::teleports). The type's
	/// teleport action is in the special actions' word, as the telepad
	/// check's (unit_can_carry_by_telepad).
	pub fn can_teleport(gs: &GameState, city: CityRef, unit: UnitRef) -> bool {
		let prototype = scenario::unit_type(gs, gs.units[unit].r#type);
		let mut found = false;
		each_working(gs, city, true, |k, b| {
			if b.flags & Building::UNIT_TELEPAD == 0 {
				return false;
			}
			if prototype.actions[UnitPrototype::SPECIAL_ACTIONS as usize]
				& UnitPrototype::TELEPORT_ACTION
				== 0
			{
				return false;
			}
			if !prototype.building_telepads.contains(k) {
				return false;
			}
			found = gs.cities[city].teleports < 1;
			found
		});
		found
	}

	/// A teleport from it this turn; the argument is not read.
	pub fn count_teleport(gs: &mut GameState, city: CityRef) {
		gs.cities[city].teleports += 1;
	}

	/// The improvement of the most naval bombard defence that a ship's
	/// bombard destroys (-1 for none), `none_destroyed` cleared. The original
	/// walks the improvements a second time where the first finds none and it
	/// was asked whether one was destroyed, which finds none again; its flag
	/// of none destroyed is set only after a second walk that finds one, which
	/// none does.
	pub fn naval_bombard_building(
		cx: &mut Cx<'_>,
		city: CityRef,
		mut none_destroyed: Option<&mut u8>,
	) -> i32 {
		if let Some(flag) = none_destroyed.as_deref_mut() {
			*flag = 0;
		}
		let (mut best, mut chosen) = (0, 0);
		let mut pass = 0;
		loop {
			each_working(cx.gs, city, false, |k, b| {
				if b.naval_bombard_defence > best {
					best = b.naval_bombard_defence;
					chosen = k;
				}
				false
			});
			if best != 0 {
				if pass == 0 {
					City::add_or_remove_improvement(cx, city, chosen, 0, 0);
				} else if let Some(flag) = none_destroyed.as_deref_mut() {
					*flag = 1;
				}
				return chosen;
			}
			if none_destroyed.is_none() || pass == 1 {
				return -1;
			}
			pass += 1;
		}
	}

	/// A land bombard's, in a town only: the improvement of the most
	/// bombard_defence, of any (one of none beats the -1 it starts from).
	/// Where it was asked whether one was destroyed and the first walk finds
	/// none, a second takes in the improvements it gets everywhere: one found
	/// there is not destroyed, the flag set.
	pub fn bombard_building(
		cx: &mut Cx<'_>,
		city: CityRef,
		mut none_destroyed: Option<&mut u8>,
	) -> i32 {
		if let Some(flag) = none_destroyed.as_deref_mut() {
			*flag = 0;
		}
		let (mut best, mut chosen) = (-1, -1);
		let mut pass = 0;
		loop {
			let size = cx.gs.cities[city].population.size;
			let rules = &cx.gs.scenario.rules;
			if size <= rules.city_level_max_size[1] && size <= rules.city_level_max_size[0] {
				each_working(cx.gs, city, pass != 0, |k, b| {
					if b.bombard_defence > best {
						best = b.bombard_defence;
						chosen = k;
					}
					false
				});
			}
			if best != -1 {
				if pass == 0 {
					City::add_or_remove_improvement(cx, city, chosen, 0, 0);
				} else if let Some(flag) = none_destroyed.as_deref_mut() {
					*flag = 1;
				}
				return chosen;
			}
			if none_destroyed.is_none() || pass == 1 {
				return chosen;
			}
			pass += 1;
		}
	}

	/// The type that one of `type` upgrades to in the city: the first along
	/// its upgrade_to chain that the city can build, or -1; of that one's
	/// base type (or itself), the type of the same AI strategies as `type`'s,
	/// the base type itself among them, or the base type where none has
	/// them.
	pub fn upgrade_type(gs: &mut GameState, city: CityRef, r#type: i32) -> i32 {
		let mut to = scenario::unit_type(gs, r#type).upgrade_to;
		while to != -1 && !City::can_build_unit(gs, city, to, true, true) {
			to = scenario::unit_type(gs, to).upgrade_to;
		}
		if to == -1 {
			return to;
		}
		if scenario::unit_type(gs, to).base_type != -1 {
			to = scenario::unit_type(gs, to).base_type;
		}
		let count = gs.scenario.unit_type_count;
		for t in 0..count {
			if t != to && scenario::unit_type(gs, t).base_type != to {
				continue;
			}
			if scenario::unit_type(gs, r#type).ai_strategies
				== scenario::unit_type(gs, t).ai_strategies
			{
				return t;
			}
		}
		to
	}

	/// `City::drawEspionageIconsBox` shows icons for every capital. It also
	/// includes the screen player's Intelligence Agency when spies can act.
	pub fn shows_espionage_icons(cx: &mut Cx<'_>, city: CityRef) -> bool {
		let gs = &*cx.gs;
		let owner = owner_of(gs, city);
		if owner == cx.ui.screen_player()
			&& Leader::count_wonders_with_small_flag(
				gs,
				owner,
				Building::ALLOWS_SPY_MISSIONS,
				Some(city),
			) > 0
			&& Espionage::is_available(gs, owner, 1) != 0
		{
			return true;
		}
		gs.cities[city].id == player(gs, owner as u32).capital
	}

	/// Whether the city has barracks (0x004ae0d0): a building of
	/// veteran_land_units that its owner has not made obsolete by the
	/// building's tech.
	pub fn has_barracks(gs: &GameState, city: CityRef) -> bool {
		let mut n = 0;
		for building_id in 0..gs.scenario.building_count {
			if City::has_improvement(gs, city, building_id, true) {
				let obsolete = scenario::building(gs, building_id).obsolete_by;
				if !(obsolete >= 0 && Leader::has_tech(gs, owner_of(gs, city), obsolete))
					&& scenario::building(gs, building_id).flags & Building::VETERAN_LAND_UNITS != 0
				{
					n += 1;
				}
			}
		}
		n > 0
	}

	/// Whether the screen's player can carry out espionage from the city's
	/// box (0x004b9e40): in its own city, with an intelligence agency and a
	/// spy's espionage that can act, or in its capital with a diplomat's; in
	/// another's capital, with an embassy there at peace, or with a spy
	/// planted.
	pub fn can_do_espionage(cx: &mut Cx<'_>, city: CityRef) -> bool {
		let gs = &*cx.gs;
		let owner = owner_of(gs, city);
		let screen = cx.ui.screen_player();
		let leader = player(gs, owner as u32);
		let id = gs.cities[city].id;
		if owner == screen {
			if Leader::count_wonders_with_small_flag(
				gs,
				owner,
				Building::ALLOWS_SPY_MISSIONS,
				Some(city),
			) > 0
				&& Espionage::is_available(gs, owner, 1) != 0
			{
				return true;
			}
			return id == leader.capital && Espionage::is_available(gs, owner, 0) != 0;
		}
		if id != leader.capital {
			return false;
		}
		let watcher = player(gs, screen as u32);
		if watcher.embassy[owner as usize] != 0 && watcher.at_war[owner as usize] == 0 {
			return true;
		}
		watcher.spy[owner as usize] != 0
	}

	/// More of its queries: its improvements that are not obsolete with a
	/// flag.
	pub fn count_improvements_with_flag(gs: &GameState, city: CityRef, flag: u32) -> i32 {
		improvements_with_flag(gs, city, flag).count() as i32
	}

	/// Whether it has an improvement that a bombardment can destroy (no
	/// wonder, palace, aqueduct or hospital), any or that one.
	pub fn has_improvements(gs: &GameState, city: CityRef) -> bool {
		for building_id in 0..gs.scenario.building_count {
			if City::has_improvement(gs, city, building_id, false) && destructible(gs, building_id)
			{
				return true;
			}
		}
		false
	}

	pub fn has_unprotected_improvement(gs: &GameState, city: CityRef, building_id: i32) -> bool {
		City::has_improvement(gs, city, building_id, false) && destructible(gs, building_id)
	}

	/// An improvement's cost in gold.
	pub fn improvement_gold(gs: &mut GameState, city: CityRef, building_id: i32) -> i32 {
		let cost = improvement_cost(gs, city, building_id);
		checked_div(
			cost,
			gs.scenario.rules.shield_cost_in_gold,
			"City::improvement_gold",
		)
	}

	/// A sale contributes a quarter of the cost if the tech and current order allow it.
	pub fn improvement_shields(gs: &mut GameState, city: CityRef, building_id: i32) -> i32 {
		let owner = owner_of(gs, city);
		if !Leader::has_tech_flag(gs, owner, SALE_INTO_ORDER) {
			return 0;
		}
		if !City::can_add_shields(gs, city) {
			return 0;
		}
		improvement_cost(gs, city, building_id) / 4
	}

	/// Whether shields from outside (a sale, a worker's job) go toward its
	/// order. The original tail-jumps to the owner's test with the order in
	/// its argument slot, which nothing reads after it.
	pub fn can_add_shields(gs: &GameState, city: CityRef) -> bool {
		let order = gs.cities[city].order;
		if order.r#type != City::IMPROVEMENT {
			return true;
		}
		Leader::can_add_shields(gs, order.id)
	}

	/// Tourism starts after 1,000 years and rises with the age of the building.
	pub fn tourism_bonus(gs: &mut GameState, city: CityRef, building_id: i32) -> i32 {
		if scenario::building(gs, building_id).wonder_flags & Building::DRAWS_TOURISTS == 0 {
			return 0;
		}
		let age = BuildingInfo::age(gs, city, building_id as u32);
		if age <= 1000 {
			return 0;
		}
		if age < 1500 {
			return 2;
		}
		if age < 1750 {
			return 4;
		}
		if age < 1875 {
			return 6;
		}
		if age < 2000 {
			return 8;
		}
		if age < 2250 {
			return 10;
		}
		if age >= 2500 { 14 } else { 12 }
	}

	/// The gold of its wealth: a building that turns shields into gold makes
	/// one for each shield_cost_in_gold of them, or each half of it with a
	/// tech of flag 0x1000 (at least 1), but 1 for fewer.
	pub fn wealth_income(gs: &mut GameState, city: CityRef) -> i32 {
		let order = gs.cities[city].order;
		if order.r#type != City::IMPROVEMENT {
			return 0;
		}
		if scenario::building(gs, order.id).flags & Building::CAPITALIZATION == 0 {
			return 0;
		}
		if gs.cities[city].yields[City::SHIELDS_NET as usize] <= 0 {
			return 0;
		}
		let cost = gs.scenario.rules.shield_cost_in_gold;
		let mut per = cost;
		if Leader::has_tech_flag(gs, owner_of(gs, city), HALVES_WEALTH_COST) {
			let half = cost / 2;
			per = if half >= 1 { half } else { 1 };
		}
		let shields = gs.cities[city].yields[City::SHIELDS_NET as usize];
		if per > shields {
			return 1;
		}
		checked_div(shields, per, "City::wealth_income")
	}

	/// The defences of its improvements against a bombardment (a town's
	/// only).
	pub fn bombard_defence(gs: &mut GameState, city: CityRef) -> i32 {
		if larger_than_town(gs, city) {
			return 0;
		}
		let owner = owner_of(gs, city);
		let mut best = 0;
		for building_id in 0..gs.scenario.building_count {
			if City::has_improvement(gs, city, building_id, true)
				&& !obsolete(gs, city, building_id)
			{
				let doubled = |gs: &GameState| {
					let wonders = Leader::count_wonders_with_flag(
						gs,
						owner,
						Building::DOUBLES_CITY_DEFENCES,
						None,
					);
					((wonders + 1) as u32)
						.wrapping_mul(scenario::building(gs, building_id).bombard_defence as u32)
						as i32
				};
				if best <= doubled(gs) {
					best = doubled(gs);
				}
			}
		}
		best
	}

	/// Whether it is a walled town.
	pub fn is_walled_town(gs: &mut GameState, city: CityRef) -> bool {
		!larger_than_town(gs, city) && City::bombard_defence(gs, city) > 0
	}

	/// The defences of its improvements against a naval bombardment.
	pub fn naval_bombard_defence(gs: &mut GameState, city: CityRef) -> i32 {
		let mut best = 0;
		for building_id in 0..gs.scenario.building_count {
			if City::has_improvement(gs, city, building_id, true)
				&& !obsolete(gs, city, building_id)
			{
				let building = scenario::building(gs, building_id).naval_bombard_defence;
				if best <= building {
					best = building;
				}
			}
		}
		best
	}

	/// The defences of its improvements against aircraft.
	pub fn air_defence(gs: &GameState, city: CityRef) -> i32 {
		let mut sum = 0;
		for building_id in 0..gs.scenario.building_count {
			let power = scenario::building(gs, building_id).air_power;
			if power != 0
				&& City::has_improvement(gs, city, building_id, true)
				&& !obsolete(gs, city, building_id)
			{
				sum += power;
			}
		}
		sum
	}

	/// Whether its trade reaches its owner's capital.
	pub fn reaches_capital(gs: &GameState, city: CityRef) -> bool {
		let owner = owner_of(gs, city);
		let capital = player(gs, owner as u32).capital;
		if capital == -1 {
			return false;
		}
		let cap = gs.city_list.object(capital);
		gs.path_manager
			.are_cities_connected(gs, Some(city), cap, owner)
	}

	/// The largest sea next to it.
	pub fn largest_adjacent_sea(gs: &mut GameState, city: CityRef) -> i32 {
		let city_data = &gs.cities[city];
		Civ3World::largest_adjacent_sea(gs, i32::from(city_data.x), i32::from(city_data.y))
	}

	/// Whether one of the eight tiles round it is of the landmass `sea`.
	pub fn on_sea(gs: &GameState, city: CityRef, sea: i32) -> bool {
		for n in 1..9 {
			let (x, y) = around(gs, n, city);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let tile = crate::state::map::tile_at(gs, x, y);
			if !gs.tiles[tile].is_water() {
				continue;
			}
			if i32::from(gs.tiles[tile].continent()) == sea {
				return true;
			}
		}
		false
	}

	/// Whether the n-th tile around it is in its area.
	pub fn tile_in_area(gs: &GameState, city: CityRef, n: i32) -> bool {
		let (x, y) = around(gs, n, city);
		if !gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		let t = crate::state::map::tile_at(gs, x, y);
		i32::from(gs.tiles[t].city_area) == gs.cities[city].id
	}

	/// Its specialists' commerce of a kind (as commerce_benefit).
	pub fn specialist_benefit(
		gs: &mut GameState,
		city: CityRef,
		kind: TradeBenefit,
		science_age: bool,
	) -> i32 {
		aged_commerce(gs, city, kind, science_age, City::SPECIALIST_LUXURY)
	}

	/// Its rates' commerce of a kind (as commerce_benefit).
	pub fn rate_commerce(
		gs: &mut GameState,
		city: CityRef,
		kind: TradeBenefit,
		science_age: bool,
	) -> i32 {
		aged_commerce(gs, city, kind, science_age, City::LUXURY)
	}
}

/// The improvements it has (or gets everywhere, with `include_auto`) that
/// are not obsolete for its owner, as the original walks them, the count
/// read again after each, until `f` answers true.
fn each_working(
	gs: &GameState,
	city: CityRef,
	include_auto: bool,
	mut f: impl FnMut(i32, &Building) -> bool,
) {
	for building_id in 0..gs.scenario.building_count {
		if City::has_improvement(gs, city, building_id, include_auto)
			&& !obsolete(gs, city, building_id)
			&& f(building_id, scenario::building(gs, building_id))
		{
			return;
		}
	}
}

fn working_with_flag(gs: &GameState, city: CityRef, flag: u32) -> bool {
	improvements_with_flag(gs, city, flag).next().is_some()
}

impl BuildingInfo {
	/// The years since improvement b was built: the year of the game's turn
	/// (1 for a year of 0) less its entry's year. The turn's DATE is a local
	/// of the frame.
	pub fn age(gs: &mut GameState, city: CityRef, improvement: u32) -> i32 {
		let turn = gs.game.turn;
		let mut now = GameDate::at(gs, frame_place());
		now.set_turn(gs, turn);
		let year = if now.year == 0 { 1 } else { now.year };
		let built = building_entry(gs, city, improvement as i32).map_or(0, |e| e.year);
		(year as u32).wrapping_sub(built as u32) as i32
	}
}

/// The city's entry of improvement b, none for a city without its entries
/// or past them, where the original reads past the block.
pub(crate) fn building_entry(
	gs: &GameState,
	city: CityRef,
	building_id: i32,
) -> Option<&crate::city::BuildingEntry> {
	gs.cities[city]
		.buildings
		.entries
		.as_ref()?
		.get(building_id as u32 as usize)
}

impl Culture {
	/// The culture a building earns `city` a turn by the player's reckoning:
	/// nothing of an obsolete building but a wonder, nor of one the city has
	/// that another player built; doubled once the city's building is a
	/// thousand years old, halved (rounded up) for a mobilized player.
	pub fn adjusted_building_culture_value(
		gs: &mut GameState,
		player: i32,
		building_id: i32,
		city: CityRef,
	) -> i32 {
		let has = City::has_improvement(gs, city, building_id, false);
		if City::improvement_obsolete(gs, city, building_id)
			&& scenario::building(gs, building_id).characteristics & Building::WONDER == 0
		{
			return 0;
		}
		let culture_owner = gs.players[player as u32 as usize].culture.owner;
		if has && building_entry(gs, city, building_id).map_or(-1, |e| e.civ) != culture_owner {
			return 0;
		}
		let mut points = scenario::building(gs, building_id).culture;
		if has && BuildingInfo::age(gs, city, building_id as u32) >= 1000 {
			points += points;
		}
		if gs.players[culture_owner as u32 as usize].mobilized == 1 {
			points = (points + 1) / 2;
		}
		points
	}
}

/// count_bits(v): the bits set in v. The original leaves the count in its
/// argument's slot too, which no caller reads.
pub fn count_bits(bits: u32) -> u32 {
	bits.count_ones()
}

/// The tile outside the map can still supply a fortress and radar cover,
/// but only a city on the map contributes a city defence bonus.
pub fn building_defence_bonus_at(gs: &GameState, x: i32, y: i32, player: i32) -> i32 {
	let map = &gs.scenario.map;
	let tile = &gs.tiles[map.tile_at(gs, x, y)];
	building_defence_bonus_on(gs, tile, player, map.in_bounds(x, y))
}

pub(crate) fn building_defence_bonus_on(
	gs: &GameState,
	tile: &Tile,
	player: i32,
	on_map: bool,
) -> i32 {
	let fortress = gs.scenario.rules.fortress_defence_bonus;
	let mut bonus =
		if on_map && let Some(city) = gs.city_list.object(i32::from(tile.city_index() as i16)) {
			if City::num_resisters(gs, city, -1) > 0 {
				0
			} else {
				let size = gs.cities[city].population.size;
				let level = if size > city_level_max_size(gs, 1) {
					2
				} else {
					usize::from(size > city_level_max_size(gs, 0))
				};
				City::building_defence_bonus(gs, city)
					+ gs.scenario.rules.city_level_defence_bonus[level]
			}
		} else if tile.has_fortress(0) {
			fortress
		} else if tile.has_barricade(0) {
			fortress + fortress
		} else {
			0
		};
	if (0..32).contains(&player) && tile.radar_cover & (1u32 << player) != 0 {
		bonus += RADAR_BONUS;
	}
	bonus
}
