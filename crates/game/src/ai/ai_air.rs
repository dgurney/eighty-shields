//! The AI's air units and missiles: the threats and dangers an aircraft
//! weighs, its strikes, airdrops and rebases, the nuclear weapons' targets,
//! the captives' way home in Reverse Capture the Flag, and the move
//! functions of the cruise missiles, nuclear weapons, air transports, air
//! defenders and bombers.

use civ3_base::x86::{bit, checked_div};

use crate::ai::ai_movement::strategy;
use crate::ai::ai_player::landmass_entry;
use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at, holder_at};
use crate::map::{Civ3World, wrap_coord};
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::tile::MapBuildingRef;
use crate::unit::{Unit, UnitRef};

fn enemy(gs: &mut GameState, u: UnitRef, player: i32) -> bool {
	Unit::ai_attack_whom(gs, u, player, true)
}

fn citizens_of_race(gs: &GameState, city: CityRef, player: i32) -> i32 {
	City::count_citizens_of_race(gs, city, crate::state::player(gs, player as u32).race)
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
/// 0, in the order of neighbor_offset's (from 1), the first of the best. The
/// range is read again for each tile, as the original's loop reads it.
fn best_in_range(
	cx: &mut Cx<'_>,
	x: i32,
	y: i32,
	range: impl Fn(&GameState) -> i32,
	mut value: impl FnMut(&mut Cx<'_>, i32, i32) -> i32,
) -> Option<(i32, i32)> {
	let mut best = 0;
	let mut found = None;
	let tiles = |gs: &GameState| {
		let side = range(gs) * 2 + 1;
		side * side
	};
	let mut n = 1;
	while n < tiles(cx.gs) {
		let (dx, dy) = neighbor_offset(n);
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
			found = Some((tx, ty));
		}
	}
	found
}

fn half_distance(map: &Civ3World, x: i32, y: i32, ux: i32, uy: i32) -> i32 {
	let wraps = map.wrap_flags;
	let along = |wrap: bool, size: i32, d: i32| {
		let d = d.abs();
		if wrap && d > size / 2 { size - d } else { d }
	};
	let dx = along(wraps & Civ3World::WRAPS_X != 0, map.width, x - ux);
	let dy = along(wraps & Civ3World::WRAPS_Y != 0, map.height, y - uy);
	(dx + dy) / 2
}

/// The landmasses' count of the map, as the moves count them.
fn landmasses(gs: &GameState) -> i32 {
	gs.scenario.map.continent_count()
}

/// Where the unit fortifies its air defence: its state 0xf, its protected unit
/// let go.
fn air_guard(cx: &mut Cx<'_>, u: UnitRef) {
	Unit::set_protected_unit(cx, u, -1);
	Unit::set_orders(cx, u, Unit::AIR_SUPERIORITY);
}

/// An aircraft's strike on (x, y): a precision strike (air mission bit 4,
/// its owner knowing the tech of flag 0x80) on a city that is not its
/// owner's city of that landmass (the 0x1608 array) and is larger than size
/// 1 or has improvements of the kind its query asks, else a bombardment.
fn strike(cx: &mut Cx<'_>, u: UnitRef, x: i32, y: i32) {
	let city = city_at(cx.gs, x, y);
	let missions = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).actions
		[UnitPrototype::AIR_MISSIONS as usize];
	if missions & 0x10 != 0
		&& Unit::can_precision_bomb(cx.gs, u)
		&& let Some(city) = city
	{
		let gs = &*cx.gs;
		let (kx, ky) = city_place(gs, city);
		let land = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, kx, ky)].continent());
		let home = landmass_entry(
			player(gs, gs.units[u].owner as u32)
				.target_city_by_landmass
				.as_deref(),
			land,
			-1,
		);
		if gs.cities[city].id != home
			&& (gs.cities[city].population.size > 1 || City::has_improvements(gs, city))
		{
			Unit::set_protected_unit(cx, u, -1);
			Unit::precision_bomb(cx, u, x, y);
			return;
		}
	}
	Unit::set_protected_unit(cx, u, -1);
	Unit::bombard(cx, u, x, y);
}

impl Unit {
	/// The enemies' bombers (aircraft of some bombard strength) that the
	/// unit's owner sees and whose range reaches (x, y), by half the
	/// distances: 16 for each of an enemy's, 1 for each that is only hostile.
	pub fn ai_enemy_bombing_threat(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let owner = gs.units[u].owner;
		let mut threat = 0;
		for i in 0..=gs.unit_list.last {
			let Some(v) = find_unit(gs, i) else {
				continue;
			};
			let t = scenario::unit_type(gs, gs.units[v].r#type);
			if t.unit_class != UnitPrototype::AIR || t.bombard_strength <= 0 {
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
			if Leader::at_war_with_unit(gs, owner, v) != 0 {
				threat += 16;
			} else if Leader::at_war_or_surprise_attack_unit(gs, owner, v) {
				threat += 1;
			}
		}
		threat
	}

	/// What an aircraft risks at (x, y): 1 for a city of an enemy there with
	/// an air defence, and one more for each enemy aircraft it sees on air
	/// superiority (state 0xf) within half its range (at least 1, none for a
	/// range of 0), by half the distances.
	pub fn ai_enemy_interception_threat(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let owner = gs.units[u].owner;
		let mut danger = 0;
		if let Some(city) = city_at(gs, x, y) {
			let holder = gs.cities[city].owner;
			if i32::from(holder) != owner
				&& Unit::ai_attack_whom(gs, u, i32::from(holder), false)
				&& City::air_defence(gs, city) > 0
			{
				danger = 1;
			}
		}
		for i in 0..=gs.unit_list.last {
			let Some(v) = find_unit(gs, i) else {
				continue;
			};
			if gs.units[v].orders != Unit::AIR_SUPERIORITY {
				continue;
			}
			let t = scenario::unit_type(gs, gs.units[v].r#type);
			if t.unit_class != UnitPrototype::AIR {
				continue;
			}
			let range = t.operational_range;
			let reach = if range == 0 {
				0
			} else if range / 2 > 1 {
				range / 2
			} else {
				1
			};
			let (vx, vy) = place(gs, v);
			if half_distance(&gs.scenario.map, x, y, vx, vy) <= reach
				&& Unit::ai_attack_whom_unit(gs, u, Some(v), false)
				&& Unit::is_visible_to(gs, v, owner, 1)
			{
				danger += 1;
			}
		}
		danger
	}

	/// Whether the unit's owner holds a tile within 3 of the city on its
	/// landmass: one whose combat occupier, as the owner sees it, is the
	/// owner.
	pub fn ai_enemy_city_is_threatened(gs: &mut GameState, unit: UnitRef, city: CityRef) -> bool {
		let (kx, ky) = city_place(gs, city);
		let land = gs.tiles[gs.scenario.map.tile_at(gs, kx, ky)].continent();
		for n in 1..0x31 {
			let (dx, dy) = neighbor_offset(n);
			let map = &gs.scenario.map;
			let wraps = map.wrap_flags;
			let x = wrap_coord(kx + dx, map.width, wraps & Civ3World::WRAPS_X != 0);
			let y = wrap_coord(ky + dy, map.height, wraps & Civ3World::WRAPS_Y != 0);
			if !map.in_bounds(x, y) {
				continue;
			}
			if gs.tiles[map.tile_at(gs, x, y)].continent() != land {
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
			Unit::has_ability(gs, w, UnitPrototype::WHEELED as i32) && r.impassable_by_wheeled != 0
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
	pub fn ai_cruise_value(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let u = unit;
		let owner = gs.units[u].owner;
		let Some(d) = BattleManager::best_artillery_defender(gs, u, x, y, owner, true, true) else {
			return 0;
		};
		if !Unit::ai_attack_whom_unit(gs, u, Some(d), false) {
			return 0;
		}
		if gs.units[d].race == player(gs, owner as u32).race {
			return 0;
		}
		let cost = |gs: &mut GameState, v: UnitRef| {
			let (owner, r#type) = (gs.units[v].owner, gs.units[v].r#type);
			Leader::unit_cost(gs, owner, r#type, false)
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
	pub fn ai_nuke_value(gs: &mut GameState, unit: UnitRef, city: CityRef, checked: bool) -> i32 {
		let u = unit;
		let owner = i32::from(gs.cities[city].owner);
		let unit_owner = gs.units[u].owner;
		if !enemy(gs, u, owner) {
			return 0;
		}
		if checked {
			let attitude = Leader::ai_anger_at(gs, unit_owner, owner, false);
			let map = &gs.scenario.map;
			let relations = &player(gs, unit_owner as u32).relations[owner as usize];
			if attitude != (map.height + map.width) / 2
				&& relations[Leader::NUCLEAR_STRIKES_SUFFERED as usize] <= 0
				&& relations[Leader::NUCLEAR_STRIKES_WITNESSED as usize] <= 0
			{
				return 0;
			}
		}
		let (kx, ky) = city_place(gs, city);
		let around = |gs: &GameState, n: i32| {
			let map = &gs.scenario.map;
			let (dx, dy) = neighbor_offset(n);
			let x = map.wrap_x(kx + dx);
			let y = map.wrap_y(ky + dy);
			map.in_bounds(x, y).then_some((x, y))
		};
		for n in 1..9 {
			let Some((x, y)) = around(gs, n) else {
				continue;
			};
			let territory = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].territory());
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
		value += c.yields[City::COMMERCE_NET as usize]
			+ c.culture_income * 2
			+ c.yields[City::SHIELDS_NET as usize];
		for n in 0..9 {
			let Some((x, y)) = around(gs, n) else {
				continue;
			};
			value += count_units_at(gs, x, y, 0, unit_owner, -1, -1);
			let t = gs.scenario.map.tile_at(gs, x, y);
			if !gs.tiles[t].has_road(gs, 0) {
				continue;
			}
			let resource = gs.tiles[t].resource_visible_to(gs, owner);
			if resource == -1 {
				continue;
			}
			let good = scenario::resource(gs, resource);
			if good.is_strategic() {
				value += Leader::ai_resource_value(gs, owner, resource, false, false) / 40;
			} else if good.is_luxury() {
				value += Leader::ai_luxury_value(gs, owner, resource, false, false) / 80;
			}
		}
		if Leader::count_wonders_with_small_flag(gs, owner, 0x40, None) > 0 {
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
	pub fn ai_cruise_missile_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (ux, uy) = place(cx.gs, u);
		let target = best_in_range(
			cx,
			ux,
			uy,
			|gs| scenario::unit_type(gs, gs.units[u].r#type).bombard_range,
			|cx, tx, ty| Unit::ai_cruise_value(cx.gs, u, tx, ty),
		);
		Unit::set_protected_unit(cx, u, -1);
		if let Some((x, y)) = target {
			Unit::bombard(cx, u, x, y);
		} else {
			Unit::set_orders(cx, u, Unit::FORTIFIED);
		}
	}

	/// The tactical nukes' move function (strategy bit 15): it strikes the
	/// enemy city within its bombard range of the highest nuclear value, or
	/// boards the first naval missile transport (strategy bit 17) on its
	/// tile, or else fortifies.
	pub fn ai_tactical_nuke_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (ux, uy) = place(cx.gs, u);
		let target = best_in_range(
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
				Unit::ai_nuke_value(cx.gs, u, city, true)
			},
		);
		if let Some((x, y)) = target {
			Unit::set_protected_unit(cx, u, -1);
			Unit::bombard(cx, u, x, y);
			return;
		}
		let (ux, uy) = place(cx.gs, u);
		if cx.gs.scenario.map.in_bounds(ux, uy) {
			let mut next: i32 = 0;
			let t = cx.gs.scenario.map.tile_at(cx.gs, ux, uy);
			let mut id = cx
				.gs
				.tile_units
				.get(cx.gs.tiles[t].stack_index(), &mut next);
			while id != -1 {
				if let Some(carrier) = find_unit(cx.gs, id)
					&& strategy(cx.gs, cx.gs.units[carrier].r#type, 17)
					&& Unit::can_carry(cx.gs, carrier, u)
				{
					Unit::set_protected_unit(cx, u, -1);
					Unit::board_transport(cx, u, carrier);
					return;
				}
				let slot = next;
				id = cx.gs.tile_units.get(slot, &mut next);
			}
		}
		Unit::set_protected_unit(cx, u, -1);
		Unit::set_orders(cx, u, Unit::FORTIFIED);
	}

	/// The ICBMs' move function (strategy bit 16): it strikes the city of
	/// another player of the highest nuclear value anywhere, the first of the
	/// best, or else fortifies.
	pub fn ai_icbm_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut best = 0;
		let mut target = None;
		for id in 0..=cx.gs.city_list.last {
			let Some(city) = find_city(cx.gs, id) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) == cx.gs.units[u].owner {
				continue;
			}
			let value = Unit::ai_nuke_value(cx.gs, u, city, true);
			if value > best {
				best = value;
				target = Some(city_place(cx.gs, city));
			}
		}
		Unit::set_protected_unit(cx, u, -1);
		match target {
			Some((x, y)) if cx.gs.scenario.map.in_bounds(x, y) => Unit::bombard(cx, u, x, y),
			_ => Unit::set_orders(cx, u, Unit::FORTIFIED),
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
		let land = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].continent());
		let aircraft = scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitPrototype::AIR;
		if !Unit::ai_can_drop_at(gs, u, x, y, aircraft) {
			return 0;
		}
		let owner = gs.units[u].owner;
		let holder = holder_at(gs, x, y, owner, true);
		if holder != -1 && holder != owner {
			return 0;
		}
		let mut value = 0;
		let home = landmass_entry(
			player(gs, owner as u32).target_city_by_landmass.as_deref(),
			land,
			-1,
		);
		if let Some(home) = gs.city_list.object(home) {
			let (hx, hy) = city_place(gs, home);
			let distance = gs.scenario.map.distance(x, y, hx, hy);
			value = checked_div(0x400, distance, "Unit::ai_airdrop_value");
			for n in 1..9 {
				let (dx, dy) = neighbor_offset(n);
				let map = &gs.scenario.map;
				let tx = map.wrap_x(dx + x);
				let ty = map.wrap_y(dy + y);
				if map.in_bounds(x, y) && combat_occupier_at(gs, tx, ty, owner, true) == -1 {
					value += 1;
				}
			}
		}
		let t = &gs.tiles[gs.scenario.map.tile_at(gs, x, y)];
		let mut worth = if t.has_railroad(gs, 0) { 0x11 } else { 1 };
		if t.has_road(gs, 0) {
			worth += 8;
		}
		if t.has_irrigation(0) {
			worth += 8;
		}
		if t.has_mine(0) {
			worth += 0x40;
		}
		if t.has_radar(0) || t.has_airfield(0) {
			worth += 0x20;
		}
		if t.has_colony() {
			worth += 0x40;
		}
		if t.features() & (1 << 17) != 0 {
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
		let territory = u32::from(t.territory());
		let o = player(gs, owner as u32);
		// Unclaimed territory is the byte 255. The original's indexed reads
		// at player+0xd30+255 and player+0xeb0+4*255 reach the last byte of
		// intruder_threat and the byte 0xa8 of password. A territory of 32 to
		// 254 (an edited save's) is no player's that it is at war with.
		let hostile = if territory == 255 {
			(o.intruder_threat[31] as u32 >> 24) != 0 || o.password.data()[0xa8] & 0x20 != 0
		} else if territory < Leader::COUNT {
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
				&& gs.tiles[gs.scenario.map.tile_at(gs, x, y)].has_victory_location())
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
	pub fn ai_air_transport_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let carried = |gs: &mut GameState| Unit::current_cargo(gs, u);
		let set_down = |cx: &mut Cx<'_>| {
			if carried(cx.gs) > 0 {
				let (x, y) = place(cx.gs, u);
				Unit::unload_transport(cx, u, x, y);
			}
		};
		let stay = |cx: &mut Cx<'_>| {
			set_down(cx);
			Unit::set_protected_unit(cx, u, -1);
			Unit::set_orders(cx, u, Unit::FORTIFIED);
		};
		if cx.gs.units[u].damage > 0 {
			return stay(cx);
		}
		if Unit::can_airdrop(cx.gs, u) {
			let (ux, uy) = place(cx.gs, u);
			let target = best_in_range(
				cx,
				ux,
				uy,
				|gs| scenario::unit_type(gs, gs.units[u].r#type).operational_range,
				|cx, tx, ty| {
					if Unit::ai_enemy_interception_threat(cx.gs, u, tx, ty) != 0 {
						return 0;
					}
					Unit::ai_airdrop_value(cx.gs, u, tx, ty)
				},
			);
			if let Some((x, y)) = target {
				Unit::set_protected_unit(cx, u, -1);
				Unit::airdrop(cx, u, x, y);
				return;
			}
		}
		let owner = cx.gs.units[u].owner;
		let here = |gs: &GameState, x: i32, y: i32| place(gs, u) == (x, y);
		let mut best = 0;
		let mut base = None;
		let gs = &mut *cx.gs;
		'cities: for id in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, id) else {
				continue;
			};
			let (kx, ky) = city_place(gs, city);
			if i32::from(gs.cities[city].owner) != owner
				|| !City::ai_safe_for_aircraft(gs, city)
				|| !Unit::within_rebase_range(gs, u, kx, ky)
			{
				continue;
			}
			for k in 0..landmasses(gs) {
				let home = landmass_entry(
					player(gs, owner as u32).target_city_by_landmass.as_deref(),
					k,
					-1,
				);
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
					base = Some((kx, ky));
					break 'cities;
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
					base = Some((kx, ky));
				}
			}
		}
		let Some((tx, ty)) = base else {
			return stay(cx);
		};
		if !cx.gs.scenario.map.in_bounds(tx, ty) || here(cx.gs, tx, ty) {
			return stay(cx);
		}
		Unit::set_protected_unit(cx, u, -1);
		Unit::rebase(cx, u, tx, ty);
		set_down(cx);
	}

	/// The victory location a captive heads for in Reverse Capture the Flag
	/// (0x0044f400): of those on its landmass it may enter (its alliance's,
	/// no one's, or its owner's with at most one defender), the one of the
	/// shortest path; failing that, any it may enter, by the length the
	/// last path search left. If the first pass never searched, there is no
	/// length to reuse, and it takes none.
	pub fn ai_princess_destination(cx: &mut Cx<'_>, unit: UnitRef) -> Option<MapBuildingRef> {
		let u = unit;
		let (ux, uy) = place(cx.gs, u);
		let land = cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].continent();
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
		for id in 0..=cx.gs.victory_location_list.last {
			let Some(b) = cx.gs.victory_location_list.object(id) else {
				continue;
			};
			let (bx, by) = building_place(cx.gs, b);
			if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, bx, by)].continent() != land
				|| !may_enter(cx.gs, b)
			{
				continue;
			}
			let (ux, uy) = place(cx.gs, u);
			if ux == bx && uy == by {
				continue;
			}
			let direction =
				PathManager::compute_path(cx, ux, uy, bx, by, Some(u), owner, 1, Some(&mut length));
			searched = true;
			if direction > 0 && length < nearest {
				nearest = length;
				found = Some(b);
			}
		}
		if found.is_some() || !searched {
			return found;
		}
		// Every place weighs the same length, so the first it may enter wins
		// where that length is below the bound.
		if length >= nearest {
			return None;
		}
		for id in 0..=cx.gs.victory_location_list.last {
			let Some(b) = cx.gs.victory_location_list.object(id) else {
				continue;
			};
			if may_enter(cx.gs, b) && place(cx.gs, u) != building_place(cx.gs, b) {
				return Some(b);
			}
		}
		None
	}

	/// The air defenders' move function. It guards (state 0xf) a city that
	/// needs more of them; else it rebases to its owner's defended city,
	/// carrier or guarded airbase in range of the most threat per defender,
	/// the first of the best; else, a fighter that can bombard and is not
	/// outnumbered by the threat strikes the tile of the most bombard value
	/// over its danger in its range, or guards.
	pub fn ai_air_defense_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		Unit::set_orders(cx, u, Unit::NO_ORDERS);
		if cx.gs.units[u].damage > 0 {
			Unit::set_protected_unit(cx, u, -1);
			Unit::set_orders(cx, u, Unit::FORTIFIED);
			return;
		}
		let owner = cx.gs.units[u].owner;
		let guarding = |gs: &mut GameState, x: i32, y: i32| {
			Leader::ai_num_units_with_orders_at(gs, owner, Unit::AIR_SUPERIORITY, x, y)
		};
		let threat =
			|gs: &mut GameState, x: i32, y: i32| Unit::ai_enemy_bombing_threat(gs, u, x, y);
		let (ux, uy) = place(cx.gs, u);
		if let Some(city) = city_at(cx.gs, ux, uy)
			&& City::ai_safe_for_aircraft(cx.gs, city)
		{
			// The guards it needs are the larger of 1 and whether it is a city
			// or larger (0 or 1): always one.
			if guarding(cx.gs, ux, uy) < 1 {
				return air_guard(cx, u);
			}
		}
		let mut best = 0;
		let mut base = None;
		let mut weigh = |gs: &mut GameState, x: i32, y: i32| {
			let danger = threat(gs, x, y) + 1;
			let here = place(gs, u) == (x, y);
			let guards = count_units_at(gs, x, y, 2, 7, -1, -1);
			let value = checked_div(
				danger,
				guards + i32::from(!here),
				"Unit::ai_air_defense_move",
			);
			if value > best {
				best = value;
				base = Some((x, y));
			}
		};
		let gs = &mut *cx.gs;
		for id in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, id) else {
				continue;
			};
			let (kx, ky) = city_place(gs, city);
			if i32::from(gs.cities[city].owner) == owner
				&& City::ai_safe_for_aircraft(gs, city)
				&& Unit::within_rebase_range(gs, u, kx, ky)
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
				&& Unit::can_carry(gs, carrier, u)
				&& Unit::within_rebase_range(gs, u, kx, ky)
				&& Unit::ai_being_protected(gs, carrier)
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
				&& Unit::within_rebase_range(gs, u, bx, by)
				&& count_units_at(gs, bx, by, 3, 1, -1, -1) >= 2
			{
				weigh(gs, bx, by);
			}
		}
		let (ux, uy) = place(cx.gs, u);
		if let Some((tx, ty)) = base
			&& cx.gs.scenario.map.in_bounds(tx, ty)
			&& (ux != tx || uy != ty)
		{
			Unit::set_protected_unit(cx, u, -1);
			Unit::rebase(cx, u, tx, ty);
			return;
		}
		if cx.gs.units[u].status & 4 != 0 && !Unit::has_ability(cx.gs, u, 2) {
			return air_guard(cx, u);
		}
		let r#type = scenario::unit_type(cx.gs, cx.gs.units[u].r#type);
		if r#type.actions[UnitPrototype::AIR_MISSIONS as usize] & 1 == 0
			|| r#type.bombard_strength <= 0
		{
			return air_guard(cx, u);
		}
		let guards = guarding(cx.gs, ux, uy);
		if threat(cx.gs, ux, uy) > guards {
			return air_guard(cx, u);
		}
		let target = best_in_range(
			cx,
			ux,
			uy,
			|gs| scenario::unit_type(gs, gs.units[u].r#type).operational_range,
			|cx, bx, by| {
				let value = Unit::ai_artillery_value(cx, u, bx, by);
				if value <= 0 {
					return 0;
				}
				let danger = Unit::ai_enemy_interception_threat(cx.gs, u, bx, by);
				checked_div(value, danger + 1, "Unit::ai_air_defense_move")
			},
		);
		let Some((x, y)) = target else {
			return air_guard(cx, u);
		};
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
	pub fn ai_air_bombard_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let fortify = |cx: &mut Cx<'_>| {
			Unit::set_protected_unit(cx, u, -1);
			Unit::set_orders(cx, u, Unit::FORTIFIED);
		};
		if cx.gs.units[u].damage > 0 {
			return fortify(cx);
		}
		let mut target = None;
		if cx.gs.units[u].status & 4 == 0 || Unit::has_ability(cx.gs, u, 2) {
			let tiles = |gs: &GameState| {
				let side = scenario::unit_type(gs, gs.units[u].r#type).operational_range * 2 + 1;
				side * side
			};
			let mut best = 0;
			let mut n = 1;
			while n < tiles(cx.gs) {
				let (dx, dy) = neighbor_offset(n);
				n += 1;
				let (ux, uy) = place(cx.gs, u);
				let map = &cx.gs.scenario.map;
				let x = map.wrap_x(ux + dx);
				let y = map.wrap_y(uy + dy);
				if !map.in_bounds(x, y) {
					continue;
				}
				let value = Unit::ai_artillery_value(cx, u, x, y);
				// Danger can only lower a positive score, and ties keep
				// the first target. Most tiles offer nothing to bombard.
				if value <= best {
					continue;
				}
				let danger = Unit::ai_enemy_interception_threat(cx.gs, u, x, y);
				let v = checked_div(value, danger + 1, "Unit::ai_air_bombard_move");
				if v > best {
					best = v;
					target = Some((x, y));
				}
			}
		}
		let attack = |cx: &mut Cx<'_>| {
			if let Some((bx, by)) = target {
				return strike(cx, u, bx, by);
			}
			fortify(cx);
		};
		let here = |gs: &GameState, x: i32, y: i32| place(gs, u) == (x, y);
		let rebase_to = |cx: &mut Cx<'_>, x: i32, y: i32| {
			Unit::set_protected_unit(cx, u, -1);
			Unit::rebase(cx, u, x, y);
		};
		let owner = cx.gs.units[u].owner;
		let bombers = |gs: &mut GameState, x: i32, y: i32| count_units_at(gs, x, y, 2, 6, -1, -1);
		let range = |gs: &GameState| scenario::unit_type(gs, gs.units[u].r#type).operational_range;
		// The fronts' rating of a base at (x, y), `near` its test of a city:
		// the best rating so far and its base.
		let rate = |gs: &mut GameState,
		            found: &mut (i32, Option<(i32, i32)>),
		            x: i32,
		            y: i32,
		            near: &dyn Fn(&GameState, CityRef) -> bool| {
			for k in 0..landmasses(gs) {
				let home = landmass_entry(
					player(gs, owner as u32).target_city_by_landmass.as_deref(),
					k,
					-1,
				);
				let Some(home) = gs.city_list.object(home) else {
					continue;
				};
				if !Unit::ai_enemy_city_is_threatened(gs, u, home) || !near(gs, home) {
					continue;
				}
				let p = player(gs, owner as u32);
				let count = landmass_entry(p.cities_on_landmass.as_deref(), k, 0);
				let flags = landmass_entry(p.landmass_flags.as_deref(), k, 0) as u32;
				let mut v = if flags & 2 != 0 { count + 2 } else { count + 1 };
				if flags & 1 != 0 {
					v *= 2;
				}
				let there = i32::from(here(gs, x, y));
				if there + v - bombers(gs, x, y) < 1 {
					v = 1;
				} else {
					v += there - bombers(gs, x, y);
				}
				if v > found.0 {
					*found = (v, Some((x, y)));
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
		let settle = |cx: &mut Cx<'_>, found: (i32, Option<(i32, i32)>)| {
			let (_, Some((tx, ty))) = found else {
				return false;
			};
			if !cx.gs.scenario.map.in_bounds(tx, ty) {
				return false;
			}
			if !here(cx.gs, tx, ty) {
				rebase_to(cx, tx, ty);
			} else if let Some((bx, by)) = target {
				Unit::set_protected_unit(cx, u, -1);
				Unit::bombard(cx, u, bx, by);
			} else {
				fortify(cx);
			}
			true
		};
		let carrier_takes = |gs: &mut GameState, carrier: Option<UnitRef>| {
			let Some(carrier) = carrier else {
				return false;
			};
			let (kx, ky) = place(gs, carrier);
			gs.units[carrier].owner == owner
				&& Unit::can_carry(gs, carrier, u)
				&& Unit::ai_being_protected(gs, carrier)
				&& Unit::within_rebase_range(gs, u, kx, ky)
		};
		let mut found = (0, None);
		let gs = &mut *cx.gs;
		for id in 0..=gs.city_list.last {
			let Some(city) = find_city(gs, id) else {
				continue;
			};
			let (kx, ky) = city_place(gs, city);
			if i32::from(gs.cities[city].owner) != owner
				|| !City::ai_safe_for_aircraft(gs, city)
				|| !Unit::within_rebase_range(gs, u, kx, ky)
			{
				continue;
			}
			rate(gs, &mut found, kx, ky, &|gs: &GameState, home: CityRef| {
				let (hx, hy) = city_place(gs, home);
				gs.scenario.map.distance_sum(kx, ky, hx, hy) <= range(gs)
			});
		}
		if settle(cx, found) {
			return;
		}
		found = (0, None);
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
		if settle(cx, found) {
			return;
		}
		found = (0, None);
		let gs = &mut *cx.gs;
		for id in 0..=gs.airbase_list.last {
			let Some(b) = gs.airbase_list.object(id) else {
				continue;
			};
			let (kx, ky) = building_place(gs, b);
			if i32::from(gs.map_buildings[b].owner()) != owner
				|| count_units_at(gs, kx, ky, 3, 1, -1, -1) <= 1
				|| !Unit::within_rebase_range(gs, u, kx, ky)
			{
				continue;
			}
			rate(gs, &mut found, kx, ky, &within(kx, ky));
		}
		if settle(cx, found) {
			return;
		}
		let exposed = |gs: &mut GameState| {
			if target.is_none() {
				return true;
			}
			let (ux, uy) = place(gs, u);
			if let Some(city) = city_at(gs, ux, uy)
				&& !City::ai_safe_for_aircraft(gs, city)
			{
				return true;
			}
			if let Some(carrier) = gs.unit_list.object(gs.units[u].container)
				&& !Unit::ai_being_protected(gs, carrier)
			{
				return true;
			}
			let t = gs.scenario.map.tile_at(gs, ux, uy);
			if !gs.tiles[t].has_airfield(0) {
				return false;
			}
			let id = gs.tiles[t].satellite_index();
			gs.airbase_list.object(i32::from(id)).is_some_and(|b| {
				let (kx, ky) = building_place(gs, b);
				count_units_at(gs, kx, ky, 3, 1, -1, -1) < 2
			})
		};
		if exposed(cx.gs) {
			let mut nearest = 9999;
			let mut base = None;
			let mut toward_enemies = |gs: &mut GameState, x: i32, y: i32| {
				for p in 1..32 {
					if gs.game.active_players & bit(player(gs, p as u32).id) == 0
						|| !Unit::ai_attack_whom(gs, u, p, false)
					{
						continue;
					}
					if nearest_city(gs, x, y, p, -1, -1, -1, None).is_some()
						&& gs.nearest_city_steps < nearest
					{
						nearest = gs.nearest_city_steps;
						base = Some((x, y));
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
					|| !City::ai_safe_for_aircraft(gs, city)
					|| !Unit::within_rebase_range(gs, u, kx, ky)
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
					|| !Unit::within_rebase_range(gs, u, kx, ky)
				{
					continue;
				}
				toward_enemies(gs, kx, ky);
			}
			if let Some((tx, ty)) = base
				&& cx.gs.scenario.map.in_bounds(tx, ty)
				&& !here(cx.gs, tx, ty)
			{
				return rebase_to(cx, tx, ty);
			}
		}
		attack(cx);
	}
}
