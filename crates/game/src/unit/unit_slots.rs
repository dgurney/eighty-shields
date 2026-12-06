//! The unit vtable's small slots (Unit's slot constants): its sea,
//! whether a player or a unit is its enemy, its AI's upgrade, the target
//! of its type's strategy, whether an escorter is with it, its orders'
//! clearing, and its AI's values of a target unit, of a telepad's site
//! and of a tile.

use civ3_base::x86::ftol;

use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::{combat_occupier_at, holder_at};
use crate::map::{Map, wrap_coord};
use crate::player::Player;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, map, player, scenario};
use crate::unit::{Unit, UnitRef};

mod source_literals {
	civ3_base::literal!(pub double_1_1: f64 = f64::from_bits(0x3ff1_9999_9999_999a));
	civ3_base::literal!(pub double_1_2: f64 = f64::from_bits(0x3ff3_3333_3333_3333));
	civ3_base::literal!(pub double_1_25: f64 = f64::from_bits(0x3ff4_0000_0000_0000));
	civ3_base::literal!(pub double_1_5: f64 = f64::from_bits(0x3ff8_0000_0000_0000));
}

/// The special actions of a telepad and of a teleport (C3X's telepad
/// flags), and three of their word's others that a target's value counts.
const telepad: u32 = 0x1000_4000;
const teleports: u32 = 0x1000_8000;
/// The upgrade's command, and the AI strategy that upgrades a leader-like
/// unit anyway, and the one whose type sets a target.
const upgrade_command: u32 = 0x1000_0100;
const strategy_upgrades: u32 = 1 << 1;
const strategy_targets: u32 = 1 << 13;
/// The status bits that clearing the orders drops.
const cleared_status: u32 = 0x180;

fn special_actions(gs: &GameState, r#type: i32) -> u32 {
	scenario::unit_type(gs, r#type).actions[UnitType::special_actions as usize]
}

impl Unit {
	pub fn set_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) {
		if scenario::unit_type(gs, gs.units[unit].r#type).ai_strategies & strategy_targets == 0 {
			return;
		}
		if !Unit::site_unclaimed(gs, unit, x, y) {
			return;
		}
		let u = &mut gs.units[unit];
		u.target_x = x;
		u.target_y = y;
	}

	pub fn adjacent_sea(gs: &mut GameState, unit: UnitRef) -> i32 {
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if let Some(city) = city_at(gs, x, y) {
			return City::largest_adjacent_sea(gs, city);
		}
		let t = &gs.tiles[map::tile_at(gs, x, y)];
		if t.is_water() == 0 {
			return -1;
		}
		i32::from(gs.tiles[map::tile_at(gs, x, y)].get_landmass())
	}

	/// A telepad's site for its AI where its type is a telepad (the closer, the
	/// more, 1000 over a fifth of the distance and one) or teleports (0), that
	/// its AI may drop at (by sea for a sea unit) and no one else holds, with a
	/// point more for each neighbour no enemy is on. The original tests the
	/// place itself, not the neighbour, against the map's bounds. The site's
	/// city, or none for a unit's site (find_teleport_target), picks between
	/// two copies of the same loop.
	pub fn ai_site_value(
		gs: &mut GameState,
		unit: UnitRef,
		x: i32,
		y: i32,
		arg: Option<CityRef>,
	) -> i32 {
		let (mut dx, mut dy) = (x, 0);
		gs.tiles[map::tile_at(gs, x, y)].get_landmass();
		let land = scenario::unit_type(gs, gs.units[unit].r#type).unit_class == UnitType::land;
		if !Unit::ai_can_drop_at(gs, unit, x, y, land) {
			return 0;
		}
		let owner = gs.units[unit].owner;
		let holder = holder_at(gs, x, y, owner, true);
		if holder != -1 && holder != owner {
			return 0;
		}
		let map = &gs.scenario.map;
		let d = map.distance(x, y, gs.units[unit].x, gs.units[unit].y);
		let actions = special_actions(gs, gs.units[unit].r#type);
		let mut value = if actions & telepad != 0 {
			if actions & teleports != 0 {
				0
			} else {
				1000 / (d / 5 + 1)
			}
		} else if actions & teleports != 0 {
			0
		} else {
			return 0;
		};
		let (width, height, wraps) = (map.width, map.height, map.wrap_flags);
		for k in 1..9 {
			neighbor_offset(k, &mut dx, &mut dy);
			let nx = wrap_coord(dx + x, width, wraps & Map::wraps_x != 0);
			let ny = wrap_coord(dy + y, height, wraps & Map::wraps_y != 0);
			if x < 0 || x >= width || y < 0 || y >= height {
				continue;
			}
			if combat_occupier_at(gs, nx, ny, owner, true) == -1 {
				value += 1;
			}
		}
		value
	}

	/// Of a target that it cannot outfight, 1; else its cost in fifties of
	/// shields, one for a transport and one, with 1.2, 1.5 or 1.25 times the
	/// target's attack and 1.1 times its defence added for some of its special
	/// actions, rounded down each step by _ftol, and three more for a telepad.
	pub fn ai_target_value(gs: &mut GameState, unit: UnitRef, target: UnitRef) -> i32 {
		let t = scenario::unit_type(gs, gs.units[target].r#type);
		let defence = t.defence;
		let value = t.shield_cost / 50 + i32::from(t.capacity > 0) + 1;
		if scenario::unit_type(gs, gs.units[unit].r#type).attack < defence {
			return 1;
		}
		let actions = t.actions[UnitType::special_actions as usize];
		let mut v = value;
		let mut add = |base: i32, factor: f64| {
			v = ftol(f64::from(base) * factor + f64::from(v));
		};
		if actions & 0x1002_0000 != 0 {
			add(t.attack, *source_literals::double_1_2.get());
		}
		if actions & 0x1004_0000 != 0 {
			add(t.attack, *source_literals::double_1_5.get());
		}
		if actions & 0x1001_0000 != 0 {
			add(t.attack, *source_literals::double_1_25.get());
		}
		if actions & teleports != 0 {
			add(defence, *source_literals::double_1_1.get());
		}
		if actions & telepad != 0 {
			v += 3;
		}
		v
	}

	/// From the vtable's site value: nothing in another player's territory but an
	/// enemy's, nor with another player's unit there, half for each telepad of
	/// its own there; then two for each of the 24 tiles around in another's
	/// territory and four more for an enemy's.
	pub fn ai_tile_value(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let (mut dx, mut dy) = (0, 0);
		let mut value = Unit::ai_site_value(gs, unit, x, y, None);
		let owner = gs.units[unit].owner;
		let here = i32::from(gs.tiles[map::tile_at(gs, x, y)].get_territory());
		if here != owner && !player(gs, owner as u32).is_at_war_with(here as u32) {
			return 0;
		}
		let map = &gs.scenario.map;
		if map.in_bounds(x, y) {
			let mut next = 0;
			let mut s = Stack { next: &mut next };
			let mut slot = s.first(gs, map::tile_at(gs, x, y));
			while slot != -1 {
				if let Some(v) = find_unit(gs, slot)
					&& v != unit
				{
					if gs.units[v].owner != owner {
						return 0;
					}
					if special_actions(gs, gs.units[v].r#type) & telepad != 0 {
						value /= 2;
					}
				}
				slot = s.after(gs);
			}
		}
		for k in 1..25 {
			neighbor_offset(k, &mut dx, &mut dy);
			let nx = map.wrap_x(dx + x);
			let ny = wrap_coord(dy + y, map.height, map.wrap_flags & Map::wraps_y != 0);
			if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
				continue;
			}
			let territory = i32::from(gs.tiles[map::tile_at(gs, nx, ny)].get_territory());
			if territory != owner {
				value += 2;
			}
			if player(gs, owner as u32).is_at_war_with(territory as u32) {
				value += 4;
			}
		}
		value
	}

	/// A unit that starts a golden age upgrades only of the strategy that lets
	/// it, or once its owner's golden age has been.
	pub fn ai_upgrade(cx: &mut Cx<'_>, unit: UnitRef) {
		if !Unit::can_perform_command(cx, unit, upgrade_command) {
			return;
		}
		let gs = &*cx.gs;
		let u = &gs.units[unit];
		if Unit::has_ability(gs, unit, UnitType::starts_golden_age as i32)
			&& scenario::unit_type(gs, u.r#type).ai_strategies & strategy_upgrades == 0
			&& player(gs, u.owner as u32).golden_age_end == -1
		{
			return;
		}
		Unit::upgrade(cx, unit, false);
	}

	pub fn clear_orders(cx: &mut Cx<'_>, unit: UnitRef) {
		Unit::set_state(cx, unit, Unit::no_orders);
		let u = &mut cx.gs.units[unit];
		let grouped = u.group_move != 0;
		u.automated = 0;
		u.status &= !cleared_status;
		if grouped {
			Unit::leave_group(cx, unit);
		}
		let u = &mut cx.gs.units[unit];
		u.target_x = -1;
		u.target_y = -1;
		u.ai_city = -1;
		Unit::set_escortee(cx, unit, -1);
	}

	pub fn escorter_here(gs: &mut GameState, unit: UnitRef) -> u8 {
		let mut cursor = 0;
		let mut id = gs.units[unit].next_escorter(&mut cursor, true);
		while id != -1 {
			if let Some(v) = find_unit(gs, id)
				&& gs.units[v].x == gs.units[unit].x
				&& gs.units[v].y == gs.units[unit].y
			{
				return 1;
			}
			id = gs.units[unit].next_escorter(&mut cursor, false);
		}
		0
	}

	/// With `by_contact`, the owner's war or its contact's bit 5 with the player;
	/// else its war. A unit of hidden nationality is also the enemy of a player
	/// its owner's mood is not 0 toward. The flag is its low byte, as the
	/// slot's caller passes it.
	pub fn is_enemy_of_player(
		gs: &mut GameState,
		unit: UnitRef,
		player: i32,
		by_contact_flag: u32,
	) -> u8 {
		let by_contact = by_contact_flag as u8 != 0;
		let owner = gs.units[unit].owner;
		let o = crate::state::player(gs, owner as u32);
		if by_contact {
			if o.at_war[player as usize] != 0 || o.contact[player as usize] & 0x20 != 0 {
				return 1;
			}
		} else if o.is_at_war_with(player as u32) {
			return 1;
		}
		if !Unit::has_ability(gs, unit, UnitType::hidden_nationality as i32) || owner == player {
			return 0;
		}
		u8::from(Player::mood_toward(gs, owner, player, 0) != 0)
	}

	/// Through the vtable's is_enemy_of_player: of the barbarians (0) for a unit
	/// of hidden nationality of another player, else of its owner.
	pub fn is_enemy_of_unit(
		gs: &mut GameState,
		unit: UnitRef,
		other: Option<UnitRef>,
		by_contact: bool,
	) -> u8 {
		let other = other.expect("the unit it may be the enemy of");
		let owner = gs.units[unit].owner;
		let hidden = Unit::has_ability(gs, other, UnitType::hidden_nationality as i32);
		let other_owner = gs.units[other].owner;
		let player = if hidden && owner != -1 && owner != 0 && owner != other_owner {
			0
		} else {
			other_owner
		};
		Unit::is_enemy_of_player(gs, unit, player, u32::from(by_contact))
	}
}
