// The C runtime's arithmetic on 12-byte floating-point numbers (MSVC 6's
// tenbyte.c, mantold.c, cvt.c and intrncvt.c), with which it converts
// between doubles and decimal digits: printf's digits come from
// $I10_OUTPUT, scanf's and atof's doubles from __strgtold12 and _ld12tod.
//
// The 12-byte numbers are the runtime's _LDBL12 (a mantissa of 96 bits,
// three dwords from the least significant up) and its LDOUBLE (the x87's
// 80-bit format, then a word of padding): {mantissa low dword, mantissa high
// dword, sign and exponent}; the mantissa conversions work on an array of
// three dwords from the most significant down. The code follows the
// originals' instructions in their registers: the digits are MSVC 6's only
// if every carry, shift and rounding is its own, and the frames are what
// printf's and scanf's callers find on the stack afterwards (override.h,
// civ3::push). Several of them use their argument slots as variables.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(__addl);
CIV3_HAND_WRITTEN(___add_12);
CIV3_HAND_WRITTEN(___shl_12);
CIV3_HAND_WRITTEN(___shr_12);
CIV3_HAND_WRITTEN(___ld12mul);
CIV3_HAND_WRITTEN(___multtenpow12);
CIV3_HAND_WRITTEN(___mtold12);
CIV3_HAND_WRITTEN(_ZeroTail);
CIV3_HAND_WRITTEN(_IncMan);
CIV3_HAND_WRITTEN(_RoundMan);
CIV3_HAND_WRITTEN(_CopyMan);
CIV3_HAND_WRITTEN(_FillZeroMan);
CIV3_HAND_WRITTEN(_IsZeroMan);
CIV3_HAND_WRITTEN(_ShrMan);
CIV3_HAND_WRITTEN(_ld12cvt);
CIV3_HAND_WRITTEN(_ld12tod);
CIV3_HAND_WRITTEN(_ld12tof);
CIV3_HAND_WRITTEN(__strgtold12);
CIV3_HAND_WRITTEN(strcpy);

namespace {

int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
int16_t s16(uint32_t v) { return static_cast<int16_t>(v); }

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }

// x86 shifts take their count modulo 32.
uint32_t shl(uint32_t v, uint32_t n) { return v << (n & 31); }
uint32_t shr(uint32_t v, uint32_t n) { return v >> (n & 31); }

// `push imm; pop reg`, which leaves the value below esp.
uint32_t push_pop(rc::Cpu& c, uint32_t v) {
	civ3::push(c, v);
	return civ3::pop(c);
}

// A call whose arguments the code has pushed itself, which it pops later
// (several calls' at once, or with `pop ecx`).
void call_pushed(rc::Cpu& c, rc::HostFn fn, uint32_t ret) { civ3::call(c, fn, {}, ret); }

// The C runtime's decimal point, which only setlocale changes (not linked).
uint8_t decimal_point(const rc::Cpu& c) { return rd8(c, civ3::globals::__decimal_point); }

} // namespace

// *sum = x + y; returns the carry. Pushes esi, and 1 when it carries.
CIV3_CDECL(__addl) {
	const uint32_t x = A(0), y = A(1), sum = A(2);
	civ3::push(c, c.esi);
	c.esi = y;
	uint32_t carry = 0;
	c.ecx = x + y;
	if (c.ecx < x || c.ecx < y) carry = push_pop(c, 1);
	c.edx = sum;
	c.esi = civ3::pop(c);
	wr32(c, c.edx, c.ecx);
	return carry;
}

// x += y, 96 bits.
CIV3_CDECL(___add_12) {
	constexpr uint32_t self = civ3::entries::___add_12;
	const uint32_t x = A(0), y = A(1);
	civ3::push(c, c.esi);
	c.esi = x;
	civ3::push(c, c.edi);
	c.edi = y;
	if (civ3::call(c, civ3___addl, {rd32(c, x), rd32(c, y), x}, self + 0x14)) {
		c.eax = x + 4;
		if (civ3::call(c, civ3___addl, {rd32(c, c.eax), 1, c.eax}, self + 0x28)) wr32(c, x + 8, rd32(c, x + 8) + 1);
	}
	c.eax = x + 4;
	if (civ3::call(c, civ3___addl, {rd32(c, c.eax), rd32(c, y + 4), c.eax}, self + 0x40))
		wr32(c, x + 8, rd32(c, x + 8) + 1);
	c.eax = x + 8;
	civ3::call(c, civ3___addl, {rd32(c, c.eax), rd32(c, y + 8), c.eax}, self + 0x58);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return c.eax;
}

// x <<= 1, 96 bits.
CIV3_CDECL(___shl_12) {
	const uint32_t x = A(0);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	const uint32_t lo = rd32(c, x), mid = rd32(c, x + 4);
	wr32(c, x, lo << 1);
	wr32(c, x + 4, mid << 1 | lo >> 31);
	c.edx = mid >> 31;
	c.ecx = rd32(c, x + 8) << 1 | c.edx;
	c.edi = civ3::pop(c);
	wr32(c, x + 8, c.ecx);
	c.esi = civ3::pop(c);
	return x;
}

// x >>= 1, 96 bits.
CIV3_CDECL(___shr_12) {
	const uint32_t x = A(0);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	const uint32_t hi = rd32(c, x + 8), mid = rd32(c, x + 4);
	wr32(c, x + 4, mid >> 1 | hi << 31);
	c.ecx = rd32(c, x) >> 1 | mid << 31;
	c.edx = hi >> 1;
	c.edi = civ3::pop(c);
	wr32(c, x + 8, c.edx);
	wr32(c, x, c.ecx);
	c.esi = civ3::pop(c);
	return x;
}

// The `count` decimal digits (values 0 to 9, most significant first) at
// `digits` as an LDOUBLE in `ld`: the 96-bit integer, times ten and plus
// the digit for each, normalised so that bit 95 is set, with the exponent of
// a 64-bit mantissa (0x404E) less the shifts. The digits must not all be
// 0: the normalisation would not end. The slot of the LDOUBLE's pointer is
// the loop's counter, and the 16-bit exponent is a dword local whose high
// word the subtractions carry into.
CIV3_CDECL(___mtold12) {
	constexpr uint32_t self = civ3::entries::___mtold12;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x10;
	const uint32_t exp = c.ebp - 4, tmp = c.ebp - 0x10, count_slot = c.ebp + 0x10, digits_slot = c.ebp + 8;
	c.eax = rd32(c, c.ebp + 0xC);
	civ3::push(c, c.ebx);
	c.ebx = rd32(c, c.ebp + 0x10);
	const uint32_t ld = c.ebx;
	c.edx = 0;
	civ3::push(c, c.esi);
	wr32(c, exp, 0x404E);
	wr32(c, ld, 0);
	wr32(c, ld + 4, 0);
	wr32(c, ld + 8, 0);
	if (c.eax) {
		civ3::push(c, c.edi);
		wr32(c, count_slot, c.eax);
		do {
			// ld * 10 = (ld * 4 + ld) * 2, then the digit added.
			for (uint32_t k = 0; k < 12; k += 4) wr32(c, tmp + k, rd32(c, ld + k));
			c.esi = ld + 12;
			c.edi = tmp + 12;
			civ3::push(c, ld);
			call_pushed(c, civ3____shl_12, self + 0x35);
			civ3::push(c, ld);
			call_pushed(c, civ3____shl_12, self + 0x3b);
			civ3::push(c, tmp);
			civ3::push(c, ld);
			call_pushed(c, civ3____add_12, self + 0x45);
			civ3::push(c, ld);
			call_pushed(c, civ3____shl_12, self + 0x4b);
			c.eax = rd32(c, digits_slot);
			wr32(c, tmp + 4, 0);
			wr32(c, tmp + 8, 0);
			c.eax = static_cast<uint32_t>(static_cast<int8_t>(rd8(c, c.eax)));
			wr32(c, tmp, c.eax);
			civ3::push(c, tmp);
			civ3::push(c, ld);
			call_pushed(c, civ3____add_12, self + 0x66);
			c.esp += 0x1C;
			wr32(c, digits_slot, rd32(c, digits_slot) + 1);
			wr32(c, count_slot, rd32(c, count_slot) - 1);
		} while (rd32(c, count_slot));
		c.edx = 0;
		c.edi = civ3::pop(c);
	}
	// Whole words first, while the top dword is empty, then bits.
	while (!rd32(c, ld + 8)) {
		c.ecx = rd32(c, ld + 4);
		wr32(c, ld + 8, c.ecx >> 16);
		c.eax = rd32(c, ld);
		c.esi = c.eax >> 16 | c.ecx << 16;
		c.ecx <<= 16;
		c.eax <<= 16;
		wr32(c, exp, rd32(c, exp) + 0xFFF0);
		wr32(c, ld + 4, c.esi);
		wr32(c, ld, c.eax);
	}
	c.esi = 0x8000;
	while (!(rd32(c, ld + 8) & c.esi)) {
		c.eax = civ3::call(c, civ3____shl_12, {ld}, self + 0xb1);
		wr32(c, exp, rd32(c, exp) + 0xFFFF);
		c.ecx = ld;
	}
	c.eax = (c.eax & 0xFFFF0000u) | rd16(c, exp);
	c.esi = civ3::pop(c);
	wr16(c, ld + 0xA, c.eax);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// *x *= *y, two LDOUBLEs: the product of their 64-bit mantissas in 16-bit
// pieces into a 96-bit sum, normalised, denormalised below the exponent
// range with a sticky bit, and rounded to nearest even at bit 16; zero
// below the range and infinity above it (the sign of the product). The
// slot of x holds the exponent sum, and that of y the outer loop's counter.
CIV3_CDECL(___ld12mul) {
	constexpr uint32_t self = civ3::entries::___ld12mul;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x24;
	const uint32_t ebp = c.ebp, sticky = ebp - 0x14, man = ebp - 0x24, expsum = ebp + 8;
	civ3::push(c, c.ebx);
	c.ebx = rd32(c, ebp + 0xC);
	const uint32_t y = c.ebx;
	civ3::push(c, c.esi);
	c.esi = rd32(c, ebp + 8);
	const uint32_t x = c.esi;
	c.ecx = (c.ecx & 0xFFFF0000u) | rd16(c, y + 0xA);
	c.eax = 0;
	civ3::push(c, c.edi);
	wr32(c, sticky, 0);
	wr32(c, man, 0);
	wr32(c, man + 4, 0);
	wr32(c, man + 8, 0);
	c.eax = rd16(c, x + 0xA);
	c.edi = c.ecx;
	c.edx = 0x7FFF;
	c.edi ^= c.eax;
	c.eax &= c.edx;
	c.ecx &= c.edx;
	c.edi &= 0x8000;
	c.edx = c.ecx + c.eax;
	wr32(c, expsum, c.edx);
	if ((c.eax & 0xFFFF) >= 0x7FFF || (c.ecx & 0xFFFF) >= 0x7FFF || (c.edx & 0xFFFF) > 0xBFFD) goto overflow;
	if ((c.edx & 0xFFFF) <= 0x3FBF) {
		c.eax = 0;
		goto zero;
	}
	c.edx = 0x7FFFFFFF;
	if (!(c.eax & 0xFFFF)) {
		// x is denormal: the exponent sum counts it as 1. A zero x stores its
		// exponent field, 0, and keeps its zero mantissa.
		wr32(c, expsum, rd32(c, expsum) + 1);
		if (!(rd32(c, x + 8) & c.edx)) {
			c.eax = 0;
			if (!rd32(c, x + 4) && !rd32(c, x)) goto store_exponent;
			goto check_y;
		}
	}
	c.eax = 0;
check_y:
	if (!(c.ecx & 0xFFFF)) {
		wr32(c, expsum, rd32(c, expsum) + 1);
		if (!(rd32(c, y + 8) & c.edx) && !rd32(c, y + 4) && !rd32(c, y)) goto zero;
	}
	{
		// The product of the 16-bit pieces, each sum into the piece it
		// belongs to, its carry into the word above.
		const uint32_t i = ebp - 0x10, at = ebp - 4, px = ebp - 8, py = ebp - 0xC, inner = ebp - 0x18,
		               outer = ebp + 0xC;
		wr32(c, i, c.eax);
		wr32(c, at, ebp - 0x20);
		wr32(c, outer, 5);
		do {
			c.eax = rd32(c, i) * 2;
			if (s32(rd32(c, outer)) > 0) {
				c.eax += x;
				c.ecx = y + 8;
				wr32(c, px, c.eax);
				c.eax = rd32(c, outer);
				wr32(c, py, c.ecx);
				wr32(c, inner, c.eax);
				do {
					c.eax = rd16(c, rd32(c, px)) * rd16(c, rd32(c, py));
					c.ecx = rd32(c, at) - 4;
					if (civ3::call(c, civ3___addl, {rd32(c, c.ecx), c.eax, c.ecx}, self + 0xfa)) {
						c.eax = rd32(c, at);
						wr16(c, c.eax, rd16(c, c.eax) + 1);
					}
					wr32(c, px, rd32(c, px) + 2);
					wr32(c, py, rd32(c, py) - 2);
					wr32(c, inner, rd32(c, inner) - 1);
				} while (rd32(c, inner));
			}
			wr32(c, at, rd32(c, at) + 2);
			wr32(c, i, rd32(c, i) + 1);
			wr32(c, outer, rd32(c, outer) - 1);
		} while (s32(rd32(c, outer)) > 0);
	}
	wr32(c, expsum, rd32(c, expsum) + 0xC002);
	if (s16(rd16(c, expsum)) > 0) {
		while (!(rd8(c, ebp - 0x19) & 0x80)) {
			civ3::push(c, man);
			call_pushed(c, civ3____shl_12, self + 0x141);
			wr32(c, expsum, rd32(c, expsum) + 0xFFFF);
			c.ecx = civ3::pop(c);
			if (s16(rd16(c, expsum)) <= 0) break;
		}
		if (s16(rd16(c, expsum)) > 0) goto round;
	}
	wr32(c, expsum, rd32(c, expsum) + 0xFFFF);
	if (s16(rd16(c, expsum)) < 0) {
		c.eax = static_cast<uint32_t>(-static_cast<int32_t>(s16(rd16(c, expsum))));
		wr32(c, expsum, rd32(c, expsum) + c.eax);
		c.ebx = c.eax;
		do {
			if (rd8(c, man) & 1) wr32(c, sticky, rd32(c, sticky) + 1);
			civ3::push(c, man);
			call_pushed(c, civ3____shr_12, self + 0x182);
			c.ebx--;
			c.ecx = civ3::pop(c);
		} while (c.ebx);
		if (rd32(c, sticky)) wr8(c, man, rd8(c, man) | 1);
	}
round:
	if (rd16(c, man) > 0x8000 || (c.eax = rd32(c, man) & 0x1FFFF) == 0x18000) {
		if (rd32(c, ebp - 0x22) != 0xFFFFFFFFu) {
			wr32(c, ebp - 0x22, rd32(c, ebp - 0x22) + 1);
		} else {
			wr32(c, ebp - 0x22, 0);
			if (rd32(c, ebp - 0x1E) != 0xFFFFFFFFu) {
				wr32(c, ebp - 0x1E, rd32(c, ebp - 0x1E) + 1);
			} else {
				wr32(c, ebp - 0x1E, 0);
				if (rd16(c, ebp - 0x1A) != 0xFFFF) {
					wr16(c, ebp - 0x1A, rd16(c, ebp - 0x1A) + 1);
				} else {
					wr32(c, expsum, rd32(c, expsum) + 1);
					wr16(c, ebp - 0x1A, 0x8000);
				}
			}
		}
	}
	c.eax = rd32(c, expsum);
	if ((c.eax & 0xFFFF) >= 0x7FFF) goto overflow;
	c.ecx = (c.ecx & 0xFFFF0000u) | rd16(c, ebp - 0x22);
	c.eax |= c.edi;
	wr16(c, x, c.ecx);
	c.ecx = rd32(c, ebp - 0x20);
	wr32(c, x + 2, c.ecx);
	c.ecx = rd32(c, ebp - 0x1C);
	wr32(c, x + 6, c.ecx);
store_exponent:
	wr16(c, x + 0xA, c.eax);
	goto done;
zero:
	wr32(c, x + 8, c.eax);
	wr32(c, x + 4, c.eax);
	wr32(c, x, c.eax);
	goto done;
overflow:
	// neg di; sbb edi, edi: -1 for a negative product.
	c.edi = (c.edi & 0xFFFF ? 0xFFFFFFFFu : 0) & 0x80000000u;
	wr32(c, x + 4, 0);
	c.edi += 0x7FFF8000u;
	wr32(c, x, 0);
	wr32(c, x + 8, c.edi);
done:
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// *ld *= 10^pow, by the tables of powers of ten (_pow10pos, _pow10neg:
// 10^1 to 10^7, then 10^8 to 10^56 by 8, and so on, 7 entries a group),
// one entry per octal digit of |pow|. Entries whose mantissa's low word is
// 0x8000 or more are multiplied less one in the bits above it, from a copy
// in the frame. Without mult12, the LDOUBLE's low word is cleared first.
// The slot of pow holds the octal digits left.
CIV3_CDECL(___multtenpow12) {
	constexpr uint32_t self = civ3::entries::___multtenpow12;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xC;
	const uint32_t ebp = c.ebp, pow_slot = ebp + 0xC, copy = ebp - 0xC;
	civ3::push(c, c.ebx);
	c.ebx = civ3::globals::_pow10pos - 0x60;
	c.ecx = 0;
	if (rd32(c, pow_slot)) {
		if (s32(rd32(c, pow_slot)) < 0) {
			c.eax = rd32(c, pow_slot);
			c.ebx = civ3::globals::_pow10neg - 0x60;
			c.eax = 0 - c.eax;
			wr32(c, pow_slot, c.eax);
		}
		if (!rd32(c, ebp + 0x10)) {
			c.eax = rd32(c, ebp + 8);
			wr16(c, c.eax, c.ecx);
		}
		if (rd32(c, pow_slot)) {
			civ3::push(c, c.esi);
			civ3::push(c, c.edi);
			do {
				c.eax = rd32(c, pow_slot);
				c.ebx += 0x54;
				wr32(c, pow_slot, static_cast<uint32_t>(s32(rd32(c, pow_slot)) >> 3));
				c.eax &= 7;
				if (c.eax) {
					c.eax *= 3;
					c.esi = c.ebx + c.eax * 4;
					if (rd16(c, c.esi) >= 0x8000) {
						for (uint32_t k = 0; k < 12; k += 4) wr32(c, copy + k, rd32(c, c.esi + k));
						c.edi = copy + 12;
						wr32(c, ebp - 0xA, rd32(c, ebp - 0xA) - 1);
						c.esi = copy;
					}
					civ3::call(c, civ3____ld12mul, {rd32(c, ebp + 8), c.esi}, self + 0x6e);
					c.ecx = 0;
				}
			} while (rd32(c, pow_slot));
			c.edi = civ3::pop(c);
			c.esi = civ3::pop(c);
		}
	}
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The decimal digits of an LDOUBLE (the three dwords of the original's
// stack argument, of which it reads ten bytes) into `fos`: {exponent word,
// sign ('-' or ' '), digit count, digits} for printf, rounded to
// `ndigits` significant ones (at most 21), or with the flag 1 to as many
// after the decimal point. The exponent is estimated from the binary one
// (by log10(2) in 16.16), the number scaled by 10^-estimate and once more
// by 0.1 if it is 1 or more, and the digits come out of its fraction by
// multiplying by 10. Infinities and NaNs give 1#INF, 1#IND (the indefinite),
// 1#QNAN and 1#SNAN and return 0, others 1. The argument slots are its
// variables once read: the digit count, the digit pointer and the 12-byte
// copy of the number for the times ten.
CIV3_CDECL(I10_OUTPUT) {
	constexpr uint32_t self = civ3::entries::I10_OUTPUT;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x1C;
	const uint32_t ebp = c.ebp, ret = ebp - 4, tmp = ebp - 0x10, one_tenth = ebp - 0x1C, nd_slot = ebp + 0x14,
	               p_slot = ebp + 0x1C;
	c.eax = rd32(c, ebp + 0x10);
	civ3::push(c, c.ebx);
	c.ebx = rd32(c, ebp + 0x1C);
	const uint32_t fos = c.ebx;
	civ3::push(c, c.esi);
	c.ecx = c.eax & 0x8000;
	c.esi = 0x7FFF;
	c.eax &= c.esi;
	civ3::push(c, c.edi);
	// 0.1 as a _LDBL12: 0x3FFB, CCCC...
	for (uint32_t k = 0; k < 10; ++k) wr8(c, one_tenth + k, 0xCC);
	wr8(c, one_tenth + 10, 0xFB);
	wr8(c, one_tenth + 11, 0x3F);
	wr32(c, ret, 1);
	c.edx = c.eax;
	wr8(c, fos + 2, c.ecx & 0xFFFF ? '-' : ' ');
	c.edi = rd32(c, ebp + 0xC);
	if (!(c.edx & 0xFFFF) && !c.edi && !rd32(c, ebp + 8)) goto zero;
	if ((c.edx & 0xFFFF) == (c.esi & 0xFFFF)) {
		uint32_t str, len;
		c.eax = 0x80000000u;
		wr16(c, fos, 1);
		if ((c.edi != c.eax || rd32(c, ebp + 8)) && !(c.edi & 0x40000000u)) {
			str = civ3::globals::str_snan, len = 6;
		} else if (c.ecx & 0xFFFF && c.edi == 0xC0000000u && !rd32(c, ebp + 8)) {
			str = civ3::globals::str_ind, len = 5;
		} else if (c.edi == c.eax && !rd32(c, ebp + 8)) {
			str = civ3::globals::str_inf, len = 5;
		} else {
			str = civ3::globals::str_qnan, len = 6;
		}
		civ3::call(c, civ3_strcpy, {fos + 4, str}, self + (len == 5 ? 0xe6 : 0x103));
		c.ecx = rd32(c, c.esp - 8);
		wr8(c, fos + 3, len);
		c.ecx = rd32(c, c.esp - 4);
		wr32(c, ret, 0);
		goto done;
	}
	{
		// The decimal exponent's estimate, in 16.16 by log10(2):
		// (exp * 0x4D10 + (exp >> 8 + top byte of the mantissa * 2) * 0x4D
		// - 0x134312F4) >> 16.
		c.eax = c.edx & 0xFFFF;
		c.ecx = c.edi >> 24;
		c.esi = c.eax;
		c.eax *= 0x4D10;
		c.esi >>= 8;
		wr16(c, tmp, 0);
		civ3::push(c, 1);
		c.ecx = (c.esi + c.ecx * 2) * 0x4D;
		wr16(c, ebp - 6, c.edx);
		wr32(c, ebp - 0xA, c.edi);
		c.esi = c.ecx + c.eax - 0x134312F4u;
		c.eax = rd32(c, ebp + 8);
		c.esi = static_cast<uint32_t>(s32(c.esi) >> 16);
		wr32(c, ebp - 0xE, c.eax);
		c.eax = static_cast<uint32_t>(-static_cast<int32_t>(s16(c.esi)));
		civ3::push(c, c.eax);
		civ3::push(c, tmp);
		call_pushed(c, civ3____multtenpow12, self + 0x151);
		c.esp += 0xC;
		if (rd16(c, ebp - 6) >= 0x3FFF) {
			c.esi++;
			civ3::push(c, one_tenth);
			civ3::push(c, tmp);
			call_pushed(c, civ3____ld12mul, self + 0x16a);
			c.ecx = civ3::pop(c);
			c.ecx = civ3::pop(c);
		}
		wr16(c, fos, c.esi);
		if (rd8(c, ebp + 0x18) & 1) {
			c.eax = static_cast<uint32_t>(static_cast<int32_t>(s16(c.esi)));
			c.edi = rd32(c, nd_slot) + c.eax;
			if (s32(c.edi) <= 0) goto zero;
		} else {
			c.edi = rd32(c, nd_slot);
		}
		if (s32(c.edi) > 21) c.edi = push_pop(c, 21);
		// The fraction as a fixed point number with 8 bits of integer
		// part in the top byte: 8 shifts left, then right by the exponent.
		c.esi = rd16(c, ebp - 6) - 0x3FFE;
		wr16(c, ebp - 6, 0);
		wr32(c, p_slot, 8);
		do {
			civ3::push(c, tmp);
			call_pushed(c, civ3____shl_12, self + 0x1b0);
			wr32(c, p_slot, rd32(c, p_slot) - 1);
			c.ecx = civ3::pop(c);
		} while (rd32(c, p_slot));
		if (s32(c.esi) < 0) {
			c.esi = (0 - c.esi) & 0xFF;
			while (c.esi) {
				civ3::push(c, tmp);
				call_pushed(c, civ3____shr_12, self + 0x1cd);
				c.esi--;
				c.ecx = civ3::pop(c);
			}
		}
		c.ecx = c.edi + 1;
		c.eax = fos + 4;
		wr32(c, p_slot, c.eax);
		if (s32(c.ecx) > 0) {
			wr32(c, nd_slot, c.ecx);
			do {
				// tmp * 10 = (tmp * 4 + tmp) * 2; the digit is the top byte.
				for (uint32_t k = 0; k < 12; k += 4) wr32(c, ebp + 8 + k, rd32(c, tmp + k));
				c.esi = tmp + 12;
				c.edi = ebp + 8 + 12;
				civ3::push(c, tmp);
				call_pushed(c, civ3____shl_12, self + 0x1f3);
				civ3::push(c, tmp);
				call_pushed(c, civ3____shl_12, self + 0x1fc);
				civ3::push(c, ebp + 8);
				civ3::push(c, tmp);
				call_pushed(c, civ3____add_12, self + 0x209);
				civ3::push(c, tmp);
				call_pushed(c, civ3____shl_12, self + 0x212);
				c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, ebp - 5);
				c.ecx = rd32(c, p_slot);
				wr8(c, ebp - 5, 0);
				c.esp += 0x14;
				c.eax = (c.eax & 0xFFFFFF00u) | static_cast<uint8_t>(c.eax + '0');
				wr32(c, p_slot, rd32(c, p_slot) + 1);
				wr32(c, nd_slot, rd32(c, nd_slot) - 1);
				wr8(c, c.ecx, c.eax);
			} while (rd32(c, nd_slot));
			c.eax = rd32(c, p_slot);
		}
		// Rounded at the last digit made, which is dropped.
		const int8_t last = static_cast<int8_t>(rd8(c, c.eax - 1));
		c.eax -= 2;
		c.ecx = (c.ecx & 0xFFFFFF00u) | static_cast<uint8_t>(last);
		c.ecx = fos + 4;
		if (last >= '5') {
			for (;;) {
				if (c.eax < c.ecx) {
					c.eax++;
					wr16(c, fos, rd16(c, fos) + 1);
					break;
				}
				if (rd8(c, c.eax) != '9') break;
				wr8(c, c.eax, '0');
				c.eax--;
			}
			wr8(c, c.eax, rd8(c, c.eax) + 1);
		} else {
			while (c.eax >= c.ecx && rd8(c, c.eax) == '0') c.eax--;
			if (c.eax < c.ecx) {
				wr16(c, fos, 0);
				wr8(c, fos + 2, ' ');
				wr8(c, fos + 3, 1);
				wr8(c, c.ecx, '0');
				goto terminate_one;
			}
		}
		c.eax = (c.eax & 0xFFFFFF00u) | static_cast<uint8_t>(c.eax - c.ebx - 3);
		wr8(c, fos + 3, c.eax);
		c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(c.eax)));
		wr8(c, c.eax + fos + 4, 0);
		goto done;
	}
zero:
	wr16(c, fos, 0);
	wr8(c, fos + 2, ' ');
	wr8(c, fos + 3, 1);
	wr8(c, fos + 4, '0');
terminate_one:
	wr8(c, fos + 5, 0);
	c.eax = push_pop(c, 1);
	goto restore;
done:
	c.eax = rd32(c, ret);
restore:
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// A double as an LDOUBLE: the 52-bit fraction shifted up to 64 bits with
// the integer bit, the exponent rebiased, a denormal normalised; infinities
// and NaNs keep the top exponent. The slot of the double's pointer holds
// the sign.
CIV3_CDECL(__dtold) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	const uint32_t ebp = c.ebp, implicit = ebp - 4, sign_slot = ebp + 0xC;
	c.edx = rd32(c, ebp + 0xC);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.eax = (c.eax & 0xFFFF0000u) | rd16(c, c.edx + 6);
	c.edi = 0x7FF;
	c.ecx = c.eax;
	c.eax &= 0x8000;
	c.ecx >>= 4;
	c.ecx &= c.edi;
	wr32(c, sign_slot, c.eax);
	c.eax = rd32(c, c.edx + 4);
	c.edx = rd32(c, c.edx);
	c.ebx = c.ecx & 0xFFFF;
	c.esi = 0x80000000u;
	c.eax &= 0xFFFFF;
	wr32(c, implicit, c.esi);
	const uint32_t ld = rd32(c, ebp + 8);
	if (c.ebx) {
		c.edi = c.ebx == c.edi ? 0x7FFF : c.ecx + 0x3C00;
	} else {
		c.ebx = 0;
		if (!c.eax && !c.edx) {
			c.eax = ld;
			wr32(c, c.eax + 4, 0);
			wr32(c, c.eax, 0);
			wr16(c, c.eax + 8, 0);
			goto done;
		}
		c.edi = c.ecx + 0x3C01;
		wr32(c, implicit, 0);
	}
	c.ecx = c.edx >> 21 | c.eax << 11;
	c.eax = ld;
	c.ecx |= rd32(c, implicit);
	c.edx <<= 11;
	wr32(c, c.eax + 4, c.ecx);
	wr32(c, c.eax, c.edx);
	while (!(c.esi & c.ecx)) {
		c.edx = rd32(c, c.eax);
		c.ecx += c.ecx;
		c.ebx = c.edx >> 31 | c.ecx;
		c.ecx = c.edx + c.edx;
		wr32(c, c.eax, c.ecx);
		wr32(c, c.eax + 4, c.ebx);
		c.edi += 0xFFFF;
		c.ecx = c.ebx;
	}
	c.ecx = rd32(c, sign_slot) | c.edi;
	wr16(c, c.eax + 8, c.ecx);
done:
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// Whether the mantissa's bits below bit `nbit` (from the top, 0 to 95) are
// all clear.
CIV3_CDECL(_ZeroTail) {
	const uint32_t man = A(0), nbit = A(1);
	civ3::push(c, c.esi);
	c.ecx = push_pop(c, 0x20);
	c.esi = static_cast<uint32_t>(s32(nbit) / 32);
	civ3::push(c, 0x1F);
	c.edx = static_cast<uint32_t>(s32(nbit) % 32);
	c.ecx = civ3::pop(c);
	c.ecx -= c.edx;
	c.edx = ~shl(0xFFFFFFFFu, c.ecx);
	uint32_t r = 0;
	if (rd32(c, man + c.esi * 4) & c.edx) goto out;
	for (++c.esi; s32(c.esi) < 3; ++c.esi)
		if (rd32(c, man + c.esi * 4)) goto out;
	r = push_pop(c, 1);
out:
	c.esi = civ3::pop(c);
	return r;
}

// Adds 1 at bit `nbit` (from the top) of the mantissa, carrying up; returns
// the carry out of the top.
CIV3_CDECL(_IncMan) {
	constexpr uint32_t self = civ3::entries::_IncMan;
	const uint32_t man = A(0), nbit = A(1);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = man;
	c.ecx = push_pop(c, 0x20);
	c.esi = static_cast<uint32_t>(s32(nbit) / 32);
	c.edx = static_cast<uint32_t>(s32(nbit) % 32);
	c.edi = man + c.esi * 4;
	civ3::push(c, c.edi);
	c.ecx = push_pop(c, 0x1F);
	c.eax = push_pop(c, 1);
	c.ecx -= c.edx;
	c.eax = shl(c.eax, c.ecx);
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, c.edi));
	call_pushed(c, civ3___addl, self + 0x30);
	c.esp += 0xC;
	if (s32(--c.esi) >= 0) {
		c.edi = man + c.esi * 4;
		do {
			if (!c.eax) break;
			c.eax = civ3::call(c, civ3___addl, {rd32(c, c.edi), 1, c.edi}, self + 0x47);
			c.esi--;
			c.edi -= 4;
		} while (s32(c.esi) >= 0);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return c.eax;
}

// Cuts the mantissa to its top `nbit` bits, rounding up when the first bit
// cut is set and so is any bit after it (a tie is cut, not rounded to
// even); returns the carry out of the top. The slot of nbit holds the
// address of the dword the first bit cut is in.
CIV3_CDECL(_RoundMan) {
	constexpr uint32_t self = civ3::entries::_RoundMan;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t ebp = c.ebp, carry = ebp - 4, index = ebp - 8, man = rd32(c, ebp + 8);
	c.eax = rd32(c, ebp + 0xC);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = c.eax - 1;
	c.ecx = push_pop(c, 0x20);
	wr32(c, carry, 0);
	c.ebx = c.edi + 1;
	c.esi = push_pop(c, 0x20);
	c.ecx = static_cast<uint32_t>(s32(c.ebx) / 32);
	civ3::push(c, 0x1F);
	c.edx = static_cast<uint32_t>(s32(c.ebx) % 32);
	c.eax = man;
	c.esi = civ3::pop(c);
	civ3::push(c, 1);
	wr32(c, index, c.ecx);
	c.eax += c.ecx * 4;
	wr32(c, ebp + 0xC, c.eax);
	c.esi -= c.edx;
	c.edx = civ3::pop(c);
	c.ecx = c.esi;
	c.edx = shl(c.edx, c.ecx);
	if (rd32(c, c.eax) & c.edx) {
		c.ebx++;
		civ3::push(c, c.ebx);
		civ3::push(c, man);
		call_pushed(c, civ3__ZeroTail, self + 0x4d);
		c.ecx = civ3::pop(c);
		const uint32_t zero = c.eax;
		c.ecx = civ3::pop(c);
		if (!zero) {
			civ3::push(c, c.edi);
			civ3::push(c, man);
			call_pushed(c, civ3__IncMan, self + 0x5c);
			c.ecx = civ3::pop(c);
			wr32(c, carry, c.eax);
			c.ecx = civ3::pop(c);
		}
		c.eax = rd32(c, ebp + 0xC);
	}
	c.ecx = c.esi;
	c.edx = shl(0xFFFFFFFFu, c.ecx);
	c.ecx = push_pop(c, 3);
	wr32(c, c.eax, rd32(c, c.eax) & c.edx);
	c.eax = rd32(c, index) + 1;
	if (s32(c.eax) < s32(c.ecx)) {
		c.edx = man;
		c.ecx -= c.eax;
		c.edi = c.edx + c.eax * 4;
		c.eax = 0;
		for (; c.ecx; c.ecx--, c.edi += 4) wr32(c, c.edi, 0);
	}
	c.eax = rd32(c, carry);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// dst = src, three dwords.
CIV3_CDECL(_CopyMan) {
	const uint32_t dst = A(0), src = A(1);
	civ3::push(c, c.esi);
	c.edx = push_pop(c, 3);
	c.ecx = dst - src;
	c.eax = src;
	do {
		c.esi = rd32(c, c.eax);
		wr32(c, c.ecx + c.eax, c.esi);
		c.eax += 4;
	} while (--c.edx);
	c.esi = civ3::pop(c);
	return c.eax;
}

CIV3_CDECL(_FillZeroMan) {
	const uint32_t man = A(0);
	civ3::push(c, c.edi);
	for (uint32_t k = 0; k < 12; k += 4) wr32(c, man + k, 0);
	c.edi = civ3::pop(c);
	return 0;
}

CIV3_CDECL(_IsZeroMan) {
	const uint32_t man = A(0);
	for (c.ecx = 0; s32(c.ecx) < 3; c.ecx++)
		if (rd32(c, man + c.ecx * 4)) return 0;
	return push_pop(c, 1);
}

// The mantissa shifted right by n bits (n below 0 or above 95 is what the
// original makes of it), from the top dword down: the bits shifted out of
// each dword go into the top of the next, then whole dwords move down.
// The slot of n carries the bits from one dword to the next.
CIV3_CDECL(_ShrMan) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xC;
	const uint32_t ebp = c.ebp, count = ebp - 4, bits_out = ebp - 8, words = ebp - 0xC, n_slot = ebp + 0xC;
	c.eax = rd32(c, n_slot);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	civ3::push(c, 0x20);
	c.edi = rd32(c, ebp + 8);
	c.ebx = civ3::pop(c);
	c.esi = 0xFFFFFFFFu;
	c.ecx = c.ebx;
	wr32(c, count, 3);
	c.eax = static_cast<uint32_t>(s32(c.eax) / 32);
	wr32(c, words, c.eax);
	c.eax = rd32(c, n_slot);
	c.edx = static_cast<uint32_t>(s32(c.eax) % 32);
	c.eax = static_cast<uint32_t>(s32(c.eax) / 32);
	wr32(c, n_slot, 0);
	c.ecx = c.edx;
	c.esi = ~shl(c.esi, c.ecx);
	c.ebx -= c.edx;
	do {
		c.eax = rd32(c, c.edi);
		c.ecx = c.eax & c.esi;
		wr32(c, bits_out, c.ecx);
		c.ecx = c.edx;
		c.eax = shr(c.eax, c.ecx);
		c.eax |= rd32(c, n_slot);
		wr32(c, c.edi, c.eax);
		c.eax = rd32(c, bits_out);
		c.ecx = c.ebx;
		c.edi += 4;
		c.eax = shl(c.eax, c.ecx);
		wr32(c, count, rd32(c, count) - 1);
		wr32(c, n_slot, c.eax);
	} while (rd32(c, count));
	c.edi = rd32(c, words);
	c.ebx = push_pop(c, 2);
	c.esi = c.edi;
	c.ecx = push_pop(c, 8);
	c.esi <<= 2;
	const uint32_t man = rd32(c, ebp + 8);
	do {
		if (s32(c.ebx) >= s32(c.edi)) {
			c.edx = man;
			c.eax = c.ecx - c.esi;
			c.eax = rd32(c, c.eax + c.edx);
			wr32(c, c.ecx + c.edx, c.eax);
		} else {
			c.eax = man;
			wr32(c, c.ecx + c.eax, 0);
		}
		c.ebx--;
		c.ecx -= 4;
	} while (s32(c.ecx) >= 0);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// An LDOUBLE as an IEEE double or float by the format's descriptor
// (_IeeeDbl, _IeeeFlt: {largest exponent, smallest, precision, exponent
// bits, total bits, bias}): rounded to the precision, denormalised below
// the smallest exponent, infinity above the largest. Returns 0, 1 for an
// overflow, 2 for an underflow (a denormal or zero result). The slot of the
// LDOUBLE's pointer holds its sign.
CIV3_CDECL(_ld12cvt) {
	constexpr uint32_t self = civ3::entries::_ld12cvt;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x18;
	const uint32_t ebp = c.ebp, man = ebp - 0xC, save = ebp - 0x18, sign_slot = ebp + 8;
	c.eax = rd32(c, ebp + 8);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ecx = rd16(c, c.eax + 0xA);
	c.ebx = c.ecx;
	c.ecx &= 0x8000;
	wr32(c, sign_slot, c.ecx);
	c.ecx = rd32(c, c.eax + 6);
	wr32(c, man, c.ecx);
	c.ecx = rd32(c, c.eax + 2);
	c.eax = rd16(c, c.eax);
	c.edi = rd32(c, ebp + 0x10);
	// The descriptor: the largest exponent at 0, then these.
	const uint32_t fmt = c.edi, fmt_min = fmt + 4, fmt_precision = fmt + 8, fmt_exp_width = fmt + 0xC,
	               fmt_bits = fmt + 0x10, fmt_bias = fmt + 0x14;
	c.ebx &= 0x7FFF;
	c.ebx -= 0x3FFF;
	wr32(c, man + 4, c.ecx);
	c.eax <<= 16;
	wr32(c, man + 8, c.eax);
	if (c.ebx == 0xFFFFC001u) {
		c.esi = 0;
		civ3::push(c, man);
		call_pushed(c, civ3__IsZeroMan, self + 0x52);
		c.ecx = civ3::pop(c);
		if (c.eax) goto zero_result;
		civ3::push(c, man);
		call_pushed(c, civ3__FillZeroMan, self + 0x64);
		c.ecx = civ3::pop(c);
		goto underflow;
	}
	civ3::push(c, man);
	civ3::push(c, save);
	call_pushed(c, civ3__CopyMan, self + 0x7a);
	civ3::push(c, rd32(c, fmt_precision));
	civ3::push(c, man);
	call_pushed(c, civ3__RoundMan, self + 0x86);
	c.esp += 0x10;
	if (c.eax) c.ebx++;
	c.eax = rd32(c, fmt_min);
	c.ecx = c.eax - rd32(c, fmt_precision);
	if (s32(c.ebx) < s32(c.ecx)) {
		civ3::push(c, man);
		call_pushed(c, civ3__FillZeroMan, self + 0xa3);
		c.ecx = civ3::pop(c);
		c.esi = 0;
		goto underflow;
	}
	if (s32(c.ebx) <= s32(c.eax)) {
		// A denormal: rounded again from the original mantissa, shifted
		// down to the smallest exponent.
		c.eax -= c.ebx;
		c.esi = c.eax;
		civ3::push(c, save);
		civ3::push(c, man);
		call_pushed(c, civ3__CopyMan, self + 0xbb);
		civ3::push(c, c.esi);
		civ3::push(c, man);
		call_pushed(c, civ3__ShrMan, self + 0xc5);
		civ3::push(c, rd32(c, fmt_precision));
		civ3::push(c, man);
		call_pushed(c, civ3__RoundMan, self + 0xd1);
		c.eax = rd32(c, fmt_exp_width) + 1;
		civ3::push(c, c.eax);
		civ3::push(c, man);
		call_pushed(c, civ3__ShrMan, self + 0xdf);
		c.esp += 0x20;
		c.esi = 0;
		goto underflow;
	}
	if (s32(c.ebx) >= s32(rd32(c, fmt))) {
		civ3::push(c, man);
		call_pushed(c, civ3__FillZeroMan, self + 0xf6);
		civ3::push(c, rd32(c, fmt_exp_width));
		wr8(c, ebp - 9, rd8(c, ebp - 9) | 0x80);
		civ3::push(c, man);
		call_pushed(c, civ3__ShrMan, self + 0x106);
		c.esi = rd32(c, fmt_bias);
		c.esp += 0xC;
		c.esi += rd32(c, fmt);
		c.eax = push_pop(c, 1);
		goto assemble;
	}
	civ3::push(c, rd32(c, fmt_exp_width));
	c.esi = rd32(c, fmt_bias);
	wr8(c, ebp - 9, rd8(c, ebp - 9) & 0x7F);
	civ3::push(c, man);
	c.esi += c.ebx;
	call_pushed(c, civ3__ShrMan, self + 0x12a);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
zero_result:
	c.eax = 0;
	goto assemble;
underflow:
	c.eax = push_pop(c, 2);
assemble:
	c.ecx = push_pop(c, 0x1F);
	c.ecx -= rd32(c, fmt_exp_width);
	c.edi = rd32(c, fmt_bits);
	c.esi = shl(c.esi, c.ecx);
	c.ecx = rd32(c, sign_slot) ? 0x80000000u : 0;
	c.esi |= c.ecx;
	c.esi |= rd32(c, man);
	if (c.edi == 0x40) {
		c.ecx = rd32(c, ebp + 0xC);
		c.edx = rd32(c, man + 4);
		wr32(c, c.ecx + 4, c.esi);
		wr32(c, c.ecx, c.edx);
	} else if (c.edi == 0x20) {
		c.ecx = rd32(c, ebp + 0xC);
		wr32(c, c.ecx, c.esi);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

CIV3_CDECL(_ld12tod) {
	constexpr uint32_t self = civ3::entries::_ld12tod;
	return civ3::call(c, civ3__ld12cvt, {A(0), A(1), civ3::globals::_IeeeDbl}, self + 0x12);
}

CIV3_CDECL(_ld12tof) {
	constexpr uint32_t self = civ3::entries::_ld12tof;
	return civ3::call(c, civ3__ld12cvt, {A(0), A(1), civ3::globals::_IeeeFlt}, self + 0x12);
}

namespace {

// _atodbl and _atoflt: the string's number as a double or float at `out`,
// through an LDOUBLE in the frame; the string's slot gets the end of the
// number. Returns the conversion's status.
uint32_t atoreal(rc::Cpu& c, uint32_t self, rc::HostFn convert) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xC;
	const uint32_t ebp = c.ebp, ld = ebp - 0xC;
	c.eax = 0;
	civ3::push(c, 0);
	civ3::push(c, 0);
	civ3::push(c, 0);
	civ3::push(c, 0);
	civ3::push(c, rd32(c, ebp + 0xC));
	civ3::push(c, ebp + 0xC);
	civ3::push(c, ld);
	call_pushed(c, civ3___strgtold12, self + 0x1c);
	civ3::push(c, rd32(c, ebp + 8));
	civ3::push(c, ld);
	call_pushed(c, convert, self + 0x28);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

} // namespace

CIV3_CDECL(_atodbl) { return atoreal(c, civ3::entries::_atodbl, civ3__ld12tod); }
CIV3_CDECL(_atoflt) { return atoreal(c, civ3::entries::_atoflt, civ3__ld12tof); }

// The number at the start of `str` as an LDOUBLE: white space (space, tab,
// LF, CR), a sign, digits with a decimal point, and an exponent after 'e',
// 'E', 'd' or 'D' (or with implicit_E after a sign alone, Fortran's form).
// Up to 25 significant digits are kept (from the first nonzero one), as
// values in a buffer for ___mtold12; with more, the 25th is dropped and the
// 24th rounded up by one when it is 5 or more, MSVC 6's. The exponent
// saturates at 5201, and beyond +-5200 in all the result overflows or
// underflows. scale is added to an exponent the string lacks, decpt
// subtracted where it has no decimal point. *end_ptr is where the number
// ends, or `str` when it has none, and the 'e' when the exponent has no
// digits. Returns flags: 1 underflow, 2 overflow, 4 no digits. The slot of
// str holds the place to go back to.
CIV3_CDECL(__strgtold12) {
	constexpr uint32_t self = civ3::entries::__strgtold12;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x5C;
	const uint32_t ebp = c.ebp, man = ebp - 0x5C, tmp = ebp - 0x40, underflow = ebp - 0x30, overflow = ebp - 0x2C,
	               sign = ebp - 0x28, found_point = ebp - 0x24, found_exp = ebp - 0x20, exp_value = ebp - 0x1C,
	               exp_sign = ebp - 0x18, flags = ebp - 0x14, found_digit = ebp - 0x10, manp = ebp - 0xC,
	               exp_adjust = ebp - 8, manlen = ebp - 4, back = ebp + 0x10;
	// The states of the original's switch.
	enum State : uint32_t {
		init, eat_zeros, signed_mantissa, integer_part, fraction, point, e, exp_sign_read, eat_exp_zeros,
		exponent, end, implicit_e
	};
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = rd32(c, ebp + 0x10);
	c.eax = man;
	civ3::push(c, 1);
	wr32(c, manp, c.eax);
	c.eax = 0;
	c.edx = civ3::pop(c);
	wr32(c, sign, 0);
	wr32(c, exp_sign, c.edx);
	for (const uint32_t v :
	     {manlen, found_digit, found_point, found_exp, overflow, underflow, exp_value, exp_adjust, flags})
		wr32(c, v, 0);
	wr32(c, back, c.edi);
	for (;; c.edi++) {
		c.ecx = (c.ecx & 0xFFFFFF00u) | rd8(c, c.edi);
		const uint8_t cl = static_cast<uint8_t>(c.ecx);
		if (cl != ' ' && cl != '\t' && cl != '\n' && cl != '\r') break;
	}
	c.esi = push_pop(c, 4);

	// The character in bl, compared signed as the original does.
	const auto bl = [&] { return static_cast<int8_t>(c.ebx); };
	const auto next = [&] {
		c.ebx = (c.ebx & 0xFFFFFF00u) | rd8(c, c.edi);
		c.edi++;
	};
	// The ctype table's digit bit of bl, by the C locale's path: ecx the
	// table, eax the bit.
	const auto digit = [&](uint32_t mask) {
		c.ecx = rd32(c, civ3::globals::_pctype);
		c.eax = rd8(c, c.ecx + 2 * (c.ebx & 0xFF)) & mask;
		return c.eax != 0;
	};
	const auto is_1_to_9 = [&] { return bl() >= '1' && bl() <= '9'; };
	const auto is_point = [&] { return static_cast<uint8_t>(c.ebx) == decimal_point(c); };
	// 'D', 'E', 'd' and 'e' start the exponent, as the original's ranges
	// above 'C' and 'c' say.
	const auto exponent_letter = [&] { return bl() > 'C' && (bl() <= 'E' || (bl() > 'c' && bl() <= 'e')); };
	// The state for the next character, or for this one again (`dec edi`).
	const auto go = [&](uint32_t s) { c.eax = push_pop(c, s); };
	const auto again = [&](uint32_t s) {
		c.eax = push_pop(c, s);
		c.edi--;
	};

	for (;;) {
		next();
		switch (c.eax) {
		case init:
			if (is_1_to_9()) {
				again(integer_part);
				continue;
			}
			if (is_point()) {
				go(point);
				continue;
			}
			c.eax = static_cast<uint32_t>(static_cast<int32_t>(bl()));
			if (bl() == '+') {
				wr32(c, sign, 0);
				go(signed_mantissa);
			} else if (bl() == '-') {
				civ3::push(c, signed_mantissa);
				wr32(c, sign, 0x8000);
				c.eax = civ3::pop(c);
			} else if (bl() == '0') {
				c.eax = c.edx;
			} else {
				c.eax -= '0';
				goto stop_before;
			}
			continue;
		case eat_zeros:
			wr32(c, found_digit, c.edx);
			if (is_1_to_9()) {
				again(integer_part);
				continue;
			}
			if (is_point()) {
				c.eax = c.esi;
				continue;
			}
			if (bl() == '+' || bl() == '-') goto implicit_sign;
			if (bl() == '0') {
				c.eax = c.edx;
				continue;
			}
			goto letter;
		case signed_mantissa:
			if (is_1_to_9()) {
				again(integer_part);
				continue;
			}
			if (is_point()) {
				go(point);
				continue;
			}
			if (bl() != '0') goto fail;
			c.eax = c.edx;
			continue;
		case integer_part:
			wr32(c, found_digit, c.edx);
			while (digit(c.esi)) {
				if (rd32(c, manlen) < 25) {
					c.eax = rd32(c, manp);
					wr32(c, manlen, rd32(c, manlen) + 1);
					c.ebx = (c.ebx & 0xFFFFFF00u) | static_cast<uint8_t>(c.ebx - '0');
					wr32(c, manp, rd32(c, manp) + 1);
					wr8(c, c.eax, c.ebx);
				} else {
					wr32(c, exp_adjust, rd32(c, exp_adjust) + 1);
				}
				next();
			}
			if (is_point()) {
				c.eax = c.esi;
				continue;
			}
			goto sign_or_letter;
		case fraction:
			wr32(c, found_digit, c.edx);
			wr32(c, found_point, c.edx);
			if (!rd32(c, manlen))
				for (; bl() == '0'; next()) wr32(c, exp_adjust, rd32(c, exp_adjust) - 1);
			while (digit(c.esi)) {
				if (rd32(c, manlen) < 25) {
					c.eax = rd32(c, manp);
					wr32(c, manlen, rd32(c, manlen) + 1);
					c.ebx = (c.ebx & 0xFFFFFF00u) | static_cast<uint8_t>(c.ebx - '0');
					wr32(c, manp, rd32(c, manp) + 1);
					wr32(c, exp_adjust, rd32(c, exp_adjust) - 1);
					wr8(c, c.eax, c.ebx);
				}
				next();
			}
			goto sign_or_letter;
		case point:
			wr32(c, found_point, c.edx);
			if (!digit(c.esi)) goto fail;
			c.eax = c.esi;
			c.edi--;
			continue;
		case e:
			c.ecx = c.edi - 2;
			wr32(c, back, c.ecx);
			if (is_1_to_9()) {
				again(exponent);
				continue;
			}
			c.eax = static_cast<uint32_t>(static_cast<int32_t>(bl()));
			if (bl() == '+') {
				go(exp_sign_read);
				continue;
			}
			if (bl() == '-') goto minus_exponent;
			c.eax -= '0';
			if (c.eax) goto stop_at_back;
			go(eat_exp_zeros);
			continue;
		case exp_sign_read:
			if (is_1_to_9()) {
				again(exponent);
				continue;
			}
			if (bl() != '0') goto fail;
			go(eat_exp_zeros);
			continue;
		case eat_exp_zeros:
			wr32(c, found_exp, c.edx);
			while (bl() == '0') next();
			if (!is_1_to_9()) goto stop_before;
			again(exponent);
			continue;
		case exponent:
			wr32(c, found_exp, 1);
			c.esi = 0;
			while (digit(4)) {
				c.ecx = static_cast<uint32_t>(static_cast<int32_t>(bl()));
				c.eax = c.esi * 5;
				c.esi = c.ecx + c.eax * 2 - '0';
				if (s32(c.esi) > 0x1450) {
					c.esi = 0x1451;
					break;
				}
				next();
			}
			wr32(c, exp_value, c.esi);
			while (digit(4)) next();
			goto stop_before;
		case implicit_e:
			if (!rd32(c, ebp + 0x20)) {
				civ3::push(c, end);
				c.edi--;
				c.eax = civ3::pop(c);
				goto stop;
			}
			c.eax = static_cast<uint32_t>(static_cast<int32_t>(bl()));
			c.ecx = c.edi - 1;
			wr32(c, back, c.ecx);
			if (bl() == '+') {
				go(exp_sign_read);
				continue;
			}
			if (bl() != '-') goto stop_at_back;
			goto minus_exponent;
		default:
			// The end state ends the number; nothing reaches the others.
			if (c.eax == end) goto stop;
			continue;
		}
	implicit_sign:
		c.edi--;
		go(implicit_e);
		continue;
	sign_or_letter:
		if (bl() == '+' || bl() == '-') goto implicit_sign;
	letter:
		if (!exponent_letter()) goto stop_before;
		go(e);
		continue;
	minus_exponent:
		wr32(c, exp_sign, 0xFFFFFFFFu);
		go(exp_sign_read);
		continue;
	}
stop_at_back:
	c.edi = c.ecx;
	goto stop;
fail:
	c.edi = rd32(c, back);
	goto stop;
stop_before:
	c.edi--;
stop:
	c.eax = rd32(c, ebp + 0xC);
	wr32(c, c.eax, c.edi);
	if (!rd32(c, found_digit)) {
		c.edx = c.eax = c.esi = c.ebx = 0;
		wr32(c, flags, 4);
		goto out;
	}
	c.eax = push_pop(c, 0x18);
	if (rd32(c, manlen) > c.eax) {
		const uint32_t rounded = man + 0x17;
		if (static_cast<int8_t>(rd8(c, rounded)) >= 5) wr8(c, rounded, rd8(c, rounded) + 1);
		wr32(c, manlen, c.eax);
		c.eax = rd32(c, manp) - 1;
		wr32(c, exp_adjust, rd32(c, exp_adjust) + 1);
	} else {
		c.eax = rd32(c, manp);
	}
	if (!rd32(c, manlen)) {
		c.edx = c.eax = c.esi = c.ebx = 0;
	} else {
		// The trailing zeros count in the exponent.
		for (c.eax--; !rd8(c, c.eax); c.eax--) {
			wr32(c, manlen, rd32(c, manlen) - 1);
			wr32(c, exp_adjust, rd32(c, exp_adjust) + 1);
		}
		civ3::push(c, tmp);
		civ3::push(c, rd32(c, manlen));
		c.eax = man;
		civ3::push(c, c.eax);
		call_pushed(c, civ3____mtold12, self + 0x3cf);
		c.eax = rd32(c, exp_value);
		c.ecx = 0;
		c.esp += 0xC;
		if (s32(rd32(c, exp_sign)) < 0) c.eax = 0 - c.eax;
		c.eax += rd32(c, exp_adjust);
		if (!rd32(c, found_exp)) c.eax += rd32(c, ebp + 0x18);
		if (!rd32(c, found_point)) c.eax -= rd32(c, ebp + 0x1C);
		if (s32(c.eax) > 0x1450) {
			wr32(c, overflow, 1);
			c.ebx = c.esi = c.eax = c.edx = rd32(c, back);
		} else if (s32(c.eax) < -0x1450) {
			wr32(c, underflow, 1);
			c.ebx = c.esi = c.eax = c.edx = rd32(c, back);
		} else {
			civ3::push(c, rd32(c, ebp + 0x14));
			civ3::push(c, c.eax);
			civ3::push(c, tmp);
			call_pushed(c, civ3____multtenpow12, self + 0x445);
			c.edx = rd32(c, tmp);
			c.ebx = rd32(c, tmp + 2);
			c.esi = rd32(c, tmp + 6);
			c.eax = rd32(c, tmp + 0xA);
			c.esp += 0xC;
		}
	}
	if (rd32(c, overflow)) {
		c.ebx = 0;
		c.eax = 0x7FFF;
		c.esi = 0x80000000u;
		c.edx = 0;
		wr32(c, flags, 2);
	} else if (rd32(c, underflow)) {
		c.edx = c.eax = c.esi = c.ebx = 0;
		wr32(c, flags, 1);
	}
out:
	c.ecx = rd32(c, ebp + 8);
	c.eax |= rd32(c, sign);
	c.edi = civ3::pop(c);
	wr32(c, c.ecx + 6, c.esi);
	wr32(c, c.ecx + 2, c.ebx);
	wr16(c, c.ecx + 0xA, c.eax);
	c.eax = rd32(c, flags);
	c.esi = civ3::pop(c);
	wr16(c, c.ecx, c.edx);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}
