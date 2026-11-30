// The network layer's state shared across files and layers.
#pragma once

#include "civ3/net/image_strings.h"
#include "civ3/net/layer.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/poll.h"

namespace civ3 {

// One object, zero-filled before the game starts and never constructed as a
// whole (the start-up constructs its members where the original does);
// each member is named after its original symbol and registered under its
// address.
struct NetworkState {
	net::LayerState multiplayer_state;
	uint32_t mp_local_id;
	uint32_t mp_host_id;
	uint32_t mp_bytes_sent;
	uint32_t mp_messages_sent;
	uint32_t mp_bytes_received;
	uint32_t mp_messages_received;
	uint8_t* mp_search_reply;
	uint32_t mp_search_reply_size;
	uint32_t mp_enum_interval;
	uint32_t mp_layer_started;
	uint8_t mp_tech_flags[0x200];
	net::MessageDeque mp_received;
	net::HostList mp_hosts;
	net::MpAbandons mp_abandons;
	MpObject mp_object;
	MpPlayers mp_players_state;
	FixedString<0x104> mp_slot_names[mp_setup::slots];
	uint32_t mp_slot_words[2][mp_setup::slots];
	mp_setup::MpSetup mp_setup;
	mp_player::Record mp_player_record_base[mp_player::count];
	const char* mp_remark_group;
	// The network layer's transitions coordinate with the UI's modal loops.
	uint8_t back_to_menu;
	uint8_t mp_join_pending;
	uint8_t mp_join_direct;
	FixedString<0x104> mp_join_connect;
	FixedString<0x104> mp_join_name;
	FixedString<0x104> mp_join_address;
	int32_t mp_join_type;
};
inline detail::Unconstructed<NetworkState> network_state_storage;
inline NetworkState& network_state = network_state_storage.value;

} // namespace civ3

namespace civ3::net {

CIV3_SHARED(multiplayer_state, network_state, multiplayer_state, LayerState);
CIV3_SHARED(mp_local_id, network_state, mp_local_id, uint32_t);
CIV3_SHARED(mp_host_id, network_state, mp_host_id, uint32_t);
CIV3_SHARED(mp_bytes_sent, network_state, mp_bytes_sent, uint32_t);
CIV3_SHARED(mp_messages_sent, network_state, mp_messages_sent, uint32_t);
CIV3_SHARED(mp_bytes_received, network_state, mp_bytes_received, uint32_t);
CIV3_SHARED(mp_messages_received, network_state, mp_messages_received, uint32_t);
CIV3_SHARED(mp_search_reply, network_state, mp_search_reply, uint8_t*);
CIV3_SHARED(mp_search_reply_size, network_state, mp_search_reply_size, uint32_t);
CIV3_SHARED(mp_enum_interval, network_state, mp_enum_interval, uint32_t);
CIV3_SHARED(mp_layer_started, network_state, mp_layer_started, uint32_t);
CIV3_SHARED(mp_tech_flags, network_state, mp_tech_flags, uint8_t[0x200]);
CIV3_SHARED(the_received_messages, network_state, mp_received, MessageDeque);
CIV3_SHARED(the_host_list, network_state, mp_hosts, HostList);
CIV3_SHARED(the_mp_abandons, network_state, mp_abandons, MpAbandons);

} // namespace civ3::net

namespace civ3 {

CIV3_SHARED(the_mp_object, network_state, mp_object, MpObject);
CIV3_GLOBAL_PART(mp_animation_queues, mp_animation_queues, mp::Queues, &(the_mp_object().animation_queues));
CIV3_GLOBAL_PART(mp_attacks, mp_attacks, UnitIdList, &(the_mp_object().attacks));
CIV3_GLOBAL_PART(mp_city_flags, mp_city_flags, uint8_t[0x200], &(the_mp_object().city_flags));
CIV3_GLOBAL_PART(mp_meetings, mp_meetings, net::MpMeetings, &(the_mp_object().meetings));
CIV3_GLOBAL_PART(mp_paused, mp_paused, uint8_t, &(the_mp_object().paused));
CIV3_GLOBAL_PART(mp_pending_deal, mp_pending_deal, net::MpPendingDeal, &(the_mp_object().pending_deal));
CIV3_GLOBAL_PART(mp_player_marks, mp_player_marks, uint8_t[9], &(the_mp_object().player_marks));
CIV3_GLOBAL_PART(mp_running, mp_running, uint8_t, &(the_mp_object().running));
CIV3_GLOBAL_PART(mp_turn_done, mp_turn_done, uint8_t[9], &(the_mp_object().turn_done));
CIV3_GLOBAL_PART(mp_turn_player, mp_turn_player, int32_t, &(the_mp_object().turn_player));
CIV3_GLOBAL_PART(mp_waiting, mp_waiting, uint8_t, &(the_mp_object().waiting));
CIV3_SHARED(the_mp_players, network_state, mp_players_state, MpPlayers);

} // namespace civ3

namespace civ3::mp_setup {

CIV3_SHARED(slot_names, network_state, mp_slot_names, FixedString<0x104>[slots]);
CIV3_SHARED(slot_words, network_state, mp_slot_words, uint32_t[2][slots]);
CIV3_SHARED(the_mp_setup, network_state, mp_setup, MpSetup);
CIV3_GLOBAL_PART(mp_load_path, mp_load_path, int8_t, &(the_mp_setup().load_path));
CIV3_GLOBAL_PART(mp_session_address, mp_session_address, FixedString<0x100>, &(the_mp_setup().session_address));

} // namespace civ3::mp_setup

namespace civ3::mp_player {

CIV3_SHARED(player_records, network_state, mp_player_record_base, Record[count]);

} // namespace civ3::mp_player

namespace civ3::image_strings {

CIV3_SHARED_INIT(mp_remark_group, network_state, mp_remark_group, const char*, str_mp_remark_group_text.ptr());

} // namespace civ3::image_strings

namespace civ3::net::net_globals {

CIV3_SHARED(back_to_menu, network_state, back_to_menu, uint8_t);

} // namespace civ3::net::net_globals

namespace civ3::mp_setup {

// The slots emptied: the name and the two words.
inline void clear_slots() {
	for (uint32_t k = 0; k < slots; ++k) {
		slot_names()[k][0] = 0;
		slot_words()[0][k] = 0;
		slot_words()[1][k] = 0;
	}
}


// strcpy of a name into slot k's: a name of 0x104 bytes, the most the layer
// carries and a record's name holds, puts its NUL on the next slot's name,
// or past the last slot's on the low byte of slot_words' first word.
inline void slot_name_set(uint32_t k, std::string_view name) {
	FixedString<0x104>& to = slot_names()[static_cast<int32_t>(k)];
	if (name.size() < to.capacity) {
		to.assign(name);
		return;
	}
	to.assign_n(name, to.capacity);
	if (k + 1 < slots)
		slot_names()[static_cast<int32_t>(k + 1)][0] = 0;
	else
		slot_words()[0][0] = slot_words()[0][0] & ~0xffu;
}
} // namespace civ3::mp_setup

namespace civ3::mp_player {

inline Record* record(uint32_t k) { return &player_records()[static_cast<int32_t>(k)]; }

// The machine's DirectPlay id, the player it plays and its setup slot.
inline uint32_t id_of(int32_t k) { return record(static_cast<uint32_t>(k))->id; }
inline int32_t player_of(int32_t k) { return record(static_cast<uint32_t>(k))->player; }
inline int32_t slot_of(int32_t k) { return record(static_cast<uint32_t>(k))->slot; }

// The record (1 to 8) of the machine that plays `player`: the first with
// the player and an id, or 9, past them, where none has both (the senders'
// loop, mp_send_clear_deal's at 0x00472c32).
inline int32_t machine_of(int32_t player) {
	uint32_t k = 1;
	for (; k <= machines; ++k) {
		Record* candidate = record(k);
		if (candidate->player == player && candidate->id) break;
	}
	return static_cast<int32_t>(k);
}

// This machine's record (mp_local_player_slot, 0x00495ab0, which most of its
// callers inline): the screen player's where the network object finds no
// machine's (MpObject::unknown_1c), else the first of 1 to 8 whose id is this
// machine's (the network layer's getter of globals::mp_local_id, 0x0049a340,
// which each step of the loop calls), or 0.
inline int32_t local_slot() {
	if (!the_mp_object().unknown_1c) return game::the_interface().screen_player();
	const uint32_t local = net::mp_local_id();
	for (uint32_t k = 1; k <= machines; ++k)
		if (record(k)->id == local) return static_cast<int32_t>(k);
	return 0;
}

} // namespace civ3::mp_player

namespace civ3::net {

// Parts of the multiplayer object.
inline MpMeetings* the_meetings() { return &the_mp_object().meetings; }
inline MpPendingDeal* the_pending_deal() { return &the_mp_object().pending_deal; }

} // namespace civ3::net

namespace civ3 {
CIV3_SHARED(mp_join_pending, network_state, mp_join_pending, uint8_t);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(mp_join_direct, network_state, mp_join_direct, uint8_t);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(mp_join_connect, network_state, mp_join_connect, FixedString<0x104>);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(mp_join_name, network_state, mp_join_name, FixedString<0x104>);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(mp_join_address, network_state, mp_join_address, FixedString<0x104>);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(mp_join_type, network_state, mp_join_type, int32_t);
} // namespace civ3
