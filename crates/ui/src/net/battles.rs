//! The network game's battles and animations of the poll: the battles of the
//! units whose attacks wait (the network object's `attacks`), and the queued
//! animations and moves that the other players' messages leave
//! (`civ3_game::unit::animation_queue`), with the messages they send.

use civ3_base::Fields;
use civ3_base::literals::source as literals;
use civ3_engine::animation::Animation;
use civ3_game::battle_manager::BattleManager;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::game::clamp_int;
use civ3_game::net::message::{MessageHead, MessageKind};
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::state::find_unit;
use civ3_game::unit::{DestinationInfo, Unit, UnitRef};

use crate::animator_state::ConsoleRender;
use crate::engine::form::Window;
use crate::main_screen::Console;
use crate::net::messages::messages;
use crate::net::poll::{human, made, send_message_to_all};
use crate::state::UiCx;

/// A unit's death that the other machines are to play (kind 0x3d, the
/// constructor 0x0047aa60's, and mp_kill_unit's): its id, a player [what:
/// mp_fight and the animations pass 0 or the queued entry's player, and
/// mp_kill_unit the killer], and the flags that the handler passes
/// unit_kill (0x0046f8b0's case, 0x004700af to 0x004700c9).
#[derive(Clone, Debug, Default, Fields)]
pub struct KillUnitMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub player: i32,
	/// 0x38
	pub count_loss: u8,
	/// 0x39
	pub lose_aircraft_passengers: u8,
	/// 0x3a
	pub keep_landmass: u8,
	/// 0x3b
	pub keep_landmass_too: u8,
}

/// A unit's move into the tile it won toward (kind 0x5c, the constructor
/// 0x0047aaa0's): the screen player that sends it, the unit, the direction
/// and the place it moves from.
#[derive(Clone, Debug, Default, Fields)]
pub struct MoveIgnoreBlitzMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub direction: i32,
	/// 0x3c
	pub x: i32,
	/// 0x40
	pub y: i32,
}

messages! {
	KillUnitMessage => KillUnit,
	MoveIgnoreBlitzMessage => MoveIgnoreBlitz,
}

// ---------------------------------------------------------------- mp_fight

/// The most hit points and move points that the checks count (clamp_int's
/// bound).
const MOST_POINTS: i32 = 9999;

/// The unit's hit points left, unclamped.
fn hit_points(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage
}

/// The other unit of the unit's network battle (unit_opponent, inlined).
fn opponent(cx: &UiCx<'_>, unit: UnitRef) -> Option<UnitRef> {
	find_unit(cx.gs, cx.gs.units[unit].battle.enemy_id)
}

/// The end of the unit's part in its battle (unit_opponent_set's none).
fn forget_opponent(cx: &mut UiCx<'_>, unit: UnitRef) {
	cx.gs.units[unit].battle.enemy_id = -1;
}

fn queue_idle(cx: &mut UiCx<'_>, unit: UnitRef) {
	cx.gs.units[unit]
		.animation
		.status
		.set_required_animation(Animation::IDLE);
}

/// The byte of the battle tiles' buffer (the network object's
/// battle_tiles) of a place: one a pair of tiles, by half the map's width.
fn battle_tile(cx: &UiCx<'_>, x: i32, y: i32) -> u32 {
	let map = &cx.gs.scenario.map;
	((map.width >> 1) as u32)
		.wrapping_mul(y as u32)
		.wrapping_add((x as u32 & 0xffff) >> 1)
		& 0xffff
}

// The battle tiles' buffer, made at the game's start for the map's tiles. A
// place off the map can index past it, where the original reads and writes
// past the block; the rewrite reads a tile there as fought already and
// writes nothing.
fn battle_tile_marked(cx: &UiCx<'_>, at: u32) -> bool {
	cx.gs
		.mp_peer
		.battle_tiles
		.as_ref()
		.is_none_or(|tiles| tiles.get(at as usize).is_none_or(|&marked| marked != 0))
}

fn mark_battle_tile(cx: &mut UiCx<'_>, at: u32) {
	if let Some(tile) = cx
		.gs
		.mp_peer
		.battle_tiles
		.as_mut()
		.and_then(|tiles| tiles.get_mut(at as usize))
	{
		*tile = 1;
	}
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.current_unit_holder
		.current_unit
}

fn select_none(cx: &mut UiCx<'_>) {
	let screen = cx.ui.console.id;
	Console::set_active_unit(cx, screen, None, 0);
}

/// A dead unit's death sent to the others where this machine plays it: its
/// owner is the screen player, or on the host an AI. The original's first
/// such message goes through mp_send_to_all of the network object, its
/// second through the inlined test, which are the same.
fn send_death(cx: &mut UiCx<'_>, id: i32) {
	let Some(unit) = find_unit(cx.gs, id) else {
		return;
	};
	let owner = cx.gs.units[unit].owner;
	if owner != screen_player(cx) && (!is_multiplayer_host(cx.gs) || human(cx, owner)) {
		return;
	}
	let mut message = made::<KillUnitMessage>(cx, MessageKind::KillUnit);
	message.unit = id;
	message.player = 0;
	message.count_loss = 0;
	message.lose_aircraft_passengers = 0;
	message.keep_landmass = 0;
	message.keep_landmass_too = 0;
	send_message_to_all(cx, &mut message);
}

/// Fight the queued attack if both tiles are available this round.
/// Returns whether the tiles were marked.
fn fight_one(cx: &mut UiCx<'_>, attacker: UnitRef) -> bool {
	if clamp_int(hit_points(cx, attacker), 0, MOST_POINTS) == 0 {
		return false;
	}
	let (x, y) = (cx.gs.units[attacker].x, cx.gs.units[attacker].y);
	if cx.gs.scenario.map.in_bounds(x, y)
		&& let Some(opponent) = opponent(cx, attacker)
	{
		let (ox, oy) = (cx.gs.units[opponent].x, cx.gs.units[opponent].y);
		if !cx.gs.scenario.map.in_bounds(ox, oy) {
			return false;
		}
	}
	cx.gs.mp_peer.fighting = 1;
	let mut target = DestinationInfo::default();
	let direction = cx.gs.units[attacker].battle.attack_direction;
	Unit::destination_info_toward(cx.gs, attacker, direction, &mut target);
	if Some(attacker) == current_unit(cx) {
		select_none(cx);
	}
	let current = current_unit(cx);
	if opponent(cx, attacker) == current {
		select_none(cx);
	}
	if cx.gs.mp_peer.battle_tiles.is_none() {
		return false;
	}
	let (x, y) = (cx.gs.units[attacker].x, cx.gs.units[attacker].y);
	let at = battle_tile(cx, x, y);
	if battle_tile_marked(cx, at) {
		return false;
	}
	let toward = battle_tile(cx, target.x, target.y);
	if battle_tile_marked(cx, toward) {
		return false;
	}
	mark_battle_tile(cx, at);
	mark_battle_tile(cx, toward);
	let direction = cx.gs.units[attacker].battle.attack_direction;
	if !BattleManager::attack(&mut cx.rules(), attacker, direction, None) {
		return true;
	}
	queue_idle(cx, attacker);
	if let Some(opponent) = opponent(cx, attacker) {
		queue_idle(cx, opponent);
	}
	let won = Unit::after_win(&mut cx.rules(), attacker, target.x, target.y, target.holder);
	if won == 2 {
		// The unit stays where it fought from, on the map, and the tile it
		// won toward is another: the host moves it in.
		let (x, y) = (cx.gs.units[attacker].x, cx.gs.units[attacker].y);
		let map = &cx.gs.scenario.map;
		if x >= 0 && x < map.width && y >= 0 && y < map.height && (x != target.x || y != target.y) {
			if let Some(city) = civ3_game::map::map::city_at(cx.gs, target.x, target.y) {
				let id = cx.gs.cities[city].id;
				if let Some(flag) = cx.gs.mp_peer.city_flags.get_mut(id as u32 as usize) {
					*flag = 0;
				}
			}
			if is_multiplayer_host(cx.gs) {
				let direction = cx.gs.units[attacker].battle.attack_direction;
				let used = cx.gs.units[attacker].moves_used;
				if clamp_int(
					Unit::max_move_points(cx.gs, attacker) - used,
					0,
					MOST_POINTS,
				) != 0
				{
					let mut go = true;
					// Into a tile of a player at peace, only with the war
					// confirmed.
					if Unit::can_move_unit(&mut cx.rules(), attacker, direction, false) == 9 {
						let mut there = DestinationInfo::default();
						Unit::destination_info_toward(cx.gs, attacker, direction, &mut there);
						go = Unit::act_of_aggression(&mut cx.rules(), attacker, there.holder, true);
					}
					if go {
						let player = screen_player(cx);
						let mut message =
							made::<MoveIgnoreBlitzMessage>(cx, MessageKind::MoveIgnoreBlitz);
						let unit = &cx.gs.units[attacker];
						message.player = player;
						message.unit = unit.id;
						message.direction = direction;
						message.x = unit.x;
						message.y = unit.y;
						send_message_to_all(cx, &mut message);
					}
				}
			}
		}
	} else if won == 3 {
		let rate = cx.gs.scenario.rules.road_movement_rate;
		cx.gs.units[attacker].moves_used += rate as u32 as i32;
	}
	if let Some(opponent) = opponent(cx, attacker) {
		queue_idle(cx, opponent);
		forget_opponent(cx, opponent);
	}
	if let Some(opponent) = opponent(cx, attacker) {
		Unit::set_network_ready(cx.gs, opponent, true);
	}
	queue_idle(cx, attacker);
	forget_opponent(cx, attacker);
	Unit::set_network_ready(cx.gs, attacker, true);
	true
}

/// An attack ends when either unit is ready or dead.
fn attack_over(cx: &UiCx<'_>, attacker: UnitRef) -> bool {
	if cx.gs.units[attacker].network_ready != 0 || hit_points(cx, attacker) <= 0 {
		return true;
	}
	let Some(opponent) = opponent(cx, attacker) else {
		return false;
	};
	cx.gs.units[opponent].network_ready != 0 || hit_points(cx, opponent) <= 0
}

/// Release both units from battle and report survivors as moved and dead
/// units as despawned.
fn end_attack(cx: &mut UiCx<'_>, attacker: UnitRef) {
	let opponent = opponent(cx, attacker);
	if let Some(opponent) = opponent {
		forget_opponent(cx, opponent);
		Unit::set_network_ready(cx.gs, opponent, true);
	}
	forget_opponent(cx, attacker);
	Unit::set_network_ready(cx.gs, attacker, true);
	if hit_points(cx, attacker) > 0 {
		crate::net::senders::send_unit_upkeep(cx, attacker, 0);
		forget_opponent(cx, attacker);
		Unit::set_network_ready(cx.gs, attacker, true);
	}
	if let Some(opponent) = opponent
		&& hit_points(cx, opponent) > 0
	{
		crate::net::senders::send_unit_upkeep(cx, opponent, 0);
		forget_opponent(cx, opponent);
		Unit::set_network_ready(cx.gs, opponent, true);
	}
	if hit_points(cx, attacker) <= 0 {
		let id = cx.gs.units[attacker].id;
		send_death(cx, id);
	}
	if let Some(opponent) = opponent
		&& hit_points(cx, opponent) <= 0
	{
		let id = cx.gs.units[opponent].id;
		send_death(cx, id);
	}
}

/// The node taken off the attacks' list and deleted (its slot 0, the
/// scalar deleting destructor).
fn remove_node(cx: &mut UiCx<'_>, node: civ3_game::unit_id_list::UnitIdNodeRef) {
	use civ3_game::unit_id_list::UnitIdNode;
	let list = &mut cx.gs.mp_peer.attacks;
	let (prev, next) = (list.nodes[node].prev, list.nodes[node].next);
	match (prev, next) {
		(None, None) => {
			list.first = None;
			list.last = None;
		}
		(None, Some(next)) => {
			list.nodes[next].prev = None;
			list.first = Some(next);
		}
		(Some(prev), None) => {
			list.nodes[prev].next = None;
			list.last = Some(prev);
		}
		(Some(prev), Some(next)) => {
			list.nodes[prev].next = Some(next);
			list.nodes[next].prev = Some(prev);
		}
	}
	UnitIdNode::delete_with(&mut list.nodes, node, true);
	list.count -= 1;
}

/// (0x00469b70, mp_fight) The battles of the units whose attacks wait, once
/// a step (or `again`): each where neither of its tiles has had one this
/// round; then the attacks that are over ended and dropped. Whether one was
/// fought.
pub fn fight_attacks(cx: &mut UiCx<'_>, again: bool) -> bool {
	let mut fought = false;
	if cx.gs.mp_peer.fought != 0 && !again {
		return false;
	}
	if cx.gs.mp_peer.battle_tiles.is_none() || cx.gs.mp_peer.animating != 0 {
		return true;
	}
	let n = cx.gs.scenario.map.tile_count as usize;
	if let Some(tiles) = cx.gs.mp_peer.battle_tiles.as_mut() {
		// The map's count of bytes, within the buffer the game's start made
		// for it.
		let n = n.min(tiles.len());
		tiles[..n].fill(0);
	}
	let mut at = cx.gs.mp_peer.attacks.first;
	while let Some(node) = at {
		let id = cx.gs.mp_peer.attacks.nodes[node].id;
		if let Some(unit) = find_unit(cx.gs, id)
			&& fight_one(cx, unit)
		{
			fought = true;
		}
		// The list is the network object's, which the battle leaves as it
		// is; a node the battle took off ends the walk.
		at = cx.gs.mp_peer.attacks.nodes.get(node).and_then(|n| n.next);
	}
	let mut at = cx.gs.mp_peer.attacks.first;
	while let Some(node) = at {
		let id = cx.gs.mp_peer.attacks.nodes[node].id;
		let unit = find_unit(cx.gs, id);
		if let Some(unit) = unit
			&& !attack_over(cx, unit)
		{
			at = cx.gs.mp_peer.attacks.nodes[node].next;
			continue;
		}
		if let Some(unit) = unit {
			end_attack(cx, unit);
		}
		at = cx.gs.mp_peer.attacks.nodes.get(node).and_then(|n| n.next);
		if cx.gs.mp_peer.attacks.nodes.get(node).is_some() {
			remove_node(cx, node);
		}
	}
	cx.gs.mp_peer.fighting = 0;
	cx.gs.mp_peer.fought = 1;
	fought
}

// ---------------------------------------------------------------- mp_play_animations

const FACING_DOWN: i32 = 3;

/// The bombard order sent when its animation ends (0x0047a990).
#[derive(Clone, Debug, Default, Fields)]
pub struct OrderMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub target_x: i32,
	/// 0x38
	pub target_y: i32,
	/// 0x3c
	pub auto_bombard: u8,
	pub pad3d: [u8; 3],
	/// 0x40
	pub x: i32,
	/// 0x44
	pub y: i32,
}

/// A defensive bombard's (inlined): the unit and the other.
#[derive(Clone, Debug, Default, Fields)]
pub struct PairMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub bombarder: i32,
	/// 0x34
	pub attacker: i32,
}

/// An action 4's command (inlined).
#[derive(Clone, Debug, Default, Fields)]
pub struct CommandMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub unit: i32,
	/// 0x38
	pub command: u32,
	/// 0x3c
	pub x: i32,
	/// 0x40
	pub y: i32,
}

/// An interception's end (inlined).
#[derive(Clone, Debug, Default, Fields)]
pub struct AirAttackMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub interceptor: i32,
	/// 0x34
	pub bomber: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
	/// 0x40
	pub interceptor_won: u8,
	pub pad41: [u8; 3],
}

/// An airdrop's end (inlined).
#[derive(Clone, Debug, Default, Fields)]
pub struct AirdropMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub x: i32,
	/// 0x38
	pub y: i32,
	/// 0x3c
	pub passengers: u8,
	pub pad3d: [u8; 3],
}

messages! {
	OrderMessage => Bombard,
	PairMessage => BombardDefend,
	CommandMessage => UnitAction,
	AirAttackMessage => AirAttack,
	AirdropMessage => Airdrop,
}

/// A death's message (0x0047aa60, inlined) of the unit, sent through
/// mp_send_to_all.
fn send_kill_unit(cx: &mut UiCx<'_>, id: i32, player: i32, lose_aircraft_passengers: u8) {
	let mut message = made::<KillUnitMessage>(cx, MessageKind::KillUnit);
	message.unit = id;
	message.player = player;
	message.count_loss = 0;
	message.lose_aircraft_passengers = lose_aircraft_passengers;
	message.keep_landmass = 0;
	message.keep_landmass_too = 0;
	send_message_to_all(cx, &mut message);
}

fn window_open(cx: &mut UiCx<'_>, window: civ3_engine::regions::WindowId) -> bool {
	Window::shown(cx, window) != 0
}

/// The direction of an offset.
fn direction_of(cx: &UiCx<'_>, dx: i32, dy: i32) -> i32 {
	civ3_game::map::map_queries::direction(cx.gs, dx, dy)
}

/// Whether this machine plays the unit's owner: it is the screen player,
/// or on the host an AI's (the human bit first, as the original tests it).
fn plays(cx: &UiCx<'_>, unit: UnitRef) -> bool {
	let owner = cx.gs.units[unit].owner;
	owner == screen_player(cx) || (!human(cx, owner) && is_multiplayer_host(cx.gs))
}

/// The state of the two queues' walk that its entries share: the other
/// unit of an action 3 or 6, which the original keeps in a local of its
/// frame from one entry to the next (0x0046c19a, 0x0046c274, 0x0046c651).
#[derive(Default)]
struct Walk {
	other: Option<UnitRef>,
	other_set: bool,
}

fn queues<'a>(cx: &'a mut UiCx<'_>) -> &'a mut civ3_game::animation_queue::Queues {
	&mut cx.gs.mp_peer.animation_queues
}

fn unit(cx: &UiCx<'_>, id: i32) -> Option<UnitRef> {
	find_unit(cx.gs, id)
}

impl Walk {
	fn set_other(&mut self, other_unit: Option<UnitRef>) {
		self.other = other_unit;
		self.other_set = true;
	}

	fn clear(cx: &mut UiCx<'_>, slot: usize) {
		let queue = queues(cx);
		queue.unit[slot] = -1;
		queue.kind[slot] = 0;
		queue.player[slot] = -1;
		queue.played[slot] = 0;
		queue.reset_or_interceptor_won[slot] = 0;
		queue.action[slot] = -1;
		queue.by[slot] = -1;
		queue.facing[slot] = -1;
		queue.auto_bombard[slot] = 0;
		queue.time[slot] = 0;
		queue.started[slot] = 0;
	}

	fn clear_move(cx: &mut UiCx<'_>, slot: usize) {
		let queue = queues(cx);
		queue.move_unit[slot] = -1;
		queue.move_x[slot] = -1;
		queue.move_y[slot] = -1;
		queue.move_step[slot] = 0;
		queue.move_follow[slot] = 0;
		queue.move_fast[slot] = 0;
		queue.move_done[slot] = 0;
		queue.move_time[slot] = 0;
		queue.move_started[slot] = 0;
	}

	/// The animation entry `slot`: played once, its unit's first.
	fn play(&mut self, cx: &mut UiCx<'_>, slot: usize) {
		let queue = queues(cx);
		let id = queue.unit[slot];
		if id == -1 || queue.played[slot] != 0 {
			return;
		}
		if queue.unit[..slot].contains(&id) {
			return;
		}
		let unit_ref = unit(cx, id);
		queues(cx).started[slot] = 1;
		if let Some(unit_ref) = unit_ref {
			let kind = queues(cx).kind[slot];
			if kind == Animation::BUILD || kind == Animation::FORTIFY {
				cx.ui.animator_mut().animating = 1;
				cx.gs.units[unit_ref].animating_action = 1;
			}
			queues(cx).played[slot] = 1;
			let action = queues(cx).action[slot];
			let attack_like = matches!(action, 1 | 3 | 4 | 5 | 9 | 6 | 7 | 8);
			let (city_form, advisors) = (cx.ui.city_management.id, cx.ui.advisors.id);
			if attack_like {
				if !window_open(cx, city_form)
					&& !window_open(cx, advisors)
					&& !Unit::has_ability(cx.gs, unit_ref, UnitPrototype::NUCLEAR as i32)
					&& !Unit::has_ability(cx.gs, unit_ref, UnitPrototype::CRUISE_MISSILE as i32)
				{
					cx.gs.units[unit_ref].animating_action = 1;
					let (by, facing) = (queues(cx).by[slot], queues(cx).facing[slot]);
					match action {
						1 => {
							let (dx, dy) = (
								by - cx.gs.units[unit_ref].x,
								facing - cx.gs.units[unit_ref].y,
							);
							let direction = direction_of(cx, dx, dy);
							Unit::draw_artillery_attack(&mut cx.rules(), unit_ref, direction);
							cx.gs.units[unit_ref].animating_action = 0;
						}
						3 => {
							let attacker = unit(cx, by);
							self.set_other(attacker);
							if let Some(attacker) = attacker {
								let dx = cx.gs.units[attacker].x - cx.gs.units[unit_ref].x;
								let dy = cx.gs.units[attacker].y - cx.gs.units[unit_ref].y;
								let direction = direction_of(cx, dx, dy);
								Unit::draw_artillery_attack(&mut cx.rules(), unit_ref, direction);
							}
							cx.gs.units[unit_ref].animating_action = 0;
						}
						4 => {
							Unit::draw_artillery_attack(&mut cx.rules(), unit_ref, FACING_DOWN);
							cx.gs.units[unit_ref].animating_action = 0;
						}
						5 | 9 => {
							if cx.gs.units[unit_ref].owner == screen_player(cx) {
								let key = if action == 5 {
									literals::STR_AIR_SAM_INTERCEPTED
								} else {
									literals::STR_AIR_FLAK_INTERCEPTED
								};
								let screen = cx.ui.console.id;
								Console::set_message(cx, screen, by, facing, key, 0);
							}
						}
						6 => {
							let bomber = queues(cx).bomber[slot];
							self.set_other(unit(cx, bomber));
						}
						_ => {}
					}
				}
			} else if !window_open(cx, city_form) && !window_open(cx, advisors) {
				let kind = queues(cx).kind[slot];
				ConsoleRender::wait_draw_unit(cx, unit_ref, kind, 0);
			}
			self.after(cx, slot, unit_ref);
		}
		Walk::clear(cx, slot);
	}

	/// An animation's end: the unit's drawing back, a fortifying's run, and
	/// what the other machines are sent, where this one plays the unit.
	fn after(&mut self, cx: &mut UiCx<'_>, slot: usize, unit_ref: UnitRef) {
		let queue = queues(cx);
		let (kind, action) = (queue.kind[slot], queue.action[slot]);
		if kind == Animation::BUILD || kind == Animation::FORTIFY || action == 1 {
			cx.gs.units[unit_ref].animating_action = 0;
			cx.ui.animator_mut().animating = 0;
		}
		let queue = queues(cx);
		if queue.reset_or_interceptor_won[slot] != 0
			&& queue.kind[slot] != Animation::BUILD
			&& queue.action[slot] != 6
		{
			queue_idle(cx, unit_ref);
			ConsoleRender::update_states(cx);
			cx.ui.animator_mut().animating = 0;
		}
		if queues(cx).player[slot] != -1 && plays(cx, unit_ref) {
			let (player, id) = (queues(cx).player[slot], cx.gs.units[unit_ref].id);
			if let Some(queued_unit) = unit(cx, id) {
				let owner = cx.gs.units[queued_unit].owner;
				let ai = || !civ3_game::player::Leader::is_human(cx.gs, owner);
				if owner == screen_player(cx) || (is_multiplayer_host(cx.gs) && ai()) {
					send_kill_unit(cx, id, player, 0);
				}
			}
		}
		if queues(cx).unit[slot] == -1 || !plays(cx, unit_ref) {
			return;
		}
		let (by, facing) = (queues(cx).by[slot], queues(cx).facing[slot]);
		match queues(cx).action[slot] {
			0 => {
				// A pause may arrive between a tap on Settle and the
				// animation finishing. A command sent then is discarded
				// while the settler still gets marked as having sent it.
				// Cancel that touch so it can be repeated after Resume.
				let interrupted = cx.ui.phone.is_some() && cx.gs.mp_peer.paused != 0;
				if cx.gs.mp_peer.turn_slices_since_reset > 3 && !interrupted {
					crate::net::senders::send_build_city(cx, Some(unit_ref));
				} else {
					queue_idle(cx, unit_ref);
				}
			}
			1 => {
				let id = cx.gs.units[unit_ref].id;
				// The unit looked up by its id twice, as the original reads
				// its place through the list each time.
				let looked = unit(cx, id).unwrap_or(unit_ref);
				let (x, y) = (cx.gs.units[looked].x, cx.gs.units[looked].y);
				let auto_bombard = queues(cx).auto_bombard[slot];
				let mut message = made::<OrderMessage>(cx, MessageKind::Bombard);
				message.unit = id;
				message.target_x = by;
				message.target_y = facing;
				message.auto_bombard = auto_bombard;
				message.x = x;
				message.y = y;
				send_message_to_all(cx, &mut message);
			}
			2 => {
				let Some(moving_unit) = unit(cx, by) else {
					return;
				};
				let direction = facing;
				let used = cx.gs.units[moving_unit].moves_used;
				if clamp_int(
					Unit::max_move_points(cx.gs, moving_unit) - used,
					0,
					MOST_POINTS,
				) == 0
				{
					return;
				}
				if Unit::can_move_unit(&mut cx.rules(), moving_unit, direction, false) == 9 {
					let mut there = DestinationInfo::default();
					Unit::destination_info_toward(cx.gs, moving_unit, direction, &mut there);
					if !Unit::act_of_aggression(&mut cx.rules(), moving_unit, there.holder, true) {
						return;
					}
				}
				let player = screen_player(cx);
				let mut message = made::<MoveIgnoreBlitzMessage>(cx, MessageKind::MoveIgnoreBlitz);
				let other = &cx.gs.units[moving_unit];
				message.player = player;
				message.unit = other.id;
				message.direction = direction;
				message.x = other.x;
				message.y = other.y;
				send_message_to_all(cx, &mut message);
			}
			3 => {
				let attacker = unit(cx, by);
				self.set_other(attacker);
				let Some(attacker) = attacker else {
					return;
				};
				if hit_points(cx, unit_ref) <= 0 || hit_points(cx, attacker) <= 0 {
					return;
				}
				let mut message = made::<PairMessage>(cx, MessageKind::BombardDefend);
				message.bombarder = cx.gs.units[unit_ref].id;
				message.attacker = cx.gs.units[attacker].id;
				send_message_to_all(cx, &mut message);
			}
			4 => {
				let player = screen_player(cx);
				let mut message = made::<CommandMessage>(cx, MessageKind::UnitAction);
				let unit = &cx.gs.units[unit_ref];
				message.player = player;
				message.unit = unit.id;
				message.command = UnitPrototype::PILLAGE_ACTION;
				message.x = unit.x;
				message.y = unit.y;
				send_message_to_all(cx, &mut message);
			}
			5 | 9 => {
				let id = cx.gs.units[unit_ref].id;
				if let Some(queued_unit) = unit(cx, id) {
					let owner = cx.gs.units[queued_unit].owner;
					if owner == screen_player(cx)
						|| (is_multiplayer_host(cx.gs) && !human(cx, owner))
					{
						send_kill_unit(cx, id, 0, 1);
					}
				}
			}
			6 => {
				// The other unit's id, from the local that the walk's last
				// look-up set (0x0046c8a8, 0x0046c8bf). Where no look-up of
				// this call set it, the original reads its frame's unset
				// local; the rewrite takes the entry's own other unit, or
				// -1 for none. Where that look-up found no unit it is 0,
				// and the original's read at its 0x20 faults; this sends -1
				// instead.
				let bomber_id = if self.other_set {
					self.other
						.map_or(-1, |bomber_unit| cx.gs.units[bomber_unit].id)
				} else {
					let bomber = queues(cx).bomber[slot];
					let own = unit(cx, bomber);
					own.map_or(-1, |bomber_unit| cx.gs.units[bomber_unit].id)
				};
				let interceptor_won = queues(cx).reset_or_interceptor_won[slot];
				let mut message = made::<AirAttackMessage>(cx, MessageKind::AirAttack);
				message.interceptor = cx.gs.units[unit_ref].id;
				message.bomber = bomber_id;
				message.x = by;
				message.y = facing;
				message.interceptor_won = interceptor_won;
				send_message_to_all(cx, &mut message);
			}
			7 | 8 => {
				let action = queues(cx).action[slot];
				let mut message = made::<AirdropMessage>(cx, MessageKind::Airdrop);
				message.unit = cx.gs.units[unit_ref].id;
				message.x = by;
				message.y = facing;
				message.passengers = u8::from(action == 7);
				send_message_to_all(cx, &mut message);
			}
			_ => {}
		}
	}

	/// The move entry `slot`: played once, its unit put at the tile it moves
	/// to.
	fn move_entry(cx: &mut UiCx<'_>, slot: usize) {
		let queue = queues(cx);
		let id = queue.move_unit[slot];
		if id == -1 || queue.move_done[slot] != 0 {
			return;
		}
		if queue.move_unit[..slot].contains(&id) {
			return;
		}
		let unit_ref = unit(cx, id);
		queues(cx).move_started[slot] = 1;
		if let Some(unit_ref) = unit_ref {
			let queue = queues(cx);
			queue.move_done[slot] = 1;
			let (x, y, step) = (
				queue.move_x[slot],
				queue.move_y[slot],
				queue.move_step[slot],
			);
			let (follow, fast) = (queue.move_follow[slot], queue.move_fast[slot]);
			// The original passes the queued bytes as full stack words.
			Unit::draw_move(&mut cx.rules(), unit_ref, x, y, step, follow, fast);
			if queues(cx).move_unit[slot] != -1 {
				let queue = queues(cx);
				let (move_x, move_y, step) = (
					queue.move_x[slot],
					queue.move_y[slot],
					queue.move_step[slot],
				);
				let (dx, dy) = civ3_game::map::map::neighbor_offset(step);
				let map = &cx.gs.scenario.map;
				let mut x = (move_x as u32).wrapping_add(dx as u32) as i32;
				if map.wrap_flags & civ3_game::map::Civ3World::WRAPS_X != 0 {
					if x < 0 {
						x = (map.width as u32).wrapping_add(x as u32) as i32;
					} else if x >= map.width {
						x -= map.width;
					}
				}
				let mut y = (move_y as u32).wrapping_add(dy as u32) as i32;
				if map.wrap_flags & civ3_game::map::Civ3World::WRAPS_Y != 0 {
					if y < 0 {
						y = (y as u32).wrapping_add(map.height as u32) as i32;
					} else if y >= map.height {
						y -= map.height;
					}
				}
				let py = ((y as u32) << 6) as i32 / 2;
				let px = ((x as u32) << 7) as i32 / 2;
				let animation = &mut cx.gs.units[unit_ref].animation;
				animation.set_current_xy(px, py);
				animation.set_requested_xy(px, py);
				if Unit::has_ability(cx.gs, unit_ref, UnitPrototype::ARMY as i32) {
					let top = cx.gs.units[unit_ref].army_top_defender;
					if top != -1
						&& let Some(d) = unit(cx, top)
					{
						cx.gs.units[d].animation.set_requested_xy(px, py);
						queue_idle(cx, d);
					}
				}
			}
		}
		Walk::clear_move(cx, slot);
		let Some(unit_ref) = unit_ref else {
			return;
		};
		let uid = cx.gs.units[unit_ref].id;
		let queue = queues(cx);
		if queue.move_unit.contains(&uid) || queue.unit.contains(&uid) {
			return;
		}
		let unit = &cx.gs.units[unit_ref];
		let an = &unit.animation;
		let centred = an.status.current_x == ((unit.x as u32) << 7) as i32 / 2 + 0x40
			&& an.status.current_y == ((unit.y as u32) << 6) as i32 / 2 + 0x20;
		if !centred
			|| (an.status.required_animation != Animation::IDLE
				&& an.status.required_animation != 0)
		{
			let (x, y) = (unit.x, unit.y);
			Unit::draw_slide(&mut cx.rules(), unit_ref, x, y, 1, 1);
		}
	}
}

/// (0x0046bf10, mp_play_animations) The queued animations and moves played
/// in the order of their times, a move before an animation of the same
/// time; the walk starts again from the first where a move changed the
/// queue of moves.
pub fn do_animations(cx: &mut UiCx<'_>) {
	use civ3_game::animation_queue::QUEUE_ENTRIES;
	cx.gs.mp_peer.animating = 1;
	let modal = |cx: &UiCx<'_>| cx.ui.window_system.modal_count != 0;
	let screen = cx.ui.console.id;
	if !modal(cx) && cx.gs.mp_peer.attacks.count == 0 {
		Console::mp_tick(cx, screen);
	}
	if cx.gs.mp_peer.attacks.count != 0 {
		ConsoleRender::update_states(cx);
	}
	if !modal(cx) {
		Console::edge_scroll(cx, screen);
	}
	let mut walk = Walk::default();
	let queue = queues(cx);
	let (mut last_move, mut last_animation) = (0usize, 0usize);
	for i in 0..QUEUE_ENTRIES {
		if queue.move_time[i] != 0 {
			last_move = i;
		}
		if queue.time[i] != 0 {
			last_animation = i;
		}
	}
	let (mut animation_slot, mut move_slot) = (0usize, 0usize);
	queue.moves_changed = 0;
	loop {
		if move_slot >= QUEUE_ENTRIES || (move_slot > last_move && animation_slot > last_animation)
		{
			break;
		}
		let queue = queues(cx);
		let move_time = queue.move_time[move_slot];
		// An animation past the last plays no more: its time is read as
		// none, as the walk's own end test would end it first.
		let time = queue.time.get(animation_slot).copied().unwrap_or(0);
		if animation_slot > last_animation || (time >= move_time && move_time != 0) {
			Walk::move_entry(cx, move_slot);
			move_slot += 1;
		} else {
			walk.play(cx, animation_slot);
			animation_slot += 1;
		}
		if queues(cx).moves_changed != 0 {
			animation_slot = 0;
			move_slot = 0;
			queues(cx).moves_changed = 0;
			continue;
		}
		if animation_slot >= QUEUE_ENTRIES {
			break;
		}
	}
	cx.gs.mp_peer.animating = 0;
}
#[cfg(test)]
mod layout_tests {
	use super::*;
	use crate::net::messages::Message;

	#[test]
	fn sizes() {
		assert_eq!(KillUnitMessage::size(), 0x3c);
		assert_eq!(
			civ3_base::original_offset!(KillUnitMessage, "count_loss"),
			0x38
		);
		assert_eq!(
			civ3_base::original_offset!(KillUnitMessage, "keep_landmass_too"),
			0x3b
		);
		assert_eq!(MoveIgnoreBlitzMessage::size(), 0x44);
		assert_eq!(
			civ3_base::original_offset!(MoveIgnoreBlitzMessage, "y"),
			0x40
		);
	}
}
