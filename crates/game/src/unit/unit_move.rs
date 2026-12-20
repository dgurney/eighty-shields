//! A unit's moves, its orders set, the next step of its path, its step to
//! a neighbouring tile and its move onto a tile, with what the move takes
//! (a colony, an airbase, a camp, a hut, a flag carried home) and its
//! sight; and an attack's war, the declaration it may bring and the
//! battle.
//!
//! The originals ask some queries again (whether the game is a network one,
//! the screen player's sight of a tile, a unit's strengths); those are asked
//! once where nothing between the asks changes them.

use civ3_base::x86::bit;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::state::EngineState;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::game::Game;
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::labels;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{holder_at, occupier_at};
use crate::map::{Civ3World, TileRef};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::player::player_economy::split_treasury;
use crate::player::player_names::leader_title;
use crate::replay::ReplaySystem;
use crate::source_literals::STR_NOALLIANCE_AGGRESSION;
use crate::state::game::player_is_human;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, map, player, scenario};
use crate::tile::MapBuilding;
use crate::unit::animation_queue as mp;
use crate::unit::unit_spawn::list_text;
use crate::unit::{DestinationInfo, Unit, UnitRef};

mod source_literals {
	pub const STR_ASSASSIN_TARGET: &[u8] = b"*** ASSASSIN TARGET ** : chosen during combat\n";
	pub const STR_BARBARIAN_ATTACK: &[u8] = b"BARBARIAN_ATTACK";
	pub const STR_COLONY_BARBS: &[u8] = b"COLONY_BARBS";
	pub const STR_COLONY_CIV: &[u8] = b"COLONY_CIV";
	pub const STR_DECLARE_WAR: &[u8] = b"DECLARE_WAR";
	pub const STR_THEY_CAPTURE_FLAG: &[u8] = b"THEY_CAPTURE_FLAG";
	pub const STR_THEY_RETURNED_FLAG: &[u8] = b"THEY_RETURNED_FLAG";
	pub const STR_WE_CAPTURE_FLAG: &[u8] = b"WE_CAPTURE_FLAG";
	pub const STR_WE_RETURNED_FLAG: &[u8] = b"WE_RETURNED_FLAG";
}
use source_literals::*;

const NONE: u32 = 0xFFFF_FFFF;
const NO_TYPE: i32 = -1;
const MOST_POINTS: i32 = 9999;
// The flags of the step's cost (PathManager::step_cost) and of the path's
// check of the next step: the terrain's cost alone, with the zone's rules.
const STEP_COST_FLAGS: u32 = 0x8000_0080;
const PATH_COST_FLAGS: u32 = 0x8000_0000;
// The game's flags of the scenario's flags (capture the flag) and of the
// flags' return to a victory location (Game::flags) [guess: the names].
const CAPTURE_THE_FLAG: u32 = 0x4000;
const RETURN_THE_FLAG: u32 = 0x20000;
// The palace's upgrades that a taken camp and a battle earn its owner
// (palace_earn_upgrade) [guess: what they mark].
const PALACE_CAMP: u32 = 0x400_0000;
const PALACE_CITY_BATTLE: u32 = 0x1000_0000;
// The difficulties up to which they do.
const CAMP_UPGRADE_DIFFICULTY: i32 = 4;
const BATTLE_UPGRADE_DIFFICULTY: i32 = 1;
// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;
// The kinds of aggression a move counts against an owner
// (player_count_aggression) [guess: taking what is theirs].
const AGGRESSION_TAKEN: i32 = 2;
// The replay's kind of a flag brought home.
const REPLAY_FLAG: u8 = 8;
// The neighbour index's ring of a city's area (map_neighbor_index's last
// argument).
const CITY_RING: i32 = 0x15;
// The tiles a unit's sight changes on: the 49 within 3 of it.
const SIGHT_TILES: i32 = 0x31;
// The keys that swap the preference of following a unit's move: caps lock
// on, shift down (Win32's VK_CAPITAL, VK_SHIFT).
const VK_CAPITAL: u32 = 0x14;
const VK_SHIFT: u32 = 0x10;
// The status bit of a unit that has attacked this turn.
const HAS_ATTACKED: u32 = 4;
// The worker job (TFRM) whose tech lets a unit take an enemy's airfield.
const AIRFIELD_JOB: i32 = 9;

fn tile(gs: &GameState, x: i32, y: i32) -> &crate::map::Tile {
	&gs.tiles[map::tile_at(gs, x, y)]
}

/// Whether a player sees (x, y) now, by the tile's bits of its units', its
/// buildings', its territory's and its air reconnaissance's sight.
fn sees(gs: &GameState, player_slot: i32, x: i32, y: i32) -> bool {
	let tile_ref = tile(gs, x, y);
	let id = player(gs, player_slot as u32).id;
	(tile_ref.visible[0] | tile_ref.visible[1] | tile_ref.visible[2] | tile_ref.visible_by_recon)
		& bit(id)
		!= 0
}

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability for every ability: the unit's
/// type's, or the type of its army's units.
fn type_or_army_has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, unit);
	if type_has(gs, gs.units[unit].r#type, ability) {
		return true;
	}
	of_army != NO_TYPE && type_has(gs, of_army, ability)
}
fn has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}
fn inlined_moves_left(gs: &GameState, unit: UnitRef) -> i32 {
	let left = Unit::max_move_points(gs, unit) - gs.units[unit].moves_used;
	left.clamp(0, MOST_POINTS)
}

fn text_param(es: &mut EngineState, index: u32, text: &[u8]) {
	text_param_string(es, index, text, NONE as i32, NONE as i32);
}
fn popup_flags(gs: &GameState) -> u32 {
	if is_multiplayer(gs) {
		Popup::NONBLOCKING
	} else {
		0
	}
}

/// The barbarians' tribe names (the first RACE record's city names, 0x18
/// bytes each), read as the original's C string.
fn tribe_name(gs: &GameState, tribe: i32) -> Vec<u8> {
	let names = scenario::civilization(gs, 0)
		.city_names
		.as_deref()
		.unwrap_or_default();
	list_text(names.iter().skip(tribe as u32 as usize).map(|n| &n.text))
}
/// A unit type's name.
fn type_name(gs: &GameState, r#type: i32) -> &[u8] {
	scenario::unit_type(gs, r#type).name.view()
}

/// The player whose civilization a unit's flag belongs to (its captive's
/// race), or -1.
fn flag_player(gs: &GameState, unit: UnitRef) -> i32 {
	let race = gs.units[unit].princess_race;
	if race == -1 {
		return -1;
	}
	// The player's byte, sign-extended.
	i32::from(scenario::civilization(gs, i32::from(race)).player(gs) as i8)
}

/// The treasury of `player`, at its fields' players_ globals, anew.
fn set_gold(gs: &mut GameState, player: i32, total: i32) {
	let leader = &mut gs.players[player as u32 as usize];
	(leader.gold_key, leader.gold_rest) = split_treasury(total);
}

/// The flag's reward to the unit's owner and its end: the game's gold and
/// score for a flag (Game's gold_for_capture and victory_conditions[10]), and the
/// flag unit back at its civilization's capital where the setup's rule asks
/// it and a player plays that civilization.
fn flag_home(cx: &mut Cx<'_>, unit_ref: UnitRef) {
	let gs = &mut *cx.gs;
	let owner = gs.units[unit_ref].owner;
	let leader = player(gs, owner as u32);
	let total = leader.gold_rest + leader.gold_key + gs.game.gold_for_capture;
	set_gold(gs, owner, total);
	let score = gs.game.victory_conditions[10];
	let leader = &mut gs.players[owner as u32 as usize];
	leader.victory_points[0] += score;
	leader.victory_points[3] += score;
	if gs.scenario.game_setup.respawn_flag_units == 1 {
		let r#type = gs.units[unit_ref].princess_type;
		let home = flag_player(gs, unit_ref);
		if home != -1 {
			Leader::spawn_at_capital(cx, home, i32::from(r#type));
		}
	}
	let unit = &mut cx.gs.units[unit_ref];
	unit.princess_race = -1;
	unit.princess_type = -1;
}

/// The unit taken off its tile's list of units (the tile list's slots, by
/// the tile's `unit`), its slot freed; a unit not in the list empties it.
fn leave_tile(gs: &mut GameState, unit: UnitRef, tile: TileRef) {
	let id = gs.units[unit].id;
	let first = gs.tiles[tile].stack_index();
	let list = &mut gs.tile_units;
	let last = list.last;
	let Some(slots) = list.slots.as_mut() else {
		gs.tiles[tile].stack_index = -1;
		return;
	};
	if first == -1 || first > last {
		gs.tiles[tile].stack_index = -1;
		return;
	}
	let (mut at, mut before) = (first, None);
	while slots[at as usize].unit != id {
		before = Some(at);
		at = slots[at as usize].next;
		if at == -1 {
			gs.tiles[tile].stack_index = -1;
			return;
		}
	}
	let next = slots[at as usize].next;
	match before {
		Some(before) => slots[before as usize].next = next,
		None => gs.tiles[tile].stack_index = next,
	}
	slots[at as usize].next = list.free_head;
	list.free_head = at;
	list.free_count += 1;
}

/// The city whose area a tile is in, or none.
fn area_city(gs: &GameState, tile: TileRef) -> Option<CityRef> {
	find_city(gs, i32::from(gs.tiles[tile].city_area))
}
fn is_enemy(gs: &GameState, city: CityRef, unit: UnitRef) -> bool {
	Leader::at_war_with_unit(gs, i32::from(gs.cities[city].owner), unit) != 0
}

/// What a military unit's arrival or departure changes in the city on the
/// tile (x, y), under a government whose military police count
/// (GovernmentType+0x1ac): its happiness.
fn police(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) {
	if Unit::attack_strength(gs, unit) <= 0 && Unit::defence_strength(gs, unit) <= 0 {
		return;
	}
	let government = player(gs, gs.units[unit].owner as u32).government;
	if scenario::government(gs, government).military_police_limit <= 0 {
		return;
	}
	let Some(city) = city_at(gs, x, y) else {
		return;
	};
	City::recompute_happiness(gs, city);
	City::ai_employ_citizens(gs, city, false);
}

/// The game's popup (shared) given `key`'s text, shown, and its record
/// ended.
fn show_shared(cx: &mut Cx<'_>, mut form: Popup, key: &[u8]) {
	let flags = popup_flags(cx.gs);
	form.text(cx, key, NONE as i32, None, flags);
	form.show(cx);
	form.release(cx);
}

/// The hit points left, from 0 to 9999, by which a protector's attack is
/// weighed.
fn hp_left(gs: &GameState, unit: UnitRef) -> i32 {
	let left = Unit::max_hit_points(gs, unit) - gs.units[unit].damage;
	left.clamp(0, MOST_POINTS)
}
/// Whether a protector on the unit's tile goes first: its attack by its hit
/// points above the unit's, with moves left (more than none, or more than
/// 9999 unclamped).
fn goes_first(gs: &GameState, other_unit: UnitRef, unit: UnitRef) -> bool {
	if gs.units[other_unit].x != gs.units[unit].x || gs.units[other_unit].y != gs.units[unit].y {
		return false;
	}
	let (mine, theirs) = (hp_left(gs, other_unit), hp_left(gs, unit));
	let ours = (Unit::attack_strength(gs, unit) as u32).wrapping_mul(theirs as u32) as i32;
	let its = (Unit::attack_strength(gs, other_unit) as u32).wrapping_mul(mine as u32) as i32;
	if its <= ours {
		return false;
	}
	let left = Unit::max_move_points(gs, other_unit) - gs.units[other_unit].moves_used;
	left >= 0 && (left > MOST_POINTS || left > 0)
}

/// Whether a player's units are allies of the unit's owner by the
/// scenario's alliances.
fn allied(gs: &GameState, unit: UnitRef, player_slot: i32) -> bool {
	let setup = &gs.scenario.game_setup;
	let alliance = |other: i32| setup.civ_alliance(player(gs, other as u32).race);
	let owner = gs.units[unit].owner;
	if alliance(owner) == 0 {
		return false;
	}
	let theirs = player(gs, player_slot as u32).race;
	let ours = alliance(owner);
	setup.civ_alliance(theirs) == ours
}

/// Whether the screen player watches a move of the unit onto (x, y): the
/// debug bits that show everything (cleared of the network game's), its
/// sight of the unit's tile or of (x, y), or its military map of the owner.
fn watched(gs: &mut GameState, unit: UnitRef, screen: i32, x: i32, y: i32) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !NETWORK_CLEARED;
	}
	let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
	gs.game.debug_bits & REVEAL_ALL == REVEAL_ALL
		|| Leader::sees_tile(gs, screen, ux, uy)
		|| Unit::owner_on_military_map_of(gs, unit, screen)
		|| sees(gs, screen, x, y)
}

/// Whether at least one protector slot contains a unit ID.
fn has_protector_ids(gs: &GameState, unit: UnitRef) -> bool {
	gs.units[unit]
		.protectors
		.ids
		.items()
		.iter()
		.any(|&id| id != -1)
}

/// The screen's sight of a move from (x, y) to (to_x, to_y) marked on the
/// unit (its arrival into sight, or its departure out of it), around the
/// interface's gathering of the units it animates.
fn collect_moving(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, to_x: i32, to_y: i32) {
	let screen = cx.ui.screen_player();
	if sees(cx.gs, screen, to_x, to_y) {
		if !sees(cx.gs, screen, x, y) {
			cx.gs.units[unit].entering_sight = 1;
		}
	} else if sees(cx.gs, screen, x, y) {
		cx.gs.units[unit].leaving_sight = 1;
	}
	cx.gs.units[unit].animating_action = 1;
	cx.ui.collect_units(cx.gs, cx.es);
}

/// The marks of collect_moving and the step's taken off again, and the
/// unit's animation idle.
fn end_moving(gs: &mut GameState, unit_ref: UnitRef) {
	let unit = &mut gs.units[unit_ref];
	unit.animating_action = 0;
	unit.entering_sight = 0;
	unit.leaving_sight = 0;
	unit.animation.defer_required_animation = 0;
	unit.animation
		.status
		.set_required_animation(Animation::IDLE);
}

impl Unit {
	/// The vtable's step (slot 0x4c) and teleport (slot 0x50): for the screen
	/// player outside a network game, the check of the move
	/// (can_move_unit, can_teleport_unit_to), a war confirmed with the
	/// first holder there for its 9; then the first protector on its tile that
	/// attacks harder, by its hit points, and has moves left goes first (for a
	/// teleport, where the city or telepad takes it), and the unit after it
	/// unless it fails. A fast step needs the game's ai_patrol.
	pub fn ai_move_unit(cx: &mut Cx<'_>, unit: UnitRef, direction: i32, fast: bool) -> i32 {
		let mut cursor = 0;
		let mut found = DestinationInfo::default();
		if fast && cx.gs.game.ai_patrol == 0 {
			return 0;
		}
		if !is_multiplayer(cx.gs) && cx.gs.units[unit].owner == cx.ui.screen_player() {
			let r = Unit::can_move_unit(cx, unit, direction, false);
			if r == 9 {
				Unit::destination_info_toward(cx.gs, unit, direction, &mut found);
				if !Unit::act_of_aggression(cx, unit, found.holder, true) {
					return 1;
				}
			} else if r != 0 {
				return 1;
			}
		}
		if cx.gs.units[unit].stack_move == 0 {
			let mut id = cx.gs.units[unit].next_protector(&mut cursor, true);
			while id != -1 {
				if let Some(other_unit) = find_unit(cx.gs, id)
					&& goes_first(cx.gs, other_unit, unit)
				{
					if Unit::step_toward(cx, other_unit, direction, fast, false) != 0 {
						return 1;
					}
					return Unit::step_toward(cx, unit, direction, fast, false);
				}
				id = cx.gs.units[unit].next_protector(&mut cursor, false);
			}
		}
		Unit::step_toward(cx, unit, direction, fast, false)
	}

	/// The city's teleport is asked of the unit, not of the protector.
	pub fn ai_teleport_unit(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		telepad: Option<UnitRef>,
	) -> i32 {
		let mut cursor = 0;
		let mut found = DestinationInfo::default();
		let city = city_at(cx.gs, x, y);
		if !is_multiplayer(cx.gs) && cx.gs.units[unit].owner == cx.ui.screen_player() {
			let r = Unit::can_teleport_unit_to(cx, unit, x, y);
			if r == 9 {
				Unit::destination_info_at(cx.gs, unit, &mut found, x, y);
				if !Unit::act_of_aggression(cx, unit, found.holder, true) {
					return 1;
				}
			} else if r != 0 {
				return 1;
			}
		}
		if cx.gs.units[unit].stack_move == 0 {
			let mut id = cx.gs.units[unit].next_protector(&mut cursor, true);
			while id != -1 {
				if let Some(other_unit) = find_unit(cx.gs, id)
					&& goes_first(cx.gs, other_unit, unit)
				{
					let by_city = city.is_some_and(|c| City::can_teleport(cx.gs, c, unit));
					let by_telepad =
						telepad.is_some_and(|t| Unit::can_teleport_this(cx.gs, t, other_unit));
					if by_city || by_telepad {
						if Unit::teleport_unit(cx, other_unit, x, y, telepad) != 0 {
							return 1;
						}
						return Unit::teleport_unit(cx, unit, x, y, telepad);
					}
				}
				id = cx.gs.units[unit].next_protector(&mut cursor, false);
			}
		}
		Unit::teleport_unit(cx, unit, x, y, telepad)
	}

	/// Changing orders clears the path and the worker job. Outside multiplayer,
	/// an exhausted unit on the map keeps both unless its new orders are
	/// NO_ORDERS or one of the three automatic bombard orders.
	/// Canceling a go-to for a stack follows the chain of protected units
	/// to its head, then removes each protector in turn.
	pub fn set_orders(cx: &mut Cx<'_>, unit: UnitRef, orders: i32) {
		let mut at = 0;
		if cx.gs.units[unit].orders == orders {
			return;
		}
		if !is_multiplayer(cx.gs)
			&& orders != Unit::NO_ORDERS
			&& inlined_moves_left(cx.gs, unit) <= 0
			&& cx.gs.units[unit].container == -1
			&& orders != Unit::AUTO_BOMBARD
			&& orders != Unit::AUTO_AIR_BOMBARD
			&& orders != Unit::AUTO_PRECISION_STRIKE
		{
			cx.gs.units[unit].orders = Unit::EXHAUSTED;
			return;
		}
		let unit_data = &mut cx.gs.units[unit];
		unit_data.goto_x = -1;
		unit_data.goto_y = -1;
		unit_data.path_length = 0;
		if orders == Unit::NO_ORDERS {
			if unit_data.orders == Unit::GO_TO && unit_data.owner == cx.ui.screen_player() {
				if unit_data.stack_move != 0 {
					let mut top = unit;
					while cx.gs.units[top].protected_unit_id != -1 {
						top = find_unit(cx.gs, cx.gs.units[top].protected_unit_id)
							.expect("the unit protected by a stack member");
					}
					let mut top = Some(top);
					while let Some(t) = top {
						let next = cx.gs.units[t].protectors.next_id(&mut at, true);
						if is_multiplayer(cx.gs) {
							let id = cx.gs.units[t].id;
							cx.ui.send_stack_remove(cx.gs, cx.es, id);
						} else {
							Unit::remove_from_stack(cx, t);
						}
						top = if next == -1 {
							None
						} else {
							find_unit(cx.gs, next)
						};
					}
				}
				cx.ui.set_animating(true);
				if !is_multiplayer(cx.gs) {
					let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					cx.ui.show_tile(cx.gs, cx.es, x, y);
				}
				cx.ui.refresh_unit_poses(cx.gs, cx.es);
				cx.ui.set_animating(false);
				let unit_data = &mut cx.gs.units[unit];
				unit_data.job = -1;
				unit_data.orders = Unit::NO_ORDERS;
				unit_data.job_progress = 0;
				return;
			}
			if unit_data.has_animation_focus != 0 {
				unit_data
					.animation
					.status
					.set_required_animation(Animation::IDLE);
			} else {
				unit_data.animation.status.current_animation = Animation::IDLE;
				unit_data
					.animation
					.status
					.set_required_animation(Animation::BLANK);
			}
		}
		let unit_data = &mut cx.gs.units[unit];
		unit_data.job_progress = 0;
		unit_data.job = -1;
		unit_data.orders = orders;
	}

	/// The direction of its path's next step (neighbor_offset's), taken off the
	/// end of `path`, or 0 for none, and for a person's unit none where the step
	/// costs -1 (PathManager::step_cost's terrain alone).
	pub fn pop_next_move(cx: &mut Cx<'_>, unit: UnitRef) -> u8 {
		let unit_data = &cx.gs.units[unit];
		if unit_data.path_length <= 0 {
			return 0;
		}
		let direction = i32::from(unit_data.path[(unit_data.path_length - 1) as usize]);
		let owner = unit_data.owner;
		if player_is_human(cx.gs, player(cx.gs, owner as u32).id) {
			let map = &cx.gs.scenario.map;
			let (dx, dy) = neighbor_offset(direction);
			let to_y = map.wrap_y(unit_data.y + dy);
			let to_x = map.wrap_x(unit_data.x + dx);
			let (x, y) = (unit_data.x, unit_data.y);
			if PathManager::step_cost(
				cx,
				x,
				y,
				to_x,
				to_y,
				Some(unit),
				owner,
				PATH_COST_FLAGS,
				direction,
				None,
			) == -1
			{
				return 0;
			}
		}
		let unit_data = &mut cx.gs.units[unit];
		unit_data.path_length -= 1;
		unit_data.path[unit_data.path_length as usize] as u8
	}

	/// What an attack on, or a step into, the units of another player (above
	/// 0) brings: its owner's declaration of war on the player, unless it has
	/// hidden nationality or is a person's in a network game, and in the
	/// player's territory the declarations of the player's allies of treaty
	/// bits 1 or 4 on its owner; and the player's count of its owner's
	/// aggressions (relations' incidents) one more but for hidden nationality.
	pub fn do_act_of_aggression(cx: &mut Cx<'_>, unit: UnitRef, player: i32, in_territory: bool) {
		let owner = cx.gs.units[unit].owner;
		if player <= 0 || player == owner {
			return;
		}
		if !type_or_army_has(cx.gs, unit, UnitPrototype::HIDDEN_NATIONALITY) {
			if !is_multiplayer(cx.gs)
				|| !player_is_human(cx.gs, crate::state::player(cx.gs, owner as u32).id)
			{
				Leader::declare_war(cx, owner, player, 0);
			}
			if in_territory {
				for player_slot in 1..Leader::COUNT as i32 {
					if player_slot == owner || player_slot == player {
						continue;
					}
					if cx.gs.game.active_players
						& bit(crate::state::player(cx.gs, player_slot as u32).id)
						== 0
					{
						continue;
					}
					let treaty =
						crate::state::player(cx.gs, player as u32).treaties[player_slot as usize];
					if treaty & 4 != 0 || treaty & 1 != 0 {
						Leader::declare_war(cx, player_slot, owner, player + 2);
					}
				}
			}
		}
		let owner = cx.gs.units[unit].owner;
		cx.gs.players[player as usize].relations[owner as usize][Leader::INCIDENTS as usize] += 1;
	}

	/// Whether its owner may make war on a player: never against a treaty of bit
	/// 4 (an alliance [guess]; with `tell`, the screen player hears of it,
	/// NOALLIANCE_AGGRESSION), without asking for hidden nationality, no player,
	/// its own, a war already or an owner not at the screen, else as the screen
	/// player answers DECLARE_WAR (and a network game hears of it).
	pub fn act_of_aggression(cx: &mut Cx<'_>, unit: UnitRef, player: i32, tell: bool) -> bool {
		let owner = cx.gs.units[unit].owner;
		if crate::state::player(cx.gs, owner as u32).treaties[player as usize]
			& Leader::TREATY_LOCKED_ALLIANCE
			!= 0
		{
			let screen = cx.ui.screen_player();
			if tell && (screen == owner || screen == player) {
				let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				cx.ui.redraw_explored_tile(cx.gs, cx.es, x, y);
				cx.ui
					.map_message(cx.gs, cx.es, x, y, STR_NOALLIANCE_AGGRESSION, 0);
			}
			return false;
		}
		if Unit::has_ability(cx.gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32) {
			return true;
		}
		if player <= 0
			|| player == owner
			|| crate::state::player(cx.gs, owner as u32).is_at_war_with(player as u32)
			|| owner != cx.ui.screen_player()
		{
			return true;
		}
		let mut popup = Popup::new(cx, PopupKind::Own);
		let adjective = Leader::civ_adjective(cx.gs, player);
		text_param(cx.es, 0, &adjective);
		let government = crate::state::player(cx.gs, owner as u32).government;
		let gender = Leader::leader_gender(cx.gs, owner);
		let title = leader_title(cx, government, gender).to_vec();
		text_param(cx.es, 1, &title);
		popup.text(cx, STR_DECLARE_WAR, -1, None, 0);
		if popup.show(cx) != 0 {
			popup.end(cx, PopupEnd::Destruct);
			popup.release(cx);
			return false;
		}
		if is_multiplayer(cx.gs) {
			cx.ui.send_declare_war(cx.gs, cx.es, owner, player);
		}
		popup.end(cx, PopupEnd::Destruct);
		popup.release(cx);
		true
	}

	/// Its owner's sight of the 49 tiles within 3 of it, by what it sees
	/// (can_see_tile): added around it, outside a transport, and for each tile
	/// its owner sees but it does not, around it or with `from_previous` around
	/// where it came from, taken away where no other unit of the owner's within
	/// 3 sees it. `hiding` takes away instead what it sees around it. `redraw`
	/// marks the screen player's sight as changed.
	pub fn spot_all(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		hiding: bool,
		from_previous: bool,
		redraw: bool,
	) {
		let neighbour = |gs: &GameState, k: i32, x: i32, y: i32| {
			let (dx, dy) = neighbor_offset(k);
			let map = &gs.scenario.map;
			(map.wrap_x(x + dx), map.wrap_y(y + dy))
		};
		if !hiding {
			if cx.gs.units[unit].container != -1 {
				return;
			}
			for k in 0..SIGHT_TILES {
				let unit_data = &cx.gs.units[unit];
				let (x, y) = neighbour(cx.gs, k, unit_data.x, unit_data.y);
				if cx.gs.scenario.map.in_bounds(x, y) && Unit::can_see_tile(cx.gs, unit, x, y) {
					let owner = cx.gs.units[unit].owner;
					Leader::see_by_units(cx, owner, x, y);
				}
			}
		}
		for k in 0..SIGHT_TILES {
			let previous = !hiding && from_previous;
			let unit_data = &cx.gs.units[unit];
			let (from_x, from_y) = if previous {
				(unit_data.previous_x, unit_data.previous_y)
			} else {
				(unit_data.x, unit_data.y)
			};
			let (x, y) = neighbour(cx.gs, k, from_x, from_y);
			if !cx.gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let owner = unit_data.owner;
			if hiding {
				if !Unit::can_see_tile(cx.gs, unit, x, y) {
					continue;
				}
			} else if !sees(cx.gs, owner, x, y) || Unit::can_see_tile(cx.gs, unit, x, y) {
				continue;
			}
			if Leader::already_unseen_by_units(cx, owner, x, y) {
				continue;
			}
			// The tile stays seen where another of the owner's units within 3
			// of it sees it.
			let gs = &*cx.gs;
			let seen = (0..SIGHT_TILES).any(|n| {
				let (sx, sy) = neighbour(gs, n, x, y);
				if !gs.scenario.map.in_bounds(sx, sy) {
					return false;
				}
				let mut next = 0;
				let mut walk = Stack { next: &mut next };
				let mut id = walk.first(gs, map::tile_at(gs, sx, sy));
				while id != -1 {
					if let Some(other_unit) = find_unit(gs, id)
						&& gs.units[other_unit].owner == owner
						&& other_unit != unit
						&& Unit::can_see_tile(gs, other_unit, x, y)
					{
						return true;
					}
					id = walk.after(gs);
				}
				false
			});
			if !seen {
				Leader::unsee_by_units(cx, owner, x, y);
			}
		}
		if redraw && cx.gs.units[unit].owner == cx.ui.screen_player() {
			cx.ui.redraw_sight();
		}
	}

	/// Its attack on (x, y), of the player holding it, in a direction: do_act_of_aggression,
	/// a barbarian tribe's first attack reported to the screen player, then the
	/// battle (battle_manager::fight) against the target its stealth attack picks. 1 for
	/// a network game's battle, which it sends; what unit_after_win gives a won
	/// battle; 3 for a lost one it lives through and 0 for its death.
	pub fn attack(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		player: i32,
		direction: i32,
	) -> i32 {
		let territory = tile(cx.gs, x, y).territory();
		Unit::do_act_of_aggression(cx, unit, player, i32::from(territory) == player);
		let screen = cx.ui.screen_player();
		if cx.gs.units[unit].owner == 0 && player == screen {
			let tribe = cx.gs.units[unit].barbarian_tribe;
			let reported = crate::state::player(cx.gs, screen as u32).barbarian_attack_reported
				[tribe as u32 as usize];
			if reported == 0 {
				let name = tribe_name(cx.gs, tribe);
				text_param(cx.es, 0, &name);
				let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				cx.ui
					.map_message(cx.gs, cx.es, ux, uy, STR_BARBARIAN_ATTACK, 0);
				let screen = cx.ui.screen_player();
				cx.gs.players[screen as u32 as usize].barbarian_attack_reported
					[tribe as u32 as usize] = 1;
			}
		}
		if is_multiplayer(cx.gs) {
			let unit_data = &mut cx.gs.units[unit];
			unit_data.battle.attack_direction = direction;
			unit_data.battle.target_x = x;
			unit_data.battle.target_y = y;
			unit_data.attack_target_holder = player;
			Unit::set_network_ready(cx.gs, unit, false);
			let unit_data = &cx.gs.units[unit];
			let (id, ux, uy, owner) = (unit_data.id, unit_data.x, unit_data.y, unit_data.owner);
			let human = player_is_human(cx.gs, crate::state::player(cx.gs, owner as u32).id);
			if human {
				cx.gs.mp_peer.attacks.insert_at_end(id);
			} else if is_multiplayer_host(cx.gs) {
				let attack_direction = cx.gs.units[unit].battle.attack_direction;
				cx.ui
					.send_add_unit_battle(cx.gs, cx.es, id, ux, uy, attack_direction);
			}
			let owner = cx.gs.units[unit].owner;
			if player_is_human(cx.gs, crate::state::player(cx.gs, owner as u32).id) {
				cx.ui.fight_attacks(cx.gs, cx.es, false);
			}
			return 1;
		}
		let target = Unit::choose_stealth_target(cx, unit, player, x, y);
		if target.is_some() {
			civ3_core::process::debug_output(STR_ASSASSIN_TARGET);
		}
		if BattleManager::attack(cx, unit, direction, target) {
			return Unit::after_win(cx, unit, x, y, player);
		}
		if Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage <= 0 {
			if tile(cx.gs, x, y).has_city() {
				cx.gs.palaces[player as u32 as usize].earn_upgrade(PALACE_CITY_BATTLE);
			}
			return 0;
		}
		let owner = cx.gs.units[unit].owner;
		if owner != 0
			&& crate::state::player(cx.gs, owner as u32).difficulty <= BATTLE_UPGRADE_DIFFICULTY
		{
			cx.gs.palaces[owner as u32 as usize].earn_upgrade(PALACE_CAMP);
		}
		3
	}

	/// Its move onto (x, y) (C3X's Unit_move): its tile's units' list, its place
	/// and previous place, the units it carries, its transport left, the cities
	/// whose areas it leaves and enters, and what it takes there: an enemy's
	/// colony, airfield, radar tower or outpost, a barbarian camp, a goody hut,
	/// a flag brought home; then its sight.
	pub fn r#move(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		if cx.gs.units[unit].x == x && cx.gs.units[unit].y == y {
			return;
		}
		if !cx.gs.scenario.map.in_bounds(x, y) {
			Unit::spot_all(cx, unit, true, false, true);
		}
		let unit_data = &mut cx.gs.units[unit];
		unit_data.previous_x = unit_data.x;
		unit_data.x = x;
		unit_data.previous_y = unit_data.y;
		unit_data.y = y;
		unit_data.job_progress = 0;
		unit_data.job = -1;
		// Where it is drawn, in the map's pixels, unless the network game's
		// queue of moves holds it.
		let id = unit_data.id;
		let mp_game = is_multiplayer(cx.gs);
		let placed = if mp_game {
			!mp::move_queued(cx.gs, id)
		} else {
			cx.gs.units[unit].animation.holds_art != 0
		};
		if placed {
			let px = ((x as u32) << 7) as i32 / 2;
			let py = ((y as u32) << 6) as i32 / 2;
			let animation = &mut cx.gs.units[unit].animation;
			animation.status.current_x = px + 0x40;
			animation.status.current_y = py + 0x20;
			animation.status.requested_x = px + 0x40;
			animation.status.requested_y = py + 0x20;
		}
		if has(cx.gs, unit, UnitPrototype::ARMY)
			&& let Some(top) = find_unit(cx.gs, cx.gs.units[unit].army_top_defender)
		{
			cx.gs.units[top]
				.animation
				.status
				.set_required_animation(Animation::IDLE);
		}
		let (previous_x, previous_y) = (cx.gs.units[unit].previous_x, cx.gs.units[unit].previous_y);
		if cx.gs.scenario.map.in_bounds(previous_x, previous_y) {
			let from = map::tile_at(cx.gs, previous_x, previous_y);
			leave_tile(cx.gs, unit, from);
			if cx.gs.tiles[from].city_area != -1
				&& let Some(city) = area_city(cx.gs, from)
				&& is_enemy(cx.gs, city, unit)
			{
				City::ai_employ_citizens(cx.gs, city, false);
			}
			if Unit::cargo_capacity(cx.gs, unit) > 0 {
				let mut id = 0;
				while id <= cx.gs.unit_list.last {
					if let Some(carried_unit) = find_unit(cx.gs, id)
						&& cx.gs.units[carried_unit].container == cx.gs.units[unit].id
					{
						if cx.gs.units[carried_unit].orders != Unit::AIR_SUPERIORITY {
							Unit::set_orders(cx, carried_unit, Unit::FORTIFIED);
						}
						Unit::r#move(cx, carried_unit, x, y);
					}
					id += 1;
				}
			}
			let unit_data = &cx.gs.units[unit];
			let holder = find_unit(cx.gs, unit_data.container);
			if unit_data.container != -1
				&& let Some(holder) = holder
				&& (unit_data.x != cx.gs.units[holder].x || unit_data.y != cx.gs.units[holder].y)
			{
				Unit::exit_transport(cx, unit, NONE as i32, NONE as i32);
			}
			let (previous_x, previous_y) =
				(cx.gs.units[unit].previous_x, cx.gs.units[unit].previous_y);
			police(cx.gs, unit, previous_x, previous_y);
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if !cx.gs.scenario.map.in_bounds(ux, uy) {
			return;
		}
		let to = map::tile_at(cx.gs, ux, uy);
		Unit::enter(cx.gs, unit, to);
		if cx.gs.tiles[to].city_area != -1
			&& let Some(city) = area_city(cx.gs, to)
			&& is_enemy(cx.gs, city, unit)
		{
			let city_data = &cx.gs.cities[city];
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let n = cx.gs.scenario.map.neighbor_index(
				i32::from(city_data.x),
				i32::from(city_data.y),
				ux,
				uy,
				CITY_RING,
			);
			City::remove_working_tile(cx.gs, city, n);
			City::ai_employ_citizens(cx.gs, city, false);
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		police(cx.gs, unit, ux, uy);
		if cx.gs.tiles[to].has_colony() {
			take_colony(cx, unit, to);
		}
		// The airfield, the radar tower and the outpost of the tile at the
		// arguments' place.
		let at = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[at].has_airfield(0) {
			let owner = cx.gs.tiles[at].satellite_owner(cx.gs);
			let unit_owner = cx.gs.units[unit].owner;
			if owner != unit_owner {
				Leader::count_aggression(cx.gs, unit_owner, owner, AGGRESSION_TAKEN);
				let id = cx.gs.tiles[at].satellite_index();
				if let Some(base) = cx.gs.airbase_list.object(i32::from(id)) {
					let job = scenario::record(cx.gs.scenario.worker_jobs.as_deref(), AIRFIELD_JOB);
					if Leader::has_tech(cx.gs, unit_owner, job.required_tech) {
						MapBuilding::transfer_airbase(cx, base, unit_owner);
					} else {
						MapBuilding::remove_airbase(cx, base, true);
					}
				}
			}
		}
		if cx.gs.tiles[at].has_radar(0) {
			let owner = cx.gs.tiles[at].satellite_owner(cx.gs);
			let unit_owner = cx.gs.units[unit].owner;
			if owner != unit_owner {
				Leader::count_aggression(cx.gs, unit_owner, owner, AGGRESSION_TAKEN);
				Civ3World::clear_tower(cx, x, y);
			}
		}
		if cx.gs.tiles[at].has_outpost(0) {
			let owner = cx.gs.tiles[at].satellite_owner(cx.gs);
			let unit_owner = cx.gs.units[unit].owner;
			if owner != unit_owner {
				Leader::count_aggression(cx.gs, unit_owner, owner, AGGRESSION_TAKEN);
				Civ3World::clear_outpost(cx, x, y);
			}
		}
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		if tile(cx.gs, ux, uy).has_barbarian_camp(0) && owner != 0 {
			Leader::capture_barbarian_camp(cx, owner, ux, uy);
			let owner = cx.gs.units[unit].owner;
			if crate::state::player(cx.gs, owner as u32).difficulty <= CAMP_UPGRADE_DIFFICULTY {
				cx.gs.palaces[owner as u32 as usize].earn_upgrade(PALACE_CAMP);
			}
			let animation = &mut cx.gs.units[unit].animation;
			if cx.ui.screen_player() == owner && animation.holds_art != 0 {
				animation.status.set_required_animation(Animation::VICTORY);
				animation.status.required_direction = animation.status.current_direction;
			}
		}
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		if tile(cx.gs, ux, uy).has_goody_hut(0) && owner != 0 {
			Leader::goody_hut(cx, owner, ux, uy, Some(unit));
		}
		// A flag brought to its owner's capital.
		let flags = cx.gs.game.flags;
		if cx.gs.units[unit].princess_race != -1 && flags & CAPTURE_THE_FLAG != 0 {
			flag_to_capital(cx, unit);
		}
		// A flag brought to a victory location.
		if cx.gs.units[unit].princess_race != -1 && cx.gs.game.flags & RETURN_THE_FLAG != 0 {
			flag_to_victory_location(cx, unit);
		}
		Unit::spot_all(cx, unit, false, true, true);
	}

	/// Its step to the neighbouring tile in a direction (C3X's
	/// Unit_move_to_adjacent_tile, which slot 0x4c calls): 0 if it moved, 1 if not, 10
	/// against an ally of the scenario's alliances or while a network game
	/// holds it. Onto another's units an attack; a land unit onto water boards a
	/// transport (asked of the screen player unless `no_ask`), a sea unit onto
	/// land without a city sets down what it carries; the zone of control, the
	/// step's cost, the screen player's animation of it and a city taken. With
	/// `fast`, the step costs at least a move point, and needs the game's
	/// ai_patrol.
	pub fn step_toward(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		direction: i32,
		fast: bool,
		no_ask: bool,
	) -> i32 {
		if fast && cx.gs.game.ai_patrol == 0 {
			return 0;
		}
		if is_multiplayer(cx.gs) && cx.gs.units[unit].battle.network_action_lock != 0 {
			return 10;
		}
		if type_or_army_has(cx.gs, unit, UnitPrototype::IMMOBILE) || direction == 0 {
			return 1;
		}
		let (x, y, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let map = &cx.gs.scenario.map;
		let (dx, dy) = neighbor_offset(direction);
		let nx = map.wrap_x(dx + x);
		let ny = map.wrap_y(dy + y);
		let mut moved = false;
		if !map.in_bounds(nx, ny) {
			return 1;
		}
		let to = map::tile_at(cx.gs, nx, ny);
		let occupier = occupier_at(cx.gs, nx, ny, owner, false);
		let holder = holder_at(cx.gs, nx, ny, owner, false);
		let city = city_at(cx.gs, nx, ny);
		let from_water = tile(cx.gs, x, y).is_water();
		let to_water = tile(cx.gs, nx, ny).is_water();
		let cls = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		let mut transport = None;
		if !to_water {
			if city.is_none() && cls == UnitPrototype::SEA {
				Unit::unload_transport(cx, unit, nx, ny);
				return 0;
			}
		} else if cls == UnitPrototype::LAND {
			let ask = !is_multiplayer(cx.gs) && !no_ask;
			transport = Unit::transport_available(cx, unit, nx, ny, ask);
			if transport.is_none() {
				return 1;
			}
		}
		let mut attacked = false;
		let mut walk = true;
		if occupier != -1 && occupier != owner {
			if allied(cx.gs, unit, occupier) {
				return 10;
			}
			let r = Unit::attack(cx, unit, nx, ny, holder, direction);
			attacked = true;
			if is_multiplayer(cx.gs) {
				moved = true;
			}
			if r == 3 {
				let road = cx.gs.scenario.rules.road_movement_rate;
				cx.gs.units[unit].moves_used += road;
				walk = false;
			} else if r != 2 {
				return i32::from(!moved);
			}
		} else if holder != -1 && holder != owner {
			if allied(cx.gs, unit, holder) {
				return 10;
			}
			let territory = cx.gs.tiles[to].territory();
			Unit::do_act_of_aggression(cx, unit, holder, i32::from(territory) == holder);
		}
		if walk {
			if from_water == to_water {
				BattleManager::zone_of_control_fire(cx, unit, x, y, nx, ny);
			}
			let owner = cx.gs.units[unit].owner;
			let mut cost = PathManager::step_cost(
				cx,
				x,
				y,
				nx,
				ny,
				Some(unit),
				owner,
				STEP_COST_FLAGS,
				direction,
				None,
			);
			let free = cost == 0;
			if cost == -1 {
				if Unit::can_move_unit(cx, unit, direction, false) != 0 {
					return 1;
				}
				cost = Unit::max_move_points(cx.gs, unit);
			}
			let road = cx.gs.scenario.rules.road_movement_rate;
			if attacked && cost <= road {
				cost = road;
			}
			if fast && cost == 0 {
				cost = 1;
			}
			moved = true;
			cx.gs.units[unit].moves_used += cost;
			if from_water && !to_water && cls == UnitPrototype::LAND {
				cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
			}
			// Whether the screen player watches the step, and follows the unit,
			// by the game's preferences for its class: of its own units moved
			// by hand or not, of its enemies' and of the others'.
			let screen = cx.ui.screen_player();
			let mut animate = false;
			let mut follow = false;
			if Unit::is_visible_to(cx.gs, unit, screen, 1) && watched(cx.gs, unit, screen, nx, ny) {
				let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
				let prefs = Game::preferences_for(cx.gs, class);
				let unit_data = &cx.gs.units[unit];
				let (animate_bit, follow_bit) = if unit_data.owner == cx.ui.screen_player() {
					let by_hand = unit_data.orders == Unit::NO_ORDERS && !fast;
					if by_hand { (8, 4) } else { (9, 5) }
				} else if Leader::at_war_with_unit(cx.gs, cx.ui.screen_player(), unit) != 0 {
					(0x18, 7)
				} else {
					(0x17, 6)
				};
				animate = prefs >> animate_bit & 1 != 0;
				follow = prefs >> follow_bit & 1 != 0;
			}
			let caps = civ3_window::input::is_key_toggled(VK_CAPITAL);
			let shift = cx.ui.is_key_down(cx.gs, cx.es, VK_SHIFT);
			if shift != caps {
				follow = false;
			}
			if cx.gs.units[unit].stack_move != 0 && has_protector_ids(cx.gs, unit) {
				animate = false;
			}
			if animate {
				let animation = &mut cx.gs.units[unit].animation;
				animation.status.set_required_animation(Animation::BLANK);
				animation.defer_required_animation = 1;
				if !free && !is_multiplayer(cx.gs) && cx.ui.show_tile(cx.gs, cx.es, x, y) {
					cx.ui.run_animations(cx.gs, cx.es);
				}
				collect_moving(cx, unit, x, y, nx, ny);
				if !free {
					if !is_multiplayer(cx.gs) {
						Unit::draw_move(cx, unit, x, y, direction, u8::from(follow), 0);
					} else {
						let id = cx.gs.units[unit].id;
						mp::queue_move(
							cx.gs,
							id,
							x,
							y,
							direction,
							u8::from(follow),
							civ3_core::timer::milliseconds(),
						);
					}
				}
				end_moving(cx.gs, unit);
			}
			if let Some(taken) = city_at(cx.gs, nx, ny) {
				let owner = cx.gs.units[unit].owner;
				if i32::from(cx.gs.cities[taken].owner) != owner
					&& Leader::acquire_city(cx, owner, taken, Some(unit), true, false)
				{
					return 0;
				}
			}
			Unit::r#move(cx, unit, nx, ny);
			if animate {
				animate_arrival(cx, unit, nx, ny, free);
			}
			Unit::ai_scorched_earth(cx, unit, nx, ny);
			if Unit::can_perform_action(cx, unit, UnitPrototype::BUILD_CITY_ACTION)
				&& cx.ui.unit_on_screen(cx.gs, unit, 0, 0)
			{
				cx.ui.redraw_map();
			}
		}
		if let Some(transport) = transport {
			cx.gs.units[unit].container = cx.gs.units[transport].id;
			Unit::set_orders(cx, unit, Unit::FORTIFIED);
			if type_has(cx.gs, cx.gs.units[transport].r#type, UnitPrototype::ARMY) {
				Unit::add_army_unit(cx.gs, transport, unit);
			}
		}
		i32::from(!moved)
	}

	/// Its teleport to (x, y) by a telepad, or by the city there for none
	/// (0x005c44e0): as the step's, but onto land only, without an attack, the
	/// zone of control only from land, all its moves spent, the screen's start
	/// of a battle and no move's animation, then its turn done (0x22), and the
	/// telepad a hit point down or the city's teleport counted. 0 if it moved,
	/// 1 if not (none where the telepad or city cannot carry it), 10 while a
	/// network game holds it, or a ship's setting down of what it carries.
	pub fn teleport_unit(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		telepad: Option<UnitRef>,
	) -> i32 {
		if is_multiplayer(cx.gs) && cx.gs.units[unit].battle.network_action_lock != 0 {
			return 10;
		}
		if type_or_army_has(cx.gs, unit, UnitPrototype::IMMOBILE) {
			return 1;
		}
		let (from_x, from_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let to_city = city_at(cx.gs, x, y);
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return 1;
		}
		let carried = match telepad {
			Some(t) => Unit::can_teleport_this(cx.gs, t, unit),
			None => to_city.is_some_and(|c| City::can_teleport(cx.gs, c, unit)),
		};
		if !carried {
			return 1;
		}
		let owner = cx.gs.units[unit].owner;
		let occupier = occupier_at(cx.gs, x, y, owner, false);
		let holder = holder_at(cx.gs, x, y, owner, false);
		let city = city_at(cx.gs, x, y);
		let from_water = tile(cx.gs, from_x, from_y).is_water();
		if tile(cx.gs, x, y).is_water() {
			return 1;
		}
		let cls = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		if city.is_none() && cls == UnitPrototype::SEA {
			Unit::unload_transport(cx, unit, x, y);
			return 0;
		}
		if occupier != -1 && occupier != owner {
			cx.gs.units[unit].status |= HAS_ATTACKED;
		} else if holder != -1 && holder != owner {
			let territory = tile(cx.gs, x, y).territory();
			Unit::do_act_of_aggression(cx, unit, holder, i32::from(territory) == holder);
		}
		if !from_water {
			BattleManager::zone_of_control_fire(cx, unit, from_x, from_y, x, y);
		}
		let max = Unit::max_move_points(cx.gs, unit);
		cx.gs.units[unit].moves_used += max;
		if from_water
			&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
				== UnitPrototype::LAND
		{
			cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
		}
		// Whether the screen player watches it, by the game's preferences for
		// its class: of its own units with no orders or not, of its enemies'
		// and of the others'. The original asks the preferences once more, for
		// the step's following of a unit, and drops the answer.
		let screen = cx.ui.screen_player();
		let mut animate =
			Unit::is_visible_to(cx.gs, unit, screen, 1) && watched(cx.gs, unit, screen, x, y) && {
				let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
				let prefs = Game::preferences_for(cx.gs, class);
				let unit_data = &cx.gs.units[unit];
				let bit = if unit_data.owner == cx.ui.screen_player() {
					if unit_data.orders == Unit::NO_ORDERS {
						8
					} else {
						9
					}
				} else if Leader::at_war_with_unit(cx.gs, cx.ui.screen_player(), unit) != 0 {
					0x18
				} else {
					0x17
				};
				prefs >> bit & 1 != 0
			};
		// The original asks for both keys again and drops the answers; asking
		// whether Shift is held still takes in the host's events.
		civ3_window::input::is_key_toggled(VK_CAPITAL);
		cx.ui.is_key_down(cx.gs, cx.es, VK_SHIFT);
		if cx.gs.units[unit].stack_move != 0 && has_protector_ids(cx.gs, unit) {
			animate = false;
		}
		if animate {
			let animation = &mut cx.gs.units[unit].animation;
			animation.status.set_required_animation(Animation::BLANK);
			animation.defer_required_animation = 1;
			collect_moving(cx, unit, from_x, from_y, x, y);
			end_moving(cx.gs, unit);
		}
		if let Some(taken) = city_at(cx.gs, x, y) {
			let owner = cx.gs.units[unit].owner;
			if i32::from(cx.gs.cities[taken].owner) != owner
				&& Leader::acquire_city(cx, owner, taken, Some(unit), true, false)
			{
				return 0;
			}
		}
		Unit::r#move(cx, unit, x, y);
		let unit_data = &cx.gs.units[unit];
		if animate
			&& unit_data.owner == cx.ui.screen_player()
			&& unit_data.orders != Unit::GO_TO
			&& player_is_human(
				cx.gs,
				crate::state::player(cx.gs, unit_data.owner as u32).id,
			)
			&& unit_data.automated == 0
		{
			if !is_multiplayer(cx.gs) {
				let (ux, uy) = (unit_data.x, unit_data.y);
				cx.ui.show_tile(cx.gs, cx.es, ux, uy);
			}
			cx.ui.set_animating(true);
			cx.ui.refresh_unit_poses(cx.gs, cx.es);
			cx.ui.set_animating(false);
		}
		if Unit::can_perform_action(cx, unit, UnitPrototype::BUILD_CITY_ACTION)
			&& cx.ui.unit_on_screen(cx.gs, unit, 0, 0)
		{
			cx.ui.redraw_map();
		}
		Unit::set_orders(cx, unit, Unit::EXHAUSTED);
		if let Some(telepad) = telepad {
			let worn = cx.gs.units[telepad].damage + 1;
			cx.gs.units[telepad].damage = worn.max(0);
		} else if let Some(to_city) = to_city {
			City::count_teleport(cx.gs, to_city);
		}
		0
	}
}

/// After a step the screen player animates: its own unit's free step by
/// hand, outside a go-to, scrolled to and animated; another's where it has
/// no moves left, steps onto units, or out of the screen player's sight
/// (unless the debug bits show everything).
fn animate_arrival(cx: &mut Cx<'_>, unit: UnitRef, nx: i32, ny: i32, free: bool) {
	let owner = cx.gs.units[unit].owner;
	let own = player_is_human(cx.gs, player(cx.gs, owner as u32).id);
	let mut run = false;
	if own || free {
		let unit_data = &cx.gs.units[unit];
		if unit_data.owner == cx.ui.screen_player()
			&& free
			&& unit_data.orders != Unit::GO_TO
			&& own
			&& unit_data.automated == 0
		{
			if !is_multiplayer(cx.gs) {
				let (ux, uy) = (unit_data.x, unit_data.y);
				cx.ui.show_tile(cx.gs, cx.es, ux, uy);
			}
			cx.ui.set_animating(true);
			run = true;
		}
	} else {
		let left = Unit::max_move_points(cx.gs, unit) - cx.gs.units[unit].moves_used;
		let mut start = left <= 0;
		if !start {
			if tile(cx.gs, nx, ny).has_units() {
				start = true;
			} else if !sees(cx.gs, cx.ui.screen_player(), nx, ny) {
				if is_multiplayer(cx.gs) {
					cx.gs.game.debug_bits &= !NETWORK_CLEARED;
				}
				start = cx.gs.game.debug_bits & REVEAL_ALL != REVEAL_ALL;
			}
		}
		if start {
			cx.ui.set_animating(true);
			cx.ui.collect_units(cx.gs, cx.es);
			run = true;
		}
	}
	if run {
		cx.ui.refresh_unit_poses(cx.gs, cx.es);
		cx.ui.set_animating(false);
	}
}

/// An enemy's colony on the tile it moved onto taken: its owner's aggression
/// counted, the colony's owner at the screen told (of the barbarians' tribe,
/// or of the civilization and the nearest city of the colony's owner on its
/// landmass, or the label of no city), and the colony gone.
fn take_colony(cx: &mut Cx<'_>, unit: UnitRef, to: TileRef) {
	let id = cx.gs.tiles[to].satellite_index();
	let Some(colony) = cx.gs.colony_list.object(i32::from(id)) else {
		return;
	};
	let colony_owner = cx.gs.map_buildings[colony].owner();
	let owner = cx.gs.units[unit].owner;
	if owner == i32::from(colony_owner) {
		return;
	}
	Leader::count_aggression(cx.gs, owner, i32::from(colony_owner), AGGRESSION_TAKEN);
	if u32::from(colony_owner) == cx.ui.screen_player() as u32 {
		let mut form = Popup::new(cx, PopupKind::Shared);
		// A colony on a tile without a resource names none.
		let resource = cx.gs.tiles[to].resource();
		let resources = cx.gs.scenario.resources.as_deref().unwrap_or_default();
		let name = resources
			.get(resource as u32 as usize)
			.map_or(&[][..], |r| r.name.view());
		text_param(cx.es, 0, name);
		let key = if crate::state::player(cx.gs, owner as u32).id == 0 {
			let name = tribe_name(cx.gs, cx.gs.units[unit].barbarian_tribe);
			text_param(cx.es, 1, &name);
			STR_COLONY_BARBS
		} else {
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let landmass = tile(cx.gs, ux, uy).continent();
			let near = nearest_city(
				cx.gs,
				ux,
				uy,
				i32::from(colony_owner),
				i32::from(landmass),
				NONE as i32,
				NONE as i32,
				None,
			);
			match near {
				Some(near) => text_param(cx.es, 2, cx.gs.cities[near].name.view()),
				// The label of no city, where the text buffer has it; else
				// the parameter is left as it was, as text_param_string
				// leaves it for a null text.
				None => {
					if let Some(label) = crate::state::labels::get(cx.gs, cx.es, labels::NO_CITY) {
						let label = label.to_vec();
						text_param(cx.es, 2, &label);
					}
				}
			}
			let noun = Leader::civ_noun(cx, owner);
			text_param(cx.es, 1, &noun);
			STR_COLONY_CIV
		};
		let flags = popup_flags(cx.gs);
		form.text(cx, key, NONE as i32, None, flags);
		form.show(cx);
		form.release(cx);
	}
	MapBuilding::remove_colony(cx, colony, true);
}

/// A flag brought to its owner's capital: the replay's entry, the owner or
/// the flag's player at the screen told, and the flag's reward.
fn flag_to_capital(cx: &mut Cx<'_>, unit: UnitRef) {
	let (ux, uy, owner) = (
		cx.gs.units[unit].x,
		cx.gs.units[unit].y,
		cx.gs.units[unit].owner,
	);
	let Some(city) = city_at(cx.gs, ux, uy) else {
		return;
	};
	if cx.gs.cities[city].id != crate::state::player(cx.gs, owner as u32).capital {
		return;
	}
	// The flag records push owner and coordinates as dwords (0x005bdf05, 0x005be1f8).
	ReplaySystem::log_replay_event(cx.gs, REPLAY_FLAG, owner, ux, uy, None, 0);
	let flag = flag_player(cx.gs, unit);
	if owner == cx.ui.screen_player() {
		let form = Popup::new(cx, PopupKind::Shared);
		// A flag of no player's civilization leaves the leader's parameter
		// as it was.
		if flag != -1 {
			let name = Leader::leader_name(cx, flag);
			text_param(cx.es, 0, &name);
		}
		show_shared(cx, form, STR_WE_CAPTURE_FLAG);
	} else if flag == cx.ui.screen_player() && cx.gs.scenario.game_setup.capture_any_flag == 0 {
		let form = Popup::new(cx, PopupKind::Shared);
		let name = Leader::leader_name(cx, owner);
		text_param(cx.es, 0, &name);
		show_shared(cx, form, STR_THEY_CAPTURE_FLAG);
	}
	flag_home(cx, unit);
}

/// A flag brought to a victory location: the replay's entry, the owner or
/// the flag's player at the screen told, and the flag's reward.
fn flag_to_victory_location(cx: &mut Cx<'_>, unit: UnitRef) {
	for k in 0..=cx.gs.victory_location_list.last {
		let place = cx.gs.victory_location_list.object(k);
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let Some(place) = place else {
			continue;
		};
		let p = &cx.gs.map_buildings[place];
		if ux != i32::from(p.x()) || uy != i32::from(p.y()) {
			continue;
		}
		ReplaySystem::log_replay_event(cx.gs, REPLAY_FLAG, owner, ux, uy, None, 0);
		let captive = i32::from(cx.gs.units[unit].princess_type);
		if owner == cx.ui.screen_player() {
			let form = Popup::new(cx, PopupKind::Shared);
			text_param(cx.es, 0, type_name(cx.gs, captive));
			show_shared(cx, form, STR_WE_RETURNED_FLAG);
		} else if flag_player(cx.gs, unit) == cx.ui.screen_player() {
			let form = Popup::new(cx, PopupKind::Shared);
			let name = Leader::leader_name(cx, owner);
			text_param(cx.es, 0, &name);
			text_param(cx.es, 1, type_name(cx.gs, captive));
			show_shared(cx, form, STR_THEY_RETURNED_FLAG);
		}
		flag_home(cx, unit);
		break;
	}
}
