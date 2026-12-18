//! The handler of the network game's turn's step, the host's, and its
//! helpers (`net::received`).

use civ3_base::x86::bit;
use civ3_game::city::find_city;
use civ3_game::game::Game;
use civ3_game::net::message::{GUARANTEED, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::path_manager::PathManager;
use civ3_game::player::Leader;
use civ3_game::state::find_unit;
use civ3_game::unit::{Unit, UnitRef};

use crate::main_screen::Console;
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::messages::Message;
use crate::net::mp_setup;
use crate::net::received::{TurnSlicesMessage, UpdateFlagsMessage};
use crate::net::senders::{
	game_type, kind_sent_before_start, send_faction_upkeep, send_unit_upkeep,
};
use crate::state::UiCx;

/// The bit of a player's id in the game's masks of players.
fn bit_of(cx: &UiCx<'_>, player: usize) -> u32 {
	bit(cx.gs.players[player].id)
}

/// The unit's turn (its vtable's ai_take_turn) and, where it is still on the
/// map, its turn's start.
fn unit_turn(cx: &mut UiCx<'_>, unit: UnitRef) {
	Unit::ai_take_turn(&mut cx.rules(), unit);
	let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	if cx.gs.scenario.map.in_bounds(x, y) {
		Unit::upkeep(&mut cx.rules(), unit);
	}
}

/// Whether the unit is on the map.
fn on_map(cx: &UiCx<'_>, unit_ref: UnitRef) -> bool {
	let unit = &cx.gs.units[unit_ref];
	cx.gs.scenario.map.in_bounds(unit.x, unit.y)
}

/// (0x00476330, mp_receive_faction_upkeep) The turn's step: the waiting battles
/// fought, the occupied cities taken; on the host the steps' interval sent;
/// the step of the turn's upkeep sent, the cities queued for abandonment
/// counted down and abandoned, the audiences' waits counted down; the
/// units' and players' turns (the people's in simultaneous or turn-based play, the
/// AI's and the world's in turnless play); a saved game's units without
/// moves sent; on the host the players' contacts sent; the autosave, the
/// deferred deletions flushed, and the players' panel's bar to the next
/// step.
pub fn receive_faction_upkeep(cx: &mut UiCx<'_>) {
	// The frame's two messages: the interval's 0x1064 and the players'
	// contacts' 0x1030 below the entry esp (the original's _chkstk of
	// 0x1064 and its three pushes); the calls go below them.
	let fight = |cx: &mut UiCx<'_>| crate::net::battles::fight_attacks(cx, true);
	if fight(cx) {
		let mut k = 0;
		while k < 500 && fight(cx) {
			k += 1;
		}
	}
	take_occupied_cities(cx);
	cx.gs.mp_peer.waiting = 1;
	if is_multiplayer_host(cx.gs) {
		let interval = step_interval_of(cx, false);
		let mut m = TurnSlicesMessage::default();
		make(
			cx,
			&mut m.head,
			MessageKind::TurnSlices,
			TurnSlicesMessage::size(),
			0,
			0,
		);
		m.interval = interval;
		crate::net::poll::send_message_to_all(cx, &mut m);
	}
	send_faction_upkeep(cx, 0);
	// The turns done of the players' machines, nine bytes.
	cx.gs.mp_peer.turn_done = [0; 9];
	let count = civ3_game::net::civ3_peer::MpAbandons::COUNT as usize;
	for k in 0..count {
		let id = cx.ui.net.mp_abandons.city[k];
		if id == -1 {
			continue;
		}
		let Some(city) = find_city(&cx.gs.city_list, id) else {
			continue;
		};
		let steps = cx.ui.net.mp_abandons.steps[k];
		if steps > 0 {
			cx.ui.net.mp_abandons.steps[k] = steps - 1;
			continue;
		}
		let by = cx.ui.net.mp_abandons.player[k];
		let owner = i32::from(cx.gs.cities[city].owner);
		if owner == by && cx.gs.players[owner as usize].city_count > 1 {
			let main = cx.ui.console.id;
			Console::abandon_city(cx, main, id, by);
		}
		let abandons = &mut cx.ui.net.mp_abandons;
		abandons.city[k] = -1;
		abandons.player[k] = -1;
		abandons.steps[k] = -1;
	}
	for wait in cx.gs.mp_peer.audience_wait.iter_mut() {
		let left = *wait - 1;
		*wait = left;
		*wait = if left <= 0 { 0 } else { left };
	}
	if game_type(cx) != mp_setup::TURNLESS {
		let mut k = 0;
		while k <= cx.gs.unit_list.last {
			let at = k;
			k += 1;
			let Some(unit) = find_unit(cx.gs, at) else {
				continue;
			};
			if !on_map(cx, unit) {
				continue;
			}
			let owner = cx.gs.units[unit].owner as usize;
			if cx.gs.game.human_players & bit_of(cx, owner) == 0 {
				continue;
			}
			unit_turn(cx, unit);
		}
		for p in 0..Leader::COUNT as usize {
			cx.gs.mp_peer.run_sent[p] = 0;
			let b = bit_of(cx, p);
			if cx.gs.game.active_players & b != 0 && cx.gs.game.human_players & b != 0 {
				Leader::ai_diplomacy_upkeep(&mut cx.rules(), p as i32);
			}
		}
		civ3_game::turn_loop::game_upkeep(&mut cx.rules());
	} else {
		let mut k = 0;
		while k <= cx.gs.unit_list.last {
			let at = k;
			k += 1;
			let Some(unit) = find_unit(cx.gs, at) else {
				continue;
			};
			let owner = cx.gs.units[unit].owner as usize;
			if cx.gs.players[owner].id != 0 || !on_map(cx, unit) {
				continue;
			}
			unit_turn(cx, unit);
		}
		for p in 0..Leader::COUNT as usize {
			let b = bit_of(cx, p);
			if cx.gs.game.active_players & b == 0 {
				continue;
			}
			if cx.gs.players[p].id != 0 && cx.gs.game.human_players & b == 0 {
				continue;
			}
			Leader::faction_upkeep(&mut cx.rules(), p as i32);
			Leader::ai_diplomacy_upkeep(&mut cx.rules(), p as i32);
		}
		if cx.gs.quit_game == 0 {
			Game::ai_trade_upkeep(&mut cx.rules());
			civ3_game::turn_loop::turn_upkeep(&mut cx.rules());
		}
		PathManager::recompute_all_trade(&mut cx.rules(), false);
	}
	if cx.ui.net.mp_setup.game_kind == mp_setup::SAVED_GAME {
		let mut k = 0;
		while k <= cx.gs.unit_list.last {
			let at = k;
			k += 1;
			let Some(unit) = find_unit(cx.gs, at) else {
				continue;
			};
			if cx.gs.mp_peer.moves_held() {
				continue;
			}
			let used = cx.gs.units[unit].moves_used;
			if Unit::max_move_points(cx.gs, unit).wrapping_sub(used) > 0 {
				continue;
			}
			send_unit_upkeep(cx, unit, 0);
		}
	}
	if is_multiplayer_host(cx.gs) {
		let mut m = UpdateFlagsMessage::default();
		make(
			cx,
			&mut m.head,
			MessageKind::UpdateFlags,
			UpdateFlagsMessage::size(),
			0,
			0,
		);
		for p in 0..Leader::COUNT as usize {
			for k in 0..32 {
				m.contact[p][k] = cx.gs.players[p].contact[k];
			}
		}
		if cx.gs.mp_peer.started() || kind_sent_before_start(m.head.kind) {
			let body = m.body();
			message_send(cx, TO_ALL, &mut m.head, &body, GUARANTEED);
		}
	}
	civ3_game::save::save::autosave(&mut cx.rules());
	civ3_game::trash_array::deferred_deletions_flush(&mut cx.rules());
	let main = cx.ui.console.id;
	Console::update_ready_units(cx, main);
	let mp = &mut cx.gs.mp_peer;
	let step = mp.turn_slice;
	mp.waiting = 0;
	mp.progress_from = step;
	let interval = if cx.ui.net.mp_setup.turn_timer != -1 {
		cx.gs.mp_peer.turn_slices_between_faction_upkeep
	} else {
		-1
	};
	let turns = u32::from(game_type(cx) != mp_setup::TURNLESS) + 1;
	cx.gs.mp_peer.progress_to = turns
		.wrapping_mul(interval as u32)
		.wrapping_add(step as u32) as i32;
}

/// (0x00476cd0, mp_step_interval_of) The steps' interval: the rules' base
/// time, and their times of a unit and a city by the most units without
/// orders and the most cities that a player has, twice for the Slow timer,
/// three quarters for the Fast, then twice, and half that in a game of type
/// 2; the network object's where `set`.
pub fn step_interval_of(cx: &mut UiCx<'_>, set: bool) -> i32 {
	let base = cx.gs.scenario.game_setup.mp_base_time;
	crate::net::poll::weigh_players(cx);
	let rules = &cx.gs.scenario.game_setup;
	let mp = &cx.gs.mp_peer;
	// The original's arithmetic, which wraps.
	let units = (mp.most_idle_units as u32).wrapping_mul(rules.mp_unit_time as u32);
	let cities = (mp.most_cities as u32).wrapping_mul(rules.mp_city_time as u32);
	let mut v = units.wrapping_add(cities.wrapping_add(base as u32)) as i32;
	let timer = cx.ui.net.mp_setup.turn_timer;
	if timer == 0 {
		v = (v as u32).wrapping_mul(2) as i32;
	} else if timer == 2 {
		v = ((v / 4) as u32).wrapping_mul(3) as i32;
	}
	v = (v as u32).wrapping_mul(2) as i32;
	if game_type(cx) == mp_setup::TURNLESS {
		v /= 2;
	}
	if set {
		cx.gs.mp_peer.turn_slices_between_faction_upkeep = v;
	}
	v
}

/// (0x00476c00, mp_take_occupied_cities) Each city on the map whose tile
/// holds no unit of its owner's and another player's but the barbarians':
/// taken by the last of them.
pub fn take_occupied_cities(cx: &mut UiCx<'_>) {
	// The tile's next unit's slot of its chain, the frame's local at 0x10
	// below the entry esp, which tile_units_get writes; the calls go below.
	let mut next = 0i32;
	let mut k = 0;
	while k <= cx.gs.city_list.last {
		let at = k;
		k += 1;
		let Some(city) = find_city(&cx.gs.city_list, at) else {
			continue;
		};
		let (x, y) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		let map = &cx.gs.scenario.map;
		if !map.in_bounds(x, y) {
			continue;
		}
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(y as u32)
			.wrapping_add(u32::from((x as u16) >> 1))
			& 0xffff;
		let tile = map.tile(cx.gs, index as i32);
		let first = cx.gs.tiles[tile].stack_index();
		let mut id = cx.gs.tile_units.get(first, &mut next);
		if id == -1 {
			continue;
		}
		// Of the units there, whether one is the city owner's, and the last
		// of another player's but the barbarians'.
		let mut owners = false;
		let mut taker = 0;
		let mut by: Option<UnitRef> = None;
		let owner = i32::from(cx.gs.cities[city].owner);
		loop {
			if let Some(unit) = find_unit(cx.gs, id) {
				let owner_id = cx.gs.units[unit].owner;
				if owner_id == owner {
					owners = true;
				} else if owner_id > 0 {
					taker = owner_id;
					by = Some(unit);
				}
			}
			// The chain walked inline, as the original's: a slot outside the
			// slots ends it with no_unit.
			let list = &cx.gs.tile_units;
			let slot = next;
			match list.slots.as_ref() {
				Some(slots) if slot >= 0 && slot <= list.last => {
					let s = slots[slot as usize];
					next = s.next;
					id = s.unit;
				}
				_ => {
					next = -1;
					id = list.no_unit;
				}
			}
			if id == -1 {
				break;
			}
		}
		if !owners && taker > 0 {
			Leader::acquire_city(&mut cx.rules(), taker, city, by, true, false);
		}
	}
}
