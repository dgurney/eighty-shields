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
// Like the rest of the runtime's hand-written functions these keep the
// original's frames (civ3::push): their saved registers, return addresses
// (the entry plus the offset after each call), the registers their callees
// see and what they leave in ecx.

#include "civ3/override.h"
#include "civ3/view.h"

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

// _fcloseall, which the function discovery does not take for a function of
// its own: its one caller, __endstdio, jumps to it (a tail jump), so it is
// that one's code. It runs with __endstdio's esp, its return address on
// top. Its return addresses are its own entry's offsets.
uint32_t fcloseall(rc::Cpu& c) {
	constexpr uint32_t self = civ3::entries::__endstdio + civ3::off(0x3ca3, 0x3d2f);
	civ3::push(c, c.ebx);
	civ3::push(c, c.edi);
	c.ebx = 0;
	civ3::call(c, civ3__lock, {iob_scan_lock}, self + 0xb);
	civ3::pop_ecx(c);
	civ3::push(c, 3);
	c.edi = civ3::pop(c);
	if (static_cast<int32_t>(rd(c, civ3::globals::_nstream)) > static_cast<int32_t>(c.edi)) {
		civ3::push(c, c.esi);
		do {
			c.esi = c.edi << 2;
			c.eax = rd(c, c.esi + rd(c, civ3::globals::__piob));
			if (c.eax) {
				if (rc::rd8(c.mem, c.eax + f_flag) & f_in_use) {
					c.eax = civ3::call(c, civ3_fclose, {c.eax}, self + 0x35);
					civ3::pop_ecx(c);
					if (c.eax != 0xFFFFFFFFu) ++c.ebx;
				}
				if (static_cast<int32_t>(c.edi) >= static_cast<int32_t>(iob_entries)) {
					c.eax = rd(c, c.esi + rd(c, civ3::globals::__piob)) + stream_lock;
					civ3::call_import(c, civ3::imports::DeleteCriticalSection, {c.eax}, self + 0x53);
					c.eax = rd(c, civ3::globals::__piob);
					civ3::call(c, civ3_free, {rd(c, c.esi + c.eax)}, self + 0x60);
					c.eax = rd(c, civ3::globals::__piob);
					civ3::pop_ecx(c);
					rc::wr32(c.mem, c.esi + c.eax, 0);
				}
			}
			++c.edi;
		} while (static_cast<int32_t>(c.edi) < static_cast<int32_t>(rd(c, civ3::globals::_nstream)));
		c.esi = civ3::pop(c);
	}
	civ3::call(c, civ3__unlock, {iob_scan_lock}, self + 0x7b);
	civ3::pop_ecx(c);
	c.eax = c.ebx;
	c.edi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return c.eax;
}

} // namespace

// The C initialisers' and terminators' loop: each entry of a table of
// function pointers that is not null, in order. The end is read from its
// argument slot each time. Returns what the last call or entry leaves in eax.
CIV3_CDECL(_initterm) {
	const uint32_t begin_slot = c.esp + 4, end_slot = c.esp + 8;
	civ3::push(c, c.esi);
	c.esi = rd(c, begin_slot);
	while (c.esi < rd(c, end_slot)) {
		c.eax = rd(c, c.esi);
		if (c.eax) civ3::call_indirect(c, c.eax, {}, civ3::entries::_initterm + 0x13);
		c.esi += 4;
	}
	c.esi = civ3::pop(c);
	return c.eax;
}

// Returns what _lock leaves in eax.
CIV3_CDECL(_lockexit) {
	const uint32_t r = civ3::call(c, civ3__lock, {exit_lock}, civ3::entries::_lockexit + 7);
	civ3::pop_ecx(c);
	return r;
}

CIV3_CDECL(_unlockexit) {
	const uint32_t r = civ3::call(c, civ3__unlock, {exit_lock}, civ3::entries::_unlockexit + 7);
	civ3::pop_ecx(c);
	return r;
}

// The atexit table, [__onexitbegin, __onexitend), for the C++ static
// constructors' destructors: 32 entries in a block of 0x80 bytes, which
// _onexit grows by 4 entries when it is full.
CIV3_CDECL(__onexitinit) {
	constexpr uint32_t self = civ3::entries::__onexitinit;
	c.eax = civ3::call(c, civ3_malloc, {0x80}, self + 0xa);
	civ3::pop_ecx(c);
	rc::wr32(c.mem, civ3::globals::__onexitbegin, c.eax);
	if (!c.eax) {
		civ3::call(c, civ3__amsg_exit, {rt_onexit}, self + 0x1b);
		c.eax = rd(c, civ3::globals::__onexitbegin);
		civ3::pop_ecx(c);
	}
	rc::wr32(c.mem, c.eax, 0);
	c.eax = rd(c, civ3::globals::__onexitbegin);
	rc::wr32(c.mem, civ3::globals::__onexitend, c.eax);
	return c.eax;
}

// Appends a function to the atexit table, which grows by 4 entries when
// its block (_msize) has no room for one more. Returns the function, or 0
// if the table cannot grow.
CIV3_CDECL(_onexit) {
	constexpr uint32_t self = civ3::entries::_onexit;
	const uint32_t func_slot = c.esp + 4;
	constexpr uint32_t begin = civ3::globals::__onexitbegin, end = civ3::globals::__onexitend;
	civ3::push(c, c.esi);
	civ3::call(c, civ3__lockexit, {}, self + 6);
	c.eax = civ3::call(c, civ3__msize, {rd(c, begin)}, self + 0x11);
	c.edx = rd(c, begin);
	civ3::pop_ecx(c);
	c.ecx = rd(c, end);
	c.esi = c.ecx - c.edx + 4;
	bool stored = true;
	if (c.eax < c.esi) {
		civ3::push(c, c.edx);
		c.eax = civ3::call(c, civ3__msize, {}, self + 0x2f) + 0x10;
		c.eax = civ3::call(c, civ3_realloc, {rd(c, begin), c.eax}, self + 0x3e);
		c.esp += 4;
		if (!c.eax) {
			c.esi = 0;
			stored = false;
		} else {
			c.ecx = rd(c, end) - rd(c, begin);
			rc::wr32(c.mem, begin, c.eax);
			c.ecx = c.eax + static_cast<uint32_t>(static_cast<int32_t>(c.ecx) >> 2) * 4;
			rc::wr32(c.mem, end, c.ecx);
		}
	}
	if (stored) {
		c.eax = rd(c, func_slot);
		rc::wr32(c.mem, c.ecx, c.eax);
		rc::wr32(c.mem, end, rd(c, end) + 4);
		c.esi = c.eax;
	}
	civ3::call(c, civ3__unlockexit, {}, self + 0x7a);
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	return c.eax;
}

// 0, or -1 if the table cannot grow (or the function is null).
CIV3_CDECL(atexit) {
	const uint32_t r = civ3::call(c, civ3__onexit, {A(0)}, civ3::entries::atexit + 9);
	civ3::pop_ecx(c);
	return r ? 0 : 0xFFFFFFFFu;
}

// exit's work: unless `quick` (_exit), the atexit table in reverse and the
// pre-terminators (__xp_a.., the stdio's end), then the terminators
// (__xt_a..), then ExitProcess, or with `retcaller` a return to the caller
// (only _cexit and _c_exit ask for that, and the game links neither). An
// exit once the first has reached ExitProcess (another thread's, while the
// process ends) terminates the process at once. Returns what _unlockexit
// leaves in eax when it returns.
CIV3_CDECL(doexit) {
	constexpr uint32_t self = civ3::entries::doexit;
	const uint32_t code_slot = c.esp + 4, quick_slot = c.esp + 8, retcaller_slot = c.esp + 12;
	civ3::push(c, c.edi);
	civ3::call(c, civ3__lockexit, {}, self + 6);
	civ3::push(c, 1);
	c.edi = civ3::pop(c);
	if (rd(c, civ3::globals::_C_Exit_Done) == c.edi) {
		civ3::push(c, rd(c, code_slot));
		c.eax = civ3::call_import(c, civ3::imports::GetCurrentProcess, {}, self + 0x1b);
		civ3::push(c, c.eax);
		// TerminateProcess is stdcall: it pops both.
		civ3::call_import(c, civ3::imports::TerminateProcess, {}, self + 0x22);
		c.esp += 8;
	}
	const bool quick = rd(c, quick_slot) != 0;
	civ3::push(c, c.ebx);
	c.ebx = rd(c, retcaller_slot);
	rc::wr32(c.mem, civ3::globals::_C_Termination_Done, c.edi);
	rc::wr8(c.mem, civ3::globals::_exitflag, static_cast<uint8_t>(c.ebx));
	if (!quick) {
		c.eax = rd(c, civ3::globals::__onexitbegin);
		if (c.eax) {
			c.ecx = rd(c, civ3::globals::__onexitend);
			civ3::push(c, c.esi);
			c.esi = c.ecx - 4;
			if (c.esi >= c.eax) {
				do {
					c.eax = rd(c, c.esi);
					if (c.eax) civ3::call_indirect(c, c.eax, {}, self + 0x59);
					c.esi -= 4;
				} while (c.esi >= rd(c, civ3::globals::__onexitbegin));
			}
			c.esi = civ3::pop(c);
		}
		civ3::call(c, civ3__initterm, {civ3::globals::__xp_a, civ3::globals::__xp_z}, self + 0x74);
		civ3::pop_ecx(c);
	}
	civ3::call(c, civ3__initterm, {civ3::globals::__xt_a, civ3::globals::__xt_z}, self + 0x85);
	civ3::pop_ecx(c);
	const uint32_t retcaller = c.ebx;
	c.ebx = civ3::pop(c);
	if (retcaller) {
		const uint32_t r = civ3::call(c, civ3__unlockexit, {}, self + 0x91);
		c.edi = civ3::pop(c);
		return r;
	}
	civ3::push(c, rd(c, code_slot));
	rc::wr32(c.mem, civ3::globals::_C_Exit_Done, c.edi);
	civ3::call_import(c, civ3::imports::ExitProcess, {}, self + 0xa3);
	rc::trap(c, self + 0xa3, "ExitProcess returned");
}

// The stdio's pre-terminator (in __xp_a..): every stream flushed, and with
// _exitflag (an exit that returns to its caller, which the game never asks
// for) every stream beyond stdin, stdout and stderr closed (_fcloseall), and
// those beyond _iob freed with their locks. Returns what flushing leaves in
// eax, or the number of streams closed.
CIV3_CDECL(__endstdio) {
	civ3::call(c, civ3__flushall, {}, civ3::entries::__endstdio + 5);
	if (rc::rd8(c.mem, civ3::globals::_exitflag)) return fcloseall(c);
	return c.eax;
}

// The number of streams flushed (flsall's FLUSHALL).
CIV3_CDECL(_flushall) {
	const uint32_t r = civ3::call(c, civ3_flsall, {1}, civ3::entries::_flushall + 7);
	civ3::pop_ecx(c);
	return r;
}
