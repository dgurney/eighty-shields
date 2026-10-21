// The C runtime's per-thread data and locks (MSVC 6, multithreaded).
//
// Each thread's data block (_tiddata, 0x74 bytes) stays in guest memory, in
// the TLS slot the runtime allocates at startup: rand's state, strtok's
// position and errno live in it, and other threads, the deterministic mode
// and the state hashes see it as they see the original's. The critical
// sections are the HLE's, reached through the import table as the original
// reaches them.
//
// These functions run under almost every other part of the runtime, so they
// keep the original's frames (civ3::push): its saved registers, arguments and
// return addresses (the entry plus the offset after each call), the
// registers its callees see and what it leaves in ecx (civ3::pop_ecx). The
// locks keep only what later code reads of theirs (tools/recomp/data/
// kept.json), which game code that runs on the same stack later finds there
// (docs/re/stack.md).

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

// A new thread's block (esi), once it is in its TLS slot: the thread's id,
// and no handle (the runtime's _beginthread would set one). The original's
// return addresses from the calls are at `at` and `at` + 7.
void own_block(rc::Cpu& c, uint32_t at) {
	const uint32_t ptd = c.esi;
	civ3::call(c, civ3__initptd, {ptd}, at);
	civ3::pop_ecx(c);
	const uint32_t id = civ3::call_import(c, civ3::imports::GetCurrentThreadId, {}, at + 7);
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
	constexpr uint32_t self = civ3::entries::_getptd;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x8);
	c.esi = civ3::call_import(c, civ3::imports::TlsGetValue, {tls_index(c)}, self + 0x16);
	if (!c.esi) {
		c.esi = civ3::call(c, civ3_calloc, {1, ptd_size}, self + 0x25);
		civ3::pop_ecx(c);
		if (c.esi && civ3::call_import(c, civ3::imports::TlsSetValue, {tls_index(c), c.esi}, self + 0x3a)) {
			own_block(c, self + 0x44);
		} else {
			civ3::call(c, civ3__amsg_exit, {rt_thread}, self + 0x5a);
			civ3::pop_ecx(c);
		}
	}
	civ3::call_import(c, civ3::imports::SetLastError, {c.edi}, self + 0x62);
	const uint32_t ptd = c.esi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return ptd;
}

// Returns what the last InitializeCriticalSection leaves in eax, as the
// original does. The original loads the import's address into esi once.
CIV3_CDECL(_mtinitlocks) {
	constexpr uint32_t self = civ3::entries::_mtinitlocks;
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, civ3::imports::InitializeCriticalSection);
	uint32_t r = 0, ret = self + 0xf;
	for (const uint32_t n : static_locks) {
		r = civ3::call_indirect(c, c.esi, {rc::rd32(c.mem, lock_slot(n))}, ret);
		ret += 8;
	}
	c.esi = civ3::pop(c);
	return r;
}

// The startup thread's TLS slot and block: 1, or 0 if there is none, which
// the entry reports as a runtime error.
CIV3_CDECL(_mtinit) {
	constexpr uint32_t self = civ3::entries::_mtinit;
	civ3::push(c, c.esi);
	civ3::call(c, civ3__mtinitlocks, {}, self + 0x6);
	const uint32_t index = civ3::call_import(c, civ3::imports::TlsAlloc, {}, self + 0xc);
	rc::wr32(c.mem, civ3::globals::__tlsindex, index);
	uint32_t r = 0;
	if (index != 0xFFFFFFFFu) { // TLS_OUT_OF_INDEXES
		c.esi = civ3::call(c, civ3_calloc, {1, ptd_size}, self + 0x1f);
		civ3::pop_ecx(c);
		if (c.esi && civ3::call_import(c, civ3::imports::TlsSetValue, {tls_index(c), c.esi}, self + 0x34)) {
			own_block(c, self + 0x3e);
			// mov eax, 1 as push 1; pop eax.
			civ3::push(c, 1);
			r = civ3::pop(c);
		}
	}
	c.esi = civ3::pop(c);
	return r;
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
		const uint32_t ebp = c.ebp, esi = c.esi, edi = c.edi;
		c.ebp = c.esp - 4;
		c.esi = slot;
		const uint32_t section = civ3::call_at(c, 12, civ3_malloc, {critical_section_size});
		c.edi = section;
		if (!section) civ3::call_at(c, 12, civ3__amsg_exit, {rt_lock});
		civ3::call_at(c, 12, civ3__lock, {locktab_lock});
		if (!rc::rd32(c.mem, slot)) {
			civ3::call_indirect_at(c, 12, rc::rd32(c.mem, civ3::imports::InitializeCriticalSection), {section});
			rc::wr32(c.mem, slot, section);
		} else {
			civ3::call_at(c, 12, civ3_free, {section});
		}
		civ3::call_at(c, 12, civ3__unlock, {locktab_lock});
		c.ebp = ebp;
		c.esi = esi;
		c.edi = edi;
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
