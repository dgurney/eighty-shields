// The C runtime's arithmetic on 12-byte floating-point numbers (MSVC 6's
// tenbyte.c, mantold.c, cvt.c and intrncvt.c), with which it converts
// between doubles and decimal digits: printf's digits come from
// $I10_OUTPUT, scanf's and atof's doubles from __strgtold12 and _ld12tod.
//
// The 12-byte numbers are the runtime's _LDBL12 (a mantissa of 96 bits,
// three dwords from the least significant up) and its LDOUBLE (the x87's
// 80-bit format, then a word of padding): {mantissa low dword, mantissa high
// dword, sign and exponent}; the mantissa conversions work on an array of
// three dwords from the most significant down. The digits are MSVC 6's only
// if every carry, shift and rounding is its own, so the arithmetic is the
// originals', step by step and through the same helpers. Of their frames,
// later code reads only what _ShrMan and ___ld12mul leave
// (tools/recomp/data/kept.json), but the numbers whose addresses they pass
// on stay at their places in the frames, and several of them use their
// argument slots as variables, which their callers see as they leave them.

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
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
void wr16(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr16(c.mem, a, static_cast<uint16_t>(v)); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }

void copy12(rc::Cpu& c, uint32_t dst, uint32_t src) {
	for (uint32_t k = 0; k < 12; k += 4) wr32(c, dst + k, rd32(c, src + k));
}

// x86 shifts take their count modulo 32.
uint32_t shl(uint32_t v, uint32_t n) { return v << (n & 31); }
uint32_t shr(uint32_t v, uint32_t n) { return v >> (n & 31); }

// The dword of a mantissa array that bit `nbit` (from the top) is in, and
// the shift that puts a 1 at that bit: idiv's quotient and remainder,
// whatever they make of a negative nbit.
uint32_t man_word(uint32_t man, int32_t nbit) { return man + u32(nbit / 32) * 4; }
uint32_t bit_shift(int32_t nbit) { return u32(31 - nbit % 32); }

// The C runtime's decimal point, which only setlocale changes (not linked).
uint8_t decimal_point(const rc::Cpu& c) { return rd8(c, civ3::globals::__decimal_point); }

} // namespace

// *sum = x + y; returns the carry.
CIV3_CDECL(__addl) {
	const uint32_t x = A(0), y = A(1), sum = x + y;
	wr32(c, A(2), sum);
	return sum < x || sum < y;
}

// x += y, 96 bits, a dword at a time through __addl, each carry added to the
// dwords above; returns the carry out of the top one.
CIV3_CDECL(___add_12) {
	const uint32_t x = A(0), y = A(1);
	const auto add = [&](uint32_t k, uint32_t v) {
		return civ3::call_at(c, 8, civ3___addl, {rd32(c, x + k), v, x + k});
	};
	const auto carry_into_top = [&] { wr32(c, x + 8, rd32(c, x + 8) + 1); };
	if (add(0, rd32(c, y)) && add(4, 1)) carry_into_top();
	if (add(4, rd32(c, y + 4))) carry_into_top();
	return add(8, rd32(c, y + 8));
}

// x <<= 1, 96 bits; returns x.
CIV3_CDECL(___shl_12) {
	const uint32_t x = A(0);
	const uint32_t lo = rd32(c, x), mid = rd32(c, x + 4), hi = rd32(c, x + 8);
	wr32(c, x, lo << 1);
	wr32(c, x + 4, mid << 1 | lo >> 31);
	wr32(c, x + 8, hi << 1 | mid >> 31);
	return x;
}

// x >>= 1, 96 bits; returns x.
CIV3_CDECL(___shr_12) {
	const uint32_t x = A(0);
	const uint32_t lo = rd32(c, x), mid = rd32(c, x + 4), hi = rd32(c, x + 8);
	wr32(c, x + 4, mid >> 1 | hi << 31);
	wr32(c, x + 8, hi >> 1);
	wr32(c, x, lo >> 1 | mid << 31);
	return x;
}

// The `count` decimal digits (values 0 to 9, most significant first) at
// `digits` as an LDOUBLE in `ld`: the 96-bit integer, times ten and plus
// the digit for each, normalised so that bit 95 is set, with the exponent of
// a 64-bit mantissa (0x404E) less the shifts. The digits must not all be
// 0: the normalisation would not end. Returns the exponent in the low word
// of what the original has in eax. Its loop steps through the digits in the
// slot of `digits` and counts them down in that of `ld`.
CIV3_CDECL(___mtold12) {
	const uint32_t digits = A(0), count = A(1), ld = A(2);
	// The copy for the times ten, at its place in the original's frame.
	const uint32_t tmp = c.esp - 0x14;
	uint16_t exponent = 0x404E;
	uint32_t r = count;
	wr32(c, ld, 0);
	wr32(c, ld + 4, 0);
	wr32(c, ld + 8, 0);
	if (count) {
		for (uint32_t k = 0; k < count; ++k) {
			// ld * 10 = (ld * 4 + ld) * 2, then the digit added.
			copy12(c, tmp, ld);
			civ3::call_at(c, 32, civ3____shl_12, {ld});
			civ3::call_at(c, 36, civ3____shl_12, {ld});
			civ3::call_at(c, 40, civ3____add_12, {ld, tmp});
			civ3::call_at(c, 48, civ3____shl_12, {ld});
			wr32(c, tmp + 4, 0);
			wr32(c, tmp + 8, 0);
			wr32(c, tmp, u32(static_cast<int8_t>(rd8(c, digits + k))));
			r = civ3::call_at(c, 52, civ3____add_12, {ld, tmp});
		}
		wr32(c, c.esp + 4, digits + count);
		wr32(c, c.esp + 0xC, 0);
	}
	// Whole words first, while the top dword is empty, then bits.
	while (!rd32(c, ld + 8)) {
		const uint32_t lo = rd32(c, ld), mid = rd32(c, ld + 4);
		wr32(c, ld + 8, mid >> 16);
		wr32(c, ld + 4, lo >> 16 | mid << 16);
		wr32(c, ld, lo << 16);
		exponent = static_cast<uint16_t>(exponent - 16);
		r = lo << 16;
	}
	while (!(rd32(c, ld + 8) & 0x8000)) {
		r = civ3::call_at(c, 28, civ3____shl_12, {ld});
		exponent = static_cast<uint16_t>(exponent - 1);
	}
	r = (r & 0xFFFF0000u) | exponent;
	wr16(c, ld + 0xA, r);
	return r;
}

// *x *= *y, two LDOUBLEs: the product of their 64-bit mantissas in 16-bit
// pieces into a 96-bit sum, normalised, denormalised below the exponent
// range with a sticky bit, and rounded to nearest even at bit 16; zero
// below the range and infinity above it (the sign of the product). Returns
// the exponent sum, which is a dword whose high word the word compares
// ignore, with the sign, or on the early ways out what the original has in
// eax. It keeps the exponent sum in the slot of x and the outer loop's
// counter in that of y.
CIV3_CDECL(___ld12mul) {
	const uint32_t x = A(0), y = A(1);
	// The 96-bit product, at its place in the original's frame.
	const uint32_t man = c.esp - 0x28;
	const uint32_t ex = rd16(c, x + 0xA), ey = rd16(c, y + 0xA);
	const uint32_t sign = (ex ^ ey) & 0x8000;
	const uint32_t x_exp = ex & 0x7FFF, y_exp = ey & 0x7FFF;
	uint32_t expsum = x_exp + y_exp;
	const auto word = [](uint32_t v) { return v & 0xFFFF; };
	const auto exponent = [&] { return static_cast<int16_t>(expsum); };
	const auto finish = [&](uint32_t r) {
		wr32(c, c.esp + 4, expsum);
		return r;
	};
	const auto zero = [&] {
		wr32(c, x + 8, 0);
		wr32(c, x + 4, 0);
		wr32(c, x, 0);
		return finish(0);
	};
	const auto infinity = [&](uint32_t r) {
		wr32(c, x + 4, 0);
		wr32(c, x, 0);
		wr32(c, x + 8, (sign ? 0x80000000u : 0) + 0x7FFF8000u);
		return finish(r);
	};

	if (x_exp >= 0x7FFF || y_exp >= 0x7FFF || word(expsum) > 0xBFFD) return infinity(x_exp);
	if (word(expsum) <= 0x3FBF) return zero();
	// A denormal's exponent counts as 1. A zero x stores its exponent field,
	// 0, and keeps its zero mantissa.
	if (!x_exp) {
		expsum++;
		if (!(rd32(c, x + 8) & 0x7FFFFFFF) && !rd32(c, x + 4) && !rd32(c, x)) {
			wr16(c, x + 0xA, 0);
			return finish(0);
		}
	}
	if (!y_exp) {
		expsum++;
		if (!(rd32(c, y + 8) & 0x7FFFFFFF) && !rd32(c, y + 4) && !rd32(c, y)) return zero();
	}

	// The products of the 16-bit pieces, each added to the dword at `at - 4`
	// and its carry to the word at `at`.
	for (uint32_t k = 0; k < 12; k += 4) wr32(c, man + k, 0);
	for (uint32_t i = 0, outer = 5; outer; ++i, --outer) {
		const uint32_t at = man + 4 + 2 * i;
		for (uint32_t px = x + 2 * i, py = y + 8, inner = outer; inner; --inner, px += 2, py -= 2)
			if (civ3::call_at(c, 52, civ3___addl, {rd32(c, at - 4), rd16(c, px) * rd16(c, py), at - 4}))
				wr16(c, at, rd16(c, at) + 1);
	}
	wr32(c, c.esp + 8, 0);

	// Normalised while the exponent stays positive, else denormalised up to
	// the smallest exponent, with a sticky bit for the bits shifted out.
	expsum += 0xC002;
	bool normal = false;
	if (exponent() > 0) {
		while (!(rd8(c, man + 11) & 0x80)) {
			civ3::call_at(c, 52, civ3____shl_12, {man});
			expsum += 0xFFFF;
			if (exponent() <= 0) break;
		}
		normal = exponent() > 0;
	}
	if (!normal) {
		expsum += 0xFFFF;
		if (exponent() < 0) {
			const uint32_t shift = u32(-exponent());
			expsum += shift;
			bool sticky = false;
			for (uint32_t n = shift; n; --n) {
				if (rd8(c, man) & 1) sticky = true;
				civ3::call_at(c, 52, civ3____shr_12, {man});
			}
			if (sticky) wr8(c, man, rd8(c, man) | 1);
		}
	}

	// Rounded up above half and at half with bit 16 set: bits 16 to 95 plus
	// one, a dword, a dword and a word, the last carry into the exponent.
	if (rd16(c, man) > 0x8000 || (rd32(c, man) & 0x1FFFF) == 0x18000) {
		if (rd32(c, man + 2) != 0xFFFFFFFFu) {
			wr32(c, man + 2, rd32(c, man + 2) + 1);
		} else {
			wr32(c, man + 2, 0);
			if (rd32(c, man + 6) != 0xFFFFFFFFu) {
				wr32(c, man + 6, rd32(c, man + 6) + 1);
			} else {
				wr32(c, man + 6, 0);
				if (rd16(c, man + 0xA) != 0xFFFF) {
					wr16(c, man + 0xA, rd16(c, man + 0xA) + 1);
				} else {
					expsum++;
					wr16(c, man + 0xA, 0x8000);
				}
			}
		}
	}
	if (word(expsum) >= 0x7FFF) return infinity(expsum);
	wr16(c, x, rd16(c, man + 2));
	wr32(c, x + 2, rd32(c, man + 4));
	wr32(c, x + 6, rd32(c, man + 8));
	wr16(c, x + 0xA, expsum | sign);
	return finish(expsum | sign);
}

// *ld *= 10^pow, by the tables of powers of ten (_pow10pos, _pow10neg:
// 10^1 to 10^7, then 10^8 to 10^56 by 8, and so on, 7 entries a group),
// one entry per octal digit of |pow|. Entries whose mantissa's low word is
// 0x8000 or more are multiplied less one in the bits above it, from a copy
// in the frame. Without mult12, the LDOUBLE's low word is cleared first.
// Returns what the last ___ld12mul does, 0 if the last digit is 0 and eax as
// it is for a pow of 0. The original counts the digits down in the slot of
// pow.
CIV3_CDECL(___multtenpow12) {
	const uint32_t ld = A(0), mult12 = A(2);
	int32_t pow = s32(A(1));
	if (!pow) return c.eax;
	uint32_t table = civ3::globals::_pow10pos;
	if (pow < 0) {
		table = civ3::globals::_pow10neg;
		pow = s32(0 - u32(pow));
	}
	if (!mult12) wr16(c, ld, 0);
	// The copy, at its place in the original's frame.
	const uint32_t copy = c.esp - 0x10;
	uint32_t r = 0;
	for (uint32_t group = table; pow; group += 0x54) {
		const uint32_t digit = u32(pow) & 7;
		pow >>= 3;
		r = 0;
		if (!digit) continue;
		uint32_t entry = group + 12 * (digit - 1);
		if (rd16(c, entry) >= 0x8000) {
			copy12(c, copy, entry);
			wr32(c, copy + 2, rd32(c, copy + 2) - 1);
			entry = copy;
		}
		r = civ3::call_at(c, 28, civ3____ld12mul, {ld, entry});
	}
	wr32(c, c.esp + 8, 0);
	return r;
}

// The decimal digits of an LDOUBLE (the three dwords of the original's
// stack argument, of which it reads ten bytes) into `fos`: {exponent word,
// sign ('-' or ' '), digit count, digits} for printf, rounded to
// `ndigits` significant ones (at most 21), or with the flag 1 to as many
// after the decimal point. The exponent is estimated from the binary one
// (by log10(2) in 16.16), the number scaled by 10^-estimate and once more
// by 0.1 if it is 1 or more, and the digits come out of its fraction by
// multiplying by 10. Infinities and NaNs give 1#INF, 1#IND (the indefinite),
// 1#QNAN and 1#SNAN and return 0, others 1. The original's argument slots
// are its variables once read: the 12-byte copy of the number for the times
// ten, the digit count and the digit pointer.
CIV3_CDECL(I10_OUTPUT) {
	const uint32_t man_lo = A(0), man_hi = A(1), sign = A(2) & 0x8000, exp = A(2) & 0x7FFF, fos = A(5);
	const int32_t ndigits = s32(A(3));
	const bool after_point = A(4) & 1;
	const uint32_t digits = fos + 4;
	const uint32_t copy = c.esp + 4, count_slot = c.esp + 0x10, p_slot = c.esp + 0x18;
	// The number and 0.1, at their places in the original's frame.
	const uint32_t tmp = c.esp - 0x14, one_tenth = c.esp - 0x20;
	const auto zero = [&] {
		wr16(c, fos, 0);
		wr8(c, fos + 2, ' ');
		wr8(c, fos + 3, 1);
		wr8(c, digits, '0');
		wr8(c, digits + 1, 0);
		return 1u;
	};

	wr8(c, fos + 2, sign ? '-' : ' ');
	if (!exp && !man_hi && !man_lo) return zero();
	if (exp == 0x7FFF) {
		uint32_t str, len;
		wr16(c, fos, 1);
		if ((man_hi != 0x80000000u || man_lo) && !(man_hi & 0x40000000u)) {
			str = civ3::globals::str_snan, len = 6;
		} else if (sign && man_hi == 0xC0000000u && !man_lo) {
			str = civ3::globals::str_ind, len = 5;
		} else if (man_hi == 0x80000000u && !man_lo) {
			str = civ3::globals::str_inf, len = 5;
		} else {
			str = civ3::globals::str_qnan, len = 6;
		}
		civ3::call_at(c, 44, civ3_strcpy, {digits, str});
		wr8(c, fos + 3, len);
		return 0;
	}

	// The decimal exponent's estimate, in 16.16 by log10(2):
	// (exp * 0x4D10 + (exp >> 8 + top byte of the mantissa * 2) * 0x4D
	// - 0x134312F4) >> 16.
	uint32_t estimate = u32(s32(((exp >> 8) + (man_hi >> 24) * 2) * 0x4D + exp * 0x4D10 - 0x134312F4u) >> 16);
	// The number as a _LDBL12, with its mantissa at the top.
	wr16(c, tmp, 0);
	wr32(c, tmp + 2, man_lo);
	wr32(c, tmp + 6, man_hi);
	wr16(c, tmp + 0xA, exp);
	civ3::call_at(c, 44, civ3____multtenpow12, {tmp, u32(-static_cast<int16_t>(estimate)), 1});
	if (rd16(c, tmp + 0xA) >= 0x3FFF) {
		estimate++;
		// 0.1 as a _LDBL12: 0x3FFB, CCCC...
		for (uint32_t k = 0; k < 10; ++k) wr8(c, one_tenth + k, 0xCC);
		wr8(c, one_tenth + 10, 0xFB);
		wr8(c, one_tenth + 11, 0x3F);
		civ3::call_at(c, 44, civ3____ld12mul, {tmp, one_tenth});
	}
	wr16(c, fos, estimate);
	int32_t n = ndigits;
	if (after_point) {
		n += static_cast<int16_t>(estimate);
		if (n <= 0) return zero();
	}
	if (n > 21) n = 21;

	// The fraction as a fixed point number with 8 bits of integer part in the
	// top byte: 8 shifts left, then right by the exponent.
	const int32_t shift = s32(rd16(c, tmp + 0xA)) - 0x3FFE;
	wr16(c, tmp + 0xA, 0);
	for (int k = 0; k < 8; ++k) civ3::call_at(c, 44, civ3____shl_12, {tmp});
	if (shift < 0)
		for (uint32_t k = u32(-shift) & 0xFF; k; --k) civ3::call_at(c, 44, civ3____shr_12, {tmp});
	uint32_t p = digits;
	if (n + 1 > 0) {
		for (int32_t k = 0; k < n + 1; ++k) {
			// tmp * 10 = (tmp * 4 + tmp) * 2; the digit is the top byte.
			copy12(c, copy, tmp);
			civ3::call_at(c, 44, civ3____shl_12, {tmp});
			civ3::call_at(c, 48, civ3____shl_12, {tmp});
			civ3::call_at(c, 52, civ3____add_12, {tmp, copy});
			civ3::call_at(c, 60, civ3____shl_12, {tmp});
			const uint8_t digit = rd8(c, tmp + 0xB);
			wr8(c, tmp + 0xB, 0);
			wr8(c, p++, digit + '0');
		}
		wr32(c, count_slot, 0);
	}
	wr32(c, p_slot, p);

	// Rounded at the last digit made, which is dropped.
	uint32_t q = p - 2;
	if (static_cast<int8_t>(rd8(c, p - 1)) >= '5') {
		for (;; --q) {
			if (q < digits) {
				q++;
				wr16(c, fos, rd16(c, fos) + 1);
				break;
			}
			if (rd8(c, q) != '9') break;
			wr8(c, q, '0');
		}
		wr8(c, q, rd8(c, q) + 1);
	} else {
		while (q >= digits && rd8(c, q) == '0') q--;
		if (q < digits) return zero();
	}
	const auto count = static_cast<int8_t>(q - fos - 3);
	wr8(c, fos + 3, u32(count));
	wr8(c, digits + u32(count), 0);
	return 1;
}

// A double as an LDOUBLE: the 52-bit fraction shifted up to 64 bits with
// the integer bit, the exponent rebiased, a denormal normalised; infinities
// and NaNs keep the top exponent. Returns ld. The original keeps the sign in
// the slot of the double's pointer.
CIV3_CDECL(__dtold) {
	const uint32_t ld = A(0), d = A(1);
	const uint32_t top = rd16(c, d + 6), sign = top & 0x8000, biased = top >> 4 & 0x7FF;
	const uint32_t frac_hi = rd32(c, d + 4) & 0xFFFFF, frac_lo = rd32(c, d);
	wr32(c, c.esp + 8, sign);
	uint32_t integer_bit = 0x80000000u;
	uint16_t exp;
	if (biased) {
		exp = static_cast<uint16_t>(biased == 0x7FF ? 0x7FFF : biased + 0x3C00);
	} else {
		if (!frac_hi && !frac_lo) {
			wr32(c, ld + 4, 0);
			wr32(c, ld, 0);
			wr16(c, ld + 8, 0);
			return ld;
		}
		exp = 0x3C01;
		integer_bit = 0;
	}
	uint64_t man = uint64_t{frac_hi << 11 | frac_lo >> 21 | integer_bit} << 32 | frac_lo << 11;
	while (!(man >> 63)) {
		man <<= 1;
		exp = static_cast<uint16_t>(exp - 1);
	}
	wr32(c, ld + 4, static_cast<uint32_t>(man >> 32));
	wr32(c, ld, static_cast<uint32_t>(man));
	wr16(c, ld + 8, sign | exp);
	return ld;
}

// Whether the mantissa's bits below bit `nbit` (from the top, 0 to 95) are
// all clear.
CIV3_CDECL(_ZeroTail) {
	const uint32_t man = A(0);
	const int32_t nbit = s32(A(1));
	if (rd32(c, man_word(man, nbit)) & ~shl(0xFFFFFFFFu, bit_shift(nbit))) return 0;
	for (int32_t k = nbit / 32 + 1; k < 3; ++k)
		if (rd32(c, man + u32(k) * 4)) return 0;
	return 1;
}

// Adds 1 at bit `nbit` (from the top) of the mantissa, carrying up; returns
// the carry out of the top.
CIV3_CDECL(_IncMan) {
	const uint32_t man = A(0);
	const int32_t nbit = s32(A(1));
	const uint32_t first = man_word(man, nbit);
	uint32_t carry = civ3::call_at(c, 12, civ3___addl, {rd32(c, first), shl(1, bit_shift(nbit)), first});
	for (int32_t k = nbit / 32 - 1; k >= 0 && carry; --k) {
		const uint32_t p = man + u32(k) * 4;
		carry = civ3::call_at(c, 12, civ3___addl, {rd32(c, p), 1, p});
	}
	return carry;
}

// Cuts the mantissa to its top `nbit` bits, rounding up when the first bit
// cut is set and so is any bit after it (a tie is cut, not rounded to
// even); returns the carry out of the top. The original keeps the address
// of the dword the first bit cut is in in the slot of nbit.
CIV3_CDECL(_RoundMan) {
	const uint32_t man = A(0), nbit = A(1);
	const uint32_t first = man_word(man, s32(nbit)), shift = bit_shift(s32(nbit));
	wr32(c, c.esp + 8, first);
	uint32_t carry = 0;
	if (rd32(c, first) & shl(1, shift) && !civ3::call_at(c, 24, civ3__ZeroTail, {man, nbit + 1}))
		carry = civ3::call_at(c, 24, civ3__IncMan, {man, nbit - 1});
	wr32(c, first, rd32(c, first) & shl(0xFFFFFFFFu, shift));
	for (int32_t k = s32(nbit) / 32 + 1; k < 3; ++k) wr32(c, man + u32(k) * 4, 0);
	return carry;
}

// dst = src, three dwords from the first up; returns the end of src.
CIV3_CDECL(_CopyMan) {
	const uint32_t dst = A(0), src = A(1);
	copy12(c, dst, src);
	return src + 12;
}

CIV3_CDECL(_FillZeroMan) {
	const uint32_t man = A(0);
	for (uint32_t k = 0; k < 12; k += 4) wr32(c, man + k, 0);
	return 0;
}

CIV3_CDECL(_IsZeroMan) {
	const uint32_t man = A(0);
	for (uint32_t k = 0; k < 12; k += 4)
		if (rd32(c, man + k)) return 0;
	return 1;
}

// The mantissa shifted right by n bits (n below 0 or above 95 is what the
// original makes of it), from the top dword down: the bits shifted out of
// each dword go into the top of the next, then whole dwords move down.
// Returns the bottom dword moved, or the mantissa where it is cleared. The
// original carries the bits from one dword to the next in the slot of n.
// Later code reads its saved ebx and the low word of its dword counter, which
// ends at 0.
CIV3_CDECL(_ShrMan) {
	const uint32_t man = A(0);
	const int32_t n = s32(A(1));
	const int32_t words = n / 32;
	const uint32_t bits = u32(n % 32), out_mask = ~shl(0xFFFFFFFFu, bits);
	civ3::leave(c, -8, 0);
	civ3::leave(c, -20, c.ebx);
	uint32_t carry = 0;
	for (uint32_t k = 0; k < 12; k += 4) {
		const uint32_t v = rd32(c, man + k);
		wr32(c, man + k, shr(v, bits) | carry);
		carry = shl(v & out_mask, 32 - bits);
	}
	wr32(c, c.esp + 8, carry);
	uint32_t r = 0;
	for (int32_t i = 2; i >= 0; --i) {
		const uint32_t at = man + u32(i) * 4;
		if (i >= words) {
			r = rd32(c, at - u32(words) * 4);
			wr32(c, at, r);
		} else {
			r = man;
			wr32(c, at, 0);
		}
	}
	return r;
}

// An LDOUBLE as an IEEE double or float by the format's descriptor
// (_IeeeDbl, _IeeeFlt: {largest exponent, smallest, precision, exponent
// bits, total bits, bias}): rounded to the precision, denormalised below
// the smallest exponent, infinity above the largest. Returns 0, 1 for an
// overflow, 2 for an underflow (a denormal or zero result). The original
// keeps the sign in the slot of the LDOUBLE's pointer.
CIV3_CDECL(_ld12cvt) {
	const uint32_t ld = A(0), out = A(1), fmt = A(2);
	const int32_t max_exp = s32(rd32(c, fmt)), min_exp = s32(rd32(c, fmt + 4));
	const uint32_t precision = rd32(c, fmt + 8), exp_width = rd32(c, fmt + 0xC), bits = rd32(c, fmt + 0x10),
	               bias = rd32(c, fmt + 0x14);
	// The mantissa array and a copy of it, at their places in the original's
	// frame.
	const uint32_t man = c.esp - 0x10, save = c.esp - 0x1C;
	const uint32_t top = rd16(c, ld + 0xA), sign = top & 0x8000;
	wr32(c, c.esp + 4, sign);
	wr32(c, man, rd32(c, ld + 6));
	wr32(c, man + 4, rd32(c, ld + 2));
	wr32(c, man + 8, rd16(c, ld) << 16);
	int32_t exp = s32(top & 0x7FFF) - 0x3FFF;
	// _ShrMan saves ebx where later code reads it, and the original keeps
	// the exponent there.
	const auto shift_right = [&](uint32_t depth, uint32_t n) {
		const uint32_t ebx = c.ebx;
		c.ebx = u32(exp);
		civ3::call_at(c, depth, civ3__ShrMan, {man, n});
		c.ebx = ebx;
	};
	uint32_t r, biased = 0;
	if (exp == -0x3FFF) {
		if (civ3::call_at(c, 40, civ3__IsZeroMan, {man})) {
			r = 0;
		} else {
			civ3::call_at(c, 40, civ3__FillZeroMan, {man});
			r = 2;
		}
	} else {
		civ3::call_at(c, 40, civ3__CopyMan, {save, man});
		if (civ3::call_at(c, 48, civ3__RoundMan, {man, precision})) exp++;
		if (exp < s32(u32(min_exp) - precision)) {
			civ3::call_at(c, 40, civ3__FillZeroMan, {man});
			r = 2;
		} else if (exp <= min_exp) {
			// A denormal: rounded again from the original mantissa, shifted
			// down to the smallest exponent.
			civ3::call_at(c, 40, civ3__CopyMan, {man, save});
			shift_right(48, u32(min_exp - exp));
			civ3::call_at(c, 56, civ3__RoundMan, {man, precision});
			shift_right(64, exp_width + 1);
			r = 2;
		} else if (exp >= max_exp) {
			civ3::call_at(c, 40, civ3__FillZeroMan, {man});
			wr8(c, man + 3, rd8(c, man + 3) | 0x80);
			shift_right(44, exp_width);
			biased = bias + u32(max_exp);
			r = 1;
		} else {
			wr8(c, man + 3, rd8(c, man + 3) & 0x7F);
			biased = bias + u32(exp);
			shift_right(40, exp_width);
			r = 0;
		}
	}
	const uint32_t high = shl(biased, 31 - exp_width) | (sign ? 0x80000000u : 0) | rd32(c, man);
	if (bits == 0x40) {
		wr32(c, out + 4, high);
		wr32(c, out, rd32(c, man + 4));
	} else if (bits == 0x20) {
		wr32(c, out, high);
	}
	return r;
}

CIV3_CDECL(_ld12tod) { return civ3::call(c, civ3__ld12cvt, {A(0), A(1), civ3::globals::_IeeeDbl}); }

CIV3_CDECL(_ld12tof) { return civ3::call(c, civ3__ld12cvt, {A(0), A(1), civ3::globals::_IeeeFlt}); }

namespace {

// _atodbl and _atoflt: the string's number as a double or float at `out`,
// through an LDOUBLE in the frame; the string's slot gets the end of the
// number. Returns the conversion's status.
uint32_t atoreal(rc::Cpu& c, rc::HostFn convert) {
	const uint32_t out = A(0), str = A(1);
	const uint32_t ld = c.esp - 0x10;
	civ3::call_at(c, 16, civ3___strgtold12, {ld, c.esp + 8, str, 0, 0, 0, 0});
	return civ3::call_at(c, 44, convert, {ld, out});
}

} // namespace

CIV3_CDECL(_atodbl) { return atoreal(c, civ3__ld12tod); }
CIV3_CDECL(_atoflt) { return atoreal(c, civ3__ld12tof); }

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
// digits. Returns flags: 1 underflow, 2 overflow, 4 no digits. The original
// keeps the place to go back to in the slot of str.
CIV3_CDECL(__strgtold12) {
	const uint32_t ld = A(0), end_ptr = A(1), str = A(2), mult12 = A(3), scale = A(4), decpt = A(5),
	               implicit_E = A(6);
	// The digits' values and the number they make, at their places in the
	// original's frame.
	const uint32_t man = c.esp - 0x60, tmp = c.esp - 0x44;
	// The states of the original's switch.
	enum State {
		init, eat_zeros, signed_mantissa, integer_part, fraction, point, e, exp_sign_read, eat_exp_zeros, exponent,
		implicit_e
	};
	constexpr uint32_t ctype_digit = 4;
	uint32_t manp = man, manlen = 0, sign = 0, back = str;
	bool found_digit = false, found_point = false, found_exp = false, exp_negative = false;
	uint32_t exp_value = 0, exp_adjust = 0;

	uint32_t p = str;
	for (uint8_t ch = rd8(c, p); ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r'; ch = rd8(c, p)) p++;
	// The character, compared signed as the original does.
	int8_t ch = 0;
	const auto next = [&] { ch = static_cast<int8_t>(rd8(c, p++)); };
	const auto digit = [&] {
		return rd8(c, rd32(c, civ3::globals::_pctype) + 2 * static_cast<uint8_t>(ch)) & ctype_digit;
	};
	const auto is_1_to_9 = [&] { return ch >= '1' && ch <= '9'; };
	const auto is_point = [&] { return static_cast<uint8_t>(ch) == decimal_point(c); };
	// 'D', 'E', 'd' and 'e' start the exponent, as the original's ranges
	// above 'C' and 'c' say.
	const auto exponent_letter = [&] { return ch > 'C' && (ch <= 'E' || (ch > 'c' && ch <= 'e')); };
	const auto store_digit = [&] {
		wr8(c, manp++, u32(ch - '0'));
		manlen++;
	};

	State state = init;
	// The state for the next character, or for this one again.
	const auto again = [&](State s) {
		state = s;
		p--;
	};
	for (;;) {
		next();
		switch (state) {
		case init:
			if (is_1_to_9()) {
				again(integer_part);
			} else if (is_point()) {
				state = point;
			} else if (ch == '+' || ch == '-') {
				sign = ch == '-' ? 0x8000 : 0;
				state = signed_mantissa;
			} else if (ch == '0') {
				state = eat_zeros;
			} else {
				goto stop_before;
			}
			continue;
		case eat_zeros:
			found_digit = true;
			if (is_1_to_9()) {
				again(integer_part);
				continue;
			}
			if (is_point()) {
				state = fraction;
				continue;
			}
			if (ch == '+' || ch == '-') goto implicit_sign;
			if (ch == '0') continue;
			goto letter;
		case signed_mantissa:
			if (is_1_to_9()) {
				again(integer_part);
			} else if (is_point()) {
				state = point;
			} else if (ch == '0') {
				state = eat_zeros;
			} else {
				goto go_back;
			}
			continue;
		case integer_part:
			found_digit = true;
			for (; digit(); next()) {
				if (manlen < 25) store_digit();
				else exp_adjust++;
			}
			if (is_point()) {
				state = fraction;
				continue;
			}
			goto sign_or_letter;
		case fraction:
			found_digit = true;
			found_point = true;
			if (!manlen)
				for (; ch == '0'; next()) exp_adjust--;
			for (; digit(); next()) {
				if (manlen < 25) {
					store_digit();
					exp_adjust--;
				}
			}
			goto sign_or_letter;
		case point:
			found_point = true;
			if (!digit()) goto go_back;
			again(fraction);
			continue;
		case e:
			back = p - 2;
			if (is_1_to_9()) {
				again(exponent);
			} else if (ch == '+') {
				state = exp_sign_read;
			} else if (ch == '-') {
				goto minus_exponent;
			} else if (ch == '0') {
				state = eat_exp_zeros;
			} else {
				goto go_back;
			}
			continue;
		case exp_sign_read:
			if (is_1_to_9()) {
				again(exponent);
			} else if (ch == '0') {
				state = eat_exp_zeros;
			} else {
				goto go_back;
			}
			continue;
		case eat_exp_zeros:
			found_exp = true;
			while (ch == '0') next();
			if (!is_1_to_9()) goto stop_before;
			again(exponent);
			continue;
		case exponent:
			found_exp = true;
			exp_value = 0;
			for (; digit(); next()) {
				exp_value = u32(ch) + exp_value * 10 - '0';
				if (s32(exp_value) > 5200) {
					exp_value = 5201;
					break;
				}
			}
			while (digit()) next();
			goto stop_before;
		case implicit_e:
			if (!implicit_E) goto stop_before;
			back = p - 1;
			if (ch == '+') {
				state = exp_sign_read;
				continue;
			}
			if (ch != '-') goto go_back;
			goto minus_exponent;
		}
	implicit_sign:
		again(implicit_e);
		continue;
	sign_or_letter:
		if (ch == '+' || ch == '-') goto implicit_sign;
	letter:
		if (!exponent_letter()) goto stop_before;
		state = e;
		continue;
	minus_exponent:
		exp_negative = true;
		state = exp_sign_read;
		continue;
	}
go_back:
	p = back;
	goto stop;
stop_before:
	p--;
stop:
	wr32(c, c.esp + 0xC, back);
	wr32(c, end_ptr, p);

	uint32_t flags = 0, lo = 0, mid = 0, hi = 0, exp_word = 0;
	if (!found_digit) {
		flags = 4;
	} else {
		bool overflow = false, underflow = false;
		uint32_t q = manp;
		if (manlen > 24) {
			const uint32_t rounded = man + 23;
			if (static_cast<int8_t>(rd8(c, rounded)) >= 5) wr8(c, rounded, rd8(c, rounded) + 1);
			manlen = 24;
			q--;
			exp_adjust++;
		}
		if (manlen) {
			// The trailing zeros count in the exponent.
			for (q--; !rd8(c, q); q--) {
				manlen--;
				exp_adjust++;
			}
			civ3::call_at(c, 108, civ3____mtold12, {man, manlen, tmp});
			uint32_t exp = (exp_negative ? 0 - exp_value : exp_value) + exp_adjust;
			if (!found_exp) exp += scale;
			if (!found_point) exp -= decpt;
			if (s32(exp) > 5200) {
				overflow = true;
			} else if (s32(exp) < -5200) {
				underflow = true;
			} else {
				civ3::call_at(c, 108, civ3____multtenpow12, {tmp, exp, mult12});
				lo = rd16(c, tmp);
				mid = rd32(c, tmp + 2);
				hi = rd32(c, tmp + 6);
				exp_word = rd16(c, tmp + 0xA);
			}
		}
		if (overflow) {
			hi = 0x80000000u;
			exp_word = 0x7FFF;
			flags = 2;
		} else if (underflow) {
			flags = 1;
		}
	}
	wr32(c, ld + 6, hi);
	wr32(c, ld + 2, mid);
	wr16(c, ld + 0xA, exp_word | sign);
	wr16(c, ld, lo);
	return flags;
}
