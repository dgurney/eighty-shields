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

// The low-level I/O handles are in blocks of 32 ioinfo entries of 0x24
// bytes, with the entry's critical section at 0xC.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_lock = 0xC;

} // namespace

// Returns what LeaveCriticalSection leaves in eax, as the original does. The
// handle's block index is an arithmetic shift, as in the original (`sar`).
CIV3_CDECL(_unlock_fhandle) {
	const uint32_t fh = A(0);
	const uint32_t block = static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
	const uint32_t entries = rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * block);
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection,
	                         {entries + (fh & 31) * ioinfo_size + ioinfo_lock});
}

namespace {

// The lock-table, exit, heap and signal locks (MSVC 6's _LOCKTAB_LOCK,
// _EXIT_LOCK1, _HEAP_LOCK and _SIGNAL_LOCK), in the original's order.
constexpr uint32_t static_locks[] = {0x11, 0xD, 9, 1};

} // namespace

// Returns what the last InitializeCriticalSection leaves in eax, as the
// original does.
CIV3_CDECL(_mtinitlocks) {
	uint32_t r = 0;
	for (const uint32_t lock : static_locks)
		r = civ3::call_import(c, civ3::imports::InitializeCriticalSection,
		                      {rc::rd32(c.mem, civ3::globals::_locktable + 4 * lock)});
	return r;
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
