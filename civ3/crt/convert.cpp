// The C runtime's conversions between numbers and strings (MSVC 6), in the
// C locale (civ3/crt/c_locale.h), whose ctype table classifies the
// characters.

#include "c_locale.h"

// _itoa's and _ultoa's conversion: (value, buffer, radix, negative).
CIV3_RECOMPILED(xtoa);

using namespace civ3::crt;

// A minus sign for negative values in radix 10 only; other radices convert
// the value as unsigned. xtoa takes the radix as it is: 0 is a divide
// error, 1 never ends (it writes until it faults), and above 36 the digits
// go on past 'z'.
CIV3_CDECL(_itoa) {
	const uint32_t value = A(0), buffer = A(1), radix = A(2);
	const bool negative = radix == 10 && static_cast<int32_t>(value) < 0;
	civ3::call(c, civ3_xtoa, {value, buffer, negative ? 10 : radix, negative});
	return A(1);
}

// Leading white space, one sign and decimal digits by the ctype table, the
// value wrapping as it overflows (it does not saturate like strtol).
CIV3_CDECL(atol) {
	uint32_t p = A(0);
	while (ctype_byte(c, rc::rd8(c.mem, p)) & space) ++p;
	const uint8_t sign = rc::rd8(c.mem, p++);
	uint32_t ch = sign == '-' || sign == '+' ? rc::rd8(c.mem, p++) : sign;
	uint32_t total = 0;
	for (; ctype_byte(c, ch) & digit; ch = rc::rd8(c.mem, p++)) total = total * 10 + ch - '0';
	return sign == '-' ? 0 - total : total;
}

CIV3_CDECL(atoi) { return civ3::call(c, civ3_atol, {A(0)}); }

// abs(INT_MIN) is INT_MIN, as the original's `neg` gives.
CIV3_CDECL(abs) { return static_cast<int32_t>(A(0)) < 0 ? 0 - A(0) : A(0); }
