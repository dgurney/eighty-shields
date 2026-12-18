//! The network object's queries and changes that use the layer or the main
//! screen; the rest are the rules' (`civ3_game::net::mp_queries`).

use civ3_engine::animation::Animation;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::net::message::MessageKind;
use civ3_game::object_lifetimes::save_load;
use civ3_game::unit::animation_queue as mp;
use civ3_game::unit::{Unit, UnitRef};

use crate::main_screen::Console;
use crate::state::UiCx;

/// The main screen's selected unit.
pub fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.current_unit_holder
		.current_unit
}

/// (0x00470c90, mp_queue_build_city) The selected unit's founding of a
/// city queued as its animation, where this machine's player may act, the
/// game is not paused and is past its first steps, the unit has no
/// animation queued and may found a city.
pub fn queue_build_city(cx: &mut UiCx<'_>) {
	if !crate::net::mp_screens::may_act(cx)
		|| cx.gs.mp_peer.paused != 0
		|| cx.gs.mp_peer.turn_slices_since_reset <= 3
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
	if !Unit::can_perform_action(&mut cx.rules(), unit, UnitPrototype::BUILD_CITY_ACTION) {
		return;
	}
	let now = civ3_core::timer::milliseconds();
	let id = cx.gs.units[unit].id;
	mp::queue_entry(cx.gs, id, Animation::BUILD, -1, 0, 0, !0, !0, 0, now, !0);
}

/// (0x0046b9f0, mp_add_animation) The unit's animation queued with every
/// field of the entry; none for no unit.
#[expect(clippy::too_many_arguments)]
pub fn add_animation(
	cx: &mut UiCx<'_>,
	unit: Option<UnitRef>,
	kind: i32,
	player: i32,
	reset_or_interceptor_won: u8,
	action: i32,
	by: i32,
	facing: i32,
	auto_bombard: u8,
	time: u32,
	bomber: i32,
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
		reset_or_interceptor_won,
		action as u32,
		by as u32,
		facing as u32,
		auto_bombard,
		time,
		bomber as u32,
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
		cx.gs.mp_peer.turn_slices_between_faction_upkeep
	};
	let step = cx.gs.mp_peer.turn_slice;
	let queue = &mut cx.gs.mp_peer.queue;
	queue.cursor = queue.head;
	// The walk starts past the first message: net_queue_next_of_kind
	// before each test.
	if queue.peek().is_some() {
		loop {
			queue.search(MessageKind::CityUpkeep);
			let Some(message) = queue.peek() else {
				break;
			};
			let (kind, at, due): (u32, i32, u32) = (
				save_load(message, 0x04),
				save_load(message, 0x30),
				save_load(message, 0x28),
			);
			if kind != MessageKind::CityUpkeep as u32 || at != city {
				continue;
			}
			// The interval as the global's (0x0046f82f), the same object,
			// compared unsigned (0x0046f83d), as the original does.
			if (step as u32).wrapping_add(interval as u32) <= due {
				continue;
			}
			queue.remove_current();
		}
	}
	let abandons = &mut cx.ui.net.mp_abandons;
	for k in 0..civ3_game::net::civ3_peer::MpAbandons::COUNT as usize {
		if abandons.city[k] != city {
			continue;
		}
		abandons.city[k] = -1;
		abandons.player[k] = -1;
		abandons.steps[k] = -1;
	}
}
