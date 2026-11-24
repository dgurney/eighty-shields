#pragma once

#include "civ3/guest/native.h"

namespace civ3::net {

bool is_multiplayer(rc::Cpu& c);
bool is_multiplayer_host(rc::Cpu& c);
bool is_single_player(rc::Cpu& c);

} // namespace civ3::net

CIV3_NATIVE(cdecl, civ3::net::is_multiplayer, is_multiplayer);
CIV3_NATIVE(cdecl, civ3::net::is_multiplayer_host, is_multiplayer_host);
CIV3_NATIVE(cdecl, civ3::net::is_single_player, is_single_player);
