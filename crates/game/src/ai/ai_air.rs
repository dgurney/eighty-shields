//! The AI's air units and missiles: the threats and dangers an aircraft
//! weighs, its strikes, airdrops and rebases, the nuclear weapons' targets,
//! the captives' way home in Reverse Capture the Flag, and the move
//! functions of the cruise missiles, nuclear weapons, air transports, air
//! defenders and bombers.

use civ3_base::x86::{bit, checked_div};

use crate::ai::ai_movement::strategy;
use crate::ai::ai_player::landmass_entry;
use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::fighter::Fighter;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at, holder_at};
use crate::map::{Map, wrap_coord};
use crate::player::Player;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::tile::MapBuildingRef;
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

// The state of air superiority.
const SUPERIORITY: i32 = 0xf;

fn enemy(gs: &mut GameState, u: UnitRef, player: i32) -> bool {
	Unit::is_enemy_of_player(gs, u, player, 1) != 0
}

fn citizens_of_race(gs: &GameState, city: CityRef, player: i32) -> i32 {
	City::count_citizens_of_race(gs, city, crate::state::player(gs, player as u32).race) as u32
		as i32
}

fn place(gs: &GameState, u: UnitRef) -> (i32, i32) {
	(gs.units[u].x, gs.units[u].y)
}

fn city_place(gs: &GameState, city: CityRef) -> (i32, i32) {
	(i32::from(gs.cities[city].x), i32::from(gs.cities[city].y))
}

fn building_place(gs: &GameState, b: MapBuildingRef) -> (i32, i32) {
	let building = &gs.map_buildings[b];
	(i32::from(building.x()), i32::from(building.y()))
}

/// The tile within `range` of (x, y) that `value` gives the most, more than
/// 0, in the order of neighbor_offset's (from 1), the first of the best; or
/// none (-1, -1).
fn best_in_range(
	cx: &mut Cx<'_>,
	x: i32,
	y: i32,
	range: impl Fn(&GameState) -> i32,
	mut value: impl FnMut(&mut Cx<'_>, i32, i32) -> i32,
) -> (i32, i32) {
	let (mut dx, mut dy) = (0, 0);
	let (mut best, mut bx, mut by) = (0, -1, -1);
	let tiles = |gs: &GameState| {
		let side = range(gs) * 2 + 1;
		side * side
	};
	let mut n = 1;
	while n < tiles(cx.gs) {
		neighbor_offset(n, &mut dx, &mut dy);
		n += 1;
		let map = &cx.gs.scenario.map;
		let tx = map.wrap_x(dx + x);
		let ty = map.wrap_y(dy + y);
		if !map.in_bounds(tx, ty) {
			continue;
		}
		let v = value(cx, tx, ty);
		if v > best {
			best = v;
			bx = tx;
			by = ty;
		}
	}
	(bx, by)
}

fn half_distance(map: &Map, x: i32, y: i32, ux: i32, uy: i32) -> i32 {
	let wraps = map.wrap_flags;
	let along = |wrap: bool, size: i32, mut d: i32| {
		if d < 0 {
			d = 0 - d;
		}
		if wrap && d > size / 2 { size - d } else { d }
	};
	let dx = along(wraps & Map::WRAPS_X != 0, map.width, x - ux);
	let dy = along(wraps & Map::WRAPS_Y != 0, map.height, y - uy);
	(dx + dy) / 2
}

/// The landmasses' count of the map, as the moves count them.
fn landmasses(gs: &GameState) -> i32 {
	gs.scenario.map.continent_count()
}

/// Where the unit fortifies its air defence: its state 0xf, its escortee
/// let go.
fn air_guard(cx: &mut Cx<'_>, u: UnitRef) {
	Unit::set_escortee(cx, u, -1);
	Unit::set_state(cx, u, 0xf);
}

/// An aircraft's strike on (x, y): a precision strike (air mission bit 4,
/// its owner knowing the tech of flag 0x80) on a city that is not its
/// owner's city of that landmass (the 0x1608 array) and is larger than size
/// 1 or has improvements of the kind its query asks, else a bombardment.
fn strike(cx: &mut Cx<'_>, u: UnitRef, x: i32, y: i32) {
	let city = city_at(cx.gs, x, y);
	let missions =
		scenario::unit_type(cx.gs, cx.gs.units[u].r#type).actions[UnitType::AIR_MISSIONS as usize];
	if missions & 0x10 != 0
		&& Unit::can_precision_strike(cx.gs, u)
		&& let Some(city) = city
	{
		let gs = &*cx.gs;
		let (kx, ky) = city_place(gs, city);
		let land = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, kx, ky)].get_landmass());
		let home = landmass_entry(&player(gs, gs.units[u].owner as u32).unknown_1608, land, -1);
		if gs.cities[city].id != home
			&& (gs.cities[city].population.size > 1 || City::has_improvements(gs, city))
		{
			Unit::set_escortee(cx, u, -1);
			Unit::precision_strike(cx, u, x, y);
			return;
		}
	}
	Unit::set_escortee(cx, u, -1);
	Unit::bombard(cx, u, x, y);
}

impl Unit {
	/// The enemies' bombers (aircraft of some bombard strength) that the
	/// unit's owner sees and whose range reaches (x, y), by half the
	/// distances: 16 for each of an enemy's, 1 for each that is only hostile.
	pub fn ai_air_threat_at(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let owner = gs.units[u].owner;
		let mut threat = 0;
		for i in 0..=gs.unit_list.last {
			let Some(v) = find_unit(gs, i) else {
				continue;
			};
			let t = scenario::unit_type(gs, gs.units[v].r#type);
			if t.unit_class != UnitType::AIR || t.bombard_strength <= 0 {
				continue;
			}
			let range = t.operational_range;
			if !Unit::is_visible_to(gs, v, owner, 1) {
				continue;
			}
			let (vx, vy) = place(gs, v);
			if half_distance(&gs.scenario.map, x, y, vx, vy) > range {
				continue;
			}
			if Player::is_enemy_unit(gs, owner, v) != 0 {
				threat += 16;
			} else if Player::is_hostile_unit(gs, owner, v) {
				threat += 1;
			}
		}
		threat
	}

	/// What an aircraft risks at (x, y): 1 for a city of an enemy there with
	/// an air defence, and one more for each enemy aircraft it sees on air
	/// superiority (state 0xf) within half its range (at least 1, none for a
	/// range of 0), by half the distances.
	pub fn ai_air_danger_at(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let owner = gs.units[u].owner;
		let mut danger = 0;
		if let Some(city) = city_at(gs, x, y) {
			let holder = gs.cities[city].owner;
			if i32::from(holder) != owner
				&& Unit::is_enemy_of_player(gs, u, i32::from(holder), 0) != 0
				&& City::air_defence(gs, city) > 0
			{
				danger = 1;
			}
		}
		for i in 0..=gs.unit_list.last {
			let Some(v) = find_unit(gs, i) else {
				continue;
			};
			if Unit::is_enemy_of_unit(gs, u, Some(v), false) == 0 {
				continue;
			}
			let class = scenario::unit_type(gs, gs.units[v].r#type).unit_class;
			if class != UnitType::AIR || gs.units[v].state != SUPERIORITY {
				continue;
			}
			if !Unit::is_visible_to(gs, v, owner, 1) {
				continue;
			}
			let range = scenario::unit_type(gs, gs.units[v].r#type).operational_range;
			let reach = if range == 0 {
				0
			} else if range / 2 > 1 {
				range / 2
			} else {
				1
			};
			let (vx, vy) = place(gs, v);
			if half_distance(&gs.scenario.map, x, y, vx, vy) <= reach {
				danger += 1;
			}
		}
		danger
	}

	/// Whether the unit's owner holds a tile within 3 of the city on its
	/// landmass: one whose combat occupier, as the owner sees it, is the
	/// owner.
	pub fn ai_holds_near_city(gs: &mut GameState, unit: UnitRef, city: CityRef) -> bool {
		let (mut dy, mut dx) = (0, 0);
		let (kx, ky) = city_place(gs, city);
		let land = gs.tiles[gs.scenario.map.tile_at(gs, kx, ky)].get_landmass();
		for n in 1..0x31 {
			neighbor_offset(n, &mut dx, &mut dy);
			let map = &gs.scenario.map;
			let wraps = map.wrap_flags;
			let x = wrap_coord(kx + dx, map.width, wraps & Map::WRAPS_X != 0);
			let y = wrap_coord(ky + dy, map.height, wraps & Map::WRAPS_Y != 0);
			if !map.in_bounds(x, y) {
				continue;
			}
			if gs.tiles[map.tile_at(gs, x, y)].get_landmass() != land {
				continue;
			}
			let owner = gs.units[unit].owner;
			if combat_occupier_at(gs, x, y, owner, true) == owner {
				return true;
			}
		}
		false
	}

	/// Whether the unit can land on (x, y), or with `passengers` the units it
	/// carries can: none on impassable terrain, nor a wheeled one on terrain
	/// impassable to wheels. The walk of its tile's units keeps its next in
	/// the last argument's slot.
	pub fn ai_can_drop_at(
		gs: &mut GameState,
		unit: UnitRef,
		x: i32,
		y: i32,
		passengers: bool,
	) -> bool {
		let u = unit;
		let mut walk_storage = i32::from(passengers);
		let blocked = |gs: &GameState, w: UnitRef| {
			let t = gs.scenario.map.tile_at(gs, x, y);
			let r = scenario::terrain(gs, gs.tiles[t].terrain_type());
			if r.impassable != 0 {
				return true;
			}
			Unit::has_ability(gs, w, UnitType::WHEELED as i32) && r.impassable_by_wheeled != 0
		};
		if !passengers {
			return !blocked(gs, u);
		}
		let mut walk = Stack {
			next: &mut walk_storage,
		};
		let mut slot = -1;
		let (ux, uy) = place(gs, u);
		if gs.scenario.map.in_bounds(ux, uy) {
			let tile = gs.scenario.map.tile_at(gs, ux, uy);
			slot = walk.first(gs, tile);
		}
		let id = gs.units[u].id;
		while slot != -1 {
			if let Some(w) = find_unit(gs, slot)
				&& gs.units[w].container == id
				&& blocked(gs, w)
			{
				return false;
			}
			slot = walk.after(gs);
		}
		true
	}

	/// What a strike at (x, y) is worth to the unit: the cost of the defender
	/// it would bombard, an enemy's of another race than its owner's, by its
	/// experience (half for green, twice for veteran, four times for elite)
	/// if it has an attack or a defence; none unless that is more than the
	/// unit's own cost.
	pub fn ai_strike_value(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let owner = gs.units[u].owner;
		let Some(d) = Fighter::bombard_defender(gs, u, x, y, owner, true, true) else {
			return 0;
		};
		if Unit::is_enemy_of_unit(gs, u, Some(d), false) == 0 {
			return 0;
		}
		if gs.units[d].race == player(gs, owner as u32).race {
			return 0;
		}
		let cost = |gs: &mut GameState, v: UnitRef| {
			let (owner, r#type) = (gs.units[v].owner, gs.units[v].r#type);
			Player::unit_cost(gs, owner, r#type, false)
		};
		let mut value = cost(gs, d);
		if Unit::attack_strength(gs, d) > 0 || Unit::defence_strength(gs, d) > 0 {
			match gs.units[d].experience as u32 {
				0 => value /= 2,
				2 => value += value,
				3 => value *= 4,
				_ => {}
			}
		}
		if value > cost(gs, u) { value } else { 0 }
	}

	/// What a nuclear strike on the city is worth to the unit: none for a
	/// city of no enemy's, or (with `checked`) of one its owner is not set
	/// against, or with a friend's unit or territory beside it; else its
	/// owner's people, its yields and culture, the units around it and the
	/// resources its roads reach, halved by a wonder of small flag 0x40 of
	/// its owner's, over its people of the unit's owner's race plus one.
	pub fn ai_nuke_value(gs: &mut GameState, unit: UnitRef, city: CityRef, checked: u32) -> i32 {
		let u = unit;
		let mut dx: i32 = 0;
		let mut dy: i32 = 0;
		let owner = i32::from(gs.cities[city].owner);
		let unit_owner = gs.units[u].owner;
		if !enemy(gs, u, owner) {
			return 0;
		}
		if checked as u8 != 0 {
			let attitude = Player::attitude_toward(gs, unit_owner, owner, 0);
			let map = &gs.scenario.map;
			let relations = &player(gs, unit_owner as u32).relations[owner as usize];
			if attitude != (map.height + map.width) / 2 && relations[11] <= 0 && relations[12] <= 0
			{
				return 0;
			}
		}
		let (kx, ky) = city_place(gs, city);
		let mut around = |gs: &GameState, n: i32| {
			let map = &gs.scenario.map;
			neighbor_offset(n, &mut dx, &mut dy);
			let x = map.wrap_x(kx + dx);
			let y = map.wrap_y(ky + dy);
			map.in_bounds(x, y).then_some((x, y))
		};
		for n in 1..9 {
			let Some((x, y)) = around(gs, n) else {
				continue;
			};
			let territory = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].get_territory());
			let friendly_near = if territory > 0 && !enemy(gs, u, territory) {
				true
			} else {
				let holder = holder_at(gs, x, y, unit_owner, true);
				!(holder <= 0 || enemy(gs, u, holder))
			};
			if friendly_near {
				return 0;
			}
		}
		let mut value = citizens_of_race(gs, city, owner) * 2 + 1;
		let c = &gs.cities[city];
		value = value
			+ c.yields[City::COMMERCE_NET as usize]
			+ c.culture_income * 2
			+ c.yields[City::SHIELDS_NET as usize];
		for n in 0..9 {
			let Some((x, y)) = around(gs, n) else {
				continue;
			};
			value += count_units_at(gs, x, y, 0, unit_owner, -1, -1);
			let t = gs.scenario.map.tile_at(gs, x, y);
			if gs.tiles[t].has_road(gs, 0) == 0 {
				continue;
			}
			let resource = gs.tiles[t].resource_visible_to(gs, owner);
			if resource == -1 {
				continue;
			}
			let good = scenario::resource(gs, resource);
			if good.is_strategic() {
				value += Player::strategic_value(gs, owner, resource, false, false) / 40;
			} else if good.is_luxury() {
				value += Player::luxury_value(gs, owner, resource, false, false) / 80;
			}
		}
		if Player::count_wonders_with_small_flag(gs, owner, 0x40, None) > 0 {
			value /= 2;
		}
		checked_div(
			value,
			citizens_of_race(gs, city, unit_owner) + 1,
			"Unit::ai_nuke_value",
		)
	}

	/// The cruise missiles' move function (strategy bit 5): it strikes the
	/// tile within its bombard range that its strike value gives the most, or
	/// else fortifies.
	pub fn ai_cruise_missile(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (ux, uy) = place(cx.gs, u);
		let (x, y) = best_in_range(
			cx,
			ux,
			uy,
			|gs| scenario::unit_type(gs, gs.units[u].r#type).bombard_range,
			|cx, tx, ty| Unit::ai_strike_value(cx.gs, u, tx, ty),
		);
		Unit::set_escortee(cx, u, -1);
		if x != -1 {
			Unit::bombard(cx, u, x, y);
		} else {
			Unit::set_state(cx, u, 1);
		}
	}

	/// The tactical nukes' move function (strategy bit 15): it strikes the
	/// enemy city within its bombard range of the highest nuclear value, or
	/// boards the first naval missile transport (strategy bit 17) on its
	/// tile, or else fortifies.
	pub fn ai_nuke(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (ux, uy) = place(cx.gs, u);
		let (x, y) = best_in_range(
			cx,
			ux,
			uy,
			|gs| scenario::unit_type(gs, gs.units[u].r#type).bombard_range,
			|cx, tx, ty| {
				let Some(city) = city_at(cx.gs, tx, ty) else {
					return 0;
				};
				if i32::from(cx.gs.cities[city].owner) == cx.gs.units[u].owner {
					return 0;
				}
				Unit::ai_nuke_value(cx.gs, u, city, 1)
			},
		);
		if x != -1 {
			Unit::set_escortee(cx, u, -1);
			Unit::bombard(cx, u, x, y);
			return;
		}
		let (ux, uy) = place(cx.gs, u);
		if cx.gs.scenario.map.in_bounds(ux, uy) {
			let mut next: i32 = 0;
			let t = cx.gs.scenario.map.tile_at(cx.gs, ux, uy);
			let mut id = cx.gs.tile_units.get(cx.gs.tiles[t].get_unit(), &mut next);
			while id != -1 {
				if let Some(carrier) = find_unit(cx.gs, id)
					&& strategy(cx.gs, cx.gs.units[carrier].r#type, 17)
					&& Unit::can_load(cx.gs, carrier, u)
				{
					Unit::set_escortee(cx, u, -1);
					Unit::load(cx, u, carrier);
					return;
				}
				let slot = next;
				id = cx.gs.tile_units.get(slot, &mut next);
			}
		}
		Unit::set_escortee(cx, u, -1);
		Unit::set_state(cx, u, 1);
	}

	/// The ICBMs' move function (strategy bit 16): it strikes the city of
	/// another player of the highest nuclear value anywhere, the first of the
	/// best, or else fortifies.
	pub fn ai_icbm(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (mut best, mut x, mut y) = (0, -1, -1);
		for id in 0..=cx.gs.city_list.last {
			let Some(city) = find_city(cx.gs, id) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) == cx.gs.units[u].owner {
				continue;
			}
			let value = Unit::ai_nuke_value(cx.gs, u, city, 1);
			if value > best {
				best = value;
				(x, y) = city_place(cx.gs, city);
			}
		}
		Unit::set_escortee(cx, u, -1);
		if cx.gs.scenario.map.in_bounds(x, y) {
			Unit::bombard(cx, u, x, y);
		} else {
			Unit::set_state(cx, u, 1);
		}
	}

	/// What an airdrop on (x, y) is worth to the unit: none where it (with
	/// its passengers, for an aircraft) cannot land or another holds the
	/// tile; else nearness to its owner's target city of the landmass and the
	/// free tiles around, what the tile holds (a hostile territory's in full,
	/// another's an eighth), and the flags' places. The original checks the
	/// target tile, not each neighbour, before asking the neighbours'
	/// occupiers.
	pub fn ai_airdrop_value(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let land = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].get_landmass());
		let aircraft = u32::from(scenario::unit_type(gs, gs.units[u].r#type).unit_class == 2);
		if !Unit::ai_can_drop_at(gs, u, x, y, aircraft != 0) {
			return 0;
		}
		let owner = gs.units[u].owner;
		let holder = holder_at(gs, x, y, owner, true);
		if holder != -1 && holder != owner {
			return 0;
		}
		let mut value = 0;
		let home = landmass_entry(&player(gs, owner as u32).unknown_1608, land, -1);
		if let Some(home) = gs.city_list.object(home) {
			let (hx, hy) = city_place(gs, home);
			let distance = gs.scenario.map.distance(x, y, hx, hy);
			value = checked_div(0x400, distance, "Unit::ai_airdrop_value");
			let (mut dy, mut dx) = (0, 0);
			for n in 1..9 {
				neighbor_offset(n, &mut dx, &mut dy);
				let map = &gs.scenario.map;
				let tx = map.wrap_x(dx + x);
				let ty = map.wrap_y(dy + y);
				if map.in_bounds(x, y) && combat_occupier_at(gs, tx, ty, owner, true) == -1 {
					value += 1;
				}
			}
		}
		let t = &gs.tiles[gs.scenario.map.tile_at(gs, x, y)];
		let mut worth = if t.has_railroad(gs, 0) != 0 { 0x11 } else { 1 };
		if t.has_road(gs, 0) != 0 {
			worth += 8;
		}
		if t.has_irrigation(0) != 0 {
			worth += 8;
		}
		if t.has_mine(0) != 0 {
			worth += 0x40;
		}
		if t.has_radar(0) != 0 || t.has_airfield(0) != 0 {
			worth += 0x20;
		}
		if t.has_colony() {
			worth += 0x40;
		}
		if t.get_features() & (1 << 17) != 0 {
			worth *= 2;
		}
		let resource = t.resource_visible_to(gs, holder);
		if resource != -1 && resource == t.resource_visible_to(gs, owner) {
			let good = scenario::resource(gs, resource);
			if good.is_strategic() {
				worth += 0x200;
			} else if good.is_luxury() {
				worth += 0x100;
			}
		}
		let territory = u32::from(t.get_territory());
		let o = player(gs, owner as u32);
		// Unclaimed territory is the byte 255. The original's indexed reads
		// at player+0xd30+255 and player+0xeb0+4*255 reach the last byte of
		// unknown_db0 and the byte 0xa8 of password. A territory of 32 to
		// 254 (an edited save's) is no player's that it is at war with.
		let hostile = if territory == 255 {
			(o.unknown_db0[31] as u32 >> 24) != 0 || o.password.data()[0xa8] & 0x20 != 0
		} else if territory < Player::COUNT {
			o.at_war[territory as usize] != 0 || o.contact[territory as usize] & 0x20 != 0
		} else {
			false
		};
		if !hostile {
			worth /= 8;
		}
		value += worth;
		let flags = gs.game.flags;
		if (flags & 0x1800 != 0 && count_units_at(gs, x, y, 0x12, owner, -1, -1) > 0)
			|| (flags & 0x2000 != 0
				&& u32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].has_victory_location())
					& 0xFF
					!= 0)
			|| (flags & 0x24000 != 0 && count_units_at(gs, x, y, 0x13, owner, -1, -1) > 0)
		{
			value += 0x100;
		}
		value
	}

	/// The air transports' move function. A damaged one stays (setting down
	/// what it carries); one that can airdrop drops on the tile of the most
	/// airdrop value out of danger in its range; else it rebases to its
	/// owner's defended city in range of the most value toward a target city
	/// of a landmass, staying where it is already in such a city, and sets
	/// down what it carries there.
	pub fn ai_air_transport(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let carried = |gs: &mut GameState| Unit::carried_count(gs, u);
		let set_down = |cx: &mut Cx<'_>| {
			if carried(cx.gs) > 0 {
				let (x, y) = place(cx.gs, u);
				Unit::disembark_passengers(cx, u, x, y);
			}
		};
		let stay = |cx: &mut Cx<'_>| {
			set_down(cx);
			Unit::set_escortee(cx, u, -1);
			Unit::set_state(cx, u, 1);
		};
		if cx.gs.units[u].damage > 0 {
			return stay(cx);
		}
		if Unit::can_airdrop(cx.gs, u) {
			let (ux, uy) = place(cx.gs, u);
			let (x, y) = best_in_range(
				cx,
				ux,
				uy,
				|gs| scenario::unit_type(gs, gs.units[u].r#type).operational_range,
				|cx, tx, ty| {
					if Unit::ai_air_danger_at(cx.gs, u, tx, ty) != 0 {
						return 0;
					}
					Unit::ai_airdrop_value(cx.gs, u, tx, ty)
				},
			);
			if x != -1 {
				Unit::set_escortee(cx, u, -1);
				Unit::airdrop(cx, u, x, y);
				return;
			}
		}
		let owner = cx.gs.units[u].owner;
		let here = |gs: &GameState, x: i32, y: i32| place(gs, u) == (x, y);
		let (mut best, mut tx, mut ty) = (0, -1, -1);
		let gs = &mut *cx.gs;
		for id in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, id) else {
				continue;
			};
			let (kx, ky) = city_place(gs, city);
			if i32::from(gs.cities[city].owner) != owner
				|| City::enough_defenders(gs, city) == 0
				|| !Unit::in_rebase_range(gs, u, kx, ky)
			{
				continue;
			}
			for k in 0..landmasses(gs) {
				let home = landmass_entry(&player(gs, owner as u32).unknown_1608, k, -1);
				let Some(home) = gs.city_list.object(home) else {
					continue;
				};
				let (hx, hy) = city_place(gs, home);
				let map = &gs.scenario.map;
				let dy = map.distance_y(ky, hy);
				let dx = map.distance_x(kx, hx);
				if (dx + dy) / 2 > scenario::unit_type(gs, gs.units[u].r#type).operational_range {
					continue;
				}
				if here(gs, kx, ky) {
					tx = kx;
					ty = ky;
					break;
				}
				let mut value = count_units_at(gs, kx, ky, 2, 0, -1, -1) + 1;
				value += count_units_at(gs, kx, ky, 2, 1, -1, -1);
				if count_units_at(gs, kx, ky, 2, 9, -1, -1) == 0 {
					value *= 2;
				}
				let continent = gs.scenario.map.continent(k);
				if gs.continents[continent].tile_count > 0x15 {
					value *= 2;
				}
				if value > best {
					best = value;
					tx = kx;
					ty = ky;
				}
			}
			if here(gs, tx, ty) {
				break;
			}
		}
		if !cx.gs.scenario.map.in_bounds(tx, ty) || here(cx.gs, tx, ty) {
			return stay(cx);
		}
		Unit::set_escortee(cx, u, -1);
		Unit::rebase(cx, u, tx, ty);
		set_down(cx);
	}

	/// The victory location a captive heads for in Reverse Capture the Flag
	/// (0x0044f400): of those on its landmass it may enter (its alliance's,
	/// no one's, or its owner's with at most one defender), the one of the
	/// shortest path; failing that, any it may enter, by the length the
	/// last path search left. If the first pass never searched, there is no
	/// length to reuse, and it takes none.
	pub fn ai_captive_home(cx: &mut Cx<'_>, unit: UnitRef) -> Option<MapBuildingRef> {
		let u = unit;
		let (ux, uy) = place(cx.gs, u);
		let land = cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].get_landmass();
		let mut length: i32 = 0;
		let owner = cx.gs.units[u].owner;
		let alliance = |gs: &GameState, q: i32| {
			gs.scenario
				.game_setup
				.civ_alliance(crate::state::player(gs, q as u32).race)
		};
		// The original reads the alliance of the holder's race even for none
		// (-1), from the record before the players array; the place may be
		// entered then whatever that alliance is, so none is asked here.
		let may_enter = |gs: &mut GameState, b: MapBuildingRef| {
			let (bx, by) = building_place(gs, b);
			let holder = holder_at(gs, bx, by, owner, true);
			if alliance(gs, owner) != 0 && holder != -1 {
				let theirs = alliance(gs, holder);
				if alliance(gs, owner) == theirs {
					return true;
				}
			}
			if holder == -1 {
				return true;
			}
			holder == owner && count_units_at(gs, bx, by, 3, 1, -1, -1) <= 1
		};
		let mut nearest = 9999;
		let mut searched = false;
		let mut found: Option<MapBuildingRef> = None;
		let mut id = 0;
		while id <= cx.gs.victory_location_list.last {
			let at = id;
			id += 1;
			let Some(b) = cx.gs.victory_location_list.object(at) else {
				continue;
			};
			let (bx, by) = building_place(cx.gs, b);
			if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, bx, by)].get_landmass() != land
				|| !may_enter(cx.gs, b)
			{
				continue;
			}
			let (ux, uy) = place(cx.gs, u);
			if ux == bx && uy == by {
				continue;
			}
			let direction =
				TradeNet::set_unit_path(cx, ux, uy, bx, by, Some(u), owner, 1, Some(&mut length));
			searched = true;
			if direction > 0 && length < nearest {
				nearest = length;
				found = Some(b);
			}
		}
		if found.is_some() || !searched {
			return found;
		}
		let last = length;
		for id in 0..=cx.gs.victory_location_list.last {
			let Some(b) = cx.gs.victory_location_list.object(id) else {
				continue;
			};
			if !may_enter(cx.gs, b) || place(cx.gs, u) == building_place(cx.gs, b) {
				continue;
			}
			if last < nearest {
				nearest = last;
				found = Some(b);
			}
		}
		found
	}

	/// The air defenders' move function. It guards (state 0xf) a city that
	/// needs more of them; else it rebases to its owner's defended city,
	/// carrier or guarded airbase in range of the most threat per defender,
	/// the first of the best; else, a fighter that can bombard and is not
	/// outnumbered by the threat strikes the tile of the most bombard value
	/// over its danger in its range, or guards.
	pub fn ai_air_defence(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		Unit::set_state(cx, u, 0);
		if cx.gs.units[u].damage > 0 {
			Unit::set_escortee(cx, u, -1);
			Unit::set_state(cx, u, 1);
			return;
		}
		let owner = cx.gs.units[u].owner;
		let guarding =
			|gs: &mut GameState, x: i32, y: i32| Player::units_in_state_at(gs, owner, 0xf, x, y);
		let threat = |gs: &mut GameState, x: i32, y: i32| Unit::ai_air_threat_at(gs, u, x, y);
		let (ux, uy) = place(cx.gs, u);
		if let Some(city) = city_at(cx.gs, ux, uy)
			&& City::enough_defenders(cx.gs, city) != 0
		{
			let mut need = City::is_city_or_larger(cx.gs, city) as i32;
			need = if need < 1 {
				1
			} else {
				City::is_city_or_larger(cx.gs, city) as i32
			};
			if guarding(cx.gs, ux, uy) < need {
				return air_guard(cx, u);
			}
		}
		let (mut best, mut tx, mut ty) = (0, -1, -1);
		let mut weigh = |gs: &mut GameState, x: i32, y: i32| {
			let danger = threat(gs, x, y) + 1;
			let here = place(gs, u) == (x, y);
			let guards = count_units_at(gs, x, y, 2, 7, -1, -1);
			let value = checked_div(
				danger,
				guards + if here { 0 } else { 1 },
				"Unit::ai_air_defence",
			);
			if value > best {
				best = value;
				tx = x;
				ty = y;
			}
		};
		let gs = &mut *cx.gs;
		for id in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, id) else {
				continue;
			};
			let (kx, ky) = city_place(gs, city);
			if i32::from(gs.cities[city].owner) == owner
				&& City::enough_defenders(gs, city) != 0
				&& Unit::in_rebase_range(gs, u, kx, ky)
			{
				weigh(gs, kx, ky);
			}
		}
		for id in 0..=gs.unit_list.last {
			let Some(carrier) = find_unit(gs, id) else {
				continue;
			};
			let (kx, ky) = place(gs, carrier);
			if gs.units[carrier].owner == owner
				&& Unit::can_load(gs, carrier, u)
				&& Unit::in_rebase_range(gs, u, kx, ky)
				&& Unit::escorter_here(gs, carrier) != 0
			{
				weigh(gs, kx, ky);
			}
		}
		for id in 0..=gs.airbase_list.last {
			let Some(b) = gs.airbase_list.object(id) else {
				continue;
			};
			let (bx, by) = building_place(gs, b);
			if i32::from(gs.map_buildings[b].owner()) == owner
				&& Unit::in_rebase_range(gs, u, bx, by)
				&& count_units_at(gs, bx, by, 3, 1, -1, -1) >= 2
			{
				weigh(gs, bx, by);
			}
		}
		let (ux, uy) = place(cx.gs, u);
		if cx.gs.scenario.map.in_bounds(tx, ty) && (ux != tx || uy != ty) {
			Unit::set_escortee(cx, u, -1);
			Unit::rebase(cx, u, tx, ty);
			return;
		}
		if cx.gs.units[u].status & 4 != 0 && !Unit::has_ability(cx.gs, u, 2) {
			return air_guard(cx, u);
		}
		let r#type = scenario::unit_type(cx.gs, cx.gs.units[u].r#type);
		if r#type.actions[UnitType::AIR_MISSIONS as usize] & 1 == 0 || r#type.bombard_strength <= 0
		{
			return air_guard(cx, u);
		}
		let guards = guarding(cx.gs, ux, uy);
		if threat(cx.gs, ux, uy) > guards {
			return air_guard(cx, u);
		}
		let (x, y) = best_in_range(
			cx,
			ux,
			uy,
			|gs| scenario::unit_type(gs, gs.units[u].r#type).operational_range,
			|cx, bx, by| {
				let value = Unit::ai_bombard_value(cx, u, bx, by, 1);
				let danger = Unit::ai_air_danger_at(cx.gs, u, bx, by);
				checked_div(value, danger + 1, "Unit::ai_air_defence")
			},
		);
		if x == -1 {
			return air_guard(cx, u);
		}
		strike(cx, u, x, y);
	}

	/// The bombers' move function. A damaged one fortifies. It finds the tile
	/// of the most bombard value over its danger in its range (none on a
	/// carrier, but for an ability 2 unit); rates its owner's defended
	/// cities, then carriers, then guarded airbases in its range by the
	/// fronts near the target cities of its landmasses, and rebases to the
	/// best or bombards from it; else, exposed where it is, rebases toward the
	/// enemies' nearest cities, or strikes its target or fortifies. The
	/// calls are at each original's depth: the strike's confirmation builds
	/// a popup whose destructor puts a field that may be unset, what the
	/// stack held there, into object_arena.
	pub fn ai_air_bombard(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let fortify = |cx: &mut Cx<'_>| {
			Unit::set_escortee(cx, u, -1);
			Unit::set_state(cx, u, 1);
		};
		if cx.gs.units[u].damage > 0 {
			return fortify(cx);
		}
		let (mut bx, mut by) = (-1, -1);
		if cx.gs.units[u].status & 4 == 0 || Unit::has_ability(cx.gs, u, 2) {
			let (mut dy, mut dx) = (0, 0);
			let tiles = |gs: &GameState| {
				let side = scenario::unit_type(gs, gs.units[u].r#type).operational_range * 2 + 1;
				side * side
			};
			let mut best = 0;
			let mut n = 1;
			while n < tiles(cx.gs) {
				neighbor_offset(n, &mut dx, &mut dy);
				n += 1;
				let (ux, uy) = place(cx.gs, u);
				let map = &cx.gs.scenario.map;
				let x = map.wrap_x(ux + dx);
				let y = map.wrap_y(uy + dy);
				if !map.in_bounds(x, y) {
					continue;
				}
				let value = Unit::ai_bombard_value(cx, u, x, y, 1);
				let danger = Unit::ai_air_danger_at(cx.gs, u, x, y);
				let v = checked_div(value, danger + 1, "Unit::ai_air_bombard");
				if v > best {
					best = v;
					bx = x;
					by = y;
				}
			}
		}
		let attack = |cx: &mut Cx<'_>| {
			if cx.gs.scenario.map.in_bounds(bx, by) {
				return strike(cx, u, bx, by);
			}
			fortify(cx);
		};
		let here = |gs: &GameState, x: i32, y: i32| place(gs, u) == (x, y);
		let rebase_to = |cx: &mut Cx<'_>, x: i32, y: i32| {
			Unit::set_escortee(cx, u, -1);
			Unit::rebase(cx, u, x, y);
		};
		let owner = cx.gs.units[u].owner;
		let bombers = |gs: &mut GameState, x: i32, y: i32| count_units_at(gs, x, y, 2, 6, -1, -1);
		let range = |gs: &GameState| scenario::unit_type(gs, gs.units[u].r#type).operational_range;
		// The fronts' rating of a base at (x, y), `near` its test of a city:
		// the best rating so far and its base.
		let rate = |gs: &mut GameState,
		            found: &mut (i32, i32, i32),
		            x: i32,
		            y: i32,
		            near: &dyn Fn(&GameState, CityRef) -> bool| {
			for k in 0..landmasses(gs) {
				let home = landmass_entry(&player(gs, owner as u32).unknown_1608, k, -1);
				let Some(home) = gs.city_list.object(home) else {
					continue;
				};
				if !Unit::ai_holds_near_city(gs, u, home) || !near(gs, home) {
					continue;
				}
				let count = landmass_entry(&player(gs, owner as u32).cities_on_landmass, k, 0);
				let flags = landmass_entry(&player(gs, owner as u32).unknown_1600, k, 0) as u32;
				let mut v = if flags & 2 != 0 { count + 2 } else { count + 1 };
				if flags & 1 != 0 {
					v *= 2;
				}
				let there = i32::from(here(gs, x, y));
				if there + v - bombers(gs, x, y) < 1 {
					v = 1;
				} else {
					v = v + there - bombers(gs, x, y);
				}
				if v > found.0 {
					*found = (v, x, y);
				}
			}
		};
		let within = |x: i32, y: i32| {
			move |gs: &GameState, home: CityRef| {
				let (hx, hy) = city_place(gs, home);
				let map = &gs.scenario.map;
				let dy = map.distance_y(y, hy);
				let dx = map.distance_x(x, hx);
				(dx + dy) / 2 <= range(gs)
			}
		};
		// The end of a search that found a base, which bombards its target
		// without a precision strike.
		let settle = |cx: &mut Cx<'_>, tx: i32, ty: i32| {
			if !here(cx.gs, tx, ty) {
				return rebase_to(cx, tx, ty);
			}
			if !cx.gs.scenario.map.in_bounds(bx, by) {
				return fortify(cx);
			}
			Unit::set_escortee(cx, u, -1);
			Unit::bombard(cx, u, bx, by);
		};
		let carrier_takes = |gs: &mut GameState, carrier: Option<UnitRef>| {
			let Some(carrier) = carrier else {
				return false;
			};
			let (kx, ky) = place(gs, carrier);
			gs.units[carrier].owner == owner
				&& Unit::can_load(gs, carrier, u)
				&& Unit::escorter_here(gs, carrier) != 0
				&& Unit::in_rebase_range(gs, u, kx, ky)
		};
		let mut found = (0, -1, -1);
		if cx.gs.city_list.last >= 0 {
			let gs = &mut *cx.gs;
			for id in 0..=gs.city_list.last {
				let Some(city) = find_city(gs, id) else {
					continue;
				};
				let (kx, ky) = city_place(gs, city);
				if i32::from(gs.cities[city].owner) != owner
					|| City::enough_defenders(gs, city) == 0
					|| !Unit::in_rebase_range(gs, u, kx, ky)
				{
					continue;
				}
				rate(gs, &mut found, kx, ky, &|gs: &GameState, home: CityRef| {
					let (hx, hy) = city_place(gs, home);
					gs.scenario.map.distance_sum(kx, ky, hx, hy) <= range(gs)
				});
			}
			let (_, tx, ty) = found;
			if cx.gs.scenario.map.in_bounds(tx, ty) {
				return settle(cx, tx, ty);
			}
		}
		found = (0, -1, -1);
		if cx.gs.unit_list.last >= 0 {
			let gs = &mut *cx.gs;
			for id in 0..=gs.unit_list.last {
				let carrier = find_unit(gs, id);
				if carrier_takes(gs, carrier)
					&& let Some(carrier) = carrier
				{
					let (kx, ky) = place(gs, carrier);
					rate(gs, &mut found, kx, ky, &within(kx, ky));
				}
			}
			let (_, tx, ty) = found;
			if cx.gs.scenario.map.in_bounds(tx, ty) {
				return settle(cx, tx, ty);
			}
		}
		found = (0, -1, -1);
		if cx.gs.airbase_list.last >= 0 {
			let gs = &mut *cx.gs;
			for id in 0..=gs.airbase_list.last {
				let Some(b) = gs.airbase_list.object(id) else {
					continue;
				};
				let (kx, ky) = building_place(gs, b);
				if i32::from(gs.map_buildings[b].owner()) != owner
					|| count_units_at(gs, kx, ky, 3, 1, -1, -1) <= 1
					|| !Unit::in_rebase_range(gs, u, kx, ky)
				{
					continue;
				}
				rate(gs, &mut found, kx, ky, &within(kx, ky));
			}
			let (_, tx, ty) = found;
			if cx.gs.scenario.map.in_bounds(tx, ty) {
				return settle(cx, tx, ty);
			}
		}
		let exposed = |gs: &mut GameState| {
			if !gs.scenario.map.in_bounds(bx, by) {
				return true;
			}
			let (ux, uy) = place(gs, u);
			if let Some(city) = city_at(gs, ux, uy)
				&& City::enough_defenders(gs, city) == 0
			{
				return true;
			}
			if let Some(carrier) = gs.unit_list.object(gs.units[u].container)
				&& Unit::escorter_here(gs, carrier) == 0
			{
				return true;
			}
			let t = gs.scenario.map.tile_at(gs, ux, uy);
			if gs.tiles[t].has_airfield(0) == 0 {
				return false;
			}
			let id = gs.tiles[t].get_building();
			gs.airbase_list.object(i32::from(id)).is_some_and(|b| {
				let (kx, ky) = building_place(gs, b);
				count_units_at(gs, kx, ky, 3, 1, -1, -1) < 2
			})
		};
		if exposed(cx.gs) {
			let mut nearest = 9999;
			let (mut tx, mut ty) = (-1, -1);
			let mut toward_enemies = |gs: &mut GameState, x: i32, y: i32| {
				for p in 1..32 {
					if gs.game.player_bits & bit(player(gs, p as u32).id) == 0
						|| Unit::is_enemy_of_player(gs, u, p, 0) == 0
					{
						continue;
					}
					if nearest_city(gs, x, y, p, -1, -1, -1, None).is_some()
						&& gs.nearest_city_steps < nearest
					{
						nearest = gs.nearest_city_steps;
						tx = x;
						ty = y;
					}
				}
			};
			let gs = &mut *cx.gs;
			for id in 0..=gs.city_list.last {
				let Some(city) = find_city(gs, id) else {
					continue;
				};
				if i32::from(gs.cities[city].owner) != owner {
					continue;
				}
				let (kx, ky) = city_place(gs, city);
				let there = i32::from(here(gs, kx, ky));
				if bombers(gs, kx, ky) > there + 2
					|| City::enough_defenders(gs, city) == 0
					|| !Unit::in_rebase_range(gs, u, kx, ky)
				{
					continue;
				}
				toward_enemies(gs, kx, ky);
			}
			for id in 0..=gs.unit_list.last {
				let carrier = find_unit(gs, id);
				if carrier_takes(gs, carrier)
					&& let Some(carrier) = carrier
				{
					let (kx, ky) = place(gs, carrier);
					toward_enemies(gs, kx, ky);
				}
			}
			for id in 0..=gs.airbase_list.last {
				let Some(b) = gs.airbase_list.object(id) else {
					continue;
				};
				if i32::from(gs.map_buildings[b].owner()) != owner {
					continue;
				}
				let (kx, ky) = building_place(gs, b);
				let there = i32::from(here(gs, kx, ky));
				if bombers(gs, kx, ky) > there + 2
					|| count_units_at(gs, kx, ky, 3, 1, -1, -1) <= 1
					|| !Unit::in_rebase_range(gs, u, kx, ky)
				{
					continue;
				}
				toward_enemies(gs, kx, ky);
			}
			if cx.gs.scenario.map.in_bounds(tx, ty) && !here(cx.gs, tx, ty) {
				return rebase_to(cx, tx, ty);
			}
		}
		attack(cx);
	}
}
