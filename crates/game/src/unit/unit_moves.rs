//! The units' rules of moving between tiles and of transport: whether a
//! unit can step to a neighbouring tile, and why not, whether it can board
//! a transport, which one, and whether what it carries can go ashore.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_OPEN_PAREN, STR_SPACE};
use civ3_base::text::until_nul;

use crate::biq::unit_type::UnitPrototype;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::map::first_unit_at;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::{building_owner_at, city_owner_at, holder_at, occupier_at, units_on};
use crate::map::{Civ3World, wrap_coord};
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::{DestinationInfo, Unit, UnitRef};

mod source_literals {
	pub const STR_SELECT_TRANSPORT: &[u8] = b"SELECT_TRANSPORT";
}

const NO_TYPE: i32 = -1;
/// The status bit of a unit that has attacked this turn.
const HAS_ATTACKED: u32 = 4;
/// The small wonder flag that lets an army carry one more unit.
const CARRIES_ONE_MORE: u32 = 4;
/// The moves left are clamped to this.
const MOST_MOVES: i32 = 9999;

fn terrain_type(gs: &GameState, x: i32, y: i32) -> i32 {
	gs.tiles[gs.scenario.map.tile_at(gs, x, y)].terrain_type()
}
fn is_water(gs: &GameState, x: i32, y: i32) -> bool {
	gs.tiles[gs.scenario.map.tile_at(gs, x, y)].is_water()
}

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability: the unit's type's ability, or the
/// type of its army's units (army_type, which the caller asks), for every
/// ability.
fn type_or_army_has(gs: &GameState, unit: UnitRef, of_army: i32, ability: u32) -> bool {
	if type_has(gs, gs.units[unit].r#type, ability) {
		return true;
	}
	of_army != NO_TYPE && type_has(gs, of_army, ability)
}

fn ability_of(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}

/// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
/// 9999) gives them.
fn inlined_moves_left(gs: &GameState, unit: UnitRef, used: i32) -> i32 {
	let v = (Unit::max_move_points(gs, unit) as u32).wrapping_sub(used as u32) as i32;
	v.clamp(0, MOST_MOVES)
}

impl Unit {
	fn cargo_room_available(gs: &GameState, unit: UnitRef) -> i32 {
		let has = Unit::cargo_capacity(gs, unit) as u32;
		let used = Unit::current_cargo(gs, unit) as u32;
		has.wrapping_sub(used) as i32
	}

	/// The units it can carry: its type's capacity, one more for an army of an
	/// owner with a small wonder of flag 4.
	pub fn cargo_capacity(gs: &GameState, unit: UnitRef) -> i32 {
		let unit_data = &gs.units[unit];
		let of_type = scenario::unit_type(gs, unit_data.r#type).capacity;
		if !ability_of(gs, unit, UnitPrototype::ARMY) {
			return of_type;
		}
		if Leader::count_wonders_with_small_flag(gs, unit_data.owner, CARRIES_ONE_MORE, None) <= 0 {
			return of_type;
		}
		scenario::unit_type(gs, unit_data.r#type).capacity + 1
	}

	/// Direct passengers are enough to tell whether a transport is
	/// empty. Only capacity and strength calculations need nested cargo.
	pub(super) fn passengers(gs: &GameState, unit: UnitRef) -> impl Iterator<Item = UnitRef> + '_ {
		let map = &gs.scenario.map;
		let unit_data = &gs.units[unit];
		map.in_bounds(unit_data.x, unit_data.y)
			.then(|| map.tile_at(gs, unit_data.x, unit_data.y))
			.into_iter()
			.flat_map(|tile| units_on(gs, &gs.tiles[tile]))
			.filter(|&v| gs.units[v].container == unit_data.id)
	}

	pub(crate) fn has_cargo(gs: &GameState, unit: UnitRef) -> bool {
		Self::passengers(gs, unit).next().is_some()
	}

	pub fn current_cargo(gs: &GameState, unit: UnitRef) -> i32 {
		Self::passengers(gs, unit)
			.map(|v| Self::current_cargo(gs, v) + 1)
			.sum()
	}

	/// Who holds (x, y) for it, in `out`: the place, the player whose units are
	/// there (occupier_at, for its owner), the owner of the city, colony or
	/// barbarian camp (0) there, and the first of those that is not -1, each -1
	/// for none. 1 off the map, with only the place, else 0.
	pub fn destination_info_at(
		gs: &mut GameState,
		unit: UnitRef,
		out: &mut DestinationInfo,
		x: i32,
		y: i32,
	) -> bool {
		let h = out;
		h.x = x;
		h.y = y;
		h.occupier = -1;
		h.owner = -1;
		h.holder = -1;
		let map = &gs.scenario.map;
		if !map.in_bounds(x, y) {
			return true;
		}
		h.occupier = occupier_at(gs, x, y, gs.units[unit].owner, false);
		let tile = &gs.tiles[map.tile_at(gs, h.x, h.y)];
		if tile.has_city() {
			h.owner = city_owner_at(gs, h.x, h.y);
		} else if tile.has_satellite() {
			h.owner = building_owner_at(gs, h.x, h.y);
		} else {
			let camp = tile.has_barbarian_camp(0);
			h.owner = if camp { 0 } else { -1 };
		}
		h.holder = if h.owner != -1 { h.owner } else { h.occupier };
		false
	}

	/// And of the n-th tile around the unit's, wrapped where the map wraps.
	pub fn destination_info_toward(
		gs: &mut GameState,
		unit: UnitRef,
		n: i32,
		out: &mut DestinationInfo,
	) -> bool {
		let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
		let (dx, dy) = neighbor_offset(n);
		let map = &gs.scenario.map;
		let wraps = map.wrap_flags & 0xff;
		let y = wrap_coord(dy + uy, map.height, wraps & Civ3World::WRAPS_Y != 0);
		let x = wrap_coord(dx + ux, map.width, wraps & Civ3World::WRAPS_X != 0);
		Unit::destination_info_at(gs, unit, out, x, y)
	}

	/// Whether a terrain stops it: impassable, or impassable to wheeled units and
	/// it, or its army's type, is one.
	pub fn terrain_impassable(gs: &GameState, unit: UnitRef, terrain: i32) -> bool {
		let t = scenario::terrain(gs, terrain);
		if t.impassable != 0 {
			return true;
		}
		let of_army = Unit::army_type(gs, unit);
		type_or_army_has(gs, unit, of_army, UnitPrototype::WHEELED) && t.impassable_by_wheeled != 0
	}

	/// Whether it can attack from a transport onto the land: an amphibious unit
	/// with an attack, that has not attacked yet, has blitz, or `again` allows it.
	/// The original asks army_type again for blitz.
	pub fn can_amphibious_assault(gs: &GameState, unit: UnitRef, again: bool) -> bool {
		if !type_or_army_has(
			gs,
			unit,
			Unit::army_type(gs, unit),
			UnitPrototype::AMPHIBIOUS,
		) {
			return false;
		}
		if Unit::attack_strength(gs, unit) <= 0 {
			return false;
		}
		if gs.units[unit].status & HAS_ATTACKED == 0 {
			return true;
		}
		if type_or_army_has(gs, unit, Unit::army_type(gs, unit), UnitPrototype::BLITZ) {
			return true;
		}
		again
	}

	/// What stops it moving from (x, y) to the neighbouring (to_x, to_y): 0 for
	/// nothing (a city of its own there, an air unit, or the terrain lets it), 1
	/// for a land unit's terrain that it may cross only from road to road, 2 for
	/// a sea unit's land, or the land of both corners a diagonal step passes
	/// between, 3 for a land unit's water without a transport there, 4 for a sea
	/// unit's terrain it cannot land on. With `transport`, a land unit may board
	/// a transport on the water and a sea unit go where what it carries can
	/// disembark.
	pub fn cannot_get_to(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		to_x: i32,
		to_y: i32,
		transport: bool,
	) -> i32 {
		let gs = &*cx.gs;
		let owner = gs.units[unit].owner;
		if city_owner_at(gs, to_x, to_y) == owner {
			return 0;
		}
		let cls = scenario::unit_type(gs, gs.units[unit].r#type).unit_class;
		if cls == UnitPrototype::AIR {
			return 0;
		}
		let map = &gs.scenario.map;
		if cls == UnitPrototype::SEA {
			if is_water(gs, x, y) && is_water(gs, to_x, to_y) {
				let n = map.neighbor_index(x, y, to_x, to_y, 9);
				if n == 2 || n == 4 || n == 6 || n == 8 {
					// The two tiles a diagonal step passes between: the
					// neighbours before and after it, n - 2 and n (mod 8).
					let corner = |k: i32| {
						let (dx, dy) = neighbor_offset(k % 8 + 1);
						(map.wrap_x(x + dx), map.wrap_y(y + dy))
					};
					let (ax, ay) = corner(n + 6);
					let (bx, by) = corner(n);
					let water_at = |tx: i32, ty: i32| map.in_bounds(tx, ty) && is_water(gs, tx, ty);
					if !water_at(ax, ay) && !water_at(bx, by) {
						return 2;
					}
				}
			}
			if (!transport || !Unit::can_unload_transport(gs, unit, to_x, to_y))
				&& !is_water(gs, to_x, to_y)
			{
				return 2;
			}
			let terrain = scenario::terrain(gs, terrain_type(gs, to_x, to_y));
			if terrain.impassable == 0
				&& (!ability_of(gs, unit, UnitPrototype::WHEELED)
					|| terrain.impassable_by_wheeled == 0)
			{
				return 0;
			}
			return 4;
		}
		if is_water(gs, to_x, to_y)
			&& (Unit::transport_available(cx, unit, to_x, to_y, false).is_none() || !transport)
		{
			return 3;
		}
		let gs = &*cx.gs;
		let terrain = scenario::terrain(gs, terrain_type(gs, to_x, to_y));
		if terrain.impassable == 0 {
			let of_army = Unit::army_type(gs, unit);
			if !type_or_army_has(gs, unit, of_army, UnitPrototype::WHEELED)
				|| terrain.impassable_by_wheeled == 0
			{
				return 0;
			}
		}
		let road = |tx: i32, ty: i32| gs.tiles[gs.scenario.map.tile_at(gs, tx, ty)].has_road(gs, 0);
		if road(to_x, to_y) && road(x, y) {
			return 0;
		}
		1
	}

	/// Why it cannot step to the neighbouring tile in a direction (neighbor_offset's
	/// index), 0 if it can: 2 without moves left, 3, 5, 7 and 6 against units or a
	/// city it cannot attack, 4 a city a sea or air unit attacks, 8 after an attack
	/// without blitz, 9 and 0xa into the territory of a player it is at peace with,
	/// 0xc, 0xd, 0xf and 0x11 for cannot_get_to's 1 to 4, 0x10 off the map.
	/// `amphibious` lets an amphibious unit that has attacked attack from the sea.
	pub fn can_move_unit(cx: &mut Cx<'_>, unit: UnitRef, direction: i32, amphibious: bool) -> i32 {
		let mut found = DestinationInfo::default();
		let owner = cx.gs.units[unit].owner;
		let (dx, dy) = neighbor_offset(direction);
		let map = &cx.gs.scenario.map;
		let nx = map.wrap_x(cx.gs.units[unit].x + dx);
		let ny = map.wrap_y(cx.gs.units[unit].y + dy);
		if Unit::destination_info_at(cx.gs, unit, &mut found, nx, ny) {
			return 0x10;
		}
		let gs = &*cx.gs;
		let unit_data = &gs.units[unit];
		let water = is_water(gs, unit_data.x, unit_data.y);
		if inlined_moves_left(gs, unit, unit_data.moves_used) == 0 {
			return 2;
		}
		let has = |ability: u32| ability_of(gs, unit, ability);
		let attack = || Unit::attack_strength(gs, unit);
		let attacked = || unit_data.status & HAS_ATTACKED != 0 && !has(UnitPrototype::BLITZ);
		// Whether its type or its army's has hidden nationality.
		let hidden = || {
			type_or_army_has(
				gs,
				unit,
				Unit::army_type(gs, unit),
				UnitPrototype::HIDDEN_NATIONALITY,
			)
		};
		let peaceful = |other: i32| {
			other > 0 && other != owner && !player(gs, owner as u32).is_at_war_with(other as u32)
		};
		let land = scenario::unit_type(gs, unit_data.r#type).unit_class == UnitPrototype::LAND;
		let holder = found.owner;
		if holder != -1 && holder != owner {
			if attack() == 0 {
				return 3;
			}
			if !land {
				return 4;
			}
			if water {
				if !has(UnitPrototype::AMPHIBIOUS) || attack() <= 0 {
					return 5;
				}
				if unit_data.status & HAS_ATTACKED != 0 && !has(UnitPrototype::BLITZ) && !amphibious
				{
					return 5;
				}
			}
			let city = gs.tiles[gs.scenario.map.tile_at(gs, found.x, found.y)].has_city();
			if attacked() && (city || !hidden()) {
				return 8;
			}
			if !attacked() && city && hidden() {
				has(UnitPrototype::HIDDEN_NATIONALITY);
				if peaceful(holder) {
					return 0x0a;
				}
			}
		}
		let occupier = found.occupier;
		if occupier != -1 && occupier != owner {
			if attack() == 0 {
				return 7;
			}
			let (mut walk, mut done) = (false, false);
			if land && water {
				if has(UnitPrototype::AMPHIBIOUS) && attack() > 0 {
					if unit_data.status & HAS_ATTACKED == 0 {
						done = true;
					} else if !has(UnitPrototype::BLITZ) {
						walk = true;
					}
				} else {
					walk = true;
				}
			}
			if walk {
				let mut next = 0;
				let mut slot = first_unit_at(gs, found.x, found.y, &mut next);
				while slot != -1 {
					if let Some(v) = find_unit(gs, slot)
						&& gs.units[v].owner != owner
						&& Unit::defence_strength(gs, v) > 0
					{
						return 6;
					}
					let at = next;
					slot = gs.tile_units.get(at, &mut next);
				}
			}
			if !done && attacked() {
				return 8;
			}
		}
		let (ux, uy) = (unit_data.x, unit_data.y);
		match Unit::cannot_get_to(cx, unit, ux, uy, found.x, found.y, true) {
			1 => return 0x0c,
			2 => return 0x0d,
			3 => return 0x0f,
			4 => return 0x11,
			_ => {}
		}
		let gs = &*cx.gs;
		let first = found.holder;
		if type_or_army_has(
			gs,
			unit,
			Unit::army_type(gs, unit),
			UnitPrototype::HIDDEN_NATIONALITY,
		) {
			return 0;
		}
		if first > 0 && first != owner && !player(gs, owner as u32).is_at_war_with(first as u32) {
			9
		} else {
			0
		}
	}

	/// The same of a teleport to (x, y) (0x005c40e0): without the direction, the
	/// amphibious attack, a city's hidden nationality and its 0x0a.
	pub fn can_teleport_unit_to(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> i32 {
		let mut h = DestinationInfo::default();
		let owner = cx.gs.units[unit].owner;
		if Unit::destination_info_at(cx.gs, unit, &mut h, x, y) {
			return 0x10;
		}
		let gs = &*cx.gs;
		let unit_data = &gs.units[unit];
		let map = &gs.scenario.map;
		let water = is_water(gs, unit_data.x, unit_data.y);
		if inlined_moves_left(gs, unit, unit_data.moves_used) == 0 {
			return 2;
		}
		let has = |ability: u32| ability_of(gs, unit, ability);
		let attack = || Unit::attack_strength(gs, unit);
		let attacked = unit_data.status & HAS_ATTACKED != 0;
		let land = scenario::unit_type(gs, unit_data.r#type).unit_class == UnitPrototype::LAND;
		if h.owner != -1 && h.owner != owner {
			if attack() == 0 {
				return 3;
			}
			if !land {
				return 4;
			}
			if water {
				if !has(UnitPrototype::AMPHIBIOUS) || attack() <= 0 {
					return 5;
				}
				if attacked && !has(UnitPrototype::BLITZ) {
					return 5;
				}
			}
			if attacked && !has(UnitPrototype::BLITZ) {
				return 8;
			}
		}
		if h.occupier != -1 && h.occupier != owner {
			if attack() == 0 {
				return 7;
			}
			let (mut walk, mut landing) = (false, false);
			if land && water {
				if has(UnitPrototype::AMPHIBIOUS) && attack() > 0 {
					if !attacked {
						landing = true;
					} else if !has(UnitPrototype::BLITZ) {
						walk = true;
					}
				} else {
					walk = true;
				}
			}
			if walk && map.in_bounds(h.x, h.y) {
				let mut next = y;
				let mut s = Stack { next: &mut next };
				let mut slot = s.first(gs, map.tile_at(gs, h.x, h.y));
				while slot != -1 {
					if let Some(v) = find_unit(gs, slot)
						&& gs.units[v].owner != owner
						&& Unit::defence_strength(gs, v) > 0
					{
						return 6;
					}
					slot = s.after(gs);
				}
			}
			if !landing
				&& attacked
				&& !type_or_army_has(gs, unit, Unit::army_type(gs, unit), UnitPrototype::BLITZ)
			{
				return 8;
			}
		}
		let (ux, uy) = (unit_data.x, unit_data.y);
		match Unit::cannot_get_to(cx, unit, ux, uy, h.x, h.y, true) {
			1 => return 0x0c,
			2 => return 0x0d,
			3 => return 0x0f,
			4 => return 0x11,
			_ => {}
		}
		let gs = &*cx.gs;
		if type_or_army_has(
			gs,
			unit,
			Unit::army_type(gs, unit),
			UnitPrototype::HIDDEN_NATIONALITY,
		) {
			return 0;
		}
		let first = h.holder;
		if first > 0 && first != owner && !player(gs, owner as u32).is_at_war_with(first as u32) {
			9
		} else {
			0
		}
	}

	/// Whether `passenger` can board it, a transport of the same owner on the
	/// passenger's tile: room for it and what it carries, its class against the
	/// transport's restrictions (aircraft, foot units, tactical missiles), an army
	/// only into an army.
	pub fn can_carry(gs: &GameState, transport: UnitRef, passenger: UnitRef) -> bool {
		let has = |unit_ref: UnitRef, ability: u32| ability_of(gs, unit_ref, ability);
		if passenger == transport {
			return false;
		}
		if Unit::cargo_room_available(gs, transport) < 0 {
			return false;
		}
		if Unit::cargo_room_available(gs, transport) <= 0 {
			return false;
		}
		if gs.units[transport].container != -1 {
			return false;
		}
		let passenger_data = &gs.units[passenger];
		let passenger_type = scenario::unit_type(gs, passenger_data.r#type);
		let mut carries = passenger_type.capacity;
		if has(passenger, UnitPrototype::ARMY)
			&& Leader::count_wonders_with_small_flag(
				gs,
				passenger_data.owner,
				CARRIES_ONE_MORE,
				None,
			) > 0
		{
			carries = (carries as u32).wrapping_add(1) as i32;
		}
		if carries != 0 {
			if !has(passenger, UnitPrototype::ARMY) || has(transport, UnitPrototype::ARMY) {
				return false;
			}
			let mut left = Unit::cargo_room_available(gs, transport);
			if left < 0 {
				left = 0;
			} else {
				left = Unit::cargo_room_available(gs, transport);
			}
			let mut cargo_count = 0u32;
			let mut next = 0;
			let mut slot = first_unit_at(gs, passenger_data.x, passenger_data.y, &mut next);
			while slot != -1 {
				if let Some(cargo) = find_unit(gs, slot)
					&& gs.units[cargo].container == passenger_data.id
				{
					cargo_count = cargo_count
						.wrapping_add(1)
						.wrapping_add(Unit::current_cargo(gs, cargo) as u32);
				}
				let at = next;
				slot = gs.tile_units.get(at, &mut next);
			}
			if left < cargo_count.wrapping_add(1) as i32 {
				return false;
			}
		}
		let p_class = passenger_type.unit_class;
		let type_or_army = |unit_ref: UnitRef, ability: u32| {
			type_or_army_has(gs, unit_ref, Unit::army_type(gs, unit_ref), ability)
		};
		let transport_type = scenario::unit_type(gs, gs.units[transport].r#type);
		let carried_class = if type_or_army(transport, UnitPrototype::CARRIES_ONLY_AIRCRAFT) {
			UnitPrototype::AIR
		} else {
			UnitPrototype::LAND
		};
		if p_class != carried_class {
			return false;
		}
		if has(transport, UnitPrototype::ARMY)
			&& passenger_type.unit_class != transport_type.unit_class
		{
			return false;
		}
		if has(transport, UnitPrototype::ARMY) {
			if Unit::attack_strength(gs, passenger) <= 0 {
				return false;
			}
			if Unit::defence_strength(gs, passenger) <= 0 {
				return false;
			}
		}
		if type_or_army(transport, UnitPrototype::CARRIES_ONLY_FOOT_UNITS)
			&& (passenger_type.unit_class != UnitPrototype::LAND
				|| !has(passenger, UnitPrototype::FOOT_UNIT))
		{
			return false;
		}
		if type_or_army(transport, UnitPrototype::CARRIES_ONLY_TACTICAL_MISSILES)
			&& !type_or_army(passenger, UnitPrototype::TACTICAL_MISSILE)
		{
			return false;
		}
		if has(passenger, UnitPrototype::TACTICAL_MISSILE)
			&& !has(transport, UnitPrototype::CARRIES_ONLY_TACTICAL_MISSILES)
		{
			return false;
		}
		true
	}

	/// A transport on (x, y) that it can board, or none: the first, or with `ask`
	/// for the player at the screen the one the player picks among several.
	pub fn transport_available(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		ask: bool,
	) -> Option<UnitRef> {
		let mut popup = Popup::new(cx, PopupKind::UnitSelection);
		let chosen = choose_transport(cx, &mut popup, unit, x, y, ask);
		popup.release(cx);
		chosen
	}

	/// Unit::canExitTransport permits unloading in place, even without moves.
	pub(super) fn can_exit_transport(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		if gs.scenario.map.in_bounds(x, y) && !gs.units[unit].is_at(x, y) {
			let terrain = terrain_type(gs, x, y);
			if Unit::terrain_impassable(gs, unit, terrain) {
				return false;
			}
			if Unit::moves_left(gs, unit) <= 0 {
				return false;
			}
			let holder = holder_at(gs, x, y, -1, true);
			if holder != -1
				&& holder != gs.units[unit].owner
				&& !Unit::can_amphibious_assault(gs, unit, false)
			{
				return false;
			}
		}
		true
	}

	/// Whether one of the units it carries can go ashore at (x, y): one with moves
	/// left onto passable terrain, a tile no one holds or its owner's, or an
	/// amphibious unit's attack; a carrier of aircraft only into a city.
	pub fn can_unload_transport(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let map = &gs.scenario.map;
		if map.in_bounds(x, y)
			&& type_or_army_has(
				gs,
				unit,
				Unit::army_type(gs, unit),
				UnitPrototype::CARRIES_ONLY_AIRCRAFT,
			)
			&& !gs.tiles[map.tile_at(gs, x, y)].has_city()
		{
			return false;
		}
		let unit_data = &gs.units[unit];
		if !map.in_bounds(unit_data.x, unit_data.y) {
			return false;
		}
		let mut next = x;
		let mut s = Stack { next: &mut next };
		let mut slot = s.first(gs, map.tile_at(gs, unit_data.x, unit_data.y));
		while slot != -1 {
			if let Some(v) = find_unit(gs, slot)
				&& gs.units[v].container == unit_data.id
				&& Unit::can_exit_transport(gs, v, x, y)
			{
				return true;
			}
			slot = s.after(gs);
		}
		false
	}
}

/// transport_available's walk of the tile's units, with its popup: a choice for
/// each transport the unit can board, its name and free room, for the
/// player at the screen.
fn choose_transport(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	unit: UnitRef,
	x: i32,
	y: i32,
	ask: bool,
) -> Option<UnitRef> {
	let owner = cx.gs.units[unit].owner;
	let at_screen = |cx: &Cx<'_>| cx.ui.screen_player() == owner;
	if ask && at_screen(cx) {
		popup.text(
			cx,
			source_literals::STR_SELECT_TRANSPORT,
			0xFFFF_FFFFu32 as i32,
			None,
			Popup::CANCEL,
		);
	}
	if !cx.gs.scenario.map.in_bounds(x, y) {
		return None;
	}
	let mut next = 0;
	let mut s = Stack { next: &mut next };
	let t = cx.gs.scenario.map.tile_at(cx.gs, x, y);
	let mut slot = s.first(cx.gs, t);
	if slot == -1 {
		return None;
	}
	let mut found = 0u32;
	let mut first = None;
	loop {
		if let Some(other_unit) = find_unit(cx.gs, slot)
			&& cx.gs.units[other_unit].owner == owner
			&& Unit::can_carry(cx.gs, other_unit, unit)
		{
			found += 1;
			if !ask {
				return Some(other_unit);
			}
			if found == 1 {
				first = Some(other_unit);
			}
			if at_screen(cx) {
				transport_choice(cx, popup, other_unit);
			}
		}
		slot = s.after(cx.gs);
		if slot == -1 {
			break;
		}
	}
	if found == 0 {
		return None;
	}
	if found == 1 || !at_screen(cx) {
		return first;
	}
	let choice = popup.show(cx);
	find_unit(cx.gs, choice)
}

/// A transport's choice: its name (or its type's), a space, and in
/// parentheses the label of the space available and its free room, in the
/// game's temporary string, as the original inlines strcat. The room's text
/// has room for any number.
fn transport_choice(cx: &mut Cx<'_>, popup: &mut Popup, unit: UnitRef) {
	let gs = &*cx.gs;
	let es = &mut *cx.es;
	es.temp_str[0] = 0;
	let vu = &gs.units[unit];
	let vt = scenario::unit_type(gs, vu.r#type);
	es.temp_str.append(if vu.name[0] != 0 {
		vu.name.view()
	} else {
		vt.name.view()
	});
	es.temp_str.append(STR_SPACE.get());
	es.temp_str.append(STR_OPEN_PAREN.get());
	let label = crate::state::labels::get(gs, es, labels::SPACE_AVAILABLE)
		.expect("the labels are loaded while a game runs")
		.to_vec();
	es.temp_str.append(&label);
	es.temp_str.append(STR_SPACE.get());
	let mut left = Unit::cargo_room_available(gs, unit);
	left = if left >= 0 {
		Unit::cargo_room_available(gs, unit)
	} else {
		0
	};
	let mut number = [0u8; 12];
	write_decimal(&mut number, left);
	es.temp_str.append(until_nul(&number));
	es.temp_str.append(STR_CLOSE_PAREN.get());
	let text = es.temp_str.view().to_vec();
	let id = vu.id;
	popup.add_choice(cx, &text, id);
}
