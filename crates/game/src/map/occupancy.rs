//! Who holds a tile: the owners of the city, the building and the units at
//! (x, y), and the count of the units there that pass a filter.

use crate::biq::unit_type::UnitPrototype;
use crate::map::Tile;
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{GameState, scenario};
use crate::unit::{TileUnits, Unit, UnitRef, find_unit};

const NONE: i32 = -1;
const BARBARIANS: i32 = 0;
/// The building the filters' wonders count: the small wonder flag 4.
const CARRIES_ONE_MORE: u32 = 4;

/// The original's tile_units_get inlined with `next` in a register.
fn step(list: &TileUnits, slot: i32, next: &mut i32) -> i32 {
	if let Some(slots) = &list.slots
		&& slot >= 0
		&& slot <= list.last
	{
		let s = &slots[slot as usize];
		*next = s.next;
		return s.unit;
	}
	*next = -1;
	list.no_unit
}

fn ability_of(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}

fn visible_to(gs: &GameState, unit: UnitRef, player: i32) -> bool {
	Unit::is_visible_to(gs, unit, player, 1)
}

/// Its owner as the player sees it, which owner_seen_by gives; the queries
/// that hold only the game's state for reading ask it here.
fn owner_seen(gs: &GameState, unit: UnitRef, player: i32) -> i32 {
	let owner = gs.units[unit].owner;
	if ability_of(gs, unit, UnitPrototype::HIDDEN_NATIONALITY)
		&& player != -1
		&& player != BARBARIANS
		&& player != owner
	{
		return BARBARIANS;
	}
	owner
}

/// Whether the search of the occupiers stops at a unit that `counts` lets
/// through: at the first owner but the barbarians, who are what it finds,
/// as is a unit of hidden nationality not the player's, only where no one
/// else's unit is. `found` starts as -1.
fn occupies(
	gs: &mut GameState,
	unit: UnitRef,
	player: i32,
	found: &mut i32,
	counts: impl FnOnce(&mut GameState) -> bool,
) -> bool {
	if !counts(gs) {
		return false;
	}
	let owner = gs.units[unit].owner;
	if ability_of(gs, unit, UnitPrototype::HIDDEN_NATIONALITY)
		&& player != -1
		&& player != BARBARIANS
		&& player != owner
	{
		*found = BARBARIANS;
		return false;
	}
	*found = owner;
	*found != BARBARIANS
}

/// The stack ends at the first -1 unit. A vacated unit slot in the
/// middle of the list contributes nothing to the count.
pub(crate) fn units_on<'g>(gs: &'g GameState, tile: &Tile) -> impl Iterator<Item = UnitRef> + 'g {
	let mut next = tile.stack_index();
	std::iter::from_fn(move || {
		let slot = step(&gs.tile_units, next, &mut next);
		(slot != -1).then_some(slot)
	})
	.filter_map(|slot| find_unit(&gs.unit_list, slot))
}

/// Filter 6 only counts defenders, so a search for an undefended tile
/// can stop as soon as it finds one.
pub(crate) fn has_defender(gs: &GameState, tile: &Tile, player: i32, class: i32) -> bool {
	units_on(gs, tile).any(|u| defends(gs, u, player, class))
}

fn defends(gs: &GameState, unit: UnitRef, player: i32, class: i32) -> bool {
	(class == -1 || scenario::unit_type(gs, gs.units[unit].r#type).unit_class == class)
		&& Unit::defence_strength(gs, unit) > 0
		&& (player == -1 || visible_to(gs, unit, player))
}

/// What the count's filters ask of a unit, by `filter`: a change of the
/// count. `seen(player_slot)` is whether that player (-1 for any) sees it; the original
/// asks it first, of a, b or d by the filter.
#[inline]
fn counted(gs: &GameState, unit: UnitRef, filter: u32, a: i32, b: i32, d: i32) -> i32 {
	let seen =
		|gs: &GameState, player_slot: i32| player_slot == -1 || visible_to(gs, unit, player_slot);
	let unit_type = gs.units[unit].r#type;
	let of_class = |gs: &GameState| b == -1 || scenario::unit_type(gs, unit_type).unit_class == b;
	let strategy = |gs: &GameState| {
		scenario::unit_type(gs, unit_type).ai_strategies & 1u32 << (a as u32 & 31) != 0
	};
	// A container of `id`, -1 for any (or none).
	let r#in = |gs: &GameState, id: i32| id == -1 || gs.units[unit].container == id;
	let action = |gs: &GameState| {
		let word = scenario::unit_type(gs, unit_type).actions[(a as u32 >> 28) as usize];
		word & a as u32 & UnitPrototype::ACTION_BITS != 0
	};
	let attack = |gs: &GameState| Unit::attack_strength(gs, unit) > 0;
	let defence = |gs: &GameState| Unit::defence_strength(gs, unit) > 0;
	let ability = |gs: &GameState, which: u32| ability_of(gs, unit, which);
	fn b2i(v: bool) -> i32 {
		i32::from(v)
	}
	match filter {
		0x00 => b2i(seen(gs, a)),
		0x01 => b2i(seen(gs, b) && gs.units[unit].r#type == a),
		0x02 => b2i(seen(gs, b) && strategy(gs)),
		0x03 => b2i(seen(gs, b)
			&& strategy(gs)
			&& gs.units[unit].protected_unit() == -1
			&& gs.units[unit].container == -1),
		0x04 => b2i(of_class(gs) && seen(gs, a) && (attack(gs) || defence(gs))),
		0x05 => b2i(of_class(gs) && seen(gs, a) && attack(gs)),
		0x06 => b2i(defends(gs, unit, a, b)),
		0x07 => b2i(of_class(gs)
			&& seen(gs, a)
			&& scenario::unit_type(gs, unit_type).bombard_strength > 0),
		0x08 => b2i(seen(gs, b) && ability(gs, a as u32)),
		0x09 => {
			// What a unit outside a container carries, an army one more with
			// the wonder; a unit in one takes one off.
			if !seen(gs, a) {
				return 0;
			}
			if gs.units[unit].container != -1 {
				return -1;
			}
			let more = |gs: &GameState| {
				let owner = gs.units[unit].owner;
				Leader::count_wonders_with_small_flag(gs, owner, CARRIES_ONE_MORE, None) > 0
			};
			let capacity = scenario::unit_type(gs, unit_type).capacity;
			if ability(gs, UnitPrototype::ARMY) && more(gs) {
				return (capacity as u32 + 1) as i32;
			}
			capacity
		}
		0x0a => b2i(seen(gs, d) && r#in(gs, b) && gs.units[unit].r#type == a),
		0x0b => b2i(seen(gs, d) && r#in(gs, b) && strategy(gs)),
		0x0c => b2i(seen(gs, d) && r#in(gs, b) && ability(gs, a as u32)),
		0x0d => b2i(seen(gs, b)
			&& r#in(gs, a)
			&& ability(gs, UnitPrototype::AMPHIBIOUS)
			&& attack(gs)
			&& (gs.units[unit].status & 4 == 0 || ability(gs, UnitPrototype::BLITZ))),
		0x0e => b2i(seen(gs, b) && gs.units[unit].orders == a),
		0x0f | 0x10 => b2i(seen(gs, b) && action(gs)),
		0x11 => b2i(seen(gs, a) && gs.units[unit].battle.network_action_lock != 0),
		0x12 => b2i(seen(gs, a) && ability(gs, UnitPrototype::KING)),
		0x13 => b2i(seen(gs, a) && ability(gs, UnitPrototype::FLAG_UNIT)),
		0x14 => b2i(seen(gs, b) && r#in(gs, a) && ability(gs, UnitPrototype::FLAG_UNIT)),
		0x15 => b2i(seen(gs, a) && gs.units[unit].princess_race != -1),
		0x16 => b2i(seen(gs, b) && r#in(gs, a) && gs.units[unit].princess_race != -1),
		_ => 0,
	}
}

impl Unit {
	/// Its owner as a player sees it: the barbarians (0) for a unit of hidden
	/// nationality that is not the player's, unless the player is -1 or the
	/// barbarians themselves.
	pub fn owner_seen_by(gs: &mut GameState, unit: UnitRef, player: i32) -> i32 {
		owner_seen(gs, unit, player)
	}
}

/// The Unit* overload of stack_check uses the tile under the unit.
/// An empty slot has no stack.
pub fn count_units_in_stack(
	gs: &mut GameState,
	unit: Option<UnitRef>,
	filter: u32,
	a: i32,
	b: i32,
	d: i32,
) -> i32 {
	let Some(unit) = unit else {
		return 0;
	};
	let (x, y) = (gs.units[unit].x, gs.units[unit].y);
	count_units_at(gs, x, y, filter, a, b, d)
}

// Both tail-jump to the tile's method.

/// The owner of the city at (x, y) on the game's map, -1 for none.
pub fn city_owner_at(gs: &GameState, x: i32, y: i32) -> i32 {
	let map = &gs.scenario.map;
	gs.tiles[map.tile_at(gs, x, y)].city_owner(gs)
}

/// The owner of the colony (or other building) there.
pub fn building_owner_at(gs: &GameState, x: i32, y: i32) -> i32 {
	let map = &gs.scenario.map;
	gs.tiles[map.tile_at(gs, x, y)].satellite_owner(gs)
}

/// The owner of the first unit there that a combat would meet, one with an
/// attack or a defence, of those the player sees where `by_sight`: a unit of
/// hidden nationality not the player's counts as the barbarians', and the
/// barbarians' only where no one else's unit is there. The walk's next slot
/// is in x's argument slot.
pub fn combat_occupier_at(gs: &mut GameState, x: i32, y: i32, player: i32, by_sight: bool) -> i32 {
	let mut x_slot_storage = x;
	let mut found = NONE;
	if !gs.scenario.map.in_bounds(x, y) {
		return found;
	}
	let t = gs.scenario.map.tile_at(gs, x, y);
	let mut slot = Stack {
		next: &mut x_slot_storage,
	}
	.first(gs, t);
	while slot != -1 {
		if let Some(unit) = find_unit(&gs.unit_list, slot) {
			let counts = |gs: &mut GameState| {
				if Unit::attack_strength(gs, unit) <= 0 && Unit::defence_strength(gs, unit) <= 0 {
					return false;
				}
				!by_sight || player == -1 || visible_to(gs, unit, player)
			};
			if occupies(gs, unit, player, &mut found, counts) {
				return found;
			}
		}
		slot = Stack {
			next: &mut x_slot_storage,
		}
		.after(gs);
	}
	found
}

/// The same of any unit there.
pub fn occupier_at(gs: &GameState, x: i32, y: i32, player: i32, by_sight: bool) -> i32 {
	let mut found = NONE;
	let map = &gs.scenario.map;
	if !map.in_bounds(x, y) {
		return found;
	}
	let list = &gs.tile_units;
	let mut next = 0;
	let t = map.tile_at(gs, x, y);
	let mut slot = step(list, gs.tiles[t].stack_index(), &mut next);
	while slot != -1 {
		if let Some(unit) = find_unit(&gs.unit_list, slot)
			&& (!by_sight || player == -1 || visible_to(gs, unit, player))
		{
			let owner = gs.units[unit].owner;
			if ability_of(gs, unit, UnitPrototype::HIDDEN_NATIONALITY)
				&& player != -1
				&& player != BARBARIANS
				&& player != owner
			{
				found = BARBARIANS;
			} else {
				found = owner;
				if found != BARBARIANS {
					return found;
				}
			}
		}
		slot = step(list, next, &mut next);
	}
	found
}

/// The holder of (x, y) as the player sees it: the owner of the city there;
/// else that of the first unit there that the player sees, where `by_sight`,
/// the barbarians only where theirs are all there is, and on a building's
/// tile the building's owner where it sees none; and for none the
/// barbarians (0) where the tile has a camp. Barbarian camps use player 0
/// here, unlike the usual unowned value of -1.
pub fn holder_at(gs: &GameState, x: i32, y: i32, player: i32, by_sight: bool) -> i32 {
	let map = &gs.scenario.map;
	holder_of(
		gs,
		&gs.tiles[map.tile_at(gs, x, y)],
		player,
		by_sight,
		map.in_bounds(x, y),
	)
}

/// The unit list is only walked on the map. A city, building or camp on
/// the tile given by an out-of-bounds index can still have an owner.
pub(crate) fn holder_of(
	gs: &GameState,
	here: &Tile,
	player: i32,
	by_sight: bool,
	on_map: bool,
) -> i32 {
	let list = &gs.tile_units;
	// Whether the player sees the unit, and its owner as the player sees it.
	let seen = |unit: UnitRef| !by_sight || player == -1 || visible_to(gs, unit, player);
	let owner = |unit: UnitRef| owner_seen(gs, unit, player);
	// The walk of the tile's units, as tile_units_get gives them: the owner
	// of the first unit seen that is not the barbarians', or theirs.
	let walk = || {
		let mut found = NONE;
		let mut next = 0;
		let mut slot = step(list, here.stack_index(), &mut next);
		while slot != -1 {
			if let Some(unit) = find_unit(&gs.unit_list, slot)
				&& seen(unit)
			{
				found = owner(unit);
				if found != BARBARIANS {
					break;
				}
			}
			slot = step(list, next, &mut next);
		}
		found
	};
	let result = if here.has_city() {
		here.city_owner(gs)
	} else {
		let found = if on_map && here.has_units() {
			walk()
		} else {
			NONE
		};
		if found == NONE && here.has_satellite() {
			here.satellite_owner(gs)
		} else {
			found
		}
	};
	if result == NONE {
		let camp_of = if player == -1 { 0 } else { player as u32 };
		if here.has_barbarian_camp(camp_of) {
			return BARBARIANS;
		}
	}
	result
}

/// The coordinate overload of stack_check counts matching units or, for
/// some filters, their cargo.
pub fn count_units_at(gs: &GameState, x: i32, y: i32, filter: u32, a: i32, b: i32, d: i32) -> i32 {
	if !gs.scenario.map.in_bounds(x, y) {
		return 0;
	}
	let tile = &gs.tiles[gs.scenario.map.tile_at(gs, x, y)];
	units_on(gs, tile).fold(0i32, |count, u| {
		count.wrapping_add(counted(gs, u, filter, a, b, d))
	})
}
