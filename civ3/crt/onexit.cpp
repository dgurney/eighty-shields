// The C runtime's atexit table (MSVC 6, multithreaded), which hand-written
// game code adds to (the scenario list's destructor). Its set-up at startup
// (__onexitinit) and the initialisers' loop (_initterm) stay recompiled.
//
// The table is in the guest heap, where the static constructors' atexit
// calls at startup grow it with realloc, so later blocks land where they
// land in the original; the recompiled exit calls its functions.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(realloc);
CIV3_HAND_WRITTEN(_msize);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_lockexit);
CIV3_HAND_WRITTEN(_unlockexit);
CIV3_HAND_WRITTEN(_onexit);

namespace {

// exit's lock (_EXIT_LOCK1).
constexpr uint32_t exit_lock = 0xd;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

} // namespace

// Returns what _lock leaves in eax.
CIV3_CDECL(_lockexit) { return civ3::call(c, civ3__lock, {exit_lock}); }

CIV3_CDECL(_unlockexit) { return civ3::call(c, civ3__unlock, {exit_lock}); }

// Appends a function to the atexit table, [__onexitbegin, __onexitend),
// which grows by 4 entries when its block (_msize) has no room for one more. Returns the function, or 0
// if the table cannot grow.
CIV3_CDECL(_onexit) {
	constexpr uint32_t begin = civ3::globals::__onexitbegin, end = civ3::globals::__onexitend;
	const uint32_t func = A(0);
	civ3::call(c, civ3__lockexit);
	const uint32_t room = civ3::call(c, civ3__msize, {rd(c, begin)});
	const uint32_t first = rd(c, begin);
	uint32_t last = rd(c, end);
	uint32_t r = 0;
	bool full = false;
	if (room < last - first + 4) {
		const uint32_t size = civ3::call(c, civ3__msize, {first}) + 0x10;
		if (const uint32_t table = civ3::call(c, civ3_realloc, {rd(c, begin), size})) {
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
	civ3::call(c, civ3__unlockexit);
	return r;
}

// 0, or -1 if the table cannot grow (or the function is null).
CIV3_CDECL(atexit) { return civ3::call(c, civ3__onexit, {A(0)}) ? 0 : 0xFFFFFFFFu; }
