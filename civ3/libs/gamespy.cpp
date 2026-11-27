// The GameSpy SDK, statically linked into the exe, which is dropped
// rather than rewritten (tools/tester/crates/recomp/src/libraries.rs):
// GameSpy's servers are gone, and LAN games are DirectPlay's. These are the
// entries that game code reaches; the others are behind a peer that never
// connects, and trap (tools/tester/data/areas.toml).
//
// The staging screen's query reporting, qr_init, succeeds wherever a UDP
// socket binds, as the master server's name lookup ignores failure, so it
// succeeds here with a reporter that nobody queries.
//
// The lobby connects to GameSpy on entry, Internet or LAN: peerInitialize
// and peerSetTitle succeed without a network, peerConnect fails at the
// chat server's name lookup and reports it on the next peerThink, which the
// "connecting" popup calls; the lobby then shows GAMESPY_WIN_FAILED and
// lists the LAN's games. The same happens here, without the SDK's work.
// peerSetTitle's pinger reseeds the C runtime's rand with
// srand(GetTickCount()) where it binds its UDP port, which it does on
// Windows but not under the HLE; that reseed is left out, as nothing needs
// it.

#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/libs/gamespy.h"

#include <utility>

using civ3::deref;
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

// qr_init(&qrec, ip, base port, game name, secret key, the four query
// callbacks, user data): 0 for success. The record is the SDK's, which the
// game only passes back to qr_think, qr_send_statechanged and qr_shutdown.
uint32_t gamespy_qr_init(gaddr<uint32_t> record, gaddr<const char>, uint32_t, gaddr<const char>, gaddr<const char>, uint32_t, uint32_t, uint32_t, uint32_t, gaddr<void>) {
	if (civ3::Bytes(record)) deref(record) = 0;
	return 0;
}

// qr_think(qrec): answers queries that never come, and sends heartbeats to
// a master server that is gone.
uint32_t gamespy_qr_think(uint32_t) {
	return 0;
}

// qr_send_statechanged(qrec): a heartbeat to the master server.
uint32_t gamespy_qr_send_statechanged(uint32_t) {
	return 0;
}

// qr_shutdown(qrec).
uint32_t gamespy_qr_shutdown(uint32_t) {
	return 0;
}

// ptTrackUsage(user ID, game ID, version, subscriber count, blocking): an
// HTTP request to GameSpy, which fails; the staging screen ignores the
// result.
uint32_t gamespy_pt_track_usage(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
	return 0;
}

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

