//! The handlers of the network game's received messages of players and of
//! the screens' state (`net::received`).

use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::city::{City, find_city};
use civ3_game::player::Leader;
use civ3_game::state::find_unit;

use crate::main_screen::Console;
use crate::net::messages::{
	AbandonCityMessage, BuildLastUnitMessage, EliminatePlayerMessage, MoveAutomatedUnitsMessage,
	SetContinentRallyPointMessage, SetFlagsMessage, SetHistoryMessage, SetResearchingMessage,
	WakeTransportedMessage,
};
use crate::net::received::{
	AppendQueueMessage, PalaceUpgradeMessage, UpdateFlagsMessage, player_at,
};
use crate::state::UiCx;

/// Whether the player is in the game: its id's bit of Game::active_players, the
/// test the handlers make with the player's id, not its index.
fn in_game(cx: &UiCx<'_>, player: usize) -> bool {
	cx.gs.game.active_players & bit(cx.gs.players[player].id) != 0
}

/// (0x00478e80, mp_receive_build_last_unit) A player's "Always Build Previously
/// Built Unit".
pub fn receive_build_last_unit(cx: &mut UiCx<'_>, message: &BuildLastUnitMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	cx.gs.players[player].repeat_unit_production = message.set;
}

/// (0x00479c40, mp_receive_set_researching) A player's bulbs toward its research.
pub fn receive_set_researching(cx: &mut UiCx<'_>, message: &SetResearchingMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	cx.gs.players[player].research_bulbs = message.bulbs;
}

/// (0x00479d30, mp_receive_set_history) Bits of a player's contact with
/// another set or cleared.
pub fn receive_set_history(cx: &mut UiCx<'_>, message: &SetHistoryMessage) {
	let (Some(player), Some(other)) = (player_at(message.player), player_at(message.other)) else {
		return;
	};
	let contact = &mut cx.gs.players[player].contact[other];
	if message.clear != 0 {
		*contact &= !message.bits;
	} else {
		*contact |= message.bits;
	}
}

/// (0x00479da0, mp_receive_palace_upgrade) A player's palace as it stands, all but
/// its levels to build.
pub fn receive_palace_upgrade(cx: &mut UiCx<'_>, message: &PalaceUpgradeMessage) {
	let Some(palace) = usize::try_from(message.player)
		.ok()
		.and_then(|k| cx.gs.palaces.get_mut(k))
	else {
		return;
	};
	palace.levels_built = message.levels_built;
	palace.achievements = message.achievements;
	palace.levels_offered = message.levels_offered;
	palace.built = message.built;
	palace.parts = message.parts;
}

/// (0x0047a1f0, mp_receive_set_flags) Status bits of a unit set, where the
/// list holds it.
pub fn receive_set_flags(cx: &mut UiCx<'_>, message: &SetFlagsMessage) {
	if let Some(unit) = find_unit(cx.gs, message.unit) {
		cx.gs.units[unit].status |= message.bits;
	}
}

/// (0x0047a590, mp_receive_update_flags) The first 8 contacts of the first 8
/// players: each dword cleared and then or'ed with the message's, which
/// sets it.
pub fn receive_update_flags(cx: &mut UiCx<'_>, message: &UpdateFlagsMessage) {
	for p in 0..UpdateFlagsMessage::TAKEN as usize {
		for k in 0..UpdateFlagsMessage::TAKEN as usize {
			let contact = &mut cx.gs.players[p].contact[k];
			*contact = 0;
			*contact |= message.contact[p][k];
		}
	}
}

/// (0x004787e0, mp_receive_abandon_city) A city to be abandoned queued in
/// the first free place, unless it is queued already, with the steps before
/// the turn's step abandons it: its size level and one.
pub fn receive_abandon_city(cx: &mut UiCx<'_>, message: &AbandonCityMessage) {
	let id = message.city;
	let count = civ3_game::net::civ3_peer::MpAbandons::COUNT as usize;
	if cx.ui.net.mp_abandons.city[..count].contains(&id) {
		return;
	}
	for k in 0..count {
		if cx.ui.net.mp_abandons.city[k] != -1 {
			continue;
		}
		cx.ui.net.mp_abandons.city[k] = id;
		cx.ui.net.mp_abandons.player[k] = message.player;
		// The steps: its size level and one, the level inlined
		// (cities::size_level, 0x00427540); where the city list does not
		// hold the city they stay as they were.
		if let Some(city) = find_city(&cx.gs.city_list, id) {
			let size = cx.gs.cities[city].population.size;
			let town = cx.gs.scenario.rules.city_level_max_size[0];
			let metropolis = cx.gs.scenario.rules.city_level_max_size[1];
			let level = if size > metropolis {
				2
			} else {
				i32::from(size > town)
			};
			cx.ui.net.mp_abandons.steps[k] = level + 1;
		}
		return;
	}
}

/// (0x0047a510, mp_receive_end_of_game) The first request of the game's end
/// runs the victory check once.
pub fn receive_end_of_game(cx: &mut UiCx<'_>) {
	if cx.gs.mp_peer.end_requested != 0 {
		return;
	}
	cx.gs.mp_peer.end_requested = 1;
	civ3_game::victory::check(&mut cx.rules(), true);
}

/// (0x00479bb0, mp_receive_move_automated_units) The run of a player's unit orders.
pub fn receive_move_automated_units(cx: &mut UiCx<'_>, message: &MoveAutomatedUnitsMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	Leader::ai_move_units(&mut cx.rules(), player as i32, false);
}

/// (0x00479b70, mp_receive_wake_transported) The units a transport carries
/// woken, where the list holds it.
pub fn receive_wake_transported(cx: &mut UiCx<'_>, message: &WakeTransportedMessage) {
	let id = message.transport;
	if find_unit(cx.gs, id).is_some() {
		let main = cx.ui.console.id;
		Console::wake_transported(cx, main, id);
	}
}

/// (0x00479cc0, mp_receive_eliminate_player) A player's elimination
/// checked where it is in the game, and the step of it kept.
pub fn receive_eliminate_player(cx: &mut UiCx<'_>, message: &EliminatePlayerMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	if !in_game(cx, player) {
		return;
	}
	cx.gs.mp_peer.elimination_slice = cx.gs.mp_peer.turn_slice;
	Leader::check_elimination(&mut cx.rules(), player as i32, -1, 0, true);
}

/// (0x00478b80, mp_receive_append_queue) An order added to a city's queue,
/// where the list holds the city.
pub fn receive_append_queue(cx: &mut UiCx<'_>, message: &AppendQueueMessage) {
	if let Some(city) = find_city(&cx.gs.city_list, message.city) {
		cx.gs.cities[city].queue_add(message.r#type, message.id, message.index, true);
	}
}

/// (0x0047a5f0, mp_receive_set_continent_rally_point) The rally point of a city's
/// landmass, where the list holds the city.
pub fn receive_set_continent_rally_point(
	cx: &mut UiCx<'_>,
	message: &SetContinentRallyPointMessage,
) {
	let Some(city) = find_city(&cx.gs.city_list, message.city) else {
		return;
	};
	City::set_landmass_rally(cx.gs, city, message.x, message.y);
}

impl Console {
	/// (0x0047a8f0, Console::set_debug_unit) The player, the type and the
	/// experience of the unit that the debug mode's command makes.
	pub fn set_debug_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		player: i32,
		r#type: i32,
		experience: i32,
	) {
		let screen = cx.ui.windows.part_mut::<Console>(id);
		screen.debug_player = player;
		screen.debug_type = r#type;
		screen.debug_experience = experience;
	}
}
