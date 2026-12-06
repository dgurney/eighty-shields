//! A unit's turn loop, its orders' dispatch, its movement orders, and its
//! escorts' check.

use civ3_base::x86::wrapping_abs;

use crate::biq::unit_type::UnitType;
use crate::biq::worker_job::WorkerJob;
use crate::fighter::Fighter;
use crate::map::Map;
use crate::map::occupancy::holder_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

const fortress_job: i32 = WorkerJob::fortress;
const road_job: i32 = WorkerJob::road;
const railroad_job: i32 = WorkerJob::railroad;
const go_to_flags: u32 = 0x101;
const by_hand_flag: u32 = 0x2000;
const road_flags: u32 = 0x143;
const terraform: u32 = 12;
const most_steps: i32 = 0x100;
const most_terraform: i32 = 4;
const most_points: i32 = 9999;
const moved_id_mark: i32 = 0x7a120;

fn by_hand(gs: &GameState, u: UnitRef) -> bool {
	player_is_human(gs, player(gs, gs.units[u].owner as u32).id) && gs.units[u].automated == 0
}

fn moves_left_now(gs: &GameState, u: UnitRef) -> i32 {
	let v = Unit::max_move_points(gs, u) - gs.units[u].moves_used;
	v.clamp(0, most_points)
}
fn alive_now(gs: &GameState, u: UnitRef) -> bool {
	Unit::max_hit_points(gs, u) - gs.units[u].damage > 0
}
fn give_orders(cx: &mut Cx<'_>, u: UnitRef, state: i32) {
	Unit::set_state(cx, u, state);
}

fn tile_index(gs: &GameState, u: UnitRef) -> i32 {
	let map = &gs.scenario.map;
	let unit = &gs.units[u];
	(((map.width >> 1) as u32)
		.wrapping_mul(unit.y as u32)
		.wrapping_add((unit.x as u32 & 0xFFFF) >> 1)
		& 0xFFFF) as i32
}

fn forget_search(gs: &mut GameState) {
	let net = &mut gs.trade_net;
	net.key_unit = None;
	net.key_flags = 0;
	net.key_x = -1;
	net.key_y = -1;
	net.key_player = -1;
}

fn visits(gs: &mut GameState) -> &mut [i32] {
	gs.trade_net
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

fn go_to_step(cx: &mut Cx<'_>, u: UnitRef, flags: u32) -> i32 {
	let step = Unit::pop_next_move(cx, u) as i8;
	if step != 0 {
		return i32::from(step);
	}
	let unit = &cx.gs.units[u];
	let (x, y, to_x, to_y, owner) = (unit.x, unit.y, unit.goto_x, unit.goto_y, unit.owner);
	TradeNet::set_unit_path(cx, x, y, to_x, to_y, Some(u), owner, flags, None)
}
fn go_to_search(gs: &GameState, u: UnitRef) -> u32 {
	go_to_flags | if by_hand(gs, u) { by_hand_flag } else { 0 }
}
fn can_do_job(cx: &mut Cx<'_>, u: UnitRef, job: i32, x: i32, y: i32) -> bool {
	let owner = cx.gs.units[u].owner;
	Player::can_do_worker_job(cx, owner, job, x, y, false)
}

fn step_on(cx: &mut Cx<'_>, u: UnitRef, step: i32) {
	if step > 0 {
		if Unit::step(cx, u, step, false) == 0 {
			return;
		}
		if !alive_now(cx.gs, u) {
			return;
		}
	}
	give_orders(cx, u, Unit::no_orders);
}

/// The next escorter of `e` from the start of its escorters.
fn first_escorter(gs: &mut GameState, e: UnitRef, cursor: &mut i32) -> Option<UnitRef> {
	let id = gs.units[e].next_escorter(cursor, true);
	find_unit(gs, id)
}

impl Unit {
	pub fn carry_out_orders(cx: &mut Cx<'_>, unit: UnitRef) -> u8 {
		let person_online = |gs: &GameState| {
			is_multiplayer(gs) && player_is_human(gs, player(gs, gs.units[unit].owner as u32).id)
		};
		let state = cx.gs.units[unit].state;
		if (Unit::first_job..=Unit::last_job).contains(&state) {
			Unit::work_simple_job(cx, unit, state - Unit::first_job);
		} else if state == Unit::go_to {
			if person_online(cx.gs) {
				if moves_left_now(cx.gs, unit) != 0 {
					let mut steps = 0;
					while cx.gs.units[unit].state == Unit::go_to && steps < most_steps {
						Unit::go_to_turn(cx, unit);
						steps += 1;
						if moves_left_now(cx.gs, unit) == 0 {
							break;
						}
					}
					if steps >= most_steps {
						cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
					}
				}
			} else {
				Unit::go_to_turn(cx, unit);
			}
		} else if state == Unit::road_to || state == Unit::railroad_to {
			Unit::road_to_tile(cx, unit);
		} else if state == Unit::colony {
			Unit::colony_turn(cx, unit);
		} else if state == Unit::irrigate {
			Unit::auto_irrigate(cx, unit);
		} else if state == Unit::trade_routes {
			Unit::auto_trade_routes(cx, unit);
		} else if state == Unit::clear_forest {
			Unit::auto_clear_forest(cx, unit);
		} else if state == Unit::clear_swamp {
			Unit::auto_clear_swamp(cx, unit);
		} else if state == Unit::clear_pollution {
			Unit::auto_clear_pollution(cx, unit);
		} else if state == Unit::city_tiles {
			Unit::auto_city_tiles(cx, unit);
		} else if state == Unit::explore {
			if person_online(cx.gs) {
				while moves_left_now(cx.gs, unit) != 0 && cx.gs.units[unit].state == Unit::explore {
					Unit::explore_turn(cx, unit);
				}
			} else {
				Unit::explore_turn(cx, unit);
			}
		} else if state == Unit::heal {
			Unit::go_heal(cx, unit);
		} else if state == Unit::fleeing {
			let mut flees = false;
			if Unit::escorter_here(cx.gs, unit) == 0 {
				let gs = &mut *cx.gs;
				let u = &gs.units[unit];
				let (owner, x, y) = (u.owner, u.x, u.y);
				let bold = Unit::has_ability(gs, unit, 0x11)
					|| scenario::unit_type(gs, u.r#type).ai_strategies & 1 << 13 != 0;
				let mut found = 0;
				flees = Player::find_enemy_near(
					gs, owner, x as u32, y as u32, true, !bold, false, true, false, 0x51,
					&mut found,
				) as u8
					!= 0;
			}
			if flees {
				Unit::flee(cx, unit);
			} else {
				give_orders(cx, unit, Unit::fortified);
			}
		} else if state == Unit::fleeing_1d {
			Unit::flee(cx, unit);
		} else if state == Unit::raiding {
			Unit::raid(cx, unit);
		} else if state == Unit::auto_bombard {
			Unit::auto_bombard_turn(cx, unit);
		} else if state == Unit::auto_air_bombard || state == Unit::auto_precision_strike {
			let u = &cx.gs.units[unit];
			let (bx, by) = (u.bombard_x, u.bombard_y);
			let holder = holder_at(cx.gs, bx, by, -1, true);
			let aimed = if state == Unit::auto_air_bombard {
				Unit::check_bombard_target(cx.gs, unit, bx, by)
			} else {
				Unit::check_precision_strike_target(cx.gs, unit, bx, by)
			};
			let owner = cx.gs.units[unit].owner;
			if !aimed || (holder != -1 && player(cx.gs, owner as u32).at_war[holder as usize] == 0)
			{
				give_orders(cx, unit, Unit::no_orders);
			} else if state == Unit::auto_air_bombard {
				Unit::bombard(cx, unit, bx, by);
			} else {
				Unit::precision_strike(cx, unit, bx, by);
			}
		} else if state == Unit::exhausted {
			give_orders(cx, unit, Unit::no_orders);
		}
		u8::from(!alive_now(cx.gs, unit))
	}

	pub fn has_strong_escorts(gs: &mut GameState, unit: UnitRef, other: Option<UnitRef>) -> u8 {
		let other = other.expect("the unit its escorts are weighed against");
		let mut cursor = 0;
		let wanted = Unit::escorts_needed(gs, unit);
		let spread = |dx: i32, dy: i32| {
			let longer = if dx > dy { dx } else { dy };
			let shorter = if dx > dy { dy } else { dx };
			longer - ((dx + dy) / 2 - shorter + 1) / 2
		};
		let map = &gs.scenario.map;
		let (u, o) = (&gs.units[unit], &gs.units[other]);
		let across = wrapping_abs(map.distance_x(u.x, o.x));
		let reach = spread(across, wrapping_abs(map.distance_y(u.y, o.y)));
		let hit_points = |gs: &GameState, e: UnitRef| {
			let v = Unit::max_hit_points(gs, e) - gs.units[e].damage;
			v.clamp(0, most_points)
		};
		let bonus_of = |gs: &mut GameState, e: UnitRef| -> i32 {
			if let Some(army) = Unit::containing_army(gs, e) {
				return Unit::fortification_bonus(gs, army);
			}
			let eu = &gs.units[e];
			if scenario::unit_type(gs, eu.r#type).unit_class != UnitType::land {
				return 0;
			}
			if gs.tiles[crate::state::map::tile_at(gs, eu.x, eu.y)].is_water() != 0 {
				return 0;
			}
			if eu.state != Unit::fortified || Unit::moves_left(gs, e) <= 0 {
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
		let mut id = gs.units[unit].next_escorter(&mut cursor, true);
		while id != -1 {
			if let Some(e) = find_unit(gs, id)
				&& e != other
			{
				let map = &gs.scenario.map;
				let (u, eu) = (&gs.units[unit], &gs.units[e]);
				let mut dx = wrapping_abs(u.x - eu.x);
				if map.wrap_flags & Map::wraps_x != 0 && dx > map.width / 2 {
					dx = map.width - dx;
				}
				if spread(wrapping_abs(dx), wrapping_abs(map.distance_y(u.y, eu.y))) <= reach {
					let their_hp = hit_points(gs, e);
					let their_bonus = bonus_of(gs, e);
					let own_hp = hit_points(gs, unit);
					let own_bonus = bonus_of(gs, unit);
					let own = strength(gs, unit, own_hp, own_bonus);
					let theirs = strength(gs, e, their_hp, their_bonus);
					if !Fighter::prefer_defender(gs, unit, own, Some(e), theirs, true) {
						strong += 1;
						if strong > wanted {
							return 1;
						}
					}
				}
			}
			id = gs.units[unit].next_escorter(&mut cursor, false);
		}
		0
	}

	pub fn standing_orders(cx: &mut Cx<'_>, unit: UnitRef, pass: i32) {
		const strategy: [u8; 12] = [16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4];
		const naval: u32 = 1 << 9 | 1 << 10 | 1 << 17;
		if pass as u32 > 14 {
			return;
		}
		let s = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies;
		let take = if pass < 12 {
			s >> strategy[pass as usize] & 1 != 0
		} else if pass == 12 {
			s & naval == 0
		} else if pass == 13 {
			s & naval != 0
		} else {
			true
		};
		if take {
			Unit::take_turn(cx, unit);
		}
	}

	/// Its orders: the vtable's turn (take_turn), standing orders and carrying
	/// out of its orders (whether it has no hit points left), the orders'
	/// handlers, and the vtable's has_strong_escorts. (0x00467571)
	pub fn take_turn(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut first_cursor = 0;
		let mut cursor = 0;
		if cx.gs.units[unit].group_move != 0 {
			if is_multiplayer(cx.gs) && moves_left_now(cx.gs, unit) == 0 {
				return;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.units[unit].path_length = 0;
				forget_search(cx.gs);
			}
			if cx.gs.units[unit].escorted_unit() == -1 {
				return Unit::group_turn(cx, unit);
			}
			let escorted = cx.gs.units[unit].escorted_unit();
			let mut head = find_unit(cx.gs, escorted).expect("the unit a group's unit escorts");
			while cx.gs.units[head].escorted_unit() != -1 {
				let escorted = cx.gs.units[head].escorted_unit();
				head = find_unit(cx.gs, escorted).expect("the unit a group's unit escorts");
			}
			Unit::take_turn(cx, head);
			return;
		}
		if !by_hand(cx.gs, unit) {
			let u = &cx.gs.units[unit];
			let state = u.state;
			if state == Unit::fleeing_1d
				|| ((state == Unit::fortified || state == Unit::sentry)
					&& (u.container == -1
						|| scenario::unit_type(cx.gs, u.r#type).unit_class == UnitType::air))
			{
				give_orders(cx, unit, Unit::no_orders);
			}
		}
		let state = cx.gs.units[unit].state;
		if state != Unit::fortified && state != Unit::sentry {
			let mut id = cx.gs.units[unit].next_escorter(&mut first_cursor, true);
			while id != -1 {
				if let Some(e) = find_unit(cx.gs, id) {
					Unit::take_turn(cx, e);
				}
				id = cx.gs.units[unit].next_escorter(&mut first_cursor, false);
			}
		}
		let mut last = -1;
		let owner = cx.gs.units[unit].owner;
		if player_is_human(cx.gs, player(cx.gs, owner as u32).id)
			&& cx.gs.units[unit].escorted_unit() == -1
		{
			last = tile_index(cx.gs, unit);
			clear_visits(cx.gs, last);
		}
		cx.gs.units[unit].path_length = 0;
		let mut terraformers = 0;
		let mut steps = 0;
		loop {
			let state = cx.gs.units[unit].state;
			if state == Unit::fortified || state == Unit::sentry {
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
			if cx.gs.units[unit].state == Unit::no_orders {
				if by_hand(cx.gs, unit) {
					return;
				}
				if Unit::ai_dispatch(cx, unit) {
					return;
				}
				if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).ai_strategies
					& 1 << terraform
					!= 0
				{
					terraformers += 1;
				}
			} else if Unit::carry_out_orders(cx, unit) != 0 {
				return;
			}
			let mut id = cx.gs.units[unit].next_escorter(&mut cursor, true);
			while id != -1 {
				if let Some(e) = find_unit(cx.gs, id) {
					Unit::take_turn(cx, e);
				}
				id = cx.gs.units[unit].next_escorter(&mut cursor, false);
			}
			if last != -1 {
				let at = tile_index(cx.gs, unit);
				if at != last {
					let visits_wanted =
						if by_hand(cx.gs, unit) && cx.gs.units[unit].state == Unit::no_orders {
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
			if steps > most_steps || terraformers > most_terraform {
				return;
			}
		}
	}

	pub fn go_to_turn(cx: &mut Cx<'_>, unit: UnitRef) {
		let flags = go_to_search(cx.gs, unit);
		let step = go_to_step(cx, unit, flags);
		if step > 0 {
			if Unit::step(cx, unit, step, false) == 0 {
				let u = &cx.gs.units[unit];
				if u.x == u.goto_x && u.y == u.goto_y {
					give_orders(cx, unit, Unit::no_orders);
				}
				return;
			}
			if !alive_now(cx.gs, unit) {
				return;
			}
		}
		give_orders(cx, unit, Unit::no_orders);
	}

	pub fn group_turn(cx: &mut Cx<'_>, unit: UnitRef) {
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
				while cx.gs.units[e].has_escorters() {
					e = first_escorter(cx.gs, e, &mut cursor)
						.expect("an escorter of a group's unit");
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
					if Unit::step(cx, at, step, false) != 0 {
						leaving = Some(at);
					}
				} else {
					cx.gs.units[at].moves_used = Unit::max_move_points(cx.gs, at);
				}
				if is_multiplayer(cx.gs) && !moving {
					let mark = if at == unit {
						cx.gs.units[at].id + moved_id_mark
					} else {
						0
					};
					cx.ui.send_unit_moved(cx.gs, cx.es, at, mark);
				}
				e = if cx.gs.units[at].has_escorters() {
					first_escorter(cx.gs, at, &mut cursor)
				} else {
					None
				};
				if let Some(leaving) = leaving {
					Unit::leave_group(cx, leaving);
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
				let u = &cx.gs.units[unit];
				if any && (u.goto_x != u.x || u.goto_y != u.y) {
					return;
				}
				break;
			}
		}
		if alive_now(cx.gs, unit) {
			give_orders(cx, unit, Unit::no_orders);
		}
	}

	pub fn road_to_tile(cx: &mut Cx<'_>, unit: UnitRef) {
		let can = |cx: &mut Cx<'_>, job: i32| {
			let u = &cx.gs.units[unit];
			let (owner, x, y) = (u.owner, u.x, u.y);
			Player::can_do_worker_job(cx, owner, job, x, y, false) || cx.gs.units[unit].job == job
		};
		let state = cx.gs.units[unit].state;
		if state == Unit::road_to || state == Unit::railroad_to {
			if can(cx, road_job) {
				return Unit::work_simple_job(cx, unit, road_job);
			}
			if state == Unit::railroad_to && can(cx, railroad_job) {
				return Unit::work_simple_job(cx, unit, railroad_job);
			}
		}
		let step = go_to_step(cx, unit, road_flags);
		step_on(cx, unit, step);
	}

	/// Original barricade check at 0x00462180 is unreachable (requires y ==
	/// goto_y when y != goto_y).
	pub fn colony_turn(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = &cx.gs.units[unit];
		if Map::colony_blocked(cx.gs, u.goto_x, u.goto_y, u.owner) != 0 {
			return give_orders(cx, unit, Unit::no_orders);
		}
		let (x, y) = (u.x, u.y);
		if x == u.goto_x && y == u.goto_y {
			let owner = u.owner;
			if !player_is_human(cx.gs, player(cx.gs, owner as u32).id)
				&& (can_do_job(cx, unit, fortress_job, x, y)
					|| cx.gs.units[unit].job == fortress_job)
			{
				return Unit::work_simple_job(cx, unit, fortress_job);
			}
			Unit::build_colony(cx, unit);
			return;
		}
		if can_do_job(cx, unit, road_job, x, y) || cx.gs.units[unit].job == road_job {
			return Unit::work_simple_job(cx, unit, road_job);
		}
		if can_do_job(cx, unit, railroad_job, x, y) || cx.gs.units[unit].job == railroad_job {
			return Unit::work_simple_job(cx, unit, railroad_job);
		}
		let step = go_to_step(cx, unit, road_flags);
		step_on(cx, unit, step);
	}

	/// A colony of its owner's built at its place, and the unit gone.
	/// (0x005b36e0)
	pub fn build_colony(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = &cx.gs.units[unit];
		let (owner, x, y) = (u.owner, u.x, u.y);
		Player::add_colony(cx, owner, x, y, -1, true);
		if cx.ui.unit_on_screen(cx.gs, unit, 0, 0) {
			let index = tile_index(cx.gs, unit);
			let t = cx.gs.scenario.map.tile(cx.gs, index);
			let viewer = player(cx.gs, cx.ui.screen_player() as u32);
			if cx.gs.tiles[t].explored & 1u32 << (viewer.id as u32 & 0x1f) != 0 {
				cx.ui.redraw_map();
			}
		}
		Unit::despawn(cx, unit, 0, true, false, false, false, false, false);
	}
}
