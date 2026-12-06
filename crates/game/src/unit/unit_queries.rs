//! A unit's attributes, visibility, army, and escorter queries.

use civ3_base::x86::ftol;

use crate::biq::building::Building;
use crate::biq::civilization::Civilization;
use crate::biq::unit_type::UnitType;
use crate::map::map::neighbor_offset;
use crate::map::{Map, wrap_coord};
use crate::player::Player;
use crate::state::units::Stack;
use crate::state::{GameState, find_unit, map, player, scenario};
use crate::unit::{Unit, UnitRef};

mod source_literals {
	civ3_base::literal!(pub float_one_sixth: f32 = f32::from_bits(0x3e2a_aaab));
}

const no_type: i32 = -1;
const most_moves: i32 = 9999;
const rests: u32 = 1;
/// Center tile plus first two rings checked for line of sight and detecting
/// invisible units.
const sight_tiles: i32 = 25;
const state_0f: i32 = 0x0f;
const teleport_action: u32 = 1 << 15;
const precision_strike_tech: u32 = 0x80;

fn road_rate(gs: &GameState) -> i32 {
	gs.scenario.rules.road_movement_rate
}

fn race_of(gs: &GameState, p: i32) -> i32 {
	player(gs, p as u32).race
}
fn contact_of(gs: &GameState, p: i32, other: i32) -> u32 {
	player(gs, p as u32).contact[other as usize]
}

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}

fn unit_has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, u, ability as i32)
}

/// The units on its tile that are in it, each given to `f`: none off the
/// map.
fn each_in_army(gs: &GameState, u: UnitRef, mut f: impl FnMut(UnitRef)) {
	let map = &gs.scenario.map;
	let (x, y) = (gs.units[u].x, gs.units[u].y);
	if !map.in_bounds(x, y) {
		return;
	}
	let t = map::tile_at(gs, x, y);
	let mut next = 0;
	let mut s = Stack { next: &mut next };
	let id = gs.units[u].id;
	let mut slot = s.first(gs, t);
	while slot != -1 {
		if let Some(other) = find_unit(gs, slot)
			&& gs.units[other].container == id
		{
			f(other);
		}
		slot = s.after(gs);
	}
}

/// Rounded mean of an army's member strengths, or -1 if empty.
fn mean(sum: i32, count: i32) -> i32 {
	if sum == -1 {
		return -1;
	}
	((sum as u32).wrapping_add((count / 2) as u32) as i32) / count
}

fn army_strength(gs: &GameState, u: UnitRef, strength: fn(&GameState, UnitRef) -> i32) -> i32 {
	if !unit_has(gs, u, UnitType::army) {
		return -1;
	}
	let (mut sum, mut count) = (-1i32, 0i32);
	each_in_army(gs, u, |other| {
		count += 1;
		let v = strength(gs, other);
		sum = if sum == -1 {
			v
		} else {
			(sum as u32).wrapping_add(v as u32) as i32
		};
	});
	mean(sum, count)
}

fn escorter_slots(u: &Unit) -> u32 {
	u.escorters.ids.size()
}
fn escorter_at(u: &Unit, k: u32) -> i32 {
	u.escorters.ids.items()[k as usize]
}

impl Unit {
	/// Network battle opponent reference (0x005b2820, 0x005b2800).
	pub fn set_opponent(gs: &mut GameState, unit: UnitRef, other: Option<UnitRef>) -> i32 {
		let id = other.map_or(0, |o| gs.units[o].id);
		gs.units[unit].opponent = if other.is_some() { id } else { -1 };
		id
	}

	pub fn get_opponent(gs: &GameState, unit: UnitRef) -> Option<UnitRef> {
		find_unit(gs, gs.units[unit].opponent)
	}

	/// Whether it has an ability: its type has it, or the type of the units in it
	/// if it is an army of one type (army_type), but for the army ability itself.
	pub fn has_ability(gs: &GameState, unit: UnitRef, ability: i32) -> bool {
		let of_army = if ability as u32 != UnitType::army {
			Unit::army_type(gs, unit)
		} else {
			no_type
		};
		if type_has(gs, gs.units[unit].r#type, ability as u32) {
			return true;
		}
		of_army != no_type && type_has(gs, of_army, ability as u32)
	}

	/// Whether it moves onto a terrain at the cost of a road: its type's byte of
	/// ignore_movement_cost for it as it is, or with the army's type 0 or 1.
	pub fn ignores_movement_cost(gs: &mut GameState, unit: UnitRef, terrain: i32) -> u8 {
		let of_army = Unit::army_type(gs, unit);
		let own = scenario::unit_type(gs, gs.units[unit].r#type).ignore_movement_cost
			[terrain as u32 as usize];
		if of_army == no_type {
			return own;
		}
		u8::from(
			own != 0
				|| scenario::unit_type(gs, of_army).ignore_movement_cost[terrain as u32 as usize]
					!= 0,
		)
	}

	/// The type of the units in it if it is an army on the map and they are all
	/// of one type, else -1.
	pub fn army_type(gs: &GameState, unit: UnitRef) -> i32 {
		if !unit_has(gs, unit, UnitType::army) {
			return no_type;
		}
		let map = &gs.scenario.map;
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return no_type;
		}
		let t = map.tile_at(gs, x, y);
		let mut next = 0;
		let mut s = Stack { next: &mut next };
		let mut r#type = no_type;
		let mut slot = s.first(gs, t);
		while slot != -1 {
			if let Some(other) = find_unit(gs, slot)
				&& other != unit
			{
				let container = find_unit(gs, gs.units[other].container);
				if let Some(container) = container
					&& unit_has(gs, container, UnitType::army)
					&& container == unit
				{
					if r#type == no_type {
						r#type = gs.units[other].r#type;
					} else if r#type != gs.units[other].r#type {
						return no_type;
					}
				}
			}
			slot = s.after(gs);
		}
		r#type
	}

	/// The army it is in, or none.
	pub fn containing_army(gs: &mut GameState, unit: UnitRef) -> Option<UnitRef> {
		let container = find_unit(gs, gs.units[unit].container);
		container.filter(|&c| type_has(gs, gs.units[c].r#type, UnitType::army))
	}

	/// The id of the unit it escorts, or -1.
	pub fn escorted_unit(&mut self) -> i32 {
		self.escortee
	}

	/// Its escorters: how many there are (those on its tile by `here`); the
	/// next one's id after the slot in `walk`, which it moves there (from the
	/// start by `first`), -1 with `walk` -1 after the last; and whether `id` is
	/// one.
	pub fn escorter_count(gs: &mut GameState, unit: UnitRef, here: bool) -> i32 {
		let u = &gs.units[unit];
		let mut n = 0;
		if u.escorters.ids.first.is_none() {
			return 0;
		}
		for k in 0..escorter_slots(u) {
			let id = escorter_at(u, k);
			if id == -1 {
				continue;
			}
			let Some(other) = find_unit(gs, id) else {
				continue;
			};
			let other = &gs.units[other];
			if !here || (u.x == other.x && u.y == other.y) {
				n += 1;
			}
		}
		n
	}

	pub fn next_escorter(&mut self, walk: &mut i32, first: bool) -> i32 {
		let u = self;
		if first {
			*walk = -1;
		}
		if u.escorters.ids.first.is_some() {
			let mut k = (*walk as u32).wrapping_add(1);
			while k < escorter_slots(u) {
				if escorter_at(u, k) != -1 {
					*walk = k as i32;
					return escorter_at(u, k);
				}
				k += 1;
			}
		}
		*walk = -1;
		-1
	}

	pub fn has_escorter(&self, id: i32) -> bool {
		let u = self;
		if u.escorters.ids.first.is_none() {
			return false;
		}
		(0..escorter_slots(u)).any(|k| escorter_at(u, k) == id)
	}

	/// Its type's shield cost, or a tenth of it by `tenth`.
	pub fn shield_cost(gs: &mut GameState, unit: UnitRef, tenth: bool) -> i32 {
		let cost = scenario::unit_type(gs, gs.units[unit].r#type).shield_cost;
		if tenth { cost / 10 } else { cost }
	}

	/// Whether it may teleport: in no army or transport, and its type able to.
	pub fn may_teleport(gs: &mut GameState, unit: UnitRef) -> bool {
		let u = &gs.units[unit];
		u.container == -1
			&& scenario::unit_type(gs, u.r#type).actions[UnitType::special_actions as usize]
				& teleport_action
				!= 0
	}

	/// Whether its owner knows a tech that allows precision strikes.
	pub fn can_precision_strike(gs: &GameState, unit: UnitRef) -> bool {
		Player::knows_tech_with_flags(gs, gs.units[unit].owner, precision_strike_tech)
	}

	/// Its move points for a turn: its type's for its owner, or an army's, the
	/// fewest of its units' and a move more.
	pub fn max_move_points(gs: &GameState, unit: UnitRef) -> i32 {
		let by_type = || {
			let u = &gs.units[unit];
			scenario::unit_type(gs, u.r#type).max_move_points(gs, u.owner)
		};
		if !unit_has(gs, unit, UnitType::army) {
			return by_type();
		}
		let mut fewest = -1;
		each_in_army(gs, unit, |other| {
			let moves = || Unit::max_move_points(gs, other);
			if fewest == -1 {
				fewest = moves();
			} else if fewest >= moves() {
				fewest = moves();
			}
		});
		let moves = (fewest as u32).wrapping_add(road_rate(gs) as u32) as i32;
		if moves == -1 { by_type() } else { moves }
	}

	/// Its hit points at full health: of its experience level, or an army's, the
	/// sum of its units', with its type's bonus, and at least 1.
	pub fn max_hit_points(gs: &GameState, unit: UnitRef) -> i32 {
		let mut hp = -1i32;
		if unit_has(gs, unit, UnitType::army) {
			each_in_army(gs, unit, |other| {
				let v = Unit::max_hit_points(gs, other);
				hp = if hp == -1 {
					v
				} else {
					(hp as u32).wrapping_add(v as u32) as i32
				};
			});
		}
		let u = &gs.units[unit];
		if hp == -1 {
			let levels = gs.scenario.experience.as_deref().unwrap_or_default();
			hp = levels[u.experience as u32 as usize].base_hit_points;
		}
		let full = (hp as u32)
			.wrapping_add(scenario::unit_type(gs, u.r#type).hit_point_bonus as u32)
			as i32;
		if full > 1 { full } else { 1 }
	}

	/// Its attack and defence strengths: its type's, or an army's, the mean of
	/// its units' rounded; a unit's own defence is halved where unknown_1ed is set.
	pub fn attack_strength(gs: &GameState, unit: UnitRef) -> i32 {
		let mean = army_strength(gs, unit, Unit::attack_strength);
		if mean != -1 {
			mean
		} else {
			scenario::unit_type(gs, gs.units[unit].r#type).attack
		}
	}

	/// Halving applies only to a unit's own defence, not an army's mean.
	pub fn defence_strength(gs: &GameState, unit: UnitRef) -> i32 {
		let mean = army_strength(gs, unit, Unit::defence_strength);
		if mean != -1 {
			return mean;
		}
		let u = &gs.units[unit];
		let d = scenario::unit_type(gs, u.r#type).defence;
		if u.unknown_1ed != 0 && d > 1 {
			d >> 1
		} else {
			d
		}
	}

	/// Whether it sees (x, y): a sea unit in state 1 (fortified) or 0xf sees the
	/// water of its landmass up to 3 away; within 2 a unit with radar sees the
	/// tile, the others as the line of sight of their tile shows (its
	/// sight_mask, a bit per tile of the 25 around it).
	pub fn can_see_tile(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let map = &gs.scenario.map;
		let u = &gs.units[unit];
		let (ux, uy) = (u.x, u.y);
		let d = map.distance_sum(ux, uy, x, y);
		let r#type = scenario::unit_type(gs, u.r#type);
		if r#type.unit_class == UnitType::sea
			&& (u.state == Unit::fortified || u.state == state_0f)
			&& d <= 3
		{
			let tile = |tx: i32, ty: i32| &gs.tiles[map.tile_at(gs, tx, ty)];
			if tile(x, y).is_water() != 0
				&& tile(x, y).get_landmass() == tile(ux, uy).get_landmass()
			{
				return true;
			}
		}
		if d > 2 {
			return false;
		}
		let of_army = Unit::army_type(gs, unit);
		if type_has(gs, u.r#type, UnitType::radar) {
			return true;
		}
		if of_army != no_type && type_has(gs, of_army, UnitType::radar) {
			return true;
		}
		let sight = gs.tiles[map.tile_at(gs, ux, uy)].sight_mask;
		let n = map.neighbor_index(ux, uy, x, y, sight_tiles) as u32;
		sight & 1u32 << (n & 31) != 0
	}

	/// Whether a player sees it: its own, the army it is in that it sees, one not
	/// invisible, an ally of the scenario's alliances, one with the owner's
	/// military map, or one with a unit near it that detects the invisible and
	/// sees its tile. The last argument is passed on only to the army's.
	pub fn is_visible_to(gs: &GameState, unit: UnitRef, player: i32, unused: u32) -> bool {
		let u = &gs.units[unit];
		if u.owner == player {
			return true;
		}
		if u.container != -1 {
			let Some(container) = find_unit(gs, u.container) else {
				return true;
			};
			return Unit::is_visible_to(gs, container, player, unused);
		}
		let detects = |v: UnitRef, ability: u32, of_army: i32| {
			let t = gs.units[v].r#type;
			if of_army == no_type {
				return type_has(gs, t, ability);
			}
			type_has(gs, t, ability) || type_has(gs, of_army, ability)
		};
		let of_army = Unit::army_type(gs, unit);
		if !detects(unit, UnitType::invisible, of_army) {
			return true;
		}
		if player == -1 {
			return false;
		}
		let setup = &gs.scenario.game_setup;
		let owner = u.owner;
		if setup.civ_alliance(race_of(gs, owner)) != 0 {
			let ours = setup.civ_alliance(race_of(gs, owner));
			if setup.civ_alliance(race_of(gs, player)) == ours {
				return true;
			}
		}
		if contact_of(gs, player, owner) & Player::military_map != 0 {
			return true;
		}
		let map = &gs.scenario.map;
		let (ux, uy) = (u.x, u.y);
		let (mut dx, mut dy) = (0, 0);
		let mut next = unused as i32;
		let mut s = Stack { next: &mut next };
		for n in 1..sight_tiles {
			neighbor_offset(n, &mut dx, &mut dy);
			let (mut x, mut y) = (ux + dx, uy + dy);
			let (w, h) = (map.width, map.height);
			if map.wrap_flags & Map::wraps_x != 0 {
				x = wrap_coord(x, w, true);
			}
			if map.wrap_flags & Map::wraps_y != 0 {
				y = wrap_coord(y, h, true);
			}
			if x < 0 || x >= w || y < 0 || y >= h || !map.in_bounds(x, y) {
				continue;
			}
			let t = map.tile_at(gs, x, y);
			let mut slot = s.first(gs, t);
			while slot != -1 {
				if let Some(other) = find_unit(gs, slot)
					&& gs.units[other].owner == player
				{
					let its_army = Unit::army_type(gs, other);
					if detects(other, UnitType::detects_invisible, its_army)
						&& Unit::can_see_tile(gs, other, ux, uy)
					{
						return true;
					}
				}
				slot = s.after(gs);
			}
		}
		false
	}

	/// What the army it is, or is in, adds to its attack or with `defending` its
	/// defence in a battle: a sixth of its units' sum, rounded down; 0 for one
	/// that is no army's, off the map or of an army without units there. The
	/// sum is kept as a float.
	pub fn army_bonus(gs: &mut GameState, unit: UnitRef, defending: bool) -> i32 {
		let mut a = Some(unit);
		if !unit_has(gs, unit, UnitType::army) {
			let container = find_unit(gs, gs.units[unit].container);
			match container {
				Some(c) if unit_has(gs, c, UnitType::army) => {}
				_ => return 0,
			}
			a = find_unit(gs, gs.units[unit].container);
		}
		let Some(a) = a else {
			return 0;
		};
		let map = &gs.scenario.map;
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if !map.in_bounds(x, y) {
			return 0;
		}
		let t = map.tile_at(gs, x, y);
		let army = gs.units[a].id;
		let mut next = 0;
		let mut s = Stack { next: &mut next };
		let mut sum = 0f32;
		let mut count = 0;
		let mut slot = s.first(gs, t);
		while slot != -1 {
			if let Some(v) = find_unit(gs, slot)
				&& gs.units[v].container == army
			{
				count += 1;
				let strength = if defending {
					Unit::defence_strength(gs, v)
				} else {
					Unit::attack_strength(gs, v)
				};
				sum = (f64::from(strength) + f64::from(sum)) as f32;
			}
			slot = s.after(gs);
		}
		if count == 0 {
			return 0;
		}
		ftol(f64::from(sum) * f64::from(*source_literals::float_one_sixth.get()))
	}

	/// The defence bonus of a fortified land unit (the rules'
	/// fortification_defence_bonus): of the outermost army it is in, or its own,
	/// fortified (Unit::fortified) with moves left on land; else 0.
	pub fn fortification_bonus(gs: &mut GameState, unit: UnitRef) -> i32 {
		let mut outer = unit;
		while let Some(a) = Unit::containing_army(gs, outer) {
			outer = a;
		}
		let o = &gs.units[outer];
		if scenario::unit_type(gs, o.r#type).unit_class != UnitType::land {
			return 0;
		}
		let map = &gs.scenario.map;
		let t = map.tile_at(gs, o.x, o.y);
		if gs.tiles[t].is_water() != 0 {
			return 0;
		}
		if o.state != Unit::fortified {
			return 0;
		}
		if Unit::moves_left(gs, outer) <= 0 {
			return 0;
		}
		gs.scenario.rules.fortification_defence_bonus
	}

	/// Its moves left this turn: its move points less those used, 0 to 9999.
	pub fn moves_left(gs: &GameState, unit: UnitRef) -> i32 {
		let used = gs.units[unit].moves_used;
		let v = (Unit::max_move_points(gs, unit) as u32).wrapping_sub(used as u32) as i32;
		v.clamp(0, most_moves)
	}

	/// Whether it is a great leader (ability 0x13), or an army of them.
	pub fn is_leader(gs: &GameState, unit: UnitRef) -> bool {
		let of_army = Unit::army_type(gs, unit);
		if type_has(gs, gs.units[unit].r#type, UnitType::great_leader) {
			return true;
		}
		of_army != no_type && type_has(gs, of_army, UnitType::great_leader)
	}

	/// Whether it is at (x, y).
	pub fn is_at(&self, x: i32, y: i32) -> bool {
		self.x == x && self.y == y
	}

	/// Whether a player has the military map of its owner (Player::military_map).
	pub fn owner_on_military_map_of(gs: &mut GameState, unit: UnitRef, player: i32) -> bool {
		contact_of(gs, player, gs.units[unit].owner) & Player::military_map != 0
	}

	/// Whether the player at the screen can still move it: a person's, not
	/// automated, without orders, with moves left and not in a group's move.
	pub fn can_move(gs: &GameState, unit: UnitRef) -> bool {
		let u = &gs.units[unit];
		if gs.game.human_players & 1u32 << (player(gs, u.owner as u32).id as u32 & 31) == 0 {
			return false;
		}
		if u.automated != 0 || u.state != Unit::no_orders {
			return false;
		}
		if Unit::moves_left(gs, unit) == 0 {
			return false;
		}
		u.group_move == 0
	}

	/// Its turn given up: a damaged unit that has not moved rests (it heals),
	/// and its moves are used.
	pub fn skip_turn(gs: &mut GameState, unit: UnitRef) {
		let u = &mut gs.units[unit];
		if u.damage > 0 && u.moves_used == 0 {
			u.status |= rests;
		}
		let max = Unit::max_move_points(gs, unit);
		gs.units[unit].moves_used = max;
	}

	/// The type it upgrades to in the city on its tile (city_upgrade_type), or -1
	/// outside a city.
	pub fn upgrade_type(gs: &mut GameState, unit: UnitRef) -> i32 {
		let (x, y, r#type) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].r#type);
		let Some(city) = crate::map::map::city_at(gs, x, y) else {
			return no_type;
		};
		crate::city::City::upgrade_type(gs, city, r#type)
	}
}

impl UnitType {
	/// A unit type's move points for a turn under an owner: its movement in
	/// move points, and for a sea unit of a player (not the barbarians) a move
	/// more for each of its wonders that add one or two, and one for a
	/// seafaring civilization.
	pub fn max_move_points(&self, gs: &GameState, owner: i32) -> i32 {
		let t = self;
		let mut moves = (t.movement as u32).wrapping_mul(road_rate(gs) as u32);
		if owner > 0 && t.unit_class == UnitType::sea {
			if Player::count_wonders_with_flag(gs, owner, Building::plus_one_ship_movement, None)
				> 0
			{
				moves = moves.wrapping_add(road_rate(gs) as u32);
			}
			if Player::count_wonders_with_flag(gs, owner, Building::plus_two_ship_movement, None)
				> 0
			{
				moves = moves.wrapping_add(2u32.wrapping_mul(road_rate(gs) as u32));
			}
			let civ = scenario::civilization(gs, race_of(gs, owner));
			if civ.has_trait(Civilization::seafaring as i32) as u8 != 0 {
				moves = moves.wrapping_add(road_rate(gs) as u32);
			}
		}
		moves as i32
	}
}

#[cfg(test)]
mod tests;
