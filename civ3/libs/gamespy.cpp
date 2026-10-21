// The GameSpy SDK, statically linked into both releases, which is dropped
// rather than rewritten (tools/recomp/libraries.py, docs/re/multiplayer.md):
// GameSpy's servers are gone, and LAN games are DirectPlay's. These are the
// entries that game code reaches; the others are behind a peer that never
// connects, and trap (tools/recomp/data/areas.toml).
//
// Steam's exe has only the query reporting of its staging screen: qr_init
// succeeds wherever a UDP socket binds, as the master server's name lookup
// ignores failure, so it succeeds here with a reporter that nobody queries.
// Its peer object is never created, so its peer functions are never reached.
//
// GOG's lobby connects to GameSpy on entry, Internet or LAN: peerInitialize
// and peerSetTitle succeed without a network, peerConnect fails at the
// chat server's name lookup and reports it on the next peerThink, which the
// "connecting" popup calls; the lobby then shows GAMESPY_WIN_FAILED and
// lists the LAN's games. The same happens here, without the SDK's work.
// peerSetTitle's pinger reseeds the C runtime's rand with
// srand(GetTickCount()) where it binds its UDP port, which it does on
// Windows but not under the HLE; that reseed is left out, as nothing needs
// it (docs/re/rand.md).

#include "civ3/override.h"

#include <utility>

namespace {

// What peerInitialize returns: a peer that the game only passes back and
// tests for 0, and that nothing reads through.
constexpr uint32_t peer_handle = 1;

// The connect that peerConnect started, whose failure the next peerThink
// reports to its callback, as the SDK does.
struct PendingConnect {
	uint32_t peer = 0, callback = 0, param = 0;
};
PendingConnect pending;

} // namespace

// qr_init(&qrec, ip, base port, game name, secret key, the four query
// callbacks, user data): 0 for success. The record is the SDK's, which the
// game only passes back to qr_think, qr_send_statechanged and qr_shutdown.
CIV3_CDECL(gamespy_qr_init) {
	if (A(0)) rc::wr32(c.mem, A(0), 0);
	return 0;
}

// qr_think(qrec): answers queries that never come, and sends heartbeats to
// a master server that is gone.
CIV3_CDECL(gamespy_qr_think) {
	(void)c;
	return 0;
}

// qr_send_statechanged(qrec): a heartbeat to the master server.
CIV3_CDECL(gamespy_qr_send_statechanged) {
	(void)c;
	return 0;
}

// qr_shutdown(qrec).
CIV3_CDECL(gamespy_qr_shutdown) {
	(void)c;
	return 0;
}

// ptTrackUsage(user ID, game ID, version, subscriber count, blocking): an
// HTTP request to GameSpy, which fails; the staging screen ignores the
// result.
CIV3_CDECL(gamespy_pt_track_usage) {
	(void)c;
	return 0;
}

// peerInitialize(callbacks): the peer.
CIV3_CDECL(gamespy_peer_initialize) {
	(void)c;
	pending = {};
	return peer_handle;
}

// peerSetTitle(peer, title, secret key, ...): 1 for success.
CIV3_CDECL(gamespy_peer_set_title) {
	(void)c;
	return 1;
}

// peerConnect(peer, nick, profile ID, nick error callback, connect
// callback, param, blocking). The game connects without blocking.
CIV3_CDECL(gamespy_peer_connect) {
	pending = {A(0), A(4), A(5)};
	return 0;
}

// peerThink(peer): reports the failed connect, as callback(peer, success =
// 0, param); the game's callback reads only `success`.
CIV3_CDECL(gamespy_peer_think) {
	if (pending.callback && pending.peer == A(0)) {
		const PendingConnect p = std::exchange(pending, {});
		civ3::call_indirect(c, p.callback, {p.peer, 0, p.param});
	}
	return 0;
}

// peerIsConnected(peer).
CIV3_CDECL(gamespy_peer_is_connected) {
	(void)c;
	return 0;
}

// peerShutdown(peer).
CIV3_CDECL(gamespy_peer_shutdown) {
	(void)c;
	pending = {};
	return 0;
}
