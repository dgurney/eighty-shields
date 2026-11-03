// The C runtime's per-thread data and locks (MSVC 6, multithreaded), which
// the hand-written runtime functions call: rand's state and errno are in a
// thread's block, and the stdio functions and atexit lock. Their set-up at
// startup (_mtinit, _mtinitlocks) stays recompiled.
//
// Each thread's data block (_tiddata, 0x74 bytes) stays in guest memory, in
// the TLS slot the runtime allocates at startup: rand's state, strtok's
// position and errno live in it, and other threads, the deterministic mode
// and the state hashes see it as they see the original's. The critical
// sections are the HLE's, reached through the import table as the original
// reaches them.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(calloc);
CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_RECOMPILED(_amsg_exit);
CIV3_HAND_WRITTEN(_initptd);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);

namespace {

// The block's fields that the runtime sets here.
constexpr uint32_t ptd_size = 0x74;
constexpr uint32_t tid = 0, thandle = 4, holdrand = 0x14, pxcptacttab = 0x50;
// Runtime errors for _amsg_exit: _RT_THREAD (no data block for the thread)
// and _RT_LOCK (no memory for a critical section).
constexpr uint32_t rt_thread = 0x10, rt_lock = 0x11;
// The lock that guards the lock table (_LOCKTAB_LOCK), and the size of a
// CRITICAL_SECTION.
constexpr uint32_t locktab_lock = 0x11, critical_section_size = 0x18;
uint32_t tls_index(const rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::__tlsindex); }

uint32_t lock_slot(uint32_t n) { return civ3::globals::_locktable + 4 * n; }

// A new thread's block, once it is in its TLS slot: the thread's id, and no
// handle (the runtime's _beginthread would set one).
void own_block(rc::Cpu& c, uint32_t ptd) {
	civ3::call(c, civ3__initptd, {ptd});
	const uint32_t id = civ3::call_indirect(c, rc::rd32(c.mem, civ3::imports::GetCurrentThreadId));
	rc::wr32(c.mem, ptd + thandle, 0xFFFFFFFFu);
	rc::wr32(c.mem, ptd + tid, id);
}

} // namespace

// Returns the block, as the original leaves it in eax.
CIV3_CDECL(_initptd) {
	const uint32_t ptd = A(0);
	rc::wr32(c.mem, ptd + pxcptacttab, civ3::globals::_XcptActTab);
	rc::wr32(c.mem, ptd + holdrand, 1);
	return ptd;
}

// The calling thread's block, allocated on its first call. A thread that
// cannot have one is a runtime error. The last error is kept, as callers
// such as rand are called between a failing Win32 call and GetLastError.
CIV3_CDECL(_getptd) {
	const auto import = [&](uint32_t slot, std::initializer_list<uint32_t> args = {}) {
		return civ3::call_indirect(c, rc::rd32(c.mem, slot), args);
	};
	const uint32_t error = import(civ3::imports::GetLastError);
	uint32_t ptd = import(civ3::imports::TlsGetValue, {tls_index(c)});
	if (!ptd) {
		ptd = civ3::call(c, civ3_calloc, {1, ptd_size});
		if (ptd && import(civ3::imports::TlsSetValue, {tls_index(c), ptd})) own_block(c, ptd);
		else civ3::call(c, civ3__amsg_exit, {rt_thread});
	}
	import(civ3::imports::SetLastError, {error});
	return ptd;
}

// A lock's critical section is made on its first use, under the lock-table
// lock. Another thread may make it first, while this one allocates or waits
// for the lock-table lock: then the new one is freed. Returns what
// EnterCriticalSection leaves in eax, as the original does.
CIV3_CDECL(_lock) {
	const uint32_t slot = lock_slot(A(0));
	if (!rc::rd32(c.mem, slot)) {
		const uint32_t section = civ3::call(c, civ3_malloc, {critical_section_size});
		if (!section) civ3::call(c, civ3__amsg_exit, {rt_lock});
		civ3::call(c, civ3__lock, {locktab_lock});
		if (!rc::rd32(c.mem, slot)) {
			civ3::call_indirect(c, rc::rd32(c.mem, civ3::imports::InitializeCriticalSection), {section});
			rc::wr32(c.mem, slot, section);
		} else {
			civ3::call(c, civ3_free, {section});
		}
		civ3::call(c, civ3__unlock, {locktab_lock});
	}
	return civ3::call_indirect(c, rc::rd32(c.mem, civ3::imports::EnterCriticalSection),
	                           {rc::rd32(c.mem, slot)});
}

// Returns what LeaveCriticalSection leaves in eax, as the original does.
CIV3_CDECL(_unlock) {
	return civ3::call_indirect(c, rc::rd32(c.mem, civ3::imports::LeaveCriticalSection),
	                           {rc::rd32(c.mem, lock_slot(A(0)))});
}
