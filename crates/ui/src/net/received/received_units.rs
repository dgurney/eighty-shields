//! The handlers of the network game's received messages of units
//! (`net::received`).

use civ3_base::x86::bit;
use civ3_game::battle_manager::BattleManager;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::game::Game;
use civ3_game::game::clamp_int;
use civ3_game::state::find_unit;
use civ3_game::unit::{Unit, UnitRef};

use crate::city_form::CityManagementWindow;
use crate::main_screen::{Console, GameInterface};
use crate::net::messages::{
	AddUnitBattleMessage, AiActionMessage, BombardTileMessage, BombingRunMessage,
	ChangeOrderMessage, CompleteBombardMessage, ConstructToMessage, GoToMessage,
	LoadTransportMessage, NukeDetonateMessage, StackMovementMessage, UnitActionMessage,
	UnitActivateMessage,
};
use crate::net::mp_setup;
use crate::state::UiCx;

/// The main screen's window.
fn main_screen(cx: &UiCx<'_>) -> civ3_engine::regions::WindowId {
	cx.ui.console.id
}

/// The unit moved to (x, y), where it is elsewhere: the move that each of
/// the sender's commands made first.
fn move_to(cx: &mut UiCx<'_>, unit: UnitRef, x: i32, y: i32) {
	if cx.gs.units[unit].x != x || cx.gs.units[unit].y != y {
		Unit::r#move(&mut cx.rules(), unit, x, y);
	}
}

/// In a network game of the game type whose machines send their units'
/// states (mp_game_type 2, as every sender of a unit tests it) [guess: what
/// the type is].
fn sends_units(cx: &UiCx<'_>) -> bool {
	cx.ui.net.mp_setup.game_type == mp_setup::TURNLESS
}

/// The unit's state sent to the other players (mp_send_ai_action).
fn send_ai_action(cx: &mut UiCx<'_>, unit: UnitRef) {
	crate::net::senders::send_ai_action(cx, unit, 0);
}

/// The unit's move sent to the other players (mp_send_unit_upkeep).
fn send_moved(cx: &mut UiCx<'_>, unit: UnitRef) {
	crate::net::senders::send_unit_upkeep(cx, unit, 0);
}

/// Whether a battle of the network game holds the unit: its opponent one the
/// unit list holds (unit_opponent).
fn in_battle(cx: &UiCx<'_>, unit: UnitRef) -> bool {
	Unit::enemy(cx.gs, unit).is_some()
}

/// The hit points the unit has left, its type's and experience's less its
/// damage, from none up to 9999 (clamp_int's).
fn hit_points_left(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	let left = Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage;
	clamp_int(left, 0, 9999)
}

/// What the handlers of a unit's command do last: where the unit is the one
/// the main screen has selected (or, the list no longer holding the unit,
/// where none is selected), the next unit selected where the preference
/// 0x40000000 is set, else this machine's wait for one (mp_get_next_unit).
fn after_command(cx: &mut UiCx<'_>, unit: Option<UnitRef>) {
	let main = main_screen(cx);
	if cx
		.ui
		.windows
		.part::<Console>(main)
		.current_unit_holder
		.current_unit
		!= unit
	{
		return;
	}
	if cx.gs.game.preferences & Game::NO_UNIT_CYCLE != 0 {
		Console::set_active_unit(cx, main, None, 0);
	} else {
		crate::net::mp_screens::get_next_unit(cx);
	}
}

/// (0x00477590, mp_receive_change_order) A unit's orders set and its turn
/// taken.
pub fn receive_change_order(cx: &mut UiCx<'_>, message: &ChangeOrderMessage) {
	let unit = find_unit(cx.gs, message.unit);
	if let Some(unit) = unit {
		Unit::set_orders(&mut cx.rules(), unit, message.orders);
		Unit::ai_take_turn(&mut cx.rules(), unit);
		if sends_units(cx) {
			send_ai_action(cx, unit);
		}
	}
	after_command(cx, unit);
}

/// (0x00477260, mp_receive_go_to) A unit's go-to: moved to where it was,
/// its destination set and its turn taken.
pub fn receive_go_to(cx: &mut UiCx<'_>, message: &GoToMessage) {
	let unit = find_unit(cx.gs, message.unit);
	if let Some(unit) = unit {
		move_to(cx, unit, message.x, message.y);
		Unit::set_orders(&mut cx.rules(), unit, Unit::GO_TO);
		cx.gs.units[unit].goto_x = message.goto_x;
		cx.gs.units[unit].goto_y = message.goto_y;
		Unit::ai_take_turn(&mut cx.rules(), unit);
		if sends_units(cx) {
			send_ai_action(cx, unit);
		}
	}
	after_command(cx, unit);
}

/// (0x00478190, mp_receive_construct_to) The console interprets the orders
/// as the action to take at the target tile.
pub fn receive_construct_to(cx: &mut UiCx<'_>, message: &ConstructToMessage) {
	let unit = find_unit(cx.gs, message.unit);
	if let Some(unit) = unit {
		move_to(cx, unit, message.x, message.y);
		Console::set_road_or_colony_to(
			cx,
			unit,
			message.target_x,
			message.target_y,
			message.orders,
		);
		Unit::ai_take_turn(&mut cx.rules(), unit);
		if sends_units(cx) {
			send_ai_action(cx, unit);
		}
	}
	after_command(cx, unit);
}

/// (0x004784d0, mp_receive_stack_movement) A unit's joining of the units at a tile,
/// none while the unit is in a battle or one is fought at either tile.
pub fn receive_stack_movement(cx: &mut UiCx<'_>, message: &StackMovementMessage) {
	let unit = find_unit(cx.gs, message.unit);
	if let Some(unit) = unit {
		move_to(cx, unit, message.x, message.y);
		// None while the unit is in a battle, or one is fought at either
		// tile.
		if in_battle(cx, unit) {
			return;
		}
		let fighting = |cx: &mut UiCx<'_>, x: i32, y: i32| {
			crate::net::mp_screens::check_for_battles_in_tile(cx, x, y)
		};
		if fighting(cx, message.target_x, message.target_y) {
			return;
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if fighting(cx, x, y) {
			return;
		}
		let main = main_screen(cx);
		if message.air != 0 {
			Console::join_air(
				cx,
				main,
				unit,
				message.target_x,
				message.target_y,
				message.like,
			);
		} else {
			Console::join(
				cx,
				main,
				unit,
				message.target_x,
				message.target_y,
				message.like,
			);
		}
	}
	after_command(cx, unit);
}

/// (0x00478900, mp_receive_nuke_detonate) A nuclear attack: shot down where the
/// message says so, else its blast.
pub fn receive_nuke_detonate(cx: &mut UiCx<'_>, message: &NukeDetonateMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// The victims' bytes, which the original passes in the message's block.
	let mut victims = message.victims;
	if message.sdi != -1 && message.intercepted != 0 {
		Unit::nuke_intercepted(
			&mut cx.rules(),
			unit,
			message.x,
			message.y,
			message.sdi,
			&mut victims,
		);
	} else {
		Unit::nuke_blast(&mut cx.rules(), unit, message.x, message.y, &mut victims);
	}
}

/// (0x00478ac0, mp_receive_bombing_run) An air unit's bombardment of a
/// tile, its moves spent and its readiness set.
pub fn receive_bombing_run(cx: &mut UiCx<'_>, message: &BombingRunMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	BattleManager::artillery_attack(
		&mut cx.rules(),
		unit,
		message.direction,
		message.x,
		message.y,
	);
	cx.gs.units[unit].status |= 4;
	let rate = cx.gs.scenario.rules.road_movement_rate;
	cx.gs.units[unit].moves_used += rate;
	Unit::set_network_ready(cx.gs, unit, true);
}

/// (0x00476fb0, mp_receive_ai_action) A unit's state as its owner's machine has
/// it: its turn started and taken where no battle holds it, and its move or
/// state sent on.
pub fn receive_ai_action(cx: &mut UiCx<'_>, message: &AiActionMessage) {
	let unit_ref = find_unit(cx.gs, message.unit);
	if let Some(unit_ref) = unit_ref
		&& !in_battle(cx, unit_ref)
	{
		Unit::upkeep(&mut cx.rules(), unit_ref);
		Unit::ai_take_turn(&mut cx.rules(), unit_ref);
		let owner = cx.gs.units[unit_ref].owner;
		let person = cx.gs.game.human_players & bit(cx.gs.players[owner as usize].id) != 0;
		let unit = &cx.gs.units[unit_ref];
		if unit.orders == Unit::NO_ORDERS && person && unit.automated == 0 {
			send_moved(cx, unit_ref);
		} else if unit.stack_move == 0 {
			send_ai_action(cx, unit_ref);
		}
	}
	after_command(cx, unit_ref);
}

/// (0x00476e60, mp_receive_unit_action) A unit's command issued as the
/// main screen issues it, and its turn taken where it stays on the map; the
/// city screen's units scrolled where it is shown.
pub fn receive_unit_action(cx: &mut UiCx<'_>, message: &UnitActionMessage) {
	let Some(unit_ref) = find_unit(cx.gs, message.unit) else {
		return;
	};
	move_to(cx, unit_ref, message.x, message.y);
	let main = main_screen(cx);
	let issued = Console::issue_command(cx, main, message.command, Some(unit_ref)) != 0;
	// These commands can consume or replace the unit. The original also
	// checks for an upgrade inside the branch that excludes it.
	let command = message.command;
	let stays = command != 8
		&& command != UnitPrototype::BUILD_COLONY_ACTION
		&& command != UnitPrototype::JOIN_CITY_ACTION
		&& command != UnitPrototype::BUILD_ARMY_ACTION
		&& command != UnitPrototype::HURRY_PRODUCTION_ACTION
		&& command != UnitPrototype::UPGRADE_ACTION;
	let map = &cx.gs.scenario.map;
	let unit = &cx.gs.units[unit_ref];
	if stays && issued && unit.x >= 0 && unit.x < map.width && unit.y >= 0 && unit.y < map.height {
		Unit::ai_take_turn(&mut cx.rules(), unit_ref);
		if sends_units(cx) {
			if message.command == UnitPrototype::UPGRADE_ACTION {
				send_moved(cx, unit_ref);
			} else {
				send_ai_action(cx, unit_ref);
			}
		}
	}
	let form = cx.ui.city_management.id;
	if crate::engine::form::Window::shown(cx, form) != 0 {
		CityManagementWindow::units_scroll(cx, form, 0, 0);
	}
	after_command(cx, Some(unit_ref));
}

/// (0x004771a0, mp_receive_unit_activate) A unit woken where it has hit points
/// left: the selection dropped where its owner sits out, else moved to
/// where it was and activated.
pub fn receive_unit_activate(cx: &mut UiCx<'_>, message: &UnitActivateMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// Its hit points left, unclamped: none or fewer leaves it.
	if Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage <= 0 {
		return;
	}
	let main = main_screen(cx);
	let owner = cx.gs.units[unit].owner;
	if Console::player_sits_out(cx, owner) != 0 {
		Console::set_active_unit(cx, main, None, 0);
		return;
	}
	move_to(cx, unit, message.x, message.y);
	Unit::activate(&mut cx.rules(), unit);
	let gui = cx.ui.game_interface();
	if cx.ui.windows.part::<GameInterface>(gui).open != 0 {
		crate::controls::window::window_redraw(cx, gui);
	}
}

/// (0x00478250, mp_receive_bombard) A unit's bombardment of a tile, where
/// it has hit points left and has not bombarded. Auto-bombard sends the
/// new unit state. A single bombard sends just its move.
pub fn receive_bombard(cx: &mut UiCx<'_>, message: &BombardTileMessage) {
	let unit = find_unit(cx.gs, message.unit);
	if let Some(unit) = unit
		&& hit_points_left(cx, unit) != 0
	{
		move_to(cx, unit, message.x, message.y);
		if cx.gs.units[unit].status & 4 == 0 {
			Unit::bombard(&mut cx.rules(), unit, message.target_x, message.target_y);
			if message.auto_bombard != 0 {
				Console::set_unit_auto_artillery(
					cx,
					Some(unit),
					message.target_x,
					message.target_y,
					Unit::AUTO_BOMBARD,
				);
				send_ai_action(cx, unit);
			} else {
				send_moved(cx, unit);
			}
		}
	}
	after_command(cx, unit);
}

/// (0x0047a670, mp_receive_load_transport) A unit loaded into a carrier where the
/// list holds both; then, for the screen player's unit, the next selected.
/// A unit the list no longer holds stops there, where the original reads
/// its owner through null.
pub fn receive_load_transport(cx: &mut UiCx<'_>, message: &LoadTransportMessage) {
	let unit_ref = find_unit(cx.gs, message.unit);
	let carrier = find_unit(cx.gs, message.carrier);
	if let (Some(unit_ref), Some(carrier)) = (unit_ref, carrier) {
		Unit::board_transport(&mut cx.rules(), unit_ref, carrier);
	}
	let Some(unit) = unit_ref else {
		return;
	};
	if cx.gs.units[unit].owner != cx.ui.screen_player() {
		return;
	}
	after_command(cx, unit_ref);
}

/// (0x0047a440, mp_receive_add_unit_battle) A unit's attack of a person's queued:
/// moved to where it was, its direction set and its readiness cleared.
pub fn receive_add_unit_battle(cx: &mut UiCx<'_>, message: &AddUnitBattleMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	move_to(cx, unit, message.x, message.y);
	cx.gs.units[unit].battle.attack_direction = message.attack_direction;
	Unit::set_network_ready(cx.gs, unit, false);
	let id = cx.gs.units[unit].id;
	cx.gs.mp_peer.attacks.insert_at_end(id);
}

/// (0x00479e00, mp_receive_complete_bombard) A tile's improvements destroyed.
pub fn receive_complete_bombard(cx: &mut UiCx<'_>, message: &CompleteBombardMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	Unit::destroy_tile_improvements(
		&mut cx.rules(),
		unit,
		message.bombard != 0,
		message.x,
		message.y,
		message.player,
	);
}
