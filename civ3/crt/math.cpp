// The C runtime's floor, ceil and sin, and the math error path they share
// (MSVC 6, docs/re/crt.md, "Math functions").
//
// The x87 is the model's: every load, store, compare and rounding goes
// through the same rc:: operations as the recompiled instructions, so the
// results, the x87 stack and the stored doubles are the recompiled code's.
// The model sets no exception flags, so where the original reads them
// (_statfp, _math_exit's inexact check) it reads what the recompiled code
// reads. The code is the same in both releases but for sin, which GOG's
// compiler inlined as fsin, and its helpers. Later code reads nothing of
// these functions' frames or of the ecx and edx they leave
// (tools/recomp/data/kept.json), so they keep neither, but call at the
// originals' depths and keep the locals whose addresses they pass on where
// the originals have them.

#include "civ3/override.h"

#include <bit>
#include <cstring>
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
// The status word's condition codes: C0 (below), C2 and C3 (equal).
constexpr uint16_t c0 = 0x100, c2 = 0x400, c3 = 0x4000;
// The operation codes of the math functions (_get_fname's table).
constexpr uint32_t op_floor = 0xB, op_ceil = 0xC;
// _exception's types (math.h), and errno's EDOM and ERANGE.
constexpr uint32_t domain = 1, edom = 0x21, erange = 0x22;
// The whole control word for _ctrlfp.
constexpr uint32_t all_bits = 0xFFFF;

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t sext16(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }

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
// fstp and fld of a qword that the code keeps in a C++ local: its bits as
// rc::wrf64 stores them and rc::ldf64 loads them.
uint64_t fstp_bits(rc::Cpu& c) {
	const uint64_t bits = std::bit_cast<uint64_t>(rc::nan_flip(FST(0)));
	rc::fpop(c);
	return bits;
}
void fld_bits(rc::Cpu& c, uint64_t bits) { rc::fpush(c, rc::fquiet(rc::nan_flip(std::bit_cast<double>(bits)))); }

// A double argument as the originals push it, `push ecx; push ecx; fstp
// qword [esp]`: ST(0) popped, as the two dwords it stores.
struct Double {
	uint32_t lo, hi;
};
Double fstp_arg(rc::Cpu& c) {
	const uint64_t bits = fstp_bits(c);
	return {static_cast<uint32_t>(bits), static_cast<uint32_t>(bits >> 32)};
}
// The double at `a`, loaded and pushed on, which quiets a signalling NaN.
Double copy_arg(rc::Cpu& c, uint32_t a) {
	fld(c, a);
	return fstp_arg(c);
}

// _umatherr(type, op, arg, 0.0, result, cw) from `depth`, its doubles
// pushed in the originals' order: the result, the second argument, the
// first.
void umatherr(rc::Cpu& c, uint32_t depth, uint32_t type, uint32_t op, uint32_t arg, uint32_t result, uint32_t cw) {
	const Double r = copy_arg(c, result);
	rc::fpush(c, 0.0);
	const Double zero = fstp_arg(c);
	const Double a = copy_arg(c, arg);
	civ3::call_at(c, depth, civ3__umatherr, {type, op, a.lo, a.hi, zero.lo, zero.hi, r.lo, r.hi, cw});
}

// The control word cw back with _ctrlfp from `depth`, and the double at
// `result` loaded as the function's result.
void restore(rc::Cpu& c, uint32_t depth, uint32_t cw, uint32_t result) {
	civ3::call_at(c, depth, civ3__ctrlfp, {cw, all_bits});
	fld(c, result);
}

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
void round_with(rc::Cpu& c, uint32_t cw, uint32_t op) {
	// Below the saved ebp, the rounded result and the saved ebx and esi.
	constexpr uint32_t depth = 0x14;
	const uint32_t x = c.esp + 4;
	const uint32_t caller_cw = civ3::call_at(c, depth, civ3__ctrlfp, {rd32(c, cw), all_bits});
	const Double arg = copy_arg(c, x);
	// _except1 with the value in ST(0) as the result.
	const auto except = [&](uint32_t flags) {
		const Double result = fstp_arg(c);
		const Double a = copy_arg(c, x);
		civ3::call_at(c, depth, civ3__except1, {flags, op, a.lo, a.hi, result.lo, result.hi, caller_cw});
	};
	// The original pops _sptype's and _frnd's arguments into ecx, whose high
	// half the last _ctrlfp writes over its argument.
	if ((rc::rd16(c.mem, x + 6) & 0x7FF0) == 0x7FF0) {
		const auto type = static_cast<int32_t>(civ3::call_at(c, depth, civ3__sptype, {arg.lo, arg.hi}));
		c.ecx = arg.hi;
		if (type > 0 && type <= 2) {
			restore(c, depth, caller_cw, x);
		} else if (type == 3) {
			const Double a = copy_arg(c, x);
			civ3::call_at(c, depth, civ3__handle_qnan1, {op, a.lo, a.hi, caller_cw});
		} else {
			// A signalling NaN, quieted by the addition.
			fld(c, x);
			rc::farith(c, 0, rc::rdf64(c.mem, civ3::globals::math_one), '+', false);
			except(fp_i);
		}
		return;
	}
	civ3::call_at(c, depth, civ3__frnd, {arg.lo, arg.hi});
	c.ecx = arg.hi;
	const uint64_t result = fstp_bits(c);
	fld_bits(c, result);
	fcomp(c, x);
	if (rc::fsw(c) & c3 || caller_cw & x87_pm) {
		civ3::call_at(c, depth, civ3__ctrlfp, {caller_cw, all_bits});
		fld_bits(c, result);
	} else {
		fld_bits(c, result);
		except(fp_p);
	}
}

} // namespace

// floor(x) and ceil(x).
CIV3_CDECL_X87(floor) { round_with(c, civ3::globals::floor_cw, op_floor); }
CIV3_CDECL_X87(ceil) { round_with(c, civ3::globals::ceil_cw, op_ceil); }

// x rounded under the control word's rounding control, through a double in
// memory.
CIV3_CDECL_X87(_frnd) {
	fld(c, c.esp + 4);
	FST(0) = rc::fround(c, FST(0));
	fld_bits(c, fstp_bits(c));
}

// _ctrlfp(new, mask): sets the bits of the control word that `mask` selects
// to new's and returns the old control word, sign-extended. The original
// keeps the old word in a local that `push ecx` reserves, so the new word's
// high half is ecx's, and writes it over its `mask` argument to load it.
CIV3_CDECL(_ctrlfp) {
	const uint32_t mask = A(1);
	const uint32_t old = (c.ecx & 0xFFFF0000u) | c.fpu.cw;
	const uint32_t cw = (~mask & old) | (mask & A(0));
	wr32(c, c.esp + 8, cw);
	rc::fldcw(c, static_cast<uint16_t>(cw));
	return sext16(old);
}

// The status word, sign-extended; _clrfp clears its exceptions after.
CIV3_CDECL(_statfp) { return sext16(rc::fsw(c)); }

CIV3_CDECL(_clrfp) {
	const uint32_t sw = rc::fsw(c);
	c.fpu.sw &= 0x7F00; // fnclex
	return sext16(sw);
}

// _set_statfp(flags): raises the x87 exceptions of the status-word flags by
// doing what raises them on the x87, an invalid conversion, an overflowing
// and an underflowing store, a division by zero and an inexact store, which
// on the model raise nothing. The invalid conversion's integer indefinite
// goes over the argument. It leaves eax but for the overflow, after which ax
// is the status word.
CIV3_CDECL(_set_statfp) {
	const uint8_t flags = rc::rd8(c.mem, c.esp + 4);
	uint32_t r = c.eax;
	if (flags & x87_ie) {
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::statfp_huge));
		wr32(c, c.esp + 4, static_cast<uint32_t>(rc::fist<int32_t>(c, FST(0))));
		rc::fpop(c);
	}
	if (flags & x87_oe) {
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::statfp_huge));
		fstp_bits(c);
		r = (r & 0xFFFF0000u) | rc::fsw(c);
	}
	if (flags & x87_ue) {
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::statfp_tiny));
		fstp_bits(c);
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
		fstp_bits(c);
	}
	return r;
}

// _sptype(x): 1 for +inf, 2 for -inf, 3 for a quiet NaN, 4 for a signalling
// one, 0 for anything else.
CIV3_CDECL(_sptype) {
	const uint32_t lo = A(0), hi = A(1);
	if (hi == 0x7FF00000u && !lo) return 1;
	if (hi == 0xFFF00000u && !lo) return 2;
	const uint32_t nan = hi >> 16 & 0x7FF8;
	if (nan == 0x7FF8) return 3;
	if (nan == 0x7FF0 && (hi & 0x7FFFF || lo)) return 4;
	return 0;
}

// _set_exp(x, exp): x with its exponent field exp + 0x3FE, which carries
// into the sign above 0x7FF.
CIV3_CDECL_X87(_set_exp) {
	fld(c, c.esp + 4);
	const uint64_t bits = fstp_bits(c);
	const uint64_t top =
		static_cast<uint16_t>((A(2) + 0x3FE) << 4 | (rc::rd16(c.mem, c.esp + 0xA) & 0x800F));
	fld_bits(c, (bits & 0x0000FFFFFFFFFFFFull) | top << 48);
}

// _decomp(x, &exp): the mantissa of x from 0.5 to 1, and its exponent. A
// denormal is normalised in place, over the argument. Zero (and a NaN, which
// compares as equal) gives 0 and 0.
CIV3_CDECL_X87(_decomp) {
	// Below the saved ebp, the mantissa and the saved esi.
	constexpr uint32_t depth = 0x10;
	const uint32_t x = c.esp + 4;
	fld(c, x);
	fcomp(c, civ3::globals::math_zero);
	int32_t exponent = 0;
	uint64_t mantissa;
	if (rc::fsw(c) & c3) {
		rc::fpush(c, 0.0);
		mantissa = fstp_bits(c);
	} else {
		const bool denormal = !(rc::rd16(c.mem, x + 6) & 0x7FF0) && (rd32(c, x + 4) & 0xFFFFF || rd32(c, x));
		if (denormal) {
			fld(c, x);
			fcomp(c, civ3::globals::math_zero);
			const bool negative = rc::fsw(c) & c0;
			exponent = -0x3FD;
			while (!(rc::rd8(c.mem, x + 6) & 0x10)) {
				wr32(c, x + 4, rd32(c, x + 4) << 1 | rd32(c, x) >> 31);
				wr32(c, x, rd32(c, x) << 1);
				--exponent;
			}
			rc::wr16(c.mem, x + 6, rc::rd16(c.mem, x + 6) & 0xFFEF);
			if (negative) rc::wr8(c.mem, x + 7, rc::rd8(c.mem, x + 7) | 0x80);
		} else {
			exponent = (rc::rd16(c.mem, x + 6) >> 4 & 0x7FF) - 0x3FE;
		}
		const Double arg = copy_arg(c, x);
		civ3::call_at(c, depth, civ3__set_exp, {arg.lo, arg.hi, 0});
		mantissa = fstp_bits(c);
	}
	fld_bits(c, mantissa);
	wr32(c, A(2), static_cast<uint32_t>(exponent));
}

// _handle_qnan1(op, x, cw): a quiet NaN argument of a one-argument function:
// _umatherr's domain error when a matherr of the program's would see it
// (_matherr_flag 0), else errno EDOM; either way the control word cw and x as
// the result.
CIV3_CDECL_X87(_handle_qnan1) {
	// Below the saved ebp, which the allocator that _errno may reach saves
	// where later code reads it.
	constexpr uint32_t depth = 4;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t op = A(0), x = c.esp + 8, cw = A(3);
	if (!rd32(c, civ3::globals::_matherr_flag)) {
		umatherr(c, depth, domain, op, x, x, cw);
	} else {
		wr32(c, civ3::call_at(c, depth, civ3__errno), edom);
		restore(c, depth, cw, x);
	}
}

// _except1(flags, op, arg, result, cw): an exception of a one-argument
// function. _handle_exc gives the masked exceptions' results; an unmasked
// one goes to _raise_exc, which raises it as a Windows exception (the HLE
// traps there). Then, as _handle_qnan1, _umatherr or errno, and the result
// with the control word cw.
CIV3_CDECL_X87(_except1) {
	// Below the saved ebp (which the allocator that _set_errno may reach
	// saves where later code reads it), the _FPIEEE_RECORD that _raise_exc
	// fills.
	constexpr uint32_t depth = 0x5C;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t flags = A(0), op = A(1), arg = c.esp + 0xC, result = c.esp + 0x14, cw = c.esp + 0x1C,
	               record = c.esp - 0x5C;
	if (!civ3::call_at(c, depth, civ3__handle_exc, {flags, result, rd32(c, cw)})) {
		// The operand's format, a dword the original leaves as it is but for
		// that bit.
		wr32(c, record + 0x38, rd32(c, record + 0x38) & ~1u);
		civ3::call_at(c, depth, civ3__raise_exc, {record, cw, flags, op, arg, result});
	}
	const uint32_t type = civ3::call_at(c, depth, civ3__errcode, {flags});
	// The original pops _errcode's argument into ecx, whose high half the
	// last _ctrlfp writes over its argument.
	c.ecx = flags;
	if (!rd32(c, civ3::globals::_matherr_flag) && type) {
		umatherr(c, depth, type, op, arg, result, rd32(c, cw));
	} else {
		civ3::call_at(c, depth, civ3__set_errno, {type});
		restore(c, depth, rd32(c, cw), result);
	}
}

// _raise_exc(record, &cw, flags, op, &arg, &result): fills the
// _FPIEEE_RECORD at `record` (the exception's cause and enable bits, the
// status, the control word's rounding and precision, the operation, the
// argument and the result), raises the exception's Windows code with
// RaiseException, and takes back what a handler left in the record: the
// masks, rounding and precision into *cw, and the result. Its rounding
// and precision go to the wrong fields of the control word, the
// original's bug. The code it raises goes over its flags argument.
CIV3_CDECL(_raise_exc) {
	// Below the saved ebp, ebx, esi and edi.
	constexpr uint32_t depth = 0x10;
	const uint32_t rec = A(0), pcw = A(1), code = c.esp + 0xC;
	const auto get = [&](uint32_t off) { return rd32(c, rec + off); };
	const auto set = [&](uint32_t off, uint32_t v) { wr32(c, rec + off, v); };
	// The control word, read where the original reads it, as the record's
	// writes may reach it.
	const auto cw = [&] { return rd32(c, pcw); };
	set(4, 0);
	set(8, 0);
	set(0xC, 0);
	// The cause, and the exception code to raise: the last of these.
	const uint8_t flags = rc::rd8(c.mem, code);
	for (const ExceptionCause& e : exception_causes) {
		if (!(flags & e.flag)) continue;
		wr32(c, code, e.status);
		set(4, get(4) | e.cause);
	}
	// The enable bits: the exceptions the control word unmasks.
	const auto enable = [&](uint32_t bit, uint32_t on) { set(8, (get(8) & ~bit) | on); };
	enable(0x10, (~cw() & x87_im) << 4);
	enable(8, (~cw() & x87_zm) << 1);
	enable(4, ~cw() >> 1 & 4);
	enable(2, ~cw() >> 3 & 2);
	enable(1, ~cw() >> 5 & 1);
	// The status: the exceptions the status word has.
	const uint32_t sw = civ3::call_at(c, depth, civ3__statfp);
	for (const auto& [flag, status] : status_bits)
		if (sw & flag) set(0xC, get(0xC) | status);
	// The rounding.
	switch (cw() & 0xC00) {
	case 0: set(0, get(0) & ~3u); break;
	case 0x400: set(0, (get(0) & ~2u) | 1); break;
	case 0x800: set(0, (get(0) & ~1u) | 2); break;
	default: set(0, get(0) | 3); break;
	}
	// The precision.
	switch (cw() & 0x300) {
	case 0: set(0, (get(0) & 0xFFFFFFEBu) | 8); break;
	case 0x200: set(0, (get(0) & 0xFFFFFFE7u) | 4); break;
	case 0x300: set(0, get(0) & 0xFFFFFFE3u); break;
	}
	// The operation, the operand's and the result's formats, the operand and
	// the result.
	set(0, (get(0) & 0xFFFE001Fu) | (A(3) & 0xFFF) << 5);
	set(0x20, get(0x20) | 1);
	set(0x20, (get(0x20) & 0xFFFFFFE3u) | 2);
	fld(c, A(4));
	fstp(c, rec + 0x10);
	set(0x50, get(0x50) | 1);
	set(0x50, (get(0x50) & 0xFFFFFFE3u) | 2);
	const uint32_t presult = A(5);
	fld(c, presult);
	fstp(c, rec + 0x40);
	civ3::call_at(c, depth, civ3__clrfp);
	// Its one argument is the record's address, from its argument slot.
	civ3::import_at(c, depth, civ3::imports::RaiseException, {rd32(c, code), 0, 1, c.esp + 4});
	// What the handler left: the masks it disabled, the rounding and the
	// precision.
	for (const auto& [enable_bit, mask] : enable_masks)
		if (get(8) & enable_bit) wr32(c, pcw, cw() & ~mask);
	switch (get(0) & 3) {
	case 0: wr32(c, pcw, cw() & 0xFFFFF3FFu); break;
	case 1: wr32(c, pcw, (cw() & 0xFFFFF7FFu) | 0x400); break;
	case 2: wr32(c, pcw, (cw() & 0xFFFFFBFFu) | 0x800); break;
	default: rc::wr8(c.mem, pcw + 1, rc::rd8(c.mem, pcw + 1) | 0xC); break;
	}
	switch (get(0) >> 2 & 7) {
	case 0: wr32(c, pcw, (cw() & 0xFFFFF3FFu) | 0x300); break;
	case 1: wr32(c, pcw, (cw() & 0xFFFFF3FFu) | 0x200); break;
	case 2: wr32(c, pcw, cw() & 0xFFFFF3FFu); break;
	}
	fld(c, rec + 0x40);
	fstp(c, presult);
	return rec;
}

// _handle_exc(flags, &result, cw): the results of the exceptions that cw
// masks, as the x87 would give them, raised in the status word with
// _set_statfp: an invalid operation and a division by zero keep the result,
// an overflow gives the largest double or infinity by the rounding, an
// underflow denormalises the result (and is inexact if that loses bits or
// gives zero). 1 if every exception of the flags was masked, so handled.
CIV3_CDECL(_handle_exc) {
	// Below the saved ebp, the value, _decomp's exponent and the saved ebx
	// and edi.
	constexpr uint32_t depth = 0x18;
	const uint32_t flags = A(0), exponent = c.esp - 8;
	uint32_t unhandled = flags & 0x1F;
	const auto masked = [&](uint32_t mask) { return A(2) & mask; };
	const auto raise = [&](uint32_t flag) { civ3::call_at(c, depth, civ3__set_statfp, {flag}); };
	if (flags & fp_i && masked(x87_im)) {
		raise(x87_ie);
		unhandled &= ~fp_i;
	} else if (flags & fp_z && masked(x87_zm)) {
		raise(x87_ze);
		unhandled &= ~fp_z;
	} else if (flags & fp_o && masked(x87_om)) {
		raise(x87_oe);
		// The result by the rounding and the sign: the largest double or
		// infinity. To nearest and towards zero, the original loads it
		// before it looks at the comparison.
		const uint32_t rounding = A(2) & 0xC00;
		const uint32_t big = civ3::globals::math_dbl_max, inf = civ3::globals::math_infinity;
		const uint32_t presult = A(1);
		fld(c, presult);
		fcomp(c, civ3::globals::math_zero);
		const bool above = !(rc::fsw(c) & (c0 | c3));
		switch (rounding) {
		case 0:
		case 0xC00:
			fld(c, rounding ? big : inf);
			if (!above) FST(0) = -FST(0);
			break;
		case 0x400: // down
			fld(c, above ? big : inf);
			if (!above) FST(0) = -FST(0);
			break;
		default: // up
			fld(c, above ? inf : big);
			if (!above) FST(0) = -FST(0);
			break;
		}
		fld_bits(c, fstp_bits(c));
		fstp(c, presult);
		unhandled &= ~fp_o;
	} else if (flags & fp_u && masked(x87_um)) {
		bool inexact = flags & fp_p;
		fld(c, A(1));
		uint64_t value = fstp_bits(c);
		fld_bits(c, value);
		fcomp(c, civ3::globals::math_zero);
		if (rc::fsw(c) & c3) {
			inexact = true;
		} else {
			// The original saves esi there, below which it calls _decomp.
			fld_bits(c, value);
			const Double arg = fstp_arg(c);
			civ3::call_at(c, depth + 4, civ3__decomp, {arg.lo, arg.hi, exponent});
			value = fstp_bits(c);
			const auto e = static_cast<int32_t>(rd32(c, exponent) - 0x600);
			if (e < -0x432) {
				// Below the denormals: zero, and inexact.
				rc::fpush(c, 0.0);
				inexact = true;
				value = fstp_bits(c);
			} else {
				fld_bits(c, value);
				fcomp(c, civ3::globals::math_zero);
				const bool negative = rc::fsw(c) & c0;
				// The mantissa with its hidden bit, shifted right into the
				// denormals; a bit shifted out makes it inexact.
				value = (value & 0x0000FFFFFFFFFFFFull) | (value >> 48 & 0xF | 0x10) << 48;
				for (int32_t n = e < -0x3FD ? -0x3FD - e : 0; n; --n) {
					if (value & 1) inexact = true;
					value >>= 1;
				}
				if (negative) {
					fld_bits(c, value);
					FST(0) = -FST(0);
					value = fstp_bits(c);
				}
			}
			fld_bits(c, value);
			fstp(c, A(1));
		}
		if (inexact) raise(x87_ue);
		unhandled &= ~fp_u;
	}
	if (rc::rd8(c.mem, c.esp + 4) & fp_p && masked(x87_pm)) {
		raise(x87_pe);
		unhandled &= ~fp_p;
	}
	return !unhandled;
}

// _umatherr(type, op, arg1, arg2, result, cw): the program's matherr gets
// the _exception of a function _get_fname knows, with the control word cw
// restored, and errno is set unless it handles it; its result is the
// function's. For an unknown function, errno and the result as it is.
CIV3_CDECL_X87(_umatherr) {
	// Below the saved ebp (which the allocator that _set_errno may reach
	// saves where later code reads it), the _exception that matherr gets.
	constexpr uint32_t depth = 0x24;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t type = A(0), exc = c.esp - 0x24, cw = A(8);
	const uint32_t name = civ3::call_at(c, depth, civ3__get_fname, {A(1)});
	// The original pops _get_fname's argument into ecx, whose high half
	// _ctrlfp writes over its argument.
	c.ecx = A(1);
	wr32(c, exc + 4, name);
	if (!name) {
		civ3::call_at(c, depth, civ3__ctrlfp, {cw, all_bits});
		// The original pops _ctrlfp's arguments only after the next call.
		civ3::call_at(c, depth + 8, civ3__set_errno, {type});
		fld(c, c.esp + 0x1C);
		return;
	}
	// The type, and arg1, arg2 and the result by dwords.
	wr32(c, exc, type);
	for (uint32_t k = 8; k < 0x20; k += 4) wr32(c, exc + k, rd32(c, c.esp + 4 + k));
	// The original saves esi there, which keeps the type, and pops _ctrlfp's
	// arguments only after the next call.
	civ3::call_at(c, depth + 4, civ3__ctrlfp, {cw, all_bits});
	if (!civ3::call_at(c, depth + 0xC, civ3__matherr, {exc})) civ3::call_at(c, depth + 4, civ3__set_errno, {type});
	fld(c, exc + 0x18);
}

// _set_errno(type): EDOM for a domain error, ERANGE for a singularity, an
// overflow or an underflow, nothing for the others (whose result is the
// type).
CIV3_CDECL(_set_errno) {
	const auto type = static_cast<int32_t>(A(0));
	if (type < 1 || type > 3) return A(0);
	const uint32_t err = civ3::call(c, civ3__errno);
	wr32(c, err, type == 1 ? edom : erange);
	return err;
}

// _get_fname(op): the name of the math function with that operation code, or
// null.
CIV3_CDECL(_get_fname) {
	constexpr uint32_t table = civ3::globals::_fnametab, entries = 27;
	for (uint32_t k = 0; k < entries; ++k)
		if (rd32(c, table + 8 * k) == A(0)) return rd32(c, table + 8 * k + 4);
	return 0;
}

// _errcode(flags): the _exception type of the FP_* flags: 5 for the partial
// loss of significance (0x20), then a domain error for an invalid
// operation, a singularity for a division by zero, an overflow, an
// underflow, and 0.
CIV3_CDECL(_errcode) {
	const uint32_t flags = A(0);
	if (flags & 0x20) return 5;
	if (flags & fp_i) return 1;
	if (flags & fp_z) return 2;
	if (flags & fp_o) return 3;
	return flags & fp_u ? 4 : 0;
}

// The C runtime's default matherr: the program has none, so nothing is
// handled.
CIV3_CDECL(_matherr) {
	static_cast<void>(c);
	return 0;
}

#ifdef CIV3_RELEASE_STEAM

// sin(x) (Steam's; GOG's compiler emits fsin inline): fsin under the
// control word 0x27F, with the argument reduced by 2pi with fprem1 when it
// is beyond fsin's range. A NaN or an infinity goes through the error
// handling as a domain error, with a NaN quieted (a quiet one is no error),
// an infinity giving the real indefinite. _fload_withFB, which loads the
// argument and says in ZF whether it is one of those, and the exits, which
// return from sin, are done here.
CIV3_CDECL_X87(sin) {
	constexpr uint32_t op_sin = 0x1E;
	const uint32_t lo = A(0), hi = A(1);
	const bool special = (hi & 0x7FF00000u) == 0x7FF00000u;
	if (special) {
		// The double as an 80-bit value with the exponent all ones, which
		// loads without quieting a signalling NaN.
		uint8_t f80[10];
		const uint64_t mantissa = uint64_t{hi << 11 | lo >> 21} << 32 | lo << 11;
		const uint16_t sign_exponent = (hi | 0x7FFF0000u) >> 16;
		std::memcpy(f80, &mantissa, 8);
		std::memcpy(f80 + 8, &sign_exponent, 2);
		rc::fpush(c, rc::rdf80(f80, 0));
	} else {
		fld(c, c.esp + 4);
	}
	// The body saves the control word below the return address, over the low
	// half of edx (the argument's address), where its exits find it and
	// _startOneArgErrorHandling takes it as its caller's.
	const uint16_t cw = c.fpu.cw;
	const uint32_t saved = ((c.esp + 4) & 0xFFFF0000u) | cw;
	const auto error = [&](uint32_t type) {
		c.eax = type;
		c.ecx = civ3::globals::str_sin;
		c.edx = op_sin;
		civ3::call_at(c, 0, civ3__startOneArgErrorHandling, {saved});
	};
	// _fast_exit, and _math_exit's restore.
	const auto restore_cw = [&] {
		if (cw != 0x27F) rc::fldcw(c, cw);
	};
	if (!special) {
		if (cw != 0x27F) rc::fldcw(c, rc::rd16(c.mem, civ3::globals::sin_cw));
		rc::fsin(c);
		if (rc::fsw(c) & c2) {
			rc::fpush(c, rc::rdf80(c.mem, civ3::globals::sin_two_pi));
			std::swap(FST(0), FST(1));
			do rc::fprem(c, true);
			while (rc::fsw(c) & c2);
			FST(1) = FST(0);
			rc::fpop(c);
			rc::fsin(c);
		}
		if (rd32(c, civ3::globals::_fastflag)) return restore_cw();
		// _math_exit: an inexact result where the precision exception is
		// masked and the status word has it, which on the model it only has
		// if it had it before (fsin raises nothing).
		if (cw != 0x27F && cw & x87_pm && rc::fsw(c) & x87_pe) return error(8);
		return restore_cw();
	}
	uint32_t type = 1;
	if (hi & 0xFFFFF || lo) {
		// The original calls it below the saved control word.
		c.eax = hi;
		type = civ3::call_at(c, 4, civ3__convertTOStoQNaN);
	} else {
		rc::fpop(c);
		rc::fpush(c, rc::rdf80(c.mem, civ3::globals::real_indefinite));
	}
	if (rd32(c, civ3::globals::_fastflag)) return restore_cw();
	error(type);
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
	// Below the saved ebp, the _exception.
	constexpr uint32_t depth = 0x24;
	const uint32_t exc = c.esp - 0x24, cw = c.esp + 4;
	wr32(c, exc, c.eax);
	fstp(c, exc + 0x18);
	wr32(c, exc + 4, c.ecx);
	wr32(c, exc + 8, rd32(c, c.esp + 0xC));
	wr32(c, exc + 0xC, rd32(c, c.esp + 0x10));
	civ3::call_at(c, depth, civ3__87except, {c.edx, exc, cw});
	fld(c, exc + 0x18);
	if (rc::rd16(c.mem, cw) != 0x27F) rc::fldcw(c, rc::rd16(c.mem, cw));
}

// _87except(op, &exc, &cw): the error of the _exception as the x87
// exceptions it stands for, through _handle_exc and, unmasked, _raise_exc;
// then the control word restored, and matherr or errno as _umatherr does. A
// quiet NaN argument (type 7) is a domain error with no exception. The
// control word goes over its &cw argument.
CIV3_CDECL(_87except) {
	// Below the saved ebp (which the allocator that _set_errno may reach
	// saves where later code reads it), the _FPIEEE_RECORD that _raise_exc
	// fills, and the saved ebx, esi and edi.
	constexpr uint32_t depth = 0x68;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t exc = A(1), cw = c.esp + 0xC, record = c.esp - 0x5C;
	const uint32_t control = rc::rd16(c.mem, A(2)), type = rd32(c, exc);
	wr32(c, cw, control);
	uint32_t flags = 0;
	switch (type) {
	case 1: case 5: flags = fp_i; break;
	case 2: flags = fp_z; break;
	case 3: flags = fp_o | fp_p; break;
	case 4: flags = fp_u | fp_p; break;
	case 7: wr32(c, exc, domain); break;
	case 8: flags = fp_p; break;
	}
	if (flags && !civ3::call_at(c, depth, civ3__handle_exc, {flags, exc + 0x18, control})) {
		const uint32_t op = A(0);
		// The operand's format, a dword the original leaves as it is but for
		// its bits: the two-argument functions atan2, fmod and pow have both
		// operands.
		const uint32_t format = rd32(c, record + 0x38);
		if (op == 0x10 || op == 0x16 || op == 0x1D) {
			fld(c, exc + 0x10);
			fstp(c, record + 0x28);
			wr32(c, record + 0x38, (format & 0xFFFFFFE3u) | 3);
		} else {
			wr32(c, record + 0x38, format & ~1u);
		}
		civ3::call_at(c, depth, civ3__raise_exc, {record, cw, flags, op, exc + 8, exc + 0x18});
	}
	civ3::call_at(c, depth, civ3__ctrlfp, {rd32(c, cw), all_bits});
	if (rd32(c, exc) != 8 && !rd32(c, civ3::globals::_matherr_flag))
		if (const uint32_t handled = civ3::call_at(c, depth, civ3__matherr, {exc})) return handled;
	return civ3::call_at(c, depth, civ3__set_errno, {rd32(c, exc)});
}

#endif
