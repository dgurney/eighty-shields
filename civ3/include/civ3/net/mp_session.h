// The network game's staging screen (the global mp_session, a form of
// vtable 0x00667540 that 0x00496010 constructs): the players' slots, the
// setup's choices, its log of lines, and what it has still to send each
// machine, as far as the setup's messages and transfers read and write it
// (civ3/net/setup_*.cpp). Its slots' widgets and drawing belong to
// mp_setup_screen.
#pragma once

#include "civ3/net/mp_setup.h"
#include "civ3/net/state.h"
#include "civ3/net/mp_player.h"
#include "civ3/ui/mp_setup_screen.h"

namespace civ3::net {

// The screen's results (`result`), which MpSession::run_session returns as the
// screen's modal loop ends (Window::end_modal_slot): the game started, this
// machine dropped, the host gone, the session full, another version.
enum SessionResult : int32_t { started = 1, kicked = 2, host_left = 3, full = 4, bad_version = 5 };

using ::civ3::MpSession;

} // namespace civ3::net
