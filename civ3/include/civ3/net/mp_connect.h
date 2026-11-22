// The popup of a Direct IP session's join (the global mp_connecting, which
// the static initialiser 0x0047aae0 constructs): a form, its place and the
// connect's state, as far as the join (mp_connect_direct, civ3/net/connect.cpp)
// reads and writes it. Its drawing and its poll are the lobby's (#283).
#pragma once

#include "civ3/native.h"
#include "civ3/override.h"
#include "civ3/view.h"

#include <cstdint>

namespace civ3::net {

struct MpConnectingLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x000, a Form's slots (Window::Slot)
	uint8_t pad0[0xcdc - 0x4];
	uint32_t connect_result;           // 0xcdc, the network layer's connect's (0x0049af20)
	uint8_t pad1[0xce8 - 0xce0];
	// The joins tried, whose parity chooses the connect's port, 0x8fe or
	// 0x8ff (0x0049af20).
	int32_t attempts;                  // 0xce8
	uint8_t connected;                 // 0xcec
	uint8_t cancelled;                 // 0xced [guess: the popup's button]
};
static_assert(offsetof(MpConnectingLayout, connect_result) == 0xcdc);
static_assert(offsetof(MpConnectingLayout, attempts) == 0xce8);
static_assert(offsetof(MpConnectingLayout, connected) == 0xcec);
static_assert(offsetof(MpConnectingLayout, cancelled) == 0xced);

struct MpConnecting : View<MpConnecting, MpConnectingLayout> {
	using View::View;
	CIV3_FIELDS(vtable, connect_result, attempts, connected, cancelled)
};

// (0x0049c600, dplay_cancel_connect) The peer's pending connect cancelled:
// IDirectPlay8Peer::CancelAsyncOperation(0, DPNCANCEL_CONNECT). Its HRESULT,
// which the callers ignore.
uint32_t cancel_connect(rc::Cpu& c);
// (0x0047aea0, mp_connect_direct) The session at `address` joined as `name`
// (the records emptied first), "IP is <address>, name is <name>" appended to
// IPLogfile.txt, and the popup run until the connect ends it. Where it did
// not connect and nobody cancelled, the connect cancelled and the join tried
// again, on the other port, until one of them; the connect cancelled after a
// cancel too. Whether it connected.
uint8_t connect_direct(rc::Cpu& c, MpConnecting self, gaddr<const char> name, gaddr<const char> address);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::connect_direct, mp_connect_direct);
CIV3_NATIVE(cdecl, civ3::net::cancel_connect, dplay_cancel_connect);
