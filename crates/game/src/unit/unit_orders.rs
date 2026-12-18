//! A unit's turn loop, its orders' dispatch, its movement orders, and its
//! escorts' check.

use civ3_base::x86::wrapping_abs;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::map::Civ3World;
use crate::map::occupancy::holder_at;
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef};

const FORTRESS_JOB: i32 = TerraformImprovement::FORTRESS;
const ROAD_JOB: i32 = TerraformImprovement::ROAD;
const RAILROAD_JOB: i32 = TerraformImprovement::RAILROAD;
const GO_TO_FLAGS: u32 = 0x101;
const BY_HAND_FLAG: u32 = 0x2000;
const ROAD_FLAGS: u32 = 0x143;
const TERRAFORM: u32 = 12;
const MOST_STEPS: i32 = 0x100;
const MOST_TERRAFORM: i32 = 4;
const MOST_POINTS: i32 = 9999;
const MOVED_ID_MARK: i32 = 0x7a120;

fn by_hand(gs: &GameState, unit: UnitRef) -> bool {
	player_is_human(gs, player(gs, gs.units[unit].owner as u32).id) && gs.units[unit].automated == 0
}

fn moves_left_now(gs: &GameState, unit: UnitRef) -> i32 {
	let v = Unit::max_move_points(gs, unit) - gs.units[unit].moves_used;
	v.clamp(0, MOST_POINTS)
}
fn alive_now(gs: &GameState, unit: UnitRef) -> bool {
	Unit::max_hit_points(gs, unit) - gs.units[unit].damage > 0
}
fn give_orders(cx: &mut Cx<'_>, unit: UnitRef, orders: i32) {
	Unit::set_orders(cx, unit, orders);
}

fn tile_index(gs: &GameState, unit_ref: UnitRef) -> i32 {
	let map = &gs.scenario.map;
	let unit = &gs.units[unit_ref];
	(((map.width >> 1) as u32)
		.wrapping_mul(unit.y as u32)
		.wrapping_add((unit.x as u32 & 0xFFFF) >> 1)
		& 0xFFFF) as i32
}

fn forget_search(gs: &mut GameState) {
	let net = &mut gs.path_manager;
	net.key_unit = None;
	net.key_flags = 0;
	net.key_x = -1;
	net.key_y = -1;
	net.key_player = -1;
}

fn visits(gs: &mut GameState) -> &mut [i32] {
	gs.path_manager
		.per_tile
		.as_deref_mut()
		.expect("the trade net's visits")
}

fn clear_visits(gs: &mut GameState, at: i32) {
	let tiles = usize::from(gs.scenario.map.tile_count);
	let per_tile = visits(gs);
	per_tile[..tiles].fill(0);
	per_tile[at as usize] += 1;
}

fn go_to_step(cx: &mut Cx<'_>, unit_ref: UnitRef, flags: u32) -> i32 {
	let step = Unit::pop_next_move(cx, unit_ref) as i8;
	if step != 0 {
		return i32::from(step);
	}
	let unit = &cx.gs.units[unit_ref];
	let (x, y, to_x, to_y, owner) = (unit.x, unit.y, unit.goto_x, unit.goto_y, unit.owner);
	PathManager::compute_path(cx, x, y, to_x, to_y, Some(unit_ref), owner, flags, None)
}
fn go_to_search(gs: &GameState, unit: UnitRef) -> u32 {
	GO_TO_FLAGS | if by_hand(gs, unit) { BY_HAND_FLAG } else { 0 }
}
fn can_do_job(cx: &mut Cx<'_>, unit: UnitRef, job: i32, x: i32, y: i32) -> bool {
	let owner = cx.gs.units[unit].owner;
	Leader::can_terraform(cx, owner, job, x, y, false)
}

fn step_on(cx: &mut Cx<'_>, unit: UnitRef, step: i32) {
	if step > 0 {
		if Unit::ai_move_unit(cx, unit, step, false) == 0 {
			return;
		}
		if !alive_now(cx.gs, unit) {
			return;
		}
	}
	give_orders(cx, unit, Unit::NO_ORDERS);
}

/// The next protector of `unit` from the start of its protectors.
fn first_protector(gs: &mut GameState, unit: UnitRef, cursor: &mut i32) -> Option<UnitRef> {
	let id = gs.units[unit].next_protector(cursor, true);
	find_unit(gs, id)
}

impl Unit {
	pub fn ai_action(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let person_online = |gs: &GameState| {
			is_multiplayer(gs) && player_is_human(gs, player(gs, gs.units[unit].owner as u32).id)
		};
		let orders = cx.gs.units[unit].orders;
		if (Unit::FIRST_JOB..=Unit::LAST_JOB).contains(&orders) {
			Unit::ai_do_terraform(cx, unit, orders - Unit::FIRST_JOB);
		} else if orders == Unit::GO_TO {
			if person_online(cx.gs) {
				if moves_left_now(cx.gs, unit) != 0 {
					let mut steps = 0;
					while cx.gs.units[unit].orders == Unit::GO_TO && steps < MOST_STEPS {
						Unit::ai_do_go_to(cx, unit);
						steps += 1;
						if moves_left_now(cx.gs, unit) == 0 {
							break;
						}
					}
					if steps >= MOST_STEPS {
						cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
					}
				}
			} else {
				Unit::ai_do_go_to(cx, unit);
			}
		} else if orders == Unit::ROAD_TO || orders == Unit::RAILROAD_TO {
			Unit::ai_do_road_to(cx, unit);
		} else if orders == Unit::COLONY {
			Unit::ai_do_colony_to(cx, unit);
		} else if orders == Unit::IRRIGATE {
			Unit::ai_do_irrigate_city(cx, unit);
		} else if orders == Unit::BUILD_TRADE_NETWORK {
			Unit::ai_do_build_trade_network(cx, unit);
		} else if orders == Unit::CLEAR_FOREST {
			Unit::ai_do_clear_forest(cx, unit);
		} else if orders == Unit::CLEAR_JUNGLE {
			Unit::ai_do_clear_jungle(cx, unit);
		} else if orders == Unit::CLEAR_POLLUTION {
			Unit::ai_do_cleanup_pollution(cx, unit);
		} else if orders == Unit::IMPROVE_CITY {
			Unit::ai_do_improve_city(cx, unit);
		} else if orders == Unit::EXPLORE {
			if person_online(cx.gs) {
				while moves_left_now(cx.gs, unit) != 0 && cx.gs.units[unit].orders == Unit::EXPLORE
				{
					Unit::ai_do_explore(cx, unit);
				}
			} else {
				Unit::ai_do_explore(cx, unit);
			}
		} else if orders == Unit::HEAL {
			Unit::ai_do_heal(cx, unit);
		} else if orders == Unit::FIND_SAFETY {
			let mut flees = false;
			if !Unit::ai_being_protected(cx.gs, unit) {
				let gs = &mut *cx.gs;
				let unit_data = &gs.units[unit];
				let (owner, x, y) = (unit_data.owner, unit_data.x, unit_data.y);
				let bold = Unit::has_ability(gs, unit, 0x11)
					|| scenario::unit_type(gs, unit_data.r#type).ai_strategies & 1 << 13 != 0;
				let mut found = 0;
				flees = Leader::ai_check_for_enemy(
					gs, owner, x as u32, y as u32, true, !bold, false, true, false, 0x51,
					&mut found,
				) as u8
					!= 0;
			}
			if flees {
				Unit::ai_do_go_to_nearest_city(cx, unit);
			} else {
				give_orders(cx, unit, Unit::FORTIFIED);
			}
		} else if orders == Unit::GO_TO_NEAREST_CITY {
			Unit::ai_do_go_to_nearest_city(cx, unit);
		} else if orders == Unit::PILLAGE_GOODS {
			Unit::ai_do_pillage_goods(cx, unit);
		} else if orders == Unit::AUTO_BOMBARD {
			Unit::ai_do_auto_bombard(cx, unit);
		} else if orders == Unit::AUTO_AIR_BOMBARD || orders == Unit::AUTO_PRECISION_STRIKE {
			let unit_data = &cx.gs.units[unit];
			let (bx, by) = (unit_data.bombard_x, unit_data.bombard_y);
			let holder = holder_at(cx.gs, bx, by, -1, true);
			let aimed = if orders == Unit::AUTO_AIR_BOMBARD {
				Unit::valid_artillery_target(cx.gs, unit, bx, by)
			} else {
				Unit::valid_precision_bombing_target(cx.gs, unit, bx, by)
			};
			let owner = cx.gs.units[unit].owner;
			if !aimed || (holder != -1 && player(cx.gs, owner as u32).at_war[holder as usize] == 0)
			{
				give_orders(cx, unit, Unit::NO_ORDERS);
			} else if orders == Unit::AUTO_AIR_BOMBARD {
				Unit::bombard(cx, unit, bx, by);
			} else {
				Unit::precision_bomb(cx, unit, bx, by);
			}
		} else if orders == Unit::EXHAUSTED {
			give_orders(cx, unit, Unit::NO_ORDERS);
		}
		!alive_now(cx.gs, unit)
	}

	pub fn ai_has_healthy_protector_closer_than(
		gs: &mut GameState,
		unit: UnitRef,
		other: Option<UnitRef>,
	) -> bool {
		let other = other.expect("the unit its escorts are weighed against");
		let mut cursor = 0;
		let wanted = Unit::ai_max_num_protectors(gs, unit);
		let spread = |dx: i32, dy: i32| {
			let longer = if dx > dy { dx } else { dy };
			let shorter = if dx > dy { dy } else { dx };
			longer - ((dx + dy) / 2 - shorter + 1) / 2
		};
		let map = &gs.scenario.map;
		let (unit_data, other_unit) = (&gs.units[unit], &gs.units[other]);
		let across = wrapping_abs(map.distance_x(unit_data.x, other_unit.x));
		let reach = spread(
			across,
			wrapping_abs(map.distance_y(unit_data.y, other_unit.y)),
		);
		let hit_points = |gs: &GameState, e: UnitRef| {
			let v = Unit::max_hit_points(gs, e) - gs.units[e].damage;
			v.clamp(0, MOST_POINTS)
		};
		let bonus_of = |gs: &mut GameState, e: UnitRef| -> i32 {
			if let Some(army) = Unit::containing_army(gs, e) {
				return Unit::fortification_bonus(gs, army);
			}
			let eu = &gs.units[e];
			if scenario::unit_type(gs, eu.r#type).unit_class != UnitPrototype::LAND {
				return 0;
			}
			if gs.tiles[crate::state::map::tile_at(gs, eu.x, eu.y)].is_water() {
				return 0;
			}
			if eu.orders != Unit::FORTIFIED || Unit::moves_left(gs, e) <= 0 {
				return 0;
			}
			gs.scenario.rules.fortification_defence_bonus
		};
		let strength = |gs: &GameState, e: UnitRef, hp: i32, bonus: i32| {
			((Unit::defence_strength(gs, e) as u32)
				.wrapping_mul((bonus + 100) as u32)
				.wrapping_mul(hp as u32) as i32)
				/ 100
		};
		let mut strong = 0;
		let mut id = gs.units[unit].next_protector(&mut cursor, true);
		while id != -1 {
			if let Some(e) = find_unit(gs, id)
				&& e != other
			{
				let map = &gs.scenario.map;
				let (unit_data, eu) = (&gs.units[unit], &gs.units[e]);
				let mut dx = wrapping_abs(unit_data.x - eu.x);
				if map.wrap_flags & Civ3World::WRAPS_X != 0 && dx > map.width / 2 {
					dx = map.width - dx;
				}
				if spread(
					wrapping_abs(dx),
					wrapping_abs(map.distance_y(unit_data.y, eu.y)),
				) <= reach
				{
					let their_hp = hit_points(gs, e);
					let their_bonus = bonus_of(gs, e);
					let own_hp = hit_points(gs, unit);
					let own_bonus = bonus_of(gs, unit);
					let own = strength(gs, unit, own_hp, own_bonus);
					let theirs = strength(gs, e, their_hp, their_bonus);
					if !BattleManager::is_best_defensive_unit(gs, unit, own, Some(e), theirs, true)
					{
						strong += 1;
						if strong > wanted {
							return true;
						}
					}
				}
			}
			id = gs.units[unit].next_protector(&mut cursor, false);
		}
		false
	}

	pub fn ai_single_move(cx: &mut Cx<'_>, unit: UnitRef, pass: i32) {
		const STRATEGY: [u8; 12] = [16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4];
		const NAVAL: u32 = 1 << 9 | 1 << 10 | 1 << 17;
		if pass as u32 > 14 {
			return;
		}
		let prototype = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies;
		let take = if pass < 12 {
			prototype >> STRATEGY[pass as usize] & 1 != 0
		} else if pass == 12 {
			prototype & NAVAL == 0
		} else if pass == 13 {
			prototype & NAVAL != 0
		} else {
			true
		};
		if take {
			Unit::ai_take_turn(cx, unit);
		}
	}

	/// Its orders: the vtable's turn (ai_take_turn), standing orders and carrying
	/// out of its orders (whether it has no hit points left), the orders'
	/// handlers, and the vtable's ai_has_healthy_protector_closer_than. (0x00467571)
	pub fn ai_take_turn(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut first_cursor = 0;
		let mut cursor = 0;
		if cx.gs.units[unit].stack_move != 0 {
			if is_multiplayer(cx.gs) && moves_left_now(cx.gs, unit) == 0 {
				return;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.units[unit].path_length = 0;
				forget_search(cx.gs);
			}
			if cx.gs.units[unit].protected_unit() == -1 {
				return Unit::ai_do_stack_go_to(cx, unit);
			}
			let escorted = cx.gs.units[unit].protected_unit();
			let mut head = find_unit(cx.gs, escorted).expect("the unit a group's unit escorts");
			while cx.gs.units[head].protected_unit() != -1 {
				let escorted = cx.gs.units[head].protected_unit();
				head = find_unit(cx.gs, escorted).expect("the unit a group's unit escorts");
			}
			Unit::ai_take_turn(cx, head);
			return;
		}
		if !by_hand(cx.gs, unit) {
			let unit_data = &cx.gs.units[unit];
			let orders = unit_data.orders;
			if orders == Unit::GO_TO_NEAREST_CITY
				|| ((orders == Unit::FORTIFIED || orders == Unit::AIR_SUPERIORITY)
					&& (unit_data.container == -1
						|| scenario::unit_type(cx.gs, unit_data.r#type).unit_class
							== UnitPrototype::AIR))
			{
				give_orders(cx, unit, Unit::NO_ORDERS);
			}
		}
		let orders = cx.gs.units[unit].orders;
		if orders != Unit::FORTIFIED && orders != Unit::AIR_SUPERIORITY {
			let mut id = cx.gs.units[unit].next_protector(&mut first_cursor, true);
			while id != -1 {
				if let Some(e) = find_unit(cx.gs, id) {
					Unit::ai_take_turn(cx, e);
				}
				id = cx.gs.units[unit].next_protector(&mut first_cursor, false);
			}
		}
		let mut last = -1;
		let owner = cx.gs.units[unit].owner;
		if player_is_human(cx.gs, player(cx.gs, owner as u32).id)
			&& cx.gs.units[unit].protected_unit() == -1
		{
			last = tile_index(cx.gs, unit);
			clear_visits(cx.gs, last);
		}
		cx.gs.units[unit].path_length = 0;
		let mut terraformers = 0;
		let mut steps = 0;
		loop {
			let orders = cx.gs.units[unit].orders;
			if orders == Unit::FORTIFIED || orders == Unit::AIR_SUPERIORITY {
				return;
			}
			let left = Unit::max_move_points(cx.gs, unit) - cx.gs.units[unit].moves_used;
			if left <= 0 {
				return;
			}
			if !alive_now(cx.gs, unit) {
				return;
			}
			if is_multiplayer(cx.gs) && cx.gs.units[unit].network_ready == 0 {
				return;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.units[unit].path_length = 0;
			}
			forget_search(cx.gs);
			if cx.gs.units[unit].orders == Unit::NO_ORDERS {
				if by_hand(cx.gs, unit) {
					return;
				}
				if Unit::ai_move(cx, unit) {
					return;
				}
				if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies
					& 1 << TERRAFORM
					!= 0
				{
					terraformers += 1;
				}
			} else if Unit::ai_action(cx, unit) {
				return;
			}
			let mut id = cx.gs.units[unit].next_protector(&mut cursor, true);
			while id != -1 {
				if let Some(e) = find_unit(cx.gs, id) {
					Unit::ai_take_turn(cx, e);
				}
				id = cx.gs.units[unit].next_protector(&mut cursor, false);
			}
			if last != -1 {
				let at = tile_index(cx.gs, unit);
				if at != last {
					let visits_wanted =
						if by_hand(cx.gs, unit) && cx.gs.units[unit].orders == Unit::NO_ORDERS {
							1
						} else {
							2
						};
					if visits(cx.gs)[at as usize] == visits_wanted {
						Unit::wake(cx, unit);
					}
					visits(cx.gs)[at as usize] += 1;
					last = at;
				}
			}
			steps += 1;
			if steps > MOST_STEPS || terraformers > MOST_TERRAFORM {
				return;
			}
		}
	}

	pub fn ai_do_go_to(cx: &mut Cx<'_>, unit: UnitRef) {
		let flags = go_to_search(cx.gs, unit);
		let step = go_to_step(cx, unit, flags);
		if step > 0 {
			if Unit::ai_move_unit(cx, unit, step, false) == 0 {
				let unit_data = &cx.gs.units[unit];
				if unit_data.x == unit_data.goto_x && unit_data.y == unit_data.goto_y {
					give_orders(cx, unit, Unit::NO_ORDERS);
				}
				return;
			}
			if !alive_now(cx.gs, unit) {
				return;
			}
		}
		give_orders(cx, unit, Unit::NO_ORDERS);
	}

	pub fn ai_do_stack_go_to(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut cursor = 0;
		let mut last = tile_index(cx.gs, unit);
		clear_visits(cx.gs, last);
		cx.gs.units[unit].path_length = 0;
		loop {
			forget_search(cx.gs);
			let mut moving = moves_left_now(cx.gs, unit) > 0;
			let mut any;
			if moving {
				let mut e = unit;
				while cx.gs.units[e].has_protectors() {
					e = first_protector(cx.gs, e, &mut cursor)
						.expect("a protector of a group's unit");
					moving = moves_left_now(cx.gs, e) > 0;
					if !moving {
						break;
					}
				}
			}
			let mut again = moving;
			let flags = go_to_search(cx.gs, unit);
			let step = go_to_step(cx, unit, flags);
			if step == 0 {
				break;
			}
			any = true;
			let mut e = Some(unit);
			while let Some(at) = e {
				let mut leaving = None;
				if moving {
					if Unit::ai_move_unit(cx, at, step, false) != 0 {
						leaving = Some(at);
					}
				} else {
					cx.gs.units[at].moves_used = Unit::max_move_points(cx.gs, at);
				}
				if is_multiplayer(cx.gs) && !moving {
					let mark = if at == unit {
						cx.gs.units[at].id + MOVED_ID_MARK
					} else {
						0
					};
					cx.ui.send_unit_upkeep(cx.gs, cx.es, at, mark);
				}
				e = if cx.gs.units[at].has_protectors() {
					first_protector(cx.gs, at, &mut cursor)
				} else {
					None
				};
				if let Some(leaving) = leaving {
					Unit::remove_from_stack(cx, leaving);
				}
			}
			let at = tile_index(cx.gs, unit);
			if at != last {
				if visits(cx.gs)[at as usize] == 1 {
					any = false;
					again = false;
				}
				visits(cx.gs)[at as usize] += 1;
				last = at;
			}
			if !again {
				let unit_data = &cx.gs.units[unit];
				if any && (unit_data.goto_x != unit_data.x || unit_data.goto_y != unit_data.y) {
					return;
				}
				break;
			}
		}
		if alive_now(cx.gs, unit) {
			give_orders(cx, unit, Unit::NO_ORDERS);
		}
	}

	pub fn ai_do_road_to(cx: &mut Cx<'_>, unit: UnitRef) {
		let can = |cx: &mut Cx<'_>, job: i32| {
			let unit_data = &cx.gs.units[unit];
			let (owner, x, y) = (unit_data.owner, unit_data.x, unit_data.y);
			Leader::can_terraform(cx, owner, job, x, y, false) || cx.gs.units[unit].job == job
		};
		let orders = cx.gs.units[unit].orders;
		if orders == Unit::ROAD_TO || orders == Unit::RAILROAD_TO {
			if can(cx, ROAD_JOB) {
				return Unit::ai_do_terraform(cx, unit, ROAD_JOB);
			}
			if orders == Unit::RAILROAD_TO && can(cx, RAILROAD_JOB) {
				return Unit::ai_do_terraform(cx, unit, RAILROAD_JOB);
			}
		}
		let step = go_to_step(cx, unit, ROAD_FLAGS);
		step_on(cx, unit, step);
	}

	/// Original barricade check at 0x00462180 is unreachable (requires y ==
	/// goto_y when y != goto_y).
	pub fn ai_do_colony_to(cx: &mut Cx<'_>, unit: UnitRef) {
		let unit_data = &cx.gs.units[unit];
		if Civ3World::colony_blocked(cx.gs, unit_data.goto_x, unit_data.goto_y, unit_data.owner)
			!= 0
		{
			return give_orders(cx, unit, Unit::NO_ORDERS);
		}
		let (x, y) = (unit_data.x, unit_data.y);
		if x == unit_data.goto_x && y == unit_data.goto_y {
			let owner = unit_data.owner;
			if !player_is_human(cx.gs, player(cx.gs, owner as u32).id)
				&& (can_do_job(cx, unit, FORTRESS_JOB, x, y)
					|| cx.gs.units[unit].job == FORTRESS_JOB)
			{
				return Unit::ai_do_terraform(cx, unit, FORTRESS_JOB);
			}
			Unit::build_colony(cx, unit);
			return;
		}
		if can_do_job(cx, unit, ROAD_JOB, x, y) || cx.gs.units[unit].job == ROAD_JOB {
			return Unit::ai_do_terraform(cx, unit, ROAD_JOB);
		}
		if can_do_job(cx, unit, RAILROAD_JOB, x, y) || cx.gs.units[unit].job == RAILROAD_JOB {
			return Unit::ai_do_terraform(cx, unit, RAILROAD_JOB);
		}
		let step = go_to_step(cx, unit, ROAD_FLAGS);
		step_on(cx, unit, step);
	}

	/// A colony of its owner's built at its place, and the unit gone.
	/// (0x005b36e0)
	pub fn build_colony(cx: &mut Cx<'_>, unit: UnitRef) {
		let unit_data = &cx.gs.units[unit];
		let (owner, x, y) = (unit_data.owner, unit_data.x, unit_data.y);
		Leader::init_colony(cx, owner, x, y, -1, true);
		if cx.ui.unit_on_screen(cx.gs, unit, 0, 0) {
			let index = tile_index(cx.gs, unit);
			let t = cx.gs.scenario.map.tile(cx.gs, index);
			let viewer = player(cx.gs, cx.ui.screen_player() as u32);
			if cx.gs.tiles[t].explored & 1u32 << (viewer.id as u32 & 0x1f) != 0 {
				cx.ui.redraw_map();
			}
		}
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}
}
