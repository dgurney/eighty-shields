//! The handler of the network game's turn's step, the host's, and its
//! helpers (`net::received`).

use civ3_base::literals::source::str_city_net_update;
use civ3_base::x86::bit;
use civ3_game::city::find_city;
use civ3_game::engine::graphics::unit_art::UnitArtRules;
use civ3_game::game::Game;
use civ3_game::net::message::{MessageKind, guaranteed, to_all};
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::player::Player;
use civ3_game::score::History;
use civ3_game::state::find_unit;
use civ3_game::trade_net::TradeNet;
use civ3_game::unit::{Unit, UnitRef};

use crate::main_screen::MainScreen;
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::messages::Message;
use crate::net::mp_setup;
use crate::net::received::{ContactsMessage, IntervalMessage};
use crate::net::senders::{game_type, kind_sent_before_start, send_step, send_unit_moved};
use crate::state::UiCx;

/// The bit of a player's id in the game's masks of players.
fn bit_of(cx: &UiCx<'_>, player: usize) -> u32 {
	bit(cx.gs.players[player].id)
}

/// The unit's turn (its vtable's take_turn) and, where it is still on the
/// map, its turn's start.
fn unit_turn(cx: &mut UiCx<'_>, u: UnitRef) {
	Unit::take_turn(&mut cx.rules(), u);
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	if cx.gs.scenario.map.in_bounds(x, y) {
		Unit::start_turn(&mut cx.rules(), u);
	}
}

/// Whether the unit is on the map.
fn on_map(cx: &UiCx<'_>, u: UnitRef) -> bool {
	let unit = &cx.gs.units[u];
	cx.gs.scenario.map.in_bounds(unit.x, unit.y)
}

/// (0x00476330, mp_receive_step) The turn's step: the waiting battles
/// fought, the occupied cities taken; on the host the steps' interval sent;
/// the step of the turn's upkeep sent, the cities queued for abandonment
/// counted down and abandoned, the audiences' waits counted down; the
/// units' and players' turns (the people's in a game of type 0 or 1, the
/// AI's and the world's in one of type 2); a saved game's units without
/// moves sent; on the host the players' contacts sent; the autosave, the
/// deferred deletions flushed, and the players' panel's bar to the next
/// step.
pub fn receive_step(cx: &mut UiCx<'_>) {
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
	cx.gs.mp_object.waiting = 1;
	if is_multiplayer_host(cx.gs) {
		let interval = step_interval_of(cx, false);
		let mut m = IntervalMessage::default();
		make(
			cx,
			&mut m.head,
			MessageKind::interval,
			IntervalMessage::size(),
			0,
			0,
		);
		m.interval = interval;
		crate::net::poll::send_message_to_all(cx, &mut m);
	}
	send_step(cx, 0);
	// The turns done of the players' machines, nine bytes.
	cx.gs.mp_object.turn_done = [0; 9];
	let count = civ3_game::net::mp_object::MpAbandons::count as usize;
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
			let main = cx.ui.main_screen.id;
			MainScreen::abandon_city(cx, main, id, by);
		}
		let abandons = &mut cx.ui.net.mp_abandons;
		abandons.city[k] = -1;
		abandons.player[k] = -1;
		abandons.steps[k] = -1;
	}
	for wait in cx.gs.mp_object.audience_wait.iter_mut() {
		let left = *wait - 1;
		*wait = left;
		*wait = if left <= 0 { 0 } else { left };
	}
	if game_type(cx) != 2 {
		let mut k = 0;
		while k <= cx.gs.unit_list.last {
			let at = k;
			k += 1;
			let Some(u) = find_unit(cx.gs, at) else {
				continue;
			};
			if !on_map(cx, u) {
				continue;
			}
			let owner = cx.gs.units[u].owner as usize;
			if cx.gs.game.human_players & bit_of(cx, owner) == 0 {
				continue;
			}
			unit_turn(cx, u);
		}
		for p in 0..Player::count as usize {
			cx.gs.mp_object.run_sent[p] = 0;
			let b = bit_of(cx, p);
			if cx.gs.game.player_bits & b != 0 && cx.gs.game.human_players & b != 0 {
				Player::begin_turn(&mut cx.rules(), p as i32);
			}
		}
		civ3_game::turn_loop::interturn(&mut cx.rules());
	} else {
		let mut k = 0;
		while k <= cx.gs.unit_list.last {
			let at = k;
			k += 1;
			let Some(u) = find_unit(cx.gs, at) else {
				continue;
			};
			let owner = cx.gs.units[u].owner as usize;
			if cx.gs.players[owner].id != 0 || !on_map(cx, u) {
				continue;
			}
			unit_turn(cx, u);
		}
		for p in 0..Player::count as usize {
			let b = bit_of(cx, p);
			if cx.gs.game.player_bits & b == 0 {
				continue;
			}
			if cx.gs.players[p].id != 0 && cx.gs.game.human_players & b == 0 {
				continue;
			}
			Player::do_production_phase(&mut cx.rules(), p as i32);
			Player::begin_turn(&mut cx.rules(), p as i32);
		}
		if cx.gs.quit_game == 0 {
			Game::ai_diplomacy(&mut cx.rules());
			world_turn(cx);
		}
		TradeNet::recompute_resources(&mut cx.rules(), false);
	}
	if cx.ui.net.mp_setup.game_kind == mp_setup::saved_game {
		let mut k = 0;
		while k <= cx.gs.unit_list.last {
			let at = k;
			k += 1;
			let Some(u) = find_unit(cx.gs, at) else {
				continue;
			};
			let id = cx.gs.units[u].id;
			if cx.gs.mp_object.moves_held(id) {
				continue;
			}
			let used = cx.gs.units[u].moves_used;
			if Unit::max_move_points(cx.gs, u).wrapping_sub(used) > 0 {
				continue;
			}
			send_unit_moved(cx, u, 0);
		}
	}
	if is_multiplayer_host(cx.gs) {
		let mut m = ContactsMessage::default();
		make(
			cx,
			&mut m.head,
			MessageKind::contacts,
			ContactsMessage::size(),
			0,
			0,
		);
		for p in 0..Player::count as usize {
			for k in 0..32 {
				m.contact[p][k] = cx.gs.players[p].contact[k];
			}
		}
		if cx.gs.mp_object.started() || kind_sent_before_start(m.head.kind) {
			let body = m.body();
			message_send(cx, to_all, &mut m.head, &body, guaranteed);
		}
	}
	civ3_game::save::save::autosave(&mut cx.rules());
	civ3_game::id_list::deferred_deletions_flush(&mut cx.rules());
	let main = cx.ui.main_screen.id;
	MainScreen::assemble_units(cx, main);
	let mp = &mut cx.gs.mp_object;
	let step = mp.step;
	mp.waiting = 0;
	mp.progress_from = step;
	let interval = if cx.ui.net.mp_setup.turn_timer != -1 {
		cx.gs.mp_object.interval
	} else {
		-1
	};
	let turns = u32::from(game_type(cx) != 2) + 1;
	cx.gs.mp_object.progress_to = turns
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
	let mp = &cx.gs.mp_object;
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
	if game_type(cx) == 2 {
		v /= 2;
	}
	if set {
		cx.gs.mp_object.interval = v;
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
			let c = &cx.gs.cities[city];
			(i32::from(c.x), i32::from(c.y))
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
		let first = cx.gs.tiles[tile].get_unit();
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
			if let Some(u) = find_unit(cx.gs, id) {
				let o = cx.gs.units[u].owner;
				if o == owner {
					owners = true;
				} else if o > 0 {
					taker = o;
					by = Some(u);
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
			Player::capture_city(&mut cx.rules(), taker, city, by, true, false);
		}
	}
}

/// (0x004f5160, mp_world_turn) The world's part of a network game's turn,
/// which the host's step runs in a game of type 2: the plague, the climate,
/// the resources' upkeep and the culture's leaders; outside a network game
/// the history book where its years have come; the cities' trade
/// connections, the power ranking, the scores' averages, the turn counted,
/// the history's record of it, the main interface and the map redrawn, the
/// units' art refreshed and the deferred deletions flushed.
pub fn world_turn(cx: &mut UiCx<'_>) {
	civ3_game::world_turn::plague(&mut cx.rules());
	civ3_game::world_turn::climate(&mut cx.rules());
	civ3_game::world_turn::resource_upkeep(&mut cx.rules());
	civ3_game::turn_loop::mark_culture_leaders(cx.gs);
	if !is_multiplayer(cx.gs) {
		let era = cx.gs.players[cx.ui.screen_player() as usize].era;
		let book = cx.ui.history_book.id;
		crate::history_book::HistoryBook::turn(cx, book, era);
	}
	civ3_core::process::debug_output(str_city_net_update.get());
	TradeNet::recompute_city_connections(&mut cx.rules(), 1);
	Game::power_ranking(cx.gs);
	Game::update_averages(cx.gs);
	cx.gs.game.turn += 1;
	History::record_turn(cx.gs);
	let gui = cx.ui.main_gui();
	crate::controls::window::window_refresh(cx, gui);
	cx.ui.animator_mut().map_redraw = 1;
	civ3_engine::unit_art::UnitArt::refresh(cx.es);
	civ3_game::id_list::deferred_deletions_flush(&mut cx.rules());
}
