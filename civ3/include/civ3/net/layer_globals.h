// State shared by the game and the session layer's event handlers.
#pragma once

#include "civ3/net/layer.h"

#include <mutex>

namespace civ3::net::net_globals {

CIV3_GLOBAL(multiplayer_state, multiplayer_state, LayerState);
CIV3_GLOBAL(mp_local_id, mp_local_id, uint32_t);
CIV3_GLOBAL(mp_host_id, mp_host_id, uint32_t);
CIV3_GLOBAL(mp_bytes_sent, mp_bytes_sent, uint32_t);
CIV3_GLOBAL(mp_messages_sent, mp_messages_sent, uint32_t);
CIV3_GLOBAL(mp_bytes_received, mp_bytes_received, uint32_t);
CIV3_GLOBAL(mp_messages_received, mp_messages_received, uint32_t);
CIV3_GLOBAL(mp_received_most, mp_received_most, uint32_t);
CIV3_GLOBAL(mp_search_reply, mp_search_reply, gaddr<uint8_t>);
CIV3_GLOBAL(mp_search_reply_size, mp_search_reply_size, uint32_t);
CIV3_GLOBAL(mp_join_result, mp_join_result, uint32_t);
CIV3_GLOBAL(mp_enum_interval, mp_enum_interval, uint32_t);
CIV3_GLOBAL(mp_layer_started, mp_layer_started, uint32_t);
CIV3_GLOBAL(voice_players, voice_players, uint32_t[8]);
CIV3_GLOBAL(voice_player_count, voice_player_count, uint32_t);
CIV3_GLOBAL(voice_ready, voice_ready, uint8_t);
CIV3_GLOBAL(session_poll_ticks, mp_session_poll_ticks, uint32_t);
CIV3_GLOBAL(session_poll_once, mp_session_poll_once, uint8_t);
CIV3_GLOBAL(tech_flags, mp_tech_flags, uint8_t[0x200]);
CIV3_GLOBAL(city_flags, mp_city_flags, uint8_t[0x200]);
CIV3_GLOBAL(records_pending, mp_records_pending, uint8_t);

// The network layer's transitions coordinate with the UI's modal loops.
CIV3_GLOBAL(quit_game, quit_game, int32_t);
CIV3_GLOBAL(back_to_menu, back_to_menu, uint8_t);
CIV3_GLOBAL(turn_waiting, turn_waiting, uint8_t);
CIV3_GLOBAL(map_redraw, map_redraw, uint8_t);
CIV3_GLOBAL(keep_cursor, keep_cursor, uint8_t);
CIV3_GLOBAL(animating, animating, uint8_t);
CIV3_GLOBAL(diplomacy_form_is_open, diplomacy_form_is_open, uint8_t);
CIV3_GLOBAL(mp_espionage_pending, mp_espionage_pending, uint8_t);
CIV3_GLOBAL(mp_popup, mp_popup, gaddr<void>);
CIV3_GLOBAL(popup_running, popup_running, gaddr<void>);

CIV3_GLOBAL(mp_remark_group, mp_remark_group, gaddr<const char>);
CIV3_GLOBAL(mp_remark_return_address, mp_remark_return_address, uint32_t);

// The layer's critical sections (mp_hosts_lock 0x009afcb0, mp_received_lock
// 0x009afc98, mp_players_lock 0x009afc80): host locks stand for them, as
// nothing reads their bytes.
inline std::recursive_mutex& hosts_lock() {
	static std::recursive_mutex lock;
	return lock;
}
inline std::recursive_mutex& received_lock() {
	static std::recursive_mutex lock;
	return lock;
}
inline std::recursive_mutex& players_lock() {
	static std::recursive_mutex lock;
	return lock;
}

} // namespace civ3::net::net_globals
