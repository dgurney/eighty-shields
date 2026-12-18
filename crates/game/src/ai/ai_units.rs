//! The AI's units' turns: the dispatch by the first AI strategy of a unit's
//! type, escorts and their searches, boarding, pillaging and bombarding, the
//! searches of a city, victory location, colony, airbase or radar tower to
//! make for, the worker jobs that units of other strategies take on, and the
//! move functions of the land strategies, the barbarians and the kings.
//!
//! The original keeps neighbor_offset's offsets, the path search's lengths
//! and the walks of a tile's units and of a unit's protectors in its frame;
//! here they are locals.

use std::borrow::Cow;
use std::collections::HashMap;
use std::sync::{Arc, OnceLock};

use civ3_base::x86::{bit, checked_div, ftol};

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::{City, CityRef};
use crate::game::clamp_int;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::{military_owner_at, nearest_city, tile_defended};
use crate::map::occupancy::{
	combat_occupier_at, count_units_at, count_units_in_stack, has_defender, holder_at, holder_of,
	occupier_at,
};
use crate::map::{Civ3World, TileCoords, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::{PathFlag, PathManager};
use crate::player::Leader;
use crate::state::game::player_is_human;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, scenario};
use crate::tile::MapBuildingRef;
use crate::trash_array::TrashArray;
use crate::unit::{Unit, UnitRef};

use super::ai_movement::{path_turns, strategy};
use super::ai_player::landmass_entry;
use super::player_ai::landmass_count;

// The state of a go-to and the special action of pillage.
const GOING_TO: i32 = 0x10;
const PILLAGE_ACTION: u32 = 1 << 3;
// What a search gives where it had the unit's turn itself.
const HAD_TURN: i32 = i32::MAX;

/// Whether the unit has hit points left: its maximum less its damage above
/// 0.
fn alive(gs: &GameState, unit: UnitRef) -> bool {
	let left = Unit::max_hit_points(gs, unit) - gs.units[unit].damage;
	left >= 0 && (left > 9999 || left != 0)
}

fn at(gs: &mut GameState, x: i32, y: i32, filter: u32, a: i32, b: i32, d: i32) -> i32 {
	count_units_at(gs, x, y, filter, a, b, d)
}

fn tile_at(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}

fn xy(gs: &GameState, unit: UnitRef) -> (i32, i32) {
	(gs.units[unit].x, gs.units[unit].y)
}

fn city_xy(gs: &GameState, city: CityRef) -> (i32, i32) {
	let city_data = &gs.cities[city];
	(i32::from(city_data.x), i32::from(city_data.y))
}

fn landmass_at(gs: &GameState, x: i32, y: i32) -> i16 {
	gs.tiles[tile_at(gs, x, y)].continent()
}

fn inside(gs: &GameState, x: i32, y: i32) -> bool {
	let map = &gs.scenario.map;
	x >= 0 && x < map.width && y >= 0 && y < map.height
}

fn tiles_of(gs: &GameState, l: i32) -> i32 {
	gs.continents[gs.scenario.map.continent(l)].tile_count
}

/// Whether the player is at war with a territory's owner. A territory past
/// the 32 players, which an edited save's tile gives, is no player at war
/// with it, where the original reads past `at_war`.
fn at_war_with(gs: &GameState, player: i32, territory: u32) -> bool {
	gs.players[player as usize]
		.at_war
		.get(territory as usize)
		.is_some_and(|&w| w != 0)
}

/// The unit's path to (x, y), as the trade network's search gives it.
fn path(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	x: i32,
	y: i32,
	flags: u32,
	length: Option<&mut i32>,
) -> i32 {
	let (ux, uy) = xy(cx.gs, unit);
	let owner = cx.gs.units[unit].owner;
	PathManager::compute_path(cx, ux, uy, x, y, Some(unit), owner, flags, length)
}

/// The enemy scan of a unit's own tile, whose found unit no caller asks
/// for.
fn enemy_near(gs: &mut GameState, unit: UnitRef, at_war_only: bool) -> bool {
	let (x, y) = xy(gs, unit);
	let owner = gs.units[unit].owner;
	let mut found = 0;
	Leader::ai_check_for_enemy(
		gs,
		owner,
		x as u32,
		y as u32,
		true,
		at_war_only,
		false,
		true,
		false,
		0x31,
		&mut found,
	) as u8
		!= 0
}

// The move functions of the AI strategies by bit, from bit 0 up (the bits
// of 12, 13 and 18 the dispatcher handles otherwise).
fn move_function(cx: &mut Cx<'_>, unit: UnitRef, k: i32) {
	match k {
		0 => Unit::ai_offense_move(cx, unit),
		1 => Unit::ai_defense_move(cx, unit),
		2 => Unit::ai_artillery_move(cx, unit),
		3 => Unit::ai_explore_move(cx, unit),
		4 => Unit::ai_army_move(cx, unit),
		5 => Unit::ai_cruise_missile_move(cx, unit),
		6 => Unit::ai_air_bombard_move(cx, unit),
		7 => Unit::ai_air_defense_move(cx, unit),
		8 => Unit::ai_naval_power_move(cx, unit),
		9 => Unit::ai_air_transport_move(cx, unit),
		10 => Unit::ai_naval_transport_move(cx, unit),
		11 => Unit::ai_naval_carrier_move(cx, unit),
		14 => Unit::ai_leader_move(cx, unit),
		15 => Unit::ai_tactical_nuke_move(cx, unit),
		16 => Unit::ai_icbm_move(cx, unit),
		17 => Unit::ai_naval_missile_transport_move(cx, unit),
		19 => Unit::ai_king_move(cx, unit),
		_ => unreachable!("the dispatcher takes strategies 12, 13 and 18 itself"),
	}
}

/// Whether an own goal at (x, y) lacks a defender of the unit's kind: for
/// an attacker, fewer than two of defenders twice, artillery and attackers;
/// for a defender, none.
fn garrison_open(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
	if !strategy(gs, gs.units[unit].r#type, 1) {
		let defenders = count_units_at(gs, x, y, 3, 1, -1, -1);
		return defenders == 0
			&& count_units_at(gs, x, y, 3, 4, -1, -1) + count_units_at(gs, x, y, 3, 0, -1, -1) < 2;
	}
	count_units_at(gs, x, y, 3, 1, -1, -1) == 0
}

/// The search of a goal on the unit's landmass that the AI's escorts and
/// units share: of each goal (its place and holder), one
/// of the unit's owner where `own` (that lacks a defender of the unit's
/// kind, by `open`) or one an enemy holds without a defender of filter 6,
/// reached by the path search within `turns`; the direction toward the
/// nearest of the owner's first, else the enemy's, or 0. The path search
/// leaves the lists untouched, so we can visit the slots in place.
fn seek(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	own: bool,
	turns: i32,
	last: i32,
	goal: impl Fn(&GameState, i32) -> Option<(i32, i32, i32)>,
	open: impl Fn(&mut GameState, i32, i32) -> bool,
	function: &str,
) -> i32 {
	let mut length = 0;
	let (ux, uy) = xy(cx.gs, unit);
	let land = landmass_at(cx.gs, ux, uy);
	let mut best_enemy = 9999;
	let mut best_own = 9999;
	// Whether a goal was found.
	let mut enemy_goal = false;
	let mut own_goal = false;
	let (mut ex, mut ey, mut ox, mut oy) = (0, 0, 0, 0);
	let owner = cx.gs.units[unit].owner;
	let mut enemies = [None; Leader::COUNT as usize];
	for i in 0..=last {
		let Some((x, y, holder)) = goal(cx.gs, i) else {
			continue;
		};
		let tile = &cx.gs.tiles[tile_at(cx.gs, x, y)];
		if tile.continent() != land {
			continue;
		}
		if holder == -1
			|| *enemies[holder as usize]
				.get_or_insert_with(|| Unit::ai_attack_whom(cx.gs, unit, holder, true))
		{
			if has_defender(cx.gs, tile, owner, 0) {
				continue;
			}
			if path(cx, unit, x, y, 0x81, Some(&mut length)) <= 0 {
				continue;
			}
			if path_turns(cx.gs, unit, length, function) <= turns && length < best_enemy {
				best_enemy = length;
				enemy_goal = true;
				ex = x;
				ey = y;
			}
		} else if holder == owner && own {
			if !open(cx.gs, x, y) || path(cx, unit, x, y, 0x81, Some(&mut length)) <= 0 {
				continue;
			}
			if path_turns(cx.gs, unit, length, function) <= turns && length < best_own {
				best_own = length;
				own_goal = true;
				ox = x;
				oy = y;
			}
		}
	}
	if own_goal {
		ex = ox;
		ey = oy;
	} else if !enemy_goal {
		return 0;
	}
	path(cx, unit, ex, ey, 0x181, None)
}

/// The map buildings of a list, with their places.
fn building_goals(
	gs: &GameState,
	list: &TrashArray<MapBuildingRef>,
) -> Vec<(MapBuildingRef, i32, i32)> {
	let mut goals = Vec::new();
	for i in 0..=list.last {
		if let Some(b) = list.object(i) {
			let place = &gs.map_buildings[b];
			goals.push((b, i32::from(place.x()), i32::from(place.y())));
		}
	}
	goals
}

/// The unit's way to (x, y) on its landmass, by an airlift from a city, the
/// path search, or a transport from its city or the nearest of its owner's
/// cities whose transport it reaches soonest; else it waits.
fn go_to(cx: &mut Cx<'_>, unit: UnitRef, land: i16, x: i32, y: i32, function: &str) -> bool {
	let mut length = 0;
	let in_city = |gs: &GameState| {
		let (ux, uy) = xy(gs, unit);
		gs.tiles[tile_at(gs, ux, uy)].has_city()
	};
	let go = |cx: &mut Cx<'_>, direction: i32| {
		Unit::set_protected_unit(cx, unit, -1);
		Unit::ai_move_unit(cx, unit, direction, false);
	};
	if in_city(cx.gs)
		&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 4 != 0
		&& Unit::can_airlift(cx.gs, unit)
	{
		Unit::set_protected_unit(cx, unit, -1);
		Unit::airlift(cx, unit, x, y);
		return true;
	}
	if landmass_at(cx.gs, x, y) == land {
		let direction = path(cx, unit, x, y, 1, None);
		if direction < 0 {
			return false;
		}
		if direction > 0 {
			go(cx, direction);
			return true;
		}
	}
	if in_city(cx.gs) {
		let (ux, uy) = xy(cx.gs, unit);
		if let Some(transport) = Unit::find_transport(cx.gs, unit, ux, uy) {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::board_transport(cx, unit, transport);
			return true;
		}
	}
	let mut best = None;
	let mut fewest = 9999;
	let mut i = 0;
	while i <= cx.gs.city_list.last {
		let found = find_city(cx.gs, i);
		i += 1;
		let Some(city) = found else {
			continue;
		};
		if u32::from(cx.gs.cities[city].owner) != cx.gs.units[unit].owner as u32 {
			continue;
		}
		let (cx0, cy0) = city_xy(cx.gs, city);
		if landmass_at(cx.gs, cx0, cy0) != land {
			continue;
		}
		let Some(transport) = Unit::find_transport(cx.gs, unit, cx0, cy0) else {
			continue;
		};
		let (tx, ty) = xy(cx.gs, transport);
		if path(cx, unit, tx, ty, 1, Some(&mut length)) <= 0 {
			continue;
		}
		let turns = path_turns(cx.gs, unit, length, function);
		if turns <= fewest {
			fewest = turns;
			best = Some(transport);
		}
	}
	if let Some(transport) = best {
		let (tx, ty) = xy(cx.gs, transport);
		let direction = path(cx, unit, tx, ty, 1, None);
		if direction < 0 {
			return false;
		}
		if direction > 0 {
			go(cx, direction);
			return true;
		}
	}
	Unit::set_protected_unit(cx, unit, -1);
	Unit::set_orders(cx, unit, Unit::GO_TO_NEAREST_CITY);
	Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS
}

/// The unit lets go of its protected unit and takes the state: whether it had its
/// turn, by carrying out its orders or keeping them.
fn take_order_at(cx: &mut Cx<'_>, unit: UnitRef, orders: i32) -> bool {
	Unit::set_protected_unit(cx, unit, -1);
	Unit::set_orders(cx, unit, orders);
	Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS
}

/// The unit fortifies, letting go of its protected unit.
fn fortify(cx: &mut Cx<'_>, unit: UnitRef) {
	Unit::set_protected_unit(cx, unit, -1);
	Unit::set_orders(cx, unit, Unit::FORTIFIED);
}

/// It lets go of its protected unit and fortifies (state 1).
fn fortify_at(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
	Unit::set_protected_unit(cx, unit, -1);
	Unit::set_orders(cx, unit, Unit::FORTIFIED);
	true
}

/// It seeks shelter, or fortifies.
fn wait(cx: &mut Cx<'_>, unit: UnitRef) {
	if !take_order_at(cx, unit, Unit::GO_TO_NEAREST_CITY) {
		fortify(cx, unit);
	}
}

/// A unit with no protector that may move: where one is with it, it
/// fortifies; else near an enemy (as far as ability 0x11 allows) it goes for
/// cover (state 0x1c), or fortifies.
fn guard_alone(cx: &mut Cx<'_>, unit: UnitRef, escorted: bool) {
	if escorted {
		return fortify(cx, unit);
	}
	let exposed = !Unit::has_ability(cx.gs, unit, 0x11);
	if !enemy_near(cx.gs, unit, exposed) {
		return fortify(cx, unit);
	}
	if !take_order_at(cx, unit, Unit::FIND_SAFETY) {
		fortify(cx, unit);
	}
}

/// The direction toward the nearest of the owner's cities on the landmass
/// that `wanted` takes, by the path's length (the original's local at
/// `length`), or -1 for none.
fn toward_city(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	land: i32,
	length: &mut i32,
	wanted: &dyn Fn(&mut GameState, CityRef) -> bool,
) -> i32 {
	let mut nearest = 9999;
	let mut bx = -1;
	let mut by = -1;
	let mut i = 0;
	while i <= cx.gs.city_list.last {
		let found = find_city(cx.gs, i);
		i += 1;
		let Some(city) = found else {
			continue;
		};
		if u32::from(cx.gs.cities[city].owner) != cx.gs.units[unit].owner as u32 {
			continue;
		}
		let (x, y) = city_xy(cx.gs, city);
		if i32::from(landmass_at(cx.gs, x, y)) != land || !wanted(cx.gs, city) {
			continue;
		}
		if path(cx, unit, x, y, 1, Some(length)) > 0 && *length < nearest {
			nearest = *length;
			bx = x;
			by = y;
		}
	}
	if !inside(cx.gs, bx, by) {
		return -1;
	}
	path(cx, unit, bx, by, 0x101, None)
}

/// The dword that has_city leaves in eax, which a caller passes on whole:
/// its answer in al over the rest of city's eax.
fn city_dword(gs: &GameState, tile: TileRef) -> u32 {
	let city = gs.tiles[tile].city_index();
	(city & 0xffff_ff00) | u32::from(city & 0xffff != 0xffff)
}

/// city_dword of the tile at (x, y).
fn dword_at(gs: &GameState, x: i32, y: i32) -> u32 {
	city_dword(gs, tile_at(gs, x, y))
}

/// In a flag game (flags 0x24000) the unit rescues the captives it may and
/// takes one it carries home (to the capital, or in Reverse Capture the Flag
/// to the flag's place): whether that had its turn.
fn handle_captured_flag(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
	if cx.gs.game.flags & 0x2_4000 == 0 {
		return false;
	}
	if Unit::can_capture_flag(cx.gs, unit) {
		Unit::capture_flag(cx, unit);
	}
	if cx.gs.units[unit].princess_race == -1 {
		return false;
	}
	if cx.gs.game.flags & 0x2_0000 != 0 {
		Unit::ai_handle_princess_reverse(cx, unit)
	} else {
		Unit::ai_handle_princess(cx, unit)
	}
}

/// The flags' places a unit guards: a unit of filter 0x12 in a regicide game
/// (0x1800), a victory location (0x2000), filter 0x13 in a flag game.
fn flag_place(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
	let flags = gs.game.flags;
	let owner = gs.units[unit].owner;
	if flags & 0x1800 != 0 && count_units_at(gs, x, y, 0x12, owner, -1, -1) > 0 {
		return true;
	}
	if gs.game.flags & 0x2000 != 0 && gs.tiles[tile_at(gs, x, y)].has_victory_location() {
		return true;
	}
	gs.game.flags & 0x2_4000 != 0 && count_units_at(gs, x, y, 0x13, owner, -1, -1) > 0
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

/// The unit's owner's civilization's aggression.
fn aggression(gs: &GameState, unit: UnitRef) -> i32 {
	let race = gs.players[gs.units[unit].owner as usize].race;
	scenario::civilization(gs, race).aggression_level(gs)
}

/// The tile around the unit of neighbor_offset's n, wrapped, as the low
/// words of its coordinates.
fn around(gs: &GameState, unit: UnitRef, n: i32) -> (i32, i32) {
	let (dx, dy) = neighbor_offset(n);
	let (ux, uy) = xy(gs, unit);
	let map = &gs.scenario.map;
	(map.wrap_x(ux + dx) & 0xffff, map.wrap_y(dy + uy) & 0xffff)
}

/// The attack of the land units: the tile of the 288 around the unit on its
/// landmass held by an enemy whose battle's odds (Fighter_eval_tile_
/// vulnerability) are best, plus 0x40 for a building and 0x80 each for a
/// city and a flags' place, at least 0x200 and eight times its owner's
/// civilization's aggression, an unguarded tile counting a quarter or a
/// half, within a turn or next to its owner's territory, the soonest reached
/// of equals: the direction toward it (path flags 0x181), or 0.
fn attack_target(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	land: i32,
	length: &mut i32,
	function: &str,
) -> i32 {
	let mut best = 0;
	let mut fewest = 9999;
	let mut bx = -1;
	let mut by = -1;
	for n in 1..0x121 {
		let (x, y) = around(cx.gs, unit, n);
		let gs = &mut *cx.gs;
		if x >= gs.scenario.map.width
			|| y >= gs.scenario.map.height
			|| i32::from(landmass_at(gs, x, y)) != land
		{
			continue;
		}
		let owner = gs.units[unit].owner;
		let holder = holder_at(gs, x, y, owner, true);
		if holder == -1 {
			continue;
		}
		if !Unit::ai_attack_whom(gs, unit, holder, dword_at(gs, x, y) as u8 != 0) {
			continue;
		}
		let mut value = BattleManager::attack_odds(cx, unit, x, y);
		let gs = &mut *cx.gs;
		if gs.tiles[tile_at(gs, x, y)].has_satellite() {
			value += 0x40;
		}
		let mut held = false;
		if gs.tiles[tile_at(gs, x, y)].has_city() {
			held = true;
			value += 0x80;
		}
		if flag_place(gs, unit, x, y) {
			held = true;
			value += 0x80;
		}
		let aggression = aggression(gs, unit);
		if value < aggression * 8 + 0x200 {
			continue;
		}
		if !held {
			value = unguarded(gs, unit, x, y, value);
		}
		if value <= best {
			continue;
		}
		if path(cx, unit, x, y, 0x81, Some(length)) <= 0 {
			continue;
		}
		let len = *length;
		let mut turns = 0;
		if len > 0 {
			turns = path_turns(cx.gs, unit, len, function);
			if turns > 1
				&& !Civ3World::on_or_adjacent_to_territory(cx.gs, x, y, cx.gs.units[unit].owner)
			{
				continue;
			}
		}
		if turns <= fewest {
			fewest = turns;
			best = value;
			bx = x;
			by = y;
		}
	}
	if !inside(cx.gs, bx, by) {
		return 0;
	}
	path(cx, unit, bx, by, 0x181, None)
}

/// The search of an airbase or a radar tower of the unit's owner on its
/// landmass that none of the defenders (filter 3's kind 1) holds, nor, for a
/// unit that is no defender (strategy bit 1), the attackers (kind 0): the
/// nearest by the path's length that it reaches within `turns`, toward
/// which it takes the path's first step (the direction), or 0.
fn seek_building(cx: &mut Cx<'_>, unit: UnitRef, radar: bool, turns: i32, function: &str) -> i32 {
	let mut length = 0;
	let (ux, uy) = xy(cx.gs, unit);
	let land = landmass_at(cx.gs, ux, uy);
	let mut shortest = 9999;
	let mut best: Option<MapBuildingRef> = None;
	fn list(gs: &GameState, radar: bool) -> &TrashArray<MapBuildingRef> {
		if radar {
			&gs.radar_tower_list
		} else {
			&gs.airbase_list
		}
	}
	let mut i = 0;
	while i <= list(cx.gs, radar).last {
		let found = list(cx.gs, radar).object(i);
		i += 1;
		let Some(b) = found else {
			continue;
		};
		let place = &cx.gs.map_buildings[b];
		let (bx, by) = (i32::from(place.x()), i32::from(place.y()));
		let owner = i32::from(place.owner());
		if landmass_at(cx.gs, bx, by) != land {
			continue;
		}
		if owner != cx.gs.units[unit].owner {
			continue;
		}
		let mut held = count_units_at(cx.gs, bx, by, 3, 1, -1, -1);
		if !strategy(cx.gs, cx.gs.units[unit].r#type, 1) {
			held += count_units_at(cx.gs, bx, by, 3, 0, -1, -1);
		}
		if held != 0 {
			continue;
		}
		if path(cx, unit, bx, by, 0x81, Some(&mut length)) <= 0 {
			continue;
		}
		let len = length;
		if path_turns(cx.gs, unit, len, function) <= turns && len < shortest {
			shortest = len;
			best = Some(b);
		}
	}
	let Some(best) = best else {
		return 0;
	};
	let place = &cx.gs.map_buildings[best];
	let (bx, by) = (i32::from(place.x()), i32::from(place.y()));
	path(cx, unit, bx, by, 0x181, None)
}

/// The units on its tile (a walk that keeps its next) that pass `pick`, the
/// one that carries the most, the first of them; or none.
fn most_carrying(
	gs: &mut GameState,
	walk: &mut Stack<'_>,
	mut slot: i32,
	pick: &dyn Fn(&mut GameState, UnitRef) -> bool,
) -> Option<UnitRef> {
	let mut most = 0;
	let mut best = None;
	while slot != -1 {
		if let Some(other_unit) = find_unit(gs, slot)
			&& pick(gs, other_unit)
		{
			let n = Unit::current_cargo(gs, other_unit) + 1;
			if n > most {
				most = n;
				best = Some(other_unit);
			}
		}
		slot = walk.after(gs);
	}
	best
}

// The searches of a worker job's work that ai_check_for_possible_terraforms makes (ai_partial_terraform and
// its three): the city whose work it does is in `shared`, its own city
// (worker_city_id), else the nearest of its owner's on its landmass, which they
// find once and keep for the next search.
fn can(cx: &mut Cx<'_>, unit: UnitRef, job: i32, x: i32, y: i32) -> bool {
	let owner = cx.gs.units[unit].owner;
	Leader::can_terraform(cx, owner, job, x, y, false)
}
// Whether its owner has the tech and resources of a job (3, a road; 4, a
// railroad) at (x, y).
fn may_build(gs: &mut GameState, unit: UnitRef, job: i32, x: i32, y: i32) -> bool {
	let tech = scenario::record(gs.scenario.worker_jobs.as_deref(), job).required_tech;
	let owner = gs.units[unit].owner;
	Leader::has_tech(gs, owner, tech) && Leader::has_terraforming_resources_at(gs, owner, job, x, y)
}
// Its job's state, after letting go of its protected unit, for the city's work.
fn work_for(cx: &mut Cx<'_>, unit: UnitRef, city: CityRef, orders: i32) {
	cx.gs.units[unit].worker_city_id = cx.gs.cities[city].id;
	Unit::set_protected_unit(cx, unit, -1);
	Unit::set_orders(cx, unit, orders);
}
// The worker strategy's bit of the type's worker actions that builds a
// barricade.
fn barricades(gs: &GameState, unit: UnitRef) -> bool {
	scenario::unit_type(gs, gs.units[unit].r#type).actions[UnitPrototype::WORKER_ACTIONS as usize]
		& (1 << 16)
		!= 0
}
const JOB_ROAD: i32 = TerraformImprovement::ROAD;
const JOB_RAILROAD: i32 = TerraformImprovement::RAILROAD;
const JOB_FORTRESS: i32 = TerraformImprovement::FORTRESS;
const JOB_BARRICADE: i32 = TerraformImprovement::BARRICADE;

/// The nearest of the places a search offers by the path's length: their
/// direction (path flags 0x101), 0 for none, or with `stays` had_turn where
/// the unit stands on one, which it keeps.
struct Nearest {
	stays: bool,
	fewest: i32,
	bx: i32,
	by: i32,
	kept: bool,
}

impl Nearest {
	fn new(stays: bool) -> Self {
		Nearest {
			stays,
			fewest: 9999,
			bx: -1,
			by: -1,
			kept: false,
		}
	}
	/// A place: whether the search goes on.
	fn visit(&mut self, cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, length: &mut i32) -> bool {
		if self.stays && xy(cx.gs, unit) == (x, y) {
			self.kept = true;
			return false;
		}
		if path(cx, unit, x, y, 1, Some(length)) > 0 && *length < self.fewest {
			self.fewest = *length;
			self.bx = x;
			self.by = y;
		}
		true
	}
	fn end(self, cx: &mut Cx<'_>, unit: UnitRef) -> i32 {
		if self.kept {
			fortify(cx, unit);
			return HAD_TURN;
		}
		if inside(cx.gs, self.bx, self.by) {
			path(cx, unit, self.bx, self.by, 0x101, None)
		} else {
			0
		}
	}
}

#[derive(Default)]
pub(crate) struct OrderIndex {
	tiles: HashMap<i32, Arc<[(TileRef, TileCoords)]>>,
	units: Option<(i32, Arc<[UnitRef]>)>,
	aircraft: OnceLock<Vec<UnitRef>>,
}

impl GameState {
	/// Units change owners by being removed and spawned again. Refresh
	/// the list only for those changes and read orders and positions live.
	pub(crate) fn unit_list_changed(&mut self, owner: i32) {
		if let Some(index) = &mut self.order_index {
			index.aircraft.take();
			if index.units.as_ref().is_some_and(|(p, _)| *p == owner) {
				index.units = None;
			}
		}
	}

	/// Air superiority can change between targets. Only the unit class
	/// stays fixed until a unit is created, replaced, or destroyed.
	pub(super) fn aircraft(&self) -> Cow<'_, [UnitRef]> {
		let scan = || {
			(0..=self.unit_list.last)
				.filter_map(|i| find_unit(self, i))
				.filter(|&u| {
					scenario::unit_type(self, self.units[u].r#type).unit_class == UnitPrototype::AIR
				})
				.collect()
		};
		match &self.order_index {
			Some(index) => Cow::Borrowed(index.aircraft.get_or_init(scan)),
			None => Cow::Owned(scan()),
		}
	}

	/// Escort and attack searches can ask for the same player's units
	/// several times per move. Preserve slot order for ties and paths.
	pub(super) fn units_in_order(&mut self, owner: i32) -> Arc<[UnitRef]> {
		if let Some(index) = &self.order_index
			&& let Some((p, units)) = &index.units
			&& *p == owner
		{
			return Arc::clone(units);
		}
		let units = (0..=self.unit_list.last)
			.filter_map(|i| find_unit(self, i))
			.filter(|&u| self.units[u].owner == owner)
			.collect();
		if let Some(index) = &mut self.order_index {
			index.units = Some((owner, Arc::clone(&units)));
		}
		units
	}
}

/// Landmasses are fixed while units carry out orders. Keep the tiles in
/// map order for tie breaks, reading their occupants and terrain live.
pub(super) fn landmass_tiles(gs: &mut GameState, land: i32) -> Arc<[(TileRef, TileCoords)]> {
	let map = &gs.scenario.map;
	let scan = || {
		(0..i32::from(map.tile_count))
			.filter_map(|i| {
				let tile = map.tile_unchecked(i);
				(i32::from(gs.tiles[tile].continent()) == land)
					.then(|| (tile, map.tile_coords(i, "landmass_tiles")))
			})
			.collect()
	};
	match &mut gs.order_index {
		Some(index) => Arc::clone(index.tiles.entry(land).or_insert_with(scan)),
		None => scan(),
	}
}

/// The unit's moves of a patrol: a random neighbour on its landmass that it
/// did not come from, in its owner's territory or with a goody hut (which
/// counts 0x100 more), where a path reaches it; its step there on a patrol's
/// turn, else it fortifies; whether it moved or fortified.
fn patrol(cx: &mut Cx<'_>, unit_ref: UnitRef, land: i32) -> bool {
	let mut best = 0;
	let mut bx = -1;
	let mut by = -1;
	for n in 1..9 {
		let (dx, dy) = neighbor_offset(n);
		let gs = &mut *cx.gs;
		let (ux, uy) = xy(gs, unit_ref);
		let map = &gs.scenario.map;
		let x = map.wrap_x(ux + dx) & 0xffff;
		let y = map.wrap_y(uy + dy) & 0xffff;
		if x >= map.width || y >= map.height || i32::from(landmass_at(gs, x, y)) != land {
			continue;
		}
		let hut = |gs: &GameState| gs.tiles[tile_at(gs, x, y)].has_goody_hut(0);
		let unit = &gs.units[unit_ref];
		if (u32::from(gs.tiles[tile_at(gs, x, y)].territory()) != unit.owner as u32 && !hut(gs))
			|| (x == unit.previous_x && y == unit.previous_y)
		{
			continue;
		}
		let mut score = cx.gs.game.random.draw(0x100) & 0xffff;
		if hut(cx.gs) {
			score += 0x100;
		}
		if score > best && path(cx, unit_ref, x, y, 0x81, None) > 0 {
			best = score;
			bx = x;
			by = y;
		}
	}
	if inside(cx.gs, bx, by) {
		let gs = &mut *cx.gs;
		if gs.game.ai_patrol == 0
			|| (gs.units[unit_ref].id as u32 ^ !(gs.game.turn as u32)) & 1 == 0
		{
			fortify(cx, unit_ref);
			return true;
		}
		let direction = path(cx, unit_ref, bx, by, 0x81, None);
		if direction > 0 {
			Unit::set_protected_unit(cx, unit_ref, -1);
			Unit::ai_move_unit(cx, unit_ref, direction, true);
			return true;
		}
	}
	false
}

/// The army that takes the unit aboard on its landmass that the path
/// reaches soonest: the direction toward it (path flags 0x101), or 0.
fn toward_army(cx: &mut Cx<'_>, unit: UnitRef, land: i32, length: &mut i32) -> i32 {
	let mut fewest = 9999;
	let mut army = None;
	for &a in cx.gs.units_in_order(cx.gs.units[unit].owner).iter() {
		let (ax, ay) = xy(cx.gs, a);
		if i32::from(landmass_at(cx.gs, ax, ay)) != land {
			continue;
		}
		if !Unit::has_ability(cx.gs, a, UnitPrototype::ARMY as i32)
			|| !Unit::can_carry(cx.gs, a, unit)
			|| !Unit::ai_is_recruiting(cx.gs, a, unit)
		{
			continue;
		}
		if path(cx, unit, ax, ay, 1, Some(length)) > 0 && *length < fewest {
			fewest = *length;
			army = Some(a);
		}
	}
	if let Some(a) = army {
		let (ax, ay) = xy(cx.gs, a);
		return path(cx, unit, ax, ay, 0x101, None);
	}
	0
}

/// Gather if another attacker can arrive no later, or if none can get
/// there. Only that yes/no answer survives. These searches use scratch
/// arrays, draw no random numbers, and leave the unit's kept path alone,
/// so try likely early arrivals first and still measure each actual path.
fn should_gather(cx: &mut Cx<'_>, unit: UnitRef, land: i32, x: i32, y: i32, turns: i32) -> bool {
	let owner = cx.gs.units[unit].owner;
	if !has_defender(cx.gs, &cx.gs.tiles[tile_at(cx.gs, x, y)], owner, 0) {
		return true;
	}
	let mut candidates = Vec::new();
	for &v in cx.gs.units_in_order(owner).iter() {
		let gs = &*cx.gs;
		let other = &gs.units[v];
		if v == unit
			|| !matches!(
				other.orders,
				Unit::NO_ORDERS | Unit::FORTIFIED | Unit::AIR_SUPERIORITY
			)
			|| !strategy(gs, other.r#type, 0)
			|| i32::from(landmass_at(gs, other.x, other.y)) != land
		{
			continue;
		}
		let distance = gs.scenario.map.distance_sum(other.x, other.y, x, y);
		let moves = Unit::max_move_points(gs, v);
		let estimate =
			(distance * gs.scenario.rules.road_movement_rate + other.moves_used) / moves.max(1);
		candidates.push(((estimate, distance), v));
	}
	candidates.sort_unstable_by_key(|&(rank, _)| rank);
	let mut reachable = false;
	for (_, v) in candidates {
		let mut length = 0;
		if path(cx, v, x, y, PathFlag::MAY_ATTACK, Some(&mut length)) > 0 {
			if path_turns(cx.gs, v, length, "unit_ai_offense_move") <= turns {
				return true;
			}
			reachable = true;
		}
	}
	!reachable
}

/// The unit boards the transport, letting go of its protected unit.
fn board(cx: &mut Cx<'_>, unit: UnitRef, transport: UnitRef) {
	Unit::set_protected_unit(cx, unit, -1);
	Unit::board_transport(cx, unit, transport);
}

/// It pillages its own tile where its type may and it pays: whether it did.
fn pillage_here(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
	let (ux, uy) = xy(cx.gs, unit);
	if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 8 == 0
		|| !Unit::can_pillage(cx.gs, unit, ux, uy)
		|| Unit::ai_pillage_value(cx.gs, unit, ux, uy) <= 0
	{
		return false;
	}
	Unit::set_protected_unit(cx, unit, -1);
	Unit::attack_tile(cx, unit, ux, uy, false);
	true
}

/// The transport its owner's cities of its landmass reach soonest (within
/// `most` turns): the direction toward it (path flags 0x121), or 0.
fn transport_from_cities(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	land: i32,
	most: i32,
	length: &mut i32,
	function: &str,
) -> i32 {
	let mut carrier = None;
	let mut fewest = 9999;
	let mut i = 0;
	while i <= cx.gs.city_list.last {
		let found = find_city(cx.gs, i);
		i += 1;
		let Some(city) = found else {
			continue;
		};
		let (cx0, cy0) = city_xy(cx.gs, city);
		if u32::from(cx.gs.cities[city].owner) != cx.gs.units[unit].owner as u32
			|| i32::from(landmass_at(cx.gs, cx0, cy0)) != land
		{
			continue;
		}
		let Some(transport) = Unit::find_transport(cx.gs, unit, cx0, cy0) else {
			continue;
		};
		let (tx, ty) = xy(cx.gs, transport);
		if path(cx, unit, tx, ty, 0x21, Some(length)) <= 0 {
			continue;
		}
		let len = *length;
		let turns = if len < 1 {
			0
		} else {
			path_turns(cx.gs, unit, len, function)
		};
		if len >= 1 && turns > most {
			continue;
		}
		if turns <= fewest {
			fewest = turns;
			carrier = Some(transport);
		}
	}
	let Some(transport) = carrier else {
		return 0;
	};
	let (tx, ty) = xy(cx.gs, transport);
	path(cx, unit, tx, ty, 0x121, None)
}

/// The players' cities on the landmass of their lists (count 0x1608), of
/// players 1 to 31 in the game, that are the unit's owner's.
fn list_cities(gs: &GameState, unit: UnitRef, land: i32) -> Vec<CityRef> {
	let mut cities = Vec::new();
	for k in 1..32 {
		let leader = &gs.players[k];
		if gs.game.active_players & bit(leader.id) == 0 {
			continue;
		}
		let Some(city) = find_city(
			gs,
			landmass_entry(leader.target_city_by_landmass.as_deref(), land, -1),
		) else {
			continue;
		};
		if u32::from(gs.cities[city].owner) != gs.units[unit].owner as u32 {
			continue;
		}
		cities.push(city);
	}
	cities
}

impl Unit {
	/// Whether a wounded unit of a race not its owner's may be given up,
	/// where its owner knows a tech of flag 0x100000 (C3X's
	/// Unit_ai_can_sacrifice): not the barbarians', not of ability 0xd; with
	/// with `in_city` only in a city.
	pub fn ai_can_sacrifice(gs: &mut GameState, unit: UnitRef, in_city: bool) -> bool {
		let owner = gs.units[unit].owner;
		if owner == 0 || Unit::has_ability(gs, unit, 0xd) {
			return false;
		}
		if !alive(gs, unit) {
			return false;
		}
		if !Leader::has_tech_flag(gs, owner, 0x10_0000) {
			return false;
		}
		if gs.players[owner as usize].race == gs.units[unit].race {
			return false;
		}
		let (x, y) = xy(gs, unit);
		!in_city || city_at(gs, x, y).is_some()
	}

	/// Whether (x, y) no longer needs the escort: for an attacker (strategy
	/// 0), a city or, in a game of victory locations (flag 0x2000), a victory
	/// location (the tile's has_victory_location) with at most one
	/// defender's worth of units (defenders twice, artillery and attackers
	/// once); for a defender (strategy 1), a victory location with at most
	/// one defender, or else a city with none.
	pub fn ai_stop_protecting(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let places = gs.game.flags & 0x2000 != 0;
		let place = |gs: &GameState| gs.tiles[tile_at(gs, x, y)].has_victory_location();
		let r#type = gs.units[unit].r#type;
		if strategy(gs, r#type, 0) {
			if !gs.tiles[tile_at(gs, x, y)].has_city() && (!places || !place(gs)) {
				return false;
			}
			let defenders = at(gs, x, y, 3, 1, -1, -1);
			let artillery = at(gs, x, y, 3, 4, -1, -1);
			return artillery + defenders * 2 + at(gs, x, y, 3, 0, -1, -1) <= 1;
		}
		if !strategy(gs, r#type, 1) {
			return false;
		}
		if places && place(gs) {
			return at(gs, x, y, 3, 1, -1, -1) <= 1;
		}
		if !gs.tiles[tile_at(gs, x, y)].has_city() {
			return false;
		}
		at(gs, x, y, 3, 1, -1, -1) == 0
	}

	/// An escort's turn: none for a unit without one. Where the unit it
	/// escorts stands where it need not, the escort follows it (a land unit
	/// by its search for a city of its landmass first, in a game of flag
	/// 0x2000 by its search for a victory location), boards its transport,
	/// or pillages its tile where the escorted unit has no moves left; else
	/// it fortifies, letting go of the unit where it is released. Whether it
	/// had its turn: not where its way leads nowhere.
	pub fn ai_protect(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let escorted = cx.gs.units[unit].protected_unit();
		let Some(led) = find_unit(cx.gs, escorted) else {
			return false;
		};
		let (ux, uy) = xy(cx.gs, unit);
		if !Unit::ai_stop_protecting(cx.gs, unit, ux, uy) {
			let land = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class == 0;
			let mut direction = 0;
			let mut chosen = false;
			if land {
				direction = Unit::ai_react_to_empty_city(cx, unit, false, 1);
				chosen = direction != 0;
			}
			if !chosen && cx.gs.game.flags & 0x2000 != 0 {
				direction = Unit::ai_react_to_empty_victory_location(cx, unit, false, 1);
				chosen = direction != 0;
			}
			let (lx, ly) = xy(cx.gs, led);
			let (ux, uy) = xy(cx.gs, unit);
			if !chosen && (ux != lx || uy != ly) {
				direction = path(cx, unit, lx, ly, 1, None);
				chosen = true;
			}
			let led_id = cx.gs.units[led].id;
			if chosen {
				if direction <= 0 {
					return false;
				}
				Unit::set_protected_unit(cx, unit, led_id);
				Unit::ai_move_unit(cx, unit, direction, false);
				return true;
			}
			if land {
				if let Some(transport) = find_unit(cx.gs, cx.gs.units[led].container)
					&& !Unit::has_ability(cx.gs, transport, 0x12)
					&& Unit::can_carry(cx.gs, transport, unit)
				{
					Unit::set_protected_unit(cx, unit, led_id);
					Unit::board_transport(cx, unit, transport);
					return true;
				}
				let used = cx.gs.units[led].moves_used;
				let left = Unit::max_move_points(cx.gs, led) - used;
				let (ux, uy) = xy(cx.gs, unit);
				if (left < 0 || (left < 10000 && left == 0))
					&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 8 != 0
					&& Unit::can_pillage(cx.gs, unit, ux, uy)
					&& Unit::ai_pillage_value(cx.gs, unit, ux, uy) > 0
				{
					Unit::set_protected_unit(cx, unit, led_id);
					Unit::attack_tile(cx, unit, ux, uy, false);
					return true;
				}
			}
			Unit::set_protected_unit(cx, unit, led_id);
		} else {
			Unit::set_protected_unit(cx, unit, -1);
		}
		Unit::set_orders(cx, unit, Unit::FORTIFIED);
		true
	}

	/// Finish escort work before dispatching by the first applicable AI
	/// strategy; whether the unit died.
	pub fn ai_move(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		if !Unit::ai_protect(cx, unit) {
			let owner = cx.gs.units[unit].owner;
			if !player_is_human(cx.gs, cx.gs.players[owner as usize].id)
				&& Unit::ai_can_sacrifice(cx.gs, unit, false)
			{
				if !Unit::ai_can_sacrifice(cx.gs, unit, false) {
					Unit::skip_turn(cx.gs, unit);
				}
				let (x, y) = xy(cx.gs, unit);
				if city_at(cx.gs, x, y).is_some() {
					Unit::sacrifice_myself(cx, unit);
				} else {
					Unit::take_order(cx, unit, Unit::GO_TO_NEAREST_CITY);
				}
			} else if owner == 0 {
				Unit::ai_barbarian_move(cx, unit);
			} else {
				let s = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies;
				let mut k = 0;
				while k < 20 && s & bit(k) == 0 {
					k += 1;
				}
				match k {
					20 => Unit::skip_turn(cx.gs, unit),
					12 => Unit::ai_terraform_move(cx, unit),
					13 => Unit::ai_settle_move(cx, unit),
					18 => {
						Unit::set_protected_unit(cx, unit, -1);
						Unit::set_orders(cx, unit, Unit::FORTIFIED);
					}
					_ => move_function(cx, unit, k),
				}
			}
		}
		!alive(cx.gs, unit)
	}

	/// The unit's slot 0x14: the protectors it wants, 1 to 3, by its cost,
	/// its passengers and its capacity.
	pub fn ai_max_num_protectors(gs: &mut GameState, unit: UnitRef) -> i32 {
		let room = Unit::cargo_capacity(gs, unit);
		let cost = Unit::shield_cost(gs, unit, false);
		let carried = Unit::current_cargo(gs, unit);
		let n = (cost + carried * 25 + room * 8) / 40;
		if n < 1 {
			return 1;
		}
		if n > 3 { 3 } else { n }
	}

	/// Its slot 0x18: its cost, half its capacity and twice its passengers
	/// over three times its defence (at least 1).
	pub fn ai_required_protection_value(gs: &mut GameState, unit: UnitRef) -> i32 {
		let prototype = scenario::unit_type(gs, gs.units[unit].r#type);
		let cost = prototype.shield_cost;
		let mut defence = prototype.defence * 3;
		if defence < 2 {
			defence = 1;
		}
		let room = Unit::cargo_capacity(gs, unit);
		let carried = Unit::current_cargo(gs, unit);
		(cost + room / 2 + carried * 2) / defence
	}

	/// Its slot 0x1c: twice its defence and its air defence, each at least
	/// 1.
	pub fn ai_provided_protection_value(gs: &mut GameState, unit: UnitRef) -> i32 {
		let prototype = scenario::unit_type(gs, gs.units[unit].r#type);
		let mut defence = prototype.defence * 2;
		if defence < 2 {
			defence = 1;
		}
		let mut air = prototype.air_defence;
		if air < 2 {
			air = 1;
		}
		defence + air
	}

	/// Its slot 0x20: whether as many of its protectors as it needs (slot
	/// 0x14) are on its tile.
	pub fn ai_has_enough_protectors(gs: &mut GameState, unit: UnitRef) -> bool {
		let mut walk = 0;
		let needed = Unit::ai_max_num_protectors(gs, unit);
		let mut n = 0;
		let mut id = gs.units[unit].next_protector(&mut walk, true);
		while id != -1 {
			if let Some(e) = find_unit(gs, id)
				&& xy(gs, unit) == xy(gs, e)
			{
				n += 1;
				if n >= needed {
					return true;
				}
			}
			id = gs.units[unit].next_protector(&mut walk, false);
		}
		false
	}

	/// Its slot 0x24: into `any`, whether a protector is on its tile, and
	/// into `moving`, whether one there has moves left and is unhurt or
	/// cannot heal where it stands.
	pub fn ai_check_protector_status(
		gs: &mut GameState,
		unit: UnitRef,
		any: &mut u8,
		moving: &mut u8,
	) {
		let mut walk = 0;
		*moving = 0;
		*any = 0;
		let mut id = gs.units[unit].next_protector(&mut walk, true);
		while id != -1 {
			if let Some(e) = find_unit(gs, id)
				&& xy(gs, unit) == xy(gs, e)
			{
				*any = 1;
				let used = gs.units[e].moves_used;
				let left = Unit::max_move_points(gs, e) - used;
				if left > 0 {
					let (ex, ey) = xy(gs, e);
					if gs.units[e].damage == 0 || !Unit::can_heal_at(gs, e, ex, ey) {
						*moving = 1;
					}
				}
			}
			id = gs.units[unit].next_protector(&mut walk, false);
		}
	}

	/// Its slot 0x28: an AI's unit of ability 0x12 that can pillage (command
	/// 0x10000008) pillages (x, y) where it is the land of a player at war
	/// with its owner.
	pub fn ai_scorched_earth(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let owner = cx.gs.units[unit].owner;
		if !Unit::has_ability(cx.gs, unit, 0x12)
			|| player_is_human(cx.gs, cx.gs.players[owner as usize].id)
		{
			return;
		}
		if !Unit::can_perform_action(cx, unit, UnitPrototype::PILLAGE_ACTION) {
			return;
		}
		let gs = &mut *cx.gs;
		let tile = &gs.tiles[tile_at(gs, x, y)];
		let territory = u32::from(tile.territory());
		let owner = gs.units[unit].owner;
		if territory == owner as u32 || tile.is_water() {
			return;
		}
		if !at_war_with(gs, owner, territory) {
			return;
		}
		if Unit::can_pillage(gs, unit, x, y) {
			Unit::attack_tile(cx, unit, x, y, false);
		}
	}

	/// Its slot 0x38: whether the transport takes the unit: not one slower
	/// than it while it carries any; an attacker, or a defender where it
	/// carries no other unit of filter 0xb.
	pub fn ai_is_recruiting(gs: &mut GameState, unit: UnitRef, unit_ref: UnitRef) -> bool {
		let transport = unit;
		if Unit::has_cargo(gs, transport) {
			let speed = Unit::max_move_points(gs, unit_ref);
			if speed < Unit::max_move_points(gs, transport) {
				return false;
			}
		}
		let r#type = gs.units[unit_ref].r#type;
		if strategy(gs, r#type, 0) {
			return true;
		}
		if !strategy(gs, r#type, 1) {
			return false;
		}
		let id = gs.units[transport].id;
		count_units_in_stack(gs, Some(transport), 0xb, 1, id, -1) == 0
	}

	/// The transport on (x, y) the unit should board: on a coast's tile, the
	/// last of its owner's unhurt transports (strategy bit 10) that can load
	/// it. In a game of flags 0x24000 a captive takes any; an attacker one
	/// carrying units of filter 0xb or with its owner at war; a defender one
	/// carrying such units, or at war fewer defenders than attackers; a
	/// settler one less than half full of settlers (counting those of filter
	/// 2 on its tile where the settler is elsewhere); any other unit any.
	pub fn find_transport(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> Option<UnitRef> {
		let mut found = None;
		if !Civ3World::sea_direction(gs, x, y, -1, None, None) {
			return found;
		}
		if !gs.scenario.map.in_bounds(x, y) {
			return found;
		}
		let mut walk_storage = 0;
		let mut walk = Stack {
			next: &mut walk_storage,
		};
		let count = |gs: &mut GameState, t: UnitRef, filter: u32, a: i32, b: i32| {
			count_units_in_stack(gs, Some(t), filter, a, b, -1)
		};
		let at_war = |gs: &mut GameState| {
			let owner = gs.units[unit].owner;
			Leader::num_civs_at_war_with(gs, owner, true) > 0
		};
		let half_room = |gs: &GameState, t: UnitRef| {
			let mut room = scenario::unit_type(gs, gs.units[t].r#type).capacity;
			if Unit::has_ability(gs, t, 0x12)
				&& Leader::count_wonders_with_small_flag(gs, gs.units[t].owner, 4, None) > 0
			{
				room += 1;
			}
			room / 2
		};
		let mut id = walk.first(gs, tile_at(gs, x, y));
		while id != -1 {
			'unit: {
				let Some(t) = find_unit(gs, id) else {
					break 'unit;
				};
				let transport = &gs.units[t];
				if transport.owner != gs.units[unit].owner
					|| !strategy(gs, transport.r#type, 10)
					|| transport.damage != 0
				{
					break 'unit;
				}
				if !Unit::can_carry(gs, t, unit) {
					break 'unit;
				}
				if gs.game.flags & 0x2_4000 != 0 && gs.units[unit].princess_race != -1 {
					found = Some(t);
					break 'unit;
				}
				let tid = gs.units[t].id;
				let r#type = gs.units[unit].r#type;
				if strategy(gs, r#type, 0) {
					if count(gs, t, 0xb, 0xd, tid) > 0 || at_war(gs) {
						found = Some(t);
					}
				} else if strategy(gs, r#type, 1) {
					if count(gs, t, 0xb, 0xd, tid) > 0 {
						found = Some(t);
					} else if at_war(gs) {
						let defenders = count(gs, t, 0xb, 1, tid);
						if defenders < count(gs, t, 0xb, 0, tid) {
							found = Some(t);
						}
					}
				} else if strategy(gs, r#type, 13) {
					let here = xy(gs, unit) == (x, y);
					let half = half_room(gs, t);
					let n = if here {
						count(gs, t, 0xb, 0xd, tid)
					} else {
						count(gs, t, 2, 0xd, -1)
					};
					if n < half {
						found = Some(t);
					}
				} else {
					found = Some(t);
				}
			}
			id = walk.after(gs);
		}
		found
	}

	/// What pillaging (x, y) is worth to the unit (C3X's
	/// Unit_ai_eval_pillage_target): 0 on terrain it cannot enter, outside a
	/// territory, where the territory's owner is no enemy or it cannot
	/// pillage; else by what is built there (a railroad 0x40, a road and
	/// irrigation 0x20 each, a mine 0x100, radar or an airfield 0x80, a
	/// colony 0x100), twice that with feature 17, and on a road twice for a
	/// city it connects of the owner's, then sixteen times for a strategic
	/// resource both see, eight times for a luxury.
	pub fn ai_pillage_value(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
		let tile_ref = tile_at(gs, x, y);
		let kind = gs.tiles[tile_at(gs, x, y)].terrain_type();
		let terrain = scenario::terrain(gs, kind);
		if terrain.impassable != 0 {
			return 0;
		}
		if Unit::has_ability(gs, unit, 0) && terrain.impassable_by_wheeled != 0 {
			return 0;
		}
		let territory = i32::from(gs.tiles[tile_ref].territory());
		if territory == 0 {
			return 0;
		}
		if !Unit::ai_attack_whom(gs, unit, territory, false) {
			return 0;
		}
		if !Unit::can_pillage(gs, unit, x, y) {
			return 0;
		}
		let tile = &gs.tiles[tile_ref];
		let mut v = if tile.has_railroad(gs, 0) { 0x40 } else { 0 };
		if tile.has_road(gs, 0) {
			v += 0x20;
		}
		if tile.has_irrigation(0) {
			v += 0x20;
		}
		if tile.has_mine(0) {
			v += 0x100;
		}
		if tile.has_radar(0) || tile.has_airfield(0) {
			v += 0x80;
		}
		if tile.has_colony() {
			v += 0x100;
		}
		if tile.features() & (1 << 17) != 0 {
			v *= 2;
		}
		if !tile.has_road(gs, 0) {
			return v;
		}
		// A territory past the 32 players, which an edited save's tile
		// gives, connects no city of theirs, where the original reads past
		// the tile's connected_city.
		if tile
			.connected_city
			.get(territory as usize)
			.is_some_and(|&c| c != -1)
		{
			v *= 2;
		}
		let resource = tile.resource_visible_to(gs, territory);
		if resource == -1 {
			return v;
		}
		if resource != tile.resource_visible_to(gs, gs.units[unit].owner) {
			return v;
		}
		let good = scenario::resource(gs, resource);
		if good.is_strategic() {
			return v << 4;
		}
		if good.is_luxury() {
			return v * 8;
		}
		v
	}

	/// What bombarding (x, y) is worth to the unit: a war it declares where
	/// it must ask (the confirmation's answer no: 0); an AI's none outside a
	/// war; the pillage's worth of a tile no one else holds or an undefended
	/// one outside a city; outside the water, a front's flags and a city, 10
	/// for a foreign city; else, of an enemy's tile, its units' costs by
	/// their classes (land and sea ten times for a lethal bombard, twice for
	/// a carrier) times the bombard's share of its defender's strength, with
	/// the city's size, improvements and place as the landmass's city near
	/// its holders, and a million behind walls that stop it; the larger of
	/// that and the foreign city's 10. `unread` is not read.
	pub fn ai_artillery_value(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> i32 {
		let mut value = 0;
		let land = i32::from(landmass_at(cx.gs, x, y));
		let bombard = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_strength as f32;
		let owner = cx.gs.units[unit].owner;
		let holder = occupier_at(cx.gs, x, y, owner, true);
		if holder != -1 && holder != owner && !Unit::act_of_aggression(cx, unit, holder, false) {
			return 0;
		}
		let gs = &mut *cx.gs;
		// No holder (-1) reads the byte before the array, as the original:
		// the top byte of the last war weariness.
		let leader = &gs.players[owner as usize];
		let at_war = if holder == -1 {
			(leader.war_weariness_by_player[31] as u32 >> 24) as u8
		} else {
			leader.at_war[holder as usize]
		};
		if !player_is_human(gs, leader.id) && at_war == 0 {
			return 0;
		}
		let city = city_at(gs, x, y);
		if let Some(c) = city
			&& owner != i32::from(gs.cities[c].owner)
		{
			value = 10;
		}
		if holder == -1 || holder == owner {
			return Unit::ai_pillage_value(gs, unit, x, y);
		}
		{
			let c = u8::from(Unit::has_ability(gs, unit, 0x1c));
			let b = u8::from(Unit::has_ability(gs, unit, 0x1b));
			if !tile_defended(gs, x, y, b != 0, c != 0) && !gs.tiles[tile_at(gs, x, y)].has_city() {
				return Unit::ai_pillage_value(gs, unit, x, y);
			}
		}
		if !gs.tiles[tile_at(gs, x, y)].is_water()
			&& landmass_count(gs.players[owner as usize].landmass_flags.as_deref(), land) & 3 == 0
			&& city.is_none()
		{
			return value;
		}
		let mut result = 0;
		if Unit::ai_attack_whom(gs, unit, holder, false) {
			let unit_class = scenario::unit_type(gs, gs.units[unit].r#type).unit_class;
			let mut walls = 0;
			if let Some(c) = city {
				let mut stops = false;
				let size = gs.cities[c].population.size;
				let max_size = gs.scenario.rules.city_level_max_size;
				if unit_class == 0 && size <= max_size[1] && size <= max_size[0] {
					stops = City::bombard_defence(gs, c) > 0;
				}
				if !stops && scenario::unit_type(gs, gs.units[unit].r#type).unit_class == 1 {
					stops = City::naval_bombard_defence(gs, c) > 0;
				}
				if stops {
					walls = 1_000_000;
				}
			}
			let mut share = 1.0f32;
			let sea_lethal = Unit::has_ability(gs, unit, 0x1c);
			let land_lethal = Unit::has_ability(gs, unit, 0x1b);
			let defender = BattleManager::best_artillery_defender(
				gs,
				unit,
				x,
				y,
				owner,
				land_lethal,
				sea_lethal,
			);
			if let Some(d) = defender
				&& Unit::defence_strength(gs, d) > 0
			{
				share = (f64::from(bombard) / f64::from(Unit::defence_strength(gs, d))) as f32;
			}
			let mut land_cost = 0;
			let mut sea_cost = 0;
			let mut air_cost = 0;
			let mut carrier = 1;
			let mut land_times = 1;
			let mut sea_times = 1;
			if gs.scenario.map.in_bounds(x, y) {
				let mut x_slot = 0;
				let mut walk = Stack { next: &mut x_slot };
				let mut sea = 0;
				let mut id = walk.first(gs, tile_at(gs, x, y));
				while id != -1 {
					if let Some(other_unit) = find_unit(gs, id) {
						let (v_owner, v_type) =
							(gs.units[other_unit].owner, gs.units[other_unit].r#type);
						let cost = Leader::unit_cost(gs, v_owner, v_type, false);
						match scenario::unit_type(gs, v_type).unit_class {
							0 => land_cost += cost,
							1 => sea += cost,
							2 => air_cost += cost,
							_ => {}
						}
						if Unit::cargo_capacity(gs, other_unit) > 0 {
							carrier = 2;
						}
					}
					id = walk.after(gs);
				}
				sea_cost = sea;
			}
			if Unit::has_ability(gs, unit, 0x1b) {
				land_times = 10;
			}
			if Unit::has_ability(gs, unit, 0x1c) {
				sea_times = 10;
			}
			let mut bonus = 0;
			if let Some(c) = city {
				if gs.cities[c].population.size > 1 {
					bonus = 1;
				}
				if City::has_improvements(gs, c) {
					bonus += 1;
				}
				if gs.cities[c].id
					== landmass_entry(
						gs.players[owner as usize]
							.target_city_by_landmass
							.as_deref(),
						land,
						-1,
					)
					&& Unit::ai_enemy_city_is_threatened(gs, unit, c)
				{
					bonus += 2;
				}
			}
			let worth = (sea_times * sea_cost + land_times * land_cost) * carrier + air_cost;
			result =
				ftol(f64::from(worth) * f64::from(share) + f64::from(bonus) + f64::from(walls));
		}
		if result > value { result } else { value }
	}

	/// Unit turn dispatch's search of a city of its landmass (an empty one
	/// of its owner's where `own`, or an enemy's without a defender) within
	/// `turns`: the direction toward it, or 0.
	pub fn ai_react_to_empty_city(cx: &mut Cx<'_>, unit: UnitRef, own: bool, turns: i32) -> i32 {
		seek(
			cx,
			unit,
			own,
			turns,
			cx.gs.city_list.last,
			|gs, i| {
				let city = find_city(gs, i)?;
				let (x, y) = city_xy(gs, city);
				Some((x, y, i32::from(gs.cities[city].owner)))
			},
			|gs, x, y| garrison_open(gs, unit, x, y),
			"unit_ai_react_to_empty_city",
		)
	}

	/// Its search of a victory location of its landmass, for a land unit:
	/// one that no one or an enemy holds, or one its owner holds where
	/// `own`.
	pub fn ai_react_to_empty_victory_location(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		own: bool,
		turns: i32,
	) -> i32 {
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class != 0 {
			return 0;
		}
		seek(
			cx,
			unit,
			own,
			turns,
			cx.gs.victory_location_list.last,
			|gs, i| {
				let place = &gs.map_buildings[gs.victory_location_list.object(i)?];
				let (x, y) = (i32::from(place.x()), i32::from(place.y()));
				Some((x, y, holder_at(gs, x, y, gs.units[unit].owner, true)))
			},
			|gs, x, y| garrison_open(gs, unit, x, y),
			"unit_ai_react_to_empty_victory_location",
		)
	}

	/// Its search of a colony on its continent finds an
	/// enemy's, or its owner's where `own` that no defender (for an
	/// attacker, no defender or attacker) holds and that a city of its
	/// owner's is connected to.
	pub fn ai_react_to_empty_colony(cx: &mut Cx<'_>, unit: UnitRef, own: bool, turns: i32) -> i32 {
		seek(
			cx,
			unit,
			own,
			turns,
			cx.gs.colony_list.last,
			|gs, i| {
				let place = &gs.map_buildings[gs.colony_list.object(i)?];
				Some((
					i32::from(place.x()),
					i32::from(place.y()),
					i32::from(place.owner()),
				))
			},
			|gs, x, y| {
				let mut defenders = count_units_at(gs, x, y, 3, 1, -1, -1);
				if !strategy(gs, gs.units[unit].r#type, 1) {
					defenders += count_units_at(gs, x, y, 3, 0, -1, -1);
				}
				if defenders != 0 {
					return false;
				}
				gs.tiles[tile_at(gs, x, y)].connected_city[gs.units[unit].owner as usize] != -1
			},
			"unit_ai_react_to_empty_colony",
		)
	}

	/// The AI's unit's way to its owner's capital (C3X's
	/// UnitAI::AI_handlePrincess): none without one.
	pub fn ai_handle_princess(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let (ux, uy) = xy(cx.gs, unit);
		let land = landmass_at(cx.gs, ux, uy);
		let owner = cx.gs.units[unit].owner;
		let Some(capital) = find_city(cx.gs, cx.gs.players[owner as usize].capital) else {
			return false;
		};
		let (x, y) = city_xy(cx.gs, capital);
		go_to(cx, unit, land, x, y, "unit_ai_handle_princess")
	}

	/// A captive's way home in a game of Reverse Capture the Flag (flag
	/// 0x20000): to the map building its search names, none without one.
	pub fn ai_handle_princess_reverse(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let (ux, uy) = xy(cx.gs, unit);
		let land = landmass_at(cx.gs, ux, uy);
		let Some(home) = Unit::ai_princess_destination(cx, unit) else {
			return false;
		};
		let place = &cx.gs.map_buildings[home];
		let (x, y) = (i32::from(place.x()), i32::from(place.y()));
		go_to(cx, unit, land, x, y, "unit_ai_handle_princess_reverse")
	}

	/// A unit's strength as a defender, as the choice of defender weighs it:
	/// its hit points left (0 to 9999) by its fortification and defence.
	pub fn defender_strength(gs: &GameState, unit: UnitRef) -> i32 {
		let left = Unit::max_hit_points(gs, unit) - gs.units[unit].damage;
		let hit_points = clamp_int(left, 0, 9999);
		let fortified = Unit::fortification_bonus(gs, unit);
		((fortified + 100) * Unit::defence_strength(gs, unit) * hit_points) / 100
	}

	/// The unit takes as its protected unit the unit of strategy `strategy` of its owner
	/// it reaches soonest within escort_turns that wants escorts most:
	/// slower than it with `slower`, out of a city's guard with `away`,
	/// carrying with `loaded`, a weaker defender but for transports'
	/// escorts; whether it is its protector now.
	pub fn ai_protect_plan(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		strategy: i32,
		slower: bool,
		away: bool,
		loaded: bool,
	) -> bool {
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies & bit(strategy) != 0
			|| cx.gs.units[unit].damage > 0
		{
			return false;
		}
		if Unit::defence_strength(cx.gs, unit) == 0 {
			return false;
		}
		if Unit::has_ability(cx.gs, unit, 0x11) || Unit::has_ability(cx.gs, unit, 7) {
			return false;
		}
		let mut length = 0;
		let mut best_turns = 9999;
		let mut best_want = 0;
		let mut best = None;
		for &candidate in cx.gs.units_in_order(cx.gs.units[unit].owner).iter() {
			let gs = &mut *cx.gs;
			if candidate == unit
				|| scenario::unit_type(gs, gs.units[candidate].r#type).ai_strategies & bit(strategy)
					== 0
			{
				continue;
			}
			if slower {
				let theirs = Unit::max_move_points(gs, candidate);
				if theirs > Unit::max_move_points(gs, unit) {
					continue;
				}
			}
			if away {
				let (ex, ey) = xy(gs, candidate);
				let orders = gs.units[candidate].orders;
				if gs.tiles[tile_at(gs, ex, ey)].has_city()
					&& (orders == Unit::FORTIFIED || orders == Unit::AIR_SUPERIORITY)
				{
					continue;
				}
			}
			if loaded && !Unit::has_cargo(gs, candidate) {
				continue;
			}
			if strategy != 0xb && strategy != 0xa {
				let mine = Unit::defender_strength(gs, unit);
				let theirs = Unit::defender_strength(gs, candidate);
				if BattleManager::is_best_defensive_unit(
					gs,
					candidate,
					theirs,
					Some(unit),
					mine,
					true,
				) {
					continue;
				}
			}
			if Unit::has_ability(gs, candidate, 7)
				|| Unit::ai_has_healthy_protector_closer_than(gs, candidate, Some(unit))
				|| Unit::ai_has_enough_protectors(gs, candidate)
			{
				continue;
			}
			let (ex, ey) = xy(gs, candidate);
			if xy(gs, unit) == (ex, ey) {
				let id = gs.units[candidate].id;
				Unit::set_protected_unit(cx, unit, id);
				Unit::set_orders(cx, unit, Unit::NO_ORDERS);
				return true;
			}
			if path(cx, unit, ex, ey, 1, Some(&mut length)) <= 0 {
				continue;
			}
			let gs = &mut *cx.gs;
			let turns = path_turns(gs, unit, length, "unit_ai_protect_plan");
			if turns > gs.escort_turns {
				continue;
			}
			let protectors = Unit::protector_count(gs, candidate, true);
			let want = Unit::ai_max_num_protectors(gs, candidate) - protectors;
			if (turns < best_turns && want >= best_want)
				|| (turns - 1 <= best_turns && want > best_want)
			{
				best_turns = turns;
				best = Some(candidate);
				best_want = want;
			}
		}
		let Some(best) = best else {
			return false;
		};
		let id = cx.gs.units[best].id;
		Unit::set_protected_unit(cx, unit, id);
		let unit_id = cx.gs.units[unit].id;
		if !cx.gs.units[best].is_protected_by(unit_id) {
			return false;
		}
		Unit::set_orders(cx, unit, Unit::NO_ORDERS);
		true
	}

	/// The city's tile to work, by its slot 0x40, where a path reaches it:
	/// but first an aqueduct's job (state 0x14) in a small city that cannot
	/// grow without one, where its owner lacks the tech flag 2 and no fresh
	/// water is near, and the city's slot 0x30's job (state 0x18), each
	/// where the unit keeps it. A tile of no city's area that is no
	/// pollution is worked only where slot 0x44 is at most the city's size
	/// and one (two for the capital).
	pub fn ai_attempt_city_improvement(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		shared: &mut Option<CityRef>,
	) -> bool {
		let Some(city) = *shared else {
			return false;
		};
		// Whether its orders are exact (status bit 4 clear), which the
		// original passes in the low byte of the status shifted.
		let status = cx.gs.units[unit].status;
		let exact = ((status >> 4) & 0xffff_ff00) | (((status >> 4) & 1) ^ 1);
		let kept = |cx: &mut Cx<'_>| {
			Unit::ai_action(cx, unit) || cx.gs.units[unit].orders != Unit::NO_ORDERS
		};
		let (city_x, city_y) = city_xy(cx.gs, city);
		let city_id = cx.gs.cities[city].id;
		if !Leader::has_tech_flag(cx.gs, cx.gs.units[unit].owner, 2)
			&& cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] <= 1
			&& City::requires_improvement_to_grow(cx.gs, city) == -1
			&& !Civ3World::adjacent_to_fresh_water(cx.gs, city_x, city_y, true)
			&& exact & 1 != 0
		{
			let was = cx.gs.units[unit].worker_city_id;
			cx.gs.units[unit].worker_city_id = city_id;
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::IRRIGATE);
			if kept(cx) {
				return true;
			}
			cx.gs.units[unit].worker_city_id = was;
		}
		if City::ai_is_polluted(cx.gs, city) {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::CLEAR_POLLUTION);
			if kept(cx) {
				cx.gs.units[unit].worker_city_id = -1;
				return true;
			}
		}
		let n = City::ai_base_terraform(cx, city, Some(unit), exact);
		if n == 0 {
			return false;
		}
		let (dx, dy) = neighbor_offset(n);
		let map = &cx.gs.scenario.map;
		let wx = map.wrap_x(city_x + dx);
		let wy = map.wrap_y(city_y + dy);
		let x = wx & 0xffff;
		let y = wy & 0xffff;
		if x >= map.width || y >= map.height {
			return false;
		}
		let tile = &cx.gs.tiles[tile_at(cx.gs, wx, wy)];
		if tile.city_area == -1 && !tile.can_be_cleaned_up(0) {
			let capital = cx.gs.players[cx.gs.cities[city].owner as usize].capital;
			let worth = City::ai_terraformed_squares(cx, city, exact);
			if worth > cx.gs.cities[city].population.size + if city_id == capital { 2 } else { 1 } {
				return false;
			}
		}
		if xy(cx.gs, unit) == (x, y) {
			cx.gs.units[unit].worker_city_id = city_id;
			Unit::set_protected_unit(cx, unit, -1);
			let (ux, uy) = xy(cx.gs, unit);
			let orders = City::ai_terraform_mission(cx, city, ux, uy, exact, None);
			Unit::set_orders(cx, unit, orders);
			return true;
		}
		if path(cx, unit, x, y, 1, None) <= 0 {
			return false;
		}
		work_for(cx, unit, city, GOING_TO);
		cx.gs.units[unit].goto_x = x;
		cx.gs.units[unit].goto_y = y;
		true
	}

	/// A road (state 0x11) or railroad (0x12) to connect a resource to the
	/// city: of the tiles within its radius (culture_level) on the unit's
	/// landmass and its owner's territory that the trade network has not
	/// connected, one of a tradable resource the owner sees and the city
	/// lacks that no other worker is routed to, the nearest from the city
	/// by a path; the unit at it builds toward the city, else where it is
	/// connected goes there to build, else outside a network game it goes to
	/// the city.
	pub fn ai_attempt_road_rail_build(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		shared: &mut Option<CityRef>,
	) -> bool {
		let mut length = 0;
		let (ux, uy) = xy(cx.gs, unit);
		let land = landmass_at(cx.gs, ux, uy);
		let Some(city) = *shared else {
			return false;
		};
		let (city_x, city_y) = city_xy(cx.gs, city);
		let mut shortest = 9999;
		let mut bx = -1;
		let mut by = -1;
		let mut n = 1;
		loop {
			let side = cx.gs.cities[city].culture_level * 2 + 1;
			if n >= side * side {
				break;
			}
			let (dx, dy) = neighbor_offset(n);
			n += 1;
			let gs = &mut *cx.gs;
			let map = &gs.scenario.map;
			let wx = map.wrap_x(city_x + dx);
			let wy = map.wrap_y(city_y + dy);
			let x = wx & 0xffff;
			let y = wy & 0xffff;
			if !map.in_bounds(x, y) {
				continue;
			}
			if landmass_at(gs, x, y) != land {
				continue;
			}
			let owner = gs.units[unit].owner;
			if u32::from(gs.tiles[tile_at(gs, wx, wy)].territory()) & 0xff != owner as u32 {
				continue;
			}
			if PathManager::is_city_connected_to(cx.gs, city, x, y) {
				continue;
			}
			let gs = &mut *cx.gs;
			let r = gs.tiles[tile_at(gs, wx, wy)].resource_visible_to(gs, owner);
			if r == -1 {
				continue;
			}
			if !scenario::resource(gs, r).is_tradable() {
				continue;
			}
			if City::has_resource(gs, city, r) {
				continue;
			}
			if Leader::ai_num_workers_road_rail_colony_to(cx.gs, owner, x, y) != 0 {
				continue;
			}
			if PathManager::compute_path(
				cx,
				city_x,
				city_y,
				x,
				y,
				Some(unit),
				owner,
				0x21,
				Some(&mut length),
			) <= 0
			{
				continue;
			}
			let len = length;
			if len < shortest {
				shortest = len;
				bx = x;
				by = y;
			}
		}
		if !inside(cx.gs, bx, by) {
			return false;
		}
		let gs = &mut *cx.gs;
		if !may_build(gs, unit, JOB_ROAD, city_x, city_y)
			&& !may_build(gs, unit, JOB_RAILROAD, city_x, city_y)
		{
			return false;
		}
		let build = |cx: &mut Cx<'_>, x: i32, y: i32, rail_by_target: bool| {
			let rail = if rail_by_target {
				may_build(cx.gs, unit, JOB_RAILROAD, bx, by)
			} else {
				may_build(cx.gs, unit, JOB_RAILROAD, city_x, city_y)
			};
			work_for(cx, unit, city, if rail { 0x12 } else { 0x11 });
			cx.gs.units[unit].goto_x = x;
			cx.gs.units[unit].goto_y = y;
			true
		};
		if xy(gs, unit) == (bx, by)
			&& (may_build(gs, unit, JOB_ROAD, bx, by) || may_build(gs, unit, JOB_RAILROAD, bx, by))
			&& path(cx, unit, city_x, city_y, 0x41, None) > 0
		{
			return build(cx, city_x, city_y, true);
		}
		let (ux, uy) = xy(cx.gs, unit);
		if PathManager::is_city_connected_to(cx.gs, city, ux, uy)
			&& path(cx, unit, bx, by, 0x41, None) > 0
		{
			return build(cx, bx, by, false);
		}
		if is_multiplayer(cx.gs) {
			return false;
		}
		if path(cx, unit, city_x, city_y, 1, None) <= 0 {
			return false;
		}
		work_for(cx, unit, city, GOING_TO);
		cx.gs.units[unit].goto_x = city_x;
		cx.gs.units[unit].goto_y = city_y;
		true
	}

	/// A fortress (state 4) or barricade (0xe) on a chokepoint of its
	/// owner's territory on its landmass that its defenders (filter 3,
	/// kind 1) hold and no other worker is at: its own tile, else the cheapest by
	/// the path's length and the defenders there of filter 2's kind 0xc,
	/// which it heads for (state 0x10) without taking it on now (false).
	pub fn ai_attempt_fort_build(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		shared: &mut Option<CityRef>,
	) -> bool {
		let mut length = 0;
		let (ux, uy) = xy(cx.gs, unit);
		let land = landmass_at(cx.gs, ux, uy);
		if shared.is_none() {
			return false;
		}
		let mut cheapest = 9999;
		let mut bx = -1;
		let mut by = -1;
		let mut workers_at = Leader::worker_counts(cx.gs.units[unit].owner);
		for &(tile, TileCoords { x, y }) in landmass_tiles(cx.gs, i32::from(land)).iter() {
			let gs = &*cx.gs;
			let tile_data = &gs.tiles[tile];
			if u32::from(tile_data.territory()) & 0xff != gs.units[unit].owner as u32 {
				continue;
			}
			if !tile_data.is_chokepoint() {
				continue;
			}
			if count_units_at(cx.gs, x, y, 3, 1, -1, -1) == 0 {
				continue;
			}
			let here = xy(cx.gs, unit) == (x, y);
			if !here && workers_at(cx.gs, x, y) > 1 {
				continue;
			}
			if !can(cx, unit, JOB_FORTRESS, x, y)
				&& !(can(cx, unit, JOB_BARRICADE, x, y) && barricades(cx.gs, unit))
			{
				continue;
			}
			if here {
				bx = x;
				by = y;
				break;
			}
			if path(cx, unit, x, y, 1, Some(&mut length)) <= 0 {
				continue;
			}
			let len = length + 1;
			let cost = (count_units_at(cx.gs, x, y, 2, 0xc, -1, -1) + 1) * len;
			if cost < cheapest {
				cheapest = cost;
				bx = x;
				by = y;
			}
		}
		if !inside(cx.gs, bx, by) {
			return false;
		}
		cx.gs.units[unit].worker_city_id = -1;
		Unit::set_protected_unit(cx, unit, -1);
		if xy(cx.gs, unit) == (bx, by) {
			let orders = if can(cx, unit, JOB_BARRICADE, bx, by) && barricades(cx.gs, unit) {
				0xe
			} else {
				4
			};
			Unit::set_orders(cx, unit, orders);
			return true;
		}
		Unit::set_orders(cx, unit, GOING_TO);
		cx.gs.units[unit].goto_x = bx;
		cx.gs.units[unit].goto_y = by;
		false
	}

	/// The work of a job's state (ai_check_for_possible_terraforms's): a fortress for 1, a road or
	/// railroad for 0x11 and 0x12 (the city's tile first), the city's tile
	/// for 0x14 and 0x16 to 0x18, none for the others. Without a city to
	/// work for, one of the AI's with cities takes none, and any other
	/// fortifies.
	pub fn ai_partial_terraform(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		orders: i32,
		shared: &mut Option<CityRef>,
	) -> bool {
		let (ux, uy) = xy(cx.gs, unit);
		let land = landmass_at(cx.gs, ux, uy);
		if shared.is_none() {
			*shared = find_city(cx.gs, cx.gs.units[unit].worker_city_id);
			if shared.is_none() {
				let owner = cx.gs.units[unit].owner;
				*shared = nearest_city(cx.gs, ux, uy, owner, i32::from(land), -1, -1, None);
				if shared.is_none() {
					cx.gs.units[unit].worker_city_id = -1;
					let leader = &cx.gs.players[owner as usize];
					if !player_is_human(cx.gs, leader.id) && leader.city_count > 0 {
						return false;
					}
					cx.gs.units[unit].worker_city_id = -1;
					Unit::set_protected_unit(cx, unit, -1);
					Unit::set_orders(cx, unit, Unit::FORTIFIED);
					return true;
				}
			}
		}
		match orders {
			1 => Unit::ai_attempt_fort_build(cx, unit, shared),
			0x11 | 0x12 => {
				Unit::ai_attempt_city_improvement(cx, unit, shared)
					|| Unit::ai_attempt_road_rail_build(cx, unit, shared)
			}
			0x14 | 0x16 | 0x17 | 0x18 => Unit::ai_attempt_city_improvement(cx, unit, shared),
			_ => false,
		}
	}

	/// The worker jobs a unit of another strategy takes on as its type's
	/// worker actions allow: a fortress (bit 4, state 1), a road or railroad
	/// to a target (bits 2 and 3, states 0x11 and 0x12), irrigation and the
	/// changes of terrain (bits 6 to 8 and 10, state 0x14), each through the
	/// search of its work. Whether it took one. The searches share their
	/// city, none at first; the argument is unread.
	pub fn ai_check_for_possible_terraforms(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let mut shared = None;
		let actions = |gs: &GameState| scenario::unit_type(gs, gs.units[unit].r#type).actions[2];
		if actions(cx.gs) & (1 << 4) != 0 && Unit::ai_partial_terraform(cx, unit, 1, &mut shared) {
			return true;
		}
		if actions(cx.gs) & (1 << 2) != 0 && Unit::ai_partial_terraform(cx, unit, 0x11, &mut shared)
		{
			return true;
		}
		if actions(cx.gs) & (1 << 3) != 0 && Unit::ai_partial_terraform(cx, unit, 0x12, &mut shared)
		{
			return true;
		}
		actions(cx.gs) & ((1 << 6) | (1 << 7) | (1 << 8) | (1 << 10)) != 0
			&& Unit::ai_partial_terraform(cx, unit, 0x14, &mut shared)
	}

	/// The explorers' move function (strategy bit 3): a unit of special
	/// actions 14 or 28 moves to the best tile around it where it finds one;
	/// while its owner's count 0x1604 for its landmass is 0 it explores
	/// (state 0x1a), and else in a city disbands; a wounded unit heals (state
	/// 0x1b); else it does a worker's job, or seeks shelter, or
	/// fortifies.
	pub fn ai_explore_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1]
			& UnitPrototype::TELEPAD_ACTION
			!= 0
			&& Unit::ai_seek_best_tile(cx, unit)
		{
			return;
		}
		let owner = cx.gs.units[unit].owner as usize;
		if landmass_count(cx.gs.players[owner].exploration_flags.as_deref(), land) == 0 {
			if take_order_at(cx, unit, Unit::EXPLORE) {
				return;
			}
		} else if city_at(cx.gs, ux, uy).is_some() {
			Unit::disband(cx, unit);
			return;
		}
		if cx.gs.units[unit].damage > 0 && take_order_at(cx, unit, Unit::HEAL) {
			return;
		}
		if Unit::ai_check_for_possible_terraforms(cx, unit) {
			return;
		}
		if !take_order_at(cx, unit, Unit::GO_TO_NEAREST_CITY) {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::set_orders(cx, unit, Unit::FORTIFIED);
		}
	}

	/// The kings' move function (strategy bit 19, the regicide games'
	/// kings): a king alone in a city stays; one with a protector that may
	/// move follows the path it has, or waits for its protectors, or heads
	/// for its owner's nearest city of its landmass without a king, else
	/// seeks shelter or fortifies; one without stays or goes for cover
	/// (guard_alone).
	pub fn ai_king_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut any = 0u8;
		let mut moving = 0u8;
		let mut result = 0;
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		if city_at(cx.gs, ux, uy).is_some()
			&& count_units_in_stack(cx.gs, Some(unit), 0x12, -1, -1, -1) == 1
		{
			return fortify(cx, unit);
		}
		Unit::ai_check_protector_status(cx.gs, unit, &mut any, &mut moving);
		if moving == 0 {
			return guard_alone(cx, unit, any != 0);
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if direction == 0 {
			if Unit::ai_wait_for_protector_to_heal(cx, unit) {
				return;
			}
			direction = toward_city(cx, unit, land, &mut result, &|gs, city| {
				let (x, y) = city_xy(gs, city);
				count_units_at(gs, x, y, 0x12, -1, -1, -1) == 0
			});
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if !take_order_at(cx, unit, Unit::GO_TO_NEAREST_CITY) {
			fortify(cx, unit);
		}
	}

	/// The great leaders' move function (strategy bit 14): one on a landmass
	/// without its owner's cities disbands; in a city it hurries its
	/// production; one with a protector that may move follows its path,
	/// waits for its protectors or heads for its owner's nearest city of its
	/// landmass; then in a city it forms an army against rivals on a large
	/// landmass, starts a scientific age, or hurries a city that has no
	/// shields yet; else it waits or fortifies.
	pub fn ai_leader_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut any = 0u8;
		let mut moving = 0u8;
		let mut result = 0;
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		let owner = cx.gs.units[unit].owner;
		if landmass_count(
			cx.gs.players[owner as usize].cities_on_landmass.as_deref(),
			land,
		) == 0
		{
			return Unit::disband(cx, unit);
		}
		let wanted = |gs: &mut GameState, city: CityRef| {
			Unit::can_hurry_production(gs, unit, Some(city), false);
			true
		};
		if let Some(city) = city_at(cx.gs, ux, uy)
			&& wanted(cx.gs, city)
		{
			return Unit::hurry_production(cx, unit);
		}
		Unit::ai_check_protector_status(cx.gs, unit, &mut any, &mut moving);
		if moving == 0 {
			return guard_alone(cx, unit, any != 0);
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if direction == 0 {
			if Unit::ai_wait_for_protector_to_heal(cx, unit) {
				return;
			}
			direction = toward_city(cx, unit, land, &mut result, &wanted);
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		let (ux, uy) = xy(cx.gs, unit);
		if let Some(city) = city_at(cx.gs, ux, uy) {
			if tiles_of(cx.gs, land) >= 0x4b
				&& Leader::rivals_on_landmass(cx.gs, owner, land) > 0
				&& Unit::ai_can_form_army(cx.gs, unit)
			{
				Unit::create_army(cx, unit);
				return;
			}
			if Unit::ai_can_start_science_age(cx.gs, unit) {
				return Unit::increase_science(cx, unit);
			}
			if cx.gs.cities[city].shields == 0 {
				Unit::can_hurry_production(cx.gs, unit, Some(city), false);
				return Unit::hurry_production(cx, unit);
			}
		}
		if !take_order_at(cx, unit, Unit::GO_TO_NEAREST_CITY) {
			fortify(cx, unit);
		}
	}

	/// The artillery's move function (strategy bit 2): the best target in
	/// its bombard range where it may bombard; in a city with no more
	/// artillery than a metropolis keeps, it lets its protectors go and
	/// bombards it, or fortifies; without a protector that may move, it goes
	/// for cover from an enemy near or bombards or fortifies; with one it
	/// bombards a target it has, follows its path, waits for its protectors,
	/// or heads for the tiles in its range of its owner's city of the
	/// landmass; else it does a worker's job, waits or fortifies. Where it
	/// may not bombard, its target defaults to (0, 0) (the original leaves
	/// the target locals unset).
	pub fn ai_artillery_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut any = 0u8;
		let mut moving = 0u8;
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		let tiles = |gs: &GameState| {
			let side = scenario::unit_type(gs, gs.units[unit].r#type).bombard_range * 2 + 1;
			side * side
		};
		let mut tx = 0;
		let mut ty = 0;
		if cx.gs.units[unit].status & 4 == 0 || Unit::has_ability(cx.gs, unit, 2) {
			let mut best = 0;
			tx = -1;
			ty = -1;
			let mut n = 1;
			while n < tiles(cx.gs) {
				let (dx, dy) = neighbor_offset(n);
				n += 1;
				let (ux, uy) = xy(cx.gs, unit);
				let map = &cx.gs.scenario.map;
				let x = map.wrap_x(ux + dx);
				let y = map.wrap_y(dy + uy);
				if !inside(cx.gs, x, y) {
					continue;
				}
				let value = Unit::ai_artillery_value(cx, unit, x, y);
				if value > best {
					best = value;
					tx = x;
					ty = y;
				}
			}
		}
		let bombard_or_fortify = |cx: &mut Cx<'_>| {
			if !inside(cx.gs, tx, ty) {
				return fortify(cx, unit);
			}
			Unit::set_protected_unit(cx, unit, -1);
			Unit::bombard(cx, unit, tx, ty);
		};
		let (ux, uy) = xy(cx.gs, unit);
		if let Some(city) = city_at(cx.gs, ux, uy) {
			let artillery = count_units_in_stack(cx.gs, Some(unit), 2, 2, -1, -1);
			if artillery <= City::ai_min_artillery(cx.gs, city) as i32 {
				Unit::clear_protection(cx, unit);
				return bombard_or_fortify(cx);
			}
		}
		Unit::ai_check_protector_status(cx.gs, unit, &mut any, &mut moving);
		if moving == 0 {
			if any == 0 {
				let exposed = !Unit::has_ability(cx.gs, unit, 0x11);
				if enemy_near(cx.gs, unit, exposed) && take_order_at(cx, unit, Unit::FIND_SAFETY) {
					return;
				}
			}
			return bombard_or_fortify(cx);
		}
		if inside(cx.gs, tx, ty) {
			return bombard_or_fortify(cx);
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if direction == 0 {
			if Unit::ai_wait_for_protector_to_heal(cx, unit) {
				return;
			}
			direction = -1;
			let owner = cx.gs.units[unit].owner as usize;
			let home = find_city(
				cx.gs,
				landmass_entry(
					cx.gs.players[owner].target_city_by_landmass.as_deref(),
					land,
					-1,
				),
			);
			if let Some(home) = home {
				let mut length = 0;
				let mut nearest = 9999;
				let mut bx = -1;
				let mut by = -1;
				let (hx, hy) = city_xy(cx.gs, home);
				let mut n = 1;
				while n < tiles(cx.gs) {
					let (dx, dy) = neighbor_offset(n);
					n += 1;
					let map = &cx.gs.scenario.map;
					let x = map.wrap_x(hx + dx);
					let y = map.wrap_y(hy + dy);
					if !inside(cx.gs, x, y) || i32::from(landmass_at(cx.gs, x, y)) != land {
						continue;
					}
					if xy(cx.gs, unit) == (x, y) {
						return fortify(cx, unit);
					}
					if path(cx, unit, x, y, 0x201, Some(&mut length)) > 0 && length < nearest {
						nearest = length;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by) {
					direction = path(cx, unit, bx, by, 0x301, None);
				}
			}
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if Unit::ai_check_for_possible_terraforms(cx, unit) {
			return;
		}
		if !take_order_at(cx, unit, Unit::GO_TO_NEAREST_CITY) {
			fortify(cx, unit);
		}
	}

	/// The barbarians' move function: units without attack or defence, of
	/// no land or sea class, or that may not move again, fortify, as do a
	/// camp's last guards; a land unit attacks an enemy tile near it that it
	/// reaches in a turn where the odds are best (0x400), seeks a city or a
	/// colony, pillages, heals, or heads for the nearest enemy tile, doubled
	/// for one without a city (whose y the original takes from the x
	/// offset); a sea unit bombards or heads for the nearest enemy tile;
	/// else it patrols at random, a sea unit away from cities.
	pub fn ai_barbarian_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		let mut length = 0;
		if Unit::attack_strength(cx.gs, unit) == 0 || Unit::defence_strength(cx.gs, unit) == 0 {
			return fortify(cx, unit);
		}
		let kind = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		if kind != 0 && kind != 1 {
			return fortify(cx, unit);
		}
		if cx.gs.units[unit].status & 4 != 0 && !Unit::has_ability(cx.gs, unit, 2) {
			return fortify(cx, unit);
		}
		let near = |gs: &GameState, n: i32, y_from_dx: bool| {
			let (dx, dy) = neighbor_offset(n);
			let (ux, uy) = xy(gs, unit);
			let map = &gs.scenario.map;
			let x = map.wrap_x(ux + dx);
			// Original bug, kept for fidelity: the nearest-enemy search adds
			// the x offset to y as well, so it only ever scans the (+d, +d)
			// and (-d, -d) diagonal. Barbarians therefore attack an enemy on
			// that diagonal whatever the odds, and miss enemies elsewhere.
			let y = map.wrap_y((if y_from_dx { dx } else { dy }) + uy);
			(x & 0xffff, y & 0xffff)
		};
		let on_land = |gs: &GameState, x: i32, y: i32| {
			let map = &gs.scenario.map;
			x < map.width && y < map.height && i32::from(landmass_at(gs, x, y)) == land
		};
		let enemy_at = |gs: &GameState, x: i32, y: i32| {
			let owner = gs.units[unit].owner;
			let holder = holder_at(gs, x, y, owner, true);
			holder != -1 && gs.players[owner as usize].at_war[holder as usize] != 0
		};
		let go = |cx: &mut Cx<'_>, direction: i32, flag: u32| {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, flag as u8 != 0);
		};
		// The nearest enemy tile among the 168 around it, by the path's
		// length.
		let nearest_enemy = |cx: &mut Cx<'_>, length: &mut i32, doubling: bool| {
			let mut nearest = 9999;
			let mut bx = -1;
			let mut by = -1;
			for n in 1..0xa9 {
				let (x, y) = near(cx.gs, n, doubling);
				if !on_land(cx.gs, x, y)
					|| !enemy_at(cx.gs, x, y)
					|| path(cx, unit, x, y, 0x81, Some(length)) <= 0
				{
					continue;
				}
				if doubling && !cx.gs.tiles[tile_at(cx.gs, x, y)].has_city() {
					*length *= 2;
				}
				if *length < nearest {
					nearest = *length;
					bx = x;
					by = y;
				}
			}
			if inside(cx.gs, bx, by) {
				path(cx, unit, bx, by, 0x181, None)
			} else {
				-1
			}
		};

		if kind == 0 && cx.gs.tiles[tile_at(cx.gs, ux, uy)].has_barbarian_camp(0) {
			let basic = cx.gs.scenario.rules.basic_barbarian;
			let guards = if cx.gs.units[unit].r#type == basic {
				count_units_in_stack(cx.gs, Some(unit), 1, basic, -1, -1)
			} else {
				count_units_in_stack(cx.gs, Some(unit), 6, -1, 0, -1)
			};
			if guards == 1 {
				return fortify(cx, unit);
			}
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if direction == 0 && kind == 0 {
			for n in 1..0x19 {
				let (x, y) = near(cx.gs, n, false);
				if !on_land(cx.gs, x, y) || !enemy_at(cx.gs, x, y) {
					continue;
				}
				if BattleManager::attack_odds(cx, unit, x, y) != 0x400 {
					continue;
				}
				if path(cx, unit, x, y, 0x81, Some(&mut length)) <= 0 {
					continue;
				}
				let len = length;
				if len > 0 && path_turns(cx.gs, unit, len, "unit_ai_barbarian_move") > 1 {
					continue;
				}
				direction = if inside(cx.gs, x, y) {
					path(cx, unit, x, y, 0x181, None)
				} else {
					0
				};
				break;
			}
			if direction == 0 {
				direction = Unit::ai_react_to_empty_city(cx, unit, false, 1);
			}
			if direction == 0 {
				direction = Unit::ai_react_to_empty_colony(cx, unit, false, 2);
			}
			if direction == 0 {
				if pillage_here(cx, unit) {
					return;
				}
				if cx.gs.units[unit].damage > 0 && take_order_at(cx, unit, Unit::HEAL) {
					return;
				}
				direction = nearest_enemy(cx, &mut length, true);
			}
		} else if direction == 0 {
			if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_strength > 0
				&& !Unit::has_ability(cx.gs, unit, 3)
			{
				let mut best = 0;
				let mut bx = -1;
				let mut by = -1;
				let mut n = 1;
				loop {
					let side =
						scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_range * 2 + 1;
					if n >= side * side {
						break;
					}
					let (x, y) = near(cx.gs, n, false);
					n += 1;
					if x >= cx.gs.scenario.map.width || y >= cx.gs.scenario.map.height {
						continue;
					}
					let value = Unit::ai_artillery_value(cx, unit, x, y);
					if value > best {
						best = value;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by) {
					Unit::set_protected_unit(cx, unit, -1);
					Unit::bombard(cx, unit, bx, by);
					return;
				}
			}
			direction = nearest_enemy(cx, &mut length, false);
		}
		if direction > 0 {
			return go(cx, direction, 0);
		}

		let mut best = 0;
		let mut bx = -1;
		let mut by = -1;
		for n in 1..9 {
			let (x, y) = near(cx.gs, n, false);
			let unit_ref = &cx.gs.units[unit];
			if !on_land(cx.gs, x, y) || (x == unit_ref.previous_x && y == unit_ref.previous_y) {
				continue;
			}
			let mut score = cx.gs.game.random.draw(0x100) & 0xffff;
			if kind == 1 {
				nearest_city(cx.gs, x, y, -1, -1, -1, -1, None);
				score += cx.gs.nearest_city_steps * 16;
			}
			if score > best && path(cx, unit, x, y, 0x81, None) > 0 {
				best = score;
				bx = x;
				by = y;
			}
		}
		let gs = &mut *cx.gs;
		if inside(gs, bx, by)
			&& gs.game.ai_patrol != 0
			&& (gs.units[unit].id as u32 ^ !(gs.game.turn as u32)) & 1 != 0
		{
			direction = path(cx, unit, bx, by, 0x81, None);
			if direction > 0 {
				return go(cx, direction, 1);
			}
		}
		fortify(cx, unit);
	}

	/// The armies' move function (strategy bit 4): a captive taken home;
	/// one with room or that may not move again waits; it follows its path,
	/// else holds a city or flags' place short of guards, seeks a city,
	/// victory location or colony, heals when hurt, attacks the best target
	/// near it, heads for its owner's city of the landmass, heals, attacks
	/// the best enemy tile of the landmass, boards a transport; else it
	/// patrols or waits.
	pub fn ai_army_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		let mut far_length = 0;
		let mut near_length = 0;
		let lost_third =
			|gs: &GameState| checked_div(Unit::max_hit_points(gs, unit), 3, "Unit::ai_army_move");

		if handle_captured_flag(cx, unit) {
			return;
		}
		let room = |gs: &mut GameState| {
			let capacity = Unit::cargo_capacity(gs, unit);
			capacity - Unit::current_cargo(gs, unit)
		};
		if room(cx.gs) >= 0 && room(cx.gs) > 0 {
			return wait(cx, unit);
		}
		if cx.gs.units[unit].status & 4 != 0 && !Unit::has_ability(cx.gs, unit, 2) {
			return wait(cx, unit);
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		let mut search = |cx: &mut Cx<'_>| -> i32 {
			let (ux, uy) = xy(cx.gs, unit);
			let here = &cx.gs.tiles[tile_at(cx.gs, ux, uy)];
			if here.has_city() || (cx.gs.game.flags & 0x2000 != 0 && here.has_victory_location()) {
				let defenders = count_units_in_stack(cx.gs, Some(unit), 3, 1, -1, -1);
				let artillery = count_units_in_stack(cx.gs, Some(unit), 3, 4, -1, -1);
				let attackers = count_units_in_stack(cx.gs, Some(unit), 3, 0, -1, -1);
				if artillery + defenders * 2 + attackers <= 2 {
					fortify(cx, unit);
					return HAD_TURN;
				}
			}
			let d = Unit::ai_react_to_empty_city(cx, unit, false, 1);
			if d != 0 {
				return d;
			}
			if cx.gs.game.flags & 0x2000 != 0 {
				let d = Unit::ai_react_to_empty_victory_location(cx, unit, false, 1);
				if d != 0 {
					return d;
				}
			}
			let d = Unit::ai_react_to_empty_colony(cx, unit, false, 1);
			if d != 0 {
				return d;
			}
			if cx.gs.units[unit].damage > lost_third(cx.gs) && take_order_at(cx, unit, Unit::HEAL) {
				return HAD_TURN;
			}

			let d = attack_target(cx, unit, land, &mut near_length, "unit_ai_army_move");
			if d != 0 {
				return d;
			}
			if cx.gs.units[unit].damage >= lost_third(cx.gs) && take_order_at(cx, unit, Unit::HEAL)
			{
				return HAD_TURN;
			}
			let owner = cx.gs.units[unit].owner as usize;
			if let Some(home) = find_city(
				cx.gs,
				landmass_entry(
					cx.gs.players[owner].target_city_by_landmass.as_deref(),
					land,
					-1,
				),
			) {
				let (hx, hy) = city_xy(cx.gs, home);
				let d = path(cx, unit, hx, hy, 0x181, None);
				if d != 0 {
					return d;
				}
			}
			if cx.gs.units[unit].damage > 0 && take_order_at(cx, unit, Unit::HEAL) {
				return HAD_TURN;
			}

			let mut best = 0;
			let mut fewest = 9999;
			let mut bx = -1;
			let mut by = -1;
			for &(tile, TileCoords { x, y }) in landmass_tiles(cx.gs, land).iter() {
				let gs = &*cx.gs;
				let holder = holder_of(gs, &gs.tiles[tile], gs.units[unit].owner, true, true);
				if holder == -1 || holder == 0 {
					continue;
				}
				if !Unit::ai_attack_whom(cx.gs, unit, holder, true) {
					continue;
				}
				let mut value = BattleManager::attack_odds(cx, unit, x, y) / 64;
				let gs = &mut *cx.gs;
				if gs.tiles[tile].has_satellite() {
					value += 1;
				}
				let city = gs.tiles[tile].has_city();
				if city {
					value += 2;
				}
				if flag_place(gs, unit, x, y) {
					value += 2;
				} else if !city {
					value = unguarded(gs, unit, x, y, value);
				}
				if value <= 0
					|| value < best
					|| path(cx, unit, x, y, 0x81, Some(&mut far_length)) <= 0
				{
					continue;
				}
				if far_length < fewest {
					fewest = far_length;
					best = value;
					bx = x;
					by = y;
				}
			}
			if inside(cx.gs, bx, by) {
				let d = path(cx, unit, bx, by, 0x181, None);
				if d != 0 {
					return d;
				}
			}

			let (ux, uy) = xy(cx.gs, unit);
			if cx.gs.tiles[tile_at(cx.gs, ux, uy)].has_city()
				&& let Some(transport) = Unit::find_transport(cx.gs, unit, ux, uy)
			{
				board(cx, unit, transport);
				return HAD_TURN;
			}
			let mut carrier = None;
			fewest = 9999;
			let mut i = 0;
			while i <= cx.gs.city_list.last {
				let found = find_city(cx.gs, i);
				i += 1;
				let Some(city) = found else {
					continue;
				};
				let (cx0, cy0) = city_xy(cx.gs, city);
				if u32::from(cx.gs.cities[city].owner) != cx.gs.units[unit].owner as u32
					|| i32::from(landmass_at(cx.gs, cx0, cy0)) != land
				{
					continue;
				}
				let Some(transport) = Unit::find_transport(cx.gs, unit, cx0, cy0) else {
					continue;
				};
				let (tx, ty) = xy(cx.gs, transport);
				if path(cx, unit, tx, ty, 0x21, Some(&mut near_length)) <= 0 {
					continue;
				}
				let length = near_length;
				let turns = if length < 1 {
					0
				} else {
					path_turns(cx.gs, unit, length, "unit_ai_army_move")
				};
				if turns <= fewest {
					fewest = turns;
					carrier = Some(transport);
				}
			}
			if let Some(transport) = carrier {
				let (tx, ty) = xy(cx.gs, transport);
				return path(cx, unit, tx, ty, 0x121, None);
			}
			0
		};
		if direction == 0 {
			direction = search(cx);
			if direction == HAD_TURN {
				return;
			}
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if patrol(cx, unit, land) {
			return;
		}
		wait(cx, unit);
	}

	/// The defenders' move function (strategy bit 1): a captive taken home;
	/// one that may not move again waits; it follows its path, else it holds
	/// a place short of defenders (a victory location, a city its owner's
	/// frontier or the city's slot 0x28 keeps it in, a colony, an airfield,
	/// radar or a chokepoint), escorts a king, flag, leader, army or settler,
	/// moves to its best tile, boards an army or a transport, flies to its
	/// owner's city of an airport with the fewest defenders, boards a
	/// carrier, seeks a city, victory location, colony, airbase or radar
	/// tower to defend, escorts artillery, attacks the best target near it,
	/// heals, raids, pillages, heads for the nearest place short of
	/// defenders or an army, works, explores, escorts an attacker, heads for
	/// a tile to pillage or its owner's cities; else it waits.
	pub fn ai_defense_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		let mut near_length = 0;
		let mut dx = 0;
		let mut dy = 0;
		let mut length = 0;
		let owner = cx.gs.units[unit].owner;
		let flags = |gs: &GameState| gs.game.flags;
		let here = |gs: &GameState| {
			let (ux, uy) = xy(gs, unit);
			tile_at(gs, ux, uy)
		};
		let defenders_here =
			|gs: &mut GameState| count_units_in_stack(gs, Some(unit), 3, 1, -1, -1);
		let defenders_at =
			|gs: &mut GameState, x: i32, y: i32| count_units_at(gs, x, y, 3, 1, -1, -1);
		let escort = |cx: &mut Cx<'_>, s: i32, slower: bool, away: bool| {
			Unit::ai_protect_plan(cx, unit, s, slower, away, false)
		};
		// The player's own or no one's territory, or an enemy's.
		let not_rival = |gs: &mut GameState, t: u32| {
			t == 0
				|| t == gs.units[unit].owner as u32
				|| Unit::ai_attack_whom(gs, unit, t as i32, false)
		};
		let owner_flags = |gs: &GameState| {
			landmass_count(gs.players[owner as usize].landmass_flags.as_deref(), land)
		};

		if handle_captured_flag(cx, unit) {
			return;
		}
		if cx.gs.units[unit].status & 4 != 0 && !Unit::has_ability(cx.gs, unit, 2) {
			return wait(cx, unit);
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		let mut search = |cx: &mut Cx<'_>| -> i32 {
			if flags(cx.gs) & 0x2000 != 0
				&& cx.gs.tiles[here(cx.gs)].has_victory_location()
				&& defenders_here(cx.gs) <= 2
			{
				fortify(cx, unit);
				return HAD_TURN;
			}
			let (ux, uy) = xy(cx.gs, unit);
			if let Some(city) = city_at(cx.gs, ux, uy) {
				let city_data = &cx.gs.cities[city];
				let capital = city_data.id == cx.gs.players[city_data.owner as usize].capital;
				if owner_flags(cx.gs) & 1 == 0
					&& (!capital || cx.gs.players[cx.gs.units[unit].owner as usize].city_count <= 2)
				{
					if defenders_here(cx.gs) <= 1 {
						fortify(cx, unit);
						return HAD_TURN;
					}
				} else if City::ai_guard(cx.gs, city, cx.gs.units[unit].r#type) {
					fortify(cx, unit);
					return HAD_TURN;
				}
			}
			if flags(cx.gs) & 0x1800 != 0 && escort(cx, 0x13, false, false) {
				return HAD_TURN;
			}
			if flags(cx.gs) & 0x2_4000 != 0 && escort(cx, 0x12, false, false) {
				return HAD_TURN;
			}
			if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1]
				& UnitPrototype::TELEPAD_ACTION
				!= 0
				&& Unit::ai_seek_best_tile(cx, unit)
			{
				return HAD_TURN;
			}
			if escort(cx, 0xe, false, false)
				|| escort(cx, 4, true, false)
				|| escort(cx, 0xd, false, false)
			{
				return HAD_TURN;
			}
			let (ux, uy) = xy(cx.gs, unit);
			let city = city_at(cx.gs, ux, uy);
			if let Some(c) = city
				&& City::ai_guard(cx.gs, c, cx.gs.units[unit].r#type)
			{
				fortify(cx, unit);
				return HAD_TURN;
			}
			let h = here(cx.gs);
			if cx.gs.tiles[h].has_colony()
				&& defenders_here(cx.gs) <= 1
				&& cx.gs.tiles[h].connected_city[cx.gs.units[unit].owner as usize] != -1
			{
				fortify(cx, unit);
				return HAD_TURN;
			}
			if cx.gs.tiles[h].has_airfield(0) && defenders_here(cx.gs) <= 2 {
				fortify(cx, unit);
				return HAD_TURN;
			}
			if cx.gs.tiles[h].has_radar(0) && defenders_here(cx.gs) <= 1 {
				fortify(cx, unit);
				return HAD_TURN;
			}
			if cx.gs.tiles[h].is_chokepoint()
				&& not_rival(cx.gs, u32::from(cx.gs.tiles[h].territory()))
				&& defenders_here(cx.gs) <= 1
			{
				fortify(cx, unit);
				return HAD_TURN;
			}
			if Unit::ai_join_army(cx, unit) {
				return HAD_TURN;
			}
			if city.is_some() {
				let (ux, uy) = xy(cx.gs, unit);
				if let Some(transport) = Unit::find_transport(cx.gs, unit, ux, uy) {
					board(cx, unit, transport);
					return HAD_TURN;
				}
				if cx.gs.units[unit].damage > 0 {
					fortify(cx, unit);
					return HAD_TURN;
				}
				if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 4 != 0
					&& Unit::can_airlift(cx.gs, unit)
				{
					let mut fewest = 9999;
					let mut nearest_d = 9999;
					let mut bx = -1;
					let mut by = -1;
					for to in list_cities(cx.gs, unit, land) {
						if City::count_improvements_with_flag(cx.gs, to, 0x4_0000) <= 0 {
							continue;
						}
						let (tx, ty) = city_xy(cx.gs, to);
						if xy(cx.gs, unit) == (tx, ty) {
							bx = tx;
							by = ty;
							break;
						}
						let (ux, uy) = xy(cx.gs, unit);
						let d = cx.gs.scenario.map.distance(ux, uy, tx, ty);
						let n = count_units_at(cx.gs, tx, ty, 6, -1, 0, -1);
						if n < fewest || (n == fewest && d < nearest_d) {
							fewest = n;
							nearest_d = d;
							bx = tx;
							by = ty;
						}
					}
					if inside(cx.gs, bx, by) && xy(cx.gs, unit) != (bx, by) {
						Unit::set_protected_unit(cx, unit, -1);
						Unit::airlift(cx, unit, bx, by);
						return HAD_TURN;
					}
				}
				let (ux, uy) = xy(cx.gs, unit);
				if let Some(carrier) = Unit::ai_find_carrier(cx.gs, unit, ux, uy) {
					board(cx, unit, carrier);
					return HAD_TURN;
				}
			}
			let d = Unit::ai_react_to_empty_city(cx, unit, true, 3);
			if d != 0 {
				return d;
			}
			if flags(cx.gs) & 0x2000 != 0 {
				let d = Unit::ai_react_to_empty_victory_location(cx, unit, true, 3);
				if d != 0 {
					return d;
				}
			}
			let d = Unit::ai_react_to_empty_colony(cx, unit, true, 3);
			if d != 0 {
				return d;
			}
			let d = Unit::ai_react_to_empty_airbase(cx, unit, 3);
			if d != 0 {
				return d;
			}
			let d = Unit::ai_react_to_empty_radar_tower(cx, unit, 3);
			if d != 0 {
				return d;
			}
			if escort(cx, 2, false, true) {
				return HAD_TURN;
			}
			let d = attack_target(cx, unit, land, &mut near_length, "unit_ai_defense_move");
			if d != 0 {
				return d;
			}
			if cx.gs.units[unit].damage > 0 && take_order_at(cx, unit, Unit::HEAL) {
				return HAD_TURN;
			}
			if owner_flags(cx.gs) & 2 != 0
				&& Leader::ai_num_units_with_orders_on_continent(cx.gs, owner, 0x1e, land) < 2
				&& take_order_at(cx, unit, Unit::PILLAGE_GOODS)
			{
				return HAD_TURN;
			}
			if pillage_here(cx, unit) {
				return HAD_TURN;
			}
			{
				let mut best = 0;
				let mut bx = -1;
				let mut by = -1;
				for n in 1..9 {
					(dx, dy) = neighbor_offset(n);
					let (ux, uy) = xy(cx.gs, unit);
					let map = &cx.gs.scenario.map;
					let x = map.wrap_x(ux + dx) & 0xffff;
					let y = map.wrap_y(dy + uy) & 0xffff;
					if x >= map.width
						|| y >= map.height
						|| i32::from(landmass_at(cx.gs, x, y)) != land
					{
						continue;
					}
					let worth = Unit::ai_pillage_value(cx.gs, unit, x, y);
					if worth == 0 {
						continue;
					}
					let value = worth + (cx.gs.game.random.draw(0x80) & 0xffff);
					if value > best && path(cx, unit, x, y, 1, None) > 0 {
						best = value;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by) {
					let d = path(cx, unit, bx, by, 0x101, None);
					if d != 0 {
						return d;
					}
				}
			}
			if flags(cx.gs) & 0x2000 != 0 {
				let mut nearest = Nearest::new(true);
				let goals = building_goals(cx.gs, &cx.gs.victory_location_list);
				for (_, x, y) in goals {
					if i32::from(landmass_at(cx.gs, x, y)) != land {
						continue;
					}
					let holder = holder_at(cx.gs, x, y, cx.gs.units[unit].owner, true);
					if !(holder == -1
						|| (holder == cx.gs.units[unit].owner && defenders_at(cx.gs, x, y) <= 1))
					{
						continue;
					}
					if !nearest.visit(cx, unit, x, y, &mut length) {
						break;
					}
				}
				let d = nearest.end(cx, unit);
				if d != 0 {
					return d;
				}
			}
			{
				let mut nearest = Nearest::new(true);
				let mut i = 0;
				while i <= cx.gs.city_list.last {
					let found = find_city(cx.gs, i);
					i += 1;
					let Some(to) = found else {
						continue;
					};
					let (tx, ty) = city_xy(cx.gs, to);
					if u32::from(cx.gs.cities[to].owner) != cx.gs.units[unit].owner as u32
						|| i32::from(landmass_at(cx.gs, tx, ty)) != land
					{
						continue;
					}
					let defenders = defenders_at(cx.gs, tx, ty);
					if defenders >= City::ai_min_defenders(cx.gs, to) {
						continue;
					}
					if !nearest.visit(cx, unit, tx, ty, &mut length) {
						break;
					}
				}
				let d = nearest.end(cx, unit);
				if d != 0 {
					return d;
				}
			}
			{
				let d = toward_army(cx, unit, land, &mut length);
				if d != 0 {
					return d;
				}
			}
			let colony_open = |gs: &mut GameState, x: i32, y: i32| {
				defenders_at(gs, x, y) == 0
					&& gs.tiles[tile_at(gs, x, y)].connected_city[gs.units[unit].owner as usize]
						!= -1
			};
			let airbase_open = |gs: &mut GameState, x: i32, y: i32| defenders_at(gs, x, y) < 2;
			let radar_open = |gs: &mut GameState, x: i32, y: i32| defenders_at(gs, x, y) == 0;
			type BuildingList = fn(&GameState) -> &TrashArray<MapBuildingRef>;
			type OpenSite<'a> = &'a dyn Fn(&mut GameState, i32, i32) -> bool;
			let lists: [(BuildingList, OpenSite<'_>); 3] = [
				(|gs| &gs.colony_list, &colony_open),
				(|gs| &gs.airbase_list, &airbase_open),
				(|gs| &gs.radar_tower_list, &radar_open),
			];
			for (list, wanted) in lists {
				let mut nearest = Nearest::new(false);
				let goals = building_goals(cx.gs, list(cx.gs));
				for (b, x, y) in goals {
					if u32::from(cx.gs.map_buildings[b].owner()) != cx.gs.units[unit].owner as u32 {
						continue;
					}
					if i32::from(landmass_at(cx.gs, x, y)) != land || !wanted(cx.gs, x, y) {
						continue;
					}
					if !nearest.visit(cx, unit, x, y, &mut length) {
						break;
					}
				}
				let d = nearest.end(cx, unit);
				if d != 0 {
					return d;
				}
			}
			{
				let mut fewest = 9999;
				let mut bx = -1;
				let mut by = -1;
				for &(tile, TileCoords { x, y }) in landmass_tiles(cx.gs, land).iter() {
					let tile_data = &cx.gs.tiles[tile];
					if !tile_data.is_chokepoint()
						|| !not_rival(cx.gs, u32::from(tile_data.territory()))
					{
						continue;
					}
					let owner = cx.gs.units[unit].owner;
					if count_units_at(cx.gs, x, y, 3, 1, owner, -1) != 0 {
						continue;
					}
					if path(cx, unit, x, y, 1, Some(&mut length)) > 0 && length < fewest {
						fewest = length;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by) {
					let d = path(cx, unit, bx, by, 0x101, None);
					if d != 0 {
						return d;
					}
				}
			}
			if Unit::ai_check_for_possible_terraforms(cx, unit) {
				return HAD_TURN;
			}
			let leader = &cx.gs.players[owner as usize];
			if owner_flags(cx.gs) & 3 == 0
				&& landmass_count(leader.exploration_flags.as_deref(), land) == 0
			{
				let exploring =
					Leader::ai_num_units_with_orders_on_continent(cx.gs, owner, 0x1a, land);
				let wars = Leader::num_civs_at_war_with(cx.gs, owner, true);
				if exploring < 2 - i32::from(wars != 0) && take_order_at(cx, unit, Unit::EXPLORE) {
					return HAD_TURN;
				}
			}
			if escort(cx, 0, true, false) {
				return HAD_TURN;
			}
			{
				let mut fewest = 9999;
				let mut bx = -1;
				let mut by = -1;
				for &(_, TileCoords { x, y }) in landmass_tiles(cx.gs, land).iter() {
					if Unit::ai_pillage_value(cx.gs, unit, x, y) <= 0 {
						continue;
					}
					if path(cx, unit, x, y, 1, Some(&mut length)) > 0 && length < fewest {
						fewest = length;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by) {
					let d = path(cx, unit, bx, by, 0x101, None);
					if d != 0 {
						return d;
					}
				}
			}
			{
				let mut nearest = Nearest::new(true);
				for to in list_cities(cx.gs, unit, land) {
					let (tx, ty) = city_xy(cx.gs, to);
					if xy(cx.gs, unit) != (tx, ty)
						&& count_units_at(cx.gs, tx, ty, 6, -1, 0, -1) >= 8
					{
						continue;
					}
					if !nearest.visit(cx, unit, tx, ty, &mut length) {
						break;
					}
				}
				let d = nearest.end(cx, unit);
				if d != 0 {
					return d;
				}
			}
			if Unit::ai_check_for_possible_terraforms(cx, unit) {
				return HAD_TURN;
			}
			0
		};
		if direction == 0 {
			direction = search(cx);
			if direction == HAD_TURN {
				return;
			}
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		wait(cx, unit);
	}

	/// The attackers' move function (strategy bit 0): a captive taken home;
	/// one that may not move again waits; it follows its path, else it holds
	/// a place short of guards, escorts a king, flag, leader or settler,
	/// boards an army, teleports, boards a transport or flies to its owner's
	/// city nearest the landmass's hub, boards a carrier, airdrops, seeks a
	/// city, victory location, colony, airbase or radar tower, attacks the
	/// best target near it, heals, waits for its protectors, boards an army,
	/// gathers at its owner's city of the landmass where the others there
	/// come later, pillages, raids, boards a transport, moves to its best
	/// tile, escorts a settler, works, explores, attacks the best enemy tile
	/// of the landmass or boards any transport; else it patrols, works or
	/// waits.
	pub fn ai_offense_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut tx = 0;
		let mut ty = 0;
		let (ux, uy) = xy(cx.gs, unit);
		let land = i32::from(landmass_at(cx.gs, ux, uy));
		let mut far_length = 0;
		let mut length = 0;
		let mut dx = 0;
		let mut dy = 0;
		let owner = cx.gs.units[unit].owner;
		let flags = |gs: &GameState| gs.game.flags;
		let here = |gs: &GameState| {
			let (ux, uy) = xy(gs, unit);
			tile_at(gs, ux, uy)
		};
		let at_unit =
			|gs: &mut GameState, kind: i32| count_units_in_stack(gs, Some(unit), 3, kind, -1, -1);
		// Its tile's defenders and attackers, counted in that order.
		let guards = |gs: &mut GameState| {
			let defenders = at_unit(gs, 1);
			defenders + at_unit(gs, 0)
		};
		let escort =
			|cx: &mut Cx<'_>, s: i32| Unit::ai_protect_plan(cx, unit, s, false, false, false);
		let owner_flags = |gs: &GameState| {
			landmass_count(gs.players[owner as usize].landmass_flags.as_deref(), land)
		};

		if handle_captured_flag(cx, unit) {
			return;
		}
		if cx.gs.units[unit].status & 4 != 0 && !Unit::has_ability(cx.gs, unit, 2) {
			return wait(cx, unit);
		}
		let mut direction = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if direction > 0 {
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		let mut search = |cx: &mut Cx<'_>| -> i32 {
			let h = here(cx.gs);
			if cx.gs.tiles[h].has_city()
				|| (flags(cx.gs) & 0x2000 != 0 && cx.gs.tiles[h].has_victory_location())
			{
				let defenders = at_unit(cx.gs, 1);
				let artillery = at_unit(cx.gs, 4);
				let attackers = at_unit(cx.gs, 0);
				if artillery + defenders * 2 + attackers <= 2 {
					fortify(cx, unit);
					return HAD_TURN;
				}
			}
			if flags(cx.gs) & 0x1800 != 0 && escort(cx, 0x13) {
				return HAD_TURN;
			}
			if flags(cx.gs) & 0x2_4000 != 0 && escort(cx, 0x12) {
				return HAD_TURN;
			}
			if escort(cx, 0xe) {
				return HAD_TURN;
			}
			if landmass_count(
				cx.gs.players[owner as usize].cities_on_landmass.as_deref(),
				land,
			) == 0
				&& escort(cx, 0xd)
			{
				return HAD_TURN;
			}
			let h = here(cx.gs);
			if cx.gs.tiles[h].has_colony()
				&& guards(cx.gs) <= 1
				&& cx.gs.tiles[h].connected_city[cx.gs.units[unit].owner as usize] != -1
			{
				fortify(cx, unit);
				return HAD_TURN;
			}
			if cx.gs.tiles[h].has_airfield(0) && guards(cx.gs) <= 2 {
				fortify(cx, unit);
				return HAD_TURN;
			}
			if cx.gs.tiles[h].has_radar(0) && guards(cx.gs) <= 1 {
				fortify(cx, unit);
				return HAD_TURN;
			}
			if Unit::ai_join_army(cx, unit) {
				return HAD_TURN;
			}
			if Unit::can_teleport_at_all(cx.gs, unit)
				&& Unit::can_find_telepad(cx, unit, &mut tx, &mut ty)
				&& inside(cx.gs, tx, ty)
				&& let Some(telepad) = Unit::telepad_available(cx, unit, tx, ty, false)
			{
				Unit::teleport_to_telepad(cx, unit, telepad, tx, ty);
				let used = cx.gs.units[unit].moves_used;
				let left = clamp_int(Unit::max_move_points(cx.gs, unit) - used, 0, 9999);
				if left <= 0 {
					return HAD_TURN;
				}
			}
			if cx.gs.tiles[here(cx.gs)].has_city() {
				let (ux, uy) = xy(cx.gs, unit);
				if let Some(transport) = Unit::find_transport(cx.gs, unit, ux, uy) {
					board(cx, unit, transport);
					return HAD_TURN;
				}
				if cx.gs.units[unit].damage > 0 {
					fortify(cx, unit);
					return HAD_TURN;
				}
				if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 4 != 0
					&& Unit::can_airlift(cx.gs, unit)
				{
					let mut nearest = 9999;
					let mut bx = -1;
					let mut by = -1;
					let mut i = 0;
					while i <= cx.gs.city_list.last {
						let found = find_city(cx.gs, i);
						i += 1;
						let Some(from) = found else {
							continue;
						};
						if u32::from(cx.gs.cities[from].owner) != cx.gs.units[unit].owner as u32 {
							continue;
						}
						if City::count_improvements_with_flag(cx.gs, from, 0x4_0000) <= 0 {
							continue;
						}
						let gs = &mut *cx.gs;
						let (fx, fy) = city_xy(gs, from);
						let its = i32::from(landmass_at(gs, fx, fy));
						let Some(hub) = find_city(
							gs,
							landmass_entry(
								gs.players[owner as usize]
									.target_city_by_landmass
									.as_deref(),
								its,
								-1,
							),
						) else {
							continue;
						};
						let (hx, hy) = city_xy(gs, hub);
						let map = &gs.scenario.map;
						let ydist = map.distance_y(fy, hy);
						let xdist = map.distance_x(fx, hx);
						let mut d = (xdist + ydist) / 2;
						if tiles_of(gs, its) < 0x15 {
							d *= 2;
						}
						if d < nearest {
							nearest = d;
							bx = fx;
							by = fy;
						}
					}
					if inside(cx.gs, bx, by) && xy(cx.gs, unit) != (bx, by) {
						Unit::set_protected_unit(cx, unit, -1);
						Unit::airlift(cx, unit, bx, by);
						return HAD_TURN;
					}
				}
				let (ux, uy) = xy(cx.gs, unit);
				if let Some(carrier) = Unit::ai_find_carrier(cx.gs, unit, ux, uy) {
					board(cx, unit, carrier);
					return HAD_TURN;
				}
			}
			if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 0x20 != 0
				&& Unit::can_airdrop(cx.gs, unit)
			{
				let mut best = 0;
				let mut bx = -1;
				let mut by = -1;
				let mut n = 1;
				loop {
					let side =
						scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).operational_range * 2
							+ 1;
					if n >= side * side {
						break;
					}
					let (x, y) = around(cx.gs, unit, n);
					n += 1;
					if x >= cx.gs.scenario.map.width || y >= cx.gs.scenario.map.height {
						continue;
					}
					let value = Unit::ai_airdrop_value(cx.gs, unit, x, y);
					if value > best {
						best = value;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by) {
					Unit::set_protected_unit(cx, unit, -1);
					Unit::airdrop(cx, unit, bx, by);
					return HAD_TURN;
				}
			}
			let d = Unit::ai_react_to_empty_city(cx, unit, true, 1);
			if d != 0 {
				return d;
			}
			if flags(cx.gs) & 0x2000 != 0 {
				let d = Unit::ai_react_to_empty_victory_location(cx, unit, true, 1);
				if d != 0 {
					return d;
				}
			}
			let d = Unit::ai_react_to_empty_colony(cx, unit, true, 1);
			if d != 0 {
				return d;
			}
			let d = Unit::ai_react_to_empty_airbase(cx, unit, 1);
			if d != 0 {
				return d;
			}
			let d = Unit::ai_react_to_empty_radar_tower(cx, unit, 1);
			if d != 0 {
				return d;
			}
			if Leader::num_known_civs(cx.gs, owner) == 0 && escort(cx, 0xd) {
				return HAD_TURN;
			}

			{
				let mut best = 0;
				let mut fewest = 9999;
				let mut bx = -1;
				let mut by = -1;
				for n in 1..=0x121 {
					(dx, dy) = neighbor_offset(n);
					let gs = &mut *cx.gs;
					let (ux, uy) = xy(gs, unit);
					let map = &gs.scenario.map;
					let x = map.wrap_x(ux + dx) & 0xffff;
					let y = map.wrap_y(dy + uy) & 0xffff;
					if x >= map.width || y >= map.height || i32::from(landmass_at(gs, x, y)) != land
					{
						continue;
					}
					let holder = holder_at(gs, x, y, gs.units[unit].owner, true);
					if holder == -1 {
						continue;
					}
					if !Unit::ai_attack_whom(gs, unit, holder, dword_at(gs, x, y) as u8 != 0) {
						continue;
					}
					let mut value = BattleManager::attack_odds(cx, unit, x, y);
					let gs = &mut *cx.gs;
					if gs.tiles[tile_at(gs, x, y)].has_satellite() {
						value += 0x40;
					}
					let city = gs.tiles[tile_at(gs, x, y)].has_city();
					if city {
						value += 0x80;
					}
					if value < aggression(gs, unit) * 8 + 0x100 {
						continue;
					}
					if flag_place(gs, unit, x, y) {
						value += 0x100;
					} else if !city {
						value = unguarded(gs, unit, x, y, value);
					}
					if value <= best || path(cx, unit, x, y, 0x81, Some(&mut length)) <= 0 {
						continue;
					}
					let turns = path_turns(cx.gs, unit, length, "unit_ai_offense_move");
					if turns > 1 && !Civ3World::on_or_adjacent_to_territory(cx.gs, x, y, owner) {
						continue;
					}
					if turns <= fewest {
						fewest = turns;
						best = value;
						bx = x;
						by = y;
					}
				}
				if inside(cx.gs, bx, by)
					&& (!cx.gs.tiles[tile_at(cx.gs, bx, by)]
						.is_offensive_target(cx.gs, cx.gs.units[unit].owner)
						|| best >= aggression(cx.gs, unit) * 8 + 0x200)
				{
					let d = path(cx, unit, bx, by, 0x181, None);
					if d != 0 {
						return d;
					}
				}
			}
			if cx.gs.units[unit].damage > 0 && take_order_at(cx, unit, Unit::HEAL) {
				return HAD_TURN;
			}
			if Unit::ai_wait_for_protector_to_heal(cx, unit) {
				return HAD_TURN;
			}
			{
				let d = toward_army(cx, unit, land, &mut far_length);
				if d != 0 {
					return d;
				}
			}
			let hub = find_city(
				cx.gs,
				landmass_entry(
					cx.gs.players[owner as usize]
						.target_city_by_landmass
						.as_deref(),
					land,
					-1,
				),
			);
			if let Some(hub) = hub {
				let (hx, hy) = city_xy(cx.gs, hub);
				if path(cx, unit, hx, hy, 0x81, Some(&mut length)) > 0 {
					let turns = path_turns(cx.gs, unit, length, "unit_ai_offense_move");
					if !should_gather(cx, unit, land, hx, hy, turns) {
						if pillage_here(cx, unit) {
							return HAD_TURN;
						}
						fortify(cx, unit);
						return HAD_TURN;
					}
					let d = path(cx, unit, hx, hy, 0x181, None);
					if d != 0 {
						return d;
					}
				}
			}
			if pillage_here(cx, unit) {
				return HAD_TURN;
			}
			if owner_flags(cx.gs) & 2 != 0
				&& Leader::ai_num_units_with_orders_on_continent(cx.gs, owner, 0x1e, land) == 0
				&& take_order_at(cx, unit, Unit::PILLAGE_GOODS)
			{
				return HAD_TURN;
			}
			let d = transport_from_cities(cx, unit, land, 4, &mut length, "unit_ai_offense_move");
			if d != 0 {
				return d;
			}
			if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1]
				& UnitPrototype::TELEPAD_ACTION
				!= 0
				&& Unit::ai_seek_best_tile(cx, unit)
			{
				return HAD_TURN;
			}
			if escort(cx, 0xd) {
				return HAD_TURN;
			}
			if Unit::ai_check_for_possible_terraforms(cx, unit) {
				return HAD_TURN;
			}
			let leader = &cx.gs.players[owner as usize];
			if owner_flags(cx.gs) & 3 == 0
				&& landmass_count(leader.exploration_flags.as_deref(), land) == 0
			{
				let exploring =
					Leader::ai_num_units_with_orders_on_continent(cx.gs, owner, 0x1a, land);
				let wars = Leader::num_civs_at_war_with(cx.gs, owner, true);
				if exploring < 2 - i32::from(wars != 0) && take_order_at(cx, unit, Unit::EXPLORE) {
					return HAD_TURN;
				}
			}
			{
				let mut best = 0;
				let mut fewest = 9999;
				let mut bx = -1;
				let mut by = -1;
				let mut target = -1;
				for &(tile, TileCoords { x, y }) in landmass_tiles(cx.gs, land).iter() {
					let gs = &*cx.gs;
					let holder = holder_of(gs, &gs.tiles[tile], gs.units[unit].owner, true, true);
					if holder == -1 || (holder == 0 && owner_flags(gs) & 2 != 0) {
						continue;
					}
					if !Unit::ai_attack_whom(cx.gs, unit, holder, true) {
						continue;
					}
					let mut value = BattleManager::attack_odds(cx, unit, x, y) / 64;
					let gs = &mut *cx.gs;
					if gs.tiles[tile].has_satellite() {
						value += 1;
					}
					let city = gs.tiles[tile].has_city();
					if city {
						value += 2;
					}
					if flag_place(gs, unit, x, y) {
						value += 2;
					} else if !city {
						if holder == 0 {
							value /= 2;
						}
						value = unguarded(gs, unit, x, y, value);
					}
					if value <= 0
						|| value < best
						|| path(
							cx,
							unit,
							x,
							y,
							if holder != 0 { 0x81 } else { 0xa1 },
							Some(&mut far_length),
						) <= 0
					{
						continue;
					}
					if far_length < fewest {
						fewest = far_length;
						best = value;
						bx = x;
						by = y;
						target = holder;
					}
				}
				if inside(cx.gs, bx, by) {
					let d = path(
						cx,
						unit,
						bx,
						by,
						if target != 0 { 0x181 } else { 0x1a1 },
						None,
					);
					if d != 0 {
						return d;
					}
				}
			}
			transport_from_cities(
				cx,
				unit,
				land,
				i32::MAX,
				&mut length,
				"unit_ai_offense_move",
			)
		};
		if direction == 0 {
			direction = search(cx);
			if direction == HAD_TURN {
				return;
			}
		}
		if direction > 0 {
			Unit::set_protected_unit(cx, unit, -1);
			Unit::ai_move_unit(cx, unit, direction, false);
			return;
		}
		if patrol(cx, unit, land) {
			return;
		}
		let left = Unit::max_move_points(cx.gs, unit) - cx.gs.units[unit].moves_used;
		if left >= 0
			&& (left > 9999 || left > 0)
			&& Unit::ai_check_for_possible_terraforms(cx, unit)
		{
			return;
		}
		wait(cx, unit);
	}

	/// The unit lets go of its protected unit and takes the state: whether it had
	/// its turn.
	pub fn take_order(cx: &mut Cx<'_>, unit: UnitRef, orders: i32) -> bool {
		take_order_at(cx, unit, orders)
	}

	/// Nearest undefended friendly airbase / radar tower on the landmass
	/// within `turns` (first-step direction or 0).
	pub fn ai_react_to_empty_airbase(cx: &mut Cx<'_>, unit: UnitRef, turns: i32) -> i32 {
		seek_building(cx, unit, false, turns, "unit_ai_react_to_empty_airbase")
	}

	pub fn ai_react_to_empty_radar_tower(cx: &mut Cx<'_>, unit: UnitRef, turns: i32) -> i32 {
		seek_building(cx, unit, true, turns, "unit_ai_react_to_empty_radar_tower")
	}

	/// `UnitAI::AI_boardAirTransport` finds the fullest friendly, undamaged carrier at (x, y), which can
	/// load the unit. The walk of the tile's units keeps its next in y's
	/// argument slot.
	pub fn ai_find_carrier(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> Option<UnitRef> {
		let mut y_slot_storage = y;
		if !gs.scenario.map.in_bounds(x, y) {
			return None;
		}
		let mut walk = Stack {
			next: &mut y_slot_storage,
		};
		let slot = walk.first(gs, tile_at(gs, x, y));
		if slot == -1 {
			return None;
		}
		most_carrying(gs, &mut walk, slot, &|gs, v| {
			let carrier = &gs.units[v];
			carrier.owner == gs.units[unit].owner
				&& strategy(gs, carrier.r#type, 9)
				&& carrier.damage == 0
				&& Unit::can_carry(gs, v, unit)
		})
	}

	/// The fullest army on its tile that takes it aboard, which it boards,
	/// letting go of its protected unit first.
	pub fn ai_join_army(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let mut walk_storage = 0;
		let mut walk = Stack {
			next: &mut walk_storage,
		};
		let (ux, uy) = xy(cx.gs, unit);
		let slot = if cx.gs.scenario.map.in_bounds(ux, uy) {
			walk.first(cx.gs, tile_at(cx.gs, ux, uy))
		} else {
			-1
		};
		if slot == -1 {
			return false;
		}
		let army = most_carrying(cx.gs, &mut walk, slot, &|gs, v| {
			Unit::has_ability(gs, v, UnitPrototype::ARMY as i32)
				&& Unit::can_carry(gs, v, unit)
				&& Unit::ai_is_recruiting(gs, v, unit)
		});
		let Some(army) = army else {
			return false;
		};
		Unit::set_protected_unit(cx, unit, -1);
		Unit::board_transport(cx, unit, army);
		true
	}

	/// Fortifying to wait for ready escorts: one with no moves left
	/// (clamped to 0 to 9999) or elsewhere keeps it waiting, fortified; so
	/// does none for one of ability 0x1e. The original asks a ready one's
	/// moves and place again before it counts it.
	pub fn ai_wait_for_protector(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let mut walk = 0;
		let mut any = false;
		let mut id = cx.gs.units[unit].next_protector(&mut walk, true);
		while id != -1 {
			if let Some(e) = find_unit(cx.gs, id) {
				if Unit::moves_left(cx.gs, e) == 0 || xy(cx.gs, unit) != xy(cx.gs, e) {
					return fortify_at(cx, unit);
				}
				if Unit::moves_left(cx.gs, e) > 0 && xy(cx.gs, unit) == xy(cx.gs, e) {
					any = true;
				}
			}
			id = cx.gs.units[unit].next_protector(&mut walk, false);
		}
		if any || !Unit::has_ability(cx.gs, unit, 0x1e) {
			return false;
		}
		fortify_at(cx, unit)
	}

	/// Its protectors on its tile: those wounded that can heal there, which
	/// it waits for where they are at least as many as the unhurt, by
	/// pillaging the tile where its type may and it pays, else fortified.
	pub fn ai_wait_for_protector_to_heal(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let mut walk = 0;
		let mut unhurt = 0;
		let mut healing = 0;
		let mut id = cx.gs.units[unit].next_protector(&mut walk, true);
		while id != -1 {
			if let Some(e) = find_unit(cx.gs, id)
				&& xy(cx.gs, e) == xy(cx.gs, unit)
			{
				let (ex, ey) = xy(cx.gs, e);
				if cx.gs.units[e].damage <= 0 {
					unhurt += 1;
				} else if Unit::can_heal_at(cx.gs, e, ex, ey) {
					healing += 1;
				}
			}
			id = cx.gs.units[unit].next_protector(&mut walk, false);
		}
		if healing == 0 || healing < unhurt {
			return false;
		}
		let (ux, uy) = xy(cx.gs, unit);
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions
			[UnitPrototype::SPECIAL_ACTIONS as usize]
			& PILLAGE_ACTION
			!= 0
			&& Unit::can_pillage(cx.gs, unit, ux, uy)
			&& Unit::ai_pillage_value(cx.gs, unit, ux, uy) > 0
		{
			Unit::set_protected_unit(cx, unit, -1);
			Unit::attack_tile(cx, unit, ux, uy, false);
			return true;
		}
		fortify_at(cx, unit)
	}

	/// The tile within 4 that its AI values most (slot 0x30), above its own
	/// tile's and 0, which a path reaches: its go-to there (state 0x10).
	pub fn ai_seek_best_tile(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let mut length = 0;
		let (ux, uy) = xy(cx.gs, unit);
		let mut best = Unit::ai_telepad_value(cx.gs, unit, ux, uy);
		let mut bx = ux;
		let mut by = uy;
		for n in 1..0x51 {
			let (dx, dy) = neighbor_offset(n);
			let (ux, uy) = xy(cx.gs, unit);
			let map = &cx.gs.scenario.map;
			let wraps = map.wrap_flags;
			let x = wrap_coord(dx + ux, map.width, wraps & Civ3World::WRAPS_X != 0);
			let y = wrap_coord(uy + dy, map.height, wraps & Civ3World::WRAPS_Y != 0);
			if !map.in_bounds(x, y) {
				continue;
			}
			if path(cx, unit, x, y, 1, Some(&mut length)) <= 0 {
				continue;
			}
			let v = Unit::ai_telepad_value(cx.gs, unit, x, y);
			if v > best {
				bx = x;
				by = y;
				best = v;
			}
		}
		if best <= 0 || xy(cx.gs, unit) == (bx, by) {
			return false;
		}
		Unit::set_protected_unit(cx, unit, -1);
		Unit::set_orders(cx, unit, GOING_TO);
		cx.gs.units[unit].goto_x = bx;
		cx.gs.units[unit].goto_y = by;
		true
	}

	/// A great leader (ability 0x13) may form an army in a city: a military
	/// one, or one of no kind, where its owner has enough cities for one
	/// more army.
	pub fn ai_can_form_army(gs: &mut GameState, unit: UnitRef) -> bool {
		let leader = UnitPrototype::GREAT_LEADER as i32;
		let kind = gs.units[unit].leader_kind;
		let kindless = Unit::has_ability(gs, unit, leader)
			&& kind & (Unit::MILITARY_LEADER | Unit::SCIENTIFIC_LEADER) == 0;
		if !kindless && !(Unit::has_ability(gs, unit, leader) && kind & Unit::MILITARY_LEADER != 0)
		{
			return false;
		}
		let (x, y) = xy(gs, unit);
		if !gs.tiles[tile_at(gs, x, y)].has_city() {
			return false;
		}
		let owner = &gs.players[gs.units[unit].owner as usize];
		(i32::from(owner.army_count) + 1) * gs.scenario.rules.cities_per_army <= owner.city_count
	}

	/// A scientific leader (of ability 0x13, its own type's or its army's)
	/// in a city, where its owner is in no scientific age.
	pub fn ai_can_start_science_age(gs: &mut GameState, unit: UnitRef) -> bool {
		let (x, y) = xy(gs, unit);
		if city_at(gs, x, y).is_none() {
			return false;
		}
		let army = Unit::army_type(gs, unit);
		let leads = |gs: &GameState, t: i32| {
			scenario::unit_type(gs, t).has_ability(UnitPrototype::GREAT_LEADER as i32)
		};
		let r#type = gs.units[unit].r#type;
		let leader = if army != -1 {
			leads(gs, r#type) || leads(gs, army)
		} else {
			leads(gs, r#type)
		};
		if !leader || gs.units[unit].leader_kind & Unit::SCIENTIFIC_LEADER == 0 {
			return false;
		}
		let owner = gs.units[unit].owner;
		!Leader::is_age_of_science_active(gs, owner)
	}

	/// The units it carries, on its tile, given no orders.
	pub fn wake_cargo(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut walk_storage = 0;
		let mut walk = Stack {
			next: &mut walk_storage,
		};
		let (ux, uy) = xy(cx.gs, unit);
		if !cx.gs.scenario.map.in_bounds(ux, uy) {
			return;
		}
		let id = cx.gs.units[unit].id;
		let mut slot = walk.first(cx.gs, tile_at(cx.gs, ux, uy));
		while slot != -1 {
			if let Some(other_unit) = find_unit(cx.gs, slot)
				&& cx.gs.units[other_unit].container == id
			{
				Unit::set_orders(cx, other_unit, Unit::NO_ORDERS);
			}
			slot = walk.after(cx.gs);
		}
	}
}

#[cfg(test)]
mod tests {
	use civ3_engine::state::EngineState;

	use super::*;

	#[test]
	fn order_indexes_follow_new_units_and_reused_slots() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		gs.scenario.unit_types_resize(2);
		let types = gs.scenario.unit_types.as_mut().unwrap();
		types[0].unit_class = UnitPrototype::LAND;
		types[1].unit_class = UnitPrototype::AIR;
		gs.order_index = Some(OrderIndex::default());
		let put = |gs: &mut GameState, id, owner, r#type| {
			let unit = gs.units.insert(Unit::default());
			gs.units[unit].id = id;
			gs.units[unit].owner = owner;
			gs.units[unit].r#type = r#type;
			gs.unit_list.put(&mut gs.deferred_deletions, id, unit);
			gs.unit_list_changed(owner);
			unit
		};
		let last = put(&mut gs, 4, 1, 0);
		assert_eq!(&*gs.units_in_order(1), &[last]);
		assert!(gs.aircraft().is_empty());
		let plane = put(&mut gs, 2, 2, 1);
		let first = put(&mut gs, 1, 1, 1);
		assert_eq!(&*gs.units_in_order(1), &[first, last]);
		assert_eq!(&*gs.aircraft(), &[first, plane]);
		gs.unit_list.slots.as_mut().unwrap()[1].item = None;
		gs.unit_list_changed(1);
		assert_eq!(&*gs.units_in_order(1), &[last]);
		assert_eq!(&*gs.aircraft(), &[plane]);
		let replacement = put(&mut gs, 1, 2, 0);
		assert_eq!(&*gs.units_in_order(2), &[replacement, plane]);
		assert_eq!(&*gs.aircraft(), &[plane]);
	}

	/// The dword has_city leaves: city's upper bytes over its answer in
	/// the low byte.
	#[test]
	fn city_dword_keeps_get_citys_upper_bytes() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let t = gs.dummy_tile;
		for (city, dword) in [
			(-1i16, 0xffff_ff00u32),
			(5, 1),
			(0x100, 0x101),
			(0x1ff, 0x101),
		] {
			gs.tiles[t].city_index = city;
			assert_eq!(city_dword(&gs, t), dword, "city {city}");
		}
	}
}
