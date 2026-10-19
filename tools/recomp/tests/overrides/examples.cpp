// Test-only hand-written functions (overrides.toml beside this file): small
// game functions that read and write named globals, call guest function
// pointers and call imports, built into the tester only.

#include "civ3/override.h"

// The new handler gets the size that failed to allocate; a nonzero result
// means it freed memory and the allocation is retried.
CIV3_CDECL(_callnewh) {
	const uint32_t handler = rc::rd32(c.mem, civ3::globals::_pnhHeap);
	return handler && civ3::call_indirect(c, handler, {A(0)}) ? 1 : 0;
}

namespace {

constexpr uint32_t cancel_async_operation = 0x14; // IDirectPlay8Peer's vtable
constexpr uint32_t dpncancel_connect = 1;

} // namespace

// IDirectPlay8Peer::CancelAsyncOperation(0, DPNCANCEL_CONNECT); returns its
// HRESULT, which the callers ignore.
CIV3_CDECL(dplay_cancel_connect) {
	const uint32_t peer = rc::rd32(c.mem, civ3::globals::dplay_peer);
	const uint32_t method = rc::rd32(c.mem, rc::rd32(c.mem, peer) + cancel_async_operation);
	return civ3::call_indirect(c, method, {peer, 0, dpncancel_connect});
}

// The original sets only al (`sete cl; mov al, cl`): the rest of eax is the
// method's result.
CIV3_CDECL(virtual_c8_is_10) {
	const uint32_t r = civ3::call_virtual(c, c.ecx, 0xC8);
	return (r & 0xFFFFFF00u) | (r == 10);
}
