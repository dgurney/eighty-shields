//! The network game's senders. Each makes a message of its kind
//! (`civ3_game::net::message`) in its frame, or a block of the heap, writes
//! its fields (`net::messages`) and sends it. They are the network object's
//! methods in the original, here functions of the context that reach it in
//! the game's state (`cx.gs.mp_peer`).

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::x86::bit;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::CityRef;
use civ3_game::game::{Game, clamp_int};
use civ3_game::map::occupancy::{city_owner_at, occupier_at};
use civ3_game::net::message::{GUARANTEED, HEAD_SIZE, MessageKind, TO_ALL, TO_HOST, TO_SELF};
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::{DestinationInfo, Unit, UnitRef};

use crate::main_screen::Console;
use crate::net::battles::{KillUnitMessage, MoveIgnoreBlitzMessage};
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::messages::*;
use crate::net::mp_setup;
use crate::net::session_messages::{
	ContactCivMessage, DiploExitMessage, DropPlayerMessage, EndTurnMessage, PauseMessage,
};
use crate::state::UiCx;

const STR_FACTION_UPKEEP: &[u8] = b"Faction Upkeep -- m_iTurnSlice == %d, GetTurnSlicesBetweenFactionUpkeep() == %d, Turn for upkeep == %d\n";

// ---------------------------------------------------------------- the messages made and sent

/// Initializes the message header for its kind and size, addressed to every
/// player.
pub fn make_message<M: Message>(cx: &mut UiCx<'_>, message: &mut M) {
	make(cx, message.head(), M::KIND, M::size(), 0, TO_ALL);
}

/// Whether a message of the head's kind goes out before the game's first
/// steps have run (`civ3_game::net::message::sent_before_start`), by the
/// kind as the head holds it.
pub fn kind_sent_before_start(kind: u32) -> bool {
	use MessageKind::*;
	[
		Go,
		TurnDone,
		UnitUpkeep,
		AiAction,
		EndTurn,
		TurnBegin,
		Metering,
		Dialog,
		ContactCiv,
		DiplomacyResponse,
		Ignored,
		Pause,
		Resynch,
	]
	.into_iter()
	.any(|k| civ3_game::net::message::sent_before_start(k) && k as u32 == kind)
}

/// The message sent to `to` (`message_send`): its head, which the send
/// completes, and its bytes past the head.
pub fn send_message<M: Message>(cx: &mut UiCx<'_>, to: i32, message: &mut M) {
	let body = message.body();
	message_send(cx, to, message.head(), &body, GUARANTEED);
}

/// The message sent to every player once the game's first steps have run,
/// or at once where its kind is one of the session's: the test that every
/// sender inlines after making its message.
pub fn send_to_all<M: Message>(cx: &mut UiCx<'_>, message: &mut M) {
	if cx.gs.mp_peer.started() || kind_sent_before_start(message.head().kind) {
		send_message(cx, TO_ALL, message);
	}
}

/// Setup copies the turn mode from Civ3Peer+0x28 (0x00486722).
/// The main menu selects hotseat or play by email directly.
pub fn game_type(cx: &UiCx<'_>) -> i32 {
	cx.ui.net.mp_setup.game_type
}

/// Only turn-based play restricts unit orders to this player's turn
/// (mp_unit_activate at 0x00471a24).
pub fn may_act(cx: &UiCx<'_>) -> bool {
	game_type(cx) != mp_setup::TURN_BASED || cx.gs.mp_peer.turn_begun != 0
}

/// The setup's turn timer (globals::mp_turn_timer), -1 for none.
pub fn setup_timer(cx: &UiCx<'_>) -> i32 {
	cx.ui.net.mp_setup.turn_timer
}

/// The steps after the network object's at which the heap's messages are
/// due: its interval, or -1 without the setup's timer (mp_send_unit_upkeep's
/// at 0x00470789).
pub fn due_after(cx: &UiCx<'_>) -> i32 {
	if setup_timer(cx) == -1 {
		-1
	} else {
		cx.gs.mp_peer.turn_slices_between_faction_upkeep
	}
}

/// Sends a constructed message to every player via `send_to_all`.
pub fn send<M: Message>(cx: &mut UiCx<'_>, message: &mut M) {
	send_to_all(cx, message);
}

/// A message of `M` made with its head and zero fields.
fn made<M: Message>(cx: &mut UiCx<'_>) -> M {
	let mut message = M::default();
	make_message(cx, &mut message);
	message
}

// ---------------------------------------------------------------- the frame's helpers

/// The units of a unit's tile fortified or woken: where the list holds the
/// unit (its slot not the item base alone, 0x004743f4), its id and tile.
fn tile_units<M: Message>(
	cx: &mut UiCx<'_>,
	unit: i32,
	fields: impl FnOnce(&mut M, i32, i32, i32),
) {
	let Some(u) = cx.gs.unit_list.object(unit) else {
		return;
	};
	let mut message = made::<M>(cx);
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	fields(&mut message, unit, x, y);
	send(cx, &mut message);
}

/// The screen player.
fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

/// The main screen's window.
fn main_screen(cx: &UiCx<'_>) -> civ3_engine::regions::WindowId {
	cx.ui.console.id
}

// ---------------------------------------------------------------- the senders

/// (0x00475ec0, mp_end_of_game) The game's end asked of every player: a head
/// alone.
pub fn send_end_of_game(cx: &mut UiCx<'_>) {
	let mut message = FactionUpkeepMessage::default();
	make(
		cx,
		&mut message.head,
		MessageKind::EndOfGame,
		HEAD_SIZE,
		0,
		TO_ALL,
	);
	send_to_all(cx, &mut message);
}

/// (0x00472270, mp_send_hurry_production) A city's rush by the screen player.
pub fn send_hurry_production(cx: &mut UiCx<'_>, city: i32, reason: i32) {
	let mut message = made::<HurryProductionMessage>(cx);
	message.city = city;
	message.player = cx.ui.screen_player();
	message.reason = reason;
	send_to_all(cx, &mut message);
}

/// (0x00474650, mp_send_rename_unit) The unit's name sent.
pub fn send_rename_unit(cx: &mut UiCx<'_>, unit: i32, name: &[u8]) {
	let mut message = made::<RenameUnitMessage>(cx);
	message.unit = unit;
	// The rename's field takes 0x38 characters
	// (`crate::main::main_screen_reports`).
	message.name.assign(name);
	send_to_all(cx, &mut message);
}

/// (0x00472c10, mp_send_end_deals) The deal on the diplomacy screen's table
/// cleared on `player`'s machine and this one: a head alone to each.
pub fn send_end_deals(cx: &mut UiCx<'_>, player: i32) {
	let mut message = FactionUpkeepMessage::default();
	make(
		cx,
		&mut message.head,
		MessageKind::EndDeals,
		HEAD_SIZE,
		0,
		TO_ALL,
	);
	let machine = cx.ui.net.machine_of(player);
	send_message(cx, machine, &mut message);
	make(
		cx,
		&mut message.head,
		MessageKind::EndDeals,
		HEAD_SIZE,
		0,
		TO_ALL,
	);
	send_message(cx, TO_SELF, &mut message);
}

/// (0x00471a20, mp_unit_activate) The unit woken.
pub fn send_unit_activate(cx: &mut UiCx<'_>, unit: UnitRef) {
	if !may_act(cx) {
		return;
	}
	let mut message = made::<UnitActivateMessage>(cx);
	let unit_data = &cx.gs.units[unit];
	message.owner = unit_data.owner;
	message.unit = unit_data.id;
	message.x = unit_data.x;
	message.y = unit_data.y;
	send(cx, &mut message);
}

/// (0x00471b10, mp_send_goto) The unit sent to (x, y).
pub fn send_goto(cx: &mut UiCx<'_>, unit: UnitRef, x: i32, y: i32) {
	if !may_act(cx) {
		return;
	}
	let mut message = made::<GoToMessage>(cx);
	message.player = screen_player(cx);
	let unit_data = &cx.gs.units[unit];
	message.unit = unit_data.id;
	message.goto_x = x;
	message.goto_y = y;
	message.x = unit_data.x;
	message.y = unit_data.y;
	send(cx, &mut message);
}

/// (0x00471c20, mp_send_teleport) A unit's teleport by a telepad.
pub fn send_teleport(cx: &mut UiCx<'_>, unit: UnitRef, by: Option<UnitRef>, x: i32, y: i32) {
	if !may_act(cx) {
		return;
	}
	let mut message = made::<TeleportMessage>(cx);
	message.player = screen_player(cx);
	message.unit = cx.gs.units[unit].id;
	message.x = x;
	message.y = y;
	message.by = by.map_or(-1, |by| cx.gs.units[by].id);
	send(cx, &mut message);
}

/// (0x00471de0, mp_send_tax_change) The screen player's rate changed.
pub fn send_tax_change(cx: &mut UiCx<'_>, change: i32, science: u8) {
	let mut message = made::<TaxChangeMessage>(cx);
	message.player = screen_player(cx);
	message.change = change;
	message.science = science;
	send(cx, &mut message);
}

/// (0x00471eb0, mp_send_city_queue_change) The city's queue changed.
pub fn send_city_queue_change(
	cx: &mut UiCx<'_>,
	city: CityRef,
	r#type: i32,
	id: i32,
	row: i32,
	add: i32,
	selected: i32,
) {
	let mut message = made::<CityQueueChangeMessage>(cx);
	let city_data = &cx.gs.cities[city];
	message.owner = i32::from(city_data.owner);
	message.city = city_data.id;
	message.r#type = r#type;
	message.id = id;
	message.row = row;
	message.add = add;
	message.selected = selected;
	send(cx, &mut message);
}

/// (0x004720b0, mp_send_city_rename) The city's new name.
pub fn send_city_rename(cx: &mut UiCx<'_>, city: CityRef, name: &[u8]) {
	let mut message = made::<CityRenameMessage>(cx);
	message.city = cx.gs.cities[city].id;
	// A city's name, or the rename's field of 0x17 characters.
	message.name.assign(name);
	send(cx, &mut message);
}

/// (0x00472190, mp_change_order) The unit's orders set.
pub fn send_change_order(cx: &mut UiCx<'_>, unit: i32, orders: i32) {
	if !may_act(cx) {
		return;
	}
	let mut message = made::<ChangeOrderMessage>(cx);
	message.unit = unit;
	message.orders = orders;
	message.player = screen_player(cx);
	send(cx, &mut message);
}

/// (0x00472340, mp_send_citizen_click) A citizen's worker type changed.
pub fn send_citizen_click(cx: &mut UiCx<'_>, citizen: i32, city: i32, r#type: i32) {
	let mut message = made::<CitizenClickMessage>(cx);
	message.citizen = citizen;
	message.city = city;
	message.worker_type = r#type;
	send(cx, &mut message);
}

/// (0x004728b0, mp_send_diplo_exit) The audience with `player` ended on
/// its machine, and where `here` on this machine too.
pub fn send_diplo_exit(cx: &mut UiCx<'_>, player: i32, here: bool) {
	let mut message = made::<DiploExitMessage>(cx);
	message.player = player;
	let machine = cx.ui.net.machine_of(player);
	send_message(cx, machine, &mut message);
	if !here {
		return;
	}
	make(
		cx,
		&mut message.head,
		DiploExitMessage::KIND,
		DiploExitMessage::size(),
		0,
		TO_ALL,
	);
	message.player = player;
	send_message(cx, TO_SELF, &mut message);
}

/// (0x00472c90, mp_send_espionage_mission) A spy's mission by the screen player.
pub fn send_espionage_mission(
	cx: &mut UiCx<'_>,
	chance: i32,
	city: i32,
	reserved_mission_arg: i32,
	cost: i32,
	mission: i32,
	spy_kind: i32,
) {
	let mut message = made::<EspionageMissionMessage>(cx);
	message.player = screen_player(cx);
	message.chance = chance;
	message.city = city;
	message.reserved_mission_arg = reserved_mission_arg;
	message.cost = cost;
	message.mission = mission;
	message.spy_kind = spy_kind;
	send(cx, &mut message);
}

/// (0x00472d80, mp_send_construct_to) Send orders to a target tile only
/// while the unit is still in the list.
pub fn send_construct_to(cx: &mut UiCx<'_>, unit: i32, x: i32, y: i32, orders: i32) {
	if !may_act(cx) {
		return;
	}
	let Some(unit_ref) = find_unit(cx.gs, unit) else {
		return;
	};
	let (uy, ux) = (cx.gs.units[unit_ref].y, cx.gs.units[unit_ref].x);
	let mut message = made::<ConstructToMessage>(cx);
	message.unit = unit;
	message.target_x = x;
	message.target_y = y;
	message.orders = orders;
	message.x = ux;
	message.y = uy;
	send(cx, &mut message);
}

/// (0x004731e0, mp_revolution) The player's revolution.
pub fn send_revolution(cx: &mut UiCx<'_>, player: i32) {
	let mut message = made::<RevolutionMessage>(cx);
	message.player = player;
	send(cx, &mut message);
}

/// (0x004732a0, mp_send_right_click_citizen) A city's citizens changed.
pub fn send_right_click_citizen(
	cx: &mut UiCx<'_>,
	city: i32,
	specialist: i32,
	citizen: i32,
	worker: i32,
	change_specialist: u8,
) {
	let mut message = made::<RightClickCitizenMessage>(cx);
	message.city = city;
	message.specialist = specialist;
	message.citizen = citizen;
	message.worker = worker;
	message.change_specialist = change_specialist;
	send(cx, &mut message);
}

/// (0x00473380, mp_send_upgrade_all) Every unit of a type of the player's
/// upgraded.
pub fn send_upgrade_all(cx: &mut UiCx<'_>, player: i32, unit_type: i32) {
	let mut message = made::<UpgradeAllMessage>(cx);
	message.player = player;
	message.unit_type = unit_type;
	send(cx, &mut message);
}

/// (0x00473450, mp_send_mobilization_level) The player's mobilization.
pub fn send_mobilization_level(cx: &mut UiCx<'_>, player: i32, mobilized: i32) {
	let mut message = made::<MobilizationLevelMessage>(cx);
	message.player = player;
	message.mobilized = mobilized;
	send(cx, &mut message);
}

/// (0x004736b0, mp_send_stack_remove) A unit left its group. The unit whose
/// id the list no longer holds sends nothing.
pub fn send_stack_remove(cx: &mut UiCx<'_>, unit: i32) {
	let Some(unit_ref) = find_unit(cx.gs, unit) else {
		return;
	};
	let (uy, ux) = (cx.gs.units[unit_ref].y, cx.gs.units[unit_ref].x);
	let mut message = made::<StackRemoveMessage>(cx);
	message.unit = unit;
	message.x = ux;
	message.y = uy;
	send(cx, &mut message);
}

/// (0x004737c0, mp_send_change_governor) A city's governor's settings: 14 dwords of
/// the general ones and 30 of production's, copied from the caller's.
pub fn send_change_governor(
	cx: &mut UiCx<'_>,
	city: i32,
	player: i32,
	general: &[i32],
	production: &[i32],
) {
	let mut message = made::<ChangeGovernorMessage>(cx);
	message.city = city;
	message.player = player;
	copy_dwords(&mut message.general, general);
	copy_dwords(&mut message.production, production);
	send(cx, &mut message);
}

/// `to`'s dwords copied from the caller's, as many as `to` holds; a caller's
/// array shorter than them leaves the rest zero.
fn copy_dwords(to: &mut [i32], from: &[i32]) {
	for (k, value) in to.iter_mut().enumerate() {
		*value = from.get(k).copied().unwrap_or(0);
	}
}

/// (0x00473b50, mp_send_set_memory) A count of a relation between two
/// players.
pub fn send_set_memory(cx: &mut UiCx<'_>, from: i32, to: i32, which: i32, value: i32) {
	let mut message = made::<SetMemoryMessage>(cx);
	message.from = from;
	message.to = to;
	message.which = which;
	message.value = value;
	send(cx, &mut message);
}

/// (0x00473c30, mp_send_cancel_peace) The deals in progress between the two
/// ended.
pub fn send_cancel_peace(cx: &mut UiCx<'_>, player: i32, other: i32) {
	let mut message = made::<CancelPeaceMessage>(cx);
	message.player = player;
	message.other = other;
	send(cx, &mut message);
}

/// (0x00473d00, mp_send_declare_war) A declaration of war.
pub fn send_declare_war(cx: &mut UiCx<'_>, player: i32, other: i32) {
	let mut message = made::<DeclareWarMessage>(cx);
	message.player = player;
	message.other = other;
	send(cx, &mut message);
}

/// (0x00473ea0, mp_send_create_unit) The debug key's unit.
pub fn send_create_unit(
	cx: &mut UiCx<'_>,
	owner: i32,
	r#type: i32,
	experience: i32,
	x: i32,
	y: i32,
) {
	let mut message = made::<CreateUnitMessage>(cx);
	message.x = x;
	message.y = y;
	message.player = owner;
	message.r#type = r#type;
	message.experience = experience;
	send(cx, &mut message);
}

/// (0x00473f80, mp_send_animation) A unit's action shown to the others.
#[expect(clippy::too_many_arguments)]
pub fn send_animation(
	cx: &mut UiCx<'_>,
	unit: i32,
	animation_kind: i32,
	despawn_player: i32,
	interceptor_won: u8,
	action: i32,
	x: i32,
	y: i32,
	auto_bombard: u8,
	bomber: i32,
) {
	let mut message = made::<AnimationMessage>(cx);
	message.unit = unit;
	message.animation_kind = animation_kind;
	message.despawn_player = despawn_player;
	message.action = action;
	message.interceptor_won = interceptor_won;
	message.x = x;
	message.y = y;
	message.auto_bombard = auto_bombard;
	message.bomber = bomber;
	send(cx, &mut message);
}

/// (0x00474080, mp_send_whose_turn) A player whose turn the steps wait on.
pub fn send_whose_turn(cx: &mut UiCx<'_>, player: i32) {
	let mut message = made::<WhoseTurnMessage>(cx);
	message.player = player;
	send(cx, &mut message);
}

/// (0x004743d0, mp_send_fortify_all) A tile's idle units fortified.
pub fn send_fortify_all(cx: &mut UiCx<'_>, unit: i32) {
	tile_units::<FortifyAllMessage>(cx, unit, |m, unit, x, y| {
		m.unit = unit;
		m.x = x;
		m.y = y;
	});
}

/// (0x00474510, mp_send_wake_all) A tile's units woken.
pub fn send_wake_all(cx: &mut UiCx<'_>, unit: i32) {
	tile_units::<WakeAllMessage>(cx, unit, |m, unit, x, y| {
		m.unit = unit;
		m.x = x;
		m.y = y;
	});
}

/// (0x00474720, mp_send_set_rally_point) A city's rally point.
pub fn send_set_rally_point(cx: &mut UiCx<'_>, city: i32, x: i32, y: i32) {
	let mut message = made::<SetRallyPointMessage>(cx);
	message.city = city;
	message.x = x;
	message.y = y;
	send(cx, &mut message);
}

/// (0x004748c0, mp_send_bombard_defend) A defensive bombard.
pub fn send_bombard_defend(cx: &mut UiCx<'_>, bombarder: i32, attacker: i32) {
	let mut message = made::<BombardDefendMessage>(cx);
	message.bombarder = bombarder;
	message.attacker = attacker;
	send(cx, &mut message);
}

/// (0x00474990, mp_send_nuke_detonate) A nuclear attack, with the victims' bytes
/// that unit_nuke_blast takes, copied whole (eight dwords).
pub fn send_nuke_detonate(
	cx: &mut UiCx<'_>,
	unit: i32,
	x: i32,
	y: i32,
	sdi: i32,
	victims: &[i32],
	roll: i32,
) {
	let mut message = made::<NukeDetonateMessage>(cx);
	message.unit = unit;
	message.x = x;
	message.y = y;
	message.sdi = sdi;
	message.intercepted = roll;
	for k in 0..message.victims.len() / 4 {
		let word = victims.get(k).copied().unwrap_or(0);
		message.victims[4 * k..4 * k + 4].copy_from_slice(&word.to_le_bytes());
	}
	send(cx, &mut message);
}

/// (0x00474a90, mp_send_cruise_cleanup) A cruise missile at a tile.
pub fn send_cruise_cleanup(cx: &mut UiCx<'_>, unit: i32, x: i32, y: i32) {
	let mut message = made::<CruiseCleanupMessage>(cx);
	message.unit = unit;
	message.x = x;
	message.y = y;
	send(cx, &mut message);
}

/// (0x00474b60, mp_send_cruise_detonate) A cruise missile's bombard.
pub fn send_cruise_detonate(cx: &mut UiCx<'_>, unit: i32, direction: i32) {
	let mut message = made::<CruiseDetonateMessage>(cx);
	message.unit = unit;
	message.direction = direction;
	send(cx, &mut message);
}

/// (0x00474c30, mp_send_interception) An interception.
pub fn send_interception(cx: &mut UiCx<'_>, interceptor: i32, unit: i32, x: i32, y: i32) {
	let mut message = made::<InterceptionMessage>(cx);
	message.interceptor = interceptor;
	message.unit = unit;
	message.x = x;
	message.y = y;
	send(cx, &mut message);
}

/// (0x00474d10, mp_send_bombing_run) An air unit's bombardment of a tile.
pub fn send_bombing_run(cx: &mut UiCx<'_>, unit: i32, x: i32, y: i32, direction: i32) {
	let mut message = made::<BombingRunMessage>(cx);
	message.unit = unit;
	message.x = x;
	message.y = y;
	message.direction = direction;
	send(cx, &mut message);
}

/// (0x00474df0, mp_send_diplo_adjust_mood) A network game's expression of `player`
/// sent to the machine of `other`.
pub fn send_diplo_adjust_mood(cx: &mut UiCx<'_>, player: i32, other: i32, expression: i32) {
	let mut message = made::<DiploAdjustMoodMessage>(cx);
	message.player = player;
	message.other = other;
	message.expression = expression;
	let machine = cx.ui.net.machine_of(other);
	send_message(cx, machine, &mut message);
}

/// (0x004750b0, mp_send_build_last_unit) A change to "Always Build Previously
/// Built Unit".
pub fn send_build_last_unit(cx: &mut UiCx<'_>, player: i32, checked: u8) {
	let mut message = made::<BuildLastUnitMessage>(cx);
	message.player = player;
	message.set = checked;
	send(cx, &mut message);
}

/// (0x00475180, mp_send_wake_transported) The units a transport carries
/// woken.
pub fn send_wake_transported(cx: &mut UiCx<'_>, unit: i32) {
	let mut message = made::<WakeTransportedMessage>(cx);
	message.transport = unit;
	send(cx, &mut message);
}

/// (0x00475390, mp_send_set_researching) The screen player's bulbs toward its
/// research.
pub fn send_set_researching(cx: &mut UiCx<'_>, bulbs: i32) {
	let mut message = made::<SetResearchingMessage>(cx);
	message.player = screen_player(cx);
	message.bulbs = bulbs;
	send(cx, &mut message);
}

/// (0x00475590, mp_send_eliminate_player) A player's elimination checked,
/// where it is in the game.
pub fn send_eliminate_player(cx: &mut UiCx<'_>, player: i32) {
	let id = cx.gs.players[player as usize].id;
	if cx.gs.game.active_players & bit(id) == 0 {
		return;
	}
	let mut message = made::<EliminatePlayerMessage>(cx);
	message.player = player;
	send(cx, &mut message);
}

/// (0x00475670, mp_send_set_history) Bits of a player's contact with another
/// set or cleared.
pub fn send_set_history(cx: &mut UiCx<'_>, player: i32, other: i32, bits: i32, clear: u8) {
	let mut message = made::<SetHistoryMessage>(cx);
	message.player = player;
	message.other = other;
	message.bits = bits as u32;
	message.clear = clear;
	send(cx, &mut message);
}

/// (0x00475750, mp_send_complete_bombard) A tile's improvements destroyed.
pub fn send_complete_bombard(
	cx: &mut UiCx<'_>,
	unit: i32,
	bombard: u8,
	x: i32,
	y: i32,
	territory: i32,
) {
	let mut message = made::<CompleteBombardMessage>(cx);
	message.bombard = bombard;
	message.x = x;
	message.y = y;
	message.player = territory;
	message.unit = unit;
	send(cx, &mut message);
}

/// (0x00475940, mp_send_promote) A unit's experience. The unit
/// whose id the list no longer holds sends nothing.
pub fn send_promote(cx: &mut UiCx<'_>, unit: i32, experience: i32) {
	let Some(unit_ref) = find_unit(cx.gs, unit) else {
		return;
	};
	let (uy, ux) = (cx.gs.units[unit_ref].y, cx.gs.units[unit_ref].x);
	let mut message = made::<PromoteMessage>(cx);
	message.unit = unit;
	message.experience = experience;
	message.x = ux;
	message.y = uy;
	send(cx, &mut message);
}

/// (0x00475a60, mp_send_set_flags) Status bits of a unit set.
pub fn send_set_flags(cx: &mut UiCx<'_>, unit: i32, flag: i32) {
	let mut message = made::<SetFlagsMessage>(cx);
	message.unit = unit;
	message.bits = flag as u32;
	send(cx, &mut message);
}

/// (0x00475c20, mp_send_add_unit_battle) A unit's attack of a person's.
pub fn send_add_unit_battle(cx: &mut UiCx<'_>, unit: i32, x: i32, y: i32, attack_direction: i32) {
	let mut message = made::<AddUnitBattleMessage>(cx);
	message.unit = unit;
	message.x = x;
	message.y = y;
	message.attack_direction = attack_direction;
	send(cx, &mut message);
}

/// (0x00475d00, mp_send_stop_deal) A deal's item ended.
pub fn send_stop_deal(
	cx: &mut UiCx<'_>,
	player: i32,
	other: i32,
	item_kind: i32,
	id: i32,
	amount: i32,
) {
	let mut message = made::<StopDealMessage>(cx);
	message.player = player;
	message.other = other;
	message.item_kind = item_kind;
	message.id = id;
	message.amount = amount;
	send(cx, &mut message);
}

/// (0x00475de0, mp_send_drop_player) The player's slot joined, its go reply
/// of the step 97 on marked as now.
pub fn send_drop_player(cx: &mut UiCx<'_>, player: i32) {
	// The step 97 on, modulo 100 as idiv takes it: below 0 for a step whose
	// sum wraps (0x00475e01).
	let mp = &mut cx.gs.mp_peer;
	let at = ((mp.turn_slice as u32).wrapping_add(0x61) as i32) % 100;
	let index = player.wrapping_add(at.wrapping_mul(9));
	let now = civ3_core::timer::milliseconds();
	// A player past the records or a wrapped step's index lands outside the
	// 900 replies, which the original writes past.
	if let Some(replied) = usize::try_from(index)
		.ok()
		.and_then(|k| mp.checked_in_at.get_mut(k))
	{
		*replied = now;
	}
	let mut message = made::<DropPlayerMessage>(cx);
	message.slot = player;
	send(cx, &mut message);
}

/// (0x00475f70, mp_send_set_continent_rally_point) A city's continental rally point.
pub fn send_set_continent_rally_point(cx: &mut UiCx<'_>, city: i32, x: i32, y: i32) {
	let mut message = made::<SetContinentRallyPointMessage>(cx);
	message.city = city;
	message.x = x;
	message.y = y;
	send(cx, &mut message);
}

/// (0x00476110, mp_send_load_transport) A unit loaded into a carrier.
pub fn send_load_transport(cx: &mut UiCx<'_>, unit: i32, carrier: i32) {
	let mut message = made::<LoadTransportMessage>(cx);
	message.unit = unit;
	message.carrier = carrier;
	send(cx, &mut message);
}

// ---------------------------------------------------------------- the builders

/// The message's head made for its kind and size, to every player (the
/// builders' `made`).
fn make_own<M: Message>(cx: &mut UiCx<'_>, m: &mut M) {
	make(cx, m.head(), M::KIND, M::size(), 0, TO_ALL);
}

impl BombardTileMessage {
	/// (0x0047a990, mp_make_bombard_tile)
	#[expect(clippy::too_many_arguments)]
	pub fn make(
		&mut self,
		cx: &mut UiCx<'_>,
		unit: i32,
		x: i32,
		y: i32,
		auto_bombard: u8,
		from_x: i32,
		from_y: i32,
	) -> &mut Self {
		make_own(cx, self);
		self.unit = unit;
		self.target_x = x;
		self.target_y = y;
		self.auto_bombard = auto_bombard;
		self.x = from_x;
		self.y = from_y;
		self
	}
}

impl NewGovernmentMessage {
	/// (0x0047a9d0, mp_make_government)
	pub fn make(&mut self, cx: &mut UiCx<'_>, player: i32, government: i32) -> &mut Self {
		make_own(cx, self);
		self.player = player;
		self.government = government;
		self
	}
}

impl AnimationMessage {
	/// (0x0047aa00, mp_make_unit_action)
	#[expect(clippy::too_many_arguments)]
	pub fn make(
		&mut self,
		cx: &mut UiCx<'_>,
		unit: i32,
		animation_kind: i32,
		despawn_player: i32,
		interceptor_won: u8,
		action: i32,
		x: i32,
		y: i32,
		auto_bombard: u8,
		bomber: i32,
	) -> &mut Self {
		make_own(cx, self);
		self.unit = unit;
		self.animation_kind = animation_kind;
		self.despawn_player = despawn_player;
		self.interceptor_won = interceptor_won;
		self.action = action;
		self.x = x;
		self.y = y;
		self.auto_bombard = auto_bombard;
		self.bomber = bomber;
		self
	}
}

impl KillUnitMessage {
	/// (0x0047aa60, mp_make_despawn)
	#[expect(clippy::too_many_arguments)]
	pub fn make(
		&mut self,
		cx: &mut UiCx<'_>,
		unit: i32,
		killer: i32,
		count_loss: u8,
		lose_aircraft_passengers: u8,
		keep_landmass: u8,
		keep_landmass_too: u8,
	) -> &mut Self {
		make_own(cx, self);
		self.unit = unit;
		self.player = killer;
		self.count_loss = count_loss;
		self.lose_aircraft_passengers = lose_aircraft_passengers;
		self.keep_landmass = keep_landmass;
		self.keep_landmass_too = keep_landmass_too;
		self
	}
}

impl MoveIgnoreBlitzMessage {
	/// (0x0047aaa0, mp_make_capture)
	pub fn make(
		&mut self,
		cx: &mut UiCx<'_>,
		player: i32,
		unit: i32,
		direction: i32,
		x: i32,
		y: i32,
	) -> &mut Self {
		make_own(cx, self);
		self.player = player;
		self.unit = unit;
		self.direction = direction;
		self.x = x;
		self.y = y;
		self
	}
}

// ---------------------------------------------------------------- the deaths and techs

/// Whether this machine tells the others of what `player` does: its own
/// player's, and on the host the computer's players' (no person's in
/// Game::human_players), the test of mp_kill_unit (0x00474184..0x004741c3).
pub fn speaks_for(cx: &UiCx<'_>, player: i32) -> bool {
	if player == cx.ui.screen_player() {
		return true;
	}
	if !is_multiplayer_host(cx.gs) {
		return false;
	}
	let id = cx.gs.players[player as usize].id;
	cx.gs.game.human_players & bit(id) == 0
}

/// (0x00474140, mp_kill_unit) A unit's death that the other machines are to
/// play, where the list holds the unit and this machine speaks for its
/// owner.
pub fn send_kill_unit(
	cx: &mut UiCx<'_>,
	unit: i32,
	killer: i32,
	count_loss: u8,
	lose_aircraft_passengers: u8,
	keep_landmass: u8,
	keep_landmass_too: u8,
) {
	// Null or the item base alone, the object at 0.
	let Some(u) = cx.gs.unit_list.object(unit) else {
		return;
	};
	let owner = cx.gs.units[u].owner;
	if !speaks_for(cx, owner) {
		return;
	}
	let mut message = made::<KillUnitMessage>(cx);
	message.unit = unit;
	message.player = killer;
	message.count_loss = count_loss;
	message.lose_aircraft_passengers = lose_aircraft_passengers;
	message.keep_landmass = keep_landmass;
	message.keep_landmass_too = keep_landmass_too;
	send(cx, &mut message);
}

/// (0x00475460, mp_tech_achieved) A tech unlocked for `player`, where
/// this machine speaks for it, and its flag of this machine's set.
pub fn send_tech_achieved(
	cx: &mut UiCx<'_>,
	player: i32,
	tech: i32,
	from_research: u8,
	quiet: u8,
	check_advancement: u8,
) {
	if !speaks_for(cx, player) {
		return;
	}
	// A tech past the 0x200 flags (an edited scenario's) is written past
	// the array in the original.
	if let Some(flag) = usize::try_from(tech)
		.ok()
		.and_then(|k| cx.ui.net.mp_tech_flags.get_mut(k))
	{
		*flag = 1;
	}
	let mut message = made::<TechAchievedMessage>(cx);
	message.player = player;
	message.tech = tech;
	message.from_research = from_research;
	message.quiet = quiet;
	message.check_advancement = check_advancement;
	send(cx, &mut message);
}

/// (0x004742b0, mp_send_abandon_city) A city to be abandoned by its owner,
/// due `delay` steps past the two of a message.
pub fn send_abandon_city(cx: &mut UiCx<'_>, city: i32, player: i32, delay: i32) {
	// The original's block of the heap, whose allocation never fails here.
	let mut message = made::<AbandonCityMessage>(cx);
	message.city = city;
	message.player = player;
	message.head.due_turn_slice = (cx.gs.mp_peer.turn_slice as u32)
		.wrapping_add(2)
		.wrapping_add(delay as u32);
	if cx.gs.mp_peer.started() || kind_sent_before_start(message.head.kind) {
		send_message(cx, TO_ALL, &mut message);
	}
}

/// (0x00474f20, mp_send_pause) A pause or its end by `player` (-1 for a
/// resynchronisation's), one of its pauses taken where more than one person
/// plays.
pub fn send_pause(cx: &mut UiCx<'_>, player: i32) {
	let gs = &*cx.gs;
	let mut people = 0;
	for k in 0..Leader::COUNT {
		let b = bit(gs.players[k as usize].id);
		if gs.game.active_players & b != 0 && gs.game.human_players & b != 0 {
			people += 1;
		}
	}
	// The pauses left by the player's era, as the original indexes them; an
	// era past the four (an edited save's) reads none and takes none.
	let era = |cx: &UiCx<'_>| cx.gs.players[player as usize].era;
	let left = |cx: &UiCx<'_>| {
		usize::try_from(era(cx))
			.ok()
			.and_then(|k| cx.gs.mp_peer.pauses.get(k))
			.copied()
			.unwrap_or(0)
	};
	if cx.gs.mp_peer.paused == 0 && player != -1 {
		if left(cx) < 1 {
			return;
		}
		if people > 1 {
			let era = era(cx);
			if let Some(pauses) = usize::try_from(era)
				.ok()
				.and_then(|k| cx.gs.mp_peer.pauses.get_mut(k))
			{
				*pauses -= 1;
			}
		}
	}
	let pauses_left = if player == -1 { 0 } else { left(cx) };
	let mut message = made::<PauseMessage>(cx);
	message.player = player;
	message.pauses_left = pauses_left;
	send(cx, &mut message);
}

// ---------------------------------------------------------------- the city's founding

/// The governor's settings a new city of the screen player's starts with
/// (cities::set_default_governor's): its capital's where the preferences say
/// so and it has one, else the setup's.
fn governor_of(cx: &UiCx<'_>) -> (u32, u32, u32) {
	let gs = &*cx.gs;
	let capital = if gs.game.preferences & Game::CAPITAL_GOVERNOR != 0 {
		find_city(gs, gs.players[cx.ui.screen_player() as usize].capital)
	} else {
		None
	};
	if let Some(capital) = capital {
		let city = &gs.cities[capital];
		(city.governor(), city.build_never(), city.build_often())
	} else {
		let setup = &gs.new_game;
		(setup.governor, setup.governor_never, setup.governor_often)
	}
}

/// The territory of the unit's tile (Tile::get_territory_slot, in al).
fn territory_under(cx: &UiCx<'_>, unit: UnitRef) -> i32 {
	let gs = &*cx.gs;
	let map = &gs.scenario.map;
	let unit_data = &gs.units[unit];
	let index = ((map.width >> 1) as u32)
		.wrapping_mul(unit_data.y as u32)
		.wrapping_add(((unit_data.x as u32) & 0xffff) >> 1)
		& 0xffff;
	let tile = map.tile(gs, index as i32);
	i32::from(gs.tiles[tile].territory())
}

/// (0x00470ee0, mp_send_build_city) The unit's founding of a city, asked
/// its name, with the governor's settings the city starts with.
pub fn send_build_city(cx: &mut UiCx<'_>, unit: Option<UnitRef>) {
	// Build city's action (UnitPrototype::actions' third word's second bit,
	// units::can_perform_action's 0x20000002), which the original reads
	// from the type itself (0x00470f3d).
	const BUILD_CITY_BIT: u32 = 1 << 1;
	let mut message = made::<BuildCityMessage>(cx);
	message.player = screen_player(cx);
	let Some(unit) = unit.filter(|_| may_act(cx)) else {
		return;
	};
	let r#type = cx.gs.units[unit].r#type;
	if scenario::unit_type(cx.gs, r#type).actions[2] & BUILD_CITY_BIT == 0 {
		return;
	}
	let territory = territory_under(cx, unit);
	if unit_needs_war(cx, unit, territory, false) {
		let territory = territory_under(cx, unit);
		if !Unit::act_of_aggression(&mut cx.rules(), unit, territory, true) {
			return;
		}
	}
	if cx.gs.units[unit].status & Unit::FOUNDING_SENT != 0 {
		return;
	}
	let main = main_screen(cx);
	if !Console::settlement_name(cx, main) {
		return;
	}
	let name = cx.es.entered_text[0];
	message.name.assign(name.view());
	let unit_data = &cx.gs.units[unit];
	message.unit = unit_data.id;
	message.x = unit_data.x;
	message.y = unit_data.y;
	civ3_game::prefs::read_setup(&mut cx.rules(), 0);
	(message.governor, message.build_never, message.build_often) = governor_of(cx);
	cx.gs.units[unit].status |= Unit::FOUNDING_SENT;
	message.head.due_turn_slice = (cx.gs.mp_peer.turn_slice as u32).wrapping_add(2);
	send(cx, &mut message);
}

// ---------------------------------------------------------------- the United Nations

/// (0x0046e3c0, mp_call_diplo_vote) The United Nations' election called: the
/// candidates, the owner of the United Nations and each player in the game
/// of more than a quarter of the land or the citizens, and where there is
/// one alone, the most populous other.
pub fn send_call_diplo_vote(cx: &mut UiCx<'_>) {
	// The wonder that makes its owner a candidate (BuildingCharacteristics'
	// 0x2000, the United Nations, as `civ3_game::victory`'s election takes
	// it) and the terrain of a lake, which counts as land.
	const UNITED_NATIONS_FLAG: u32 = 0x2000;
	const LAKE: i32 = 0xb;
	// The owners' citizens and land, two arrays of 32 one after the other on
	// the original's frame (0x38 and 0xb8): an owner past the 32 players,
	// which the game never has, counts its citizens on into the land, as the
	// original's does; a city's owner is a byte, so none counts past both.
	let mut counts = [0i32; 0x20 + 0x100];
	const LAND_AT: usize = 0x20;
	let mut total_land = 0u32;
	let mut total_people = 0u32;
	{
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		for i in 0..u32::from(map.tile_count) {
			let tile = &gs.tiles[map.tile(gs, i as i32)];
			if tile.is_water() && tile.terrain_type() != LAKE {
				continue;
			}
			counts[LAND_AT + usize::from(tile.territory())] += 1;
			total_land += 1;
		}
		for id in 0..=gs.city_list.last {
			let Some(city) = gs.city_list.object(id) else {
				continue;
			};
			let city_data = &gs.cities[city];
			let citizens = city_data.population.size;
			let people = &mut counts[usize::from(city_data.owner)];
			*people = (*people as u32).wrapping_add(citizens as u32) as i32;
			total_people = total_people.wrapping_add(citizens as u32);
		}
	}
	let people = |player_index: usize| counts[player_index];
	let land = |player_index: usize| counts[LAND_AT + player_index];
	let in_game = |cx: &UiCx<'_>, player_index: usize| {
		cx.gs.game.active_players & bit(cx.gs.players[player_index].id) != 0
	};
	let quarter = |total: u32| total as i32 / 4;
	let mut candidates = [0u8; Leader::COUNT as usize];
	let mut count = 0;
	for (p, candidate) in candidates.iter_mut().enumerate().skip(1) {
		if !in_game(cx, p) {
			continue;
		}
		if Leader::count_wonders_with_flag(cx.gs, p as i32, UNITED_NATIONS_FLAG, None) != 0
			|| land(p) > quarter(total_land)
			|| people(p) > quarter(total_people)
		{
			count += 1;
			*candidate = 1;
		}
	}
	// The popup the original makes and destroys around the message, which
	// it never shows.
	crate::main::main_screen::frame_popup(cx, |cx, _popup| {
		if count == 1 {
			// The most populous other player in the game, where there is one.
			let (mut most, mut other) = (0, -1);
			for (p, &candidate) in candidates.iter().enumerate().skip(1) {
				if !in_game(cx, p) || candidate != 0 || people(p) <= most {
					continue;
				}
				most = people(p);
				other = p as i32;
			}
			if other != -1 {
				candidates[other as usize] = 1;
			}
		}
		let mut message = CallDiploVoteMessage::default();
		make(
			cx,
			&mut message.head,
			CallDiploVoteMessage::KIND,
			CallDiploVoteMessage::size(),
			0,
			TO_ALL,
		);
		message.candidates = candidates;
		send_to_all(cx, &mut message);
	});
}

// ---------------------------------------------------------------- the save

/// (0x00473040, mp_save_game) On the host, the game's save asked of every
/// machine: the name the save dialog gives, as the folder's search finds
/// it, and a GUID made for it.
pub fn save_game(cx: &mut UiCx<'_>) {
	let mut path = FixedString::<0x104>::new();
	// The original's frame (0x00473040): the GUID at its bottom and the
	// message above it, which the calls keep.
	const HEAD_TIME: u32 = 0x4c80;
	if !is_multiplayer_host(cx.gs) {
		return;
	}
	if crate::game::save::save_dialogs::get_save_name(cx, &mut path.chars) {
		return;
	}
	// Strip the directory prefix so only the file name goes over the wire.
	let name = {
		let view = path.view();
		let start = view
			.iter()
			.rposition(|&b| matches!(b, b'\\' | b'/'))
			.map_or(0, |k| k + 1);
		view[start..].to_vec()
	};
	path.assign(&name);
	// The name found matches the one asked for, so it is at most a file
	// name's 255 bytes.
	if let Ok(found) = civ3_io::file::find(path.view())
		&& let Some(entry) = found.first()
	{
		path.assign(&entry.name);
	}
	let guid = civ3_core::process::make_guid();
	let mut message = SaveGameMessage::default();
	make(
		cx,
		&mut message.head,
		SaveGameMessage::KIND,
		SaveGameMessage::size(),
		0,
		TO_ALL,
	);
	message.name.assign(path.view());
	message.guid = guid;
	message.head.turn_slice_elapsed_ms = HEAD_TIME;
	send_to_all(cx, &mut message);
}

// ---------------------------------------------------------------- the city's governor

/// (0x00475240, mp_send_governor_settings) A city's governor's settings, as a new
/// city of the screen player's starts with them.
pub fn send_governor_settings(cx: &mut UiCx<'_>, city: i32, player: i32) {
	let mut message = made::<GovernorSettingsMessage>(cx);
	message.city = city;
	message.owner = player as u32;
	(message.governor, message.build_never, message.build_often) = governor_of(cx);
	send(cx, &mut message);
}

// ---------------------------------------------------------------- the turn's end

/// (0x00471700, mp_send_end_turn) The turn's end sent to the host, where the
/// turn has begun (or in a simultaneous moves game) and this machine waits on no one.
pub fn send_end_turn(cx: &mut UiCx<'_>) {
	let mode = game_type(cx);
	let mp = &cx.gs.mp_peer;
	if !((mode != mp_setup::TURNLESS && mp.turn_begun != 0) || mode == mp_setup::SIMULTANEOUS_MOVES)
	{
		return;
	}
	if mp.waiting != 0 || mp.turn_slice.wrapping_sub(mp.end_turn_slice) <= 2 {
		return;
	}
	cx.gs.mp_peer.turn_begun = 0;
	let mut message = made::<EndTurnMessage>(cx);
	message.player = screen_player(cx);
	send_message(cx, TO_HOST, &mut message);
	cx.gs.mp_peer.end_turn_slice = cx.gs.mp_peer.turn_slice;
	if game_type(cx) == mp_setup::TURN_BASED {
		let main = main_screen(cx);
		Console::set_active_unit(cx, main, None, 0);
	}
}

/// (0x00471fb0, mp_send_city_production) The city's production switched, where
/// its switch is confirmed.
pub fn send_city_production(cx: &mut UiCx<'_>, city: CityRef, r#type: i32, id: i32) {
	if !civ3_game::city::City::confirm_production_switch(&mut cx.rules(), city, r#type, id) {
		return;
	}
	let mut message = made::<CityProductionMessage>(cx);
	let city_data = &cx.gs.cities[city];
	message.owner = i32::from(city_data.owner);
	message.id = id;
	message.city = city_data.id;
	message.r#type = r#type;
	send(cx, &mut message);
}

// ---------------------------------------------------------------- the battles

/// Whether the move in `direction` that starts a war is confirmed, or starts
/// none: the battle's and the capture's test (0x004711e2..0x00471207).
pub fn war_confirmed(cx: &mut UiCx<'_>, unit: UnitRef, direction: i32) -> bool {
	// Into the territory of a player it is at peace with
	// (can_move_unit's 9).
	const PEACE_TERRITORY: i32 = 9;
	if Unit::can_move_unit(&mut cx.rules(), unit, direction, false) != PEACE_TERRITORY {
		return true;
	}
	let mut holders = DestinationInfo::default();
	Unit::destination_info_toward(cx.gs, unit, direction, &mut holders);
	Unit::act_of_aggression(&mut cx.rules(), unit, holders.holder, true)
}

/// (0x00471180, mp_send_move_unit) A unit's attack by the screen player, where
/// it has moves left and any war it starts is confirmed, and why the step
/// fails shown on its tile.
pub fn send_move_unit(cx: &mut UiCx<'_>, unit: Option<UnitRef>, direction: i32) {
	let Some(unit) = unit.filter(|_| may_act(cx)) else {
		return;
	};
	if cx.gs.units[unit].moving != 0 {
		return;
	}
	let used = cx.gs.units[unit].moves_used;
	let max = Unit::max_move_points(cx.gs, unit);
	if clamp_int((max as u32).wrapping_sub(used as u32) as i32, 0, 9999) == 0 {
		return;
	}
	if !war_confirmed(cx, unit, direction) {
		return;
	}
	// Why the step fails, which the main screen shows on the unit's tile
	// (can_move_unit's 3 to 8, the switch at 0x00471221).
	use civ3_base::literals::source::*;
	let why = match Unit::can_move_unit(&mut cx.rules(), unit, direction, false) {
		3 => Some(STR_COMBATCONQUER),
		4 => Some(STR_LANDCONQUER),
		5 | 6 => Some(STR_NOTAMPHIB),
		7 => Some(STR_NONCOMBATANT),
		8 => Some(STR_BLITZLIMIT),
		_ => None,
	};
	if let Some(why) = why {
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let main = main_screen(cx);
		Console::set_message(cx, main, x, y, why, 0);
	}
	let mut message = made::<MoveUnitMessage>(cx);
	message.player = screen_player(cx);
	let unit_data = &cx.gs.units[unit];
	message.unit = unit_data.id;
	message.direction = direction;
	message.x = unit_data.x;
	message.y = unit_data.y;
	send(cx, &mut message);
}

/// (0x00471370, mp_send_move_ignore_blitz) A unit's move into the tile it won toward,
/// where it has moves left and any war it starts is confirmed.
pub fn send_move_ignore_blitz(cx: &mut UiCx<'_>, unit: Option<UnitRef>, direction: i32) {
	let Some(unit) = unit else {
		return;
	};
	let used = cx.gs.units[unit].moves_used;
	// clamp_int's test inlined: moves left above none (0x0047138f..0x0047139e).
	let left = (Unit::max_move_points(cx.gs, unit) as u32).wrapping_sub(used as u32) as i32;
	if left <= 0 {
		return;
	}
	if !war_confirmed(cx, unit, direction) {
		return;
	}
	let mut message = made::<MoveIgnoreBlitzMessage>(cx);
	message.player = screen_player(cx);
	let unit_data = &cx.gs.units[unit];
	message.unit = unit_data.id;
	message.direction = direction;
	message.x = unit_data.x;
	message.y = unit_data.y;
	send(cx, &mut message);
}

// ---------------------------------------------------------------- the heap's messages

/// The fields of the move's and the unit's messages, which they share.
trait UnitPlace: Message {
	fn place(&mut self, player: i32, unit: i32, x: i32, y: i32);
}

impl UnitPlace for UnitUpkeepMessage {
	fn place(&mut self, player: i32, unit: i32, x: i32, y: i32) {
		self.x = x;
		self.unit = unit;
		self.y = y;
		self.player = player;
	}
}

impl UnitPlace for AiActionMessage {
	fn place(&mut self, player: i32, unit: i32, x: i32, y: i32) {
		self.x = x;
		self.unit = unit;
		self.y = y;
		self.player = player;
	}
}

/// The move's and the unit's: their fields, due step and time, and their
/// send where this machine speaks for the unit's owner, as their senders
/// test it (0x004707ba..0x004707ff, the human players first). The
/// original's message is a block of the heap, whose allocation never fails
/// here.
fn send_unit_message<M: UnitPlace>(cx: &mut UiCx<'_>, unit: UnitRef, time: u32) {
	if game_type(cx) != mp_setup::TURNLESS {
		return;
	}
	let mut message = made::<M>(cx);
	let (x, id, y) = {
		let unit_data = &cx.gs.units[unit];
		(unit_data.x, unit_data.id, unit_data.y)
	};
	message.place(screen_player(cx), id, x, y);
	let due = due_after(cx);
	message.head().due_turn_slice = (cx.gs.mp_peer.turn_slice as u32).wrapping_add(due as u32);
	message.head().turn_slice_elapsed_ms = (id as u32).wrapping_add(time);
	if cx.gs.mp_peer.moves_held() {
		return;
	}
	let owner = cx.gs.units[unit].owner;
	if owner != screen_player(cx) {
		let player_id = cx.gs.players[owner as usize].id;
		if cx.gs.game.human_players & bit(player_id) != 0 {
			return;
		}
		if !is_multiplayer_host(cx.gs) {
			return;
		}
	}
	if cx.gs.mp_peer.started() || kind_sent_before_start(message.head().kind) {
		send_message(cx, TO_ALL, &mut message);
	}
}

/// (0x00470700, mp_send_unit_upkeep) A unit's move, in a turnless game.
pub fn send_unit_upkeep(cx: &mut UiCx<'_>, unit: UnitRef, mark: i32) {
	send_unit_message::<UnitUpkeepMessage>(cx, unit, mark as u32);
}

/// (0x004708b0, mp_send_ai_action) A unit's state, in a turnless game.
pub fn send_ai_action(cx: &mut UiCx<'_>, unit: UnitRef, mark: i32) {
	send_unit_message::<AiActionMessage>(cx, unit, (mark as u32).wrapping_add(10000));
}

/// (0x00470bd0, mp_send_city_upkeep) On the host of a turnless game, a city's
/// state. The second argument is not read.
pub fn send_city_upkeep(cx: &mut UiCx<'_>, city: i32) {
	if !is_multiplayer_host(cx.gs) || game_type(cx) != mp_setup::TURNLESS {
		return;
	}
	let mut message = made::<CityUpkeepMessage>(cx);
	message.city = city;
	let due = due_after(cx);
	message.head.due_turn_slice = (cx.gs.mp_peer.turn_slice as u32).wrapping_add(due as u32);
	message.head.turn_slice_elapsed_ms = (city as u32).wrapping_add(50000);
	send_message(cx, TO_ALL, &mut message);
}

/// (0x00470a60, mp_send_faction_upkeep) On the host of a turnless game, the step of
/// the turn's upkeep, unless the held messages hold one; and the debugger's
/// line of it, and the players' panel's bar.
pub fn send_faction_upkeep(cx: &mut UiCx<'_>, time: i32) {
	if !is_multiplayer_host(cx.gs) || game_type(cx) != mp_setup::TURNLESS {
		return;
	}
	let mut message = made::<FactionUpkeepMessage>(cx);
	let due = due_after(cx);
	message.head.due_turn_slice = (cx.gs.mp_peer.turn_slice as u32).wrapping_add(due as u32);
	message.head.turn_slice_elapsed_ms = (time as u32).wrapping_add(999999);
	let queue = &mut cx.gs.mp_peer.queue;
	queue.cursor = queue.head;
	let mut held_one = false;
	while let Some(at) = queue.peek() {
		if held_one {
			break;
		}
		if crate::net::message::read_head(at).kind == MessageKind::FactionUpkeep as u32 {
			held_one = true;
		}
		queue.search(MessageKind::FactionUpkeep);
	}
	if !held_one {
		send_message(cx, TO_ALL, &mut message);
	}
	// The debugger's line, in the original's frame (0x00470b6e).
	let interval = due_after(cx);
	let step = cx.gs.mp_peer.turn_slice;
	let line = sprintf(
		STR_FACTION_UPKEEP,
		&[
			Arg::Int(step as u32),
			Arg::Int(interval as u32),
			Arg::Int(step.wrapping_add(interval) as u32),
		],
	);
	cx.gs.mp_peer.progress_from = step;
	cx.gs.mp_peer.progress_to = step.wrapping_add(due_after(cx));
	civ3_core::process::debug_output(&line);
}

// ---------------------------------------------------------------- the orders

/// (0x005b5c20, unit_needs_war) Whether the unit's move into what `player`
/// holds starts a war: never for a unit of hidden nationality (by its type,
/// or its army's) unless `hidden_too`, and else where the player is another
/// civilization's than the unit's owner, which is not at war with it
/// (Leader::at_war).
pub fn unit_needs_war(cx: &UiCx<'_>, unit: UnitRef, player: i32, hidden_too: bool) -> bool {
	let gs = &*cx.gs;
	let army = Unit::army_type(gs, unit);
	let hidden =
		|t: i32| scenario::unit_type(gs, t).has_ability(UnitPrototype::HIDDEN_NATIONALITY as i32);
	let r#type = gs.units[unit].r#type;
	let hidden_unit = if army != -1 {
		hidden(r#type) || hidden(army)
	} else {
		hidden(r#type)
	};
	if hidden_unit && !hidden_too {
		return false;
	}
	let owner = gs.units[unit].owner;
	player > 0 && player != owner && gs.players[owner as usize].at_war[player as usize] == 0
}

/// Whether the move onto what `holder` holds starts no war, or the war it
/// starts is confirmed: the senders' test (mp_send_bombard's at 0x00472f38).
fn holder_war_confirmed(cx: &mut UiCx<'_>, unit: UnitRef, holder: i32) -> bool {
	if !unit_needs_war(cx, unit, holder, false) {
		return true;
	}
	Unit::act_of_aggression(&mut cx.rules(), unit, holder, true)
}

/// The holder of (x, y) for a strike: its city's owner, or the occupier as the
/// unit's owner sees it, -1 for neither.
fn strike_holder(cx: &UiCx<'_>, unit: UnitRef, x: i32, y: i32) -> i32 {
	let owner = city_owner_at(cx.gs, x, y);
	if owner != -1 {
		owner
	} else {
		occupier_at(cx.gs, x, y, cx.gs.units[unit].owner, false)
	}
}

/// (0x004714c0, mp_send_unit_action) A unit's command, where it can perform
/// it: a pillage shown to the others as the unit's action once any war it
/// starts is confirmed, an upgrade once the main screen confirms it.
pub fn send_unit_action(cx: &mut UiCx<'_>, unit: i32, command: u32) {
	if !may_act(cx) {
		return;
	}
	// The unit where the list holds it, and not the item base alone
	// (0x004714f8..0x00471513).
	let Some(unit_ref) = cx.gs.unit_list.object(unit) else {
		return;
	};
	if !Unit::can_perform_action(&mut cx.rules(), unit_ref, command) {
		return;
	}
	if command == UnitPrototype::PILLAGE_ACTION {
		let territory = territory_under(cx, unit_ref);
		if unit_needs_war(cx, unit_ref, territory, false) {
			let territory = territory_under(cx, unit_ref);
			if !Unit::act_of_aggression(&mut cx.rules(), unit_ref, territory, true) {
				return;
			}
		}
		let mut action = AnimationMessage::default();
		let id = cx.gs.units[unit_ref].id;
		action.make(cx, id, 3, -1, 0, 4, -1, -1, 0, -1);
		crate::net::poll::send_message_to_all(cx, &mut action);
		return;
	}
	if command == UnitPrototype::UPGRADE_ACTION && Console::confirm_upgrade(cx, unit_ref) == 0 {
		return;
	}
	let (y, x) = (cx.gs.units[unit_ref].y, cx.gs.units[unit_ref].x);
	let mut message = made::<UnitActionMessage>(cx);
	message.command = command;
	message.player = screen_player(cx);
	message.unit = unit;
	message.x = x;
	message.y = y;
	send(cx, &mut message);
}

/// (0x00472ec0, mp_send_bombard) A unit's bombardment, once any war it
/// starts is confirmed, shown to the others as its action.
pub fn send_bombard(cx: &mut UiCx<'_>, unit: i32, x: i32, y: i32, auto_bombard: u8) {
	if !may_act(cx) {
		return;
	}
	if let Some(u) = cx.gs.unit_list.object(unit) {
		let holder = strike_holder(cx, u, x, y);
		if holder != -1 && !holder_war_confirmed(cx, u, holder) {
			return;
		}
	}
	let mut message = made::<AnimationMessage>(cx);
	message.unit = unit;
	message.animation_kind = 3;
	message.despawn_player = -1;
	message.action = 1;
	message.interceptor_won = 0;
	message.x = x;
	message.y = y;
	message.auto_bombard = auto_bombard;
	message.bomber = -1;
	// The test of the global's steps (0x00472fc4), the same object.
	send(cx, &mut message);
}

/// (0x00473520, mp_send_stack_movement) A unit's joining of the units at a tile, once
/// any war its step there starts is confirmed.
pub fn send_stack_movement(
	cx: &mut UiCx<'_>,
	unit: i32,
	x: i32,
	y: i32,
	kind_of_join: u8,
	control: u8,
) {
	if !may_act(cx) {
		return;
	}
	let Some(unit_ref) = cx.gs.unit_list.object(unit) else {
		return;
	};
	let (ux, uy) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
	let direction = cx.gs.scenario.map.neighbor_index(ux, uy, x, y, 9);
	if direction != -1 {
		let mut holders = DestinationInfo::default();
		Unit::destination_info_toward(cx.gs, unit_ref, direction, &mut holders);
		if !Unit::act_of_aggression(&mut cx.rules(), unit_ref, holders.holder, true) {
			return;
		}
	}
	let (from_y, from_x) = (cx.gs.units[unit_ref].y, cx.gs.units[unit_ref].x);
	let mut message = made::<StackMovementMessage>(cx);
	message.unit = unit;
	message.air = kind_of_join;
	message.y = from_y;
	message.target_x = x;
	message.target_y = y;
	message.like = control;
	message.x = from_x;
	send(cx, &mut message);
}

/// (0x004738f0, mp_send_cursor_action) An air unit's action, once any war it
/// starts and a nuclear unit's strike are confirmed. The unit whose id the
/// list no longer holds after them sends nothing.
pub fn send_cursor_action(cx: &mut UiCx<'_>, unit: i32, x: i32, y: i32, action: i32) {
	if !may_act(cx) {
		return;
	}
	if let Some(unit_ref) = cx.gs.unit_list.object(unit) {
		match action {
			1 | 6 => {
				let holder = strike_holder(cx, unit_ref, x, y);
				if holder != -1 && !holder_war_confirmed(cx, unit_ref, holder) {
					return;
				}
				if Unit::has_ability(cx.gs, unit_ref, UnitPrototype::NUCLEAR as i32)
					&& !Unit::prepare_nuke(&mut cx.rules(), unit_ref, x, y)
				{
					return;
				}
			}
			5 | 7 => {
				let owner = city_owner_at(cx.gs, x, y);
				if owner != -1 && !holder_war_confirmed(cx, unit_ref, owner) {
					return;
				}
			}
			_ => {}
		}
	}
	// The unit looked up anew, as none where the list lacks it (0x00473a25).
	let Some(unit_ref) = find_unit(cx.gs, unit) else {
		return;
	};
	let (from_y, from_x) = (cx.gs.units[unit_ref].y, cx.gs.units[unit_ref].x);
	let mut message = made::<CursorActionMessage>(cx);
	message.x = x;
	message.unit = unit;
	message.y = y;
	message.action = action;
	message.from_x = from_x;
	message.from_y = from_y;
	send(cx, &mut message);
}

/// (0x00472a90, mp_send_new_deal) The trade agreed with `other`, its items
/// copied from `theirs` and `ours`, 0x264 of three dwords each.
pub fn send_new_deal(
	cx: &mut UiCx<'_>,
	player: i32,
	other: i32,
	theirs: &[[i32; 3]],
	ours: &[[i32; 3]],
) {
	let mut message = made::<NewDealMessage>(cx);
	message.player = player;
	message.other = other;
	let flat = |items: &[[i32; 3]]| items.iter().flatten().copied().collect::<Vec<i32>>();
	copy_dwords(&mut message.ours[..], &flat(ours));
	copy_dwords(&mut message.theirs[..], &flat(theirs));
	send(cx, &mut message);
}

/// Whether the scenario's alliances put the screen player's and `other`'s
/// civilizations at war (biq::ScenarioGameInfo::alliance_wars, by each one's
/// alliance), which keeps their leaders from meeting.
fn alliances_at_war(cx: &UiCx<'_>, other: i32) -> bool {
	let gs = &*cx.gs;
	let setup = &gs.scenario.game_setup;
	let alliance = |player: i32| setup.civ_alliance(gs.players[player as usize].race);
	let mine = alliance(cx.ui.screen_player());
	let theirs = alliance(other);
	setup.alliance_wars[mine as usize][theirs as usize] != 0
}

/// (0x004726a0, mp_send_contact_civ) An audience asked of `asked`'s machine, a
/// step past the last progress and outside another audience, where the
/// scenario's alliances let the two meet; else, where they do not, the
/// refusal shown.
pub fn send_contact_civ(cx: &mut UiCx<'_>, asker: i32, asked: i32) {
	let mp = &cx.gs.mp_peer;
	if mp.turn_slice.wrapping_sub(mp.progress_from) <= 2 {
		return;
	}
	let alliances = cx.gs.scenario.game_setup.has_alliances();
	if cx.gs.mp_peer.in_audience == 0 && (!alliances || !alliances_at_war(cx, asked)) {
		let mut message = made::<ContactCivMessage>(cx);
		message.asked = asked;
		message.asker = asker;
		let machine = cx.ui.net.machine_of(asked);
		send_message(cx, machine, &mut message);
		cx.gs.mp_peer.in_audience = 1;
		return;
	}
	if !alliances || !alliances_at_war(cx, asked) {
		return;
	}
	// The refusal: the screen player's leader's title and the asked's formal
	// name, in the game's popup (MP_DIPLOREJECT).
	crate::net::received::session_received::audience_params(cx, asked);
	let popup = crate::popup::popup::popup_form(cx);
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::start_popup(
		cx,
		popup,
		&script,
		crate::net::source_literals::STR_MP_DIPLOREJECT,
		-1,
		None,
		0x4000,
		None,
	);
	crate::popup::BasePopup::exec(cx, popup, 0, None);
}

#[cfg(test)]
mod tests;
