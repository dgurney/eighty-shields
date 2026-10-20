// The C runtime's floating-point initialisation, control word and
// float-to-integer conversion (MSVC 6).
//
// The x87 is the model's (rc::Cpu::fpu): the control word goes through
// rc::fldcw, which warns about a 64-bit precision control the model does not
// have, and the Pentium FDIV check runs the original's x87 sequence on the
// model. Each function keeps the original's frame and registers (civ3::push
// in civ3/include/civ3/override.h).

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

// _ms_p5_test_fdiv, run on the model as the original runs it on the x87,
// with the frame at c.esp (the function's entry, called or jumped to): 1 if
// the division is flawed.
uint32_t p5_test_fdiv(rc::Cpu& c) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x18;
	const uint32_t divisor = c.ebp - 8, dividend = c.ebp - 0x10, result = c.ebp - 0x18;
	rc::fpush(c, fdiv_divisor);
	rc::wrf64(c.mem, divisor, FST(0));
	rc::fpop(c);
	rc::fpush(c, fdiv_dividend);
	rc::wrf64(c.mem, dividend, FST(0));
	rc::fpop(c);
	rc::fpush(c, rc::ldf64(c.mem, dividend));
	rc::farith(c, 0, rc::rdf64(c.mem, divisor), '/', false);
	rc::farith(c, 0, rc::rdf64(c.mem, divisor), '*', false);
	rc::farith(c, 0, rc::rdf64(c.mem, dividend), '-', true);
	rc::wrf64(c.mem, result, FST(0));
	rc::fpop(c);
	rc::fpush(c, rc::ldf64(c.mem, result));
	rc::fcom(c, FST(0), 1.0);
	rc::fpop(c);
	// fnstsw ax; sahf; jbe: greater than 1 unless C0 or C3.
	uint32_t r = 0;
	if (!(rc::fsw(c) & 0x4100)) {
		civ3::push(c, 1);
		r = civ3::pop(c);
	}
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

} // namespace

// The abstract control word of an x87 one. Only its low word counts; the
// original leaves the precision and rounding fields in ecx and edx.
CIV3_CDECL(_abstract_cw) {
	const uint32_t cw = A(0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.ebp);
	civ3::push(c, c.edi);
	civ3::push(c, c.esi);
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
	c.esp += 16;
	c.ecx = cw & x87_pc;
	c.edx = cw & x87_rc;
	return r;
}

// The x87 control word of an abstract one. The original leaves its
// precision field in ecx and 0x300 in edx.
CIV3_CDECL(_hw_cw) {
	const uint32_t a = A(0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	uint32_t r = 0;
	if (a & em_invalid) {
		// mov eax, 1 as push 1; pop eax.
		civ3::push(c, x87_im);
		r = civ3::pop(c);
	}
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
	c.esp += 8;
	c.ecx = a & mcw_pc;
	c.edx = x87_pc_64;
	return r;
}

// Sets the bits of the abstract control word that `mask` selects to `new`'s
// and returns the new abstract control word. The original keeps the x87's
// word in a local that `push ecx` reserves, so its high half is ecx's, and
// writes the new x87 word over its `mask` argument to load it.
CIV3_CDECL(_control87) {
	constexpr uint32_t self = civ3::entries::_control87;
	const uint32_t new_ = A(0), mask = A(1);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.esi);
	rc::wr16(c.mem, c.ebp - 4, c.fpu.cw);
	civ3::push(c, rc::rd32(c.mem, c.ebp - 4));
	c.esi = civ3::call(c, civ3__abstract_cw, {}, self + 0x11);
	c.eax = new_ & mask;
	c.esi = (c.esi & ~mask) | c.eax;
	civ3::push(c, c.esi);
	const uint32_t hw = civ3::call(c, civ3__hw_cw, {}, self + 0x28);
	c.ecx = civ3::pop(c);
	rc::wr32(c.mem, c.ebp + 0xC, hw);
	c.ecx = civ3::pop(c);
	rc::fldcw(c, rc::rd16(c.mem, c.ebp + 0xC));
	const uint32_t r = c.esi;
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

CIV3_CDECL(_controlfp) {
	c.eax = A(1) & em_denormal_keep;
	const uint32_t r = civ3::call(c, civ3__control87, {A(0), c.eax}, civ3::entries::_controlfp + 0x13);
	civ3::pop_ecx(c);
	return r;
}

// 53-bit precision: what Windows starts a thread with, and what the model
// computes in.
CIV3_CDECL(_setdefaultprecision) {
	const uint32_t r = civ3::call(c, civ3__controlfp, {pc_53, mcw_pc}, civ3::entries::_setdefaultprecision + 0xf);
	civ3::pop_ecx(c);
	return r;
}

CIV3_CDECL(_ms_p5_test_fdiv) { return p5_test_fdiv(c); }

// Asks Windows whether the CPU has the flawed FDIV (PF_FLOATING_POINT_
// PRECISION_ERRATA), and runs the test itself where it cannot ask: the
// original jumps to _ms_p5_test_fdiv.
CIV3_CDECL(_ms_p5_mp_test_fdiv) {
	constexpr uint32_t self = civ3::entries::_ms_p5_mp_test_fdiv;
	constexpr uint32_t pf_floating_point_precision_errata = 0;
	const uint32_t kernel32 =
		civ3::call_import(c, civ3::imports::GetModuleHandleA, {civ3::globals::str_KERNEL32}, self + 0xb);
	if (kernel32) {
		const uint32_t present = civ3::call_import(
			c, civ3::imports::GetProcAddress, {kernel32, civ3::globals::str_IsProcessorFeaturePresent}, self + 0x1b);
		if (present) return civ3::call_indirect(c, present, {pf_floating_point_precision_errata}, self + 0x23);
	}
	return p5_test_fdiv(c);
}

// The startup's floating-point initialisation (_FPinit, which _cinit calls):
// the conversion table of printf and scanf, the FDIV check, 53-bit precision
// and no pending exceptions. Returns what _setdefaultprecision returns.
CIV3_CDECL(_fpmath) {
	constexpr uint32_t self = civ3::entries::_fpmath;
	civ3::call(c, civ3__cfltcvt_init, {}, self + 0x5);
	rc::wr32(c.mem, civ3::globals::_adjust_fdiv, civ3::call(c, civ3__ms_p5_mp_test_fdiv, {}, self + 0xa));
	const uint32_t r = civ3::call(c, civ3__setdefaultprecision, {}, self + 0x14);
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
CIV3_REGISTERS(_ftol) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xC;
	const uint16_t cw = c.fpu.cw, chop = cw | x87_rc_chop;
	rc::wr16(c.mem, c.ebp - 2, cw);
	rc::wr16(c.mem, c.ebp - 4, chop);
	const auto r = static_cast<uint64_t>(rc::fist_trunc<int64_t>(c, FST(0)));
	rc::fpop(c);
	rc::wr64(c.mem, c.ebp - 0xC, r);
	c.eax = static_cast<uint32_t>(r);
	c.edx = static_cast<uint32_t>(r >> 32);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}
