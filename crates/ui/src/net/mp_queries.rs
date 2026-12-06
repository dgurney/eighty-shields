//! The network object's queries and changes that use the layer or the main
//! screen; the rest are the rules' (`civ3_game::net::mp_queries`).

use civ3_game::net::message::MessageKind;
use civ3_game::object_lifetimes::save_load;
use civ3_game::unit::animation_queue as mp;
use civ3_game::unit::{Unit, UnitRef};

use crate::main_screen::MainScreen;
use crate::state::UiCx;

/// The main screen's selected unit.
pub fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<MainScreen>(cx.ui.main_screen.id)
		.current_unit_holder
		.current_unit
}

/// (0x00470c90, mp_queue_build_city) The selected unit's founding of a
/// city queued as its animation, where this machine's player may act, the
/// game is not paused and is past its first steps, the unit has no
/// animation queued and may found a city.
pub fn queue_build_city(cx: &mut UiCx<'_>) {
	// The animation's kind, a city's founding [guess], and the command.
	const build_city_animation: i32 = 0xc;
	const build_city_command: u32 = 0x2000_0002;
	if !crate::net::mp_screens::may_act(cx)
		|| cx.gs.mp_object.paused != 0
		|| cx.gs.mp_object.steps_since_reset <= 3
	{
		return;
	}
	// Its one caller, the founding's command of the units' panel, has a
	// unit selected.
	let Some(unit) = current_unit(cx) else {
		return;
	};
	if mp::animation_queued(cx.gs, cx.gs.units[unit].id) {
		return;
	}
	if !Unit::can_perform_command(&mut cx.rules(), unit, build_city_command) {
		return;
	}
	let now = civ3_core::timer::milliseconds();
	let id = cx.gs.units[unit].id;
	mp::queue_entry(
		cx.gs,
		id,
		build_city_animation,
		-1,
		0,
		0,
		!0,
		!0,
		0,
		now,
		!0,
	);
}

/// (0x0046b9f0, mp_queue_animation) The unit's animation queued with every
/// field of the entry; none for no unit.
pub fn queue_animation(
	cx: &mut UiCx<'_>,
	unit: Option<UnitRef>,
	kind: i32,
	player: i32,
	flag_b: u8,
	apart: i32,
	by: i32,
	facing: i32,
	flag_c: u8,
	time: u32,
	last: i32,
) {
	let Some(unit) = unit else {
		return;
	};
	let id = cx.gs.units[unit].id;
	mp::queue_entry(
		cx.gs,
		id,
		kind,
		player,
		flag_b,
		apart as u32,
		by as u32,
		facing as u32,
		flag_c,
		time,
		last as u32,
	);
}

/// (0x00469780, mp_slot_of_player) The record (1 to 8) of the machine that
/// plays `player`, 9 for none.
pub fn slot_of_player(cx: &mut UiCx<'_>, player: i32) -> i32 {
	cx.ui.net.machine_of(player)
}

/// (0x0047b300, mp_drop_player) The record's player put in the setup's
/// first free slot as gone, with its id, for the poll's departures.
pub fn drop_player(cx: &mut UiCx<'_>, record: i32) {
	let dropped = cx.ui.net.record(record as u32);
	let (name, id) = (dropped.name, dropped.id);
	crate::net::layer_state::slot_add(cx, name.view(), id, 1);
}

/// (0x0046f7e0, mp_forget_city) The city's messages that the queue holds
/// past the steps' interval dropped, and its abandonments that wait.
pub fn forget_city(cx: &mut UiCx<'_>, city: i32) {
	let interval = if cx.ui.net.mp_setup.turn_timer == -1 {
		-1
	} else {
		cx.gs.mp_object.interval
	};
	let step = cx.gs.mp_object.step;
	let queue = &mut cx.gs.mp_object.queue;
	queue.cursor = queue.head;
	// The walk starts past the first message: net_queue_next_of_kind
	// before each test.
	if queue.current().is_some() {
		loop {
			queue.next_of_kind(MessageKind::city);
			let Some(message) = queue.current() else {
				break;
			};
			let (kind, at, due): (u32, i32, u32) = (
				save_load(message, 0x04),
				save_load(message, 0x30),
				save_load(message, 0x28),
			);
			if kind != MessageKind::city as u32 || at != city {
				continue;
			}
			// The interval as the global's (0x0046f82f), the same object,
			// compared unsigned (0x0046f83d), as the original does.
			if (step as u32).wrapping_add(interval as u32) <= due {
				continue;
			}
			queue.remove();
		}
	}
	let abandons = &mut cx.ui.net.mp_abandons;
	for k in 0..civ3_game::net::mp_object::MpAbandons::count as usize {
		if abandons.city[k] != city {
			continue;
		}
		abandons.city[k] = -1;
		abandons.player[k] = -1;
		abandons.steps[k] = -1;
	}
}
