// The lobby's peer operations and the callback delivered by peer_think.
#pragma once

#include "civ3/guest/code.h"

namespace civ3::gamespy {

using ConnectCallback = Code<void(uint32_t, int32_t, gaddr<void>)>;

uint32_t peer_initialize(rc::Cpu& c, gaddr<void> callbacks);
uint32_t peer_set_title(rc::Cpu& c, uint32_t peer, gaddr<const char>, gaddr<const char>,
                        gaddr<const char>, gaddr<const char>, uint32_t, gaddr<void>, gaddr<void>);
uint32_t peer_connect(rc::Cpu& c, uint32_t peer, gaddr<const char> nick, uint32_t profile_id,
                      uint32_t nick_error, ConnectCallback callback, gaddr<void> param, uint32_t blocking);
uint32_t peer_think(rc::Cpu& c, uint32_t peer);
uint32_t peer_is_connected(rc::Cpu& c, uint32_t peer);
uint32_t peer_shutdown(rc::Cpu& c, uint32_t peer);

} // namespace civ3::gamespy

CIV3_NATIVE(cdecl, civ3::gamespy::peer_initialize, gamespy_peer_initialize);
CIV3_NATIVE(cdecl, civ3::gamespy::peer_set_title, gamespy_peer_set_title);
CIV3_NATIVE(cdecl, civ3::gamespy::peer_connect, gamespy_peer_connect);
CIV3_NATIVE(cdecl, civ3::gamespy::peer_think, gamespy_peer_think);
CIV3_NATIVE(cdecl, civ3::gamespy::peer_is_connected, gamespy_peer_is_connected);
CIV3_NATIVE(cdecl, civ3::gamespy::peer_shutdown, gamespy_peer_shutdown);
