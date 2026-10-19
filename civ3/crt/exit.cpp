// The ways the C runtime ends the process (MSVC 6, multithreaded): exit and
// _exit, through doexit, and the runtime errors, through their message.
//
// Code all over the runtime calls these, and the tester stubs them for
// those callers (tools/recomp/tests/README.md, `overrides`).
//
// Like the rest of the runtime's hand-written functions these keep the
// original's frames (civ3::push): their saved registers, return addresses
// (the entry plus the offset after each call), the registers their callees
// see and what they leave in ecx.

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
CIV3_CDECL(exit) { return civ3::call(c, civ3_doexit, {A(0), 0, 0}, civ3::entries::exit + 0xd); }

CIV3_CDECL(_exit) { return civ3::call(c, civ3_doexit, {A(0), 1, 0}, civ3::entries::_exit + 0xd); }

// A runtime error: its message, then the process ends through _aexit_rtn
// (_exit). Returns, as far as it does, what that leaves in eax.
CIV3_CDECL(_amsg_exit) {
	constexpr uint32_t self = civ3::entries::_amsg_exit;
	if (rd(c, civ3::globals::__error_mode) == out_to_stderr) civ3::call(c, civ3__FF_MSGBANNER, {}, self + 0xe);
	civ3::push(c, A(0));
	civ3::call(c, civ3__NMSG_WRITE, {}, self + 0x17);
	civ3::push(c, 0xff);
	civ3::call_indirect(c, rd(c, civ3::globals::_aexit_rtn), {}, self + 0x22);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	return c.eax;
}

// A runtime error before the heap and the thread's data are there: its
// message, then ExitProcess, without exit's work.
CIV3_CDECL(fast_error_exit) {
	constexpr uint32_t self = civ3::entries::fast_error_exit;
	if (rd(c, civ3::globals::__error_mode) == out_to_stderr) civ3::call(c, civ3__FF_MSGBANNER, {}, self + 0xe);
	civ3::call(c, civ3__NMSG_WRITE, {A(0)}, self + 0x17);
	civ3::pop_ecx(c);
	civ3::call_import(c, civ3::imports::ExitProcess, {0xff}, self + 0x23);
	rc::trap(c, self + 0x23, "ExitProcess returned");
}
