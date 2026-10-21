// The C runtime's per-thread data and locks (MSVC 6, multithreaded).
//
// Each thread's data block (_tiddata, 0x74 bytes) stays in guest memory, in
// the TLS slot the runtime allocates at startup: rand's state, strtok's
// position and errno live in it, and other threads, the deterministic mode
// and the state hashes see it as they see the original's. The critical
// sections are the HLE's, reached through the import table as the original
// reaches them.
//
// These functions run under almost every other part of the runtime, and keep
// only what later code reads of the original's frames (tools/recomp/data/
// kept.json), which game code that runs on the same stack later finds there
// (docs/re/stack.md), calling where the originals call.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(calloc);
CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(_amsg_exit);
CIV3_HAND_WRITTEN(_initptd);
CIV3_HAND_WRITTEN(_mtinitlocks);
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
// The locks that are not made on first use: the lock-table, exit, heap and
// signal locks (_LOCKTAB_LOCK, _EXIT_LOCK1, _HEAP_LOCK and _SIGNAL_LOCK),
// whose critical sections are the runtime's own data, in the original's
// order.
constexpr uint32_t static_locks[] = {locktab_lock, 0xD, 9, 1};

uint32_t tls_index(const rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::__tlsindex); }

uint32_t lock_slot(uint32_t n) { return civ3::globals::_locktable + 4 * n; }

// A new thread's block, once it is in its TLS slot: the thread's id, and no
// handle (the runtime's _beginthread would set one). Its caller calls from
// `depth` below its entry esp. The original pops _initptd's argument into
// ecx, which it leaves there, and _ctrlfp writes its high half over its
// argument after _errno.
void own_block(rc::Cpu& c, uint32_t depth, uint32_t ptd) {
	civ3::call_at(c, depth, civ3__initptd, {ptd});
	c.ecx = ptd;
	const uint32_t id = civ3::call_indirect_at(c, depth, rc::rd32(c.mem, civ3::imports::GetCurrentThreadId));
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
// The original calls below the esi and edi it saves.
CIV3_CDECL(_getptd) {
	const auto import = [&](uint32_t slot, std::initializer_list<uint32_t> args = {}) {
		return civ3::call_indirect_at(c, 8, rc::rd32(c.mem, slot), args);
	};
	const uint32_t error = import(civ3::imports::GetLastError);
	uint32_t ptd = import(civ3::imports::TlsGetValue, {tls_index(c)});
	if (!ptd) {
		// The original keeps the last error in edi, which GOG's calloc saves
		// where later code reads it.
		const civ3::Holding edi(c, &rc::Cpu::edi, error);
		ptd = civ3::call_at(c, 8, civ3_calloc, {1, ptd_size});
		if (ptd && import(civ3::imports::TlsSetValue, {tls_index(c), ptd})) own_block(c, 8, ptd);
		else civ3::call_at(c, 8, civ3__amsg_exit, {rt_thread});
	}
	import(civ3::imports::SetLastError, {error});
	return ptd;
}

// Returns what the last InitializeCriticalSection leaves in eax, as the
// original does, which calls below the esi it saves.
CIV3_CDECL(_mtinitlocks) {
	const uint32_t initialize = rc::rd32(c.mem, civ3::imports::InitializeCriticalSection);
	uint32_t r = 0;
	for (const uint32_t n : static_locks) r = civ3::call_indirect_at(c, 4, initialize, {rc::rd32(c.mem, lock_slot(n))});
	return r;
}

// The startup thread's TLS slot and block: 1, or 0 if there is none, which
// the entry reports as a runtime error. The original calls below the esi it
// saves.
CIV3_CDECL(_mtinit) {
	civ3::call_at(c, 4, civ3__mtinitlocks);
	const uint32_t index = civ3::call_indirect_at(c, 4, rc::rd32(c.mem, civ3::imports::TlsAlloc));
	rc::wr32(c.mem, civ3::globals::__tlsindex, index);
	if (index == 0xFFFFFFFFu) return 0; // TLS_OUT_OF_INDEXES
	const uint32_t ptd = civ3::call_at(c, 4, civ3_calloc, {1, ptd_size});
	if (!ptd || !civ3::call_indirect_at(c, 4, rc::rd32(c.mem, civ3::imports::TlsSetValue), {tls_index(c), ptd}))
		return 0;
	own_block(c, 4, ptd);
	return 1;
}

// A lock's critical section is made on its first use, under the lock-table
// lock. Another thread may make it first, while this one allocates or waits
// for the lock-table lock: then the new one is freed. Returns what
// EnterCriticalSection leaves in eax, as the original does. Later code reads
// the return address of that call below the stack; the original's frame,
// ebp, esi and edi, is 12 bytes deep at the other calls.
CIV3_CDECL(_lock) {
	constexpr uint32_t self = civ3::entries::_lock;
	const uint32_t slot = lock_slot(A(0));
	if (!rc::rd32(c.mem, slot)) {
		// The callees save the original's frame pointer, the slot (esi) and the
		// new section (edi) below the stack, where later code reads them.
		const civ3::Holding ebp = civ3::frame_pointer(c);
		const civ3::Holding esi(c, &rc::Cpu::esi, slot);
		const uint32_t section = civ3::call_at(c, 12, civ3_malloc, {critical_section_size});
		const civ3::Holding edi(c, &rc::Cpu::edi, section);
		if (!section) civ3::call_at(c, 12, civ3__amsg_exit, {rt_lock});
		civ3::call_at(c, 12, civ3__lock, {locktab_lock});
		if (!rc::rd32(c.mem, slot)) {
			civ3::call_indirect_at(c, 12, rc::rd32(c.mem, civ3::imports::InitializeCriticalSection), {section});
			rc::wr32(c.mem, slot, section);
		} else {
			civ3::call_at(c, 12, civ3_free, {section});
		}
		civ3::call_at(c, 12, civ3__unlock, {locktab_lock});
	}
	return civ3::call_indirect_at(c, 8, rc::rd32(c.mem, civ3::imports::EnterCriticalSection),
	                              {rc::rd32(c.mem, slot)}, self + 0x5e);
}

// Returns what LeaveCriticalSection leaves in eax, as the original does.
// Later code reads the ebp it saves and the return address of the call.
CIV3_CDECL(_unlock) {
	civ3::leave(c, -4, c.ebp);
	return civ3::call_indirect_at(c, 4, rc::rd32(c.mem, civ3::imports::LeaveCriticalSection),
	                              {rc::rd32(c.mem, lock_slot(A(0)))}, civ3::entries::_unlock + 0x13);
}
