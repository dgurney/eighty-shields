// The C runtime's floor, ceil and sin, and the math error path they share
// (MSVC 6, docs/re/crt.md, "Math functions").
//
// The x87 is the model's: every load, store, compare and rounding goes
// through the same rc:: operations as the recompiled instructions, so the
// results, the x87 stack and the stored doubles are the recompiled code's.
// The model sets no exception flags, so where the original reads them
// (_statfp, _math_exit's inexact check) it reads what the recompiled code
// reads. The code is the same in both releases but for sin, which GOG's
// compiler inlined as fsin, and its helpers. Each function keeps the
// original's frame and registers (civ3::push in civ3/include/civ3/override.h).

#include "civ3/override.h"
#include "civ3/view.h"

#include <utility>

CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(_ctrlfp);
CIV3_HAND_WRITTEN(_statfp);
CIV3_HAND_WRITTEN(_clrfp);
CIV3_HAND_WRITTEN(_set_statfp);
CIV3_HAND_WRITTEN(_frnd);
CIV3_HAND_WRITTEN(_sptype);
CIV3_HAND_WRITTEN(_set_exp);
CIV3_HAND_WRITTEN(_decomp);
CIV3_HAND_WRITTEN(_handle_qnan1);
CIV3_HAND_WRITTEN(_except1);
CIV3_HAND_WRITTEN(_raise_exc);
CIV3_HAND_WRITTEN(_handle_exc);
CIV3_HAND_WRITTEN(_umatherr);
CIV3_HAND_WRITTEN(_set_errno);
CIV3_HAND_WRITTEN(_get_fname);
CIV3_HAND_WRITTEN(_errcode);
CIV3_HAND_WRITTEN(_matherr);
#ifdef CIV3_RELEASE_STEAM
CIV3_HAND_WRITTEN(_convertTOStoQNaN);
CIV3_HAND_WRITTEN(_startOneArgErrorHandling);
CIV3_HAND_WRITTEN(_87except);
#endif

namespace {

// The exceptions of the C runtime's math functions (fpieee.h's FP_*), as
// _except1 and _handle_exc take them.
constexpr uint32_t fp_o = 0x1, fp_u = 0x2, fp_z = 0x4, fp_i = 0x8, fp_p = 0x10;
// The x87's exception masks in its control word, and its exception flags in
// the status word (_set_statfp's argument).
constexpr uint32_t x87_im = 0x1, x87_zm = 0x4, x87_om = 0x8, x87_um = 0x10, x87_pm = 0x20;
constexpr uint32_t x87_ie = 0x1, x87_ze = 0x4, x87_oe = 0x8, x87_ue = 0x10, x87_pe = 0x20;
// The status word's condition codes as sahf puts them in the flags: C0 in
// CF, C2 in PF, C3 in ZF.
constexpr uint16_t c0 = 0x100, c2 = 0x400, c3 = 0x4000;
// The operation codes of the math functions (_get_fname's table).
constexpr uint32_t op_floor = 0xB, op_ceil = 0xC;
// _exception's types (math.h), and errno's EDOM and ERANGE.
constexpr uint32_t domain = 1, edom = 0x21, erange = 0x22;
// The whole control word for _ctrlfp.
constexpr uint32_t all_bits = 0xFFFF;

// The x87 instructions on qword memory, as the recompiled code runs them:
// fld quiets a signalling NaN, fcomp compares what is in memory.
void fld(rc::Cpu& c, uint32_t a) { rc::fpush(c, rc::ldf64(c.mem, a)); }
void fstp(rc::Cpu& c, uint32_t a) {
	rc::wrf64(c.mem, a, FST(0));
	rc::fpop(c);
}
void fcomp(rc::Cpu& c, uint32_t a) {
	rc::fcom(c, FST(0), rc::rdf64(c.mem, a));
	rc::fpop(c);
}
// fnstsw ax, for a sahf.
uint16_t fnstsw_ax(rc::Cpu& c) {
	const uint16_t sw = rc::fsw(c);
	c.eax = (c.eax & 0xFFFF0000u) | sw;
	return sw;
}
// push ecx; push ecx; fstp qword [esp]: a double argument.
void push_double(rc::Cpu& c) {
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	fstp(c, c.esp);
}
// push n; pop eax: the original's short way to load a small constant, which
// leaves it below esp.
uint32_t push_pop(rc::Cpu& c, uint32_t n) {
	rc::wr32(c.mem, c.esp - 4, n);
	return n;
}
uint32_t sext16(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }

// _raise_exc's _FPIEEE_RECORD: the cause bit of each FP_* flag and the
// Windows exception code it raises, in the order it tests them; its status
// bit of each exception flag of the status word; and the enable bit of each
// exception mask of the control word.
struct ExceptionCause {
	uint32_t flag, status, cause;
};
constexpr ExceptionCause exception_causes[] = {{fp_p, 0xC000008Fu, 1}, {fp_u, 0xC0000093u, 2},
                                               {fp_o, 0xC0000091u, 4}, {fp_z, 0xC000008Eu, 8},
                                               {fp_i, 0xC0000090u, 0x10}};
constexpr std::pair<uint32_t, uint32_t> status_bits[] = {
	{x87_ie, 0x10}, {x87_ze, 8}, {x87_oe, 4}, {x87_ue, 2}, {x87_pe, 1}};
constexpr std::pair<uint32_t, uint32_t> enable_masks[] = {
	{0x10, x87_im}, {8, x87_zm}, {4, x87_om}, {2, x87_um}, {1, x87_pm}};

// floor and ceil: x rounded under the control word `cw` (floor's rounds down,
// ceil's up, both with every exception masked and 64-bit precision), the
// caller's control word restored. An infinity comes back as it is, a NaN
// through _handle_qnan1 (the load quiets a signalling one, so _sptype sees a
// quiet NaN), and an inexact result with the precision exception unmasked
// through _except1.
void round_with(rc::Cpu& c, uint32_t self, uint32_t cw, uint32_t op) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	const uint32_t x = c.ebp + 8, result = c.ebp - 8;
	c.esi = all_bits;
	civ3::push(c, c.esi);
	civ3::push(c, rc::rd32(c.mem, cw));
	civ3::call(c, civ3__ctrlfp, {}, self + 0x18);
	fld(c, x);
	c.ecx = civ3::pop(c);
	c.ebx = c.eax;
	c.eax = rc::rd32(c.mem, x + 6);
	c.ecx = civ3::pop(c);
	civ3::push(c, c.ecx);
	c.eax &= 0xFFFF7FF0u;
	civ3::push(c, c.ecx);
	fstp(c, c.esp);
	const auto restore = [&](uint32_t ret, uint32_t value) {
		civ3::push(c, c.esi);
		civ3::push(c, c.ebx);
		civ3::call(c, civ3__ctrlfp, {}, self + ret);
		fld(c, value);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
	};
	const auto except = [&](uint32_t flags) {
		push_double(c);
		fld(c, x);
		push_double(c);
		civ3::push(c, op);
		civ3::push(c, flags);
		civ3::call(c, civ3__except1, {}, self + 0xc8);
		c.esp += 0x1C;
	};
	if ((c.eax & 0xFFFF) == 0x7FF0) {
		civ3::call(c, civ3__sptype, {}, self + 0x36);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		const auto type = static_cast<int32_t>(c.eax);
		if (type > 0 && type <= 2) {
			restore(0x62, x);
		} else if (type == 3) {
			fld(c, x);
			civ3::push(c, c.ebx);
			push_double(c);
			civ3::push(c, op);
			civ3::call(c, civ3__handle_qnan1, {}, self + 0x56);
			c.esp += 0x10;
		} else {
			// A signalling NaN, quieted by the addition.
			fld(c, x);
			rc::farith(c, 0, rc::rdf64(c.mem, civ3::globals::math_one), '+', false);
			civ3::push(c, c.ebx);
			except(fp_i);
		}
	} else {
		civ3::call(c, civ3__frnd, {}, self + 0x8b);
		fstp(c, result);
		fld(c, result);
		fcomp(c, x);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		if (fnstsw_ax(c) & c3 || c.ebx & x87_pm) {
			restore(0xa2, result);
		} else {
			fld(c, result);
			civ3::push(c, c.ebx);
			except(fp_p);
		}
	}
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

} // namespace

// floor(x) and ceil(x).
CIV3_CDECL_X87(floor) { round_with(c, civ3::entries::floor, civ3::globals::floor_cw, op_floor); }
CIV3_CDECL_X87(ceil) { round_with(c, civ3::entries::ceil, civ3::globals::ceil_cw, op_ceil); }

// x rounded under the control word's rounding control, through memory.
CIV3_CDECL_X87(_frnd) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	fld(c, c.ebp + 8);
	FST(0) = rc::fround(c, FST(0));
	fstp(c, c.ebp - 8);
	fld(c, c.ebp - 8);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

// _ctrlfp(new, mask): sets the bits of the control word that `mask` selects
// to new's and returns the old control word, sign-extended. The original
// keeps the old word in a local that `push ecx` reserves, so the new word's
// high half is ecx's, and writes it over its `mask` argument to load it.
CIV3_CDECL(_ctrlfp) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	rc::wr16(c.mem, c.ebp - 4, c.fpu.cw);
	const uint32_t mask = rc::rd32(c.mem, c.ebp + 0xC);
	c.eax = mask & rc::rd32(c.mem, c.ebp + 8);
	c.ecx = (~mask & rc::rd32(c.mem, c.ebp - 4)) | c.eax;
	rc::wr32(c.mem, c.ebp + 0xC, c.ecx);
	rc::fldcw(c, rc::rd16(c.mem, c.ebp + 0xC));
	const uint32_t r = sext16(rc::rd16(c.mem, c.ebp - 4));
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// The status word, sign-extended; _clrfp clears its exceptions after.
CIV3_CDECL(_statfp) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	rc::wr16(c.mem, c.ebp - 2, rc::fsw(c));
	const uint32_t r = sext16(rc::rd16(c.mem, c.ebp - 2));
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

CIV3_CDECL(_clrfp) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	rc::wr16(c.mem, c.ebp - 2, rc::fsw(c));
	c.fpu.sw &= 0x7F00; // fnclex
	const uint32_t r = sext16(rc::rd16(c.mem, c.ebp - 2));
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// _set_statfp(flags): raises the x87 exceptions of the status-word flags by
// doing what raises them on the x87, an invalid conversion, an overflowing
// and an underflowing store, a division by zero and an inexact store, which
// on the model raise nothing. The invalid conversion's integer indefinite
// goes over the argument. It leaves eax but for the overflow, after which ax
// is the status word.
CIV3_CDECL(_set_statfp) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t flags = rc::rd8(c.mem, c.ebp + 8);
	c.ecx = (c.ecx & 0xFFFFFF00u) | flags;
	if (flags & x87_ie) {
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::statfp_huge));
		rc::wr32(c.mem, c.ebp + 8, static_cast<uint32_t>(rc::fist<int32_t>(c, FST(0))));
		rc::fpop(c);
	}
	if (flags & x87_oe) {
		fnstsw_ax(c);
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::statfp_huge));
		fstp(c, c.ebp - 8);
		fnstsw_ax(c);
	}
	if (flags & x87_ue) {
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::statfp_tiny));
		fstp(c, c.ebp - 8);
	}
	if (flags & x87_ze) {
		rc::fpush(c, 0.0);
		rc::fpush(c, 1.0);
		rc::farith(c, 1, FST(0), '/', true);
		rc::fpop(c);
		rc::fpop(c);
	}
	if (flags & x87_pe) {
		rc::fpush(c, 3.141592653589793238);
		fstp(c, c.ebp - 8);
	}
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// _sptype(x): 1 for +inf, 2 for -inf, 3 for a quiet NaN, 4 for a signalling
// one, 0 for anything else. It looks at the high word for the NaNs, and
// leaves it masked in ecx; edx is 0.
CIV3_CDECL(_sptype) {
	civ3::push(c, c.ebp);
	const uint32_t lo = rc::rd32(c.mem, c.esp + 8), hi = rc::rd32(c.mem, c.esp + 0xC);
	c.edx = 0;
	uint32_t r = 0;
	if (hi == 0x7FF00000u && !lo) {
		r = push_pop(c, 1);
	} else if (hi == 0xFFF00000u && !lo) {
		r = push_pop(c, 2);
	} else {
		c.ecx = rc::rd32(c.mem, c.esp + 0xE) & 0x7FF8;
		if (c.ecx == 0x7FF8) r = push_pop(c, 3);
		else if (c.ecx == 0x7FF0 && (hi & 0x7FFFF || lo)) r = push_pop(c, 4);
	}
	c.ebp = civ3::pop(c);
	return r;
}

// _set_exp(x, exp): x with its exponent field exp + 0x3FE, which carries
// into the sign above 0x7FF.
CIV3_CDECL_X87(_set_exp) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	c.eax = rc::rd32(c.mem, c.ebp + 0x10);
	c.ecx = rc::rd32(c.mem, c.ebp + 0xE);
	fld(c, c.ebp + 8);
	c.eax += 0x3FE;
	c.ecx &= 0xFFFF800Fu;
	fstp(c, c.ebp - 8);
	c.eax = c.eax << 4 | c.ecx;
	rc::wr16(c.mem, c.ebp - 2, static_cast<uint16_t>(c.eax));
	fld(c, c.ebp - 8);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

// _decomp(x, &exp): the mantissa of x from 0.5 to 1, and its exponent. A
// denormal is normalised in place, over the argument. Zero (and a NaN, which
// compares as equal) gives 0 and 0.
CIV3_CDECL_X87(_decomp) {
	constexpr uint32_t self = civ3::entries::_decomp;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t x = c.ebp + 8, mantissa = c.ebp - 8;
	fld(c, x);
	fcomp(c, civ3::globals::math_zero);
	civ3::push(c, c.esi);
	if (fnstsw_ax(c) & c3) {
		rc::fpush(c, 0.0);
		c.esi = 0;
		fstp(c, mantissa);
	} else {
		c.ecx = 0;
		const bool denormal = !(rc::rd16(c.mem, x + 6) & 0x7FF0) &&
		                      (rc::rd32(c.mem, x + 4) & 0xFFFFF || rc::rd32(c.mem, x));
		const auto set_exp = [&](uint32_t ret) {
			fld(c, x);
			civ3::push(c, c.ecx);
			civ3::push(c, c.ecx);
			civ3::push(c, c.ecx);
			fstp(c, c.esp);
			civ3::call(c, civ3__set_exp, {}, self + ret);
		};
		if (denormal) {
			fld(c, x);
			fcomp(c, civ3::globals::math_zero);
			c.esi = static_cast<uint32_t>(-0x3FD);
			c.eax = fnstsw_ax(c) & c0 ? push_pop(c, 1) : 0;
			while (!(rc::rd8(c.mem, x + 6) & 0x10)) {
				rc::wr32(c.mem, x + 4, rc::rd32(c.mem, x + 4) << 1);
				if (rc::rd8(c.mem, x + 3) & 0x80) rc::wr32(c.mem, x + 4, rc::rd32(c.mem, x + 4) | 1);
				rc::wr32(c.mem, x, rc::rd32(c.mem, x) << 1);
				--c.esi;
			}
			rc::wr16(c.mem, x + 6, rc::rd16(c.mem, x + 6) & 0xFFEF);
			if (c.eax != c.ecx) rc::wr8(c.mem, x + 7, rc::rd8(c.mem, x + 7) | 0x80);
			set_exp(0x87);
			fstp(c, mantissa);
			c.esp += 0xC;
		} else {
			set_exp(0x9d);
			c.eax = rc::rd32(c.mem, x + 6);
			c.esp += 0xC;
			fstp(c, mantissa);
			c.eax = (c.eax >> 4 & 0xFFFF0000u) | (c.eax >> 4 & 0x7FF);
			c.esi = sext16(c.eax) - 0x3FE;
		}
	}
	c.eax = rc::rd32(c.mem, c.ebp + 0x10);
	fld(c, mantissa);
	rc::wr32(c.mem, c.eax, c.esi);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

// _handle_qnan1(op, x, cw): a quiet NaN argument of a one-argument function:
// _umatherr's domain error when a matherr of the program's would see it
// (_matherr_flag 0), else errno EDOM; either way the control word cw and x as
// the result.
CIV3_CDECL_X87(_handle_qnan1) {
	constexpr uint32_t self = civ3::entries::_handle_qnan1;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t op = c.ebp + 8, x = c.ebp + 0xC, cw = c.ebp + 0x14;
	if (!rc::rd32(c.mem, civ3::globals::_matherr_flag)) {
		civ3::push(c, rc::rd32(c.mem, cw));
		fld(c, x);
		push_double(c);
		rc::fpush(c, 0.0);
		push_double(c);
		fld(c, x);
		push_double(c);
		civ3::push(c, rc::rd32(c.mem, op));
		civ3::push(c, domain);
		civ3::call(c, civ3__umatherr, {}, self + 0x30);
		c.esp += 0x24;
	} else {
		const uint32_t err = civ3::call(c, civ3__errno, {}, self + 0x3a);
		civ3::push(c, all_bits);
		rc::wr32(c.mem, err, edom);
		civ3::push(c, rc::rd32(c.mem, cw));
		civ3::call(c, civ3__ctrlfp, {}, self + 0x4d);
		fld(c, x);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
	}
	c.ebp = civ3::pop(c);
}

// _except1(flags, op, arg, result, cw): an exception of a one-argument
// function. _handle_exc gives the masked exceptions' results; an unmasked
// one goes to _raise_exc, which raises it as a Windows exception (the HLE
// traps there). Then, as _handle_qnan1, _umatherr or errno, and the result
// with the control word cw.
CIV3_CDECL_X87(_except1) {
	constexpr uint32_t self = civ3::entries::_except1;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x58;
	const uint32_t flags = c.ebp + 8, op = c.ebp + 0xC, arg = c.ebp + 0x10, result = c.ebp + 0x18,
	               cw = c.ebp + 0x20, record = c.ebp - 0x58;
	civ3::push(c, rc::rd32(c.mem, cw));
	civ3::push(c, result);
	civ3::push(c, rc::rd32(c.mem, flags));
	civ3::call(c, civ3__handle_exc, {}, self + 0x15);
	c.esp += 0xC;
	if (!c.eax) {
		c.eax = result;
		rc::wr32(c.mem, c.ebp - 0x20, rc::rd32(c.mem, c.ebp - 0x20) & ~1u);
		civ3::push(c, c.eax);
		c.eax = arg;
		civ3::push(c, c.eax);
		c.eax = cw;
		civ3::push(c, rc::rd32(c.mem, op));
		civ3::push(c, rc::rd32(c.mem, flags));
		civ3::push(c, c.eax);
		c.eax = record;
		civ3::push(c, c.eax);
		civ3::call(c, civ3__raise_exc, {}, self + 0x3b);
		c.esp += 0x18;
	}
	civ3::push(c, rc::rd32(c.mem, flags));
	civ3::call(c, civ3__errcode, {}, self + 0x46);
	c.ecx = civ3::pop(c);
	if (!rc::rd32(c.mem, civ3::globals::_matherr_flag) && c.eax) {
		civ3::push(c, rc::rd32(c.mem, cw));
		fld(c, result);
		push_double(c);
		rc::fpush(c, 0.0);
		push_double(c);
		fld(c, arg);
		push_double(c);
		civ3::push(c, rc::rd32(c.mem, op));
		civ3::push(c, c.eax);
		civ3::call(c, civ3__umatherr, {}, self + 0x77);
		c.esp += 0x24;
	} else {
		civ3::push(c, c.eax);
		civ3::call(c, civ3__set_errno, {}, self + 0x82);
		rc::wr32(c.mem, c.esp, all_bits);
		civ3::push(c, rc::rd32(c.mem, cw));
		civ3::call(c, civ3__ctrlfp, {}, self + 0x91);
		fld(c, result);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
	}
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

// _raise_exc(record, &cw, flags, op, &arg, &result): fills the
// _FPIEEE_RECORD at `record` (the exception's cause and enable bits, the
// status, the control word's rounding and precision, the operation, the
// argument and the result), raises the exception's Windows code with
// RaiseException, and takes back what a handler left in the record: the
// masks, rounding and precision into *cw, and the result. Its rounding
// and precision go to the wrong fields of the control word, the
// original's bug.
CIV3_CDECL(_raise_exc) {
	constexpr uint32_t self = civ3::entries::_raise_exc;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t code = c.ebp + 0x10;
	const auto rec = [&] { return rc::rd32(c.mem, c.ebp + 8); };
	const auto set = [&](uint32_t off, uint32_t v) { rc::wr32(c.mem, rec() + off, v); };
	const auto get = [&](uint32_t off) { return rc::rd32(c.mem, rec() + off); };
	c.ecx = rec();
	c.eax = 0;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	set(4, 0);
	civ3::push(c, c.edi);
	civ3::push(c, 1);
	set(8, 0);
	c.ebx = civ3::pop(c);
	set(0xC, 0);
	c.ecx = (rec() & 0xFFFFFF00u) | rc::rd8(c.mem, code);
	const uint32_t flags = c.ecx & 0xFF;
	// The cause, and the exception code to raise: the last of these.
	for (const ExceptionCause& e : exception_causes) {
		if (!(flags & e.flag)) continue;
		c.eax = rec();
		rc::wr32(c.mem, code, e.status);
		set(4, get(4) | e.cause);
	}
	// The enable bits: the exceptions the control word unmasks.
	c.esi = rc::rd32(c.mem, c.ebp + 0xC);
	const auto cw = [&] { return rc::rd32(c.mem, c.esi); };
	c.eax = rec();
	civ3::push(c, 2);
	c.edx = get(8) & ~0x10u;
	c.ecx = (~cw() & c.ebx) << 4 | c.edx;
	c.edi = civ3::pop(c);
	set(8, c.ecx);
	const auto enable = [&](uint32_t bit, uint32_t v) {
		c.eax = rec();
		c.edx = get(8) & ~bit;
		c.ecx = v | c.edx;
		set(8, c.ecx);
	};
	enable(8, (~cw() & 4) << 1);
	enable(4, ~cw() >> 1 & 4);
	enable(2, ~cw() >> 3 & c.edi);
	enable(1, ~cw() >> 5 & c.ebx);
	// The status: the exceptions the status word has.
	c.eax = civ3::call(c, civ3__statfp, {}, self + 0xfb);
	const uint32_t sw = c.eax;
	for (const auto& [flag, status] : status_bits) {
		if (!(sw & flag)) continue;
		if (flag == x87_pe) c.eax = rec();
		else c.ecx = rec();
		set(0xC, get(0xC) | status);
	}
	// The rounding.
	c.eax = cw() & 0xC00;
	c.ecx = 0xC00;
	switch (c.eax) {
	case 0: c.eax = rec(); set(0, get(0) & ~3u); break;
	case 0x400: c.eax = rec(); c.ecx = (get(0) & ~2u) | c.ebx; set(0, c.ecx); break;
	case 0x800: c.eax = rec(); c.ecx = (get(0) & ~1u) | c.edi; set(0, c.ecx); break;
	default: c.eax = rec(); set(0, get(0) | 3); break;
	}
	// The precision.
	c.eax = cw() & 0x300;
	c.ecx = 0x300;
	switch (c.eax) {
	case 0: c.eax = rec(); c.ecx = (get(0) & 0xFFFFFFEBu) | 8; set(0, c.ecx); break;
	case 0x200: c.eax = rec(); c.ecx = (get(0) & 0xFFFFFFE7u) | 4; set(0, c.ecx); break;
	case 0x300: c.eax = rec(); set(0, get(0) & 0xFFFFFFE3u); break;
	}
	// The operation, the operand's and the result's formats, the operand and
	// the result.
	c.eax = rec();
	c.edx = get(0) & 0xFFFE001Fu;
	c.ecx = (rc::rd32(c.mem, c.ebp + 0x14) & 0xFFF) << 5 | c.edx;
	set(0, c.ecx);
	c.eax = rec();
	set(0x20, get(0x20) | c.ebx);
	c.ecx = (get(0x20) & 0xFFFFFFE3u) | c.edi;
	set(0x20, c.ecx);
	c.eax = rc::rd32(c.mem, c.ebp + 0x18);
	fld(c, c.eax);
	c.eax = rec();
	fstp(c, c.eax + 0x10);
	set(0x50, get(0x50) | c.ebx);
	c.ecx = (get(0x50) & 0xFFFFFFE3u) | c.edi;
	c.edi = rc::rd32(c.mem, c.ebp + 0x1C);
	set(0x50, c.ecx);
	c.eax = rec();
	fld(c, c.edi);
	fstp(c, c.eax + 0x40);
	civ3::call(c, civ3__clrfp, {}, self + 0x20b);
	c.eax = c.ebp + 8;
	civ3::call_import(c, civ3::imports::RaiseException, {rc::rd32(c.mem, code), 0, c.ebx, c.eax}, self + 0x21b);
	// What the handler left: the masks it disabled, the rounding and the
	// precision.
	c.eax = rec();
	for (const auto& [enable_bit, mask] : enable_masks)
		if (get(8) & enable_bit) rc::wr32(c.mem, c.esi, cw() & ~mask);
	c.edx = 0xFFFFF3FFu;
	switch (get(0) & 3) {
	case 0: c.ecx = 0; rc::wr32(c.mem, c.esi, cw() & c.edx); break;
	case 1: c.ecx = (cw() & 0xFFFFF7FFu) | 0x400; rc::wr32(c.mem, c.esi, c.ecx); break;
	case 2: c.ecx = (cw() & 0xFFFFFBFFu) | 0x800; rc::wr32(c.mem, c.esi, c.ecx); break;
	default: c.ecx = 0; rc::wr8(c.mem, c.esi + 1, rc::rd8(c.mem, c.esi + 1) | 0xC); break;
	}
	switch (const uint32_t precision = get(0) >> 2 & 7) {
	case 0: c.ecx = (cw() & c.edx) | 0x300; rc::wr32(c.mem, c.esi, c.ecx); break;
	case 1: c.ecx = (cw() & c.edx) | 0x200; rc::wr32(c.mem, c.esi, c.ecx); break;
	case 2: c.ecx = 0; rc::wr32(c.mem, c.esi, cw() & c.edx); break;
	default: c.ecx = precision - 2; break;
	}
	fld(c, c.eax + 0x40);
	fstp(c, c.edi);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// _handle_exc(flags, &result, cw): the results of the exceptions that cw
// masks, as the x87 would give them, raised in the status word with
// _set_statfp: an invalid operation and a division by zero keep the result,
// an overflow gives the largest double or infinity by the rounding, an
// underflow denormalises the result (and is inexact if that loses bits or
// gives zero). 1 if every exception of the flags was masked, so handled.
CIV3_CDECL(_handle_exc) {
	constexpr uint32_t self = civ3::entries::_handle_exc;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xC;
	const uint32_t presult = c.ebp + 0xC, cw = c.ebp + 0x10, value = c.ebp - 0xC;
	c.eax = rc::rd32(c.mem, c.ebp + 8);
	civ3::push(c, c.ebx);
	civ3::push(c, c.edi);
	c.edi = c.eax & 0x1F;
	civ3::push(c, 1);
	c.ebx = civ3::pop(c);
	const auto raise = [&](uint32_t flag, uint32_t ret) {
		civ3::push(c, flag);
		civ3::call(c, civ3__set_statfp, {}, self + ret);
		c.ecx = civ3::pop(c);
	};
	const auto masked = [&](uint32_t mask) { return rc::rd32(c.mem, cw) & mask; };
	if (c.eax & fp_i && masked(x87_im)) {
		raise(x87_ie, 0x22);
		c.edi &= ~fp_i;
	} else if (c.eax & fp_z && masked(x87_zm)) {
		raise(x87_ze, 0x3c);
		c.edi &= ~fp_z;
	} else if (c.eax & fp_o && masked(x87_om)) {
		raise(x87_oe, 0x5e);
		c.eax = 0xC00;
		// The result by the rounding and the sign: the largest double or
		// infinity. To nearest and towards zero, the original loads it
		// before it looks at the comparison.
		const uint32_t rounding = rc::rd32(c.mem, cw) & c.eax;
		const uint32_t big = civ3::globals::math_dbl_max, inf = civ3::globals::math_infinity;
		c.ecx = rc::rd32(c.mem, presult);
		fld(c, c.ecx);
		fcomp(c, civ3::globals::math_zero);
		const auto above = [&] { return !(fnstsw_ax(c) & (c0 | c3)); };
		switch (rounding) {
		case 0:
		case 0xC00:
			fld(c, rounding ? big : inf);
			if (!above()) FST(0) = -FST(0);
			break;
		case 0x400: // down
			if (above()) {
				fld(c, big);
			} else {
				fld(c, inf);
				FST(0) = -FST(0);
			}
			break;
		default: // up
			if (above()) {
				fld(c, inf);
			} else {
				fld(c, big);
				FST(0) = -FST(0);
			}
			break;
		}
		fstp(c, value);
		fld(c, value);
		fstp(c, c.ecx);
		c.edi &= ~fp_o;
	} else if (c.eax & fp_u && masked(x87_um)) {
		civ3::push(c, c.esi);
		c.esi = 0;
		if (c.eax & fp_p) c.esi = c.ebx;
		c.eax = rc::rd32(c.mem, presult);
		fld(c, c.eax);
		fstp(c, value);
		fld(c, value);
		fcomp(c, civ3::globals::math_zero);
		if (fnstsw_ax(c) & c3) {
			c.esi = c.ebx;
		} else {
			fld(c, value);
			c.eax = c.ebp - 4;
			civ3::push(c, c.eax);
			push_double(c);
			civ3::call(c, civ3__decomp, {}, self + 0x165);
			c.eax = rc::rd32(c.mem, c.ebp - 4);
			c.esp += 0xC;
			fstp(c, value);
			c.ecx = c.eax - 0x600;
			if (static_cast<int32_t>(c.ecx) < -0x432) {
				// Below the denormals: zero, and inexact.
				rc::fpush(c, 0.0);
				c.esi = c.ebx;
				fstp(c, value);
			} else {
				fld(c, value);
				fcomp(c, civ3::globals::math_zero);
				c.edx = fnstsw_ax(c) & c0 ? c.ebx : 0;
				// The mantissa with its hidden bit, shifted right into the
				// denormals; a bit shifted out makes it inexact.
				c.eax = (rc::rd8(c.mem, c.ebp - 6) & 0xF) | 0x10;
				rc::wr16(c.mem, c.ebp - 6, static_cast<uint16_t>(c.eax));
				c.eax = static_cast<uint32_t>(-0x3FD);
				if (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.eax)) {
					c.eax -= c.ecx;
					do {
						if (rc::rd8(c.mem, value) & c.ebx && !c.esi) c.esi = c.ebx;
						rc::wr32(c.mem, value, rc::rd32(c.mem, value) >> 1);
						if (rc::rd8(c.mem, value + 4) & c.ebx)
							rc::wr8(c.mem, value + 3, rc::rd8(c.mem, value + 3) | 0x80);
						rc::wr32(c.mem, value + 4, rc::rd32(c.mem, value + 4) >> 1);
					} while (--c.eax);
				}
				if (c.edx) {
					fld(c, value);
					FST(0) = -FST(0);
					fstp(c, value);
				}
			}
			fld(c, value);
			c.eax = rc::rd32(c.mem, presult);
			fstp(c, c.eax);
		}
		const bool inexact = c.esi;
		c.esi = civ3::pop(c);
		if (inexact) raise(x87_ue, 0x1f1);
		c.edi &= ~fp_u;
	}
	if (rc::rd8(c.mem, c.ebp + 8) & fp_p && masked(x87_pm)) {
		raise(x87_pe, 0x208);
		c.edi &= ~fp_p;
	}
	const uint32_t r = !c.edi;
	c.edi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// _umatherr(type, op, arg1, arg2, result, cw): the program's matherr gets
// the _exception of a function _get_fname knows, with the control word cw
// restored, and errno is set unless it handles it; its result is the
// function's. For an unknown function, errno and the result as it is.
CIV3_CDECL_X87(_umatherr) {
	constexpr uint32_t self = civ3::entries::_umatherr;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x20;
	const uint32_t exc = c.ebp - 0x20, cw = c.ebp + 0x28;
	civ3::push(c, rc::rd32(c.mem, c.ebp + 0xC));
	c.eax = civ3::call(c, civ3__get_fname, {}, self + 0xe);
	c.ecx = civ3::pop(c);
	rc::wr32(c.mem, exc + 4, c.eax);
	if (c.eax) {
		// The type, arg1, arg2 and the result, by dwords, in the original's
		// order.
		c.eax = rc::rd32(c.mem, c.ebp + 0x10);
		civ3::push(c, c.esi);
		rc::wr32(c.mem, exc + 8, c.eax);
		c.eax = rc::rd32(c.mem, c.ebp + 0x14);
		rc::wr32(c.mem, exc + 0xC, c.eax);
		c.eax = rc::rd32(c.mem, c.ebp + 0x18);
		c.esi = rc::rd32(c.mem, c.ebp + 8);
		rc::wr32(c.mem, exc + 0x10, c.eax);
		c.eax = rc::rd32(c.mem, c.ebp + 0x1C);
		civ3::push(c, all_bits);
		civ3::push(c, rc::rd32(c.mem, cw));
		rc::wr32(c.mem, exc + 0x14, c.eax);
		c.eax = rc::rd32(c.mem, c.ebp + 0x20);
		rc::wr32(c.mem, exc, c.esi);
		rc::wr32(c.mem, exc + 0x18, c.eax);
		c.eax = rc::rd32(c.mem, c.ebp + 0x24);
		rc::wr32(c.mem, exc + 0x1C, c.eax);
		civ3::call(c, civ3__ctrlfp, {}, self + 0x4e);
		c.eax = exc;
		civ3::push(c, c.eax);
		civ3::call(c, civ3__matherr, {}, self + 0x57);
		c.esp += 0xC;
		if (!c.eax) {
			civ3::push(c, c.esi);
			civ3::call(c, civ3__set_errno, {}, self + 0x64);
			c.ecx = civ3::pop(c);
		}
		fld(c, exc + 0x18);
		c.esi = civ3::pop(c);
	} else {
		civ3::push(c, all_bits);
		civ3::push(c, rc::rd32(c.mem, cw));
		civ3::call(c, civ3__ctrlfp, {}, self + 0x78);
		civ3::push(c, rc::rd32(c.mem, c.ebp + 8));
		civ3::call(c, civ3__set_errno, {}, self + 0x80);
		fld(c, c.ebp + 0x20);
		c.esp += 0xC;
	}
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

// _set_errno(type): EDOM for a domain error, ERANGE for a singularity, an
// overflow or an underflow, nothing for the others.
CIV3_CDECL(_set_errno) {
	constexpr uint32_t self = civ3::entries::_set_errno;
	const auto type = static_cast<int32_t>(A(0));
	if (type == 1) {
		const uint32_t err = civ3::call(c, civ3__errno, {}, self + 0x21);
		rc::wr32(c.mem, err, edom);
		return err;
	}
	if (type < 1 || type > 3) return A(0);
	const uint32_t err = civ3::call(c, civ3__errno, {}, self + 0x15);
	rc::wr32(c.mem, err, erange);
	return err;
}

// _get_fname(op): the name of the math function with that operation code, or
// null. It leaves the entry's index in ecx (the number of entries if none)
// and the last code it compared in edx.
CIV3_CDECL(_get_fname) {
	constexpr uint32_t table = civ3::globals::_fnametab, entries = 27;
	for (c.ecx = 0; c.ecx < entries; ++c.ecx) {
		c.edx = rc::rd32(c.mem, table + 8 * c.ecx);
		if (c.edx == A(0)) return rc::rd32(c.mem, table + 8 * c.ecx + 4);
	}
	return 0;
}

// _errcode(flags): the _exception type of the FP_* flags: 5 for the partial
// loss of significance (0x20), then a domain error for an invalid
// operation, a singularity for a division by zero, an overflow, an
// underflow, and 0.
CIV3_CDECL(_errcode) {
	const uint32_t flags = A(0) & 0xFF;
	c.eax = (c.eax & 0xFFFFFF00u) | flags;
	if (flags & 0x20) return push_pop(c, 5);
	if (flags & fp_i) return push_pop(c, 1);
	if (flags & fp_z) return push_pop(c, 2);
	if (flags & fp_o) return push_pop(c, 3);
	return (flags & fp_u) << 1;
}

// The C runtime's default matherr: the program has none, so nothing is
// handled.
CIV3_CDECL(_matherr) {
	static_cast<void>(c);
	return 0;
}

#ifdef CIV3_RELEASE_STEAM

namespace {

// sin's exits, which return from it with the control word it saved below its
// return address (with the high half of edx, which it pops into edx).
// _fast_exit restores the control word.
void fast_exit(rc::Cpu& c) {
	if (rc::rd16(c.mem, c.esp) != 0x27F) rc::fldcw(c, rc::rd16(c.mem, c.esp));
	c.edx = civ3::pop(c);
}

// _math_exit: the same, but when the precision exception is masked and the
// status word has it, which on the model it only has if it had it before
// (fsin raises nothing), it goes through the error handling as an inexact
// result.
void math_exit(rc::Cpu& c) {
	const uint16_t cw = rc::rd16(c.mem, c.esp);
	c.eax = (c.eax & 0xFFFF0000u) | cw;
	if (cw == 0x27F) {
		c.edx = civ3::pop(c);
		return;
	}
	c.eax &= 0xFFFF0020u;
	if (c.eax & 0x20) {
		c.eax = (c.eax & 0xFFFF0000u) | (rc::fsw(c) & 0x20);
		if (c.eax & 0x20) {
			c.eax = 8;
			// _math_exit's call, which follows _startOneArgErrorHandling.
			civ3::call(c, civ3__startOneArgErrorHandling, {}, civ3::entries::_startOneArgErrorHandling + 0x117);
			c.edx = civ3::pop(c);
			return;
		}
	}
	rc::fldcw(c, cw);
	c.edx = civ3::pop(c);
}

} // namespace

// sin(x) (Steam's; GOG's compiler emits fsin inline): fsin under the
// control word 0x27F, with the argument reduced by 2pi with fprem1 when it
// is beyond fsin's range. A NaN or an infinity goes through the error
// handling as a domain error, with a NaN quieted (a quiet one is no error),
// an infinity giving the real indefinite. _fload_withFB, which loads the
// argument and says in ZF whether it is one of those, and the exits are
// done here: they return in the flags, or from sin.
CIV3_CDECL_X87(sin) {
	constexpr uint32_t self = civ3::entries::sin;
	constexpr uint32_t op_sin = 0x1E;
	// lea edx, [esp+4]; call _fload_withFB, whose frame is below sin's.
	c.edx = c.esp + 4;
	rc::wr32(c.mem, c.esp - 4, self + 0x9);
	c.eax = rc::rd32(c.mem, c.edx + 4) & 0x7FF00000u;
	const bool special = c.eax == 0x7FF00000u;
	if (special) {
		// The double as an 80-bit value with the exponent all ones, which
		// loads without quieting a signalling NaN.
		const uint32_t hi = rc::rd32(c.mem, c.edx + 4), lo = rc::rd32(c.mem, c.edx), at = c.esp - 0xE;
		rc::wr32(c.mem, at + 6, hi | 0x7FFF0000u);
		c.ecx = lo << 11;
		rc::wr32(c.mem, at + 4, hi << 11 | lo >> 21);
		rc::wr32(c.mem, at, c.ecx);
		rc::fpush(c, rc::rdf80(c.mem, at));
		c.eax = hi;
	} else {
		fld(c, c.edx);
	}
	// The body: the control word saved over edx's low half.
	civ3::push(c, c.edx);
	rc::wr16(c.mem, c.esp, c.fpu.cw);
	if (!special) {
		if (rc::rd16(c.mem, c.esp) != 0x27F) rc::fldcw(c, rc::rd16(c.mem, civ3::globals::sin_cw));
		rc::fsin(c);
		if (fnstsw_ax(c) & c2) {
			rc::fpush(c, rc::rdf80(c.mem, civ3::globals::sin_two_pi));
			std::swap(FST(0), FST(1));
			do rc::fprem(c, true);
			while (fnstsw_ax(c) & c2);
			FST(1) = FST(0);
			rc::fpop(c);
			rc::fsin(c);
		}
		if (rc::rd32(c.mem, civ3::globals::_fastflag)) return fast_exit(c);
		c.edx = op_sin;
		c.ecx = civ3::globals::str_sin;
		return math_exit(c);
	}
	if (c.eax & 0xFFFFF || rc::rd32(c.mem, c.esp + 8)) {
		civ3::call(c, civ3__convertTOStoQNaN, {}, self + 0x5e);
	} else {
		rc::fpop(c);
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::real_indefinite));
		c.eax = 1;
	}
	if (rc::rd32(c.mem, civ3::globals::_fastflag)) return fast_exit(c);
	c.edx = op_sin;
	c.ecx = civ3::globals::str_sin;
	civ3::call(c, civ3__startOneArgErrorHandling, {}, self + 0x98);
	c.edx = civ3::pop(c);
}

// The NaN in ST(0), whose high dword is in eax: 7 for a quiet one, which is
// no error, else quieted by an addition, and 1 (a domain error).
CIV3_REGISTERS(_convertTOStoQNaN) {
	if (c.eax & 0x80000) {
		c.eax = 7;
		return;
	}
	rc::farith(c, 0, rc::rdf64(c.mem, civ3::globals::sin_qnan_one), '+', false);
	c.eax = 1;
}

// _startOneArgErrorHandling: the error of type eax of the function named ecx
// with operation code edx, whose result is in ST(0); the caller's control
// word, its return address and its argument are on the stack. _87except
// handles it with the _exception it fills in (but for arg2, which a
// one-argument function leaves alone), and the result comes back with the
// caller's control word.
CIV3_REGISTERS(_startOneArgErrorHandling) {
	constexpr uint32_t self = civ3::entries::_startOneArgErrorHandling;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x20;
	const uint32_t exc = c.ebp - 0x20, result = c.ebp - 8, cw = c.ebp + 8;
	rc::wr32(c.mem, exc, c.eax);
	fstp(c, result);
	rc::wr32(c.mem, exc + 4, c.ecx);
	c.eax = rc::rd32(c.mem, c.ebp + 0x10);
	c.ecx = rc::rd32(c.mem, c.ebp + 0x14);
	rc::wr32(c.mem, exc + 8, c.eax);
	rc::wr32(c.mem, exc + 0xC, c.ecx);
	c.eax = cw;
	c.ecx = exc;
	civ3::push(c, c.eax);
	civ3::push(c, c.ecx);
	civ3::push(c, c.edx);
	civ3::call(c, civ3__87except, {}, self + 0x29);
	c.esp += 0xC;
	fld(c, result);
	if (rc::rd16(c.mem, cw) != 0x27F) rc::fldcw(c, rc::rd16(c.mem, cw));
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}

// _87except(op, &exc, &cw): the error of the _exception as the x87
// exceptions it stands for, through _handle_exc and, unmasked, _raise_exc;
// then the control word restored, and matherr or errno as _umatherr does. A
// quiet NaN argument (type 7) is a domain error with no exception.
CIV3_CDECL(_87except) {
	constexpr uint32_t self = civ3::entries::_87except;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x58;
	const uint32_t op = c.ebp + 8, cw = c.ebp + 0x10, record = c.ebp - 0x58;
	c.eax = rc::rd32(c.mem, cw);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, c.ebp + 0xC);
	c.ecx = rc::rd16(c.mem, c.eax);
	c.eax = rc::rd32(c.mem, c.esi);
	civ3::push(c, c.edi);
	rc::wr32(c.mem, cw, c.ecx);
	uint32_t flags = 0;
	switch (c.eax) {
	case 1: case 5: flags = fp_i; break;
	case 2: flags = fp_z; break;
	case 3: flags = fp_o | fp_p; break;
	case 4: flags = fp_u | fp_p; break;
	case 7: rc::wr32(c.mem, c.esi, domain); break;
	case 8: flags = fp_p; break;
	}
	// The original picks the flags with a chain of decrements, which leaves 0
	// for the types it knows, and the type less 8 for the others.
	const uint32_t type = c.eax;
	c.eax = type >= 1 && type <= 8 && type != 6 ? 0 : type - 8;
	if (flags) {
		civ3::push(c, flags);
		c.ebx = civ3::pop(c);
		c.edi = c.esi + 0x18;
		civ3::push(c, c.ecx);
		civ3::push(c, c.edi);
		civ3::push(c, c.ebx);
		civ3::call(c, civ3__handle_exc, {}, self + 0x53);
		c.esp += 0xC;
		if (!c.eax) {
			c.eax = rc::rd32(c.mem, op);
			if (c.eax == 0x10 || c.eax == 0x16 || c.eax == 0x1D) {
				// The two-argument functions atan2, fmod and pow: both
				// operands.
				c.ecx = rc::rd32(c.mem, c.ebp - 0x20);
				fld(c, c.esi + 0x10);
				c.ecx &= 0xFFFFFFE3u;
				fstp(c, c.ebp - 0x30);
				c.ecx |= 3;
				rc::wr32(c.mem, c.ebp - 0x20, c.ecx);
			} else {
				rc::wr32(c.mem, c.ebp - 0x20, rc::rd32(c.mem, c.ebp - 0x20) & ~1u);
			}
			c.ecx = c.esi + 8;
			civ3::push(c, c.edi);
			civ3::push(c, c.ecx);
			civ3::push(c, c.eax);
			c.eax = cw;
			civ3::push(c, c.ebx);
			civ3::push(c, c.eax);
			c.eax = record;
			civ3::push(c, c.eax);
			civ3::call(c, civ3__raise_exc, {}, self + 0x98);
			c.esp += 0x18;
		}
	}
	civ3::push(c, all_bits);
	civ3::push(c, rc::rd32(c.mem, cw));
	civ3::call(c, civ3__ctrlfp, {}, self + 0xa8);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	bool handled = false;
	if (rc::rd32(c.mem, c.esi) != 8 && !rc::rd32(c.mem, civ3::globals::_matherr_flag)) {
		civ3::push(c, c.esi);
		civ3::call(c, civ3__matherr, {}, self + 0xbe);
		c.ecx = civ3::pop(c);
		handled = c.eax;
	}
	if (!handled) {
		civ3::push(c, rc::rd32(c.mem, c.esi));
		civ3::call(c, civ3__set_errno, {}, self + 0xca);
		c.ecx = civ3::pop(c);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

#endif
