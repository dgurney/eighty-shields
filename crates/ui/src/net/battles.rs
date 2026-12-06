//! The network game's battles and animations of the poll: the battles of the
//! units whose attacks wait (the network object's `attacks`), and the queued
//! animations and moves that the other players' messages leave
//! (`civ3_game::unit::animation_queue`), with the messages they send.

use civ3_base::Fields;
use civ3_base::literals::source as literals;
use civ3_engine::animation::Animation;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::fighter::Fighter;
use civ3_game::game::clamp_int;
use civ3_game::net::message::{MessageHead, MessageKind};
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::state::find_unit;
use civ3_game::unit::{TileHolders, Unit, UnitRef};

use crate::animator_state::Animator;
use crate::engine::form::Window;
use crate::main_screen::MainScreen;
use crate::net::messages::messages;
use crate::net::poll::{human, made, send_message_to_all};
use crate::state::UiCx;

/// A unit's death that the other machines are to play (kind 0x3d, the
/// constructor 0x0047aa60's, and mp_despawn's): its id, a player [what:
/// mp_fight and the animations pass 0 or the queued entry's player, and
/// mp_despawn the killer], and the flags that the handler passes
/// unit_despawn (0x0046f8b0's case, 0x004700af to 0x004700c9).
#[derive(Clone, Debug, Default, Fields)]
pub struct DespawnMessage {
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
pub struct CaptureMessage {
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
	DespawnMessage => despawn,
	CaptureMessage => capture,
}

// ---------------------------------------------------------------- mp_fight

/// The most hit points and move points that the checks count (clamp_int's
/// bound).
const most_points: i32 = 9999;

/// The unit's hit points left, unclamped.
fn hit_points(cx: &UiCx<'_>, u: UnitRef) -> i32 {
	Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage
}

/// The other unit of the unit's network battle (unit_opponent, inlined).
fn opponent(cx: &UiCx<'_>, u: UnitRef) -> Option<UnitRef> {
	find_unit(cx.gs, cx.gs.units[u].opponent)
}

/// The end of the unit's part in its battle (unit_opponent_set's none).
fn forget_opponent(cx: &mut UiCx<'_>, u: UnitRef) {
	cx.gs.units[u].opponent = -1;
}

/// The animation's next kind (method_set_dword_at_8 on the unit's
/// animation, inlined): 1 [guess: the battle's end].
const battle_over: i32 = 1;

fn set_kind(cx: &mut UiCx<'_>, u: UnitRef, kind: i32) {
	cx.gs.units[u].animation.queued_kind = kind;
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
		.mp_object
		.battle_tiles
		.as_ref()
		.is_none_or(|tiles| tiles.get(at as usize).is_none_or(|&marked| marked != 0))
}

fn mark_battle_tile(cx: &mut UiCx<'_>, at: u32) {
	if let Some(tile) = cx
		.gs
		.mp_object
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
		.part::<MainScreen>(cx.ui.main_screen.id)
		.current_unit_holder
		.current_unit
}

fn select_none(cx: &mut UiCx<'_>) {
	let screen = cx.ui.main_screen.id;
	MainScreen::select_unit(cx, screen, None, 0);
}

/// A dead unit's death sent to the others where this machine plays it: its
/// owner is the screen player, or on the host an AI. The original's first
/// such message goes through mp_send_to_all of the network object, its
/// second through the inlined test, which are the same.
fn send_death(cx: &mut UiCx<'_>, id: i32) {
	let Some(v) = find_unit(cx.gs, id) else {
		return;
	};
	let owner = cx.gs.units[v].owner;
	if owner != screen_player(cx) && (!is_multiplayer_host(cx.gs) || human(cx, owner)) {
		return;
	}
	let mut m = made::<DespawnMessage>(cx, MessageKind::despawn);
	m.unit = id;
	m.player = 0;
	m.count_loss = 0;
	m.lose_aircraft_passengers = 0;
	m.keep_landmass = 0;
	m.keep_landmass_too = 0;
	send_message_to_all(cx, &mut m);
}

/// The battle of the waiting attacker `u`, where it may be fought this
/// round. Whether its tiles were marked.
fn fight_one(cx: &mut UiCx<'_>, u: UnitRef) -> bool {
	if clamp_int(hit_points(cx, u), 0, most_points) == 0 {
		return false;
	}
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	if cx.gs.scenario.map.in_bounds(x, y)
		&& let Some(o) = opponent(cx, u)
	{
		let (ox, oy) = (cx.gs.units[o].x, cx.gs.units[o].y);
		if !cx.gs.scenario.map.in_bounds(ox, oy) {
			return false;
		}
	}
	cx.gs.mp_object.fighting = 1;
	let mut target = TileHolders::default();
	let direction = cx.gs.units[u].attack_direction;
	Unit::holders_toward(cx.gs, u, direction, &mut target);
	if Some(u) == current_unit(cx) {
		select_none(cx);
	}
	let current = current_unit(cx);
	if opponent(cx, u) == current {
		select_none(cx);
	}
	if cx.gs.mp_object.battle_tiles.is_none() {
		return false;
	}
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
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
	let direction = cx.gs.units[u].attack_direction;
	if !Fighter::fight(&mut cx.rules(), u, direction, None) {
		return true;
	}
	set_kind(cx, u, battle_over);
	if let Some(o) = opponent(cx, u) {
		set_kind(cx, o, battle_over);
	}
	let won = Unit::after_win(&mut cx.rules(), u, target.x, target.y, target.holder);
	if won == 2 {
		// The unit stays where it fought from, on the map, and the tile it
		// won toward is another: the host moves it in.
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let map = &cx.gs.scenario.map;
		if x >= 0 && x < map.width && y >= 0 && y < map.height && (x != target.x || y != target.y) {
			if let Some(city) = civ3_game::map::map::city_at(cx.gs, target.x, target.y) {
				let id = cx.gs.cities[city].id;
				if let Some(flag) = cx.gs.mp_object.city_flags.get_mut(id as u32 as usize) {
					*flag = 0;
				}
			}
			if is_multiplayer_host(cx.gs) {
				let direction = cx.gs.units[u].attack_direction;
				let used = cx.gs.units[u].moves_used;
				if clamp_int(Unit::max_move_points(cx.gs, u) - used, 0, most_points) != 0 {
					let mut go = true;
					// Into a tile of a player at peace, only with the war
					// confirmed.
					if Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, false) == 9 {
						let mut there = TileHolders::default();
						Unit::holders_toward(cx.gs, u, direction, &mut there);
						go = Unit::confirm_war(&mut cx.rules(), u, there.holder, true);
					}
					if go {
						let player = screen_player(cx);
						let mut m = made::<CaptureMessage>(cx, MessageKind::capture);
						let unit = &cx.gs.units[u];
						m.player = player;
						m.unit = unit.id;
						m.direction = direction;
						m.x = unit.x;
						m.y = unit.y;
						send_message_to_all(cx, &mut m);
					}
				}
			}
		}
	} else if won == 3 {
		let rate = cx.gs.scenario.rules.road_movement_rate;
		cx.gs.units[u].moves_used += rate as u32 as i32;
	}
	if let Some(o) = opponent(cx, u) {
		set_kind(cx, o, battle_over);
		forget_opponent(cx, o);
	}
	if let Some(o) = opponent(cx, u) {
		Unit::set_network_ready(cx.gs, o, true);
	}
	set_kind(cx, u, battle_over);
	forget_opponent(cx, u);
	Unit::set_network_ready(cx.gs, u, true);
	true
}

/// Whether the attack of `u` is over: the unit ready or dead, or its
/// opponent so.
fn attack_over(cx: &UiCx<'_>, u: UnitRef) -> bool {
	if cx.gs.units[u].network_ready != 0 || hit_points(cx, u) <= 0 {
		return true;
	}
	let Some(o) = opponent(cx, u) else {
		return false;
	};
	cx.gs.units[o].network_ready != 0 || hit_points(cx, o) <= 0
}

/// The end of the over attack of `u`: both units out of the battle and
/// ready, the living sent as moved, the dead as despawned.
fn end_attack(cx: &mut UiCx<'_>, u: UnitRef) {
	let o = opponent(cx, u);
	if let Some(o) = o {
		forget_opponent(cx, o);
		Unit::set_network_ready(cx.gs, o, true);
	}
	forget_opponent(cx, u);
	Unit::set_network_ready(cx.gs, u, true);
	if hit_points(cx, u) > 0 {
		crate::net::senders::send_unit_moved(cx, u, 0);
		forget_opponent(cx, u);
		Unit::set_network_ready(cx.gs, u, true);
	}
	if let Some(o) = o
		&& hit_points(cx, o) > 0
	{
		crate::net::senders::send_unit_moved(cx, o, 0);
		forget_opponent(cx, o);
		Unit::set_network_ready(cx.gs, o, true);
	}
	if hit_points(cx, u) <= 0 {
		let id = cx.gs.units[u].id;
		send_death(cx, id);
	}
	if let Some(o) = o
		&& hit_points(cx, o) <= 0
	{
		let id = cx.gs.units[o].id;
		send_death(cx, id);
	}
}

/// The node taken off the attacks' list and deleted (its slot 0, the
/// scalar deleting destructor).
fn remove_node(cx: &mut UiCx<'_>, node: civ3_game::unit_id_list::UnitIdNodeRef) {
	use civ3_game::unit_id_list::UnitIdNode;
	let list = &mut cx.gs.mp_object.attacks;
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
	UnitIdNode::delete_with(&mut list.nodes, node, 1);
	list.count -= 1;
}

/// (0x00469b70, mp_fight) The battles of the units whose attacks wait, once
/// a step (or `again`): each where neither of its tiles has had one this
/// round; then the attacks that are over ended and dropped. Whether one was
/// fought.
pub fn fight_attacks(cx: &mut UiCx<'_>, again: bool) -> bool {
	let mut fought = false;
	if cx.gs.mp_object.fought != 0 && !again {
		return false;
	}
	if cx.gs.mp_object.battle_tiles.is_none() || cx.gs.mp_object.animating != 0 {
		return true;
	}
	let n = cx.gs.scenario.map.tile_count as usize;
	if let Some(tiles) = cx.gs.mp_object.battle_tiles.as_mut() {
		// The map's count of bytes, within the buffer the game's start made
		// for it.
		let n = n.min(tiles.len());
		tiles[..n].fill(0);
	}
	let mut at = cx.gs.mp_object.attacks.first;
	while let Some(node) = at {
		let id = cx.gs.mp_object.attacks.nodes[node].id;
		if let Some(u) = find_unit(cx.gs, id)
			&& fight_one(cx, u)
		{
			fought = true;
		}
		// The list is the network object's, which the battle leaves as it
		// is; a node the battle took off ends the walk.
		at = cx.gs.mp_object.attacks.nodes.get(node).and_then(|n| n.next);
	}
	let mut at = cx.gs.mp_object.attacks.first;
	while let Some(node) = at {
		let id = cx.gs.mp_object.attacks.nodes[node].id;
		let u = find_unit(cx.gs, id);
		if let Some(u) = u
			&& !attack_over(cx, u)
		{
			at = cx.gs.mp_object.attacks.nodes[node].next;
			continue;
		}
		if let Some(u) = u {
			end_attack(cx, u);
		}
		at = cx.gs.mp_object.attacks.nodes.get(node).and_then(|n| n.next);
		if cx.gs.mp_object.attacks.nodes.get(node).is_some() {
			remove_node(cx, node);
		}
	}
	cx.gs.mp_object.fighting = 0;
	cx.gs.mp_object.fought = 1;
	fought
}

// ---------------------------------------------------------------- mp_play_animations

/// The unit's attack's animation toward a direction of its own, and the
/// animations of the kinds that hide the unit's other drawing while they
/// play (animating, unknown_1dc) [what: 12].
const kind_12: i32 = 12;
/// The command that an action 4's message sends [what: 0x10000008].
const action_4_command: u32 = 0x1000_0008;
const facing_down: i32 = 3;

/// A queued animation's own message kinds: a unit's order (0x0047a990's).
#[derive(Clone, Debug, Default, Fields)]
pub struct OrderMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub by: i32,
	/// 0x38
	pub facing: i32,
	/// 0x3c
	pub flag: u8,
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
	pub unit: i32,
	/// 0x34
	pub other: i32,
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
pub struct InterceptedMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub unit: i32,
	/// 0x34
	pub other: i32,
	/// 0x38
	pub x: i32,
	/// 0x3c
	pub y: i32,
	/// 0x40
	pub flag: u8,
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
	pub flag: u8,
	pub pad3d: [u8; 3],
}

messages! {
	OrderMessage => unit_order,
	PairMessage => defensive_bombard,
	CommandMessage => unit_command,
	InterceptedMessage => intercepted,
	AirdropMessage => airdrop,
}

/// A death's message (0x0047aa60, inlined) of the unit, sent through
/// mp_send_to_all.
fn send_despawn(cx: &mut UiCx<'_>, id: i32, player: i32, flag_1: u8) {
	let mut m = made::<DespawnMessage>(cx, MessageKind::despawn);
	m.unit = id;
	m.player = player;
	m.count_loss = 0;
	m.lose_aircraft_passengers = flag_1;
	m.keep_landmass = 0;
	m.keep_landmass_too = 0;
	send_message_to_all(cx, &mut m);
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
fn plays(cx: &UiCx<'_>, u: UnitRef) -> bool {
	let owner = cx.gs.units[u].owner;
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
	&mut cx.gs.mp_object.animation_queues
}

fn unit(cx: &UiCx<'_>, id: i32) -> Option<UnitRef> {
	find_unit(cx.gs, id)
}

impl Walk {
	fn set_other(&mut self, o: Option<UnitRef>) {
		self.other = o;
		self.other_set = true;
	}

	fn clear(cx: &mut UiCx<'_>, a: usize) {
		let q = queues(cx);
		q.unit[a] = -1;
		q.kind[a] = 0;
		q.player[a] = -1;
		q.played[a] = 0;
		q.flag_b[a] = 0;
		q.action[a] = -1;
		q.by[a] = -1;
		q.facing[a] = -1;
		q.byte_38268[a] = 0;
		q.time[a] = 0;
		q.started[a] = 0;
	}

	fn clear_move(cx: &mut UiCx<'_>, m: usize) {
		let q = queues(cx);
		q.move_unit[m] = -1;
		q.move_x[m] = -1;
		q.move_y[m] = -1;
		q.move_step[m] = 0;
		q.move_follow[m] = 0;
		q.move_fast[m] = 0;
		q.move_done[m] = 0;
		q.move_time[m] = 0;
		q.move_started[m] = 0;
	}

	/// The animation entry `a`: played once, its unit's first.
	fn play(&mut self, cx: &mut UiCx<'_>, a: usize) {
		let q = queues(cx);
		let id = q.unit[a];
		if id == -1 || q.played[a] != 0 {
			return;
		}
		if q.unit[..a].contains(&id) {
			return;
		}
		let u = unit(cx, id);
		queues(cx).started[a] = 1;
		if let Some(u) = u {
			let kind = queues(cx).kind[a];
			if kind == kind_12 || kind == Animation::fortify {
				cx.ui.animator_mut().animating = 1;
				cx.gs.units[u].unknown_1dc = 1;
			}
			queues(cx).played[a] = 1;
			let action = queues(cx).action[a];
			let attack_like = matches!(action, 1 | 3 | 4 | 5 | 9 | 6 | 7 | 8);
			let (city_form, advisors) = (cx.ui.city_form.id, cx.ui.advisors.id);
			if attack_like {
				if !window_open(cx, city_form)
					&& !window_open(cx, advisors)
					&& !Unit::has_ability(cx.gs, u, UnitType::nuclear as i32)
					&& !Unit::has_ability(cx.gs, u, UnitType::cruise_missile as i32)
				{
					cx.gs.units[u].unknown_1dc = 1;
					let (by, facing) = (queues(cx).by[a], queues(cx).facing[a]);
					match action {
						1 => {
							let (dx, dy) = (by - cx.gs.units[u].x, facing - cx.gs.units[u].y);
							let direction = direction_of(cx, dx, dy);
							Unit::play_attack_animation(&mut cx.rules(), u, direction);
							cx.gs.units[u].unknown_1dc = 0;
						}
						3 => {
							let o = unit(cx, by);
							self.set_other(o);
							if let Some(o) = o {
								let dx = cx.gs.units[o].x - cx.gs.units[u].x;
								let dy = cx.gs.units[o].y - cx.gs.units[u].y;
								let direction = direction_of(cx, dx, dy);
								Unit::play_attack_animation(&mut cx.rules(), u, direction);
							}
							cx.gs.units[u].unknown_1dc = 0;
						}
						4 => {
							Unit::play_attack_animation(&mut cx.rules(), u, facing_down);
							cx.gs.units[u].unknown_1dc = 0;
						}
						5 | 9 => {
							if cx.gs.units[u].owner == screen_player(cx) {
								let key = if action == 5 {
									literals::str_air_sam_intercepted.get()
								} else {
									literals::str_air_flak_intercepted.get()
								};
								let screen = cx.ui.main_screen.id;
								MainScreen::map_message(cx, screen, by, facing, key, 0);
							}
						}
						6 => {
							let other = queues(cx).other[a];
							self.set_other(unit(cx, other));
						}
						_ => {}
					}
				}
			} else if !window_open(cx, city_form) && !window_open(cx, advisors) {
				let kind = queues(cx).kind[a];
				Animator::play_unit(cx, u, kind, 0);
			}
			self.after(cx, a, u);
		}
		Walk::clear(cx, a);
	}

	/// An animation's end: the unit's drawing back, a fortifying's run, and
	/// what the other machines are sent, where this one plays the unit.
	fn after(&mut self, cx: &mut UiCx<'_>, a: usize, u: UnitRef) {
		let q = queues(cx);
		let (kind, action) = (q.kind[a], q.action[a]);
		if kind == kind_12 || kind == Animation::fortify || action == 1 {
			cx.gs.units[u].unknown_1dc = 0;
			cx.ui.animator_mut().animating = 0;
		}
		let q = queues(cx);
		if q.flag_b[a] != 0 && q.kind[a] != kind_12 && q.action[a] != 6 {
			set_kind(cx, u, battle_over);
			Animator::run(cx);
			cx.ui.animator_mut().animating = 0;
		}
		if queues(cx).player[a] != -1 && plays(cx, u) {
			let (player, id) = (queues(cx).player[a], cx.gs.units[u].id);
			if let Some(v) = unit(cx, id) {
				let owner = cx.gs.units[v].owner;
				let ai = || civ3_game::player::Player::is_human(cx.gs, owner) & 0xff == 0;
				if owner == screen_player(cx) || (is_multiplayer_host(cx.gs) && ai()) {
					send_despawn(cx, id, player, 0);
				}
			}
		}
		if queues(cx).unit[a] == -1 || !plays(cx, u) {
			return;
		}
		let (by, facing) = (queues(cx).by[a], queues(cx).facing[a]);
		match queues(cx).action[a] {
			0 => {
				if cx.gs.mp_object.steps_since_reset > 3 {
					crate::net::senders::send_build_city(cx, Some(u));
				} else {
					set_kind(cx, u, battle_over);
				}
			}
			1 => {
				let id = cx.gs.units[u].id;
				// The unit looked up by its id twice, as the original reads
				// its place through the list each time.
				let looked = unit(cx, id).unwrap_or(u);
				let (x, y) = (cx.gs.units[looked].x, cx.gs.units[looked].y);
				let flag = queues(cx).byte_38268[a];
				let mut m = made::<OrderMessage>(cx, MessageKind::unit_order);
				m.unit = id;
				m.by = by;
				m.facing = facing;
				m.flag = flag;
				m.x = x;
				m.y = y;
				send_message_to_all(cx, &mut m);
			}
			2 => {
				let Some(o) = unit(cx, by) else {
					return;
				};
				let direction = facing;
				let used = cx.gs.units[o].moves_used;
				if clamp_int(Unit::max_move_points(cx.gs, o) - used, 0, most_points) == 0 {
					return;
				}
				if Unit::can_move_to_adjacent_tile(&mut cx.rules(), o, direction, false) == 9 {
					let mut there = TileHolders::default();
					Unit::holders_toward(cx.gs, o, direction, &mut there);
					if !Unit::confirm_war(&mut cx.rules(), o, there.holder, true) {
						return;
					}
				}
				let player = screen_player(cx);
				let mut m = made::<CaptureMessage>(cx, MessageKind::capture);
				let other = &cx.gs.units[o];
				m.player = player;
				m.unit = other.id;
				m.direction = direction;
				m.x = other.x;
				m.y = other.y;
				send_message_to_all(cx, &mut m);
			}
			3 => {
				let o = unit(cx, by);
				self.set_other(o);
				let Some(o) = o else {
					return;
				};
				if hit_points(cx, u) <= 0 || hit_points(cx, o) <= 0 {
					return;
				}
				let mut m = made::<PairMessage>(cx, MessageKind::defensive_bombard);
				m.unit = cx.gs.units[u].id;
				m.other = cx.gs.units[o].id;
				send_message_to_all(cx, &mut m);
			}
			4 => {
				let player = screen_player(cx);
				let mut m = made::<CommandMessage>(cx, MessageKind::unit_command);
				let unit = &cx.gs.units[u];
				m.player = player;
				m.unit = unit.id;
				m.command = action_4_command;
				m.x = unit.x;
				m.y = unit.y;
				send_message_to_all(cx, &mut m);
			}
			5 | 9 => {
				let id = cx.gs.units[u].id;
				if let Some(v) = unit(cx, id) {
					let owner = cx.gs.units[v].owner;
					if owner == screen_player(cx)
						|| (is_multiplayer_host(cx.gs) && !human(cx, owner))
					{
						send_despawn(cx, id, 0, 1);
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
				let other_id = if self.other_set {
					self.other.map_or(-1, |o| cx.gs.units[o].id)
				} else {
					let other = queues(cx).other[a];
					let own = unit(cx, other);
					own.map_or(-1, |o| cx.gs.units[o].id)
				};
				let flag = queues(cx).flag_b[a];
				let mut m = made::<InterceptedMessage>(cx, MessageKind::intercepted);
				m.unit = cx.gs.units[u].id;
				m.other = other_id;
				m.x = by;
				m.y = facing;
				m.flag = flag;
				send_message_to_all(cx, &mut m);
			}
			7 | 8 => {
				let action = queues(cx).action[a];
				let mut m = made::<AirdropMessage>(cx, MessageKind::airdrop);
				m.unit = cx.gs.units[u].id;
				m.x = by;
				m.y = facing;
				m.flag = u8::from(action == 7);
				send_message_to_all(cx, &mut m);
			}
			_ => {}
		}
	}

	/// The move entry `m`: played once, its unit put at the tile it moves
	/// to.
	fn move_entry(cx: &mut UiCx<'_>, m: usize) {
		let q = queues(cx);
		let id = q.move_unit[m];
		if id == -1 || q.move_done[m] != 0 {
			return;
		}
		if q.move_unit[..m].contains(&id) {
			return;
		}
		let u = unit(cx, id);
		queues(cx).move_started[m] = 1;
		if let Some(u) = u {
			let q = queues(cx);
			q.move_done[m] = 1;
			let (x, y, step) = (q.move_x[m], q.move_y[m], q.move_step[m]);
			let (follow, fast) = (q.move_follow[m], q.move_fast[m]);
			// The original passes the queued bytes as full stack words.
			Unit::animate_move(&mut cx.rules(), u, x, y, step, follow, fast);
			if queues(cx).move_unit[m] != -1 {
				let (mut dx, mut dy) = (0, 0);
				let q = queues(cx);
				let (move_x, move_y, step) = (q.move_x[m], q.move_y[m], q.move_step[m]);
				civ3_game::map::map::neighbor_offset(step, &mut dx, &mut dy);
				let map = &cx.gs.scenario.map;
				let mut x = (move_x as u32).wrapping_add(dx as u32) as i32;
				if map.wrap_flags & civ3_game::map::Map::wraps_x != 0 {
					if x < 0 {
						x = (map.width as u32).wrapping_add(x as u32) as i32;
					} else if x >= map.width {
						x -= map.width;
					}
				}
				let mut y = (move_y as u32).wrapping_add(dy as u32) as i32;
				if map.wrap_flags & civ3_game::map::Map::wraps_y != 0 {
					if y < 0 {
						y = (y as u32).wrapping_add(map.height as u32) as i32;
					} else if y >= map.height {
						y -= map.height;
					}
				}
				let py = ((y as u32) << 6) as i32 / 2;
				let px = ((x as u32) << 7) as i32 / 2;
				let animation = &mut cx.gs.units[u].animation;
				animation.set_position(px, py);
				animation.set_target(px, py);
				if Unit::has_ability(cx.gs, u, UnitType::army as i32) {
					let top = cx.gs.units[u].army_top_defender;
					if top != -1
						&& let Some(d) = unit(cx, top)
					{
						cx.gs.units[d].animation.set_target(px, py);
						set_kind(cx, d, battle_over);
					}
				}
			}
		}
		Walk::clear_move(cx, m);
		let Some(u) = u else {
			return;
		};
		let uid = cx.gs.units[u].id;
		let q = queues(cx);
		if q.move_unit.contains(&uid) || q.unit.contains(&uid) {
			return;
		}
		let unit = &cx.gs.units[u];
		let an = &unit.animation;
		let centred = an.x == ((unit.x as u32) << 7) as i32 / 2 + 0x40
			&& an.y == ((unit.y as u32) << 6) as i32 / 2 + 0x20;
		if !centred || (an.queued_kind != Animation::idle && an.queued_kind != 0) {
			let (x, y) = (unit.x, unit.y);
			Unit::animate_battle_move(&mut cx.rules(), u, x, y, 1, 1);
		}
	}
}

/// (0x0046bf10, mp_play_animations) The queued animations and moves played
/// in the order of their times, a move before an animation of the same
/// time; the walk starts again from the first where a move changed the
/// queue of moves.
pub fn play_animations(cx: &mut UiCx<'_>) {
	use civ3_game::animation_queue::queue_entries;
	cx.gs.mp_object.animating = 1;
	let modal = |cx: &UiCx<'_>| cx.ui.ui_defaults.modal_count != 0;
	let screen = cx.ui.main_screen.id;
	if !modal(cx) && cx.gs.mp_object.attacks.count == 0 {
		MainScreen::mp_tick(cx, screen);
	}
	if cx.gs.mp_object.attacks.count != 0 {
		Animator::run(cx);
	}
	if !modal(cx) {
		MainScreen::edge_scroll(cx, screen);
	}
	let mut w = Walk::default();
	let q = queues(cx);
	let (mut last_move, mut last) = (0usize, 0usize);
	for i in 0..queue_entries {
		if q.move_time[i] != 0 {
			last_move = i;
		}
		if q.time[i] != 0 {
			last = i;
		}
	}
	let (mut a, mut m) = (0usize, 0usize);
	q.moves_changed = 0;
	loop {
		if m >= queue_entries || (m > last_move && a > last) {
			break;
		}
		let q = queues(cx);
		let move_time = q.move_time[m];
		// An animation past the last plays no more: its time is read as
		// none, as the walk's own end test would end it first.
		let time = q.time.get(a).copied().unwrap_or(0);
		if a > last || (time >= move_time && move_time != 0) {
			Walk::move_entry(cx, m);
			m += 1;
		} else {
			w.play(cx, a);
			a += 1;
		}
		if queues(cx).moves_changed != 0 {
			a = 0;
			m = 0;
			queues(cx).moves_changed = 0;
			continue;
		}
		if a >= queue_entries {
			break;
		}
	}
	cx.gs.mp_object.animating = 0;
}
#[cfg(test)]
mod layout_tests {
	use super::*;
	use crate::net::messages::Message;

	#[test]
	fn sizes() {
		assert_eq!(DespawnMessage::size(), 0x3c);
		assert_eq!(
			civ3_base::original_offset!(DespawnMessage, "count_loss"),
			0x38
		);
		assert_eq!(
			civ3_base::original_offset!(DespawnMessage, "keep_landmass_too"),
			0x3b
		);
		assert_eq!(CaptureMessage::size(), 0x44);
		assert_eq!(civ3_base::original_offset!(CaptureMessage, "y"), 0x40);
	}
}
