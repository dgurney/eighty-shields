// GameSpy SDK stubs for the multiplayer lobby. GameSpy servers are gone and LAN
// games use DirectPlay, so peer_connect always reports failure on the next peer_think
// to let the lobby fall through to LAN discovery.

#include "civ3/libs/gamespy.h"

#include <utility>

using civ3::gaddr;

using civ3::gamespy::ConnectCallback;

namespace {

constexpr uint32_t peer_handle = 1;

struct PendingConnect {
	uint32_t peer = 0;
	ConnectCallback callback = nullptr;
	gaddr<void> param{};
};
PendingConnect pending;

} // namespace

uint32_t civ3::gamespy::peer_initialize(gaddr<void>) {
	pending = {};
	return peer_handle;
}

uint32_t civ3::gamespy::peer_set_title(uint32_t, gaddr<const char>, gaddr<const char>, gaddr<const char>, gaddr<const char>, uint32_t, gaddr<void>, gaddr<void>) {
	return 1;
}

uint32_t civ3::gamespy::peer_connect(uint32_t peer, gaddr<const char>, uint32_t, uint32_t, ConnectCallback callback, gaddr<void> param, uint32_t) {
	pending = {peer, callback, param};
	return 0;
}

uint32_t civ3::gamespy::peer_think(uint32_t peer) {
	if (pending.callback && pending.peer == peer) {
		const PendingConnect p = std::exchange(pending, {});
		p.callback(p.peer, 0, p.param);
	}
	return 0;
}

uint32_t civ3::gamespy::peer_is_connected(uint32_t) {
	return 0;
}

uint32_t civ3::gamespy::peer_shutdown(uint32_t) {
	pending = {};
	return 0;
}

