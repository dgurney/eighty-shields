// The lobby's peer operations and the callback delivered by peer_think.
#pragma once

#include "civ3/guest/code.h"

namespace civ3::gamespy {

using ConnectCallback = Code<void(uint32_t, int32_t, gaddr<void>)>;

uint32_t peer_initialize(gaddr<void> callbacks);
uint32_t peer_set_title(uint32_t peer, gaddr<const char>, gaddr<const char>, gaddr<const char>, gaddr<const char>, uint32_t, gaddr<void>, gaddr<void>);
uint32_t peer_connect(uint32_t peer, gaddr<const char> nick, uint32_t profile_id, uint32_t nick_error, ConnectCallback callback, gaddr<void> param, uint32_t blocking);
uint32_t peer_think(uint32_t peer);
uint32_t peer_is_connected(uint32_t peer);
uint32_t peer_shutdown(uint32_t peer);

} // namespace civ3::gamespy

