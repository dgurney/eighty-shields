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

use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::fighter::Fighter;
use crate::game::Game;
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::labels;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{holder_at, occupier_at};
use crate::map::{Map, TileRef};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Player;
use crate::player::player_economy::split_treasury;
use crate::player::player_names::leader_title;
use crate::replay::Replay;
use crate::source_literals::str_noalliance_aggression;
use crate::state::game::player_is_human;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, map, player, scenario};
use crate::tile::MapBuilding;
use crate::trade_net::TradeNet;
use crate::unit::animation_queue as mp;
use crate::unit::unit_spawn::list_text;
use crate::unit::{TileHolders, Unit, UnitRef};

mod source_literals {
	civ3_base::string!(pub str_assassin_target = b"*** ASSASSIN TARGET ** : chosen during combat\n");
	civ3_base::string!(pub str_barbarian_attack = b"BARBARIAN_ATTACK");
	civ3_base::string!(pub str_colony_barbs = b"COLONY_BARBS");
	civ3_base::string!(pub str_colony_civ = b"COLONY_CIV");
	civ3_base::string!(pub str_declare_war = b"DECLARE_WAR");
	civ3_base::string!(pub str_they_capture_flag = b"THEY_CAPTURE_FLAG");
	civ3_base::string!(pub str_they_returned_flag = b"THEY_RETURNED_FLAG");
	civ3_base::string!(pub str_we_capture_flag = b"WE_CAPTURE_FLAG");
	civ3_base::string!(pub str_we_returned_flag = b"WE_RETURNED_FLAG");
}
use source_literals::*;

const none: u32 = 0xFFFF_FFFF;
const no_type: i32 = -1;
// The orders (Unit::State) that set_state treats apart: a go-to the screen
// player watches, a sentry, the automatic bombardments and strike it keeps
// without moves left, and the one it gives instead (no orders, its turn
// done [guess]).
const fortify: i32 = 1;
const turn_done: i32 = Unit::exhausted;
// The animations' kinds the moves queue (Animation::Kind): none, the idle
// one, and the camp's capture [guess: a victory].
const kind_none: i32 = 0;
const kind_idle: i32 = Animation::idle;
const kind_9: i32 = 9;
const most_points: i32 = 9999;
// The flags of the step's cost (trade_net::movement_cost) and of the path's
// check of the next step: the terrain's cost alone, with the zone's rules.
const step_cost_flags: u32 = 0x8000_0080;
const path_cost_flags: u32 = 0x8000_0000;
// The game's flags of the scenario's flags (capture the flag) and of the
// flags' return to a victory location (Game::flags) [guess: the names].
const capture_the_flag: u32 = 0x4000;
const return_the_flag: u32 = 0x20000;
// The small wonder flag that lets an army carry one more unit.
const carries_one_more: u32 = 4;
// The palace's upgrades that a taken camp and a battle earn its owner
// (palace_earn_upgrade) [guess: what they mark].
const palace_camp: u32 = 0x400_0000;
const palace_city_battle: u32 = 0x1000_0000;
// The difficulties up to which they do.
const camp_upgrade_difficulty: i32 = 4;
const battle_upgrade_difficulty: i32 = 1;
// The command a unit that stepped onto the main screen's view may be given
// (UnitType::Actions), for which the map redraws [guess: what it is].
const command_redraw: u32 = 0x2000_0002;
// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
const network_cleared: u32 = 0x0c;
const reveal_all: u32 = 0x08;
// The kinds of aggression a move counts against an owner
// (player_count_aggression) [guess: taking what is theirs].
const aggression_taken: u32 = 2;
// The replay's kind of a flag brought home.
const replay_flag: u32 = 8;
// The neighbour index's ring of a city's area (map_neighbor_index's last
// argument).
const city_ring: u32 = 0x15;
// The tiles a unit's sight changes on: the 49 within 3 of it.
const sight_tiles: i32 = 0x31;
// The keys that swap the preference of following a unit's move: caps lock
// on, shift down (Win32's VK_CAPITAL, VK_SHIFT).
const vk_capital: u32 = 0x14;
const vk_shift: u32 = 0x10;
// The status bit of a unit that has attacked this turn.
const has_attacked: u32 = 4;
// The worker job (TFRM) whose tech lets a unit take an enemy's airfield.
const airfield_job: u32 = 9;

fn tile(gs: &GameState, x: i32, y: i32) -> &crate::map::Tile {
	&gs.tiles[map::tile_at(gs, x, y)]
}

/// Whether a player sees (x, y) now, by the tile's bits of its units', its
/// buildings', its territory's and its air reconnaissance's sight.
fn sees(gs: &GameState, p: i32, x: i32, y: i32) -> bool {
	let t = tile(gs, x, y);
	let id = player(gs, p as u32).id as u32;
	(t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon) & bit(id as i32) != 0
}

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability for every ability: the unit's
/// type's, or the type of its army's units.
fn type_or_army_has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, u);
	if type_has(gs, gs.units[u].r#type, ability) {
		return true;
	}
	of_army != no_type && type_has(gs, of_army, ability)
}
fn has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, u, ability as i32)
}
fn inlined_moves_left(gs: &GameState, u: UnitRef) -> i32 {
	let left = Unit::max_move_points(gs, u) - gs.units[u].moves_used;
	left.clamp(0, most_points)
}

fn text_param(es: &mut EngineState, index: u32, text: &[u8]) {
	text_param_string(es, index, text, none as i32, none as i32);
}
fn popup_flags(gs: &GameState) -> u32 {
	if is_multiplayer(gs) {
		Popup::not_now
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
fn flag_player(gs: &GameState, u: UnitRef) -> i32 {
	let race = gs.units[u].captive_race;
	if race == -1 {
		return -1;
	}
	scenario::civilization(gs, i32::from(race)).player(gs) as i8 as i32
}

/// The treasury of player p, at its fields' players_ globals, anew.
fn set_gold(gs: &mut GameState, p: i32, total: i32) {
	let p = &mut gs.players[p as u32 as usize];
	split_treasury(&mut p.gold_key, &mut p.gold_rest, total);
}

/// The flag's reward to the unit's owner and its end: the game's gold and
/// score for a flag (Game's gold_for_capture and unknown_340[10]), and the
/// flag unit back at its civilization's capital where the setup's rule asks
/// it and a player plays that civilization.
fn flag_home(cx: &mut Cx<'_>, u: UnitRef) {
	let gs = &mut *cx.gs;
	let owner = gs.units[u].owner;
	let p = player(gs, owner as u32);
	let total = p.gold_rest + p.gold_key + gs.game.gold_for_capture;
	set_gold(gs, owner, total);
	let score = gs.game.unknown_340[10];
	let p = &mut gs.players[owner as u32 as usize];
	p.victory_points[0] += score;
	p.victory_points[3] += score;
	if gs.scenario.game_setup.respawn_flag_units == 1 {
		let r#type = gs.units[u].captive_type;
		let home = flag_player(gs, u);
		if home != -1 {
			Player::spawn_at_capital(cx, home, i32::from(r#type));
		}
	}
	let unit = &mut cx.gs.units[u];
	unit.captive_race = -1;
	unit.captive_type = -1;
}

/// The unit taken off its tile's list of units (the tile list's slots, by
/// the tile's `unit`), its slot freed; a unit not in the list empties it.
fn leave_tile(gs: &mut GameState, u: UnitRef, t: TileRef) {
	let id = gs.units[u].id;
	let first = gs.tiles[t].get_unit();
	let list = &mut gs.tile_units;
	let last = list.last;
	let Some(slots) = list.slots.as_mut() else {
		gs.tiles[t].unit = -1;
		return;
	};
	if first == -1 || first > last {
		gs.tiles[t].unit = -1;
		return;
	}
	let (mut at, mut before) = (first, -1);
	while slots[at as usize].unit != id {
		before = at;
		at = slots[at as usize].next;
		if at == -1 {
			gs.tiles[t].unit = -1;
			return;
		}
	}
	let next = slots[at as usize].next;
	if before == -1 {
		gs.tiles[t].unit = next;
	} else {
		slots[before as usize].next = next;
	}
	slots[at as usize].next = list.free_head;
	list.free_head = at;
	list.free_count += 1;
}

/// The city whose area a tile is in, or none.
fn area_city(gs: &GameState, t: TileRef) -> Option<CityRef> {
	find_city(gs, i32::from(gs.tiles[t].city_area))
}
fn is_enemy(gs: &GameState, city: CityRef, u: UnitRef) -> bool {
	Player::is_enemy_unit(gs, i32::from(gs.cities[city].owner), u) != 0
}

/// What a military unit's arrival or departure changes in the city on the
/// tile (x, y), under a government whose military police count
/// (Government+0x1ac): its happiness.
fn police(gs: &mut GameState, u: UnitRef, x: i32, y: i32) {
	if Unit::attack_strength(gs, u) <= 0 && Unit::defence_strength(gs, u) <= 0 {
		return;
	}
	let government = player(gs, gs.units[u].owner as u32).government;
	if scenario::government(gs, government).military_police_limit <= 0 {
		return;
	}
	let Some(city) = city_at(gs, x, y) else {
		return;
	};
	City::recompute_happiness(gs, city);
	City::assign_citizens(gs, city, 0);
}

/// The game's popup (shared) given `key`'s text, shown, and its record
/// ended.
fn show_shared(cx: &mut Cx<'_>, mut form: Popup, key: &[u8]) {
	let flags = popup_flags(cx.gs);
	form.text(cx, key, none as i32, None, flags);
	form.show(cx);
	form.release(cx);
}

/// The hit points left, from 0 to 9999, by which an escorter's attack is
/// weighed.
fn hp_left(gs: &GameState, u: UnitRef) -> i32 {
	let left = Unit::max_hit_points(gs, u) - gs.units[u].damage;
	left.clamp(0, most_points)
}
/// Whether an escorter on the unit's tile goes first: its attack by its hit
/// points above the unit's, with moves left (more than none, or more than
/// 9999 unclamped).
fn goes_first(gs: &GameState, v: UnitRef, u: UnitRef) -> bool {
	if gs.units[v].x != gs.units[u].x || gs.units[v].y != gs.units[u].y {
		return false;
	}
	let (mine, theirs) = (hp_left(gs, v), hp_left(gs, u));
	let ours = (Unit::attack_strength(gs, u) as u32).wrapping_mul(theirs as u32) as i32;
	let its = (Unit::attack_strength(gs, v) as u32).wrapping_mul(mine as u32) as i32;
	if its <= ours {
		return false;
	}
	let left = Unit::max_move_points(gs, v) - gs.units[v].moves_used;
	left >= 0 && (left > most_points || left > 0)
}

/// Whether a player's units are allies of the unit's owner by the
/// scenario's alliances.
fn allied(gs: &GameState, u: UnitRef, p: i32) -> bool {
	let setup = &gs.scenario.game_setup;
	let alliance = |q: i32| setup.civ_alliance(player(gs, q as u32).race);
	let owner = gs.units[u].owner;
	if alliance(owner) == 0 {
		return false;
	}
	let theirs = player(gs, p as u32).race;
	let ours = alliance(owner);
	setup.civ_alliance(theirs) == ours
}

/// Whether the screen player watches a move of the unit onto (x, y): the
/// debug bits that show everything (cleared of the network game's), its
/// sight of the unit's tile or of (x, y), or its military map of the owner.
fn watched(gs: &mut GameState, u: UnitRef, screen: i32, x: i32, y: i32) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !network_cleared;
	}
	let (ux, uy) = (gs.units[u].x, gs.units[u].y);
	gs.game.debug_bits & reveal_all == reveal_all
		|| Player::sees_tile(gs, screen, ux, uy)
		|| u8::from(Unit::owner_on_military_map_of(gs, u, screen)) != 0
		|| sees(gs, screen, x, y)
}

/// Whether any slot of its escorters holds an escorter.
fn has_escorter_ids(gs: &GameState, u: UnitRef) -> bool {
	gs.units[u].escorters.ids.items().iter().any(|&id| id != -1)
}

/// The screen's sight of a move from (x, y) to (to_x, to_y) marked on the
/// unit (its arrival into sight, or its departure out of it), around the
/// interface's gathering of the units it animates.
fn collect_moving(cx: &mut Cx<'_>, u: UnitRef, x: i32, y: i32, to_x: i32, to_y: i32) {
	let screen = cx.ui.screen_player();
	if sees(cx.gs, screen, to_x, to_y) {
		if !sees(cx.gs, screen, x, y) {
			cx.gs.units[u].unknown_24f = 1;
		}
	} else if sees(cx.gs, screen, x, y) {
		cx.gs.units[u].unknown_250 = 1;
	}
	cx.gs.units[u].unknown_1dc = 1;
	cx.ui.collect_units(cx.gs, cx.es);
}

/// The marks of collect_moving and the step's taken off again, and the
/// unit's animation idle.
fn end_moving(gs: &mut GameState, u: UnitRef) {
	let unit = &mut gs.units[u];
	unit.unknown_1dc = 0;
	unit.unknown_24f = 0;
	unit.unknown_250 = 0;
	unit.animation.unknown_186 = 0;
	unit.animation.queued_kind = kind_idle;
}

impl Unit {
	/// The vtable's step (slot 0x4c) and teleport (slot 0x50): for the screen
	/// player outside a network game, the check of the move
	/// (can_move_to_adjacent_tile, can_teleport_to), a war confirmed with the
	/// first holder there for its 9; then the first escorter on its tile that
	/// attacks harder, by its hit points, and has moves left goes first (for a
	/// teleport, where the city or telepad takes it), and the unit after it
	/// unless it fails. A fast step needs the game's ai_patrol.
	pub fn step(cx: &mut Cx<'_>, unit: UnitRef, direction: i32, fast: bool) -> i32 {
		let mut cursor = 0;
		let mut found = TileHolders::default();
		if fast && cx.gs.game.ai_patrol == 0 {
			return 0;
		}
		if !is_multiplayer(cx.gs) && cx.gs.units[unit].owner == cx.ui.screen_player() {
			let r = Unit::can_move_to_adjacent_tile(cx, unit, direction, false);
			if r == 9 {
				Unit::holders_toward(cx.gs, unit, direction, &mut found);
				if !Unit::confirm_war(cx, unit, found.holder, true) {
					return 1;
				}
			} else if r != 0 {
				return 1;
			}
		}
		if cx.gs.units[unit].group_move == 0 {
			let mut id = cx.gs.units[unit].next_escorter(&mut cursor, true);
			while id != -1 {
				if let Some(v) = find_unit(cx.gs, id)
					&& goes_first(cx.gs, v, unit)
				{
					if Unit::step_toward(cx, v, direction, fast, 0, false) != 0 {
						return 1;
					}
					return Unit::step_toward(cx, unit, direction, fast, 0, false);
				}
				id = cx.gs.units[unit].next_escorter(&mut cursor, false);
			}
		}
		Unit::step_toward(cx, unit, direction, fast, 0, false)
	}

	/// The city's teleport is asked of the unit, not of the escorter.
	pub fn teleport(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		telepad: Option<UnitRef>,
	) -> i32 {
		let mut cursor = 0;
		let mut found = TileHolders::default();
		let city = city_at(cx.gs, x, y);
		if !is_multiplayer(cx.gs) && cx.gs.units[unit].owner == cx.ui.screen_player() {
			let r = Unit::can_teleport_to(cx, unit, x, y);
			if r == 9 {
				Unit::holders_at(cx.gs, unit, &mut found, x, y);
				if !Unit::confirm_war(cx, unit, found.holder, true) {
					return 1;
				}
			} else if r != 0 {
				return 1;
			}
		}
		if cx.gs.units[unit].group_move == 0 {
			let mut id = cx.gs.units[unit].next_escorter(&mut cursor, true);
			while id != -1 {
				if let Some(v) = find_unit(cx.gs, id)
					&& goes_first(cx.gs, v, unit)
				{
					let by_city = city.is_some_and(|c| City::can_teleport(cx.gs, c, unit));
					let by_telepad =
						telepad.is_some_and(|t| Unit::can_carry_by_telepad(cx.gs, t, v));
					if by_city || by_telepad {
						if Unit::teleport_to(cx, v, x, y, telepad) != 0 {
							return 1;
						}
						return Unit::teleport_to(cx, unit, x, y, telepad);
					}
				}
				id = cx.gs.units[unit].next_escorter(&mut cursor, false);
			}
		}
		Unit::teleport_to(cx, unit, x, y, telepad)
	}

	/// Its orders (Unit::State), the go-to's destination and path, and its job
	/// cleared; without moves left outside a transport, orders other than none
	/// and 0x1f to 0x21 become 0x22, which leaves the rest. Ending a go-to the
	/// screen player watches ends its group's, and runs the effects' animation.
	/// The escortees' chain is walked to its end, and the group's units from
	/// there.
	pub fn set_state(cx: &mut Cx<'_>, unit: UnitRef, state: i32) {
		let mut at = 0;
		if cx.gs.units[unit].state == state {
			return;
		}
		// The moves left are asked twice, as the original asks them.
		if !is_multiplayer(cx.gs)
			&& state != Unit::no_orders
			&& inlined_moves_left(cx.gs, unit) <= 0
			&& cx.gs.units[unit].container == -1
			&& state != Unit::auto_bombard
			&& state != Unit::auto_air_bombard
			&& state != Unit::auto_precision_strike
			&& inlined_moves_left(cx.gs, unit) <= 0
		{
			cx.gs.units[unit].state = turn_done;
			return;
		}
		let u = &mut cx.gs.units[unit];
		u.goto_x = -1;
		u.goto_y = -1;
		u.path_length = 0;
		if state == Unit::no_orders {
			if u.state == Unit::go_to && u.owner == cx.ui.screen_player() {
				if u.group_move != 0 {
					let mut top = unit;
					while cx.gs.units[top].escortee != -1 {
						top = find_unit(cx.gs, cx.gs.units[top].escortee)
							.expect("the escortee of a group's unit");
					}
					let mut top = Some(top);
					while let Some(t) = top {
						let next = cx.gs.units[t].escorters.next(&mut at, true);
						if is_multiplayer(cx.gs) {
							let id = cx.gs.units[t].id;
							cx.ui.send_leave_group(cx.gs, cx.es, id);
						} else {
							Unit::leave_group(cx, t);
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
				cx.ui.run_animations(cx.gs, cx.es);
				cx.ui.set_animating(false);
				let u = &mut cx.gs.units[unit];
				u.job = -1;
				u.state = Unit::no_orders;
				u.job_progress = 0;
				return;
			}
			if u.unknown_24d != 0 {
				u.animation.queued_kind = kind_idle;
			} else {
				u.animation.kind = Animation::idle;
				u.animation.queued_kind = kind_none;
			}
		}
		let u = &mut cx.gs.units[unit];
		u.job_progress = 0;
		u.job = -1;
		u.state = state;
	}

	/// The direction of its path's next step (neighbor_offset's), taken off the
	/// end of `path`, or 0 for none, and for a person's unit none where the step
	/// costs -1 (trade_net::movement_cost's terrain alone).
	pub fn pop_next_move(cx: &mut Cx<'_>, unit: UnitRef) -> u8 {
		let (mut dx, mut dy) = (0, 0);
		let u = &cx.gs.units[unit];
		if u.path_length <= 0 {
			return 0;
		}
		let direction = i32::from(u.path[(u.path_length - 1) as usize]);
		let owner = u.owner;
		if player_is_human(cx.gs, player(cx.gs, owner as u32).id) {
			let map = &cx.gs.scenario.map;
			neighbor_offset(direction, &mut dx, &mut dy);
			let to_y = map.wrap_y(u.y + dy);
			let to_x = map.wrap_x(u.x + dx);
			let (x, y) = (u.x, u.y);
			if TradeNet::movement_cost(
				cx,
				x,
				y,
				to_x,
				to_y,
				Some(unit),
				owner,
				path_cost_flags,
				direction,
				None,
			) == -1
			{
				return 0;
			}
		}
		neighbor_offset(direction, &mut dx, &mut dy);
		let u = &mut cx.gs.units[unit];
		u.path_length -= 1;
		u.path[u.path_length as usize] as u8
	}

	/// What an attack on, or a step into, the units of another player (above
	/// 0) brings: its owner's declaration of war on the player, unless it has
	/// hidden nationality or is a person's in a network game, and in the
	/// player's territory the declarations of the player's allies of treaty
	/// bits 1 or 4 on its owner; and the player's count of its owner's
	/// aggressions (relations' incidents) one more but for hidden nationality.
	pub fn may_declare_war(cx: &mut Cx<'_>, unit: UnitRef, player: i32, in_territory: bool) {
		let owner = cx.gs.units[unit].owner;
		if player <= 0 || player == owner {
			return;
		}
		if !type_or_army_has(cx.gs, unit, UnitType::hidden_nationality) {
			if !is_multiplayer(cx.gs)
				|| !player_is_human(cx.gs, crate::state::player(cx.gs, owner as u32).id)
			{
				Player::declare_war(cx, owner, player, 0);
			}
			if in_territory {
				for p in 1..Player::count as i32 {
					if p == owner || p == player {
						continue;
					}
					if cx.gs.game.player_bits & bit(crate::state::player(cx.gs, p as u32).id) == 0 {
						continue;
					}
					let treaty = crate::state::player(cx.gs, player as u32).treaties[p as usize];
					if treaty & 4 != 0 || treaty & 1 != 0 {
						Player::declare_war(cx, p, owner, player + 2);
					}
				}
			}
		}
		let owner = cx.gs.units[unit].owner;
		cx.gs.players[player as usize].relations[owner as usize][Player::incidents as usize] += 1;
	}

	/// Whether its owner may make war on a player: never against a treaty of bit
	/// 4 (an alliance [guess]; with `tell`, the screen player hears of it,
	/// NOALLIANCE_AGGRESSION), without asking for hidden nationality, no player,
	/// its own, a war already or an owner not at the screen, else as the screen
	/// player answers DECLARE_WAR (and a network game hears of it).
	pub fn confirm_war(cx: &mut Cx<'_>, unit: UnitRef, player: i32, tell: bool) -> bool {
		let owner = cx.gs.units[unit].owner;
		if crate::state::player(cx.gs, owner as u32).treaties[player as usize] & 4 != 0 {
			let screen = cx.ui.screen_player();
			if tell && (screen == owner || screen == player) {
				let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				cx.ui.redraw_explored_tile(cx.gs, cx.es, x, y);
				cx.ui
					.map_message(cx.gs, cx.es, x, y, str_noalliance_aggression.get(), 0);
			}
			return false;
		}
		if Unit::has_ability(cx.gs, unit, UnitType::hidden_nationality as i32) {
			return true;
		}
		if player <= 0
			|| player == owner
			|| crate::state::player(cx.gs, owner as u32).is_at_war_with(player as u32)
			|| owner != cx.ui.screen_player()
		{
			return true;
		}
		let mut popup = Popup::new(cx, PopupKind::own);
		let adjective = Player::civ_adjective(cx.gs, player);
		text_param(cx.es, 0, &adjective);
		let government = crate::state::player(cx.gs, owner as u32).government;
		let gender = Player::leader_gender(cx.gs, owner) as u32;
		let title = leader_title(cx, government, gender as i32).to_vec();
		text_param(cx.es, 1, &title);
		popup.text(cx, str_declare_war.get(), -1, None, 0);
		if popup.show(cx) as u32 != 0 {
			popup.end(cx, PopupEnd::destruct);
			popup.release(cx);
			return false;
		}
		if is_multiplayer(cx.gs) {
			cx.ui.send_war(cx.gs, cx.es, owner, player);
		}
		popup.end(cx, PopupEnd::destruct);
		popup.release(cx);
		true
	}

	/// Its owner's sight of the 49 tiles within 3 of it, by what it sees
	/// (can_see_tile): added around it, outside a transport, and for each tile
	/// its owner sees but it does not, around it or with `from_previous` around
	/// where it came from, taken away where no other unit of the owner's within
	/// 3 sees it. `hiding` takes away instead what it sees around it. `redraw`
	/// marks the screen player's sight as changed.
	pub fn update_sight(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		hiding: bool,
		from_previous: bool,
		redraw: bool,
	) {
		let neighbour = |gs: &GameState, k: i32, x: i32, y: i32| {
			let (mut dx, mut dy) = (0, 0);
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &gs.scenario.map;
			(map.wrap_x(x + dx), map.wrap_y(y + dy))
		};
		let on_map = |gs: &GameState, x: i32, y: i32| {
			let map = &gs.scenario.map;
			x >= 0 && x < map.width && y >= 0 && y < map.height
		};
		if !hiding {
			if cx.gs.units[unit].container != -1 {
				return;
			}
			for k in 0..sight_tiles {
				let u = &cx.gs.units[unit];
				let (x, y) = neighbour(cx.gs, k, u.x, u.y);
				if on_map(cx.gs, x, y) && Unit::can_see_tile(cx.gs, unit, x, y) {
					let owner = cx.gs.units[unit].owner;
					Player::see_by_units(cx, owner, x, y);
				}
			}
		}
		for k in 0..sight_tiles {
			let previous = !hiding && from_previous;
			let u = &cx.gs.units[unit];
			let (from_x, from_y) = if previous {
				(u.previous_x, u.previous_y)
			} else {
				(u.x, u.y)
			};
			let (x, y) = neighbour(cx.gs, k, from_x, from_y);
			if !on_map(cx.gs, x, y) {
				continue;
			}
			let owner = u.owner;
			if hiding {
				if !Unit::can_see_tile(cx.gs, unit, x, y) {
					continue;
				}
			} else if !sees(cx.gs, owner, x, y) || Unit::can_see_tile(cx.gs, unit, x, y) {
				continue;
			}
			// The tile stays seen where another of the owner's units within 3
			// of it sees it.
			let gs = &*cx.gs;
			let mut seen = false;
			let mut n = 0;
			while n < sight_tiles && !seen {
				let (sx, sy) = neighbour(gs, n & 0xffff, x, y);
				n += 1;
				if !on_map(gs, sx, sy) || !gs.scenario.map.in_bounds(sx, sy) {
					continue;
				}
				let mut next = 0;
				let mut walk = Stack { next: &mut next };
				let mut id = walk.first(gs, map::tile_at(gs, sx, sy));
				while id != -1 {
					if let Some(v) = find_unit(gs, id)
						&& gs.units[v].owner == owner
						&& v != unit
						&& Unit::can_see_tile(gs, v, x, y)
					{
						seen = true;
						break;
					}
					id = walk.after(gs);
				}
			}
			if !seen {
				Player::unsee_by_units(cx, owner, x, y);
			}
		}
		if redraw && cx.gs.units[unit].owner == cx.ui.screen_player() {
			cx.ui.redraw_sight();
		}
	}

	/// Its attack on (x, y), of the player holding it, in a direction: may_declare_war,
	/// a barbarian tribe's first attack reported to the screen player, then the
	/// battle (fighter::fight) against the target its stealth attack picks. 1 for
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
		let mut target = None;
		let territory = tile(cx.gs, x, y).get_territory();
		Unit::may_declare_war(cx, unit, player, i32::from(territory) == player);
		let screen = cx.ui.screen_player();
		if cx.gs.units[unit].owner == 0 && player == screen {
			let tribe = cx.gs.units[unit].barbarian_tribe;
			let reported =
				crate::state::player(cx.gs, screen as u32).unknown_50[tribe as u32 as usize];
			if reported == 0 {
				let name = tribe_name(cx.gs, tribe);
				text_param(cx.es, 0, &name);
				let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				cx.ui
					.map_message(cx.gs, cx.es, ux, uy, str_barbarian_attack.get(), 0);
				let screen = cx.ui.screen_player();
				cx.gs.players[screen as u32 as usize].unknown_50[tribe as u32 as usize] = 1;
			}
		}
		if is_multiplayer(cx.gs) {
			let u = &mut cx.gs.units[unit];
			u.attack_direction = direction;
			u.attack_target_x = x;
			u.attack_target_y = y;
			u.attack_target_holder = player;
			Unit::set_network_ready(cx.gs, unit, false);
			let u = &cx.gs.units[unit];
			let (id, ux, uy, owner) = (u.id, u.x, u.y, u.owner);
			let human = player_is_human(cx.gs, crate::state::player(cx.gs, owner as u32).id);
			if human {
				cx.gs.mp_object.attacks.append(id);
			} else if is_multiplayer_host(cx.gs) {
				let attack_direction = cx.gs.units[unit].attack_direction;
				cx.ui
					.send_attack(cx.gs, cx.es, id, ux, uy, attack_direction);
			}
			let owner = cx.gs.units[unit].owner;
			if player_is_human(cx.gs, crate::state::player(cx.gs, owner as u32).id) {
				cx.ui.fight_attacks(cx.gs, cx.es, false);
			}
			return 1;
		}
		Unit::choose_stealth_target(cx, unit, player, x, y, true, &mut target);
		if target.is_some() {
			civ3_core::process::debug_output(str_assassin_target.get());
		}
		if Fighter::fight(cx, unit, direction, target) {
			return Unit::after_win(cx, unit, x, y, player);
		}
		if Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage <= 0 {
			if tile(cx.gs, x, y).has_city() {
				cx.gs.palaces[player as u32 as usize].earn_upgrade(palace_city_battle);
			}
			return 0;
		}
		let owner = cx.gs.units[unit].owner;
		if owner != 0
			&& crate::state::player(cx.gs, owner as u32).difficulty <= battle_upgrade_difficulty
		{
			cx.gs.palaces[owner as u32 as usize].earn_upgrade(palace_camp);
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
			Unit::update_sight(cx, unit, true, false, true);
		}
		let u = &mut cx.gs.units[unit];
		u.previous_x = u.x;
		u.x = x;
		u.previous_y = u.y;
		u.y = y;
		u.job_progress = 0;
		u.job = -1;
		// Where it is drawn, in the map's pixels, unless the network game's
		// queue of moves holds it.
		let id = u.id;
		let mp_game = is_multiplayer(cx.gs);
		let placed = if mp_game {
			!mp::move_queued(cx.gs, id)
		} else {
			cx.gs.units[unit].animation.holds_art != 0
		};
		if placed {
			let px = ((x as u32) << 7) as i32 / 2;
			let py = ((y as u32) << 6) as i32 / 2;
			let a = &mut cx.gs.units[unit].animation;
			a.x = px + 0x40;
			a.y = py + 0x20;
			a.to_x = px + 0x40;
			a.to_y = py + 0x20;
		}
		if has(cx.gs, unit, UnitType::army)
			&& let Some(top) = find_unit(cx.gs, cx.gs.units[unit].army_top_defender)
		{
			cx.gs.units[top].animation.queued_kind = kind_idle;
		}
		let (previous_x, previous_y) = (cx.gs.units[unit].previous_x, cx.gs.units[unit].previous_y);
		if cx.gs.scenario.map.in_bounds(previous_x, previous_y) {
			let from = map::tile_at(cx.gs, previous_x, previous_y);
			leave_tile(cx.gs, unit, from);
			if cx.gs.tiles[from].city_area != -1
				&& let Some(city) = area_city(cx.gs, from)
				&& is_enemy(cx.gs, city, unit)
			{
				City::assign_citizens(cx.gs, city, 0);
			}
			let u = &cx.gs.units[unit];
			let mut carried = scenario::unit_type(cx.gs, u.r#type).capacity;
			if has(cx.gs, unit, UnitType::army)
				&& Player::count_wonders_with_small_flag(cx.gs, u.owner, carries_one_more, None) > 0
			{
				carried += 1;
			}
			if carried > 0 {
				let mut id = 0;
				while id <= cx.gs.unit_list.last {
					if let Some(carried_unit) = find_unit(cx.gs, id)
						&& cx.gs.units[carried_unit].container == cx.gs.units[unit].id
					{
						if cx.gs.units[carried_unit].state != Unit::sentry {
							Unit::set_state(cx, carried_unit, fortify);
						}
						Unit::r#move(cx, carried_unit, x, y);
					}
					id += 1;
				}
			}
			let u = &cx.gs.units[unit];
			let holder = find_unit(cx.gs, u.container);
			if u.container != -1
				&& let Some(holder) = holder
				&& (u.x != cx.gs.units[holder].x || u.y != cx.gs.units[holder].y)
			{
				Unit::disembark(cx, unit, none as i32, none as i32);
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
			let c = &cx.gs.cities[city];
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let n = cx.gs.scenario.map.neighbor_index(
				i32::from(c.x),
				i32::from(c.y),
				ux,
				uy,
				city_ring as i32,
			) as u32;
			City::stop_working_tile(cx.gs, city, n as i32);
			City::assign_citizens(cx.gs, city, 0);
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		police(cx.gs, unit, ux, uy);
		if cx.gs.tiles[to].has_colony() {
			take_colony(cx, unit, to);
		}
		// The airfield, the radar tower and the outpost of the tile at the
		// arguments' place.
		let at = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[at].has_airfield(0) != 0 {
			let owner = cx.gs.tiles[at].building_owner(cx.gs);
			let unit_owner = cx.gs.units[unit].owner;
			if owner != unit_owner {
				Player::count_aggression(cx.gs, unit_owner, owner, aggression_taken as i32);
				let id = cx.gs.tiles[at].get_building();
				if let Some(base) = cx.gs.airbase_list.object(i32::from(id)) {
					let job = scenario::record(&cx.gs.scenario.worker_jobs, airfield_job as i32);
					if Player::has_tech(cx.gs, unit_owner, job.required_tech) {
						MapBuilding::transfer_airbase(cx, base, unit_owner);
					} else {
						MapBuilding::remove_airbase(cx, base, true);
					}
				}
			}
		}
		if cx.gs.tiles[at].has_radar(0) != 0 {
			let owner = cx.gs.tiles[at].building_owner(cx.gs);
			let unit_owner = cx.gs.units[unit].owner;
			if owner != unit_owner {
				Player::count_aggression(cx.gs, unit_owner, owner, aggression_taken as i32);
				Map::remove_radar_tower(cx, x, y);
			}
		}
		if cx.gs.tiles[at].has_outpost(0) != 0 {
			let owner = cx.gs.tiles[at].building_owner(cx.gs);
			let unit_owner = cx.gs.units[unit].owner;
			if owner != unit_owner {
				Player::count_aggression(cx.gs, unit_owner, owner, aggression_taken as i32);
				Map::remove_outpost(cx, x, y);
			}
		}
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		if tile(cx.gs, ux, uy).has_camp(0) != 0 && owner != 0 {
			Player::capture_camp(cx, owner, ux, uy);
			let owner = cx.gs.units[unit].owner;
			if crate::state::player(cx.gs, owner as u32).difficulty <= camp_upgrade_difficulty {
				cx.gs.palaces[owner as u32 as usize].earn_upgrade(palace_camp);
			}
			let a = &mut cx.gs.units[unit].animation;
			if cx.ui.screen_player() == owner && a.holds_art != 0 {
				a.queued_kind = kind_9;
				a.direction = a.playing_direction;
			}
		}
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		if tile(cx.gs, ux, uy).has_goody_hut(0) != 0 && owner != 0 {
			Player::take_goody_hut(cx, owner, ux, uy, Some(unit));
		}
		// A flag brought to its owner's capital.
		let flags = cx.gs.game.flags;
		if cx.gs.units[unit].captive_race != -1 && flags & capture_the_flag != 0 {
			flag_to_capital(cx, unit);
		}
		// A flag brought to a victory location.
		if cx.gs.units[unit].captive_race != -1 && cx.gs.game.flags & return_the_flag != 0 {
			flag_to_victory_location(cx, unit);
		}
		Unit::update_sight(cx, unit, false, true, true);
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
		unused: u32,
		no_ask: bool,
	) -> i32 {
		let (mut dx, mut dy) = (0, 0);
		if fast && cx.gs.game.ai_patrol == 0 {
			return 0;
		}
		if is_multiplayer(cx.gs) && cx.gs.units[unit].unknown_22c != 0 {
			return 10;
		}
		if type_or_army_has(cx.gs, unit, UnitType::immobile) || direction == 0 {
			return 1;
		}
		let (x, y, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let map = &cx.gs.scenario.map;
		neighbor_offset(direction, &mut dx, &mut dy);
		let nx = map.wrap_x(dx + x);
		let ny = map.wrap_y(dy + y);
		let mut moved = false;
		if !map.in_bounds(nx, ny) {
			return 1;
		}
		let to = map::tile_at(cx.gs, nx, ny);
		cx.gs.tiles[to].get_landmass();
		let occupier = occupier_at(cx.gs, nx, ny, owner, false);
		let holder = holder_at(cx.gs, nx, ny, owner, false);
		let city = city_at(cx.gs, nx, ny);
		let from_water = tile(cx.gs, x, y).is_water() != 0;
		let to_water = tile(cx.gs, nx, ny).is_water() != 0;
		let cls = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		let mut transport = None;
		if !to_water {
			if city.is_none() && cls == UnitType::sea {
				return Unit::disembark_passengers(cx, unit, nx, ny);
			}
		} else if cls == UnitType::land {
			let ask = !is_multiplayer(cx.gs) && !no_ask;
			transport = Unit::select_transport(cx, unit, nx, ny, ask);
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
				return if moved { 0 } else { 1 };
			}
		} else if holder != -1 && holder != owner {
			if allied(cx.gs, unit, holder) {
				return 10;
			}
			let territory = cx.gs.tiles[to].get_territory();
			Unit::may_declare_war(cx, unit, holder, i32::from(territory) == holder);
		}
		if walk {
			if from_water == to_water {
				Fighter::apply_zone_of_control(cx, unit, x, y, nx, ny);
			}
			let owner = cx.gs.units[unit].owner;
			let mut cost = TradeNet::movement_cost(
				cx,
				x,
				y,
				nx,
				ny,
				Some(unit),
				owner,
				step_cost_flags,
				direction,
				None,
			);
			let free = cost == 0;
			if cost == -1 {
				if Unit::can_move_to_adjacent_tile(cx, unit, direction, false) != 0 {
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
			if from_water && !to_water && cls == UnitType::land {
				cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
			}
			// Whether the screen player watches the step, and follows the unit,
			// by the game's preferences for its class: of its own units moved
			// by hand or not, of its enemies' and of the others'.
			let screen = cx.ui.screen_player();
			let mut animate = false;
			let mut follow = holder as u32 & !0xff;
			if Unit::is_visible_to(cx.gs, unit, screen, 1) && watched(cx.gs, unit, screen, nx, ny) {
				let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
				let prefs = Game::preferences_for(cx.gs, class);
				let u = &cx.gs.units[unit];
				let (animate_bit, follow_bit) = if u.owner == cx.ui.screen_player() {
					let by_hand = u.state == Unit::no_orders && !fast;
					if by_hand { (8, 4) } else { (9, 5) }
				} else if Player::is_enemy_unit(cx.gs, cx.ui.screen_player(), unit) != 0 {
					(0x18, 7)
				} else {
					(0x17, 6)
				};
				animate = prefs >> animate_bit & 1 != 0;
				follow |= prefs >> follow_bit & 1;
			}
			let caps = civ3_window::input::is_key_toggled(vk_capital);
			let shift = cx.ui.is_key_down(cx.gs, cx.es, vk_shift);
			if shift != caps {
				follow &= !0xff;
			}
			if cx.gs.units[unit].group_move != 0 && has_escorter_ids(cx.gs, unit) {
				animate = false;
			}
			if animate {
				let a = &mut cx.gs.units[unit].animation;
				a.queued_kind = kind_none;
				a.unknown_186 = 1;
				if !free && !is_multiplayer(cx.gs) && cx.ui.show_tile(cx.gs, cx.es, x, y) {
					cx.ui.run_animations(cx.gs, cx.es);
				}
				collect_moving(cx, unit, x, y, nx, ny);
				if !free {
					if !is_multiplayer(cx.gs) {
						Unit::animate_move(
							cx,
							unit,
							x,
							y,
							direction,
							u8::from(follow & 0xff != 0),
							0,
						);
					} else {
						let id = cx.gs.units[unit].id;
						mp::queue_move(
							cx.gs,
							id,
							x,
							y,
							direction,
							follow as u8,
							civ3_core::timer::milliseconds(),
						);
					}
				}
				end_moving(cx.gs, unit);
			}
			if let Some(taken) = city_at(cx.gs, nx, ny) {
				let owner = cx.gs.units[unit].owner;
				if i32::from(cx.gs.cities[taken].owner) != owner
					&& Player::capture_city(cx, owner, taken, Some(unit), true, false)
				{
					return 0;
				}
			}
			Unit::r#move(cx, unit, nx, ny);
			if animate {
				animate_arrival(cx, unit, nx, ny, free);
			}
			Unit::ai_pillage(cx, unit, nx, ny);
			if Unit::can_perform_command(cx, unit, command_redraw)
				&& cx.ui.unit_on_screen(cx.gs, unit, 0, 0)
			{
				cx.ui.redraw_map();
			}
		}
		if let Some(transport) = transport {
			cx.gs.units[unit].container = cx.gs.units[transport].id;
			Unit::set_state(cx, unit, fortify);
			if type_has(cx.gs, cx.gs.units[transport].r#type, UnitType::army) {
				Unit::load_into_army(cx.gs, transport, unit);
			}
		}
		if moved { 0 } else { 1 }
	}

	/// Its teleport to (x, y) by a telepad, or by the city there for none
	/// (0x005c44e0): as the step's, but onto land only, without an attack, the
	/// zone of control only from land, all its moves spent, the screen's start
	/// of a battle and no move's animation, then its turn done (0x22), and the
	/// telepad a hit point down or the city's teleport counted. 0 if it moved,
	/// 1 if not (none where the telepad or city cannot carry it), 10 while a
	/// network game holds it, or a ship's setting down of what it carries.
	pub fn teleport_to(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		telepad: Option<UnitRef>,
	) -> i32 {
		if is_multiplayer(cx.gs) && cx.gs.units[unit].unknown_22c != 0 {
			return 10;
		}
		if type_or_army_has(cx.gs, unit, UnitType::immobile) {
			return 1;
		}
		let (from_x, from_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let to_city = city_at(cx.gs, x, y);
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return 1;
		}
		let carried = match telepad {
			Some(t) => Unit::can_carry_by_telepad(cx.gs, t, unit),
			None => to_city.is_some_and(|c| City::can_teleport(cx.gs, c, unit)),
		};
		if !carried {
			return 1;
		}
		tile(cx.gs, x, y).get_landmass();
		let owner = cx.gs.units[unit].owner;
		let occupier = occupier_at(cx.gs, x, y, owner, false);
		let holder = holder_at(cx.gs, x, y, owner, false);
		let city = city_at(cx.gs, x, y);
		let from_water = tile(cx.gs, from_x, from_y).is_water() != 0;
		if tile(cx.gs, x, y).is_water() != 0 {
			return 1;
		}
		let cls = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		if city.is_none() && cls == UnitType::sea {
			return Unit::disembark_passengers(cx, unit, x, y);
		}
		if occupier != -1 && occupier != owner {
			cx.gs.units[unit].status |= has_attacked;
			is_multiplayer(cx.gs);
		} else if holder != -1 && holder != owner {
			let territory = tile(cx.gs, x, y).get_territory();
			Unit::may_declare_war(cx, unit, holder, i32::from(territory) == holder);
		}
		if !from_water {
			Fighter::apply_zone_of_control(cx, unit, from_x, from_y, x, y);
		}
		let max = Unit::max_move_points(cx.gs, unit);
		cx.gs.units[unit].moves_used += max;
		let moved = true;
		if from_water
			&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class == UnitType::land
		{
			cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
		}
		// Whether the screen player watches it, by the game's preferences for
		// its class: of its own units with no orders or not, of its enemies'
		// and of the others'. The original asks the preferences once more, for
		// the step's following of a unit, and drops the answer.
		let mut animate = false;
		let screen = cx.ui.screen_player();
		if Unit::is_visible_to(cx.gs, unit, screen, 1) && watched(cx.gs, unit, screen, x, y) {
			let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
			let prefs = Game::preferences_for(cx.gs, class);
			let u = &cx.gs.units[unit];
			let bit = if u.owner == cx.ui.screen_player() {
				if u.state == Unit::no_orders { 8 } else { 9 }
			} else if Player::is_enemy_unit(cx.gs, cx.ui.screen_player(), unit) != 0 {
				0x18
			} else {
				0x17
			};
			animate = prefs >> bit & 1 != 0;
		}
		// The original asks for both keys again and drops the answers; asking
		// whether Shift is held still takes in the host's events.
		civ3_window::input::is_key_toggled(vk_capital);
		cx.ui.is_key_down(cx.gs, cx.es, vk_shift);
		if cx.gs.units[unit].group_move != 0 && has_escorter_ids(cx.gs, unit) {
			animate = false;
		}
		if animate {
			let a = &mut cx.gs.units[unit].animation;
			a.queued_kind = kind_none;
			a.unknown_186 = 1;
			collect_moving(cx, unit, from_x, from_y, x, y);
			end_moving(cx.gs, unit);
		}
		if let Some(taken) = city_at(cx.gs, x, y) {
			let owner = cx.gs.units[unit].owner;
			if i32::from(cx.gs.cities[taken].owner) != owner
				&& Player::capture_city(cx, owner, taken, Some(unit), true, false)
			{
				return 0;
			}
		}
		Unit::r#move(cx, unit, x, y);
		let u = &cx.gs.units[unit];
		if animate
			&& u.owner == cx.ui.screen_player()
			&& u.state != Unit::go_to
			&& player_is_human(cx.gs, crate::state::player(cx.gs, u.owner as u32).id)
			&& u.automated == 0
		{
			if !is_multiplayer(cx.gs) {
				let (ux, uy) = (u.x, u.y);
				cx.ui.show_tile(cx.gs, cx.es, ux, uy);
			}
			cx.ui.set_animating(true);
			cx.ui.run_animations(cx.gs, cx.es);
			cx.ui.set_animating(false);
		}
		if Unit::can_perform_command(cx, unit, command_redraw)
			&& cx.ui.unit_on_screen(cx.gs, unit, 0, 0)
		{
			cx.ui.redraw_map();
		}
		Unit::set_state(cx, unit, turn_done);
		if let Some(telepad) = telepad {
			let worn = cx.gs.units[telepad].damage + 1;
			cx.gs.units[telepad].damage = if worn < 0 { 0 } else { worn };
		} else if let Some(to_city) = to_city {
			City::count_teleport(cx.gs, to_city, Some(unit));
		}
		if moved { 0 } else { 1 }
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
		let u = &cx.gs.units[unit];
		if u.owner == cx.ui.screen_player()
			&& free
			&& u.state != Unit::go_to
			&& own
			&& u.automated == 0
		{
			if !is_multiplayer(cx.gs) {
				let (ux, uy) = (u.x, u.y);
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
					cx.gs.game.debug_bits &= !network_cleared;
				}
				start = cx.gs.game.debug_bits & reveal_all != reveal_all;
			}
		}
		if start {
			cx.ui.set_animating(true);
			cx.ui.collect_units(cx.gs, cx.es);
			run = true;
		}
	}
	if run {
		cx.ui.run_animations(cx.gs, cx.es);
		cx.ui.set_animating(false);
	}
}

/// An enemy's colony on the tile it moved onto taken: its owner's aggression
/// counted, the colony's owner at the screen told (of the barbarians' tribe,
/// or of the civilization and the nearest city of the colony's owner on its
/// landmass, or the label of no city), and the colony gone.
fn take_colony(cx: &mut Cx<'_>, unit: UnitRef, to: TileRef) {
	let id = cx.gs.tiles[to].get_building();
	let Some(colony) = cx.gs.colony_list.object(i32::from(id)) else {
		return;
	};
	let colony_owner = cx.gs.map_buildings[colony].owner();
	let owner = cx.gs.units[unit].owner;
	if owner == i32::from(colony_owner) {
		return;
	}
	Player::count_aggression(
		cx.gs,
		owner,
		i32::from(colony_owner),
		aggression_taken as i32,
	);
	if u32::from(colony_owner) == cx.ui.screen_player() as u32 {
		let mut form = Popup::new(cx, PopupKind::shared);
		// A colony on a tile without a resource names none.
		let resource = cx.gs.tiles[to].get_resource();
		let resources = cx.gs.scenario.resources.as_deref().unwrap_or_default();
		let name = resources
			.get(resource as u32 as usize)
			.map_or(&[][..], |r| r.name.view());
		text_param(cx.es, 0, name);
		let key;
		if crate::state::player(cx.gs, owner as u32).id == 0 {
			let name = tribe_name(cx.gs, cx.gs.units[unit].barbarian_tribe);
			text_param(cx.es, 1, &name);
			key = str_colony_barbs.get();
		} else {
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let landmass = tile(cx.gs, ux, uy).get_landmass();
			let near = nearest_city(
				cx.gs,
				ux,
				uy,
				i32::from(colony_owner),
				i32::from(landmass),
				none as i32,
				none as i32,
				None,
			);
			match near {
				Some(near) => text_param(cx.es, 2, cx.gs.cities[near].name.view()),
				// The label of no city, where the text buffer has it; else
				// the parameter is left as it was, as text_param_string
				// leaves it for a null text.
				None => {
					if let Some(label) = crate::state::labels::get(cx.gs, cx.es, labels::no_city) {
						let label = label.to_vec();
						text_param(cx.es, 2, &label);
					}
				}
			}
			let noun = Player::civ_noun(cx, owner);
			text_param(cx.es, 1, &noun);
			key = str_colony_civ.get();
		}
		let flags = popup_flags(cx.gs);
		form.text(cx, key, none as i32, None, flags);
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
	Replay::add(cx.gs, replay_flag as u8, owner, ux, uy, None, 0);
	let flag = flag_player(cx.gs, unit);
	if owner == cx.ui.screen_player() {
		let form = Popup::new(cx, PopupKind::shared);
		// A flag of no player's civilization leaves the leader's parameter
		// as it was.
		if flag != -1 {
			let name = Player::leader_name(cx, flag);
			text_param(cx.es, 0, &name);
		}
		show_shared(cx, form, str_we_capture_flag.get());
	} else if flag == cx.ui.screen_player() && cx.gs.scenario.game_setup.capture_any_flag == 0 {
		let form = Popup::new(cx, PopupKind::shared);
		let name = Player::leader_name(cx, owner);
		text_param(cx.es, 0, &name);
		show_shared(cx, form, str_they_capture_flag.get());
	}
	flag_home(cx, unit);
}

/// A flag brought to a victory location: the replay's entry, the owner or
/// the flag's player at the screen told, and the flag's reward.
fn flag_to_victory_location(cx: &mut Cx<'_>, unit: UnitRef) {
	let mut k = 0;
	while k <= cx.gs.victory_location_list.last {
		let place = cx.gs.victory_location_list.object(k);
		k += 1;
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
		Replay::add(cx.gs, replay_flag as u8, owner, ux, uy, None, 0);
		let captive = i32::from(cx.gs.units[unit].captive_type);
		if owner == cx.ui.screen_player() {
			let form = Popup::new(cx, PopupKind::shared);
			text_param(cx.es, 0, type_name(cx.gs, captive));
			show_shared(cx, form, str_we_returned_flag.get());
		} else if flag_player(cx.gs, unit) == cx.ui.screen_player() {
			let form = Popup::new(cx, PopupKind::shared);
			let name = Player::leader_name(cx, owner);
			text_param(cx.es, 0, &name);
			text_param(cx.es, 1, type_name(cx.gs, captive));
			show_shared(cx, form, str_they_returned_flag.get());
		}
		flag_home(cx, unit);
		break;
	}
}
