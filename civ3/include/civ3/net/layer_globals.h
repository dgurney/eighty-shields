// State shared by the game and the session layer's event handlers.
#pragma once

#include "civ3/net/layer.h"

#include <mutex>

namespace civ3 {
struct Popup;
}

namespace civ3::net::net_globals {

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
