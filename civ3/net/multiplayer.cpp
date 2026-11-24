// What game code asks of the network layer: whether a multiplayer game is on
// and whether this machine hosts it, from the layer's state. Hot seat and
// PBEM games host a session only from their setup to Launch, where game_start
// closes it (civ3/ui/front_end.cpp, mp_host_end, 0x0047b520, whose mp_close,
// 0x00499940, sets the state to none at 0x00499c3a): while they are played
// these are false, as in a single-player game. The hotseat golden session
// shows it: its battle runs fighter_fight, and none of fighter_fight's calls
// behind is_multiplayer.

#include "civ3/net/mp_player.h"
#include "civ3/net/layer.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/override.h"

namespace {

CIV3_GLOBAL(session_state, multiplayer_state, civ3::net::LayerState);

} // namespace

bool civ3::net::is_multiplayer(rc::Cpu& c) {
	const civ3::net::LayerState state = session_state(c);
	return state == civ3::net::layer_host || state == civ3::net::layer_joined;
}

// The host counts from the call to Host on, while is_multiplayer counts a
// session only once Host or Connect has returned.
bool civ3::net::is_multiplayer_host(rc::Cpu& c) {
	const civ3::net::LayerState state = session_state(c);
	return state == civ3::net::layer_host || state == civ3::net::layer_hosting;
}

// The original calls is_multiplayer and inverts al.
bool civ3::net::is_single_player(rc::Cpu& c) { return !civ3::direct<is_multiplayer>(c); }

CIV3_ADAPTER(is_multiplayer, civ3::net::is_multiplayer);
CIV3_ADAPTER(is_multiplayer_host, civ3::net::is_multiplayer_host);
CIV3_ADAPTER(is_single_player, civ3::net::is_single_player);

namespace civ3::net {

void player_record_reset(rc::Cpu& c, mp_player::Record self) {
	(void)c;
	self.reset();
}

} // namespace civ3::net

CIV3_ADAPTER(mp_player_record_reset, civ3::net::player_record_reset);
