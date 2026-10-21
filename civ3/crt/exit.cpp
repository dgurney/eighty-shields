// The ways the C runtime ends the process (MSVC 6, multithreaded): exit and
// _exit, through doexit, and the runtime errors, through their message.
//
// Code all over the runtime calls these, and the tester stubs them for
// those callers (tools/recomp/tests/README.md, `overrides`).
//
// Later code reads nothing of what they leave below the stack or in ecx and
// edx (tools/recomp/data/kept.json), but their callees' frames are where the
// original's calls leave them.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(doexit);
CIV3_HAND_WRITTEN(_FF_MSGBANNER);
CIV3_HAND_WRITTEN(_NMSG_WRITE);

namespace {

// Where messages go (__error_mode): _OUT_TO_STDERR.
constexpr uint32_t out_to_stderr = 1;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

} // namespace

// The process ends in doexit.
CIV3_CDECL(exit) { return civ3::call(c, civ3_doexit, {A(0), 0, 0}); }

CIV3_CDECL(_exit) { return civ3::call(c, civ3_doexit, {A(0), 1, 0}); }

// A runtime error: its message, then the process ends through _aexit_rtn
// (_exit). Returns, as far as it does, what that leaves in eax. The
// original leaves the code's argument below the stack for the last call.
CIV3_CDECL(_amsg_exit) {
	if (rd(c, civ3::globals::__error_mode) == out_to_stderr) civ3::call(c, civ3__FF_MSGBANNER);
	civ3::call(c, civ3__NMSG_WRITE, {A(0)});
	return civ3::call_indirect_at(c, 4, rd(c, civ3::globals::_aexit_rtn), {0xff});
}

// A runtime error before the heap and the thread's data are there: its
// message, then ExitProcess, without exit's work.
CIV3_CDECL(fast_error_exit) {
	if (rd(c, civ3::globals::__error_mode) == out_to_stderr) civ3::call(c, civ3__FF_MSGBANNER);
	civ3::call(c, civ3__NMSG_WRITE, {A(0)});
	civ3::call_import(c, civ3::imports::ExitProcess, {0xff});
	rc::trap(c, civ3::entries::fast_error_exit + 0x23, "ExitProcess returned");
}
