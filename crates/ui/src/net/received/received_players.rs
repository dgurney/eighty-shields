//! The handlers of the network game's received messages of players and of
//! the screens' state (`net::received`).

use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::city::{City, find_city};
use civ3_game::player::Player;
use civ3_game::state::find_unit;

use crate::main_screen::MainScreen;
use crate::net::messages::{
	AbandonCityMessage, CheckEliminationMessage, DiplomacyMessage, LandmassRallyMessage,
	PreferencesMessage, ResearchMessage, RunGameMessage, UnitStatusMessage, WakeTransportedMessage,
};
use crate::net::received::{ContactsMessage, PalaceMessage, QueueAddMessage, player_at};
use crate::state::UiCx;

/// Whether the player is in the game: its id's bit of Game::player_bits, the
/// test the handlers make with the player's id, not its index.
fn in_game(cx: &UiCx<'_>, player: usize) -> bool {
	cx.gs.game.player_bits & bit(cx.gs.players[player].id) != 0
}

/// (0x00478e80, mp_receive_preferences) A player's "Always Build Previously
/// Built Unit".
pub fn receive_preferences(cx: &mut UiCx<'_>, message: &PreferencesMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	cx.gs.players[player].repeat_unit_production = message.set;
}

/// (0x00479c40, mp_receive_research) A player's bulbs toward its research.
pub fn receive_research(cx: &mut UiCx<'_>, message: &ResearchMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	cx.gs.players[player].research_bulbs = message.bulbs;
}

/// (0x00479d30, mp_receive_diplomacy) Bits of a player's contact with
/// another set or cleared.
pub fn receive_diplomacy(cx: &mut UiCx<'_>, message: &DiplomacyMessage) {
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

/// (0x00479da0, mp_receive_palace) A player's palace as it stands, all but
/// its levels to build.
pub fn receive_palace(cx: &mut UiCx<'_>, message: &PalaceMessage) {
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

/// (0x0047a1f0, mp_receive_unit_status) Status bits of a unit set, where the
/// list holds it.
pub fn receive_unit_status(cx: &mut UiCx<'_>, message: &UnitStatusMessage) {
	if let Some(unit) = find_unit(cx.gs, message.unit) {
		cx.gs.units[unit].status |= message.bits;
	}
}

/// (0x0047a590, mp_receive_contacts) The first 8 contacts of the first 8
/// players: each dword cleared and then or'ed with the message's, which
/// sets it.
pub fn receive_contacts(cx: &mut UiCx<'_>, message: &ContactsMessage) {
	for p in 0..ContactsMessage::TAKEN as usize {
		for k in 0..ContactsMessage::TAKEN as usize {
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
	let count = civ3_game::net::mp_object::MpAbandons::COUNT as usize;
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
			} else if size > town {
				1
			} else {
				0
			};
			cx.ui.net.mp_abandons.steps[k] = level + 1;
		}
		return;
	}
}

/// (0x0047a510, mp_receive_request_end) The first request of the game's end
/// runs the victory check once.
pub fn receive_request_end(cx: &mut UiCx<'_>) {
	if cx.gs.mp_object.end_requested != 0 {
		return;
	}
	cx.gs.mp_object.end_requested = 1;
	civ3_game::victory::check(&mut cx.rules(), true);
}

/// (0x00479bb0, mp_receive_run_game) The run of a player's unit orders.
pub fn receive_run_game(cx: &mut UiCx<'_>, message: &RunGameMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	Player::run_unit_orders(&mut cx.rules(), player as i32, false);
}

/// (0x00479b70, mp_receive_wake_transported) The units a transport carries
/// woken, where the list holds it.
pub fn receive_wake_transported(cx: &mut UiCx<'_>, message: &WakeTransportedMessage) {
	let id = message.transport;
	if find_unit(cx.gs, id).is_some() {
		let main = cx.ui.main_screen.id;
		MainScreen::wake_transported(cx, main, id);
	}
}

/// (0x00479cc0, mp_receive_check_elimination) A player's elimination
/// checked where it is in the game, and the step of it kept.
pub fn receive_check_elimination(cx: &mut UiCx<'_>, message: &CheckEliminationMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	if !in_game(cx, player) {
		return;
	}
	cx.gs.mp_object.elimination_step = cx.gs.mp_object.step;
	Player::check_elimination(&mut cx.rules(), player as i32, -1, 0, true);
}

/// (0x00478b80, mp_receive_queue_add) An order added to a city's queue,
/// where the list holds the city.
pub fn receive_queue_add(cx: &mut UiCx<'_>, message: &QueueAddMessage) {
	if let Some(city) = find_city(&cx.gs.city_list, message.city) {
		cx.gs.cities[city].queue_add(message.r#type, message.id, message.index, true);
	}
}

/// (0x0047a5f0, mp_receive_landmass_rally) The rally point of a city's
/// landmass, where the list holds the city.
pub fn receive_landmass_rally(cx: &mut UiCx<'_>, message: &LandmassRallyMessage) {
	let Some(city) = find_city(&cx.gs.city_list, message.city) else {
		return;
	};
	City::set_landmass_rally(cx.gs, city, message.x, message.y);
}

impl MainScreen {
	/// (0x0047a8f0, MainScreen::set_debug_unit) The player, the type and the
	/// experience of the unit that the debug mode's command makes.
	pub fn set_debug_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		player: i32,
		r#type: i32,
		experience: i32,
	) {
		let screen = cx.ui.windows.part_mut::<MainScreen>(id);
		screen.debug_player = player;
		screen.debug_type = r#type;
		screen.debug_experience = experience;
	}
}
