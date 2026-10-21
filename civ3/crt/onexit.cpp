// The C runtime's start and end tables (MSVC 6, multithreaded): the C
// initialisers' loop and the atexit table.
//
// The atexit table is in the guest heap, where the static constructors'
// atexit calls at startup grow it with realloc, so later blocks land where
// they land in the original. The functions of the initialisers' tables are
// guest code, reached through civ3::call_indirect.
//
// Later code reads little of what they leave below the stack
// (tools/recomp/data/kept.json): bytes of _onexit's saved esi and of the
// return addresses of its last call and of _unlockexit's. Their
// callees' frames are where the original's calls leave them, and the
// functions they call that save registers (the game's, in the tables, and
// the heap's) see in them what they see in the original.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(realloc);
CIV3_HAND_WRITTEN(_msize);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_RECOMPILED(_amsg_exit);
CIV3_HAND_WRITTEN(_lockexit);
CIV3_HAND_WRITTEN(_unlockexit);
CIV3_HAND_WRITTEN(_onexit);

namespace {

// exit's lock (_EXIT_LOCK1).
constexpr uint32_t exit_lock = 0xd;
// The runtime error of no memory for the atexit table (_RT_ONEXIT).
constexpr uint32_t rt_onexit = 0x18;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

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
		// The original keeps the size it needs in esi, which GOG's _msize
		// passes on to a recompiled callee that saves it.
		const civ3::Holding esi(c, &rc::Cpu::esi, last - first + 4);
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
