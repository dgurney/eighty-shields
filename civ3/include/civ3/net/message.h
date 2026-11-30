// The network game's messages: the head that every one starts with, the kinds
// of message, and where a message goes.
//
// A sender makes a message in a buffer of its own (on its stack, or a block
// of the heap) with mp_message_make, which fills the head for the kind and the
// size; it writes its fields after the head and passes the buffer to
// mp_message_send (0x0047b490), which fills the head's addressing and hands the
// message to the network layer (0x0049b290, IDirectPlay8Peer::SendTo). The
// receiver's poll (0x00468b70) takes each message from the layer's queue
// (0x0047b470) and acts on its kind: the session's kinds at once, the others
// kept (0x00484040) until the step that their head names, when 0x0046f8b0
// hands them to their handlers. The setup's kinds go through the staging
// screen's poll (mp_session_poll, 0x0048b7e0) to its handler instead
// (mp_session_handle, 0x00490400); their layouts are net/setup_messages.h's.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// A message's kind (the head's `kind`). Each is named for what it carries, by
// its sender (the function that makes it with mp_message_make, or that writes
// the kind itself) and its handler: a case of the poll's switch (0x00468b70,
// the kinds it acts on at once), of the held messages' (0x0046f8b0, by its
// jump table at 0x0047055c) or of the setup's (0x00490400). [guess] marks a
// name that the code does not settle. A kind that no code makes (no sender
// found among mp_message_make's 114 callers and the code that writes a kind
// itself) says so.
enum class MessageKind : uint32_t {
	// The setup's (0x00490400's cases), which the staging screen's poll
	// (0x0048b7e0) passes on while no game runs.
	setup_player = 0x01,          // mp_send_player (0x0048fb30, 0x66c bytes); mp_session_handle (0x00490400) puts it in its slot
	setup_game = 0x02,            // mp_send_game_setup (0x0048fa60, 0x3c0 bytes); mp_session_handle takes the host's setup
	setup_countdown = 0x03,       // MpSession::left_up at Launch (0x0048cd16); mp_session_handle ("Close Window Received") starts the game's countdown of ten seconds
	setup_chat = 0x04,            // mp_session_add_player (0x004917c0), mp_session_player_left (0x00491be0), mp_session_send_chat (0x00492c10), 0x138 bytes; mp_session_handle adds the line to the log
	setup_leave = 0x05,           // mp_session_player_left (0x34 bytes); mp_session_handle empties the slot (mp_session_remove_player)
	setup_save = 0x06,            // mp_send_save_file (0x00493300, the file's size + 0x30); mp_session_handle loads it (mp_receive_save_file)
	setup_ignored = 0x07,         // no maker found; mp_session_poll passes it on with the setup's kinds, and mp_session_handle's table sends it to its default case (0x004913ab)
	setup_full = 0x08,            // no maker found; mp_session_handle ends the screen with SessionResult::full
	// The session's, which the poll acts on at once.
	go = 0x09,                    // mp_setup_screen (0x00494630, at 0x0049519a and 0x00495271); 0x00468b70: a client's step starts
	go_reply = 0x0a,              // 0x00467f00 and 0x00468b70 (with rand_int(0x400) of the game's generator); 0x00468b70 marks the player's step, 0x0046ebf0 on the host, 0x0046f020 (Saves\resynch.sav)
	build_city = 0x0b,            // 0x00470ee0 (0x14c bytes); 0x004761e0, which founds the city (unit_found_city)
	step = 0x0c,                  // the host's 0x00467d50 and 0x00470a60 ("Faction Upkeep, m_iTurnSlice"); 0x00476330 [guess: the host's step of the turn]
	battle = 0x0d,                // mp_send_battle (0x00471180); 0x004768c0
	unit_moved = 0x0e,            // mp_send_unit_moved (0x00470700); 0x0046f8b0's case
	production = 0x0f,            // mp_send_production (0x00471fb0) and 0x0046cf40; 0x00476d80
	unit_command = 0x10,          // mp_send_unit_command (0x004714c0) and 0x0046bf10; 0x00476e60
	unit = 0x11,                  // mp_send_unit (0x004708b0); 0x00476fb0 [guess: a unit made]
	end_turn = 0x12,              // mp_send_end_turn (0x00471700), mp_key_down (0x0046a3e0) and 0x00468b70; 0x00468080
	turn_begin = 0x13,            // the host's 0x00467d50; 0x00468b70 (MP_TURN_BEGIN)
	goals = 0x14,                 // mp_send_goals (0x00471790); 0x00477090
	work_tile = 0x15,             // mp_send_work_tile (0x00471940); 0x0046f8b0's case (city_toggle_tile)
	unit_wake = 0x16,             // mp_unit_wake (0x00471a20); 0x004771a0
	go_to = 0x17,                 // mp_send_goto (0x00471b10); 0x00477260
	rate_change = 0x18,           // mp_send_rate_change (0x00471de0); 0x00477330
	queue_set = 0x19,             // mp_send_queue_set (0x00471eb0); 0x00477500
	city_name = 0x1a,             // mp_send_city_name (0x004720b0); 0x0046f8b0's case
	unit_set_state = 0x1b,        // mp_unit_set_state (0x00472190); 0x00477590
	hurry = 0x1c,                 // mp_send_hurry (0x00472270); 0x0046f8b0's case (0x004b5ca0)
	latency = 0x1d,               // 0x0046ebf0 on the host; 0x00468b70 adds its ms to mp_object+0x2058, kept within 50..500 [guess: the step's delay]
	specialist_type = 0x1e,       // mp_send_specialist_type (0x00472340); 0x00477620
	chat = 0x1f,                  // 0x00472410 (MP_DIALOG) and DiplomacyForm::send_chat (0x0051c590); 0x00468b70 (MainGui::log_add_chat)
	audience = 0x20,              // mp_send_audience (0x004726a0); 0x00477740 (MP_DIPLOCONTACT)
	audience_reply = 0x21,        // 0x00477740; 0x00477a30 (MP_DIPLOREJECT, MP_DIPLO_BUSY)
	end_audience = 0x22,          // mp_send_end_audience (0x004728b0) and 0x00477a30; 0x0046f8b0's case (DiplomacyForm::leave)
	accept_deal = 0x23,           // mp_send_accept_deal (0x00472940); 0x00477c70
	offer = 0x24,                 // mp_send_offer (0x004729c0); 0x00477df0
	deal = 0x25,                  // mp_send_deal (0x00472a90, 0x3998 bytes); 0x00477e90 (player_apply_trade)
	espionage = 0x26,             // mp_send_espionage (0x00472c90); 0x00478110
	unit_target = 0x27,           // mp_send_unit_target (0x00472d80); 0x00478190
	unit_order = 0x28,          // 0x0047a990 fills one for the queue of animations (0x0046bf10); 0x00478250 (unit_bombard_tile)
	save_game = 0x29,             // mp_save_game (0x00473040): the host's order to save now, no file with it; 0x0046f8b0's case saves this machine's game
	start_revolution = 0x2a,      // mp_start_revolution (0x004731e0) and 0x0046cf40; 0x0046f8b0's case (player_start_revolution)
	government = 0x2b,            // 0x0047a9d0 fills one; 0x0046f8b0's case (player_set_government)
	city_restore_order = 0x2c,    // 0x0046cf40 (DISORDER_REPORT); 0x0046f8b0's case (city_restore_order)
	city_citizens = 0x2d,         // mp_send_city_citizens (0x004732a0); 0x00478350
	city = 0x2e,                  // mp_send_city (0x00470bd0); 0x0046f8b0's case
	upgrade_all = 0x2f,           // 0x00473380 (the main screen's upgrade of all of a type, 0x0056aae0); 0x0046f8b0's case (player_upgrade_all)
	mobilization = 0x30,          // mp_send_mobilization (0x00473450); 0x0046f8b0's case (player_recompute_gains)
	join = 0x31,                  // mp_send_join (0x00473520); 0x004784d0
	leave_group = 0x32,           // mp_send_leave_group (0x004736b0); 0x0046f8b0's case
	governor = 0x33,              // mp_send_governor (0x004737c0); 0x0046f8b0's case (Governor::apply)
	air_action = 0x34,            // mp_send_air_action (0x004738f0); 0x004785c0
	relation = 0x36,              // mp_send_relation (0x00473b50) and 0x0046cf40; 0x0046f8b0's case (player_set_relation)
	end_deals = 0x37,             // mp_send_end_deals (0x00473c30); 0x00478710
	war = 0x38,                   // mp_send_war (0x00473d00); 0x0046f8b0's case (player_declare_war)
	bounce_trespassers = 0x39,    // mp_send_bounce_trespassers (0x00473dd0); 0x0046f8b0's case (territory_bounce_trespassers)
	create_unit = 0x3a,           // mp_send_create_unit (0x00473ea0); 0x0046f8b0's case
	unit_action = 0x3b,           // mp_send_bombard (0x00472ec0), mp_send_unit_action (0x00473f80), 0x0047aa00; 0x0046f8b0's case (mp_queue_animation)
	step_delay = 0x3c,            // mp_send_step_delay (0x00474080, from the host's 0x00467d50 and 0x00468080); 0x0046f8b0's case [guess]
	despawn = 0x3d,               // mp_despawn (0x00474140), mp_fight (0x00469b70), 0x0047aa60; 0x0046f8b0's case
	abandon_city = 0x3e,          // mp_send_abandon_city (0x004742b0); 0x004787e0
	fortify_all = 0x3f,           // mp_send_fortify_all (0x004743d0); 0x0046f8b0's case (MainScreen::fortify_all)
	wake_all = 0x40,              // mp_send_wake_all (0x00474510); 0x0046f8b0's case
	unit_name = 0x41,             // mp_send_unit_name (0x00474650); 0x0046f8b0's case
	city_rally = 0x42,            // mp_send_city_rally (0x00474720); 0x0046f8b0's case
	sell_improvement = 0x43,      // mp_send_sell_improvement (0x004747f0); 0x0046f8b0's case (0x004b3400)
	defensive_bombard = 0x44,     // mp_send_defensive_bombard (0x004748c0) and 0x0046bf10; 0x00478890
	nuke = 0x45,                  // mp_send_nuke (0x00474990); 0x00478900
	missile_tile = 0x46,          // mp_send_missile_tile (0x00474a90); 0x00478970
	missile_bombard = 0x47,       // mp_send_missile_bombard (0x00474b60); 0x0046f8b0's case
	interception = 0x48,          // mp_send_interception (0x00474c30); 0x004789d0
	intercepted = 0x49,           // 0x0046bf10 (AIRSAMINTERCEPTED, AIRFLAKINTERCEPTED); 0x00478a40 (fighter_finish_air_combat)
	air_bombard = 0x4a,           // mp_send_air_bombard (0x00474d10); 0x00478ac0
	airdrop = 0x4b,               // 0x0046bf10; 0x00478b30 (unit_airdrop_passengers or unit_land_airdrop)
	rules_file = 0x4c,            // mp_send_rules_file (0x00493480, MPRules.tmp, made without mp_message_make); mp_session_handle (mp_receive_rules_file)
	scenario_file = 0x4d,         // mp_send_scenario_file (0x004935b0, MPScenario.tmp, so too); mp_session_handle (mp_receive_scenario_file)
	queue_add = 0x4e,             // 0x0046cf40; 0x00478b80 (city_queue_add)
	expression = 0x4f,            // mp_send_expression (0x00474df0); 0x00478bd0
	clear_queue = 0x50,           // mp_send_clear_queue (0x00474e60); 0x00478c00
	kind_51 = 0x51,               // no maker found; 0x00468b70 does nothing with it
	pause = 0x52,                 // 0x00474f20 (a player's count at mp_object+0x208c); 0x00478c60 toggles the pause (globals::mp_paused) and logs who did it
	preferences = 0x53,           // mp_send_preferences (0x004750b0); 0x00478e80
	resynch = 0x54,               // a handler but no sender: no maker found; 0x00468b70 to mp_apply_resynch (0x00478eb0), which loads the saved game it carries, keeping this machine's rules (TempRulesResynch.sav)
	un_election = 0x55,           // mp_un_election (0x0046e3c0); 0x00478fe0
	un_vote = 0x56,               // 0x00478fe0; 0x00479370 [guess: a vote in the election]
	wake_transported = 0x57,      // mp_send_wake_transported (0x00475180); 0x00479b70
	run_game = 0x58,              // mp_run_game (0x004695f0) and mp_key_down (0x0046a3e0); 0x00479bb0 (player_run_unit_orders)
	city_owner = 0x59,            // mp_send_city_owner (0x00475240); 0x00479be0
	interval = 0x5a,              // the host's step (0x00476330, mp_step_interval_of's); 0x0046f8b0's case sets MpObject::interval
	research = 0x5b,              // mp_send_research (0x00475390); 0x00479c40
	capture = 0x5c,               // mp_send_capture (0x00471370), 0x0046bf10, 0x0047aaa0; 0x00476a90
	unlock_technology = 0x5d,     // mp_unlock_technology (0x00475460); 0x00479c70
	clear_deal = 0x5e,            // mp_send_clear_deal (0x00472c10, to a player's machine and to this one); 0x004780f0 clears the diplomacy screen's offers [guess]
	check_elimination = 0x5f,     // mp_send_check_elimination (0x00475590); 0x00479cc0 (player_check_elimination)
	diplomacy = 0x60,             // mp_send_diplomacy (0x00475670); 0x00479d30
	pillage = 0x61,               // mp_send_pillage (0x00475750); 0x00479e00
	palace = 0x62,                // mp_send_palace (0x00475830); 0x00479da0
	unit_experience = 0x63,       // mp_send_unit_experience (0x00475940); 0x00479e50
	unit_status = 0x64,           // mp_send_unit_status (0x00475a60); 0x0047a1f0
	spaceship_choice = 0x65,      // mp_send_spaceship_choice (0x00475b30); 0x0047a230
	attack = 0x66,                // mp_send_attack (0x00475c20); 0x0047a440
	end_deal_item = 0x67,         // mp_send_end_deal_item (0x00475d00); 0x0047a4c0
	slot_joined = 0x68,           // mp_send_drop_player (0x00475de0); 0x00468b70 copies the player's name into its slot [guess]
	setup_ready = 0x69,           // mp_session_handle, once a machine has the game's files; mp_session_handle marks the machines up to its slot ready
	setup_records = 0x6a,         // mp_send_records (0x0048f7d0, 0x384c bytes); mp_session_handle takes every record
	request_end = 0x6b,           // mp_request_end (0x00475ec0); 0x0047a510 (game_check_victory)
	capture_city = 0x6c,          // 0x0046cf40; 0x0047a530 (player_do_capture_city)
	contacts = 0x6d,              // 0x00476330 (0x1030 bytes, every player's Player::contact); 0x0047a590 sets the first 8 of the first 8 players'
	teleport = 0x6e,              // mp_send_teleport (0x00471c20); 0x0046f8b0's case does nothing (engine_noop_argument)
	save_query = 0x6f,            // mp_session_poll (0x0048b7e0, 0x144 bytes); mp_session_handle looks for the saved game by its GUID and loads it
	save_reply = 0x70,            // mp_session_handle (to the host); mp_session_handle sends the saved game where it is missing, and the records
	landmass_rally = 0x71,        // mp_send_landmass_rally (0x00475f70); 0x0047a5f0
	alliance_peace = 0x72,        // mp_send_alliance_peace (0x00476040); 0x0047a640
	rebase = 0x73,                // mp_send_rebase (0x00476110); 0x0047a670
};

// Whether a message of `kind` goes out before the game's first steps have run
// (MpObject::started): the session's kinds. Every sender inlines this switch
// after mp_message_make, as a byte table of the kind less 9 (mp_send_hurry's
// at 0x004722a1, its table at 0x004722f0).
constexpr bool sent_before_start(MessageKind kind) {
	switch (kind) {
	case MessageKind::go:
	case MessageKind::go_reply:
	case MessageKind::unit_moved:
	case MessageKind::unit:
	case MessageKind::end_turn:
	case MessageKind::turn_begin:
	case MessageKind::latency:
	case MessageKind::chat:
	case MessageKind::audience:
	case MessageKind::audience_reply:
	case MessageKind::kind_51:
	case MessageKind::pause:
	case MessageKind::resynch: return true;
	default: return false;
	}
}

// Where mp_message_send sends a message (its first argument, which it keeps in
// the head's `to`), by the DirectPlay id that it writes to the head's `to_id`
// (0x0047b490): every player, the session's host, this machine itself, or
// the machine of a player's record (1 to 8, mp_player.h), whose id is the
// dword before the record.
enum Destination : int32_t {
	to_all = 0,    // DPNID_ALL_PLAYERS_GROUP
	to_host = -1,  // globals::mp_host_id
	to_self = -2,  // globals::mp_local_id
};

// The flag that every sender passes mp_message_send, which it keeps in the
// head's `send_flags` and passes on to SendTo (0x0049b290): DPNSEND_GUARANTEED.
inline constexpr uint32_t guaranteed = 8;

struct MessageHead {
	// The message's size in bytes, head included (0x0049aff0 takes 0 for
	// 0x28, which mp_message_make makes 0x30, the head alone).
	uint32_t size;                     // 0x00
	MessageKind kind;                  // 0x04
	// mp_message_send's: its flags, its destination, the sender's player
	// (mp_local_player_slot, 0x00495ab0) and the destination's DirectPlay id;
	// the layer's (0x0049b290): its count of messages sent and the ms since
	// it started (globals::mp_layer_started).
	uint32_t send_flags;               // 0x08
	int32_t to;                        // 0x0c
	int32_t from;                      // 0x10
	uint32_t sequence;                 // 0x14
	uint32_t sent_at;                  // 0x18
	uint32_t to_id;                    // 0x1c
	// mp_message_make's: two dwords it clears: the layer's handle of the
	// DirectPlay buffer that a received message is in, which its free hands
	// back (ReturnBuffer, 0x0049b27b) and which a block of the poll's own
	// holds none of (0x00468d1a); and one that the layer's receive
	// (0x0049b100) prints in its debug line as a four-character text [what:
	// not known];
	// the step from which it is handled, two after the sender's
	// (MpObject::step), and the ms since the sender's step began
	// (MpObject::step_began).
	uint32_t buffer;                   // 0x20
	uint32_t label;                    // 0x24
	uint32_t due_step;                 // 0x28
	uint32_t time;                     // 0x2c
	CIV3_FIELDS(size, kind, send_flags, to, from, sequence, sent_at, to_id, buffer, label, due_step, time)

	// (0x0047b480, mp_message_return) A received message's buffer given back
	// (0x0049b270, inlined); 0, or the session's error.
	uint32_t give_back();
	// (0x0049b290, mp_layer_send) `message` sent to its head's addressee with
	// its head's flags: the head's sequence and time set first.
	void send();
	// The queue's append of a received message (0x0049c640, inlined), and its
	// take (0x0049b100), which layer.cpp's handler and close share.
	void push_received();

	// (0x0047b420, mp_message_make) The head of the message at `message` made for
	// `kind` and `size` (0 for the head alone): its flags and destination as
	// given, which mp_message_send overwrites, its sender, its addressee, its
	// buffer and its label cleared, the sequence and the time left as they are, and
	// its due step and time from the network object; then `message` (the
	// network layer's 0x0049aff0, and 0x0046f640 and 0x0046f650 on mp_object,
	// inlined).
	MessageHead* make(MessageKind kind, uint32_t size, uint32_t flags, int32_t to);
};
static_assert(offsetof(MessageHead, kind) == 0x04);
static_assert(offsetof(MessageHead, to) == 0x0c);
static_assert(offsetof(MessageHead, to_id) == 0x1c);
static_assert(offsetof(MessageHead, due_step) == 0x28);
static_assert(sizeof(MessageHead) == 0x30);

inline constexpr uint32_t head_size = sizeof(MessageHead);

} // namespace civ3::net

