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

/// A message's kind (the head's `kind`). Each is named for what it carries,
/// by its sender (the function that makes it with mp_message_make, or that
/// writes the kind itself) and its handler: a case of the poll's switch
/// (0x00468b70, the kinds it acts on at once), of the held messages'
/// (0x0046f8b0, by its jump table at 0x0047055c) or of the setup's
/// (0x00490400). [guess] marks a name that the code does not settle. A kind
/// that no code makes (no sender found among mp_message_make's 114 callers
/// and the code that writes a kind itself) says so.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub enum MessageKind {
	// The setup's (0x00490400's cases), which the staging screen's poll
	// (0x0048b7e0) passes on while no game runs.
	/// mp_send_player (0x0048fb30, 0x66c bytes); mp_session_handle (0x00490400) puts it in its slot
	SetupPlayer = 0x01,
	/// mp_send_game_setup (0x0048fa60, 0x3c0 bytes); mp_session_handle takes the host's setup
	SetupGame = 0x02,
	/// MpSession::left_up at Launch (0x0048cd16); mp_session_handle ("Close Window Received") starts the game's countdown of ten seconds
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
	GoReply = 0x0a,
	/// 0x00470ee0 (0x14c bytes); 0x004761e0, which founds the city (unit_found_city)
	BuildCity = 0x0b,
	/// the host's 0x00467d50 and 0x00470a60 ("Faction Upkeep, m_iTurnSlice"); 0x00476330 [guess: the host's step of the turn]
	Step = 0x0c,
	/// mp_send_battle (0x00471180); 0x004768c0
	Battle = 0x0d,
	/// mp_send_unit_moved (0x00470700); 0x0046f8b0's case
	UnitMoved = 0x0e,
	/// mp_send_production (0x00471fb0) and 0x0046cf40; 0x00476d80
	Production = 0x0f,
	/// mp_send_unit_command (0x004714c0) and 0x0046bf10; 0x00476e60
	UnitCommand = 0x10,
	/// mp_send_unit (0x004708b0); 0x00476fb0 [guess: a unit made]
	Unit = 0x11,
	/// mp_send_end_turn (0x00471700), mp_key_down (0x0046a3e0) and 0x00468b70; 0x00468080
	EndTurn = 0x12,
	/// the host's 0x00467d50; 0x00468b70 (MP_TURN_BEGIN)
	TurnBegin = 0x13,
	/// mp_send_goals (0x00471790); 0x00477090
	Goals = 0x14,
	/// mp_send_work_tile (0x00471940); 0x0046f8b0's case (city_toggle_tile)
	WorkTile = 0x15,
	/// mp_unit_wake (0x00471a20); 0x004771a0
	UnitWake = 0x16,
	/// mp_send_goto (0x00471b10); 0x00477260
	GoTo = 0x17,
	/// mp_send_rate_change (0x00471de0); 0x00477330
	RateChange = 0x18,
	/// mp_send_queue_set (0x00471eb0); 0x00477500
	QueueSet = 0x19,
	/// mp_send_city_name (0x004720b0); 0x0046f8b0's case
	CityName = 0x1a,
	/// mp_unit_set_state (0x00472190); 0x00477590
	UnitSetState = 0x1b,
	/// mp_send_hurry (0x00472270); 0x0046f8b0's case (0x004b5ca0)
	Hurry = 0x1c,
	/// 0x0046ebf0 on the host; 0x00468b70 adds its ms to mp_object+0x2058, kept within 50..500 [guess: the step's delay]
	Latency = 0x1d,
	/// mp_send_specialist_type (0x00472340); 0x00477620
	SpecialistType = 0x1e,
	/// 0x00472410 (MP_DIALOG) and DiplomacyForm::send_chat (0x0051c590); 0x00468b70 (MainGui::log_add_chat)
	Chat = 0x1f,
	/// mp_send_audience (0x004726a0); 0x00477740 (MP_DIPLOCONTACT)
	Audience = 0x20,
	/// 0x00477740; 0x00477a30 (MP_DIPLOREJECT, MP_DIPLO_BUSY)
	AudienceReply = 0x21,
	/// mp_send_end_audience (0x004728b0) and 0x00477a30; 0x0046f8b0's case (DiplomacyForm::leave)
	EndAudience = 0x22,
	/// mp_send_accept_deal (0x00472940); 0x00477c70
	AcceptDeal = 0x23,
	/// mp_send_offer (0x004729c0); 0x00477df0
	Offer = 0x24,
	/// mp_send_deal (0x00472a90, 0x3998 bytes); 0x00477e90 (player_apply_trade)
	Deal = 0x25,
	/// mp_send_espionage (0x00472c90); 0x00478110
	Espionage = 0x26,
	/// mp_send_unit_target (0x00472d80); 0x00478190
	UnitTarget = 0x27,
	/// 0x0047a990 fills one for the queue of animations (0x0046bf10); 0x00478250 (unit_bombard_tile)
	UnitOrder = 0x28,
	/// mp_save_game (0x00473040): the host's order to save now, no file with it; 0x0046f8b0's case saves this machine's game
	SaveGame = 0x29,
	/// mp_start_revolution (0x004731e0) and 0x0046cf40; 0x0046f8b0's case (player_start_revolution)
	StartRevolution = 0x2a,
	/// 0x0047a9d0 fills one; 0x0046f8b0's case (player_set_government)
	Government = 0x2b,
	/// 0x0046cf40 (DISORDER_REPORT); 0x0046f8b0's case (city_restore_order)
	CityRestoreOrder = 0x2c,
	/// mp_send_city_citizens (0x004732a0); 0x00478350
	CityCitizens = 0x2d,
	/// mp_send_city (0x00470bd0); 0x0046f8b0's case
	City = 0x2e,
	/// 0x00473380 (the main screen's upgrade of all of a type, 0x0056aae0); 0x0046f8b0's case (player_upgrade_all)
	UpgradeAll = 0x2f,
	/// mp_send_mobilization (0x00473450); 0x0046f8b0's case (player_recompute_gains)
	Mobilization = 0x30,
	/// mp_send_join (0x00473520); 0x004784d0
	Join = 0x31,
	/// mp_send_leave_group (0x004736b0); 0x0046f8b0's case
	LeaveGroup = 0x32,
	/// mp_send_governor (0x004737c0); 0x0046f8b0's case (Governor::apply)
	Governor = 0x33,
	/// mp_send_air_action (0x004738f0); 0x004785c0
	AirAction = 0x34,
	/// mp_send_relation (0x00473b50) and 0x0046cf40; 0x0046f8b0's case (player_set_relation)
	Relation = 0x36,
	/// mp_send_end_deals (0x00473c30); 0x00478710
	EndDeals = 0x37,
	/// mp_send_war (0x00473d00); 0x0046f8b0's case (player_declare_war)
	War = 0x38,
	/// mp_send_bounce_trespassers (0x00473dd0); 0x0046f8b0's case (territory_bounce_trespassers)
	BounceTrespassers = 0x39,
	/// mp_send_create_unit (0x00473ea0); 0x0046f8b0's case
	CreateUnit = 0x3a,
	/// mp_send_bombard (0x00472ec0), mp_send_unit_action (0x00473f80), 0x0047aa00; 0x0046f8b0's case (mp_queue_animation)
	UnitAction = 0x3b,
	/// mp_send_step_delay (0x00474080, from the host's 0x00467d50 and 0x00468080); 0x0046f8b0's case [guess]
	StepDelay = 0x3c,
	/// mp_despawn (0x00474140), mp_fight (0x00469b70), 0x0047aa60; 0x0046f8b0's case
	Despawn = 0x3d,
	/// mp_send_abandon_city (0x004742b0); 0x004787e0
	AbandonCity = 0x3e,
	/// mp_send_fortify_all (0x004743d0); 0x0046f8b0's case (MainScreen::fortify_all)
	FortifyAll = 0x3f,
	/// mp_send_wake_all (0x00474510); 0x0046f8b0's case
	WakeAll = 0x40,
	/// mp_send_unit_name (0x00474650); 0x0046f8b0's case
	UnitName = 0x41,
	/// mp_send_city_rally (0x00474720); 0x0046f8b0's case
	CityRally = 0x42,
	/// mp_send_sell_improvement (0x004747f0); 0x0046f8b0's case (0x004b3400)
	SellImprovement = 0x43,
	/// mp_send_defensive_bombard (0x004748c0) and 0x0046bf10; 0x00478890
	DefensiveBombard = 0x44,
	/// mp_send_nuke (0x00474990); 0x00478900
	Nuke = 0x45,
	/// mp_send_missile_tile (0x00474a90); 0x00478970
	MissileTile = 0x46,
	/// mp_send_missile_bombard (0x00474b60); 0x0046f8b0's case
	MissileBombard = 0x47,
	/// mp_send_interception (0x00474c30); 0x004789d0
	Interception = 0x48,
	/// 0x0046bf10 (AIRSAMINTERCEPTED, AIRFLAKINTERCEPTED); 0x00478a40 (fighter_finish_air_combat)
	Intercepted = 0x49,
	/// mp_send_air_bombard (0x00474d10); 0x00478ac0
	AirBombard = 0x4a,
	/// 0x0046bf10; 0x00478b30 (unit_airdrop_passengers or unit_land_airdrop)
	Airdrop = 0x4b,
	/// mp_send_rules_file (0x00493480, MPRules.tmp, made without mp_message_make); mp_session_handle (mp_receive_rules_file)
	RulesFile = 0x4c,
	/// mp_send_scenario_file (0x004935b0, MPScenario.tmp, so too); mp_session_handle (mp_receive_scenario_file)
	ScenarioFile = 0x4d,
	/// 0x0046cf40; 0x00478b80 (city_queue_add)
	QueueAdd = 0x4e,
	/// mp_send_expression (0x00474df0); 0x00478bd0
	Expression = 0x4f,
	/// mp_send_clear_queue (0x00474e60); 0x00478c00
	ClearQueue = 0x50,
	/// no maker found; 0x00468b70 does nothing with it
	Kind51 = 0x51,
	/// 0x00474f20 (a player's count at mp_object+0x208c); 0x00478c60 toggles the pause (globals::mp_paused) and logs who did it
	Pause = 0x52,
	/// mp_send_preferences (0x004750b0); 0x00478e80
	Preferences = 0x53,
	/// a handler but no sender: no maker found; 0x00468b70 to mp_apply_resynch (0x00478eb0), which loads the saved game it carries, keeping this machine's rules (TempRulesResynch.sav)
	Resynch = 0x54,
	/// mp_un_election (0x0046e3c0); 0x00478fe0
	UnElection = 0x55,
	/// 0x00478fe0; 0x00479370 [guess: a vote in the election]
	UnVote = 0x56,
	/// mp_send_wake_transported (0x00475180); 0x00479b70
	WakeTransported = 0x57,
	/// mp_run_game (0x004695f0) and mp_key_down (0x0046a3e0); 0x00479bb0 (player_run_unit_orders)
	RunGame = 0x58,
	/// mp_send_city_owner (0x00475240); 0x00479be0
	CityOwner = 0x59,
	/// the host's step (0x00476330, mp_step_interval_of's); 0x0046f8b0's case sets MpObject::interval
	Interval = 0x5a,
	/// mp_send_research (0x00475390); 0x00479c40
	Research = 0x5b,
	/// mp_send_capture (0x00471370), 0x0046bf10, 0x0047aaa0; 0x00476a90
	Capture = 0x5c,
	/// mp_unlock_technology (0x00475460); 0x00479c70
	UnlockTechnology = 0x5d,
	/// mp_send_clear_deal (0x00472c10, to a player's machine and to this one); 0x004780f0 clears the diplomacy screen's offers [guess]
	ClearDeal = 0x5e,
	/// mp_send_check_elimination (0x00475590); 0x00479cc0 (player_check_elimination)
	CheckElimination = 0x5f,
	/// mp_send_diplomacy (0x00475670); 0x00479d30
	Diplomacy = 0x60,
	/// mp_send_pillage (0x00475750); 0x00479e00
	Pillage = 0x61,
	/// mp_send_palace (0x00475830); 0x00479da0
	Palace = 0x62,
	/// mp_send_unit_experience (0x00475940); 0x00479e50
	UnitExperience = 0x63,
	/// mp_send_unit_status (0x00475a60); 0x0047a1f0
	UnitStatus = 0x64,
	/// mp_send_spaceship_choice (0x00475b30); 0x0047a230
	SpaceshipChoice = 0x65,
	/// mp_send_attack (0x00475c20); 0x0047a440
	Attack = 0x66,
	/// mp_send_end_deal_item (0x00475d00); 0x0047a4c0
	EndDealItem = 0x67,
	/// mp_send_drop_player (0x00475de0); 0x00468b70 copies the player's name into its slot [guess]
	SlotJoined = 0x68,
	/// mp_session_handle, once a machine has the game's files; mp_session_handle marks the machines up to its slot ready
	SetupReady = 0x69,
	/// mp_send_records (0x0048f7d0, 0x384c bytes); mp_session_handle takes every record
	SetupRecords = 0x6a,
	/// mp_request_end (0x00475ec0); 0x0047a510 (game_check_victory)
	RequestEnd = 0x6b,
	/// 0x0046cf40; 0x0047a530 (player_do_capture_city)
	CaptureCity = 0x6c,
	/// 0x00476330 (0x1030 bytes, every player's Player::contact); 0x0047a590 sets the first 8 of the first 8 players'
	Contacts = 0x6d,
	/// mp_send_teleport (0x00471c20); 0x0046f8b0's case does nothing (engine_noop_argument)
	Teleport = 0x6e,
	/// mp_session_poll (0x0048b7e0, 0x144 bytes); mp_session_handle looks for the saved game by its GUID and loads it
	SaveQuery = 0x6f,
	/// mp_session_handle (to the host); mp_session_handle sends the saved game where it is missing, and the records
	SaveReply = 0x70,
	/// mp_send_landmass_rally (0x00475f70); 0x0047a5f0
	LandmassRally = 0x71,
	/// mp_send_alliance_peace (0x00476040); 0x0047a640
	AlliancePeace = 0x72,
	/// mp_send_rebase (0x00476110); 0x0047a670
	Rebase = 0x73,
}

/// Whether a message of `kind` goes out before the game's first steps have
/// run (MpObject::started): the session's kinds. Every sender inlines this
/// switch after mp_message_make, as a byte table of the kind less 9
/// (mp_send_hurry's at 0x004722a1, its table at 0x004722f0).
pub const fn sent_before_start(kind: MessageKind) -> bool {
	matches!(
		kind,
		MessageKind::Go
			| MessageKind::GoReply
			| MessageKind::UnitMoved
			| MessageKind::Unit
			| MessageKind::EndTurn
			| MessageKind::TurnBegin
			| MessageKind::Latency
			| MessageKind::Chat
			| MessageKind::Audience
			| MessageKind::AudienceReply
			| MessageKind::Kind51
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
	/// 0x1c
	pub to_id: u32,
	/// 0x20, mp_message_make's: two dwords it clears: the layer's handle of
	/// the DirectPlay buffer that a received message is in, which its free
	/// hands back (ReturnBuffer, 0x0049b27b) and which a block of the poll's
	/// own holds none of (0x00468d1a); and one that the layer's receive
	/// (0x0049b100) prints in its debug line as a four-character text [what:
	/// not known]
	pub buffer: u32,
	/// 0x24
	pub label: u32,
	/// 0x28, the step from which it is handled, two after the sender's
	/// (MpObject::step)
	pub due_step: u32,
	/// 0x2c, the ms since the sender's step began (MpObject::step_began)
	pub time: u32,
}

pub const HEAD_SIZE: u32 = 0x30;
