//! The network game's messages, the head that every one starts with, the
//! kinds of message, and where a message goes.
//!
//! A sender makes a message in a buffer of its own (on its stack, or a block
//! of the heap) with mp_message_make, which fills the head for the kind and
//! the size; it writes its fields after the head and passes the buffer to
//! mp_message_send (0x0047b490), which fills the head's addressing and hands
//! the message to the network layer (0x0049b290, IDirectPlay8Peer::SendTo).
//! The receiver's poll (0x00468b70) takes each message from the layer's queue
//! (0x0047b470) and acts on its kind: the session's kinds at once, the others
//! kept (0x00484040) until the step that their head names, when 0x0046f8b0
//! hands them to their handlers. The setup's kinds go through the staging
//! screen's poll (mp_session_poll, 0x0048b7e0) to its handler instead
//! (mp_session_handle, 0x00490400). The head's functions are the network
//! layer's, in the interface's crate.

use civ3_base::Fields;

/// Wire IDs shared by the message builders, the immediate poll at 0x00468b70,
/// the queued dispatch at 0x0046f8b0, and the setup handler at 0x00490400.
/// The names follow `Civ3Peer::ExecuteCommand`, `DoPeerTasks`, and
/// `DebugMessageOutput` in the Mac build. The Windows handlers give the
/// meaning of each payload. The gap at 0x35 is intentional.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub enum MessageKind {
	// The setup's (0x00490400's cases), which the staging screen's poll
	// (0x0048b7e0) passes on while no game runs.
	/// mp_send_player (0x0048fb30, 0x66c bytes); mp_session_handle (0x00490400) puts it in its slot
	SetupPlayer = 0x01,
	/// mp_send_game_setup (0x0048fa60, 0x3c0 bytes); mp_session_handle takes the host's setup
	SetupGame = 0x02,
	/// NetSetupWindow::left_up at Launch (0x0048cd16); mp_session_handle ("Close Window Received") starts the game's countdown of ten seconds
	SetupCountdown = 0x03,
	/// mp_session_add_player (0x004917c0), mp_session_player_left (0x00491be0), mp_session_send_chat (0x00492c10), 0x138 bytes; mp_session_handle adds the line to the log
	SetupChat = 0x04,
	/// mp_session_player_left (0x34 bytes); mp_session_handle empties the slot (mp_session_remove_player)
	SetupLeave = 0x05,
	/// mp_send_save_file (0x00493300, the file's size + 0x30); mp_session_handle loads it (mp_receive_save_file)
	SetupSave = 0x06,
	/// no maker found; mp_session_poll passes it on with the setup's kinds, and mp_session_handle's table sends it to its default case (0x004913ab)
	SetupIgnored = 0x07,
	/// no maker found; mp_session_handle ends the screen with SessionResult::full
	SetupFull = 0x08,
	// The session's, which the poll acts on at once.
	/// mp_setup_screen (0x00494630, at 0x0049519a and 0x00495271); 0x00468b70: a client's step starts
	Go = 0x09,
	/// 0x00467f00 and 0x00468b70 (with rand_int(0x400) of the game's generator); 0x00468b70 marks the player's step, 0x0046ebf0 on the host, 0x0046f020 (Saves\resynch.sav)
	TurnDone = 0x0a,
	/// 0x00470ee0 (0x14c bytes); 0x004761e0, which founds the city (unit_found_city)
	BuildCity = 0x0b,
	/// the host's 0x00467d50 and 0x00470a60 ("Faction Upkeep, m_iTurnSlice"); 0x00476330
	FactionUpkeep = 0x0c,
	/// mp_send_move_unit (0x00471180); 0x004768c0
	MoveUnit = 0x0d,
	/// mp_send_unit_upkeep (0x00470700); 0x0046f8b0's case
	UnitUpkeep = 0x0e,
	/// mp_send_city_production (0x00471fb0) and 0x0046cf40; 0x00476d80
	CityProduction = 0x0f,
	/// mp_send_unit_action (0x004714c0) and 0x0046bf10; 0x00476e60
	UnitAction = 0x10,
	/// mp_send_ai_action (0x004708b0); 0x00476fb0
	AiAction = 0x11,
	/// mp_send_end_turn (0x00471700), mp_key_down (0x0046a3e0) and 0x00468b70; 0x00468080
	EndTurn = 0x12,
	/// the host's 0x00467d50; 0x00468b70 (MP_TURN_BEGIN)
	TurnBegin = 0x13,
	/// mp_send_tech_queue_change (0x00471790); 0x00477090
	TechQueueChange = 0x14,
	/// mp_send_city_minimap_clicked (0x00471940); 0x0046f8b0's case (city_tile_in_radius_clicked)
	CityMinimapClicked = 0x15,
	/// mp_unit_activate (0x00471a20); 0x004771a0
	UnitActivate = 0x16,
	/// mp_send_goto (0x00471b10); 0x00477260
	GoTo = 0x17,
	/// mp_send_tax_change (0x00471de0); 0x00477330
	TaxChange = 0x18,
	/// mp_send_city_queue_change (0x00471eb0); 0x00477500
	CityQueueChange = 0x19,
	/// mp_send_city_rename (0x004720b0); 0x0046f8b0's case
	CityRename = 0x1a,
	/// mp_change_order (0x00472190); 0x00477590
	ChangeOrder = 0x1b,
	/// mp_send_hurry_production (0x00472270); 0x0046f8b0's case (0x004b5ca0)
	HurryProduction = 0x1c,
	/// 0x0046ebf0 on the host; 0x00468b70 adds its ms to mp_peer+0x2058, kept within 50..500
	Metering = 0x1d,
	/// mp_send_citizen_click (0x00472340); 0x00477620
	CitizenClick = 0x1e,
	/// 0x00472410 (MP_DIALOG) and DiplomacyWindow::send_dialog (0x0051c590); 0x00468b70 (GameInterface::add_chat)
	Dialog = 0x1f,
	/// mp_send_contact_civ (0x004726a0); 0x00477740 (MP_DIPLOCONTACT)
	ContactCiv = 0x20,
	/// 0x00477740; 0x00477a30 (MP_DIPLOREJECT, MP_DIPLO_BUSY)
	DiplomacyResponse = 0x21,
	/// mp_send_diplo_exit (0x004728b0) and 0x00477a30; 0x0046f8b0's case (DiplomacyWindow::leave)
	DiploExit = 0x22,
	/// mp_send_accept_trade (0x00472940); 0x00477c70
	AcceptTrade = 0x23,
	/// mp_send_trade_update (0x004729c0); 0x00477df0
	TradeUpdate = 0x24,
	/// mp_send_new_deal (0x00472a90, 0x3998 bytes); 0x00477e90 (player_apply_trade)
	NewDeal = 0x25,
	/// mp_send_espionage_mission (0x00472c90); 0x00478110
	EspionageMission = 0x26,
	/// mp_send_construct_to (0x00472d80); 0x00478190
	ConstructTo = 0x27,
	/// 0x0047a990 fills one for the queue of animations (0x0046bf10); 0x00478250 (unit_bombard_tile)
	Bombard = 0x28,
	/// mp_save_game (0x00473040): the host's order to save now, no file with it; 0x0046f8b0's case saves this machine's game
	SaveGame = 0x29,
	/// mp_revolution (0x004731e0) and 0x0046cf40; 0x0046f8b0's case (player_start_revolution)
	Revolution = 0x2a,
	/// 0x0047a9d0 fills one; 0x0046f8b0's case (player_set_government)
	NewGovernment = 0x2b,
	/// 0x0046cf40 (DISORDER_REPORT); 0x0046f8b0's case (city_restore_order)
	FixDisorder = 0x2c,
	/// mp_send_right_click_citizen (0x004732a0); 0x00478350
	RightClickCitizen = 0x2d,
	/// mp_send_city_upkeep (0x00470bd0); 0x0046f8b0's case
	CityUpkeep = 0x2e,
	/// 0x00473380 (the main screen's upgrade of all of a type, 0x0056aae0); 0x0046f8b0's case (player_upgrade_all)
	UpgradeAll = 0x2f,
	/// mp_send_mobilization_level (0x00473450); 0x0046f8b0's case (player_recompute_gains)
	MobilizationLevel = 0x30,
	/// mp_send_stack_movement (0x00473520); 0x004784d0
	StackMovement = 0x31,
	/// mp_send_stack_remove (0x004736b0); 0x0046f8b0's case
	StackRemove = 0x32,
	/// mp_send_change_governor (0x004737c0); 0x0046f8b0's case (Governor::apply)
	ChangeGovernor = 0x33,
	/// mp_send_cursor_action (0x004738f0); 0x004785c0
	CursorAction = 0x34,
	/// mp_send_set_memory (0x00473b50) and 0x0046cf40; 0x0046f8b0's case (player_set_relation)
	SetMemory = 0x36,
	/// mp_send_cancel_peace (0x00473c30); 0x00478710
	CancelPeace = 0x37,
	/// mp_send_declare_war (0x00473d00); 0x0046f8b0's case (player_declare_war)
	DeclareWar = 0x38,
	/// mp_send_return_units (0x00473dd0); 0x0046f8b0's case (territory_bounce_trespassers)
	ReturnUnits = 0x39,
	/// mp_send_create_unit (0x00473ea0); 0x0046f8b0's case
	CreateUnit = 0x3a,
	/// mp_send_bombard (0x00472ec0), mp_send_animation (0x00473f80), 0x0047aa00; 0x0046f8b0's case (mp_add_animation)
	Animation = 0x3b,
	/// mp_send_whose_turn (0x00474080, from the host's 0x00467d50 and 0x00468080); 0x0046f8b0's case
	WhoseTurn = 0x3c,
	/// mp_kill_unit (0x00474140), mp_fight (0x00469b70), 0x0047aa60; 0x0046f8b0's case
	KillUnit = 0x3d,
	/// mp_send_abandon_city (0x004742b0); 0x004787e0
	AbandonCity = 0x3e,
	/// mp_send_fortify_all (0x004743d0); 0x0046f8b0's case (Console::fortify_all)
	FortifyAll = 0x3f,
	/// mp_send_wake_all (0x00474510); 0x0046f8b0's case
	WakeAll = 0x40,
	/// mp_send_rename_unit (0x00474650); 0x0046f8b0's case
	RenameUnit = 0x41,
	/// mp_send_set_rally_point (0x00474720); 0x0046f8b0's case
	SetRallyPoint = 0x42,
	/// mp_send_scrap_improvement (0x004747f0); 0x0046f8b0's case (0x004b3400)
	ScrapImprovement = 0x43,
	/// mp_send_bombard_defend (0x004748c0) and 0x0046bf10; 0x00478890
	BombardDefend = 0x44,
	/// mp_send_nuke_detonate (0x00474990); 0x00478900
	NukeDetonate = 0x45,
	/// mp_send_cruise_cleanup (0x00474a90); 0x00478970
	CruiseCleanup = 0x46,
	/// mp_send_cruise_detonate (0x00474b60); 0x0046f8b0's case
	CruiseDetonate = 0x47,
	/// mp_send_interception (0x00474c30); 0x004789d0
	Interception = 0x48,
	/// 0x0046bf10 (AIRSAMINTERCEPTED, AIRFLAKINTERCEPTED); 0x00478a40 (fighter_finish_air_combat)
	AirAttack = 0x49,
	/// mp_send_bombing_run (0x00474d10); 0x00478ac0
	BombingRun = 0x4a,
	/// 0x0046bf10; 0x00478b30 (unit_airdrop_passengers or unit_land_airdrop)
	Airdrop = 0x4b,
	/// mp_send_rules_file (0x00493480, MPRules.tmp, made without mp_message_make); mp_session_handle (mp_receive_rules_file)
	RulesFile = 0x4c,
	/// mp_send_scenario_file (0x004935b0, MPScenario.tmp, so too); mp_session_handle (mp_receive_scenario_file)
	ScenarioFile = 0x4d,
	/// 0x0046cf40; 0x00478b80 (city_queue_add)
	AppendQueue = 0x4e,
	/// mp_send_diplo_adjust_mood (0x00474df0); 0x00478bd0
	DiploAdjustMood = 0x4f,
	/// mp_send_delete_queue_all (0x00474e60); 0x00478c00
	DeleteQueueAll = 0x50,
	/// The pre-game filter permits 0x51. The poll discards it immediately.
	/// Both Mac games report it as unhandled.
	Ignored = 0x51,
	/// 0x00474f20 (a player's count at mp_peer+0x208c); 0x00478c60 toggles the pause (globals::mp_paused) and logs who did it
	Pause = 0x52,
	/// mp_send_build_last_unit (0x004750b0); 0x00478e80
	BuildLastUnit = 0x53,
	/// a handler but no sender: no maker found; 0x00468b70 to mp_apply_resynch (0x00478eb0), which loads the saved game it carries, keeping this machine's rules (TempRulesResynch.sav)
	Resynch = 0x54,
	/// mp_call_diplo_vote (0x0046e3c0); 0x00478fe0
	CallDiploVote = 0x55,
	/// 0x00478fe0; 0x00479370
	CastDiploVote = 0x56,
	/// mp_send_wake_transported (0x00475180); 0x00479b70
	WakeTransported = 0x57,
	/// mp_move_automated_units (0x004695f0) and mp_key_down (0x0046a3e0); 0x00479bb0 (player_run_unit_orders)
	MoveAutomatedUnits = 0x58,
	/// mp_send_governor_settings (0x00475240); 0x00479be0
	/// `ExecuteGovernorGoody` applies the governor flags and both production masks.
	GovernorSettings = 0x59,
	/// the host's step (0x00476330, mp_step_interval_of's); 0x0046f8b0's case sets Civ3Peer::turn_slices_between_faction_upkeep
	TurnSlices = 0x5a,
	/// mp_send_set_researching (0x00475390); 0x00479c40
	SetResearching = 0x5b,
	/// mp_send_move_ignore_blitz (0x00471370), 0x0046bf10, 0x0047aaa0; 0x00476a90
	MoveIgnoreBlitz = 0x5c,
	/// mp_tech_achieved (0x00475460); 0x00479c70
	TechAchieved = 0x5d,
	/// mp_send_end_deals (0x00472c10, to a player's machine and to this one); 0x004780f0 clears the diplomacy screen's offers
	EndDeals = 0x5e,
	/// mp_send_eliminate_player (0x00475590); 0x00479cc0 (player_check_elimination)
	EliminatePlayer = 0x5f,
	/// mp_send_set_history (0x00475670); 0x00479d30
	SetHistory = 0x60,
	/// mp_send_complete_bombard (0x00475750); 0x00479e00
	CompleteBombard = 0x61,
	/// mp_send_palace_upgrade (0x00475830); 0x00479da0
	PalaceUpgrade = 0x62,
	/// mp_send_promote (0x00475940); 0x00479e50
	Promote = 0x63,
	/// mp_send_set_flags (0x00475a60); 0x0047a1f0
	SetFlags = 0x64,
	/// mp_send_spaceship_popup (0x00475b30); 0x0047a230
	SpaceshipPopup = 0x65,
	/// mp_send_add_unit_battle (0x00475c20); 0x0047a440
	AddUnitBattle = 0x66,
	/// mp_send_stop_deal (0x00475d00); 0x0047a4c0
	StopDeal = 0x67,
	/// mp_send_drop_player (0x00475de0); 0x00468b70 records the dropped player and checks for link loss
	DropPlayer = 0x68,
	/// mp_session_handle, once a machine has the game's files; mp_session_handle marks the machines up to its slot ready
	SetupReady = 0x69,
	/// mp_send_records (0x0048f7d0, 0x384c bytes); mp_session_handle takes every record
	SetupRecords = 0x6a,
	/// mp_end_of_game (0x00475ec0); 0x0047a510 (game_check_victory)
	EndOfGame = 0x6b,
	/// 0x0046cf40; 0x0047a530 (player_do_capture_city)
	AcquireCity = 0x6c,
	/// 0x00476330 (0x1030 bytes, every player's Leader::contact); 0x0047a590 sets the first 8 of the first 8 players'
	UpdateFlags = 0x6d,
	/// mp_send_teleport (0x00471c20); 0x0046f8b0's case does nothing (engine_noop_argument)
	Teleport = 0x6e,
	/// mp_session_poll (0x0048b7e0, 0x144 bytes); mp_session_handle looks for the saved game by its GUID and loads it
	SaveQuery = 0x6f,
	/// mp_session_handle (to the host); mp_session_handle sends the saved game where it is missing, and the records
	SaveReply = 0x70,
	/// mp_send_set_continent_rally_point (0x00475f70); 0x0047a5f0
	SetContinentRallyPoint = 0x71,
	/// mp_send_locked_alliance_peace (0x00476040); 0x0047a640
	LockedAlliancePeace = 0x72,
	/// mp_send_load_transport (0x00476110); 0x0047a670
	LoadTransport = 0x73,
}

/// Whether a message of `kind` goes out before the game's first steps have
/// run (Civ3Peer::started): the session's kinds. Every sender inlines this
/// switch after mp_message_make, as a byte table of the kind less 9
/// (mp_send_hurry_production's at 0x004722a1, its table at 0x004722f0).
pub const fn sent_before_start(kind: MessageKind) -> bool {
	matches!(
		kind,
		MessageKind::Go
			| MessageKind::TurnDone
			| MessageKind::UnitUpkeep
			| MessageKind::AiAction
			| MessageKind::EndTurn
			| MessageKind::TurnBegin
			| MessageKind::Metering
			| MessageKind::Dialog
			| MessageKind::ContactCiv
			| MessageKind::DiplomacyResponse
			| MessageKind::Ignored
			| MessageKind::Pause
			| MessageKind::Resynch
	)
}

// Where mp_message_send sends a message (its first argument, which it keeps
// in the head's `to`), by the DirectPlay id that it writes to the head's
// `to_id` (0x0047b490): every player, the session's host, this machine
// itself, or the machine of a player's record (1 to 8, mp_player), whose id
// is the dword before the record.
/// DPNID_ALL_PLAYERS_GROUP
pub const TO_ALL: i32 = 0;
/// `mp_host_id`
pub const TO_HOST: i32 = -1;
/// `mp_local_id`
pub const TO_SELF: i32 = -2;

/// The flag that every sender passes mp_message_send, which it keeps in the
/// head's `send_flags` and passes on to SendTo (0x0049b290):
/// DPNSEND_GUARANTEED.
pub const GUARANTEED: u32 = 8;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct MessageHead {
	/// 0x00, the message's size in bytes, head included (0x0049aff0 takes 0
	/// for 0x28, which mp_message_make makes 0x30, the head alone)
	pub size: u32,
	/// 0x04, a MessageKind, as the message carries it
	pub kind: u32,
	/// 0x08, mp_message_send's: its flags, its destination, the sender's
	/// player (mp_local_player_slot, 0x00495ab0) and the destination's
	/// DirectPlay id; the layer's (0x0049b290): its count of messages sent and
	/// the ms since it started (`mp_layer_started`).
	pub send_flags: u32,
	/// 0x0c
	pub to: i32,
	/// 0x10
	pub from: i32,
	/// 0x14
	pub sequence: u32,
	/// 0x18
	pub sent_at: u32,
	/// 0x1c, DirectPlay destination on send, overwritten with the sender on receipt
	pub peer_id: u32,
	/// 0x20, returned to DirectPlay when the received message is released
	pub receive_buffer_handle: u32,
	/// 0x24, the sender's DirectPlay context. `OnCreatePlayer` stores the
	/// first four bytes of the player's name for debug output.
	pub sender_context: u32,
	/// 0x28, the first eligible turn slice, two after the sender's
	/// (Civ3Peer::turn_slice)
	pub due_turn_slice: u32,
	/// 0x2c, the ms since the sender's turn slice began (Civ3Peer::turn_slice_started_at)
	pub turn_slice_elapsed_ms: u32,
}

pub const HEAD_SIZE: u32 = 0x30;
