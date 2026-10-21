// The C runtime's conversions of doubles to text and back (MSVC 6's
// cvt.c, fltout.c and fltintrn), which printf's %e, %f and %g and scanf's
// floating-point conversions reach through _cfltcvt_tab, and atof.
//
// Every digit comes from the 12-byte arithmetic of ld12.cpp ($I10_OUTPUT
// for printf, __strgtold12 for scanf and atof), never from the host: MSVC
// 6 rounds to 17 significant digits and pads with zeros beyond them, and
// writes infinities and NaNs as 1#INF, -1#IND, 1#QNAN and 1#SNAN. The
// decimal point is the runtime's, which only setlocale (not linked)
// changes. The doubles pass through the x87 model as the originals' fld and
// fstp do, which quiets a signalling NaN. Later code reads nothing of these
// functions' frames or of the ecx and edx they leave but three bytes of
// GOG's atof (tools/recomp/data/kept.json), so they keep only those, but
// call at the originals' depths and keep the locals whose addresses they
// pass on where the originals have them.

#include "c_locale.h"

#include <bit>

CIV3_HAND_WRITTEN(_fltout2);
CIV3_HAND_WRITTEN(_fptostr);
CIV3_HAND_WRITTEN(_cftoe);
CIV3_HAND_WRITTEN(_cftoe2);
CIV3_HAND_WRITTEN(_cftof);
CIV3_HAND_WRITTEN(_cftof2);
CIV3_HAND_WRITTEN(_cftog);
CIV3_HAND_WRITTEN(_shift);
CIV3_HAND_WRITTEN(__dtold);
CIV3_HAND_WRITTEN(I10_OUTPUT);
CIV3_HAND_WRITTEN(__strgtold12);
CIV3_HAND_WRITTEN(_ld12tod);
CIV3_HAND_WRITTEN(_atodbl);
CIV3_HAND_WRITTEN(_atoflt);
CIV3_HAND_WRITTEN(_fltin2);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(memmove);
CIV3_HAND_WRITTEN(memset);
CIV3_HAND_WRITTEN(tolower);
CIV3_HAND_WRITTEN(_amsg_exit);

namespace {

int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t sext8(uint8_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(v))); }

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }

uint8_t decimal_point(const rc::Cpu& c) { return rd8(c, civ3::globals::__decimal_point); }

// STRFLT, _fltout2's result: the sign ('-' or ' ', as the original's
// movsx of it), the decimal exponent, $I10_OUTPUT's status and the digits.
constexpr uint32_t flt_sign = 0, flt_decpt = 4, flt_mantissa = 0xC;

bool negative(const rc::Cpu& c, uint32_t flt) { return rd32(c, flt + flt_sign) == '-'; }
int32_t decpt(const rc::Cpu& c, uint32_t flt) { return s32(rd32(c, flt + flt_decpt)); }

// _cftoe, _cftof and _cftog start alike: _fltout2 from `depth` of the
// double at pvalue, which the originals copy through the x87 (`fld qword
// [eax]; fstp qword [esp]`), into the STRFLT and the digits in their
// frames, below the saved ebp.
constexpr uint32_t frame_flt = 0x14, frame_digits = 0x2C;
uint32_t fltout(rc::Cpu& c, uint32_t depth, uint32_t pvalue) {
	const uint32_t flt = c.esp - frame_flt;
	rc::fpush(c, rc::ldf64(c.mem, pvalue));
	const uint64_t bits = std::bit_cast<uint64_t>(rc::nan_flip(FST(0)));
	rc::fpop(c);
	civ3::call_at(c, depth, civ3__fltout2,
	              {static_cast<uint32_t>(bits), static_cast<uint32_t>(bits >> 32), flt, c.esp - frame_digits});
	return flt;
}

} // namespace

// Fills printf's and scanf's table of conversions (_cfltcvt_tab), which
// holds _fptrap's address, a runtime error, until a program that uses
// floating point runs this: _cfltcvt, _cropzeros, _fassign, _forcdecpt,
// _positive and _cfltcvt again (_cldcvt, for long doubles).
CIV3_CDECL(_cfltcvt_init) {
	const uint32_t tab = civ3::globals::_cfltcvt_tab;
	wr32(c, tab, civ3::entries::_cfltcvt);
	wr32(c, tab + 4, civ3::entries::_cropzeros);
	wr32(c, tab + 8, civ3::entries::_fassign);
	wr32(c, tab + 0xC, civ3::entries::_forcdecpt);
	wr32(c, tab + 0x10, civ3::entries::_positive);
	wr32(c, tab + 0x14, civ3::entries::_cfltcvt);
	return civ3::entries::_cfltcvt;
}

// The table's entries before _cfltcvt_init: runtime error 2, "floating
// point not loaded".
CIV3_CDECL(_fptrap) { return civ3::call(c, civ3__amsg_exit, {2}); }

// The double at `pvalue` in `buffer`, by printf's format character: 'e'
// or 'E' (_cftoe), 'f' (_cftof), anything else as 'g' (_cftog).
CIV3_CDECL(_cfltcvt) {
	// Below the saved ebp.
	constexpr uint32_t depth = 4;
	const uint32_t pvalue = A(0), buffer = A(1), format = A(2), precision = A(3), caps = A(4);
	if (format == 'e' || format == 'E') return civ3::call_at(c, depth, civ3__cftoe, {pvalue, buffer, precision, caps});
	if (format == 'f') return civ3::call_at(c, depth, civ3__cftof, {pvalue, buffer, precision});
	return civ3::call_at(c, depth, civ3__cftog, {pvalue, buffer, precision, caps});
}

// %e: ndec digits after the point, the exponent at least three digits.
CIV3_CDECL(_cftoe) {
	// Below the saved ebp, the STRFLT, its digits and the saved esi.
	const uint32_t buf = A(1), ndec = A(2);
	const uint32_t flt = fltout(c, 0x30, A(0));
	civ3::call_at(c, 0x40, civ3__fptostr, {buf + negative(c, flt) + (s32(ndec) > 0), ndec + 1, flt});
	civ3::call_at(c, 0x4C, civ3__cftoe2, {buf, ndec, A(3), flt, 0});
	return buf;
}

// The digits _fptostr left at buf (with the sign's place) as %e's or as
// %g's in e style (g_fmt, which shifts the digits right to make room for
// the decimal point first): the sign, the first digit, the point and ndec
// digits, then "e+000" (or 'E' with caps) with the exponent added in.
CIV3_CDECL(_cftoe2) {
	// Below the saved ebp, ebx, esi and edi.
	constexpr uint32_t depth = 0x10;
	const uint32_t buf = A(0), flt = A(3);
	const int32_t ndec = s32(A(1));
	const bool g_fmt = rd8(c, c.esp + 0x14);
	if (g_fmt) civ3::call_at(c, depth, civ3__shift, {buf + negative(c, flt), ndec > 0});
	uint32_t p = buf;
	if (negative(c, flt)) wr8(c, p++, '-');
	if (ndec > 0) {
		wr8(c, p, rd8(c, p + 1));
		wr8(c, ++p, decimal_point(c));
	}
	uint32_t e = civ3::call_at(c, depth, civ3_strcpy, {p + static_cast<uint32_t>(ndec) + !g_fmt,
	                                                   civ3::globals::str_e000});
	if (A(2)) wr8(c, e, 'E');
	if (rd8(c, rd32(c, flt + flt_mantissa)) == '0') return buf;
	// The exponent's sign and digits, added to "+000".
	int32_t exponent = decpt(c, flt) - 1;
	if (exponent < 0) {
		exponent = -exponent;
		wr8(c, e + 1, '-');
	}
	e += 2;
	if (exponent >= 100) {
		wr8(c, e, rd8(c, e) + exponent / 100);
		exponent %= 100;
	}
	++e;
	if (exponent >= 10) {
		wr8(c, e, rd8(c, e) + exponent / 10);
		exponent %= 10;
	}
	wr8(c, e + 1, rd8(c, e + 1) + exponent);
	return buf;
}

// %f: ndec digits after the point.
CIV3_CDECL(_cftof) {
	// Below the saved ebp, the STRFLT, its digits and the saved esi.
	const uint32_t buf = A(1), ndec = A(2);
	const uint32_t flt = fltout(c, 0x30, A(0));
	civ3::call_at(c, 0x40, civ3__fptostr, {buf + negative(c, flt), static_cast<uint32_t>(decpt(c, flt)) + ndec, flt});
	civ3::call_at(c, 0x4C, civ3__cftof2, {buf, ndec, flt, 0});
	return buf;
}

// The digits _fptostr left at buf (with the sign's place) as %f's or as
// %g's in f style (g_fmt): the sign, the integer digits (a 0 shifted in
// when there are none), the point and ndec digits, zeros shifted in after
// it for a negative exponent. With g_fmt, a number that rounding carried
// to one more digit (decpt - 1 == ndec) is "0" at the end. The number of
// zeros is written over ndec's slot.
CIV3_CDECL(_cftof2) {
	// Below the saved ebp, ebx, esi and edi.
	constexpr uint32_t depth = 0x10;
	const uint32_t buf = A(0), flt = A(2), ndec = c.esp + 8;
	const bool g_fmt = rd8(c, c.esp + 0x10);
	if (g_fmt && static_cast<uint32_t>(decpt(c, flt) - 1) == rd32(c, ndec)) {
		const uint32_t end = buf + negative(c, flt) + static_cast<uint32_t>(decpt(c, flt) - 1);
		wr8(c, end, '0');
		wr8(c, end + 1, 0);
	}
	uint32_t p = buf;
	if (negative(c, flt)) wr8(c, p++, '-');
	if (decpt(c, flt) > 0) {
		p += static_cast<uint32_t>(decpt(c, flt));
	} else {
		civ3::call_at(c, depth, civ3__shift, {p, 1});
		wr8(c, p++, '0');
	}
	if (s32(rd32(c, ndec)) > 0) {
		civ3::call_at(c, depth, civ3__shift, {p, 1});
		wr8(c, p++, decimal_point(c));
		if (const int32_t exponent = decpt(c, flt); exponent < 0) {
			// %f shifts in as many zeros as it has room for in ndec, %g all
			// of them.
			if (g_fmt || s32(rd32(c, ndec)) >= -exponent) wr32(c, ndec, static_cast<uint32_t>(-exponent));
			civ3::call_at(c, depth, civ3__shift, {p, rd32(c, ndec)});
			// The original pops _shift's arguments after this call.
			civ3::call_at(c, depth + 8, civ3_memset, {p, '0', rd32(c, ndec)});
		}
	}
	return buf;
}

// %g: ndec significant digits, in f style for exponents from -4 to below
// ndec (the last digit dropped when rounding carried into a new one), else
// in e style.
CIV3_CDECL(_cftog) {
	// Below the saved ebp, the STRFLT, its digits and the saved ebx, esi and
	// edi.
	constexpr uint32_t depth = 0x38;
	const uint32_t buf = A(1), ndec = A(2);
	const uint32_t flt = fltout(c, depth, A(0));
	const int32_t before = decpt(c, flt) - 1;
	const uint32_t digits = buf + negative(c, flt);
	civ3::call_at(c, depth + 0x10, civ3__fptostr, {digits, ndec, flt});
	const int32_t exponent = decpt(c, flt) - 1;
	if (exponent >= -4 && exponent < s32(ndec)) {
		if (before < exponent) {
			uint32_t end = digits;
			while (rd8(c, end++)) {}
			wr8(c, end - 2, 0);
		}
		return civ3::call_at(c, depth, civ3__cftof2, {buf, ndec, flt, 1});
	}
	return civ3::call_at(c, depth, civ3__cftoe2, {buf, ndec, A(3), flt, 1});
}

// Moves the string at s, with its terminator, dist bytes on (memmove). With
// no distance it returns what eax holds.
CIV3_CDECL(_shift) {
	const uint32_t s = A(0), dist = A(1);
	if (!dist) return c.eax;
	// Below the saved edi and esi.
	const uint32_t n = civ3::call_at(c, 8, civ3_strlen, {s});
	return civ3::call_at(c, 0xC, civ3_memmove, {s + dist, s, n + 1});
}

// The digits of the STRFLT as `digits` digits at buf + 1 (zeros when they
// run out), rounded half up by the next one, with a '0' at buf for the
// carry: when it carries into it, the exponent goes up and the digits
// start at buf, else they move down to it. It returns where it rounded or
// moved them. The original counts the digits down in buf's slot.
CIV3_CDECL(_fptostr) {
	// Below the saved ebp, ebx, esi and edi.
	constexpr uint32_t depth = 0x10;
	const uint32_t buf = A(0), flt = A(2);
	const int32_t digits = s32(A(1));
	uint32_t mantissa = rd32(c, flt + flt_mantissa), p = buf + 1;
	wr8(c, buf, '0');
	if (digits > 0) {
		for (int32_t k = digits; k; --k) {
			const uint8_t d = rd8(c, mantissa);
			if (d) ++mantissa;
			wr8(c, p++, d ? d : '0');
		}
		wr32(c, c.esp + 4, 0);
	}
	wr8(c, p, 0);
	if (digits >= 0 && static_cast<int8_t>(rd8(c, mantissa)) >= '5') {
		for (--p; rd8(c, p) == '9'; --p) wr8(c, p, '0');
		wr8(c, p, rd8(c, p) + 1);
	}
	if (rd8(c, buf) == '1') {
		wr32(c, flt + flt_decpt, rd32(c, flt + flt_decpt) + 1);
		return p;
	}
	const uint32_t n = civ3::call_at(c, depth, civ3_strlen, {buf + 1});
	return civ3::call_at(c, depth + 4, civ3_memmove, {buf, buf + 1, n + 1});
}

// A double's sign, decimal exponent and 17 significant digits ($I10_OUTPUT
// of it as an LDOUBLE) in the STRFLT flt, with the digits copied to
// resultstr.
CIV3_CDECL(_fltout2) {
	// Below the saved ebp, the LDOUBLE and the FOS that $I10_OUTPUT fills, and
	// the saved esi and edi.
	const uint32_t ld = c.esp - 0x10, fos = c.esp - 0x2C;
	civ3::call_at(c, 0x34, civ3___dtold, {ld, c.esp + 4});
	// $I10_OUTPUT(ld, 17, 0, fos), whose LDOUBLE takes three dwords, of which
	// the original copies ten bytes: the arguments go in place, and the call
	// below them.
	constexpr uint32_t depth = 0x4C;
	const uint32_t args = c.esp - depth;
	rc::wr64(c.mem, args, rc::rd64(c.mem, ld));
	rc::wr16(c.mem, args + 8, rc::rd16(c.mem, ld + 8));
	wr32(c, args + 0xC, 17);
	wr32(c, args + 0x10, 0);
	wr32(c, args + 0x14, fos);
	const uint32_t status = civ3::call_at(c, depth, civ3_I10_OUTPUT);
	const uint32_t flt = A(2), resultstr = A(3);
	wr32(c, flt + 8, status);
	wr32(c, flt + flt_sign, sext8(rd8(c, fos + 2)));
	wr32(c, flt + flt_decpt, static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(rc::rd16(c.mem, fos)))));
	civ3::call_at(c, depth, civ3_strcpy, {resultstr, fos + 4});
	wr32(c, flt + flt_mantissa, resultstr);
	return flt;
}

// %#: a decimal point after the digits up to the exponent (an 'e' found
// with tolower first: the first character is the sign's or a digit's),
// the rest moved on by one. It returns the byte after the terminator.
CIV3_CDECL(_forcdecpt) {
	// Below the saved esi.
	uint32_t p = A(0);
	if (civ3::call_at(c, 4, civ3_tolower, {sext8(rd8(c, p))}) != 'e') {
		do ++p;
		while (civ3::crt::ctype_byte(c, sext8(rd8(c, p))) & civ3::crt::digit);
	}
	uint8_t carried = rd8(c, p), written;
	wr8(c, p, decimal_point(c));
	do {
		const uint8_t next = rd8(c, ++p);
		wr8(c, p, carried);
		written = carried;
		carried = next;
	} while (written);
	return carried;
}

// %g without #: the zeros at the end of the fraction dropped, and the
// decimal point with them if nothing is left after it; the exponent moves
// down. It returns where the terminator went, or the byte after it for a
// number without a point.
CIV3_CDECL(_cropzeros) {
	const uint8_t point = decimal_point(c);
	uint32_t p = A(0);
	while (rd8(c, p) && rd8(c, p) != point) ++p;
	if (!rd8(c, p++)) return p;
	while (rd8(c, p) && rd8(c, p) != 'e' && rd8(c, p) != 'E') ++p;
	uint32_t rest = p;
	do --p;
	while (rd8(c, p) == '0');
	if (rd8(c, p) == point) --p;
	uint8_t ch;
	do {
		ch = rd8(c, rest++);
		wr8(c, ++p, ch);
	} while (ch);
	return p;
}

// Whether the double at the argument is 0 or more (not for a NaN). Nothing
// in this runtime calls it: _output tests the sign of the text. The compare
// runs on the x87, whose condition codes it leaves.
CIV3_CDECL(_positive) {
	rc::fpush(c, rc::ldf64(c.mem, A(0)));
	rc::fcom(c, FST(0), rc::rdf64(c.mem, civ3::globals::math_zero));
	rc::fpop(c);
	// C0: below.
	return rc::fsw(c) & 0x100 ? 0 : 1;
}

// scanf's %e, %f and %g: the text at `number` as a double (flag) or a float
// at `argument`. The float goes through the slot of `number`.
CIV3_CDECL(_fassign) {
	// Below the saved ebp, the double.
	constexpr uint32_t depth = 0xC;
	const uint32_t argument = A(1), number = A(2);
	if (A(0)) {
		const uint32_t d = c.esp - 0xC;
		civ3::call_at(c, depth, civ3__atodbl, {d, number});
		wr32(c, argument, rd32(c, d));
		wr32(c, argument + 4, rd32(c, d + 4));
	} else {
		const uint32_t slot = c.esp + 0xC;
		civ3::call_at(c, depth, civ3__atoflt, {slot, number});
		wr32(c, argument, rd32(c, slot));
	}
	return argument;
}

// The number at str in the _flt flt (atof's): flags (0x200 no digits, 0x80
// overflow, 0x100 underflow), the bytes read and the double at 0x10.
CIV3_CDECL(_fltin2) {
	// Below the saved ebp, the LDOUBLE, the double and the end of the
	// number, and the saved ebx, esi and edi.
	constexpr uint32_t depth = 0x28;
	const uint32_t ld = c.esp - 0x1C, d = c.esp - 0x10, end = c.esp - 8;
	const uint32_t status = civ3::call_at(c, depth, civ3___strgtold12, {ld, end, A(1), 0, 0, 0, 0});
	uint32_t flags = 0;
	if (status & 4) {
		flags = 0x200;
		wr32(c, d, 0);
		wr32(c, d + 4, 0);
	} else {
		const uint32_t r = civ3::call_at(c, depth, civ3__ld12tod, {ld, d});
		if (status & 2 || r == 1) flags = 0x80;
		if (status & 1 || r == 2) flags |= 0x100;
	}
	const uint32_t flt = A(0), read = rd32(c, end) - A(1);
	rc::fpush(c, rc::ldf64(c.mem, d));
	wr32(c, flt, flags);
	rc::wrf64(c.mem, flt + 0x10, FST(0));
	rc::fpop(c);
	wr32(c, flt + 4, read);
	return flt;
}

// The number at the start of str, after white space, as a double on the x87
// stack (0.0 for none).
CIV3_CDECL_X87(atof) {
	// Below the saved ebp, the _flt, and the saved esi.
	const uint32_t flt = c.esp - 0x1C;
	uint32_t p = A(0);
	while (civ3::crt::ctype_byte(c, rd8(c, p)) & civ3::crt::space) ++p;
	// The original pushes _fltin2's last two arguments before it calls
	// strlen; later code reads GOG's.
	const uint32_t len = civ3::call_at(c, 0x28, civ3_strlen, {p});
	const uint32_t r = civ3::call_at(c, 0x20, civ3__fltin2, {flt, p, len, 0, 0});
	rc::fpush(c, rc::ldf64(c.mem, r + 0x10));
}
