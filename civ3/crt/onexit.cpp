// The C runtime's end (MSVC 6, multithreaded): the C initialisers' and
// terminators' loop, the atexit table, and exit's work with the stdio's end.
//
// The atexit table is in the guest heap, where the static constructors'
// atexit calls at startup grow it with realloc, so later blocks land where
// they land in the original. exit calls the table in reverse, then the
// tables of terminators; the functions in them (the game's static
// destructors, the stdio's end) are guest code, reached through
// civ3::call_indirect. The process ends in ExitProcess, which the HLE never
// returns from: rc::process_exit ends the host process without unwinding,
// so the code after it is never reached, here as in the original.
//
// Later code reads little of what they leave below the stack
// (tools/recomp/data/kept.json): bytes of _onexit's saved esi and of the
// return addresses of its last call and of _unlockexit's. Their
// callees' frames are where the original's calls leave them, and the
// functions they call that save registers (the game's, in the tables, and
// the stdio's and the heap's) see in them what they see in the original.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(realloc);
CIV3_HAND_WRITTEN(_msize);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_amsg_exit);
CIV3_HAND_WRITTEN(flsall);
CIV3_HAND_WRITTEN(fclose);
CIV3_HAND_WRITTEN(_lockexit);
CIV3_HAND_WRITTEN(_unlockexit);
CIV3_HAND_WRITTEN(_initterm);
CIV3_HAND_WRITTEN(_onexit);
CIV3_HAND_WRITTEN(_flushall);

namespace {

// The locks: the stdio's table of streams (_IOB_SCAN_LOCK) and exit's
// (_EXIT_LOCK1).
constexpr uint32_t iob_scan_lock = 2, exit_lock = 0xd;
// The runtime error of no memory for the atexit table (_RT_ONEXIT).
constexpr uint32_t rt_onexit = 0x18;
// The streams: _flag of a FILE, its _IOREAD, _IOWRT and _IORW, and the
// first stream beyond _iob, which _getstream allocates with its lock after
// the FILE.
constexpr uint32_t f_flag = 0xc, f_in_use = 0x83, iob_entries = 20, stream_lock = 0x20;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

// An import's call from `depth` bytes below the entry esp, through its IAT
// slot.
uint32_t call_import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_indirect_at(c, depth, rd(c, slot), args);
}

// _fcloseall, which the function discovery does not take for a function of
// its own: its one caller, __endstdio, jumps to it (a tail jump), so it is
// that one's code. It runs with __endstdio's esp, its return address on
// top. The original keeps the count of streams closed in ebx, the stream's
// index in edi and its offset in __piob in esi, which fclose and free save.
uint32_t fcloseall(rc::Cpu& c) {
	{
		const civ3::Holding ebx(c, &rc::Cpu::ebx, 0);
		civ3::call_at(c, 8, civ3__lock, {iob_scan_lock});
	}
	uint32_t closed = 0;
	int32_t i = 3;
	for (; i < static_cast<int32_t>(rd(c, civ3::globals::_nstream)); ++i) {
		const uint32_t offset = static_cast<uint32_t>(i) << 2;
		const uint32_t stream = rd(c, offset + rd(c, civ3::globals::__piob));
		if (!stream) continue;
		const civ3::Holding esi(c, &rc::Cpu::esi, offset), edi(c, &rc::Cpu::edi, static_cast<uint32_t>(i));
		if (rc::rd8(c.mem, stream + f_flag) & f_in_use) {
			const civ3::Holding ebx(c, &rc::Cpu::ebx, closed);
			if (civ3::call_at(c, 12, civ3_fclose, {stream}) != 0xFFFFFFFFu) ++closed;
		}
		if (i >= static_cast<int32_t>(iob_entries)) {
			const civ3::Holding ebx(c, &rc::Cpu::ebx, closed);
			call_import_at(c, 12, civ3::imports::DeleteCriticalSection,
			               {rd(c, offset + rd(c, civ3::globals::__piob)) + stream_lock});
			civ3::call_at(c, 12, civ3_free, {rd(c, offset + rd(c, civ3::globals::__piob))});
			rc::wr32(c.mem, offset + rd(c, civ3::globals::__piob), 0);
		}
	}
	const civ3::Holding ebx(c, &rc::Cpu::ebx, closed), edi(c, &rc::Cpu::edi, static_cast<uint32_t>(i));
	civ3::call_at(c, 8, civ3__unlock, {iob_scan_lock});
	return closed;
}

} // namespace

// The C initialisers' and terminators' loop: each entry of a table of
// function pointers that is not null, in order. The end is read from its
// argument slot each time. Returns what the last call or entry leaves in eax.
// The functions are the game's: the original keeps the entry in esi, which
// they may save.
CIV3_CDECL(_initterm) {
	uint32_t r = c.eax;
	for (uint32_t entry = A(0); entry < A(1); entry += 4) {
		r = rd(c, entry);
		if (!r) continue;
		const civ3::Holding esi(c, &rc::Cpu::esi, entry);
		r = civ3::call_indirect_at(c, 4, r);
	}
	return r;
}

// Returns what _lock leaves in eax.
CIV3_CDECL(_lockexit) { return civ3::call(c, civ3__lock, {exit_lock}); }

// Later code reads the top byte of the call's return address.
CIV3_CDECL(_unlockexit) { return civ3::call(c, civ3__unlock, {exit_lock}, civ3::entries::_unlockexit + 7); }

// The atexit table, [__onexitbegin, __onexitend), for the C++ static
// constructors' destructors: 32 entries in a block of 0x80 bytes, which
// _onexit grows by 4 entries when it is full.
CIV3_CDECL(__onexitinit) {
	constexpr uint32_t begin = civ3::globals::__onexitbegin;
	const uint32_t table = civ3::call(c, civ3_malloc, {0x80});
	rc::wr32(c.mem, begin, table);
	if (!table) civ3::call(c, civ3__amsg_exit, {rt_onexit});
	rc::wr32(c.mem, rd(c, begin), 0);
	const uint32_t first = rd(c, begin);
	rc::wr32(c.mem, civ3::globals::__onexitend, first);
	return first;
}

// Appends a function to the atexit table, which grows by 4 entries when
// its block (_msize) has no room for one more. Returns the function, or 0
// if the table cannot grow. Later code reads the esi the original saves.
CIV3_CDECL(_onexit) {
	constexpr uint32_t begin = civ3::globals::__onexitbegin, end = civ3::globals::__onexitend;
	const uint32_t func = A(0);
	civ3::leave(c, -4, c.esi);
	civ3::call_at(c, 4, civ3__lockexit);
	const uint32_t room = civ3::call_at(c, 4, civ3__msize, {rd(c, begin)});
	const uint32_t first = rd(c, begin);
	uint32_t last = rd(c, end);
	uint32_t r = 0;
	bool full = false;
	if (room < last - first + 4) {
		const uint32_t size = civ3::call_at(c, 4, civ3__msize, {first}) + 0x10;
		// The second _msize's argument stays below realloc's.
		if (const uint32_t table = civ3::call_at(c, 8, civ3_realloc, {rd(c, begin), size})) {
			const auto used = static_cast<int32_t>(rd(c, end) - rd(c, begin));
			rc::wr32(c.mem, begin, table);
			last = table + static_cast<uint32_t>(used >> 2) * 4;
			rc::wr32(c.mem, end, last);
		} else {
			full = true;
		}
	}
	if (!full) {
		rc::wr32(c.mem, last, func);
		rc::wr32(c.mem, end, rd(c, end) + 4);
		r = func;
	}
	civ3::call_at(c, 4, civ3__unlockexit, {}, civ3::entries::_onexit + 0x7a);
	return r;
}

// 0, or -1 if the table cannot grow (or the function is null).
CIV3_CDECL(atexit) { return civ3::call(c, civ3__onexit, {A(0)}) ? 0 : 0xFFFFFFFFu; }

// exit's work: unless `quick` (_exit), the atexit table in reverse and the
// pre-terminators (__xp_a.., the stdio's end), then the terminators
// (__xt_a..), then ExitProcess, or with `retcaller` a return to the caller
// (only _cexit and _c_exit ask for that, and the game links neither). An
// exit once the first has reached ExitProcess (another thread's, while the
// process ends) terminates the process at once. Returns what _unlockexit
// leaves in eax when it returns. The functions in the tables are the game's,
// which may save the registers the original keeps retcaller in (ebx), 1 in
// edi and the atexit entry in esi.
CIV3_CDECL(doexit) {
	const uint32_t code = A(0), quick = A(1), retcaller = A(2);
	civ3::call_at(c, 4, civ3__lockexit);
	const civ3::Holding edi(c, &rc::Cpu::edi, 1);
	if (rd(c, civ3::globals::_C_Exit_Done) == 1) {
		const uint32_t process = call_import_at(c, 8, civ3::imports::GetCurrentProcess);
		call_import_at(c, 4, civ3::imports::TerminateProcess, {process, code});
	}
	rc::wr32(c.mem, civ3::globals::_C_Termination_Done, 1);
	rc::wr8(c.mem, civ3::globals::_exitflag, static_cast<uint8_t>(retcaller));
	{
		const civ3::Holding ebx(c, &rc::Cpu::ebx, retcaller);
		if (!quick) {
			if (const uint32_t first = rd(c, civ3::globals::__onexitbegin)) {
				// The original reads the table's start again after each entry.
				if (uint32_t entry = rd(c, civ3::globals::__onexitend) - 4; entry >= first) {
					do {
						if (const uint32_t f = rd(c, entry)) {
							const civ3::Holding esi(c, &rc::Cpu::esi, entry);
							civ3::call_indirect_at(c, 12, f);
						}
						entry -= 4;
					} while (entry >= rd(c, civ3::globals::__onexitbegin));
				}
			}
			civ3::call_at(c, 8, civ3__initterm, {civ3::globals::__xp_a, civ3::globals::__xp_z});
		}
		civ3::call_at(c, 8, civ3__initterm, {civ3::globals::__xt_a, civ3::globals::__xt_z});
	}
	if (retcaller) return civ3::call_at(c, 4, civ3__unlockexit);
	rc::wr32(c.mem, civ3::globals::_C_Exit_Done, 1);
	call_import_at(c, 4, civ3::imports::ExitProcess, {code});
	rc::trap(c, civ3::entries::doexit + 0xa3, "ExitProcess returned");
}

// The stdio's pre-terminator (in __xp_a..): every stream flushed, and with
// _exitflag (an exit that returns to its caller, which the game never asks
// for) every stream beyond stdin, stdout and stderr closed (_fcloseall), and
// those beyond _iob freed with their locks. Returns what flushing leaves in
// eax, or the number of streams closed.
CIV3_CDECL(__endstdio) {
	const uint32_t r = civ3::call(c, civ3__flushall);
	if (rc::rd8(c.mem, civ3::globals::_exitflag)) return fcloseall(c);
	return r;
}

// The number of streams flushed (flsall's FLUSHALL).
CIV3_CDECL(_flushall) { return civ3::call(c, civ3_flsall, {1}); }
