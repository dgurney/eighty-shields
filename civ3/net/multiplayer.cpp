// What game code asks of the network layer: whether a multiplayer game is on
// and whether this machine hosts it, from the layer's state. Hot seat and
// PBEM games host a session only from their setup to Launch, where game_start
// closes it (civ3/ui/front_end.cpp, mp_host_end, 0x0047b520, whose mp_close,
// 0x00499940, sets the state to none at 0x00499c3a): while they are played
// these are false, as in a single-player game. The hotseat golden session
// shows it: its battle runs fighter_fight, and none of fighter_fight's calls
// behind is_multiplayer.

#include "civ3/net/mp_player.h"
#include "civ3/guest/override.h"

namespace {

// civ3::globals::multiplayer_state.
enum State : uint32_t {
	none = 0,    // the network layer is not set up (single player)
	idle = 1,    // set up, in no session
	hosting = 2, // in IDirectPlay8Peer::Host
	joining = 3, // in IDirectPlay8Peer::Connect
	host = 4,    // the session's host
	client = 5,  // in another machine's session
	closing = 6, // being shut down
};

uint32_t state(const rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::multiplayer_state); }

} // namespace

CIV3_CDECL(is_multiplayer) {
	const uint32_t s = state(c);
	return s == host || s == client;
}

// The host counts from the call to Host on, while is_multiplayer counts a
// session only once Host or Connect has returned.
CIV3_CDECL(is_multiplayer_host) {
	const uint32_t s = state(c);
	return s == host || s == hosting;
}

// The original calls is_multiplayer and inverts al; that returns 0 or 1, so
// the inverted al is the whole of eax.
CIV3_CDECL(is_single_player) { return civ3::call(c, civ3_is_multiplayer) == 0; }

namespace civ3::net {

void player_record_reset(rc::Cpu& c, mp_player::Record self) {
	(void)c;
	self.reset();
}

} // namespace civ3::net

CIV3_ADAPTER(mp_player_record_reset, civ3::net::player_record_reset);
