//! The handlers of the network game's received messages of units
//! (`net::received`).

use civ3_base::x86::bit;
use civ3_game::fighter::Fighter;
use civ3_game::game::clamp_int;
use civ3_game::state::find_unit;
use civ3_game::unit::{Unit, UnitRef};

use crate::city_form::CityForm;
use crate::main_screen::{MainGui, MainScreen};
use crate::net::messages::{
	AirBombardMessage, AttackMessage, BombardTileMessage, GoToMessage, JoinMessage, NukeMessage,
	PillageMessage, RebaseMessage, UnitCommandMessage, UnitMessage, UnitSetStateMessage,
	UnitTargetMessage, UnitWakeMessage,
};
use crate::state::UiCx;

/// The main screen's window.
fn main_screen(cx: &UiCx<'_>) -> civ3_engine::regions::WindowId {
	cx.ui.main_screen.id
}

/// The unit moved to (x, y), where it is elsewhere: the move that each of
/// the sender's commands made first.
fn move_to(cx: &mut UiCx<'_>, u: UnitRef, x: i32, y: i32) {
	if cx.gs.units[u].x != x || cx.gs.units[u].y != y {
		Unit::r#move(&mut cx.rules(), u, x, y);
	}
}

/// In a network game of the game type whose machines send their units'
/// states (mp_game_type 2, as every sender of a unit tests it) [guess: what
/// the type is].
fn sends_units(cx: &UiCx<'_>) -> bool {
	cx.ui.net.mp_setup.game_type == 2
}

/// The unit's state sent to the other players (mp_send_unit).
fn send_unit(cx: &mut UiCx<'_>, u: UnitRef) {
	crate::net::senders::send_unit(cx, u, 0);
}

/// The unit's move sent to the other players (mp_send_unit_moved).
fn send_moved(cx: &mut UiCx<'_>, u: UnitRef) {
	crate::net::senders::send_unit_moved(cx, u, 0);
}

/// Whether a battle of the network game holds the unit: its opponent one the
/// unit list holds (unit_opponent).
fn in_battle(cx: &UiCx<'_>, u: UnitRef) -> bool {
	Unit::get_opponent(cx.gs, u).is_some()
}

/// The hit points the unit has left, its type's and experience's less its
/// damage, from none up to 9999 (clamp_int's).
fn hit_points_left(cx: &UiCx<'_>, u: UnitRef) -> i32 {
	let left = Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage;
	clamp_int(left, 0, 9999)
}

/// What the handlers of a unit's command do last: where the unit is the one
/// the main screen has selected (or, the list no longer holding the unit,
/// where none is selected), the next unit selected where the preference
/// 0x40000000 is set, else this machine's wait for one (mp_unit_wait).
fn after_command(cx: &mut UiCx<'_>, u: Option<UnitRef>) {
	let main = main_screen(cx);
	if cx
		.ui
		.windows
		.part::<MainScreen>(main)
		.current_unit_holder
		.current_unit
		!= u
	{
		return;
	}
	if cx.gs.game.preferences & 0x4000_0000 != 0 {
		MainScreen::select_unit(cx, main, None, 0);
	} else {
		crate::net::mp_screens::unit_wait(cx);
	}
}

/// (0x00477590, mp_receive_unit_set_state) A unit's orders set and its turn
/// taken.
pub fn receive_unit_set_state(cx: &mut UiCx<'_>, message: &UnitSetStateMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u {
		Unit::set_state(&mut cx.rules(), u, message.state);
		Unit::take_turn(&mut cx.rules(), u);
		if sends_units(cx) {
			send_unit(cx, u);
		}
	}
	after_command(cx, u);
}

/// (0x00477260, mp_receive_go_to) A unit's go-to: moved to where it was,
/// its destination set and its turn taken.
pub fn receive_go_to(cx: &mut UiCx<'_>, message: &GoToMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u {
		move_to(cx, u, message.x, message.y);
		Unit::set_state(&mut cx.rules(), u, Unit::go_to);
		cx.gs.units[u].goto_x = message.goto_x;
		cx.gs.units[u].goto_y = message.goto_y;
		Unit::take_turn(&mut cx.rules(), u);
		if sends_units(cx) {
			send_unit(cx, u);
		}
	}
	after_command(cx, u);
}

/// (0x00478190, mp_receive_unit_target) A unit's command at a tile, as the
/// main screen's mode of it.
pub fn receive_unit_target(cx: &mut UiCx<'_>, message: &UnitTargetMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u {
		move_to(cx, u, message.x, message.y);
		let main = main_screen(cx);
		MainScreen::unit_target(
			cx,
			main,
			u,
			message.target_x,
			message.target_y,
			message.mode,
		);
		Unit::take_turn(&mut cx.rules(), u);
		if sends_units(cx) {
			send_unit(cx, u);
		}
	}
	after_command(cx, u);
}

/// (0x004784d0, mp_receive_join) A unit's joining of the units at a tile,
/// none while the unit is in a battle or one is fought at either tile.
pub fn receive_join(cx: &mut UiCx<'_>, message: &JoinMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u {
		move_to(cx, u, message.x, message.y);
		// None while the unit is in a battle, or one is fought at either
		// tile.
		if in_battle(cx, u) {
			return;
		}
		let fighting = |cx: &mut UiCx<'_>, x: i32, y: i32| {
			crate::net::mp_screens::check_current_combat(cx, x, y)
		};
		if fighting(cx, message.target_x, message.target_y) {
			return;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if fighting(cx, x, y) {
			return;
		}
		let main = main_screen(cx);
		if message.air != 0 {
			MainScreen::join_air(
				cx,
				main,
				u,
				message.target_x,
				message.target_y,
				message.like,
			);
		} else {
			MainScreen::join(
				cx,
				main,
				u,
				message.target_x,
				message.target_y,
				message.like,
			);
		}
	}
	after_command(cx, u);
}

/// (0x00478900, mp_receive_nuke) A nuclear attack: shot down where the
/// message says so, else its blast.
pub fn receive_nuke(cx: &mut UiCx<'_>, message: &NukeMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// The victims' bytes, which the original passes in the message's block.
	let mut victims = message.victims;
	if message.sdi != -1 && message.intercepted != 0 {
		Unit::nuke_intercepted(
			&mut cx.rules(),
			u,
			message.x,
			message.y,
			message.sdi,
			&mut victims,
		);
	} else {
		Unit::nuke_blast(&mut cx.rules(), u, message.x, message.y, &mut victims);
	}
}

/// (0x00478ac0, mp_receive_air_bombard) An air unit's bombardment of a
/// tile, its moves spent and its readiness set.
pub fn receive_air_bombard(cx: &mut UiCx<'_>, message: &AirBombardMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	Fighter::bombard_tile(&mut cx.rules(), u, message.direction, message.x, message.y);
	cx.gs.units[u].status |= 4;
	let rate = cx.gs.scenario.rules.road_movement_rate;
	cx.gs.units[u].moves_used += rate;
	Unit::set_network_ready(cx.gs, u, true);
}

/// (0x00476fb0, mp_receive_unit) A unit's state as its owner's machine has
/// it: its turn started and taken where no battle holds it, and its move or
/// state sent on.
pub fn receive_unit(cx: &mut UiCx<'_>, message: &UnitMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u
		&& !in_battle(cx, u)
	{
		Unit::start_turn(&mut cx.rules(), u);
		Unit::take_turn(&mut cx.rules(), u);
		let owner = cx.gs.units[u].owner;
		let person = cx.gs.game.human_players & bit(cx.gs.players[owner as usize].id) != 0;
		let unit = &cx.gs.units[u];
		if unit.state == Unit::no_orders && person && unit.automated == 0 {
			send_moved(cx, u);
		} else if unit.group_move == 0 {
			send_unit(cx, u);
		}
	}
	after_command(cx, u);
}

/// (0x00476e60, mp_receive_unit_command) A unit's command issued as the
/// main screen issues it, and its turn taken where it stays on the map; the
/// city screen's units scrolled where it is shown.
pub fn receive_unit_command(cx: &mut UiCx<'_>, message: &UnitCommandMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	move_to(cx, u, message.x, message.y);
	let main = main_screen(cx);
	let issued = MainScreen::issue_command(cx, main, message.command, Some(u)) != 0;
	// The commands that take the unit off the map or out of the game
	// (disband, the city's founding and joining, the upgrade, the
	// pillage's 0x10000040 and 0x10000080) [guess: which each is], and the
	// teleport's 0x10000100, which sends its move.
	let command = message.command;
	let stays = command != 8
		&& command != 0x2000_0001
		&& command != 0x2000_1000
		&& command != 0x1000_0040
		&& command != 0x1000_0080
		&& command != 0x1000_0100;
	let map = &cx.gs.scenario.map;
	let unit = &cx.gs.units[u];
	if stays && issued && unit.x >= 0 && unit.x < map.width && unit.y >= 0 && unit.y < map.height {
		Unit::take_turn(&mut cx.rules(), u);
		if sends_units(cx) {
			if message.command == 0x1000_0100 {
				send_moved(cx, u);
			} else {
				send_unit(cx, u);
			}
		}
	}
	let form = cx.ui.city_form.id;
	if crate::engine::form::Window::shown(cx, form) != 0 {
		CityForm::units_scroll(cx, form, 0, 0);
	}
	after_command(cx, Some(u));
}

/// (0x004771a0, mp_receive_unit_wake) A unit woken where it has hit points
/// left: the selection dropped where its owner sits out, else moved to
/// where it was and activated.
pub fn receive_unit_wake(cx: &mut UiCx<'_>, message: &UnitWakeMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// Its hit points left, unclamped: none or fewer leaves it.
	if Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage <= 0 {
		return;
	}
	let main = main_screen(cx);
	let owner = cx.gs.units[u].owner;
	if MainScreen::player_sits_out(cx, main, owner) != 0 {
		MainScreen::select_unit(cx, main, None, 0);
		return;
	}
	move_to(cx, u, message.x, message.y);
	Unit::activate(&mut cx.rules(), u);
	let gui = cx.ui.main_gui();
	if cx.ui.windows.part::<MainGui>(gui).open != 0 {
		crate::controls::window::window_refresh(cx, gui);
	}
}

/// (0x00478250, mp_receive_unit_order) A unit's bombardment of a tile, where
/// it has hit points left and has not bombarded: as the main screen's
/// command its action and its state sent, else its move sent.
pub fn receive_unit_order(cx: &mut UiCx<'_>, message: &BombardTileMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u
		&& hit_points_left(cx, u) != 0
	{
		move_to(cx, u, message.x, message.y);
		if cx.gs.units[u].status & 4 == 0 {
			Unit::bombard(&mut cx.rules(), u, message.target_x, message.target_y);
			if message.by_command != 0 {
				let main = main_screen(cx);
				MainScreen::unit_action(
					cx,
					main,
					Some(u),
					message.target_x,
					message.target_y,
					0x1f,
				);
				send_unit(cx, u);
			} else {
				send_moved(cx, u);
			}
		}
	}
	after_command(cx, u);
}

/// (0x0047a670, mp_receive_rebase) A unit loaded into a carrier where the
/// list holds both; then, for the screen player's unit, the next selected.
/// A unit the list no longer holds stops there, where the original reads
/// its owner through null.
pub fn receive_rebase(cx: &mut UiCx<'_>, message: &RebaseMessage) {
	let u = find_unit(cx.gs, message.unit);
	let carrier = find_unit(cx.gs, message.carrier);
	if let (Some(u), Some(carrier)) = (u, carrier) {
		Unit::load(&mut cx.rules(), u, carrier);
	}
	let Some(unit) = u else {
		return;
	};
	if cx.gs.units[unit].owner != cx.ui.screen_player() {
		return;
	}
	after_command(cx, u);
}

/// (0x0047a440, mp_receive_attack) A unit's attack of a person's queued:
/// moved to where it was, its direction set and its readiness cleared.
pub fn receive_attack(cx: &mut UiCx<'_>, message: &AttackMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	move_to(cx, u, message.x, message.y);
	cx.gs.units[u].attack_direction = message.attack_direction;
	Unit::set_network_ready(cx.gs, u, false);
	let id = cx.gs.units[u].id;
	cx.gs.mp_object.attacks.append(id);
}

/// (0x00479e00, mp_receive_pillage) A tile's improvements destroyed.
pub fn receive_pillage(cx: &mut UiCx<'_>, message: &PillageMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	Unit::destroy_tile_improvements(
		&mut cx.rules(),
		u,
		message.bombard != 0,
		message.x,
		message.y,
		message.player,
	);
}
