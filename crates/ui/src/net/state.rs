//! The network game's state, and the network game as the rules reach it
//! (`civ3_game::interface::Network`, implemented on the interface's state,
//! which holds the network game's). The layer's state, the multiplayer
//! object and `back_to_menu` are the game's (`GameState`).

use civ3_base::FixedString;
use civ3_base::literals::Text;
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;
use civ3_game::interface::Network;
use civ3_game::net::civ3_peer::MpAbandons;
use civ3_game::net::mp_player::{self, PlayerData};
use civ3_game::state::GameState;
use civ3_game::unit::UnitRef;

use crate::net::image_strings::STR_MP_REMARK_GROUP_TEXT;
use crate::net::layer::{HostList, MessageDeque};
use crate::net::mp_setup::{self, SessionData};
use crate::net::poll::Civ3Host;
use crate::state::{InterfaceState, UiCx};

/// The network game's globals, each named after its original symbol: zero
/// before the game starts but for the original's initialized.data, the
/// start-up constructing each member where the original does.
pub struct NetworkState {
	pub mp_local_id: u32,
	pub mp_host_id: u32,
	pub mp_bytes_sent: u32,
	pub mp_messages_sent: u32,
	pub mp_bytes_received: u32,
	pub mp_messages_received: u32,
	/// From the heap, or null.
	pub mp_search_reply: Option<Vec<u8>>,
	pub mp_search_reply_size: u32,
	pub mp_enum_interval: u32,
	pub mp_layer_started: u32,
	pub mp_tech_flags: [u8; 0x200],
	pub mp_received: MessageDeque,
	pub mp_hosts: HostList,
	pub mp_abandons: Box<MpAbandons>,
	pub host: Civ3Host,
	pub mp_slot_names: [FixedString<0x104>; mp_setup::SLOTS as usize],
	pub mp_slot_words: [[u32; mp_setup::SLOTS as usize]; 2],
	pub mp_setup: SessionData,
	/// The machines' records, which the rules reach through
	/// `Network::mp_player_record`.
	pub mp_player_record_base: Box<[PlayerData; mp_player::COUNT as usize]>,
	pub mp_remark_group: Text,
	pub mp_join_pending: u8,
	pub mp_join_direct: u8,
	pub mp_join_connect: FixedString<0x104>,
	pub mp_join_name: FixedString<0x104>,
	pub mp_join_address: FixedString<0x104>,
	pub mp_join_type: i32,
	/// The layer's file's globals (`crate::net::layer`,
	/// `crate::net::layer_state`): the join's result, DirectPlay Voice's
	/// players, their count and whether it is ready, which never starts;
	/// the most messages the queue has held, and where the layer's remark
	/// kept its return address.
	pub mp_join_result: u32,
	pub voice_players: [u32; 8],
	pub voice_player_count: u32,
	pub voice_ready: u8,
	pub mp_received_most: u32,
	pub mp_remark_return_address: u32,
	/// The layer's session, the host's (`net::layer::Session`).
	pub session: crate::net::layer::Session,
	/// The GameSpy connect that the next think answers
	/// (`crate::libs::gamespy`'s file global).
	pub gamespy_pending: crate::libs::gamespy::PendingConnect,
	/// The setup's files' globals (`crate::net::setup::setup_senders`,
	/// `crate::net::session_poll`): whether the records are due to every
	/// machine (mp_send_records' mode 2), and the staging screen's poll's
	/// clock of its last check of the three seconds and the guard of its
	/// first.
	pub mp_records_pending: u8,
	pub mp_session_poll_ticks: u32,
	pub mp_session_poll_once: u8,
}

impl NetworkState {
	pub fn new() -> Self {
		Self {
			mp_local_id: 0,
			mp_host_id: 0,
			mp_bytes_sent: 0,
			mp_messages_sent: 0,
			mp_bytes_received: 0,
			mp_messages_received: 0,
			mp_search_reply: None,
			mp_search_reply_size: 0,
			mp_enum_interval: 0,
			mp_layer_started: 0,
			mp_tech_flags: [0; 0x200],
			mp_received: MessageDeque::default(),
			mp_hosts: HostList::default(),
			mp_abandons: Box::default(),
			host: Civ3Host::default(),
			mp_slot_names: std::array::from_fn(|_| FixedString::new()),
			mp_slot_words: [[0; mp_setup::SLOTS as usize]; 2],
			mp_setup: SessionData::default(),
			mp_player_record_base: Box::new(std::array::from_fn(|_| PlayerData::default())),
			mp_remark_group: STR_MP_REMARK_GROUP_TEXT,
			mp_join_pending: 0,
			mp_join_direct: 0,
			mp_join_connect: FixedString::new(),
			mp_join_name: FixedString::new(),
			mp_join_address: FixedString::new(),
			mp_join_type: 0,
			mp_join_result: 0,
			voice_players: [0; 8],
			voice_player_count: 0,
			voice_ready: 0,
			mp_received_most: 0,
			mp_remark_return_address: 0,
			session: crate::net::layer::Session::default(),
			gamespy_pending: crate::libs::gamespy::PendingConnect::default(),
			mp_records_pending: 0,
			mp_session_poll_ticks: 0,
			mp_session_poll_once: 0,
		}
	}
}

impl Default for NetworkState {
	fn default() -> Self {
		Self::new()
	}
}

/// The players' records, and the machines' that play them.
impl NetworkState {
	/// Record `k` (mp_player::record), 0 the barbarians'.
	pub fn record(&self, k: u32) -> &PlayerData {
		&self.mp_player_record_base[k as i32 as usize]
	}

	pub fn record_mut(&mut self, k: u32) -> &mut PlayerData {
		&mut self.mp_player_record_base[k as i32 as usize]
	}

	/// The DirectPlay id of the machine of record `k`.
	pub fn id_of(&self, k: i32) -> u32 {
		self.record(k as u32).id
	}

	/// The player that the machine of record `k` plays.
	pub fn player_of(&self, k: i32) -> i32 {
		self.record(k as u32).player
	}

	/// The setup slot of record `k`.
	pub fn slot_of(&self, k: i32) -> i32 {
		self.record(k as u32).slot
	}

	/// The record (1 to 8) of the machine that plays `player`: the first
	/// with the player and an id, or 9, past them, where none has both (the
	/// senders' loop, mp_send_end_deals's at 0x00472c32).
	pub fn machine_of(&self, player: i32) -> i32 {
		let mut k = 1;
		while k <= mp_player::MACHINES {
			let candidate = self.record(k);
			if candidate.player == player && candidate.id != 0 {
				break;
			}
			k += 1;
		}
		k as i32
	}
}

/// The slots emptied: the name and the two words.
pub fn clear_slots(net: &mut NetworkState) {
	for k in 0..mp_setup::SLOTS as usize {
		net.mp_slot_names[k].data_mut()[0] = 0;
		net.mp_slot_words[0][k] = 0;
		net.mp_slot_words[1][k] = 0;
	}
}

/// strcpy of a name into slot k's: a name of 0x104 bytes, the most the
/// layer carries and a record's name holds, puts its NUL on the next slot's
/// name, or past the last slot's on the low byte of `mp_slot_words`' first
/// word.
pub fn slot_name_set(net: &mut NetworkState, k: u32, name: &[u8]) {
	let to = &mut net.mp_slot_names[k as i32 as usize];
	if name.len() < 0x104 {
		to.assign(name);
		return;
	}
	to.assign_n(name, 0x104);
	if k + 1 < mp_setup::SLOTS {
		net.mp_slot_names[(k + 1) as usize].data_mut()[0] = 0;
	} else {
		net.mp_slot_words[0][0] &= !0xff;
	}
}

/// This machine's record (mp_local_player_slot, 0x00495ab0, which most of
/// its callers inline): the screen player's where the network object finds
/// no machine's (`Civ3Peer::use_network_player_id`), else the first of 1 to 8 whose id
/// is this machine's (the network layer's getter of mp_local_id,
/// 0x0049a340, which each step of the loop calls), or 0.
pub fn local_slot(gs: &GameState, ui: &InterfaceState) -> i32 {
	if gs.mp_peer.use_network_player_id == 0 {
		return ui.screen_player();
	}
	let local = ui.net.mp_local_id;
	for k in 1..=mp_player::MACHINES {
		if ui.net.record(k).id == local {
			return k as i32;
		}
	}
	0
}

/// The network game's senders and queries that the rules call. Each calls
/// the network game's function of the same name.
impl Network for InterfaceState {
	fn mp_player_record(&mut self, k: u32) -> &mut PlayerData {
		self.net.record_mut(k)
	}

	fn close(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::net::layer::close(&mut UiCx::new(gs, es, self))
	}

	fn host_end(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::net::layer::host_end(&mut UiCx::new(gs, es, self))
	}

	fn poll(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::net::poll::poll(&mut UiCx::new(gs, es, self));
	}

	fn fight_attacks(&mut self, gs: &mut GameState, es: &mut EngineState, again: bool) -> bool {
		crate::net::battles::fight_attacks(&mut UiCx::new(gs, es, self), again)
	}

	fn forget_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: i32) {
		crate::net::mp_queries::forget_city(&mut UiCx::new(gs, es, self), city);
	}

	fn drop_player(&mut self, gs: &mut GameState, es: &mut EngineState, record: i32) {
		crate::net::mp_queries::drop_player(&mut UiCx::new(gs, es, self), record);
	}

	fn check_for_battles_in_tile(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
	) -> bool {
		crate::net::mp_screens::check_for_battles_in_tile(&mut UiCx::new(gs, es, self), x, y)
	}

	fn control_turn(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::net::mp_screens::control_turn(&mut UiCx::new(gs, es, self));
	}

	fn send_kill_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		killer: i32,
		count_loss: u8,
		lose_aircraft_passengers: u8,
		keep_landmass: u8,
		keep_landmass_too: u8,
	) {
		crate::net::senders::send_kill_unit(
			&mut UiCx::new(gs, es, self),
			unit,
			killer,
			count_loss,
			lose_aircraft_passengers,
			keep_landmass,
			keep_landmass_too,
		)
	}

	fn send_set_history(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
		bits: i32,
		clear: u8,
	) {
		crate::net::senders::send_set_history(
			&mut UiCx::new(gs, es, self),
			player,
			other,
			bits,
			clear,
		)
	}

	fn send_tech_achieved(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		tech: i32,
		from_research: u8,
		quiet: u8,
		check_advancement: u8,
	) {
		crate::net::senders::send_tech_achieved(
			&mut UiCx::new(gs, es, self),
			player,
			tech,
			from_research,
			quiet,
			check_advancement,
		)
	}

	fn send_city_upkeep(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		_unused: i32,
	) {
		crate::net::senders::send_city_upkeep(&mut UiCx::new(gs, es, self), city)
	}

	fn send_animation(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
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
		crate::net::senders::send_animation(
			&mut UiCx::new(gs, es, self),
			unit,
			animation_kind,
			despawn_player,
			interceptor_won,
			action,
			x,
			y,
			auto_bombard,
			bomber,
		)
	}

	fn send_governor_settings(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		player: i32,
	) {
		crate::net::senders::send_governor_settings(&mut UiCx::new(gs, es, self), city, player)
	}

	fn send_unit_activate(&mut self, gs: &mut GameState, es: &mut EngineState, unit: UnitRef) {
		crate::net::senders::send_unit_activate(&mut UiCx::new(gs, es, self), unit)
	}

	fn send_set_researching(&mut self, gs: &mut GameState, es: &mut EngineState, bulbs: i32) {
		crate::net::senders::send_set_researching(&mut UiCx::new(gs, es, self), bulbs)
	}

	fn send_unit_upkeep(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		mark: i32,
	) {
		crate::net::senders::send_unit_upkeep(&mut UiCx::new(gs, es, self), unit, mark)
	}

	fn send_set_memory(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		from: i32,
		to: i32,
		which: i32,
		value: i32,
	) {
		crate::net::senders::send_set_memory(&mut UiCx::new(gs, es, self), from, to, which, value)
	}

	fn send_stop_deal(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
		item_kind: i32,
		id: i32,
		amount: i32,
	) {
		crate::net::senders::send_stop_deal(
			&mut UiCx::new(gs, es, self),
			player,
			other,
			item_kind,
			id,
			amount,
		)
	}

	fn send_ai_action(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		mark: i32,
	) {
		crate::net::senders::send_ai_action(&mut UiCx::new(gs, es, self), unit, mark)
	}

	fn send_hurry_production(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		reason: i32,
	) {
		crate::net::senders::send_hurry_production(&mut UiCx::new(gs, es, self), city, reason)
	}

	fn send_move_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		direction: i32,
	) {
		crate::net::senders::send_move_unit(&mut UiCx::new(gs, es, self), Some(unit), direction)
	}

	fn send_bombard_defend(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		bombarder: i32,
		attacker: i32,
	) {
		crate::net::senders::send_bombard_defend(&mut UiCx::new(gs, es, self), bombarder, attacker)
	}

	fn send_nuke_detonate(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		sdi: i32,
		victims: &[i32],
		roll: i32,
	) {
		crate::net::senders::send_nuke_detonate(
			&mut UiCx::new(gs, es, self),
			unit,
			x,
			y,
			sdi,
			victims,
			roll,
		)
	}

	fn send_set_flags(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32, flag: i32) {
		crate::net::senders::send_set_flags(&mut UiCx::new(gs, es, self), unit, flag)
	}

	fn send_promote(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		experience: i32,
	) {
		crate::net::senders::send_promote(&mut UiCx::new(gs, es, self), unit, experience)
	}

	fn send_espionage_mission(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		chance: i32,
		city: i32,
		reserved_mission_arg: i32,
		cost: i32,
		mission: i32,
		spy_kind: i32,
	) {
		crate::net::senders::send_espionage_mission(
			&mut UiCx::new(gs, es, self),
			chance,
			city,
			reserved_mission_arg,
			cost,
			mission,
			spy_kind,
		)
	}

	fn send_change_order(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		orders: i32,
	) {
		crate::net::senders::send_change_order(&mut UiCx::new(gs, es, self), unit, orders)
	}

	fn send_load_transport(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		carrier: i32,
	) {
		crate::net::senders::send_load_transport(&mut UiCx::new(gs, es, self), unit, carrier)
	}

	fn send_interception(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		interceptor: i32,
		unit: i32,
		x: i32,
		y: i32,
	) {
		crate::net::senders::send_interception(
			&mut UiCx::new(gs, es, self),
			interceptor,
			unit,
			x,
			y,
		)
	}

	fn send_city_rename(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		name: &[u8],
	) {
		crate::net::senders::send_city_rename(&mut UiCx::new(gs, es, self), city, name)
	}

	fn send_complete_bombard(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		bombard: u8,
		x: i32,
		y: i32,
		territory: i32,
	) {
		crate::net::senders::send_complete_bombard(
			&mut UiCx::new(gs, es, self),
			unit,
			bombard,
			x,
			y,
			territory,
		)
	}

	fn send_move_ignore_blitz(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		direction: i32,
	) {
		crate::net::senders::send_move_ignore_blitz(
			&mut UiCx::new(gs, es, self),
			Some(unit),
			direction,
		)
	}

	fn send_stack_remove(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32) {
		crate::net::senders::send_stack_remove(&mut UiCx::new(gs, es, self), unit)
	}

	fn send_declare_war(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
	) {
		crate::net::senders::send_declare_war(&mut UiCx::new(gs, es, self), player, other)
	}

	fn send_add_unit_battle(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		attack_direction: i32,
	) {
		crate::net::senders::send_add_unit_battle(
			&mut UiCx::new(gs, es, self),
			unit,
			x,
			y,
			attack_direction,
		)
	}

	fn send_bombing_run(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		direction: i32,
	) {
		crate::net::senders::send_bombing_run(&mut UiCx::new(gs, es, self), unit, x, y, direction)
	}

	fn send_cruise_cleanup(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
	) {
		crate::net::senders::send_cruise_cleanup(&mut UiCx::new(gs, es, self), unit, x, y)
	}

	fn send_cruise_detonate(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		direction: i32,
	) {
		crate::net::senders::send_cruise_detonate(&mut UiCx::new(gs, es, self), unit, direction)
	}

	fn send_call_diplo_vote(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::net::senders::send_call_diplo_vote(&mut UiCx::new(gs, es, self))
	}

	fn send_end_of_game(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::net::senders::send_end_of_game(&mut UiCx::new(gs, es, self))
	}

	fn game_type(&self) -> i32 {
		self.net.mp_setup.game_type
	}
}
