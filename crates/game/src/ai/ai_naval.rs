//! The AI's ships: the move functions of the carriers, the naval missile
//! transports, the warships (naval power) and the naval transports.

use civ3_base::x86::checked_div;

use crate::ai::ai_city_sites::SiteClaims;
use crate::ai::ai_movement::{path_turns, strategy};
use crate::ai::ai_player::landmass_entry;
use crate::ai::ai_units::landmass_tiles;
use crate::battle_manager::BattleManager;
use crate::biq::{building::Building, tech::Tech, unit_type::UnitPrototype};
use crate::city::{City, CityRef};
use crate::game::{Game, clamp_int};
use crate::map::map::{city_at, first_unit_at, neighbor_offset};
use crate::map::map_queries::{military_owner_at, nearest_city};
use crate::map::occupancy::{combat_occupier_at, count_units_at, count_units_in_stack, holder_at};
use crate::map::{Civ3World, TileCoords};
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::tile::MapBuildingRef;
use crate::unit::{Unit, UnitRef};

fn place(gs: &GameState, unit: UnitRef) -> (i32, i32) {
	(gs.units[unit].x, gs.units[unit].y)
}

fn city_place(gs: &GameState, city: CityRef) -> (i32, i32) {
	(i32::from(gs.cities[city].x), i32::from(gs.cities[city].y))
}

fn landmass_at(gs: &GameState, x: i32, y: i32) -> i16 {
	gs.tiles[gs.scenario.map.tile_at(gs, x, y)].continent()
}

/// The landmasses' count of the map, as the moves count them.
fn landmasses(gs: &GameState) -> i32 {
	gs.scenario.map.continent_count()
}

/// The unit's path from where it stands, with its owner's flags, its
/// length where the original asks for it.
fn path_with(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	x: i32,
	y: i32,
	flags: u32,
	length: Option<&mut i32>,
) -> i32 {
	let (ux, uy) = place(cx.gs, unit);
	let owner = cx.gs.units[unit].owner;
	PathManager::compute_path(cx, ux, uy, x, y, Some(unit), owner, flags, length)
}

fn path(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, flags: u32, length: &mut i32) -> i32 {
	path_with(cx, unit, x, y, flags, Some(length))
}

/// The same, where the original passes no length.
fn path_only(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, flags: u32) -> i32 {
	path_with(cx, unit, x, y, flags, None)
}

/// Whether (x, y) is a flags' place the unit's owner guards: a unit of
/// filter 0x12 in a regicide game (0x1800), a victory location (0x2000),
/// filter 0x13 in a flag game.
fn flag_place(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
	let owner = gs.units[unit].owner;
	if gs.game.flags & 0x1800 != 0 && count_units_at(gs, x, y, 0x12, owner, -1, -1) > 0 {
		return true;
	}
	if gs.game.flags & 0x2000 != 0
		&& gs.tiles[gs.scenario.map.tile_at(gs, x, y)].has_victory_location()
	{
		return true;
	}
	gs.game.flags & 0x24000 != 0 && count_units_at(gs, x, y, 0x13, owner, -1, -1) > 0
}

/// An unguarded tile's worth for an attack: a quarter, a half where a
/// military unit holds it, as it is where a unit of combat stands.
fn unguarded(gs: &mut GameState, unit: UnitRef, x: i32, y: i32, value: i32) -> i32 {
	let owner = gs.units[unit].owner;
	if combat_occupier_at(gs, x, y, owner, true) != -1 {
		return value;
	}
	if military_owner_at(gs, x, y, owner, true) == -1 {
		value / 4
	} else {
		value / 2
	}
}

/// A player's count of units by strategy, or in production.
fn by_strategy(gs: &GameState, player_slot: i32, s: usize) -> i16 {
	player(gs, player_slot as u32).units_by_strategy[s]
}

fn in_production(gs: &GameState, player_slot: i32, s: usize) -> i16 {
	player(gs, player_slot as u32).units_in_production[s]
}

/// Whether the ship would rather fight: none of its owner's units of
/// strategy 8 (naval power) built or building, and itself a fighter that
/// carries nothing.
fn would_fight(gs: &mut GameState, unit: UnitRef) -> bool {
	let owner = gs.units[unit].owner;
	by_strategy(gs, owner, 8) == 0
		&& in_production(gs, owner, 8) == 0
		&& Unit::attack_strength(gs, unit) > 0
		&& Unit::defence_strength(gs, unit) > 0
		&& !Unit::has_cargo(gs, unit)
}

/// The best tile of a search, its value and place.
struct Best {
	value: i32,
	x: i32,
	y: i32,
}

impl Best {
	fn new(value: i32) -> Self {
		Best {
			value,
			x: -1,
			y: -1,
		}
	}
}

impl Unit {
	/// The carriers' move function. The shortest range of its owner's
	/// bombers decides how near it must come: with bombers, it heads for the
	/// nearest empty tile of its sea within that range of a target city its
	/// owner holds a tile near, or of the nearest enemy city on its sea,
	/// fortifying once in range; else it fights as a warship, or waits.
	pub fn ai_naval_carrier_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let sea = Unit::ai_water_continent(cx.gs, unit);
		let owner = cx.gs.units[unit].owner;
		let mut range = 0x16a;
		for unit_type in 0..cx.gs.scenario.unit_type_count {
			let counted = player(cx.gs, owner as u32)
				.unit_type_counts
				.as_deref()
				.and_then(|counts| counts.get(unit_type as usize))
				.copied()
				.unwrap_or(0);
			if strategy(cx.gs, unit_type, 6)
				&& counted > 0
				&& scenario::unit_type(cx.gs, unit_type).operational_range <= range
			{
				range = scenario::unit_type(cx.gs, unit_type).operational_range;
			}
		}
		let fortify = |cx: &mut Cx<'_>| {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::FORTIFIED);
		};
		// Seek shelter before falling back to fortification.
		let wait = |cx: &mut Cx<'_>| {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::GO_TO_NEAREST_CITY);
			if Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS {
				return;
			}
			fortify(cx);
		};
		let go = |cx: &mut Cx<'_>, direction: i32| {
			if direction <= 0 {
				return wait(cx);
			}
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
		};
		if Unit::ai_wait_for_protector(cx, unit) {
			return;
		}
		let next = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if next > 0 {
			Unit::ai_move_unit(cx, unit, next, false);
			return;
		}
		if next < 0 {
			return wait(cx);
		}
		if cx.gs.units[unit].damage > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::HEAL);
			if Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS {
				return;
			}
		}
		if Unit::ai_wait_for_protector_to_heal(cx, unit) {
			return;
		}
		let mut length: i32 = 0;
		let (mut dy, mut dx) = (0, 0);
		let bombers = |gs: &GameState| by_strategy(gs, owner, 6) > 0;
		let mut best = Best::new(9999);
		// The nearest empty tile of its sea within the range of (x, y) by the
		// path's length.
		let mut near = |cx: &mut Cx<'_>, best: &mut Best, length: &mut i32, x: i32, y: i32| {
			let side = range * 2 + 1;
			let tiles = side * side;
			for n in 1..tiles {
				(dx, dy) = neighbor_offset(n);
				let map = &cx.gs.scenario.map;
				let nx = map.wrap_x(x + dx);
				let ny = map.wrap_y(y + dy);
				if !map.in_bounds(nx, ny) {
					continue;
				}
				if i32::from(landmass_at(cx.gs, nx, ny)) != sea
					|| count_units_at(cx.gs, nx, ny, 2, 0xb, -1, -1) != 0
				{
					continue;
				}
				if path(cx, unit, nx, ny, 1, length) > 0 && *length < best.value {
					*best = Best {
						value: *length,
						x: nx,
						y: ny,
					};
				}
			}
		};
		let head = |cx: &mut Cx<'_>, best: &Best| path_only(cx, unit, best.x, best.y, 0x101);
		if bombers(cx.gs) {
			for k in 0..landmasses(cx.gs) {
				if landmass_entry(player(cx.gs, owner as u32).landmass_flags.as_deref(), k, 0)
					as u32
					& 2
					== 0
				{
					continue;
				}
				let home = landmass_entry(
					player(cx.gs, owner as u32)
						.target_city_by_landmass
						.as_deref(),
					k,
					-1,
				);
				let Some(home) = cx.gs.city_list.object(home) else {
					continue;
				};
				if !Unit::ai_enemy_city_is_threatened(cx.gs, unit, home) {
					continue;
				}
				let (ux, uy) = place(cx.gs, unit);
				let (hx, hy) = city_place(cx.gs, home);
				let map = &cx.gs.scenario.map;
				let far_y = map.distance_y(uy, hy);
				let far_x = map.distance_x(ux, hx);
				if (far_x + far_y) / 2 <= range {
					return fortify(cx);
				}
				near(cx, &mut best, &mut length, hx, hy);
			}
			if cx.gs.scenario.map.in_bounds(best.x, best.y) {
				let d = head(cx, &best);
				if d != 0 {
					return go(cx, d);
				}
			}
		}
		if bombers(cx.gs) {
			best.value = 9999;
			let mut target: Option<CityRef> = None;
			for id in 0..=cx.gs.city_list.last {
				let Some(city) = find_city(cx.gs, id) else {
					continue;
				};
				let city_owner = usize::from(cx.gs.cities[city].owner);
				let me = player(cx.gs, owner as u32);
				if (me.at_war[city_owner] == 0 && me.contact[city_owner] & 0x20 == 0)
					|| !City::on_sea(cx.gs, city, sea)
				{
					continue;
				}
				let (ux, uy) = place(cx.gs, unit);
				let (kx, ky) = city_place(cx.gs, city);
				let map = &cx.gs.scenario.map;
				let ax = map.distance_x(ux, kx);
				let far_x = if ax < 0 { 0 - ax } else { ax };
				let ay = map.distance_y(uy, ky);
				let far_y = if ay < 0 { 0 - ay } else { ay };
				let larger = if far_x > far_y { far_x } else { far_y };
				let smaller = if far_x < far_y { far_x } else { far_y };
				let d = larger - ((far_y + far_x) / 2 - smaller + 1) / 2;
				length = d;
				if d < best.value {
					best.value = d;
					target = Some(city);
				}
			}
			if let Some(target) = target {
				let (ux, uy) = place(cx.gs, unit);
				let (kx, ky) = city_place(cx.gs, target);
				let map = &cx.gs.scenario.map;
				let far_x = map.distance_x(ux, kx);
				let far_y = map.distance_y(uy, ky);
				if (far_y + far_x) / 2 <= range {
					return fortify(cx);
				}
				best = Best::new(9999);
				near(cx, &mut best, &mut length, kx, ky);
				if cx.gs.scenario.map.in_bounds(best.x, best.y) {
					let d = head(cx, &best);
					if d != 0 {
						return go(cx, d);
					}
				}
			}
		}
		if would_fight(cx.gs, unit) {
			Unit::ai_naval_power_move(cx, unit);
			return;
		}
		wait(cx);
	}

	/// The naval missile transports' move function. The shortest range of
	/// its missiles decides how near it must come. Empty, it heads for its
	/// owner's city on its sea with missiles and no other such transport;
	/// loaded, for the tile of its sea in range of the city of the highest
	/// nuclear value (first of the cities its owner is set against), where it
	/// wakes its missiles; else it fights as a warship, or wanders.
	pub fn ai_naval_missile_transport_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let sea = Unit::ai_water_continent(cx.gs, unit);
		let mut length: i32 = 0;
		let mut next_slot: i32 = 0;
		let mut range = 0x16a;
		let (ux, uy) = place(cx.gs, unit);
		let id = cx.gs.units[unit].id;
		let mut at = first_unit_at(cx.gs, ux, uy, &mut next_slot);
		while at != -1 {
			if let Some(m) = find_unit(cx.gs, at)
				&& cx.gs.units[m].container == id
				&& scenario::unit_type(cx.gs, cx.gs.units[m].r#type).bombard_range <= range
			{
				range = scenario::unit_type(cx.gs, cx.gs.units[m].r#type).bombard_range;
			}
			let slot = next_slot;
			at = cx.gs.tile_units.get(slot, &mut next_slot);
		}
		let owner = cx.gs.units[unit].owner;
		let stay = |cx: &mut Cx<'_>| {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::FORTIFIED);
		};
		let wait = |cx: &mut Cx<'_>| {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::GO_TO_NEAREST_CITY);
			if Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS {
				return;
			}
			stay(cx);
		};
		let wander = |cx: &mut Cx<'_>| {
			if !Unit::has_cargo(cx.gs, unit) {
				return wait(cx);
			}
			let mut best = Best::new(0);
			for n in 1..9 {
				let (dx, dy) = neighbor_offset(n);
				let (ux, uy) = place(cx.gs, unit);
				let map = &cx.gs.scenario.map;
				let x = map.wrap_x(dx + ux);
				let y = map.wrap_y(uy + dy);
				if !map.in_bounds(x, y) || i32::from(landmass_at(cx.gs, x, y)) != sea {
					continue;
				}
				let holder = holder_at(cx.gs, x, y, owner, true);
				if holder != -1 && holder != owner {
					continue;
				}
				let draw = cx.gs.game.random.draw(0x100) & 0xFFFF;
				if draw > best.value {
					best = Best { value: draw, x, y };
				}
			}
			if !cx.gs.scenario.map.in_bounds(best.x, best.y) {
				return wait(cx);
			}
			let game = &cx.gs.game;
			if game.ai_patrol == 0 || (cx.gs.units[unit].id as u32 ^ !(game.turn as u32)) & 1 == 0 {
				return stay(cx);
			}
			let d = path_only(cx, unit, best.x, best.y, 0x81);
			if d <= 0 {
				return wait(cx);
			}
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, d, true);
		};
		// The end of a go-to that leads somewhere or nowhere.
		let go = |cx: &mut Cx<'_>, d: i32| {
			if d <= 0 {
				return wander(cx);
			}
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, d, false);
		};
		if Unit::ai_wait_for_protector(cx, unit) {
			return;
		}
		let next = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if next > 0 {
			Unit::ai_move_unit(cx, unit, next, false);
			return;
		}
		if next < 0 {
			return wander(cx);
		}
		if cx.gs.units[unit].damage > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::HEAL);
			if Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS {
				return;
			}
		}
		if Unit::ai_wait_for_protector_to_heal(cx, unit) {
			return;
		}
		let head = |cx: &mut Cx<'_>, x: i32, y: i32| path_only(cx, unit, x, y, 0x101);
		if !Unit::has_cargo(cx.gs, unit) {
			let (ux, uy) = place(cx.gs, unit);
			let here = city_at(cx.gs, ux, uy);
			let mut best = 9999;
			let mut found: Option<CityRef> = None;
			for k in 0..landmasses(cx.gs) {
				for id in 0..=cx.gs.city_list.last {
					let Some(city) = find_city(cx.gs, id) else {
						continue;
					};
					if i32::from(cx.gs.cities[city].owner) != owner {
						continue;
					}
					let (kx, ky) = city_place(cx.gs, city);
					let ours = i32::from(Some(city) == here);
					if i32::from(landmass_at(cx.gs, kx, ky)) != k
						|| !City::on_sea(cx.gs, city, sea)
						|| count_units_at(cx.gs, kx, ky, 2, 0xf, -1, -1) <= 0
						|| count_units_at(cx.gs, kx, ky, 2, 0x11, -1, -1) != ours
					{
						continue;
					}
					if Some(city) == here {
						found = here;
						break;
					}
					if path(cx, unit, kx, ky, 1, &mut length) > 0 && length < best {
						best = length;
						found = Some(city);
					}
				}
			}
			if let Some(found) = found {
				if Some(found) == here {
					return stay(cx);
				}
				let (kx, ky) = city_place(cx.gs, found);
				let d = head(cx, kx, ky);
				if d != 0 {
					return go(cx, d);
				}
			}
		}
		if Unit::has_cargo(cx.gs, unit) {
			for pass in 0..2 {
				let mut most = 0;
				let mut best = Best::new(9999);
				for id in 0..=cx.gs.city_list.last {
					let Some(city) = find_city(cx.gs, id) else {
						continue;
					};
					let value = Unit::ai_nuke_value(cx.gs, unit, city, pass == 0);
					if value <= most {
						continue;
					}
					let (ux, uy) = place(cx.gs, unit);
					let (kx, ky) = city_place(cx.gs, city);
					let map = &cx.gs.scenario.map;
					let far_y = map.distance_y(uy, ky);
					let far_x = map.distance_x(ux, kx);
					if (far_x + far_y) / 2 <= range {
						most = value;
						best = Best {
							value: 0,
							x: ux,
							y: uy,
						};
						continue;
					}
					let side = range * 2 + 1;
					let tiles = side * side;
					for n in 1..tiles {
						let (dx, dy) = neighbor_offset(n);
						let map = &cx.gs.scenario.map;
						let x = map.wrap_x(kx + dx);
						let y = map.wrap_y(ky + dy);
						if !map.in_bounds(x, y)
							|| i32::from(landmass_at(cx.gs, x, y)) != sea
							|| count_units_at(cx.gs, x, y, 2, 0x11, -1, -1) != 0
						{
							continue;
						}
						if path(cx, unit, x, y, 1, &mut length) > 0 && length < best.value {
							best = Best {
								value: length,
								x,
								y,
							};
							most = value;
						}
					}
				}
				if !cx.gs.scenario.map.in_bounds(best.x, best.y) {
					continue;
				}
				if place(cx.gs, unit) == (best.x, best.y) {
					Unit::wake_cargo(cx, unit);
					return stay(cx);
				}
				let d = head(cx, best.x, best.y);
				if d != 0 {
					return go(cx, d);
				}
				break;
			}
		}
		if by_strategy(cx.gs, owner, 8) == 0
			&& in_production(cx.gs, owner, 8) == 0
			&& Unit::attack_strength(cx.gs, unit) > 0
			&& Unit::defence_strength(cx.gs, unit) > 0
			&& !Unit::has_cargo(cx.gs, unit)
		{
			Unit::ai_naval_power_move(cx, unit);
			return;
		}
		wander(cx);
	}

	/// The warships' move function. On a carrier (but for ability 2) it
	/// fortifies at a chokepoint or by a besieged home city, else waits.
	/// It fortifies while healing. Otherwise it seeks a unit to protect, attacks the most
	/// vulnerable enemy tile of its sea near, bombards, guards a chokepoint
	/// of its own or the sea by a blockaded home city, sails into bombard
	/// range of one, of a coast it can bombard, explores an uncharted sea, or
	/// heads for the nearest vulnerable enemy tile of its sea; with nothing
	/// to do it patrols toward its owner's cities near, or waits.
	pub fn ai_naval_power_move(cx: &mut Cx<'_>, ship: UnitRef) {
		const FUNCTION: &str = "unit_ai_naval_power_move";
		let sea = Unit::ai_water_continent(cx.gs, ship);
		let owner = cx.gs.units[ship].owner;
		let mut attack_length: i32 = 0;
		let mut length: i32 = 0;
		let land_of = |gs: &GameState, x: i32, y: i32| i32::from(landmass_at(gs, x, y));
		let ability = |gs: &GameState, a: i32| Unit::has_ability(gs, ship, a);
		let enemy0 = |gs: &mut GameState, player_slot: i32| {
			Unit::ai_attack_whom(gs, ship, player_slot, false)
		};
		let fortify = |cx: &mut Cx<'_>| {
			Unit::set_protected_unit(cx, ship, -1);
			Unit::set_orders(cx, ship, Unit::FORTIFIED);
		};
		// If the unit keeps the order it has finished its turn, even if it
		// took no action this time.
		let try_orders = |cx: &mut Cx<'_>, orders: i32| {
			Unit::set_protected_unit(cx, ship, -1);
			Unit::set_orders(cx, ship, orders);
			Unit::ai_action(cx, ship) || cx.gs.units[ship].orders != Unit::NO_ORDERS
		};
		let wait = |cx: &mut Cx<'_>| {
			if !try_orders(cx, Unit::GO_TO_NEAREST_CITY) {
				fortify(cx);
			}
		};
		// The neighbour n of (x, y) by neighbor_offset, wrapped and cut to 16
		// bits as the code keeps it, if it is on the map.
		let around = |gs: &GameState, n: i32, x: i32, y: i32| {
			let map = &gs.scenario.map;
			let (dx, dy) = neighbor_offset(n);
			let nx = map.wrap_x(x + dx) & 0xFFFF;
			let ny = map.wrap_y(dy + y) & 0xFFFF;
			(nx < map.width && ny < map.height).then_some((nx, ny))
		};
		let tiles_in = |range: i32| {
			let side = range * 2 + 1;
			side * side
		};
		let bombard_range =
			|gs: &GameState| scenario::unit_type(gs, gs.units[ship].r#type).bombard_range;
		let bombards = |gs: &GameState| {
			scenario::unit_type(gs, gs.units[ship].r#type).bombard_strength > 0 && !ability(gs, 3)
		};
		let home_of = |gs: &GameState, k: i32| {
			let home = landmass_entry(
				player(gs, owner as u32).target_city_by_landmass.as_deref(),
				k,
				-1,
			);
			gs.city_list.object(home)
		};
		// Whether a city at the tile is its owner's city of its landmass and
		// the owner holds a tile near it.
		let besieged_home = |gs: &mut GameState, x: i32, y: i32| {
			let Some(city) = city_at(gs, x, y) else {
				return false;
			};
			let id = gs.cities[city].id;
			let (kx, ky) = city_place(gs, city);
			id == landmass_entry(
				player(gs, owner as u32).target_city_by_landmass.as_deref(),
				land_of(gs, kx, ky),
				-1,
			) && Unit::ai_enemy_city_is_threatened(gs, ship, city)
		};
		let only = |gs: &mut GameState, filter: u32| {
			count_units_in_stack(gs, Some(ship), filter, -1, 1, -1)
		};
		let here = |gs: &GameState, x: i32, y: i32| place(gs, ship) == (x, y);
		// The map's tiles by index, as the code finds a tile's coordinates.
		let tile_xy = |gs: &GameState, i: i32| {
			let half = gs.scenario.map.width >> 1;
			let y = checked_div(i & 0xFFFF, half, FUNCTION);
			let x = (y & 1) + (i & 0xFFFF) % half * 2;
			(x, y)
		};
		let own_territory = |gs: &mut GameState, x: i32, y: i32| {
			let t = i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].territory());
			t == 0 || t == owner || enemy0(gs, t)
		};

		let (ux, uy) = place(cx.gs, ship);
		if cx.gs.units[ship].status & 4 != 0 && !ability(cx.gs, 2) {
			if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].is_chokepoint() {
				return fortify(cx);
			}
			if !ability(cx.gs, 7) {
				for n in 1..9 {
					if let Some((x, y)) = around(cx.gs, n, ux, uy)
						&& besieged_home(cx.gs, x, y)
					{
						return fortify(cx);
					}
				}
			}
			if bombards(cx.gs) {
				let mut n = 1;
				while n < tiles_in(bombard_range(cx.gs)) {
					if let Some((x, y)) = around(cx.gs, n, ux, uy)
						&& besieged_home(cx.gs, x, y)
					{
						return fortify(cx);
					}
					n += 1;
				}
			}
			return wait(cx);
		}
		if Unit::can_heal_at(cx.gs, ship, ux, uy) && cx.gs.units[ship].damage > 0 {
			return fortify(cx);
		}
		// The end of a go-to: a step where it leads somewhere, a wander where
		// it leads nowhere.
		let mut direction = i32::from(Unit::pop_next_move(cx, ship) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, ship, direction, false);
			return;
		}
		let mut decide = |cx: &mut Cx<'_>| -> i32 {
			// Criteria for units to protect: loaded, away from a city and slower,
			// then with fewer of these.
			const PROTECTION_CRITERIA: [[bool; 3]; 4] = [
				[true, true, true],
				[false, true, true],
				[false, false, true],
				[false, false, false],
			];
			for [loaded, away, slower] in PROTECTION_CRITERIA {
				for s in [10, 11] {
					if Unit::ai_protect_plan(cx, ship, s, slower, away, loaded) {
						return -2;
					}
				}
			}
			// The attack.
			{
				let (mut best, mut fewest, mut tx, mut ty) = (0, 9999, -1, -1);
				for n in 1..0x121 {
					let (ux, uy) = place(cx.gs, ship);
					let Some((x, y)) = around(cx.gs, n, ux, uy) else {
						continue;
					};
					if land_of(cx.gs, x, y) != sea {
						continue;
					}
					let holder = holder_at(cx.gs, x, y, owner, true);
					if holder == -1 || !enemy0(cx.gs, holder) {
						continue;
					}
					let mut value = BattleManager::attack_odds(cx, ship, x, y);
					let held = flag_place(cx.gs, ship, x, y);
					if held {
						value += 0x100;
					}
					let race = player(cx.gs, owner as u32).race;
					let aggression = scenario::civilization(cx.gs, race).aggression_level(cx.gs);
					if value < aggression * 8 + 0x100 {
						continue;
					}
					if !held {
						value = unguarded(cx.gs, ship, x, y, value);
					}
					if value <= best || path(cx, ship, x, y, 0x81, &mut attack_length) <= 0 {
						continue;
					}
					let len = attack_length;
					let mut turns = 0;
					if len > 0 {
						turns = path_turns(cx.gs, ship, len, FUNCTION);
						if turns > 1 && !Civ3World::on_or_adjacent_to_territory(cx.gs, x, y, owner)
						{
							continue;
						}
					}
					if turns <= fewest {
						fewest = turns;
						best = value;
						tx = x;
						ty = y;
					}
				}
				if cx.gs.scenario.map.in_bounds(tx, ty) {
					let d = path_only(cx, ship, tx, ty, 0x181);
					if d != 0 {
						return d;
					}
				}
			}
			if cx.gs.units[ship].damage > 0 && try_orders(cx, Unit::HEAL) {
				return -2;
			}
			if bombards(cx.gs) {
				let mut best = Best::new(0);
				let mut n = 1;
				while n < tiles_in(bombard_range(cx.gs)) {
					let (ux, uy) = place(cx.gs, ship);
					let around_n = around(cx.gs, n, ux, uy);
					n += 1;
					let Some((x, y)) = around_n else {
						continue;
					};
					let value = Unit::ai_artillery_value(cx, ship, x, y);
					if value > best.value {
						best = Best { value, x, y };
					}
				}
				if cx.gs.scenario.map.in_bounds(best.x, best.y) {
					Unit::set_protected_unit(cx, ship, -1);
					Unit::bombard(cx, ship, best.x, best.y);
					return -2;
				}
			}
			let (ux, uy) = place(cx.gs, ship);
			if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].is_chokepoint()
				&& own_territory(cx.gs, ux, uy)
				&& only(cx.gs, 4) == 1
			{
				fortify(cx);
				return -2;
			}
			let mut best = Best::new(9999);
			let consider = |cx: &mut Cx<'_>, best: &mut Best, length: &mut i32, x: i32, y: i32| {
				if path(cx, ship, x, y, 1, length) > 0 && *length < best.value {
					*best = Best {
						value: *length,
						x,
						y,
					};
				}
			};
			let head = |cx: &mut Cx<'_>, best: &Best| {
				if !cx.gs.scenario.map.in_bounds(best.x, best.y) {
					return 0;
				}
				path_only(cx, ship, best.x, best.y, 0x101)
			};
			if cx.gs.scenario.map.tile_count != 0 {
				for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
					let (x, y) = tile_xy(cx.gs, i);
					if land_of(cx.gs, x, y) != sea
						|| !cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, x, y)].is_chokepoint()
						|| !own_territory(cx.gs, x, y)
					{
						continue;
					}
					let (mx, my) = (x & 0xFFFF, y & 0xFFFF);
					if count_units_at(cx.gs, mx, my, 4, owner, 1, -1) == 0 {
						consider(cx, &mut best, &mut length, mx, my);
					}
				}
				let d = head(cx, &best);
				if d != 0 {
					return d;
				}
			}
			let mut stayed = false;
			if !ability(cx.gs, 7) {
				best = Best::new(9999);
				let mut k = 0;
				while k < landmasses(cx.gs) && !stayed {
					let land = k;
					k += 1;
					if landmass_entry(
						player(cx.gs, owner as u32).landmass_flags.as_deref(),
						land,
						0,
					) as u32
						& 2
						== 0
					{
						continue;
					}
					let Some(home) = home_of(cx.gs, land) else {
						continue;
					};
					let home_owner = i32::from(cx.gs.cities[home].owner);
					if !Unit::ai_enemy_city_is_threatened(cx.gs, ship, home)
						|| !enemy0(cx.gs, home_owner)
						|| !City::on_sea(cx.gs, home, sea)
						|| !City::can_trade_via_water(cx.gs, home)
					{
						continue;
					}
					let (hx, hy) = city_place(cx.gs, home);
					let mut blocked = false;
					let mut n = 1;
					while n < 9 && !blocked {
						let around_n = around(cx.gs, n, hx, hy);
						n += 1;
						let Some((x, y)) = around_n else {
							continue;
						};
						if !cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, x, y)].is_water() {
							continue;
						}
						if land_of(cx.gs, x, y) != sea {
							blocked = true;
							break;
						}
						if combat_occupier_at(cx.gs, x, y, owner, true) == -1 {
							continue;
						}
						let occupier = combat_occupier_at(cx.gs, x, y, home_owner, false);
						if occupier != -1
							&& player(cx.gs, home_owner as u32).at_war[occupier as usize] == 0
						{
							blocked = true;
						}
					}
					if blocked {
						continue;
					}
					for n in 1..9 {
						let Some((x, y)) = around(cx.gs, n, hx, hy) else {
							continue;
						};
						if land_of(cx.gs, x, y) != sea {
							continue;
						}
						if here(cx.gs, x, y) {
							if only(cx.gs, 4) == 1 {
								stayed = true;
								break;
							}
						} else if count_units_at(cx.gs, x, y, 4, owner, 1, -1) == 0 {
							consider(cx, &mut best, &mut length, x, y);
						}
					}
				}
				if stayed {
					fortify(cx);
					return -2;
				}
				let d = head(cx, &best);
				if d != 0 {
					return d;
				}
			}
			if bombards(cx.gs) {
				best = Best::new(9999);
				let mut k = 0;
				while k < landmasses(cx.gs) && !stayed {
					let land = k;
					k += 1;
					if landmass_entry(
						player(cx.gs, owner as u32).landmass_flags.as_deref(),
						land,
						0,
					) as u32
						& 2
						== 0
					{
						continue;
					}
					let Some(home) = home_of(cx.gs, land) else {
						continue;
					};
					let home_owner = i32::from(cx.gs.cities[home].owner);
					if !Unit::ai_enemy_city_is_threatened(cx.gs, ship, home)
						|| !enemy0(cx.gs, home_owner)
						|| !City::on_sea(cx.gs, home, sea)
					{
						continue;
					}
					let (hx, hy) = city_place(cx.gs, home);
					let mut n = 1;
					while n < tiles_in(bombard_range(cx.gs)) {
						let around_n = around(cx.gs, n, hx, hy);
						n += 1;
						let Some((x, y)) = around_n else {
							continue;
						};
						if land_of(cx.gs, x, y) != sea {
							continue;
						}
						if here(cx.gs, x, y) {
							if only(cx.gs, 7) < 3 {
								stayed = true;
								break;
							}
						} else if count_units_at(cx.gs, x, y, 7, owner, 1, -1) < 2 {
							consider(cx, &mut best, &mut length, x, y);
						}
					}
				}
				if stayed {
					fortify(cx);
					return -2;
				}
				let d = head(cx, &best);
				if d != 0 {
					return d;
				}
			}
			if bombards(cx.gs) {
				best = Best::new(9999);
				if cx.gs.scenario.map.tile_count != 0 {
					for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
						let (x, y) = tile_xy(cx.gs, i);
						if land_of(cx.gs, x, y) != sea
							|| cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, x, y)].terrain_type()
								!= 0xb
						{
							continue;
						}
						let (mx, my) = (x & 0xFFFF, y & 0xFFFF);
						let mut n = 1;
						while n < tiles_in(bombard_range(cx.gs)) {
							let around_n = around(cx.gs, n, mx, my);
							n += 1;
							let Some((bx, by)) = around_n else {
								continue;
							};
							if Unit::ai_artillery_value(cx, ship, bx, by) <= 0 {
								continue;
							}
							consider(cx, &mut best, &mut length, mx, my);
							break;
						}
					}
					let d = head(cx, &best);
					if d != 0 {
						return d;
					}
				}
			}
			let sea_flags = landmass_entry(
				player(cx.gs, owner as u32).exploration_flags.as_deref(),
				sea,
				0,
			) as u32;
			let needs_exploration = sea_flags == 0
				|| (sea_flags & 2 == 0
					&& (!ability(cx.gs, UnitPrototype::SINKS_AT_SEA as i32)
						|| Leader::has_tech_flag(cx.gs, owner, Tech::SEA_TRADE)
						|| Leader::count_wonders_with_flag(
							cx.gs,
							owner,
							Building::SAFE_SEA_TRAVEL,
							None,
						) != 0))
				|| (landmass_entry(
					player(cx.gs, owner as u32).exploration_flags.as_deref(),
					sea,
					0,
				) as u32
					& 4
					== 0
					&& (!ability(cx.gs, UnitPrototype::SINKS_IN_OCEAN as i32)
						|| Leader::has_tech_flag(cx.gs, owner, Tech::OCEAN_TRADE)));
			if needs_exploration {
				let explorers =
					Leader::ai_num_units_with_orders_on_continent(cx.gs, owner, Unit::EXPLORE, sea);
				let wars = Leader::num_civs_at_war_with(cx.gs, owner, true);
				if explorers < (if wars != 0 { 1 } else { 2 }) && try_orders(cx, Unit::EXPLORE) {
					return -2;
				}
			}
			let mut most = 0;
			best = Best::new(9999);
			if cx.gs.scenario.map.tile_count == 0 {
				return -1;
			}
			for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let (x, y) = tile_xy(cx.gs, i);
				if land_of(cx.gs, x, y) != sea {
					continue;
				}
				let (mx, my) = (x & 0xFFFF, y & 0xFFFF);
				let holder = holder_at(cx.gs, mx, my, owner, true);
				if holder == -1 || !enemy0(cx.gs, holder) {
					continue;
				}
				let odds = BattleManager::attack_odds(cx, ship, mx, my);
				let mut value = odds / 64;
				if flag_place(cx.gs, ship, mx, my) {
					value += 4;
				} else {
					if holder == 0 {
						value /= 2;
					}
					value = unguarded(cx.gs, ship, mx, my, value);
				}
				if value <= 0 || value < most || path(cx, ship, mx, my, 0x81, &mut length) <= 0 {
					continue;
				}
				let len = length;
				if holder == 0 && len > 0 {
					let spare = Unit::max_move_points(cx.gs, ship) - cx.gs.units[ship].moves_used;
					let left = spare.clamp(0, 9999);
					let spent = Unit::max_move_points(cx.gs, ship) - left;
					if checked_div(
						len - 1 + spent,
						Unit::max_move_points(cx.gs, ship),
						FUNCTION,
					) + 1
						> 4
					{
						continue;
					}
				}
				if len < best.value {
					best = Best {
						value: len,
						x: mx,
						y: my,
					};
					most = value;
				}
			}
			if !cx.gs.scenario.map.in_bounds(best.x, best.y) {
				return -1;
			}
			path_only(cx, ship, best.x, best.y, 0x181)
		};
		if direction == 0 {
			direction = decide(cx);
			if direction == -2 {
				return;
			}
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, ship, -1);
			Unit::ai_move_unit(cx, ship, direction, false);
			return;
		}
		let mut best = Best::new(0);
		for n in 1..9 {
			let (ux, uy) = place(cx.gs, ship);
			let Some((x, y)) = around(cx.gs, n, ux, uy) else {
				continue;
			};
			let unit = &cx.gs.units[ship];
			if land_of(cx.gs, x, y) != sea || (x == unit.previous_x && y == unit.previous_y) {
				continue;
			}
			nearest_city(cx.gs, x, y, owner, -1, -1, -1, None);
			let draw = if cx.gs.nearest_city_steps < 10 {
				cx.gs.game.random.draw(0x100) & 0xFFFF
			} else {
				0
			};
			if draw > best.value && path_only(cx, ship, x, y, 0x81) > 0 {
				best = Best { value: draw, x, y };
			}
		}
		if cx.gs.scenario.map.in_bounds(best.x, best.y) {
			let game = &cx.gs.game;
			if game.ai_patrol == 0 || (cx.gs.units[ship].id as u32 ^ !(game.turn as u32)) & 1 == 0 {
				return fortify(cx);
			}
			let d = path_only(cx, ship, best.x, best.y, 0x81);
			if d > 0 {
				Unit::set_protected_unit(cx, ship, -1);
				Unit::ai_move_unit(cx, ship, d, true);
				return;
			}
		}
		wait(cx);
	}

	/// The naval transports' move function (0x0045a170). It weights its
	/// candidate ports by the last tile a search of the map visited this
	/// turn; where no search ran, the original reads unset coordinates, and
	/// it takes no tile.
	pub fn ai_naval_transport_move(cx: &mut Cx<'_>, unit: UnitRef) {
		NavalTransport::new(cx, unit).run(cx);
	}
}

/// The naval transport's move, with the locals of the original's frame
/// that its searches share: the coast's direction and sea, the path's
/// length, and the last tile a search of the map visited.
struct NavalTransport {
	u: UnitRef,
	owner: i32,
	sea: i32,
	dir: i32,
	sea_of: i32,
	length: i32,
	last_tile: Option<TileCoords>,
}

impl NavalTransport {
	const FUNCTION: &'static str = "unit_ai_naval_transport_move";

	fn new(cx: &mut Cx<'_>, unit: UnitRef) -> Self {
		let owner = cx.gs.units[unit].owner;
		let sea = Unit::ai_water_continent(cx.gs, unit);
		NavalTransport {
			u: unit,
			owner,
			sea,
			dir: 0,
			sea_of: 0,
			length: 0,
			last_tile: None,
		}
	}

	fn place(&self, gs: &GameState) -> (i32, i32) {
		place(gs, self.u)
	}

	fn here(&self, gs: &GameState, x: i32, y: i32) -> bool {
		self.place(gs) == (x, y)
	}

	fn clear_target(&self, gs: &mut GameState) {
		gs.units[self.u].ai_target_x = -1;
		gs.units[self.u].ai_target_y = -1;
	}

	fn fortify(&self, cx: &mut Cx<'_>) {
		Unit::set_protected_unit(cx, self.u, -1);
		Unit::set_orders(cx, self.u, Unit::FORTIFIED);
	}

	fn set_down(&self, cx: &mut Cx<'_>, x: i32, y: i32) {
		self.clear_target(cx.gs);
		Unit::set_protected_unit(cx, self.u, -1);
		Unit::unload_transport(cx, self.u, x, y);
	}

	fn count_with(&self, gs: &mut GameState, filter: u32, a: i32, b: i32, d: i32) -> i32 {
		count_units_in_stack(gs, Some(self.u), filter, a, b, d)
	}

	fn turns(&self, gs: &GameState, length: i32) -> i32 {
		path_turns(gs, self.u, length, Self::FUNCTION)
	}

	/// The later port search uses the final tile of the whole map,
	/// even when only one landmass could supply a landing site.
	fn each_tile(
		&mut self,
		cx: &mut Cx<'_>,
		land: Option<i32>,
		mut visit: impl FnMut(&mut Self, &mut Cx<'_>, i32, i32),
	) {
		let map = &cx.gs.scenario.map;
		let count = i32::from(map.tile_count);
		if count == 0 {
			return;
		}
		self.last_tile = Some(map.tile_coords(count - 1, Self::FUNCTION));
		if let Some(k) = land {
			for &(_, pos) in landmass_tiles(cx.gs, k).iter() {
				visit(self, cx, pos.x, pos.y);
			}
		} else {
			for i in 0..count {
				let pos = cx.gs.scenario.map.tile_coords(i, Self::FUNCTION);
				visit(self, cx, pos.x, pos.y);
			}
		}
	}

	/// Whether (x, y) is a coast of its sea where it may drop its
	/// passengers; the coast's direction and sea stay in the frame.
	fn coast(&mut self, gs: &mut GameState, x: i32, y: i32) -> bool {
		Civ3World::sea_direction(
			gs,
			x,
			y,
			self.owner,
			Some(&mut self.dir),
			Some(&mut self.sea_of),
		) && self.dir != 0
			&& self.sea_of == self.sea
			&& Unit::ai_can_drop_at(gs, self.u, x, y, true)
	}

	/// The tile of the sea next to a coast in its direction.
	fn offshore(gs: &GameState, d: i32, x: i32, y: i32) -> (i32, i32) {
		let (ndx, ndy) = neighbor_offset(d);
		let map = &gs.scenario.map;
		(map.wrap_x(ndx + x), map.wrap_y(ndy + y))
	}

	/// The units of a walk of a tile's units by tile_units_get from `first`,
	/// its next kept by `next`, until `visit` stops it.
	fn walk(
		cx: &mut Cx<'_>,
		first: i32,
		next: &mut i32,
		mut visit: impl FnMut(&mut Cx<'_>, UnitRef) -> bool,
	) {
		let mut id = first;
		while id != -1 {
			if let Some(k) = find_unit(cx.gs, id)
				&& !visit(cx, k)
			{
				return;
			}
			let slot = *next;
			id = cx.gs.tile_units.get(slot, next);
		}
	}

	fn first_unit(gs: &GameState, x: i32, y: i32, next: &mut i32) -> i32 {
		let t = gs.scenario.map.tile_at(gs, x, y);
		gs.tile_units.get(gs.tiles[t].stack_index(), next)
	}

	fn wait(&self, cx: &mut Cx<'_>) {
		Unit::set_protected_unit(cx, self.u, -1);
		Unit::set_orders(cx, self.u, Unit::GO_TO_NEAREST_CITY);
		let carried_on =
			Unit::ai_action(cx, self.u) || cx.gs.units[self.u].orders != Unit::NO_ORDERS;
		self.clear_target(cx.gs);
		if !carried_on {
			self.fortify(cx);
		}
	}

	fn go(&self, cx: &mut Cx<'_>, d: i32) {
		let ship = self.u;
		if d <= 0 {
			return self.wait(cx);
		}
		Unit::set_protected_unit(cx, ship, -1);
		Unit::ai_move_unit(cx, ship, d, false);
		let left = Unit::max_hit_points(cx.gs, ship) - cx.gs.units[ship].damage;
		if left < 0 || (left <= 9999 && left == 0) {
			return;
		}
		let (tx, ty) = (cx.gs.units[ship].ai_target_x, cx.gs.units[ship].ai_target_y);
		let map = &cx.gs.scenario.map;
		if !map.in_bounds(tx, ty) {
			return;
		}
		let (ux, uy) = place(cx.gs, ship);
		if (map.distance_x(ux, tx) + map.distance_y(uy, ty)) / 2 != 1 {
			return;
		}
		self.clear_target(cx.gs);
		Unit::unload_transport(cx, ship, tx, ty);
	}

	fn run(&mut self, cx: &mut Cx<'_>) {
		let ship = self.u;
		let (ux, uy) = self.place(cx.gs);
		if Unit::can_heal_at(cx.gs, ship, ux, uy) && cx.gs.units[ship].damage > 0 {
			self.clear_target(cx.gs);
			return self.fortify(cx);
		}
		if Unit::ai_wait_for_protector(cx, ship) {
			return;
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, ship) as i8);
		if direction > 0 {
			Unit::set_protected_unit(cx, ship, -1);
			Unit::ai_move_unit(cx, ship, direction, false);
			let left = clamp_int(
				Unit::max_hit_points(cx.gs, ship) - cx.gs.units[ship].damage,
				0,
				9999,
			);
			let (tx, ty) = (cx.gs.units[ship].ai_target_x, cx.gs.units[ship].ai_target_y);
			if left == 0 || !cx.gs.scenario.map.in_bounds(tx, ty) {
				return;
			}
			let (ux, uy) = self.place(cx.gs);
			if cx.gs.scenario.map.distance_sum(ux, uy, tx, ty) != 1 {
				return;
			}
			self.clear_target(cx.gs);
			Unit::unload_transport(cx, ship, tx, ty);
			return;
		}
		if direction == 0 {
			direction = self.loaded(cx);
			if direction == -2 {
				return;
			}
		}
		if direction != 0 {
			return self.go(cx, direction);
		}
		// With nothing else to do.
		let mut next: i32 = 0;
		let (ux, uy) = self.place(cx.gs);
		if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].has_city() {
			let first = if cx.gs.scenario.map.in_bounds(ux, uy) {
				Self::first_unit(cx.gs, ux, uy, &mut next)
			} else {
				-1
			};
			let id = cx.gs.units[ship].id;
			Self::walk(cx, first, &mut next, |cx, k| {
				if cx.gs.units[k].container == id {
					Unit::exit_transport(cx, k, -1, -1);
				}
				true
			});
		}
		if cx.gs.units[ship].damage > 0 {
			Unit::set_protected_unit(cx, ship, -1);
			Unit::set_orders(cx, ship, Unit::HEAL);
			if Unit::ai_action(cx, ship) || cx.gs.units[ship].orders != Unit::NO_ORDERS {
				return self.clear_target(cx.gs);
			}
		}
		if let (Some(city), at) = self.port(cx, true) {
			if Some(city) == at {
				return self.head_for(cx, city, at);
			}
			self.clear_target(cx.gs);
			let (kx, ky) = city_place(cx.gs, city);
			let d = path_only(cx, ship, kx, ky, 0x101);
			if d != 0 {
				return self.go(cx, d);
			}
		}
		if by_strategy(cx.gs, self.owner, 8) == 0
			&& in_production(cx.gs, self.owner, 8) == 0
			&& Unit::attack_strength(cx.gs, ship) > 0
			&& Unit::defence_strength(cx.gs, ship) > 0
			&& !Unit::has_cargo(cx.gs, ship)
		{
			self.clear_target(cx.gs);
			Unit::ai_naval_power_move(cx, ship);
			return;
		}
		if let (Some(city), at) = self.port(cx, false) {
			return self.head_for(cx, city, at);
		}
		self.wait(cx);
	}

	fn head_for(&self, cx: &mut Cx<'_>, city: CityRef, at: Option<CityRef>) {
		if Some(city) == at {
			self.clear_target(cx.gs);
			self.fortify(cx);
			return;
		}
		self.clear_target(cx.gs);
		let (kx, ky) = city_place(cx.gs, city);
		let d = path_only(cx, self.u, kx, ky, 0x101);
		self.go(cx, d);
	}

	/// The search of a port, with the count of transports and the captive by
	/// `first`: the city, or none, and the city it stands in.
	fn port(&mut self, cx: &mut Cx<'_>, first: bool) -> (Option<CityRef>, Option<CityRef>) {
		let ship = self.u;
		let owner = self.owner;
		let capital = cx.gs.city_list.object(player(cx.gs, owner as u32).capital);
		let (ux, uy) = self.place(cx.gs);
		let at = city_at(cx.gs, ux, uy);
		let mut fewest = 9999;
		let mut found: Option<CityRef> = None;
		// Paths leave ownership, cargo and locations alone for the whole
		// search. Group the ports in city slot order so ties and the order
		// of requests to the kept path search stay the same.
		let lands = landmasses(cx.gs) as usize;
		let mut transports = vec![0; lands];
		let mut captives = false;
		if first {
			let gs = &*cx.gs;
			let id = player(gs, owner as u32).id;
			for i in 0..=gs.unit_list.last {
				let Some(v) = find_unit(gs, i) else { continue };
				let unit = &gs.units[v];
				if unit.owner == owner
					&& unit.princess_race != -1
					&& city_at(gs, unit.x, unit.y).is_some()
				{
					captives = true;
				}
				if unit.owner == id && strategy(gs, unit.r#type, 0xa) {
					let k = landmass_at(gs, unit.x, unit.y);
					if let Some(n) = transports.get_mut(k as usize) {
						*n += 1;
					}
				}
			}
		}
		let mut ports = vec![Vec::new(); lands];
		let mine = landmass_at(cx.gs, ux, uy);
		for i in 0..=cx.gs.city_list.last {
			let Some(city) = find_city(cx.gs, i) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != owner {
				continue;
			}
			let (x, y) = city_place(cx.gs, city);
			let k = landmass_at(cx.gs, x, y);
			if let Some(list) = ports.get_mut(k as usize)
				&& transports[k as usize] <= i32::from(mine == k)
			{
				list.push((city, x, y));
			}
		}
		for (k, cities) in ports.into_iter().enumerate() {
			let k = k as i32;
			for (city, kx, ky) in cities {
				let ours = i32::from(Some(city) == at);
				if !City::on_sea(cx.gs, city, self.sea)
					|| count_units_at(cx.gs, kx, ky, 2, 0xa, -1, -1) > ours
				{
					continue;
				}
				if Some(city) == at {
					fewest = 0;
					found = at;
					break;
				}
				if path(cx, ship, kx, ky, 1, &mut self.length) <= 0 {
					continue;
				}
				let count = landmass_entry(
					player(cx.gs, owner as u32).cities_on_landmass.as_deref(),
					k,
					0,
				);
				self.length += 100 / if count < 1 { 1 } else { count };
				// The game's: the tile asked after is the last search's, not
				// the city's.
				if first
					&& captives
					&& let Some(last) = self.last_tile
					&& cx.gs.scenario.map.in_bounds(last.x, last.y)
				{
					let mut next_value: i32 = 0;
					let first_id = Self::first_unit(cx.gs, last.x, last.y, &mut next_value);
					let length = &mut self.length;
					Self::walk(cx, first_id, &mut next_value, |cx, k2| {
						if cx.gs.units[k2].princess_race == -1 {
							return true;
						}
						*length /= 4;
						false
					});
				}
				if let Some(capital) = capital {
					let connected = |gs: &GameState, place: CityRef| {
						let (px, py) = city_place(gs, place);
						gs.tiles[gs.scenario.map.tile_at(gs, px, py)].connected_city[owner as usize]
					};
					if connected(cx.gs, city) != connected(cx.gs, capital) {
						self.length *= 2;
					}
					let (cx_, cy_) = city_place(cx.gs, capital);
					if i32::from(landmass_at(cx.gs, cx_, cy_)) != k {
						self.length *= 2;
					}
				}
				if self.length < fewest {
					fewest = self.length;
					found = Some(city);
				}
			}
		}
		(found, at)
	}

	/// The searches for its passengers: the direction they give, or 0 to go
	/// on, or -2 where they ended its turn.
	fn loaded(&mut self, cx: &mut Cx<'_>) -> i32 {
		let ship = self.u;
		let owner = self.owner;
		if Unit::ai_wait_for_protector_to_heal(cx, ship) {
			self.clear_target(cx.gs);
			return -2;
		}
		let id = cx.gs.units[ship].id;
		if cx.gs.game.flags & 0x24000 != 0 {
			if self.count_with(cx.gs, 0x14, id, -1, -1) > 0
				|| self.count_with(cx.gs, 0x16, id, -1, -1) > 0
			{
				let mut home: Option<MapBuildingRef> = None;
				if cx.gs.game.flags & 0x20000 != 0 {
					home = Unit::ai_princess_destination(cx, ship);
				}
				let building = |gs: &GameState, b: MapBuildingRef| {
					let building = &gs.map_buildings[b];
					(i32::from(building.x()), i32::from(building.y()))
				};
				let capital = cx.gs.city_list.object(player(cx.gs, owner as u32).capital);
				let goal = if cx.gs.game.flags & 0x20000 != 0
					&& let Some(home) = home
				{
					Some(building(cx.gs, home))
				} else if let Some(capital) = capital {
					Some(city_place(cx.gs, capital))
				} else {
					home.map(|home| building(cx.gs, home))
				};
				if let Some((hx, hy)) = goal {
					let land = landmass_at(cx.gs, hx, hy);
					let (mut nearest, mut way, mut tx, mut ty) = (9999, 0, -1, -1);
					self.each_tile(cx, Some(i32::from(land)), |me, cx, x, y| {
						let d = cx.gs.scenario.map.distance(x, y, hx, hy);
						if d >= nearest || !me.coast(cx.gs, x, y) {
							return;
						}
						let holder = holder_at(cx.gs, x, y, -1, true);
						let mut allowed = false;
						// The original reads the holder's race before it
						// tests for none (-1), from the record before the
						// players array; for an unheld tile the test below
						// never reads `allowed`.
						if holder != -1
							&& cx.gs.game.flags & 0x20000 != 0
							&& player(cx.gs, owner as u32).race != 0
						{
							let setup = &cx.gs.scenario.game_setup;
							let theirs = setup.civ_alliance(player(cx.gs, holder as u32).race);
							allowed =
								setup.civ_alliance(player(cx.gs, owner as u32).race) == theirs;
						}
						if !allowed && holder != -1 && holder != owner {
							return;
						}
						(nearest, way, tx, ty) = (d, me.dir, x, y);
					});
					if cx.gs.scenario.map.in_bounds(tx, ty) {
						let (nx, ny) = Self::offshore(cx.gs, way, tx, ty);
						if self.here(cx.gs, nx, ny) {
							self.set_down(cx, tx, ty);
							return -2;
						}
						if path(cx, ship, nx, ny, 1, &mut self.length) > 0 {
							cx.gs.units[ship].ai_target_x = tx;
							cx.gs.units[ship].ai_target_y = ty;
							let d = path_only(cx, ship, nx, ny, 0x101);
							if d != 0 {
								return d;
							}
						}
					}
				}
			} else if Unit::cargo_capacity(cx.gs, ship) > Unit::current_cargo(cx.gs, ship) {
				// The original reads its capital's place through the null
				// of a player without a capital; then there is no landmass
				// to bring captives home to, and no search.
				if let Some(capital) = cx.gs.city_list.object(player(cx.gs, owner as u32).capital) {
					let (mut nearest, mut tx, mut ty) = (7, -1, -1);
					let (kx, ky) = city_place(cx.gs, capital);
					let land = landmass_at(cx.gs, kx, ky);
					let (ux, uy) = self.place(cx.gs);
					if self.count_with(cx.gs, 0x15, owner, -1, -1) > 0
						&& landmass_at(cx.gs, ux, uy) != land
					{
						self.clear_target(cx.gs);
						self.fortify(cx);
						return -2;
					}
					let mut walk_next: i32 = 0;
					for n in 0..0xa9 {
						let (dx, dy) = neighbor_offset(n);
						let (ux, uy) = self.place(cx.gs);
						let map = &cx.gs.scenario.map;
						let x = map.wrap_x(dx + ux);
						let y = map.wrap_y(dy + uy);
						if landmass_at(cx.gs, x, y) != land && map.in_bounds(x, y) {
							let first = Self::first_unit(cx.gs, x, y, &mut walk_next);
							let length = &mut self.length;
							Self::walk(cx, first, &mut walk_next, |cx, k| {
								let unit = &cx.gs.units[k];
								let (kx, ky) = (unit.x, unit.y);
								if scenario::unit_type(cx.gs, unit.r#type).unit_class != 0
									|| unit.owner != owner
									|| unit.princess_race == -1
									|| unit.container != -1
									|| city_at(cx.gs, kx, ky).is_none()
									|| path(cx, ship, kx, ky, 1, length) == 0
								{
									return true;
								}
								let (ux, uy) = place(cx.gs, ship);
								let d = cx.gs.scenario.map.distance(ux, uy, kx, ky);
								*length = d;
								if d < nearest {
									nearest = d;
									tx = kx;
									ty = ky;
								}
								true
							});
						}
						if nearest <= 0 {
							break;
						}
					}
					if cx.gs.scenario.map.in_bounds(tx, ty) {
						let d = path_only(cx, ship, tx, ty, 0x101);
						if d != 0 {
							return d;
						}
					}
				}
			}
		}
		if self.count_with(cx.gs, 0xb, 0xd, id, -1) > 0 {
			let defenders = self.count_with(cx.gs, 0xb, 1, id, -1);
			if defenders + self.count_with(cx.gs, 0xb, 0, id, -1) > 0 {
				// The three passes relax only the travel limit. Site values and
				// legal landing places stay fixed. Repeat the path searches in
				// map order because they extend the ship's kept search.
				let claims = SiteClaims::for_unit(cx.gs, ship);
				let mut sites = Vec::new();
				self.each_tile(cx, None, |me, cx, x, y| {
					if y == 0 || y >= cx.gs.scenario.map.height - 1 || !me.coast(cx.gs, x, y) {
						return;
					}
					let holder = holder_at(cx.gs, x, y, -1, true);
					if (holder != -1 && holder != owner)
						|| !claims.unclaimed(&cx.gs.scenario.map, x, y)
					{
						return;
					}
					let value = Game::ai_site_value(cx.gs, x, y, owner, false, None);
					if value > 0 {
						let (nx, ny) = Self::offshore(cx.gs, me.dir, x, y);
						sites.push((x, y, nx, ny, value));
					}
				});
				let (mut most, mut fewest, mut site_x, mut site_y, mut tx, mut ty) =
					(0, 0, -1, -1, -1, -1);
				for limit in [1, 8, i32::MAX] {
					for &(x, y, nx, ny, value) in &sites {
						if value <= most {
							continue;
						}
						if self.here(cx.gs, nx, ny) {
							(fewest, most, site_x, site_y, tx, ty) = (0, value, x, y, nx, ny);
							continue;
						}
						if path(cx, ship, nx, ny, 1, &mut self.length) <= 0 {
							continue;
						}
						let len = self.length;
						if limit != i32::MAX && self.turns(cx.gs, len) > limit {
							continue;
						}
						(fewest, most, site_x, site_y, tx, ty) = (len, value, x, y, nx, ny);
					}
					let map = &cx.gs.scenario.map;
					if map.in_bounds(tx, ty) && map.in_bounds(site_x, site_y) {
						break;
					}
				}
				let map = &cx.gs.scenario.map;
				if map.in_bounds(tx, ty) && map.in_bounds(site_x, site_y) {
					if self.here(cx.gs, tx, ty) {
						self.set_down(cx, site_x, site_y);
						return -2;
					}
					if !(cx.gs.units[ship].damage != 0
						&& fewest > 0
						&& self.turns(cx.gs, fewest) > 1)
					{
						cx.gs.units[ship].ai_target_x = site_x;
						cx.gs.units[ship].ai_target_y = site_y;
						let d = path_only(cx, ship, tx, ty, 0x101);
						if d != 0 {
							return d;
						}
					}
				}
			}
		}
		let (ux, uy) = self.place(cx.gs);
		if cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, ux, uy)].has_city() {
			let mut next: i32 = 0;
			let first = first_unit_at(cx.gs, ux, uy, &mut next);
			Self::walk(cx, first, &mut next, |cx, k| {
				if cx.gs.units[k].container == id && strategy(cx.gs, cx.gs.units[k].r#type, 13) {
					Unit::exit_transport(cx, k, -1, -1);
				}
				true
			});
		}
		if !Unit::has_cargo(cx.gs, ship)
			|| self.count_with(cx.gs, 0xb, 0xd, id, -1) != 0
			|| Leader::num_civs_at_war_with(cx.gs, owner, true) <= 0
		{
			return 0;
		}
		let attackers = self.count_with(cx.gs, 0xd, id, -1, -1) > 0;
		let (mut fewest, mut site_x, mut site_y, mut tx, mut ty) = (9999, -1, -1, -1, -1);
		for k in 0..landmasses(cx.gs) {
			let goal = landmass_entry(
				player(cx.gs, owner as u32)
					.weakest_target_by_landmass
					.as_deref(),
				k,
				-1,
			);
			let Some(goal) = cx.gs.city_list.object(goal) else {
				continue;
			};
			let (gx, gy) = city_place(cx.gs, goal);
			let (mut nearest, mut way, mut cx_, mut cy_) = (9999, 0, -1, -1);
			self.each_tile(cx, Some(k), |me, cx, x, y| {
				let d = cx.gs.scenario.map.distance(x, y, gx, gy);
				if d >= nearest || !me.coast(cx.gs, x, y) {
					return;
				}
				let holder = holder_at(cx.gs, x, y, -1, true);
				let owner_data = player(cx.gs, owner as u32);
				if holder != -1
					&& holder != owner
					&& (!attackers
						|| (owner_data.at_war[holder as usize] == 0
							&& owner_data.contact[holder as usize] & 0x20 == 0))
				{
					return;
				}
				if !Unit::can_unload_transport(cx.gs, ship, x, y) {
					return;
				}
				nearest = d;
				way = me.dir;
				cx_ = x;
				cy_ = y;
			});
			if !cx.gs.scenario.map.in_bounds(cx_, cy_) {
				continue;
			}
			let (nx, ny) = Self::offshore(cx.gs, way, cx_, cy_);
			if self.here(cx.gs, nx, ny) {
				(fewest, site_x, site_y, tx, ty) = (0, cx_, cy_, nx, ny);
				continue;
			}
			if path(cx, ship, nx, ny, 1, &mut self.length) <= 0 {
				continue;
			}
			let continent = cx.gs.scenario.map.continent(k);
			if cx.gs.continents[continent].tile_count < 0x15 {
				self.length *= 2;
			}
			if self.length < fewest {
				(fewest, site_x, site_y, tx, ty) = (self.length, cx_, cy_, nx, ny);
			}
		}
		let map = &cx.gs.scenario.map;
		if !map.in_bounds(tx, ty) || !map.in_bounds(site_x, site_y) {
			return 0;
		}
		if self.here(cx.gs, tx, ty) {
			self.set_down(cx, site_x, site_y);
			return -2;
		}
		if cx.gs.units[ship].damage != 0 && fewest > 0 && self.turns(cx.gs, fewest) > 1 {
			return 0;
		}
		cx.gs.units[ship].ai_target_x = site_x;
		cx.gs.units[ship].ai_target_y = site_y;
		path_only(cx, ship, tx, ty, 0x101)
	}
}
