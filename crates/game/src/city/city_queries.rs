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
use crate::biq::unit_type::UnitType;
use crate::city::{Bitmap, City, CityBuildings, CityRef};
use crate::constants::float_1_25;
use crate::game::Date;
use crate::map::map::neighbor_offset;
use crate::map::{Map, wrap_coord};
use crate::object_lifetimes::frame_place;
use crate::player::{Culture, Espionage, Player, PlayerHash};
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario, units};
use crate::unit::{Unit, UnitRef};

// The tiles a city works, neighbor_offset's first 21, and the sizes of a
// sea that is no lake.
const city_tiles: i32 = 21;
const lake_size: i32 = 20;
// The commercial buildings' maintenance that a wonder pays: the flag that
// count_wonders_with_flag looks for.
const pays_trade_maintenance: u32 = Building::pays_trade_maintenance;
// The status bit of a city whose shields the strict rules keep for its
// order [what: not known].
const status_10: u32 = 0x10;
// The bonus a tile that one of the player's radar towers covers adds.
const radar_bonus: i32 = 25;
// The tech flags of a sale's shields toward an order and of the halved
// cost of wealth [what: not known].
const sale_into_order: u32 = 0x40;
const halves_wealth_cost: u32 = 0x1000;

fn city_level_max_size(gs: &GameState, level: usize) -> i32 {
	gs.scenario.rules.city_level_max_size[level]
}

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

/// Whether the owner's table of improvements without building them has
/// `key`: from the bucket its mask gives (PlayerHash::bucket_for), each in
/// turn round to it, for a table with buckets.
fn owner_auto_has(gs: &GameState, city: CityRef, key: i32) -> bool {
	let h = &player(gs, u32::from(gs.cities[city].owner)).hash;
	let Some(buckets) = h.buckets.as_ref() else {
		return false;
	};
	let start = h.mask & key as u32;
	let key_at = |i: u32| buckets[i as i32 as usize].key;
	if key_at(start) == key {
		return true;
	}
	let count = h.bucket_count;
	let mut i = start as i32;
	loop {
		i = if i + 1 < count { i + 1 } else { 0 };
		if i as u32 == start {
			return false;
		}
		if key_at(i as u32) == key {
			return true;
		}
	}
}

/// The key of a building on the landmass of the city's tile.
fn landmass_key(gs: &GameState, city: CityRef, b: i32) -> i32 {
	let c = &gs.cities[city];
	let tile = crate::state::map::tile_at(gs, i32::from(c.x), i32::from(c.y));
	let landmass = i32::from(gs.tiles[tile].landmass_of());
	((landmass as u32 + 1)
		.wrapping_mul(gs.scenario.building_count as u32)
		.wrapping_add(b as u32)) as i32
}

/// Whether the owner knows the tech that makes a building obsolete, which
/// none below 0 does.
fn obsolete(gs: &GameState, city: CityRef, b: i32) -> bool {
	let tech = scenario::building(gs, b).obsolete_by;
	tech >= 0 && Player::has_tech(gs, owner_of(gs, city), tech)
}

/// How many of the buildings it has, of those that are not obsolete, have a
/// flag; the building count is read again after each.
fn count_with(gs: &GameState, city: CityRef, flag: u32) -> i32 {
	let mut count = 0;
	let mut b = 0;
	while b < gs.scenario.building_count {
		if City::has_improvement(gs, city, b, true)
			&& !obsolete(gs, city, b)
			&& scenario::building(gs, b).flags & flag != 0
		{
			count += 1;
		}
		b += 1;
	}
	count
}

/// The first building with a flag, or -1.
fn first_with(gs: &GameState, flag: u32) -> i32 {
	let mut b = 0;
	while b < gs.scenario.building_count {
		if scenario::building(gs, b).flags & flag != 0 {
			return b;
		}
		b += 1;
	}
	-1
}

/// Whether the sea a city is on has more than 20 tiles: `sea` is the
/// landmass, or -1 for none.
fn on_large_sea(gs: &GameState, sea: i32) -> bool {
	sea != -1 && continent_tiles(gs, sea) > lake_size
}

/// The tiles of the map's landmass `sea` (`Map::continents[sea]`). A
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
fn improvement_cost(gs: &mut GameState, city: CityRef, b: i32) -> i32 {
	let owner = owner_of(gs, city);
	Player::improvement_cost(gs, owner, b, false)
}

/// Whether a bombardment can destroy a building: no wonder, small wonder,
/// palace, aqueduct or hospital.
fn destructible(gs: &GameState, b: i32) -> bool {
	let bldg = scenario::building(gs, b);
	if bldg.characteristics & (Building::wonder | Building::small_wonder) != 0 {
		return false;
	}
	bldg.flags
		& (Building::center_of_empire
			| Building::allows_city_level_2
			| Building::allows_city_level_3)
		== 0
}

/// The n-th tile around the city, through neighbor_offset into `dx` and
/// `dy`, wrapped as the original inlines it.
fn around(gs: &GameState, dx: &mut i32, dy: &mut i32, n: i32, city: CityRef) -> (i32, i32) {
	neighbor_offset(n, dx, dy);
	let map = &gs.scenario.map;
	let c = &gs.cities[city];
	let x = wrap_coord(
		i32::from(c.x) + *dx,
		map.width,
		map.wrap_flags & Map::wraps_x != 0,
	);
	let y = wrap_coord(
		i32::from(c.y) + *dy,
		map.height,
		map.wrap_flags & Map::wraps_y != 0,
	);
	(x, y)
}

/// One of its kinds of commerce, of the yields from `first`; with
/// `science_age`, kind 1's a quarter more, truncated, while its owner's
/// science age lasts.
fn aged_commerce(
	gs: &mut GameState,
	city: CityRef,
	kind: i32,
	science_age: bool,
	first: u32,
) -> i32 {
	let v = gs.cities[city].yields[first.wrapping_add(kind as u32) as i32 as usize];
	let owner = owner_of(gs, city);
	if kind != 1 || !science_age || !Player::in_science_age(gs, owner) {
		return v;
	}
	ftol(f64::from(v) * f64::from(*float_1_25.get()))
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
	pub fn has_improvement(gs: &GameState, city: CityRef, b: i32, include_auto: bool) -> bool {
		if b == -1 {
			return true;
		}
		let required = scenario::building(gs, b).required_government;
		if required != -1 && required != player(gs, u32::from(gs.cities[city].owner)).government {
			return false;
		}
		if include_auto
			&& (owner_auto_has(gs, city, b) || owner_auto_has(gs, city, landmass_key(gs, city, b)))
		{
			return true;
		}
		gs.cities[city].improvements.contains(b)
	}

	/// Whether the improvement is obsolete for its owner.
	pub fn improvement_obsolete(gs: &mut GameState, city: CityRef, b: i32) -> bool {
		obsolete(gs, city, b)
	}

	/// Whether an improvement beats the best so far: more production (none
	/// once obsolete), then less maintenance, then less pollution.
	pub fn improvement_beats(
		gs: &mut GameState,
		city: CityRef,
		b: i32,
		production: i32,
		maintenance: i32,
		pollution: i32,
	) -> bool {
		let own = if City::improvement_obsolete(gs, city, b) {
			0
		} else {
			scenario::building(gs, b).production
		};
		if own != production {
			return own > production;
		}
		let r = scenario::building(gs, b);
		if r.maintenance != maintenance {
			return r.maintenance < maintenance;
		}
		r.pollution < pollution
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
		if !gs.trade_net.connected(gs, Some(city), at, owner) {
			return own(gs);
		}
		if Player::imports_resource(gs, owner, r) {
			return true;
		}
		let id = player(gs, owner as u32).id;
		if gs.game.player_bits & (1u32 << (id & 31)) == 0 || !own(gs) {
			return false;
		}
		Player::count_resource_offers(gs, owner, r);
		false
	}

	/// Whether one of its improvements that are not obsolete allows trade by
	/// air (an airport) or by water (a harbour).
	pub fn can_trade_via_air(gs: &GameState, city: CityRef) -> bool {
		count_with(gs, city, Building::allows_air_trade) > 0
	}

	pub fn can_trade_via_water(gs: &GameState, city: CityRef) -> bool {
		count_with(gs, city, Building::allows_water_trade) > 0
	}

	/// What an improvement costs it a turn: nothing for one its owner's
	/// cities have without building it, or for a commercial one where the
	/// owner has a wonder that pays for them, else its maintenance.
	pub fn improvement_maintenance(gs: &mut GameState, city: CityRef, b: i32) -> i32 {
		let owner = owner_of(gs, city);
		if gs.players[owner as usize].hash.look_up(b, None) {
			return 0;
		}
		if owner_auto_has(gs, city, landmass_key(gs, city, b)) {
			return 0;
		}
		if Player::count_wonders_with_flag(gs, owner, pays_trade_maintenance, None) > 0
			&& scenario::building(gs, b).characteristics & Building::commercial != 0
		{
			return 0;
		}
		scenario::building(gs, b).maintenance
	}

	/// One of its three kinds of commerce a turn, two of its yields summed
	/// (indexed unchecked in the original); with `science_age`, kind 1's (its
	/// science [likely]) a quarter more, truncated, while its owner's science
	/// age lasts.
	pub fn net_commerce(gs: &mut GameState, city: CityRef, kind: i32, science_age: bool) -> i32 {
		let yields = &gs.cities[city].yields;
		let sum = yields[(kind as u32).wrapping_add(6) as i32 as usize]
			+ yields[(kind as u32).wrapping_add(9) as i32 as usize];
		let owner = owner_of(gs, city);
		if kind != 1 || !science_age || !Player::in_science_age(gs, owner) {
			return sum;
		}
		ftol(f64::from(sum) * f64::from(*float_1_25.get()))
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
		if n >= city_tiles {
			return false;
		}
		let (mut dx, mut dy) = (0, 0);
		neighbor_offset(n, &mut dx, &mut dy);
		let map = &gs.scenario.map;
		let c = &gs.cities[city];
		let x = map.wrap_x(i32::from(c.x) + dx);
		let y = wrap_coord(
			i32::from(c.y) + dy,
			map.height,
			map.wrap_flags & Map::wraps_y != 0,
		);
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return false;
		}
		let owner = c.owner;
		let tile = crate::state::map::tile_at(gs, x, y);
		if gs.tiles[tile].get_territory() != owner {
			return false;
		}
		if !consider_enemies || !gs.scenario.map.in_bounds(x, y) {
			return true;
		}
		let mut slot = units::Stack { next: &mut n_slot }.first(gs, tile);
		while slot != -1 {
			if let Some(u) = find_unit(gs, slot)
				&& (Unit::attack_strength(gs, u) > 0 || Unit::defence_strength(gs, u) > 0)
				&& Player::is_enemy_unit(gs, i32::from(owner), u) != 0
				&& Unit::is_visible_to(gs, u, -1, 1)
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
			&& count_with(gs, city, Building::allows_city_level_2) == 0
			&& Map::has_fresh_water(gs, x, y) == 0
		{
			let b = first_with(gs, Building::allows_city_level_2);
			if b != -1 {
				return b;
			}
		}
		if gs.cities[city].population.size >= city_level_max_size(gs, 1)
			&& count_with(gs, city, Building::allows_city_level_3) == 0
		{
			return first_with(gs, Building::allows_city_level_3);
		}
		-1
	}

	/// Whether it can build a unit type: its owner can (with `passed_on` and
	/// `allow_kings`, the caller's dwords, which it passes on), with
	/// `exclude_upgradable` not one whose upgrade it can build (but a type
	/// that starts a golden age before its owner has had one), a sea unit on a
	/// sea of more than 20 tiles, with its resources, and an army with a
	/// wonder that builds them without a leader. The recursion over the
	/// upgrades passes `exclude_upgradable` as 0.
	pub fn can_build_unit(
		gs: &mut GameState,
		city: CityRef,
		r#type: i32,
		exclude_upgradable: bool,
		passed_on: i32,
		allow_kings: u32,
	) -> bool {
		let owner = owner_of(gs, city);
		if !Player::can_build_unit(gs, owner, r#type, passed_on, allow_kings != 0) {
			return false;
		}
		if exclude_upgradable
			&& !(scenario::unit_type(gs, r#type).has_ability(UnitType::starts_golden_age as i32)
				&& player(gs, owner as u32).golden_age_end == -1)
		{
			let mut up = scenario::unit_type(gs, r#type).upgrade_to;
			while up != -1 {
				if City::can_build_unit(gs, city, up, false, passed_on, allow_kings) {
					return false;
				}
				up = scenario::unit_type(gs, up).upgrade_to;
			}
		}
		if scenario::unit_type(gs, r#type).unit_class == UnitType::sea {
			let (x, y) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
			if !on_large_sea(gs, Map::largest_adjacent_sea(gs, x, y)) {
				return false;
			}
		}
		for i in 0..3 {
			let r = scenario::unit_type(gs, r#type).required_resources[i];
			if r != -1 && !City::has_resource(gs, city, r) {
				return false;
			}
		}
		!scenario::unit_type(gs, r#type).has_ability(UnitType::army as i32)
			|| Player::count_wonders_with_small_flag(
				gs,
				owner,
				Building::builds_armies_without_leader,
				Some(city),
			) != 0
	}

	/// Whether it can build an improvement: its owner can (with `strict`, the
	/// caller's dword, whose low byte is the flag), one it does not have and
	/// that is not obsolete, with its resources (where flags say so on its own
	/// tiles) and the place, size and buildings it needs; with `strict` not a
	/// building that is not plain while it has shields towards an order of
	/// status 0x10; none its owner's cities have without building it.
	pub fn can_build_improvement(gs: &mut GameState, city: CityRef, b: i32, strict: u32) -> bool {
		let owner = owner_of(gs, city);
		if !Player::can_build_improvement(gs, owner, b, strict as u8 != 0) {
			return false;
		}
		if City::has_improvement(gs, city, b, true) || obsolete(gs, city, b) {
			return false;
		}
		for i in 0..2 {
			let r = scenario::building(gs, b).required_resources[i];
			if r != -1 && !City::has_resource(gs, city, r) {
				return false;
			}
		}
		if scenario::building(gs, b).characteristics & Building::coastal_installation != 0 {
			let sea = City::largest_adjacent_sea(gs, city);
			if !on_large_sea(gs, sea) {
				return false;
			}
		}
		let bldg = scenario::building(gs, b);
		let (required, required_count) = (bldg.required_building, bldg.required_building_count);
		if required > -1 && required_count == 1 && !City::has_improvement(gs, city, required, true)
		{
			return false;
		}
		let c = &gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		let bldg = scenario::building(gs, b);
		let (flags, small_wonder_flags, bombard_defence) =
			(bldg.flags, bldg.small_wonder_flags, bldg.bombard_defence);
		if flags & Building::allows_city_level_2 != 0 && Map::has_fresh_water(gs, x, y) != 0 {
			return false;
		}
		if flags & Building::allows_city_level_3 != 0 && !larger_than_town(gs, city) {
			return false;
		}
		if flags & Building::must_be_near_river != 0 && !Map::river_within(gs, x, y, city_tiles) {
			return false;
		}
		if flags & Building::must_be_near_water != 0
			&& !Map::river_within(gs, x, y, city_tiles)
			&& Map::lake_within(gs, x, y, city_tiles) == 0
		{
			return false;
		}
		if bombard_defence > 0 && larger_than_town(gs, city) {
			return false;
		}
		let c = &gs.cities[city];
		if strict as u8 != 0
			&& c.status & status_10 != 0
			&& c.shields > 1
			&& !Player::improvement_is_plain(gs, owner, b)
			&& flags & Building::capitalization == 0
		{
			return false;
		}
		if small_wonder_flags & Building::reduces_corruption != 0
			&& gs.cities[city].id == player(gs, owner as u32).capital
		{
			return false;
		}
		if flags & Building::required_resources_in_radius != 0 {
			// The radius's offsets are locals of the frame.
			let (mut dx, mut dy) = (0, 0);
			for i in 0..2 {
				let r = scenario::building(gs, b).required_resources[i];
				if r == -1 {
					continue;
				}
				let mut n = 0;
				loop {
					if n >= city_tiles {
						return false;
					}
					let (x, y) = around(gs, &mut dx, &mut dy, n, city);
					let map = &gs.scenario.map;
					n += 1;
					if x < 0 || x >= map.width || y < 0 || y >= map.height {
						continue;
					}
					let t = crate::state::map::tile_at(gs, x, y);
					if i32::from(gs.tiles[t].get_territory()) != owner {
						continue;
					}
					let seen = gs.tiles[t].resource_visible_to(gs, owner) as u32;
					if seen as i32 == r {
						break;
					}
				}
			}
		}
		!owner_auto_has(gs, city, landmass_key(gs, city, b))
	}

	/// The defence bonus of its improvements: the largest of those that are
	/// not obsolete, twice that of one with a bombard_defence where the owner
	/// has a wonder that doubles them, and of those only in a town.
	pub fn building_defence_bonus(gs: &mut GameState, city: CityRef) -> i32 {
		let mut best = 0;
		let owner = owner_of(gs, city);
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				let bldg = scenario::building(gs, b);
				let (bombard, defence) = (bldg.bombard_defence, bldg.defence_bonus);
				if !(larger_than_town(gs, city) && bombard != 0) {
					let mut times = 1u32;
					if bombard > 0
						&& Player::count_wonders_with_flag(
							gs,
							owner,
							Building::doubles_city_defences,
							None,
						) != 0
					{
						times = 2;
					}
					let bonus = (defence as u32).wrapping_mul(times) as i32;
					if best <= bonus {
						best = bonus;
					}
				}
			}
			b += 1;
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

	/// Whether one lets a special bombard strike it
	/// (Building::takes_special_bombard).
	pub fn takes_special_bombard(gs: &GameState, city: CityRef) -> bool {
		working_with_flag(gs, city, Building::takes_special_bombard)
	}

	/// Whether one stops a stealth attack's choice of target in it.
	pub fn stops_stealth_attack(gs: &GameState, city: CityRef) -> bool {
		working_with_flag(gs, city, Building::stops_stealth_attack)
	}

	/// Whether a unit can teleport from it: by an improvement it has, not
	/// obsolete for its owner, that the unit's type lists as a telepad
	/// (Building::unit_telepad), once a turn (City::teleports). The type's
	/// teleport action is in the special actions' word, as the telepad
	/// check's (unit_can_carry_by_telepad).
	pub fn can_teleport(gs: &GameState, city: CityRef, u: UnitRef) -> bool {
		let t = scenario::unit_type(gs, gs.units[u].r#type);
		let mut found = false;
		each_working(gs, city, true, |k, b| {
			if b.flags & Building::unit_telepad == 0 {
				return false;
			}
			if t.actions[UnitType::special_actions as usize] & 0x1000_8000 == 0 {
				return false;
			}
			if !t.building_telepads.contains(k) {
				return false;
			}
			found = gs.cities[city].teleports < 1;
			found
		});
		found
	}

	/// A teleport from it this turn; the argument is not read.
	pub fn count_teleport(gs: &mut GameState, city: CityRef, unused: Option<UnitRef>) {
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
		while to != -1 && !City::can_build_unit(gs, city, to, true, 0, 1) {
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

	/// Whether the city shows an icon on the HUD: for the screen's player, an
	/// intelligence agency (a small wonder of allows_spy_missions) whose
	/// espionage of kind 2 can act; else being its owner's capital.
	pub fn has_hud_icon(cx: &mut Cx<'_>, city: CityRef) -> bool {
		let gs = &*cx.gs;
		let owner = owner_of(gs, city);
		if owner == cx.ui.screen_player()
			&& Player::count_wonders_with_small_flag(
				gs,
				owner,
				Building::allows_spy_missions,
				Some(city),
			) > 0
			&& Espionage::can_run_mission(gs, owner, 1) != 0
		{
			return true;
		}
		gs.cities[city].id == player(gs, owner as u32).capital
	}

	/// Whether the city has barracks (0x004ae0d0): a building of
	/// veteran_land_units that its owner has not made obsolete by the
	/// building's tech.
	pub fn has_barracks(gs: &GameState, city: CityRef) -> u32 {
		let mut n = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) {
				let obsolete = scenario::building(gs, b).obsolete_by;
				if !(obsolete >= 0 && Player::has_tech(gs, owner_of(gs, city), obsolete))
					&& scenario::building(gs, b).flags & Building::veteran_land_units != 0
				{
					n += 1;
				}
			}
			b += 1;
		}
		u32::from(n > 0)
	}

	/// Whether the screen's player can carry out espionage from the city's
	/// box (0x004b9e40): in its own city, with an intelligence agency and a
	/// spy's espionage that can act, or in its capital with a diplomat's; in
	/// another's capital, with an embassy there at peace, or with a spy
	/// planted.
	pub fn can_conduct_espionage(cx: &mut Cx<'_>, city: CityRef) -> u8 {
		let gs = &*cx.gs;
		let owner = owner_of(gs, city);
		let screen = cx.ui.screen_player();
		let p = player(gs, owner as u32);
		let id = gs.cities[city].id;
		if owner == screen {
			if Player::count_wonders_with_small_flag(
				gs,
				owner,
				Building::allows_spy_missions,
				Some(city),
			) > 0
				&& Espionage::can_run_mission(gs, owner, 1) != 0
			{
				return 1;
			}
			return u8::from(id == p.capital && Espionage::can_run_mission(gs, owner, 0) != 0);
		}
		if id != p.capital {
			return 0;
		}
		let watcher = player(gs, screen as u32);
		if watcher.embassy[owner as usize] != 0 && watcher.at_war[owner as usize] == 0 {
			return 1;
		}
		u8::from(watcher.spy[owner as usize] != 0)
	}

	/// More of its queries: its improvements that are not obsolete with a
	/// flag.
	pub fn count_improvements_with_flag(gs: &GameState, city: CityRef, flag: u32) -> i32 {
		count_with(gs, city, flag)
	}

	/// Whether it has an improvement that a bombardment can destroy (no
	/// wonder, palace, aqueduct or hospital), any or that one.
	pub fn has_improvements(gs: &GameState, city: CityRef) -> bool {
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, false) && destructible(gs, b) {
				return true;
			}
			b += 1;
		}
		false
	}

	pub fn has_unprotected_improvement(gs: &GameState, city: CityRef, b: i32) -> bool {
		City::has_improvement(gs, city, b, false) && destructible(gs, b)
	}

	/// An improvement's cost in gold.
	pub fn improvement_gold(gs: &mut GameState, city: CityRef, b: i32) -> i32 {
		let cost = improvement_cost(gs, city, b);
		checked_div(
			cost,
			gs.scenario.rules.shield_cost_in_gold,
			"City::improvement_gold",
		)
	}

	/// The quarter of its cost that a sale puts toward the order with a tech
	/// of flag 0x40 where the order is none or a plain improvement.
	pub fn improvement_shields(gs: &mut GameState, city: CityRef, b: i32) -> i32 {
		let owner = owner_of(gs, city);
		if !Player::knows_tech_with_flags(gs, owner, sale_into_order) {
			return 0;
		}
		let order = gs.cities[city].order;
		if order.r#type == City::improvement && !Player::improvement_is_plain(gs, owner, order.id) {
			return 0;
		}
		improvement_cost(gs, city, b) / 4
	}

	/// Whether shields from outside (a sale, a worker's job) go toward its
	/// order. The original tail-jumps to the owner's test with the order in
	/// its argument slot, which nothing reads after it.
	pub fn can_take_outside_shields(gs: &mut GameState, city: CityRef, unused: i32) -> bool {
		let order = gs.cities[city].order;
		if order.r#type != City::improvement {
			return true;
		}
		let owner = owner_of(gs, city);
		Player::improvement_is_plain(gs, owner, order.id)
	}

	/// The commerce a building draws in tourists (wonder_flags' bit 17
	/// [likely]): once it is more than a thousand years old, more by its age.
	pub fn tourism(gs: &mut GameState, city: CityRef, b: i32) -> i32 {
		if scenario::building(gs, b).wonder_flags & Building::draws_tourists == 0 {
			return 0;
		}
		let age = CityBuildings::age(gs, city, b as u32);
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
		if order.r#type != City::improvement {
			return 0;
		}
		if scenario::building(gs, order.id).flags & Building::capitalization == 0 {
			return 0;
		}
		if gs.cities[city].yields[City::shields_net as usize] <= 0 {
			return 0;
		}
		let cost = gs.scenario.rules.shield_cost_in_gold;
		let mut per = cost;
		if Player::knows_tech_with_flags(gs, owner_of(gs, city), halves_wealth_cost) {
			let half = cost / 2;
			per = if half >= 1 { half } else { 1 };
		}
		let shields = gs.cities[city].yields[City::shields_net as usize];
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
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				let doubled = |gs: &GameState| {
					let wonders = Player::count_wonders_with_flag(
						gs,
						owner,
						Building::doubles_city_defences,
						None,
					);
					((wonders + 1) as u32)
						.wrapping_mul(scenario::building(gs, b).bombard_defence as u32)
						as i32
				};
				if best <= doubled(gs) {
					best = doubled(gs);
				}
			}
			b += 1;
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
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				let d = scenario::building(gs, b).naval_bombard_defence;
				if best <= d {
					best = d;
				}
			}
			b += 1;
		}
		best
	}

	/// The defences of its improvements against aircraft.
	pub fn air_defence(gs: &mut GameState, city: CityRef) -> i32 {
		let mut sum = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				sum += scenario::building(gs, b).air_power;
			}
			b += 1;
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
		gs.trade_net.connected(gs, Some(city), cap, owner)
	}

	/// The largest sea next to it.
	pub fn largest_adjacent_sea(gs: &mut GameState, city: CityRef) -> i32 {
		let c = &gs.cities[city];
		Map::largest_adjacent_sea(gs, i32::from(c.x), i32::from(c.y))
	}

	/// Whether one of the eight tiles round it is of the landmass `sea`.
	pub fn on_sea(gs: &GameState, city: CityRef, sea: i32) -> bool {
		let (mut dx, mut dy) = (0, 0);
		for n in 1..9 {
			let (x, y) = around(gs, &mut dx, &mut dy, n, city);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let t = crate::state::map::tile_at(gs, x, y);
			if gs.tiles[t].is_water() == 0 {
				continue;
			}
			if i32::from(gs.tiles[t].get_landmass()) == sea {
				return true;
			}
		}
		false
	}

	/// Whether the n-th tile around it is in its area. The x offset is the
	/// argument's slot, the y offset a local of the frame.
	pub fn tile_in_area(gs: &GameState, city: CityRef, n: i32) -> bool {
		let mut result = 0;
		let mut n_slot = n;
		let (x, y) = around(gs, &mut n_slot, &mut result, n, city);
		if !gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		let t = crate::state::map::tile_at(gs, x, y);
		i32::from(gs.tiles[t].city_area) == gs.cities[city].id
	}

	/// Its specialists' commerce of a kind (as net_commerce).
	pub fn specialist_commerce(
		gs: &mut GameState,
		city: CityRef,
		kind: i32,
		science_age: bool,
	) -> i32 {
		aged_commerce(gs, city, kind, science_age, City::specialist_luxury)
	}

	/// Its rates' commerce of a kind (as net_commerce).
	pub fn rate_commerce(gs: &mut GameState, city: CityRef, kind: i32, science_age: bool) -> i32 {
		aged_commerce(gs, city, kind, science_age, City::luxury)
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
	let mut b = 0;
	while b < gs.scenario.building_count {
		if City::has_improvement(gs, city, b, include_auto)
			&& !obsolete(gs, city, b)
			&& f(b, scenario::building(gs, b))
		{
			return;
		}
		b += 1;
	}
}

fn working_with_flag(gs: &GameState, city: CityRef, flag: u32) -> bool {
	let mut found = false;
	each_working(gs, city, true, |_, b| {
		found = b.flags & flag != 0;
		found
	});
	found
}

impl CityBuildings {
	/// The years since improvement b was built: the year of the game's turn
	/// (1 for a year of 0) less its entry's year. The turn's DATE is a local
	/// of the frame.
	pub fn age(gs: &mut GameState, city: CityRef, improvement: u32) -> i32 {
		let turn = gs.game.turn;
		let mut now = Date::at(gs, frame_place());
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
	b: i32,
) -> Option<&crate::city::BuildingEntry> {
	gs.cities[city]
		.buildings
		.entries
		.as_ref()?
		.get(b as u32 as usize)
}

impl Culture {
	/// The culture a building earns `city` a turn by the player's reckoning:
	/// nothing of an obsolete building but a wonder, nor of one the city has
	/// that another player built; doubled once the city's building is a
	/// thousand years old, halved (rounded up) for a mobilized player
	/// [likely].
	pub fn building_points(gs: &mut GameState, player: i32, b: i32, city: CityRef) -> i32 {
		let has = City::has_improvement(gs, city, b, false);
		if City::improvement_obsolete(gs, city, b)
			&& scenario::building(gs, b).characteristics & Building::wonder == 0
		{
			return 0;
		}
		let culture_owner = gs.players[player as u32 as usize].culture.owner;
		if has && building_entry(gs, city, b).map_or(-1, |e| e.civ) != culture_owner {
			return 0;
		}
		let mut points = scenario::building(gs, b).culture;
		if has && CityBuildings::age(gs, city, b as u32) >= 1000 {
			points += points;
		}
		if gs.players[culture_owner as u32 as usize].mobilized == 1 {
			points = (points + 1) / 2;
		}
		points
	}
}

impl PlayerHash {
	/// Whether the table holds `key`, and its value into `value` unless that
	/// is null.
	pub fn look_up(&mut self, key: i32, value: Option<&mut i32>) -> bool {
		let h = &*self;
		let Some(buckets) = h.buckets.as_ref() else {
			return false;
		};
		let start = h.mask & key as u32;
		let mut i = start;
		while buckets[i as i32 as usize].key != key {
			i = if ((i + 1) as i32) < h.bucket_count {
				i + 1
			} else {
				0
			};
			if i == start {
				return false;
			}
		}
		if let Some(value) = value {
			*value = buckets[i as i32 as usize].value as i32;
		}
		true
	}
}

/// count_bits(v): the bits set in v. The original leaves the count in its
/// argument's slot too, which no caller reads.
pub fn count_bits(bits: u32) -> u32 {
	bits.count_ones()
}

/// The defence bonus of the buildings at (x, y): a city's, by its level and
/// its buildings, none where some of its citizens resist; else a
/// fortress's, or a barricade's twice that. 25 more where `player` (0 to
/// 31) has the tile's bit of radar_cover. The original looks the tile up
/// again before it checks the player; the look-up reads nothing that
/// changes, so the order doesn't matter.
pub fn building_defence_bonus_at(gs: &mut GameState, x: i32, y: i32, player: i32) -> i32 {
	let mut bonus = 0;
	let mut of_tile = true;
	if gs.scenario.map.in_bounds(x, y) {
		let t = crate::state::map::tile_at(gs, x, y);
		let id = gs.tiles[t].get_city() as i16;
		if let Some(city) = crate::id_list::object(&gs.city_list, i32::from(id)) {
			of_tile = false;
			if City::resisting_citizens(gs, city, -1) <= 0 {
				let size = gs.cities[city].population.size;
				let level = if size > city_level_max_size(gs, 1) {
					2
				} else if size > city_level_max_size(gs, 0) {
					1
				} else {
					0
				};
				let base = gs.scenario.rules.city_level_defence_bonus[level];
				bonus = City::building_defence_bonus(gs, city) + base;
			}
		}
	}
	if of_tile {
		let fortress = gs.scenario.rules.fortress_defence_bonus;
		let t = crate::state::map::tile_at(gs, x, y);
		if gs.tiles[t].has_fortress(0) != 0 {
			bonus = fortress;
		} else if gs.tiles[t].has_barricade(0) != 0 {
			bonus = fortress + fortress;
		}
	}
	if player == -1 {
		return bonus;
	}
	let t = crate::state::map::tile_at(gs, x, y);
	if (0..32).contains(&player) && gs.tiles[t].radar_cover & (1u32 << player) != 0 {
		bonus += radar_bonus;
	}
	bonus
}
