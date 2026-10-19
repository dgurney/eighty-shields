// The C runtime's conversions between numbers and strings (MSVC 6), in the
// C locale (civ3/crt/c_locale.h), whose ctype table classifies the
// characters.
//
// They keep the originals' frames and leave ecx and edx as the originals
// do (override.h, civ3::push): strtoxl and _atoi64 follow the originals'
// loops, with their registers, and the functions they call see those.

#include "c_locale.h"

// The calling thread's errno (&_getptd()->_terrno), allocating its data block
// on the first call.
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(toupper);
// _itoa's and _ultoa's conversion: (value, buffer, radix, negative).
CIV3_RECOMPILED(xtoa);

using namespace civ3::crt;

namespace {

// strtoxl's flags: the caller's (strtoul passes unsigned) and its own.
constexpr uint32_t fl_unsigned = 1, fl_neg = 2, fl_overflow = 4, fl_readdigit = 8;
constexpr uint32_t erange = 0x22;

void set_low_byte(uint32_t& r, uint8_t b) { r = (r & ~0xFFu) | b; }

} // namespace

// strtol and strtoul (docs/re/crt.md). The original keeps its base and flags
// in their argument slots and changes them there, which its caller sees, and
// its position and number in locals of its frame. Its registers hold the
// character (bl), the position (esi) and the classes of letters (edi), which
// toupper and _errno see; it leaves in ecx the value of the last digit or
// letter it read, or the table's pointer if it read none, and in edx the
// remainder of its division of 0xFFFFFFFF by the base (but where it calls
// _errno, which leaves its own).
CIV3_CDECL(strtoxl) {
	constexpr uint32_t self = civ3::entries::strtoxl;
	const uint32_t esp = c.esp, ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t nptr = rc::rd32(c.mem, c.ebp + 8), endptr = c.ebp + 0xc, base = c.ebp + 0x10, flags = c.ebp + 0x14;
	const uint32_t p = c.ebp - 4, number = c.ebp - 8, maxval = c.ebp - 0xc;
	const auto rd = [&](uint32_t a) { return rc::rd32(c.mem, a); };
	const auto wr = [&](uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); };
	const auto next = [&] { set_low_byte(c.ebx, rc::rd8(c.mem, c.esi++)); };
	c.esp -= 0xc;
	civ3::push(c, c.ebx);
	wr(number, 0);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = nptr;
	set_low_byte(c.ebx, rc::rd8(c.mem, c.edi));
	c.esi = c.edi + 1;
	wr(p, c.esi);
	for (;;) {
		c.ecx = rd(civ3::globals::_pctype);
		c.eax = ctype_byte(c, c.ebx & 0xFF) & space;
		if (!c.eax) break;
		next();
	}
	wr(p, c.esi);
	const uint8_t sign = c.ebx & 0xFF;
	if (sign == '-') wr(flags, rd(flags) | fl_neg);
	if (sign == '-' || sign == '+') {
		next();
		wr(p, c.esi);
	}
	c.eax = rd(base);
	if (static_cast<int32_t>(c.eax) < 0 || c.eax == 1 || static_cast<int32_t>(c.eax) > 36) {
		if (rd(endptr)) wr(rd(endptr), c.edi);
		c.eax = 0;
	} else {
		const auto x_at = [&](uint32_t a) {
			set_low_byte(c.eax, rc::rd8(c.mem, a));
			return (c.eax & 0xFF) == 'x' || (c.eax & 0xFF) == 'X';
		};
		// `push 16; pop ecx`.
		wr(c.esp - 4, 16);
		c.ecx = 16;
		bool hex_prefix = true;
		if (!c.eax) {
			if ((c.ebx & 0xFF) != '0') {
				wr(base, 10);
				hex_prefix = false;
			} else if (!x_at(c.esi)) {
				wr(base, 8);
				hex_prefix = false;
			} else {
				wr(base, 16);
			}
		}
		if (hex_prefix && rd(base) == 16 && (c.ebx & 0xFF) == '0' && x_at(c.esi)) {
			set_low_byte(c.ebx, rc::rd8(c.mem, c.esi + 1));
			c.esi += 2;
			wr(p, c.esi);
		}
		c.eax = 0xFFFFFFFFu / rd(base);
		c.edx = 0xFFFFFFFFu % rd(base);
		c.edi = alpha | upper | lower;
		wr(maxval, c.eax);
		for (;;) {
			c.esi = c.ebx & 0xFF;
			c.eax = ctype_byte(c, c.esi) & digit;
			// The character is signed here, as in the original, so a byte
			// from 0x80 up that the table called a digit or letter would
			// not be one.
			const uint32_t ch = static_cast<uint32_t>(static_cast<int8_t>(c.ebx & 0xFF));
			if (c.eax) {
				c.ecx = ch - '0';
			} else {
				c.eax = ctype(c, c.esi) & c.edi;
				if (!c.eax) break;
				c.eax = civ3::call(c, civ3_toupper, {ch}, self + 0x130);
				civ3::pop_ecx(c);
				c.ecx = c.eax - 'A' + 10;
			}
			if (c.ecx >= rd(base)) break;
			c.esi = rd(number);
			wr(flags, rd(flags) | fl_readdigit);
			bool fits = c.esi < rd(maxval);
			if (c.esi == rd(maxval)) {
				c.eax = 0xFFFFFFFFu / rd(base);
				c.edx = 0xFFFFFFFFu % rd(base);
				fits = c.ecx <= c.edx;
			}
			if (fits) {
				c.esi = c.esi * rd(base) + c.ecx;
				wr(number, c.esi);
			} else {
				wr(flags, rd(flags) | fl_overflow);
			}
			c.eax = rd(p);
			wr(p, c.eax + 1);
			set_low_byte(c.ebx, rc::rd8(c.mem, c.eax));
		}
		const uint32_t fl = rd(flags);
		wr(p, rd(p) - 1);
		c.ebx = rd(endptr);
		if (!(fl & fl_readdigit)) {
			if (c.ebx) wr(p, nptr);
			wr(number, 0);
		} else {
			c.esi = 0x7FFFFFFF;
			if (fl & fl_overflow ||
			    (!(fl & fl_unsigned) && (fl & fl_neg ? rd(number) > 0x80000000u : rd(number) > c.esi))) {
				wr(civ3::call(c, civ3__errno, {}, self + 0x1b7), erange);
				wr(number, fl & fl_unsigned ? 0xFFFFFFFFu : fl & fl_neg ? 0x80000000u : c.esi);
			}
		}
		if (c.ebx) wr(c.ebx, rd(p));
		if (fl & fl_neg) wr(number, 0 - rd(number));
		c.eax = rd(number);
	}
	c.ebx = ebx;
	c.esi = esi;
	c.edi = edi;
	c.ebp = ebp;
	c.esp = esp;
	return c.eax;
}

CIV3_CDECL(strtoul) {
	return civ3::call(c, civ3_strtoxl, {A(0), A(1), A(2), fl_unsigned}, civ3::entries::strtoul + 0x13);
}

CIV3_CDECL(_ultoa) {
	civ3::call(c, civ3_xtoa, {A(0), A(1), A(2), 0}, civ3::entries::_ultoa + 0x13);
	return A(1);
}

// A minus sign for negative values in radix 10 only; other radices convert
// the value as unsigned. xtoa takes the radix as it is: 0 is a divide
// error, 1 never ends (it writes until it faults), and above 36 the digits
// go on past 'z'. The original has an ebp frame, which xtoa saves.
CIV3_CDECL(_itoa) {
	const uint32_t value = A(0), buffer = A(1), radix = A(2);
	const bool negative = radix == 10 && static_cast<int32_t>(value) < 0;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::call(c, civ3_xtoa, {value, buffer, negative ? 10 : radix, negative}, civ3::entries::_itoa + 0x25);
	c.ebp = civ3::pop(c);
	return A(1);
}

// Leading white space, one sign and decimal digits by the ctype table, the
// value wrapping as it overflows (it does not saturate like strtol). The
// original pushes ebx, ebp, esi and edi, and leaves the table's pointer in
// ecx, which it reads it through.
CIV3_CDECL(atol) {
	rc::wr32(c.mem, c.esp - 4, c.ebx);
	rc::wr32(c.mem, c.esp - 8, c.ebp);
	rc::wr32(c.mem, c.esp - 12, c.esi);
	rc::wr32(c.mem, c.esp - 16, c.edi);
	uint32_t p = A(0);
	while (ctype_byte(c, rc::rd8(c.mem, p)) & space) ++p;
	c.ecx = rc::rd32(c.mem, civ3::globals::_pctype);
	const uint8_t sign = rc::rd8(c.mem, p++);
	uint32_t ch = sign == '-' || sign == '+' ? rc::rd8(c.mem, p++) : sign;
	uint32_t total = 0;
	for (; ctype_byte(c, ch) & digit; ch = rc::rd8(c.mem, p++)) total = total * 10 + ch - '0';
	return sign == '-' ? 0 - total : total;
}

// atol, whose argument it pushes again and pops into ecx.
CIV3_CDECL(atoi) {
	const uint32_t r = civ3::call(c, civ3_atol, {A(0)}, civ3::entries::atoi + 9);
	civ3::pop_ecx(c);
	return r;
}

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(_allmul);

// Leading white space, one sign and decimal digits; no overflow check, the
// value wraps. The original's loops: it reserves a local with `push ecx`,
// where it keeps the sign's character, keeps each digit's value in its
// argument slot, which the caller sees, and multiplies the total (in
// ebp:ebx) by 10 with _allmul. Its last `pop ecx` leaves the sign's
// character in ecx.
CIV3_CDECL64(_atoi64) {
	constexpr uint32_t self = civ3::entries::_atoi64;
	const uint32_t esp = c.esp, ebx = c.ebx, ebp = c.ebp, esi = c.esi, edi = c.edi, string = A(0);
	civ3::push(c, c.ecx);
	civ3::push(c, c.ebx);
	civ3::push(c, c.ebp);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = string;
	for (;; ++c.edi) {
		c.ecx = rc::rd32(c.mem, civ3::globals::_pctype);
		c.eax = ctype_byte(c, rc::rd8(c.mem, c.edi)) & space;
		if (!c.eax) break;
	}
	c.esi = rc::rd8(c.mem, c.edi++);
	rc::wr32(c.mem, esp - 4, c.esi);
	if (c.esi == '-' || c.esi == '+') c.esi = rc::rd8(c.mem, c.edi++);
	c.ebx = 0;
	c.ebp = 0;
	for (;;) {
		c.eax = ctype_byte(c, c.esi) & digit;
		if (!c.eax) break;
		const uint32_t d = c.esi - '0';
		rc::wr32(c.mem, esp + 4, d);
		c.esi = 0;
		c.edx = 0;
		civ3::call(c, civ3__allmul, {c.ebx, c.ebp, 10, 0}, self + 0x8c);
		const uint64_t total = (c.eax | uint64_t{c.edx} << 32) + d;
		c.ecx = static_cast<uint32_t>(total);
		c.ebx = c.ecx;
		c.ebp = static_cast<uint32_t>(total >> 32);
		c.esi = rc::rd8(c.mem, c.edi++);
	}
	const uint64_t total = c.ebx | uint64_t{c.ebp} << 32;
	c.ecx = rc::rd32(c.mem, esp - 4);
	const bool negative = c.ecx == '-';
	c.ebx = ebx;
	c.ebp = ebp;
	c.esi = esi;
	c.edi = edi;
	c.esp = esp;
	return negative ? 0 - total : total;
}

#endif

// abs(INT_MIN) is INT_MIN, as the original's `neg` gives.
CIV3_CDECL(abs) { return static_cast<int32_t>(A(0)) < 0 ? 0 - A(0) : A(0); }
