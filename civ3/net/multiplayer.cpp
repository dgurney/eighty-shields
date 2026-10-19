// What game code asks of the network layer: whether a multiplayer game is on
// and whether this machine hosts it, from the layer's state
// (docs/re/multiplayer.md). Hot seat and PBEM games host a session too, so
// they are multiplayer games here.

#include "civ3/override.h"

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
// the inverted al is the whole of eax. The call leaves its return address
// in the frame.
CIV3_CDECL(is_single_player) {
	return civ3::call(c, civ3_is_multiplayer, {}, civ3::entries::is_single_player + 0x5) == 0;
}
