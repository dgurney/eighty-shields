// The GameSpy SDK's peer functions that the lobby calls. The original
// statically links the SDK; it is not rewritten, because GameSpy's servers
// are gone and LAN games are DirectPlay's.
//
// The lobby connects to GameSpy on entry, Internet or LAN: peerInitialize
// and peerSetTitle succeed without a network, peerConnect fails at the
// chat server's name lookup and reports it on the next peerThink, which the
// "connecting" popup calls; the lobby then shows GAMESPY_WIN_FAILED and
// lists the LAN's games. The same happens here, without the SDK's work.
// peerSetTitle's pinger reseeds the C runtime's rand with
// srand(GetTickCount()) where it binds its UDP port; that reseed is left
// out, as nothing needs it.
//
// The staging room's query reporting (qr_init, qr_think,
// qr_send_statechanged, qr_shutdown) and ptTrackUsage are not here: only
// the staging room calls them, and the lobby never opens it
// (civ3/include/civ3/ui/gamespy_staging.h).

#include "civ3/libs/gamespy.h"

#include <utility>

using civ3::gaddr;

using civ3::gamespy::ConnectCallback;

namespace {

// What peerInitialize returns: a peer that the game only passes back and
// tests for 0, and that nothing reads through.
constexpr uint32_t peer_handle = 1;

// The connect that peerConnect started, whose failure the next peerThink
// reports to its callback, as the SDK does.
struct PendingConnect {
	uint32_t peer = 0;
	ConnectCallback callback = nullptr;
	gaddr<void> param{};
};
PendingConnect pending;

} // namespace

// peerInitialize(callbacks): the peer.
uint32_t civ3::gamespy::peer_initialize(gaddr<void>) {
	pending = {};
	return peer_handle;
}

// peerSetTitle(peer, title, secret key, ...): 1 for success.
uint32_t civ3::gamespy::peer_set_title(uint32_t, gaddr<const char>, gaddr<const char>, gaddr<const char>, gaddr<const char>, uint32_t, gaddr<void>, gaddr<void>) {
	return 1;
}

// peerConnect(peer, nick, profile ID, nick error callback, connect
// callback, param, blocking). The game connects without blocking.
uint32_t civ3::gamespy::peer_connect(uint32_t peer, gaddr<const char>, uint32_t, uint32_t, ConnectCallback callback, gaddr<void> param, uint32_t) {
	pending = {peer, callback, param};
	return 0;
}

// peerThink(peer): reports the failed connect, as callback(peer, success =
// 0, param); the game's callback reads only `success`.
uint32_t civ3::gamespy::peer_think(uint32_t peer) {
	if (pending.callback && pending.peer == peer) {
		const PendingConnect p = std::exchange(pending, {});
		p.callback(p.peer, 0, p.param);
	}
	return 0;
}

// peerIsConnected(peer).
uint32_t civ3::gamespy::peer_is_connected(uint32_t) {
	return 0;
}

// peerShutdown(peer).
uint32_t civ3::gamespy::peer_shutdown(uint32_t) {
	pending = {};
	return 0;
}

