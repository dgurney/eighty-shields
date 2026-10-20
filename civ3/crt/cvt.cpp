// The C runtime's conversions of doubles to text and back (MSVC 6's
// cvt.c, fltout.c and fltintrn), which printf's %e, %f and %g and scanf's
// floating-point conversions reach through _cfltcvt_tab, and atof.
//
// Every digit comes from the 12-byte arithmetic of ld12.cpp ($I10_OUTPUT
// for printf, __strgtold12 for scanf and atof), never from the host: MSVC
// 6 rounds to 17 significant digits and pads with zeros beyond them, and
// writes infinities and NaNs as 1#INF, -1#IND, 1#QNAN and 1#SNAN. The
// decimal point is the runtime's, which only setlocale (not linked)
// changes. Like the rest of the runtime's hand-written functions these
// keep the originals' frames and registers (override.h, civ3::push), and
// their doubles pass through the x87 model as the originals' fld and fstp
// do, which quiets a signalling NaN.

#include "c_locale.h"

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

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }

// The low byte of a register replaced, as `mov al, ...` does.
uint32_t with_low(uint32_t reg, uint8_t b) { return (reg & 0xFFFFFF00u) | b; }

uint32_t push_pop(rc::Cpu& c, uint32_t v) {
	civ3::push(c, v);
	return civ3::pop(c);
}

void call_pushed(rc::Cpu& c, rc::HostFn fn, uint32_t ret) { civ3::call(c, fn, {}, ret); }

uint8_t decimal_point(const rc::Cpu& c) { return rd8(c, civ3::globals::__decimal_point); }

// STRFLT, _fltout2's result: the sign ('-' or ' ', as the original's
// movsx of it), the decimal exponent, $I10_OUTPUT's status and the digits.
constexpr uint32_t flt_sign = 0, flt_decpt = 4, flt_mantissa = 0xC;

// The originals' `push ecx; push ecx; fld qword [eax]; fstp qword [esp]`:
// a double argument copied through the x87.
void push_double(rc::Cpu& c, uint32_t at) {
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	rc::fpush(c, rc::ldf64(c.mem, at));
	rc::wrf64(c.mem, c.esp, FST(0));
	rc::fpop(c);
}

// _cftoe, _cftof and _cftog start alike: a frame with the STRFLT at
// ebp - 0x10 and _fltout2's digits at ebp - 0x28, filled from *pvalue.
uint32_t fltout(rc::Cpu& c, uint32_t self, uint32_t ret) {
	const uint32_t flt = c.ebp - 0x10;
	civ3::push(c, c.ebp - 0x28);
	civ3::push(c, flt);
	push_double(c, rd32(c, c.ebp + 8));
	call_pushed(c, civ3__fltout2, self + ret);
	return flt;
}

} // namespace

// Fills printf's and scanf's table of conversions (_cfltcvt_tab), which
// holds _fptrap's address, a runtime error, until a program that uses
// floating point runs this: _cfltcvt, _cropzeros, _fassign, _forcdecpt,
// _positive and _cfltcvt again (_cldcvt, for long doubles).
CIV3_CDECL(_cfltcvt_init) {
	const uint32_t tab = civ3::globals::_cfltcvt_tab;
	c.eax = civ3::entries::_cfltcvt;
	wr32(c, tab + 4, civ3::entries::_cropzeros);
	wr32(c, tab, c.eax);
	wr32(c, tab + 8, civ3::entries::_fassign);
	wr32(c, tab + 0xC, civ3::entries::_forcdecpt);
	wr32(c, tab + 0x10, civ3::entries::_positive);
	wr32(c, tab + 0x14, c.eax);
	return c.eax;
}

// The table's entries before _cfltcvt_init: runtime error 2, "floating
// point not loaded".
CIV3_CDECL(_fptrap) {
	constexpr uint32_t self = civ3::entries::_fptrap;
	c.eax = civ3::call(c, civ3__amsg_exit, {2}, self + 7);
	civ3::pop_ecx(c);
	return c.eax;
}

// The double at `pvalue` in `buffer`, by printf's format character: 'e'
// or 'E' (_cftoe), 'f' (_cftof), anything else as 'g' (_cftog).
CIV3_CDECL(_cfltcvt) {
	constexpr uint32_t self = civ3::entries::_cfltcvt;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t format = rd32(c, c.ebp + 0x10);
	const uint32_t pvalue = rd32(c, c.ebp + 8), buffer = rd32(c, c.ebp + 0xC), precision = rd32(c, c.ebp + 0x14),
	               caps = rd32(c, c.ebp + 0x18);
	if (format == 'e' || format == 'E') {
		civ3::call(c, civ3__cftoe, {pvalue, buffer, precision, caps}, self + 0x4c);
	} else if (format == 'f') {
		civ3::call(c, civ3__cftof, {pvalue, buffer, precision}, self + 0x23);
	} else {
		civ3::call(c, civ3__cftog, {pvalue, buffer, precision, caps}, self + 0x39);
	}
	c.ebp = civ3::pop(c);
	return c.eax;
}

// %e: ndec digits after the point, the exponent at least three digits.
CIV3_CDECL(_cftoe) {
	constexpr uint32_t self = civ3::entries::_cftoe;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x28;
	c.eax = c.ebp - 0x28;
	civ3::push(c, c.esi);
	const uint32_t flt = fltout(c, self, 0x1e);
	c.esi = rd32(c, c.ebp + 0x10);
	const uint32_t buf = rd32(c, c.ebp + 0xC);
	civ3::push(c, flt);
	c.edx = buf;
	c.eax = c.esi + 1;
	civ3::push(c, c.eax);
	c.eax = rd32(c, flt + flt_sign) == '-';
	c.ecx = s32(c.esi) > 0;
	c.edx += c.eax;
	c.ecx += c.edx;
	civ3::push(c, c.ecx);
	call_pushed(c, civ3__fptostr, self + 0x46);
	c.eax = flt;
	civ3::push(c, 0);
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, c.ebp + 0x14));
	civ3::push(c, c.esi);
	civ3::push(c, buf);
	call_pushed(c, civ3__cftoe2, self + 0x58);
	c.eax = buf;
	c.esp += 0x30;
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The digits _fptostr left at buf (with the sign's place) as %e's or as
// %g's in e style (g_fmt, which shifts the digits right to make room for
// the decimal point first): the sign, the first digit, the point and ndec
// digits, then "e+000" (or 'E' with caps) with the exponent added in.
CIV3_CDECL(_cftoe2) {
	constexpr uint32_t self = civ3::entries::_cftoe2;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t buf = rd32(c, c.ebp + 8), ndec = c.ebp + 0xC, caps = c.ebp + 0x10, g_fmt = c.ebp + 0x18;
	civ3::push(c, c.ebx);
	c.ebx = 0;
	civ3::push(c, c.esi);
	c.esi = rd32(c, c.ebp + 0x14);
	const uint32_t flt = c.esi;
	civ3::push(c, c.edi);
	c.edi = buf;
	if (rd8(c, g_fmt)) {
		c.eax = s32(rd32(c, ndec)) > 0;
		civ3::push(c, c.eax);
		c.eax = (rd32(c, flt + flt_sign) == '-') + c.edi;
		civ3::push(c, c.eax);
		call_pushed(c, civ3__shift, self + 0x2c);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
	}
	c.eax = c.edi;
	if (rd32(c, flt + flt_sign) == '-') {
		wr8(c, c.edi, '-');
		c.eax = c.edi + 1;
	}
	if (s32(rd32(c, ndec)) > 0) {
		c.edx = with_low(c.edx, rd8(c, c.eax + 1));
		c.ecx = c.eax + 1;
		wr8(c, c.eax, c.edx);
		c.eax = c.ecx;
		c.ecx = with_low(c.ecx, decimal_point(c));
		wr8(c, c.eax, c.ecx);
	}
	c.ecx = !rd8(c, g_fmt);
	civ3::push(c, civ3::globals::str_e000);
	c.ecx += c.eax + rd32(c, ndec);
	civ3::push(c, c.ecx);
	call_pushed(c, civ3_strcpy, self + 0x6a);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	c.ecx = c.eax;
	if (rd32(c, caps)) wr8(c, c.ecx, 'E');
	c.eax = rd32(c, flt + flt_mantissa);
	c.ecx++;
	if (rd8(c, c.eax) != '0') {
		c.ebx = rd32(c, flt + flt_decpt) - 1;
		if (s32(c.ebx) < 0) {
			c.ebx = 0 - c.ebx;
			wr8(c, c.ecx, '-');
		}
		c.ecx++;
		if (s32(c.ebx) >= 100) {
			c.eax = c.ebx;
			c.esi = push_pop(c, 100);
			wr8(c, c.ecx, rd8(c, c.ecx) + static_cast<uint8_t>(s32(c.eax) / 100));
			c.edx = static_cast<uint32_t>(s32(c.ebx) % 100);
			c.eax = static_cast<uint32_t>(s32(c.ebx) / 100);
			c.ebx = c.edx;
		}
		c.ecx++;
		if (s32(c.ebx) >= 10) {
			c.eax = c.ebx;
			c.esi = push_pop(c, 10);
			wr8(c, c.ecx, rd8(c, c.ecx) + static_cast<uint8_t>(s32(c.eax) / 10));
			c.edx = static_cast<uint32_t>(s32(c.ebx) % 10);
			c.eax = static_cast<uint32_t>(s32(c.ebx) / 10);
			c.ebx = c.edx;
		}
		wr8(c, c.ecx + 1, rd8(c, c.ecx + 1) + static_cast<uint8_t>(c.ebx));
	}
	c.eax = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// %f: ndec digits after the point.
CIV3_CDECL(_cftof) {
	constexpr uint32_t self = civ3::entries::_cftof;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x28;
	c.eax = c.ebp - 0x28;
	civ3::push(c, c.esi);
	const uint32_t flt = fltout(c, self, 0x1e);
	c.esi = rd32(c, c.ebp + 0x10);
	const uint32_t buf = rd32(c, c.ebp + 0xC);
	civ3::push(c, flt);
	c.eax = rd32(c, flt + flt_decpt) + c.esi;
	civ3::push(c, c.eax);
	c.eax = (rd32(c, flt + flt_sign) == '-') + buf;
	civ3::push(c, c.eax);
	call_pushed(c, civ3__fptostr, self + 0x3d);
	c.eax = flt;
	civ3::push(c, 0);
	civ3::push(c, c.eax);
	civ3::push(c, c.esi);
	civ3::push(c, buf);
	call_pushed(c, civ3__cftof2, self + 0x4c);
	c.eax = buf;
	c.esp += 0x2C;
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The digits _fptostr left at buf (with the sign's place) as %f's or as
// %g's in f style (g_fmt): the sign, the integer digits (a 0 shifted in
// when there are none), the point and ndec digits, zeros shifted in after
// it for a negative exponent. With g_fmt, a number that rounding carried
// to one more digit (decpt - 1 == ndec) is "0" at the end.
CIV3_CDECL(_cftof2) {
	constexpr uint32_t self = civ3::entries::_cftof2;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t ndec = c.ebp + 0xC, g_fmt = c.ebp + 0x14;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rd32(c, c.ebp + 0x10);
	c.ebx = rd32(c, c.ebp + 8);
	const uint32_t flt = c.esi, buf = c.ebx;
	civ3::push(c, c.edi);
	c.eax = rd32(c, flt + flt_decpt) - 1;
	if (rd8(c, g_fmt) && c.eax == rd32(c, ndec)) {
		c.ecx = (rd32(c, flt + flt_sign) == '-') + c.eax + c.ebx;
		c.eax = c.ecx;
		wr8(c, c.eax, '0');
		wr8(c, c.eax + 1, 0);
	}
	c.edi = buf;
	if (rd32(c, flt + flt_sign) == '-') {
		wr8(c, buf, '-');
		c.edi = buf + 1;
	}
	c.eax = rd32(c, flt + flt_decpt);
	if (s32(c.eax) > 0) {
		c.edi += c.eax;
	} else {
		civ3::push(c, 1);
		civ3::push(c, c.edi);
		call_pushed(c, civ3__shift, self + 0x4c);
		c.ecx = civ3::pop(c);
		wr8(c, c.edi, '0');
		c.ecx = civ3::pop(c);
		c.edi++;
	}
	if (s32(rd32(c, ndec)) > 0) {
		civ3::push(c, 1);
		civ3::push(c, c.edi);
		call_pushed(c, civ3__shift, self + 0x64);
		c.eax = with_low(c.eax, decimal_point(c));
		c.ecx = civ3::pop(c);
		wr8(c, c.edi, c.eax);
		c.esi = rd32(c, flt + flt_decpt);
		c.edi++;
		c.ecx = civ3::pop(c);
		if (s32(c.esi) < 0) {
			c.esi = 0 - c.esi;
			// %f shifts in as many zeros as it has room for in ndec, %g all
			// of them.
			if (rd8(c, g_fmt) || s32(rd32(c, ndec)) >= s32(c.esi)) wr32(c, ndec, c.esi);
			civ3::push(c, rd32(c, ndec));
			civ3::push(c, c.edi);
			call_pushed(c, civ3__shift, self + 0x92);
			civ3::push(c, rd32(c, ndec));
			civ3::push(c, '0');
			civ3::push(c, c.edi);
			call_pushed(c, civ3_memset, self + 0x9d);
			c.esp += 0x14;
		}
	}
	c.edi = civ3::pop(c);
	c.eax = buf;
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// %g: ndec significant digits, in f style for exponents from -4 to below
// ndec (the last digit dropped when rounding carried into a new one), else
// in e style.
CIV3_CDECL(_cftog) {
	constexpr uint32_t self = civ3::entries::_cftog;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x28;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.eax = c.ebp - 0x28;
	civ3::push(c, c.edi);
	const uint32_t flt = fltout(c, self, 0x20);
	c.eax = rd32(c, flt + flt_decpt);
	c.ebx = rd32(c, c.ebp + 0x10);
	c.esi = c.eax - 1;
	c.eax = (rd32(c, flt + flt_sign) == '-') + rd32(c, c.ebp + 0xC);
	c.edi = c.eax;
	civ3::push(c, flt);
	civ3::push(c, c.ebx);
	civ3::push(c, c.edi);
	call_pushed(c, civ3__fptostr, self + 0x42);
	c.eax = rd32(c, flt + flt_decpt);
	c.esp += 0x1C;
	c.eax--;
	const bool carried = s32(c.esi) < s32(c.eax);
	c.ecx = with_low(c.ecx, carried);
	if (s32(c.eax) >= -4 && s32(c.eax) < s32(c.ebx)) {
		if (carried) {
			do {
				c.eax = with_low(c.eax, rd8(c, c.edi));
				c.edi++;
			} while (static_cast<uint8_t>(c.eax));
			wr8(c, c.edi - 2, 0);
		}
		civ3::push(c, 1);
		civ3::push(c, flt);
		civ3::push(c, c.ebx);
		civ3::push(c, rd32(c, c.ebp + 0xC));
		call_pushed(c, civ3__cftof2, self + 0x74);
		c.esp += 0x10;
	} else {
		civ3::push(c, 1);
		civ3::push(c, flt);
		civ3::push(c, rd32(c, c.ebp + 0x14));
		civ3::push(c, c.ebx);
		civ3::push(c, rd32(c, c.ebp + 0xC));
		call_pushed(c, civ3__cftoe2, self + 0x8b);
		c.esp += 0x14;
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// Moves the string at s, with its terminator, dist bytes on (memmove).
CIV3_CDECL(_shift) {
	constexpr uint32_t self = civ3::entries::_shift;
	const uint32_t dist = A(1);
	civ3::push(c, c.edi);
	c.edi = dist;
	if (c.edi) {
		civ3::push(c, c.esi);
		c.esi = rd32(c, c.esp + 0xC);
		civ3::push(c, c.esi);
		call_pushed(c, civ3_strlen, self + 0x14);
		civ3::push(c, c.eax + 1);
		civ3::push(c, c.esi);
		c.esi += c.edi;
		civ3::push(c, c.esi);
		call_pushed(c, civ3_memmove, self + 0x1f);
		c.esp += 0x10;
		c.esi = civ3::pop(c);
	}
	c.edi = civ3::pop(c);
	return c.eax;
}

// The digits of the STRFLT as `digits` digits at buf + 1 (zeros when they
// run out), rounded half up by the next one, with a '0' at buf for the
// carry: when it carries into it, the exponent goes up and the digits
// start at buf, else they move down to it.
CIV3_CDECL(_fptostr) {
	constexpr uint32_t self = civ3::entries::_fptostr;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.edx = rd32(c, c.ebp + 0x10);
	civ3::push(c, c.ebx);
	c.ebx = rd32(c, c.ebp + 0xC);
	civ3::push(c, c.esi);
	c.esi = rd32(c, c.ebp + 8);
	c.ecx = rd32(c, c.edx + flt_mantissa);
	civ3::push(c, c.edi);
	c.edi = c.esi + 1;
	wr8(c, c.esi, '0');
	c.eax = c.edi;
	if (s32(c.ebx) > 0) {
		const uint32_t count = c.ebp + 8;
		wr32(c, count, c.ebx);
		c.ebx = 0;
		do {
			c.edx = with_low(c.edx, rd8(c, c.ecx));
			if (static_cast<uint8_t>(c.edx)) {
				c.edx = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(c.edx)));
				c.ecx++;
			} else {
				c.edx = push_pop(c, '0');
			}
			wr8(c, c.eax, c.edx);
			c.eax++;
			wr32(c, count, rd32(c, count) - 1);
		} while (rd32(c, count));
		c.edx = rd32(c, c.ebp + 0x10);
	}
	wr8(c, c.eax, 0);
	if (s32(c.ebx) >= 0 && static_cast<int8_t>(rd8(c, c.ecx)) >= '5') {
		for (c.eax--; rd8(c, c.eax) == '9'; c.eax--) wr8(c, c.eax, '0');
		wr8(c, c.eax, rd8(c, c.eax) + 1);
	}
	if (rd8(c, c.esi) == '1') {
		wr32(c, c.edx + flt_decpt, rd32(c, c.edx + flt_decpt) + 1);
	} else {
		civ3::push(c, c.edi);
		call_pushed(c, civ3_strlen, self + 0x66);
		civ3::push(c, c.eax + 1);
		civ3::push(c, c.edi);
		civ3::push(c, c.esi);
		call_pushed(c, civ3_memmove, self + 0x6f);
		c.esp += 0x10;
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// A double's sign, decimal exponent and 17 significant digits ($I10_OUTPUT
// of it as an LDOUBLE) in the STRFLT flt, with the digits copied to
// resultstr.
CIV3_CDECL(_fltout2) {
	constexpr uint32_t self = civ3::entries::_fltout2;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x28;
	const uint32_t ld = c.ebp - 0xC, fos = c.ebp - 0x28;
	civ3::push(c, c.esi);
	c.eax = c.ebp + 8;
	civ3::push(c, c.edi);
	civ3::push(c, c.eax);
	civ3::push(c, ld);
	call_pushed(c, civ3___dtold, self + 0x15);
	c.ecx = civ3::pop(c);
	c.eax = fos;
	c.ecx = civ3::pop(c);
	civ3::push(c, c.eax);
	civ3::push(c, 0);
	civ3::push(c, 0x11);
	// The LDOUBLE as a stack argument of three dwords, of which the copy
	// writes ten bytes.
	c.esp -= 0xC;
	for (uint32_t k = 0; k < 8; k += 4) wr32(c, c.esp + k, rd32(c, ld + k));
	rc::wr16(c.mem, c.esp + 8, rc::rd16(c.mem, ld + 8));
	c.esi = ld + 10;
	c.edi = c.esp + 10;
	call_pushed(c, civ3_I10_OUTPUT, self + 0x30);
	c.esi = rd32(c, c.ebp + 0x10);
	c.edi = rd32(c, c.ebp + 0x14);
	const uint32_t flt = c.esi;
	wr32(c, flt + 8, c.eax);
	c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rd8(c, fos + 2))));
	wr32(c, flt + flt_sign, c.eax);
	c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(rc::rd16(c.mem, fos))));
	wr32(c, flt + flt_decpt, c.eax);
	civ3::push(c, fos + 4);
	civ3::push(c, c.edi);
	call_pushed(c, civ3_strcpy, self + 0x50);
	c.esp += 0x20;
	wr32(c, flt + flt_mantissa, c.edi);
	c.eax = flt;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// %#: a decimal point after the digits up to the exponent (an 'e' found
// with tolower first: the first character is the sign's or a digit's),
// the rest moved on by one.
CIV3_CDECL(_forcdecpt) {
	constexpr uint32_t self = civ3::entries::_forcdecpt;
	const uint32_t buf = A(0);
	civ3::push(c, c.esi);
	c.esi = buf;
	c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rd8(c, c.esi))));
	c.eax = civ3::call(c, civ3_tolower, {c.eax}, self + 0xe);
	civ3::pop_ecx(c);
	if (c.eax != 'e') {
		do {
			c.esi++;
			c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rd8(c, c.esi))));
			c.ecx = rd32(c, civ3::globals::_pctype);
			c.eax = rd8(c, c.ecx + 2 * c.eax) & civ3::crt::digit;
		} while (c.eax);
	}
	c.ecx = with_low(c.ecx, decimal_point(c));
	c.eax = with_low(c.eax, rd8(c, c.esi));
	wr8(c, c.esi, c.ecx);
	c.esi++;
	do {
		c.ecx = with_low(c.ecx, rd8(c, c.esi));
		wr8(c, c.esi, c.eax);
		c.eax = with_low(c.eax, static_cast<uint8_t>(c.ecx));
		c.ecx = with_low(c.ecx, rd8(c, c.esi));
		c.esi++;
	} while (static_cast<uint8_t>(c.ecx));
	c.esi = civ3::pop(c);
	return c.eax;
}

// %g without #: the zeros at the end of the fraction dropped, and the
// decimal point with them if nothing is left after it; the exponent moves
// down.
CIV3_CDECL(_cropzeros) {
	c.eax = A(0);
	c.edx = with_low(c.edx, decimal_point(c));
	const uint8_t point = static_cast<uint8_t>(c.edx);
	c.ecx = with_low(c.ecx, rd8(c, c.eax));
	while (static_cast<uint8_t>(c.ecx) && static_cast<uint8_t>(c.ecx) != point) {
		c.ecx = with_low(c.ecx, rd8(c, c.eax + 1));
		c.eax++;
	}
	c.ecx = with_low(c.ecx, rd8(c, c.eax));
	c.eax++;
	if (!static_cast<uint8_t>(c.ecx)) return c.eax;
	for (;; c.eax++) {
		c.ecx = with_low(c.ecx, rd8(c, c.eax));
		const uint8_t cl = static_cast<uint8_t>(c.ecx);
		if (!cl || cl == 'e' || cl == 'E') break;
	}
	c.ecx = c.eax;
	do c.eax--;
	while (rd8(c, c.eax) == '0');
	if (rd8(c, c.eax) == point) c.eax--;
	do {
		c.edx = with_low(c.edx, rd8(c, c.ecx));
		c.eax++;
		c.ecx++;
		wr8(c, c.eax, c.edx);
	} while (static_cast<uint8_t>(c.edx));
	return c.eax;
}

// Whether the double at the argument is 0 or more (not for a NaN). Nothing
// in this runtime calls it: _output tests the sign of the text. The compare
// runs on the x87, whose condition codes it leaves.
CIV3_CDECL(_positive) {
	c.eax = A(0);
	rc::fpush(c, rc::ldf64(c.mem, c.eax));
	rc::fcom(c, FST(0), rc::rdf64(c.mem, civ3::globals::math_zero));
	rc::fpop(c);
	const uint16_t sw = rc::fsw(c);
	c.eax = (c.eax & 0xFFFF0000u) | sw;
	// sahf; jb: C0 is the carry.
	if (sw & 0x100) return 0;
	return push_pop(c, 1);
}

// scanf's %e, %f and %g: the text at `number` as a double (flag) or a float
// at `argument`. The float goes through the slot of `number`.
CIV3_CDECL(_fassign) {
	constexpr uint32_t self = civ3::entries::_fassign;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t number = c.ebp + 0x10;
	civ3::push(c, rd32(c, number));
	if (rd32(c, c.ebp + 8)) {
		c.eax = c.ebp - 8;
		civ3::push(c, c.eax);
		call_pushed(c, civ3__atodbl, self + 0x17);
		c.eax = rd32(c, c.ebp + 0xC);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		c.ecx = rd32(c, c.ebp - 8);
		wr32(c, c.eax, c.ecx);
		c.ecx = rd32(c, c.ebp - 4);
		wr32(c, c.eax + 4, c.ecx);
	} else {
		c.eax = number;
		civ3::push(c, c.eax);
		call_pushed(c, civ3__atoflt, self + 0x32);
		c.eax = rd32(c, c.ebp + 0xC);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		c.ecx = rd32(c, number);
		wr32(c, c.eax, c.ecx);
	}
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The number at str in the _flt flt (atof's): flags (0x200 no digits, 0x80
// overflow, 0x100 underflow), the bytes read and the double at 0x10.
CIV3_CDECL(_fltin2) {
	constexpr uint32_t self = civ3::entries::_fltin2;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x18;
	const uint32_t ld = c.ebp - 0x18, d = c.ebp - 0xC, end = c.ebp - 4;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = 0;
	civ3::push(c, c.edi);
	for (int k = 0; k < 4; ++k) civ3::push(c, c.esi);
	civ3::push(c, rd32(c, c.ebp + 0xC));
	c.eax = end;
	c.edi = 0;
	civ3::push(c, c.eax);
	c.eax = ld;
	civ3::push(c, c.eax);
	call_pushed(c, civ3___strgtold12, self + 0x21);
	c.ebx = c.eax;
	c.esp += 0x1C;
	if (c.ebx & 4) {
		c.edi = 0x200;
		wr32(c, d, c.esi);
		wr32(c, d + 4, c.esi);
	} else {
		civ3::push(c, d);
		c.eax = ld;
		civ3::push(c, c.eax);
		call_pushed(c, civ3__ld12tod, self + 0x45);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		if (c.ebx & 2 || c.eax == 1) c.edi = 0x80;
		if (c.ebx & 1 || c.eax == 2) c.edi |= 0x100;
	}
	c.eax = rd32(c, c.ebp + 8);
	c.ecx = rd32(c, end) - rd32(c, c.ebp + 0xC);
	rc::fpush(c, rc::ldf64(c.mem, d));
	wr32(c, c.eax, c.edi);
	c.edi = civ3::pop(c);
	rc::wrf64(c.mem, c.eax + 0x10, FST(0));
	rc::fpop(c);
	c.esi = civ3::pop(c);
	wr32(c, c.eax + 4, c.ecx);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The number at the start of str, after white space, as a double on the x87
// stack (0.0 for none).
CIV3_CDECL_X87(atof) {
	constexpr uint32_t self = civ3::entries::atof;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x18;
	const uint32_t flt = c.ebp - 0x18;
	civ3::push(c, c.esi);
	c.esi = rd32(c, c.ebp + 8);
	for (;; c.esi++) {
		c.eax = rd8(c, c.esi);
		c.ecx = rd32(c, civ3::globals::_pctype);
		c.eax = rd8(c, c.ecx + 2 * c.eax) & civ3::crt::space;
		if (!c.eax) break;
	}
	civ3::push(c, 0);
	civ3::push(c, 0);
	civ3::push(c, c.esi);
	call_pushed(c, civ3_strlen, self + 0x42);
	c.ecx = civ3::pop(c);
	civ3::push(c, c.eax);
	c.eax = flt;
	civ3::push(c, c.esi);
	civ3::push(c, c.eax);
	call_pushed(c, civ3__fltin2, self + 0x4e);
	rc::fpush(c, rc::ldf64(c.mem, c.eax + 0x10));
	c.esp += 0x14;
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}
