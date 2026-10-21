// The C runtime's floating-point initialisation, control word and
// float-to-integer conversion (MSVC 6).
//
// The x87 is the model's (rc::Cpu::fpu): the control word goes through
// rc::fldcw, which warns about a 64-bit precision control the model does not
// have, and the Pentium FDIV check runs the original's x87 sequence on the
// model. Of the original's frames and scratch registers, only _ftol's are
// read later (tools/recomp/data/kept.json).

#include "civ3/override.h"

CIV3_HAND_WRITTEN(_cfltcvt_init);
CIV3_HAND_WRITTEN(_control87);
CIV3_HAND_WRITTEN(_controlfp);
CIV3_HAND_WRITTEN(_abstract_cw);
CIV3_HAND_WRITTEN(_hw_cw);
CIV3_HAND_WRITTEN(_setdefaultprecision);
CIV3_HAND_WRITTEN(_ms_p5_mp_test_fdiv);

namespace {

// The abstract control word of float.h.
constexpr uint32_t em_inexact = 0x1, em_underflow = 0x2, em_overflow = 0x4, em_zerodivide = 0x8, em_invalid = 0x10,
                   em_denormal = 0x80000;
constexpr uint32_t rc_down = 0x100, rc_up = 0x200, rc_chop = 0x300, mcw_rc = 0x300;
constexpr uint32_t pc_24 = 0x20000, pc_53 = 0x10000, mcw_pc = 0x30000;
constexpr uint32_t ic_affine = 0x40000;
// _controlfp leaves the denormal exception mask alone.
constexpr uint32_t em_denormal_keep = ~em_denormal;

// The x87's control word: exception masks, precision and rounding control,
// and the infinity control.
constexpr uint32_t x87_im = 0x1, x87_dm = 0x2, x87_zm = 0x4, x87_om = 0x8, x87_um = 0x10, x87_pm = 0x20;
constexpr uint32_t x87_pc = 0x300, x87_pc_53 = 0x200, x87_pc_64 = 0x300;
constexpr uint32_t x87_rc = 0xC00, x87_rc_down = 0x400, x87_rc_up = 0x800, x87_rc_chop = 0xC00;
constexpr uint32_t x87_ic = 0x1000;

// The flawed Pentium's FDIV: 4195835 - 4195835 / 3145727 * 3145727 is
// 256 there and 0 on a correct FPU.
constexpr double fdiv_divisor = 3145727.0, fdiv_dividend = 4195835.0;

// _ms_p5_test_fdiv, run on the model as the original runs it on the x87: 1
// if the division is flawed. The original stores the constants and the
// result to double locals and loads them back, which leaves the model's
// doubles as they are.
uint32_t p5_test_fdiv(rc::Cpu& c) {
	rc::fpush(c, fdiv_dividend);
	rc::farith(c, 0, fdiv_divisor, '/', false);
	rc::farith(c, 0, fdiv_divisor, '*', false);
	rc::farith(c, 0, fdiv_dividend, '-', true);
	rc::fcom(c, FST(0), 1.0);
	rc::fpop(c);
	// fnstsw ax; sahf; jbe: greater than 1 unless C0 or C3.
	return rc::fsw(c) & 0x4100 ? 0 : 1;
}

} // namespace

// The abstract control word of an x87 one. Only its low word counts.
CIV3_CDECL(_abstract_cw) {
	const uint32_t cw = A(0);
	uint32_t r = 0;
	if (cw & x87_im) r = em_invalid;
	if (cw & x87_zm) r |= em_zerodivide;
	if (cw & x87_om) r |= em_overflow;
	if (cw & x87_um) r |= em_underflow;
	if (cw & x87_pm) r |= em_inexact;
	if (cw & x87_dm) r |= em_denormal;
	switch (cw & x87_rc) {
	case x87_rc_down: r |= rc_down; break;
	case x87_rc_up: r |= rc_up; break;
	case x87_rc_chop: r |= rc_chop; break;
	}
	switch (cw & x87_pc) {
	case 0: r |= pc_24; break;
	case x87_pc_53: r |= pc_53; break;
	}
	if (cw & x87_ic) r |= ic_affine;
	return r;
}

// The x87 control word of an abstract one.
CIV3_CDECL(_hw_cw) {
	const uint32_t a = A(0);
	uint32_t r = 0;
	if (a & em_invalid) r = x87_im;
	if (a & em_overflow) r |= x87_om;
	if (a & em_zerodivide) r |= x87_zm;
	if (a & em_underflow) r |= x87_um;
	if (a & em_inexact) r |= x87_pm;
	if (a & em_denormal) r |= x87_dm;
	switch (a & mcw_rc) {
	case rc_down: r |= x87_rc_down; break;
	case rc_up: r |= x87_rc_up; break;
	case rc_chop: r |= x87_rc_chop; break;
	}
	switch (a & mcw_pc) {
	case 0: r |= x87_pc_64; break;
	case pc_53: r |= x87_pc_53; break;
	}
	if (a & ic_affine) r |= x87_ic;
	return r;
}

// Sets the bits of the abstract control word that `mask` selects to `new`'s
// and returns the new abstract control word. The original stores the x87's
// word in a local that `push ecx` reserves, so the high half of the dword it
// passes on is ecx's. It loads the new x87 word from the slot of its `mask`
// argument, which its caller sees.
CIV3_CDECL(_control87) {
	const uint32_t new_ = A(0), mask = A(1);
	const uint32_t old = civ3::call_at(c, 12, civ3__abstract_cw, {(c.ecx & 0xFFFF0000u) | c.fpu.cw});
	const uint32_t abstract = (old & ~mask) | (new_ & mask);
	const uint32_t hw = civ3::call_at(c, 16, civ3__hw_cw, {abstract});
	rc::wr32(c.mem, c.esp + 8, hw);
	rc::fldcw(c, static_cast<uint16_t>(hw));
	return abstract;
}

CIV3_CDECL(_controlfp) { return civ3::call(c, civ3__control87, {A(0), A(1) & em_denormal_keep}); }

// 53-bit precision: what Windows starts a thread with, and what the model
// computes in.
CIV3_CDECL(_setdefaultprecision) { return civ3::call(c, civ3__controlfp, {pc_53, mcw_pc}); }

CIV3_CDECL(_ms_p5_test_fdiv) { return p5_test_fdiv(c); }

// Asks Windows whether the CPU has the flawed FDIV (PF_FLOATING_POINT_
// PRECISION_ERRATA), and runs the test itself where it cannot ask: the
// original jumps to _ms_p5_test_fdiv.
CIV3_CDECL(_ms_p5_mp_test_fdiv) {
	constexpr uint32_t pf_floating_point_precision_errata = 0;
	const uint32_t kernel32 = civ3::call_import(c, civ3::imports::GetModuleHandleA, {civ3::globals::str_KERNEL32});
	if (kernel32) {
		const uint32_t present = civ3::call_import(c, civ3::imports::GetProcAddress,
		                                           {kernel32, civ3::globals::str_IsProcessorFeaturePresent});
		if (present) return civ3::call_indirect(c, present, {pf_floating_point_precision_errata});
	}
	return p5_test_fdiv(c);
}

// The startup's floating-point initialisation (_FPinit, which _cinit calls):
// the conversion table of printf and scanf, the FDIV check, 53-bit precision
// and no pending exceptions. Returns what _setdefaultprecision returns.
CIV3_CDECL(_fpmath) {
	civ3::call(c, civ3__cfltcvt_init);
	rc::wr32(c.mem, civ3::globals::_adjust_fdiv, civ3::call(c, civ3__ms_p5_mp_test_fdiv));
	const uint32_t r = civ3::call(c, civ3__setdefaultprecision);
	c.fpu.sw &= 0x7F00; // fnclex
	return r;
}

// An empty function, in the _FPmtinit and _FPmtterm pointers [names: guess]:
// nothing calls them in this program. It leaves eax as it is.
CIV3_CDECL(_fpmtnop) { return c.eax; }

// The float-to-integer conversion of every cast: ST(0) truncated towards zero
// and popped, in edx:eax. The original sets the rounding control to chop
// around its fistp and restores it, so the model's truncating conversion is
// the same, under any rounding control on entry. NaNs, infinities and values
// outside the int64 range give the integer indefinite, as the recompiled
// fistp does: the model sets no exception flags, and leaves an unmasked
// invalid-operation exception unraised, and an empty ST(0) is whatever its
// register holds.
// Later code reads nearly all of the original's frame: the saved ebp, the
// two control words and the 64-bit result.
CIV3_REGISTERS(_ftol) {
	const uint16_t cw = c.fpu.cw, chop = cw | x87_rc_chop;
	const auto r = static_cast<uint64_t>(rc::fist_trunc<int64_t>(c, FST(0)));
	rc::fpop(c);
	c.eax = static_cast<uint32_t>(r);
	c.edx = static_cast<uint32_t>(r >> 32);
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, uint32_t{cw} << 16 | chop);
	civ3::leave(c, -0xc, c.edx);
	civ3::leave(c, -0x10, c.eax);
}
